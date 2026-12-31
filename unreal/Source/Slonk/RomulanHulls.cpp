#include "VesselDesign.h"
#include "MeshPrims.h"
#include "CabinGlass.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

namespace SlonkDesign
{
	using namespace SlonkMesh;

	void BuildRomulan(EStarshipClass Class, int32 Seed, float L, UDynamicMesh* H,
		UDynamicMesh* G, UDynamicMesh* W, TArray<FRunningLight>& Lamps, TArray<FHullFloodlight>& Floods,TArray<FIntPoint>* FineRanges)
	{
		if (FineRanges) { FineRanges->Reset(); }
		TGuardValue<int32> Restore(CurrentMaterialID(),0);
		const bool Classic=Class==EStarshipClass::RomulanBirdOfPrey;
		const bool Heavy=Class==EStarshipClass::RomulanHeavyWarbird;
		const bool Scout=Class==EStarshipClass::RomulanScout;
		const bool Escort=Class==EStarshipClass::RomulanEscort;
		const bool Large=IsWarbird(Class);
		FRandomStream R(Seed);
		const double Span=(Classic?.624:Heavy?.428:Large?.284:Scout?.645:Escort?.31:.471)*R.FRandRange(.97f,1.03f);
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
		if (Scout || Escort)
		{
			// A single gull wing wraps the scout. The escort has a second, shorter
			// wing below the drives. Sample the same surface for the raised vanes.
			const double Cant=R.FRandRange(.066f,.091f);
			const double Sweep=R.FRandRange(.39f,.46f);
			const double Cradle=Escort?R.FRandRange(.122f,.155f):0.;
			const double Reach=Escort?R.FRandRange(.36f,.435f):0.;
			for (int Wing=0; Wing<(Scout?1:2); ++Wing)
			{
				const double Face=Wing?-1.:1.;
				auto Vane=[&](int Slot,double F,double Width,double End,bool Cover)
				{
					TArray<FTransform> Path;
					for (int I=-28; I<=28; ++I)
					{
						const double T=End*I/28.;
						const double U=T*T;
						const double V=FMath::Sqrt(U+.006)-.077;
						// The scout carries a narrow, cranked survey wing. The escort
						// closes two short armor arches around its drive pods.
						const double Front=Scout?.315-Sweep*V-.093*U:.31-.452*U-.16*Wing*(1.-U);
						const double Back=Scout?-.108-.19*U-.064*V:-.363-.064*U+.18*Wing*(1.-U);
						const double Arch=Scout?Cant*FMath::Sin(V*UE_DOUBLE_PI)-.067*U:
							Face*((Wing?Cradle:.108)*(1.-U)+.029*FMath::Sin(V*UE_DOUBLE_PI));
						const double Ht=(Scout?.026:.041)*(1.-.61*U);
						const double Lift=Cover?Face*(Ht*FMath::Sqrt(4.*F*(1.-F))+.0007):0.;
						const double Pitch=Cover?Face*Ht*(2.-4.*F)/((Front-Back)*FMath::Sqrt(4.*F*(1.-F))):0.;
						const FQuat Q=FQuat(Y,-FMath::Atan(Pitch))*FRotator(0,90,0).Quaternion();
						Path.Emplace(Q,FVector(FMath::Lerp(Back,Front,F),Span*T,Arch+Lift)*L,
							FVector(1,(Front-Back)*Width*.5*L,(Cover?.003:Ht)*L));
					}
					CurrentMaterialID()=Slot;
					TArray<FVector2D> Ring;
					// The thin overlays share the main arc but need fewer facets across it.
					const int Facets=Cover?8:24;
					for (int I=0; I<Facets; ++I)
					{
						const double A=I*2.*UE_DOUBLE_PI/Facets;
						Ring.Emplace(FMath::Cos(A),FMath::Sin(A));
					}
					PF::AppendSweepPolygon(H,Opts(),FTransform::Identity,Ring,Path);
				};
				Vane(0,.5,1.,1.,false);
				for (int J=0; J<Count; ++J)
				{
					const double F=.09+.82*J/Count;
					Vane(J%3==1?3:0,F,.73/Count,R.FRandRange(.77f,.955f),true);
				}
				Vane(4,.914,.013,.83,true);
			}

			if (Scout)
			{
				Body(0,0,{{-.5,.009,.006,.034},{-.32,.045,.036,.02},{-.07,.088,.055,.015},
					{.21,.108,.063,0},{.37,.079,.043,-.012},{.5,.017,.014,-.044}});
				Body(3,0,{{-.341,.013,.012,.045},{-.071,.046,.028,.059},{.181,.059,.025,.058},{.33,.026,.013,.026}});
				// Paired receiver spines flank the long survey tail.
				for (double Side : {-1.,1.})
				{
					Body(2,Side*.056,{{-.397,.004,.004,.055},{-.175,.018,.014,.043},{.034,.021,.019,.033},{.19,.009,.008,.042}});
					Light(G,{-.397,Side*.056,.055},{.004,.007,.005});
				}
				// A ventral sensor canoe with a gold lip.
				Body(2,0,{{.022,.012,.01,-.039},{.213,.066,.042,-.056},{.324,.041,.023,-.053},{.391,.02,.01,-.045}});
				Turn(4,{.21,0,-.09},false,{{0,-.01},{.027,-.01},{.035,0},{0,0}});
				Light(G,{.21,0,-.1},{.026,.026,.003});
			}
			else
			{
				Body(0,0,{{-.5,.029,.014,.023},{-.401,.065,.074,.018},{-.257,.107,.123,0},
					{-.105,.083,.111,.007},{.164,.093,.105,.003},{.305,.139,.088,-.006},
					{.422,.086,.054,-.023},{.5,.028,.019,-.045}});
				Body(2,0,{{-.42,.014,.014,.076},{-.225,.046,.045,.112},{.083,.039,.02,.119},{.29,.046,.018,.074}});
				Body(3,0,{{-.29,.03,.011,-.114},{-.109,.054,.029,-.111},{.241,.061,.029,-.078},{.402,.027,.016,-.058}});
				Panel(1,{-.5,0,.023},{.002,.044,.02});
				Light(G,{-.501,0,.023},{.001,.034,.006});
			}
			Light(G,{.5,0,-.044},{.002,.026,.009});
			for (double S : {-1.,1.})
			{
				const double B=S*Span;
				const double Z0=Scout?-.054:0.;
				const double D=Scout?.004:0.;
				const int32 PodStart=H->GetMeshRef().MaxVertexID();
				const int32 LensStart=G->GetMeshRef().MaxVertexID();
				Body(2,B,{{-.481+D,.009,.011,Z0},{-.391+D,.036,.043,Z0},{-.249+D,.046,.055,Z0},
					{-.134+D,.038,.036,Z0},{-.056+D,.011,.014,Z0}});
				Body(3,B,{{-.42+D,.012,.011,Z0+.022},{-.253+D,.032,.016,Z0+.049},{-.108+D,.013,.013,Z0+.021}});
				Panel(1,{-.273+D,B+S*.039,Z0},{.205,.018,.032});
				Light(G,{-.273+D,B+S*.048,Z0},{.189,.003,.011});
				for (int J=0; J<12; ++J)
				{
					Panel(2,{-.361+D+.016*J,B+S*.049,Z0},{.003,.004,.027},FRotator(21*S,0,0));
				}
				Light(G,{-.056+D,B,Z0},{.003,.017,.011});
				Lamps.Emplace(FVector(-.332+D,B+S*.041,Z0+.016)*L,URunningLightsComponent::FormationAmber(),
					ERunningLightMode::Blink,2.4f,0.f,.002f*L);

				if (Scout)
				{
					// Short survey pods follow the drooping tips. Transform the
					// casing, light apertures and blink fixture together.
					auto FitPod=[B,Z0,L](FVector P)
					{
						const FVector Pivot(-.267*L,B*L,Z0*L);
						return Pivot+(P-Pivot)*FVector(.69,.8,.72);
					};
					for (auto* Part : {H,G})
					{
						auto& Mesh=Part->GetMeshRef();
						for (int32 V=Part==H?PodStart:LensStart; V<Mesh.MaxVertexID(); ++V)
						{
							Mesh.SetVertex(V,FitPod(Mesh.GetVertex(V)));
						}
					}
					Lamps.Last().LocalPosition=FitPod(Lamps.Last().LocalPosition);
				}

				const double Offset=Scout?.095:.135;
				const FVector Eye(.309,S*Offset,-.009);
				Body(2,S*(Offset-.026),{{.19,.012,.013,.027},{.281,.036,.039,0},{.352,.029,.024,-.017},{.43,.01,.009,-.036}});
				const FRotator Rake(-16,0,0);
				Panel(1,Eye,{.105,.024,.036},Rake);
				Light(G,Eye+Y*(S*.012),{.083,.003,.006},Rake);
				for (int J=-5; J<=5; ++J)
				{
					if (J%4) { SlonkGlass::PaneAt(L,W,Eye+Rake.RotateVector({J*.008,S*.012,.011}),{.004,.002,.003},Rake); }
				}
				const FVector Lamp=Eye+Rake.RotateVector({.044,S*.014,.011});
				Panel(4,Lamp,{.01,.008,.011},Rake);
				Floods.Emplace(Lamp*L,(Eye+Y*(S*.01))*L,.023*L,6.f);
				if (Escort)
				{
					// Outboard weapons fairings run forward from the leading edge.
					Body(2,S*.196,{{-.339,.016,.024,.012},{-.207,.041,.064,.051},{-.038,.057,.083,.042},
						{.107,.052,.063,.017},{Reach-.07,.033,.033,-.014},{Reach,.016,.016,-.031}});
					Body(3,S*.196,{{-.154,.008,.018,.093},{-.054,.021,.023,.102},{.172,.009,.007,.02}});
					// Beveled gold rails border each recessed emitter.
					for (double Edge : {-1.,1.})
					{
						Body(4,S*.196,{{Reach-.092,.012,.003,-.009+Edge*.031},
							{Reach-.021,.019,.004,-.027+Edge*.019},{Reach+.006,.011,.002,-.031+Edge*.012}});
					}
					Panel(1,{Reach,S*.196,-.031},{.006,.027,.02});
					Light(G,{Reach+.003,S*.196,-.031},{.002,.018,.006});
				}
			}
			return;
		}

		if (Classic)
		{
			// The wide fan and the inner wing share one flat painting surface.
			// All dimensions below are fractions of nominal ship length.
			constexpr double Root=.34;
			constexpr double Belly=-.035;
			const double TipHeight=.217+R.FRandRange(-.009f,.009f);
			const double Slope=TipHeight/(Span-Root);
			const FVector C(.135,0,0);
			// Tint groups of adjacent facets in the existing saucer rings.
			// Sharing the surface avoids overlapping panel decals at range.
			auto& Skin=H->GetMeshRef();
			const int32 FirstDisk=Skin.MaxTriangleID();
			Turn(0,C,false,{{0,-.032},{.322,-.032},{.35,-.022},{.365,-.009},
				{.365,.008},{.339,.026},{.242,.052},{.122,.075},{0,.075}});
			auto* SkinIDs=Skin.Attributes()->GetMaterialID();
			for (int32 T=FirstDisk; T<Skin.MaxTriangleID(); ++T)
			{
				const FVector P=Skin.GetTriCentroid(T)/L-C;
				if (P.Z<.009 || P.Z>.074) { continue; }
				const int32 Ring=P.Z<.026?0:P.Z<.052?1:2;
				const double Angle=FMath::Atan2(P.Y,P.X)+UE_DOUBLE_PI;
				const int32 Sector=FMath::FloorToInt(Angle*36./UE_DOUBLE_PI);
				if (((Sector/(Ring==2?3:2))*7+Ring*5)%11<4) { SkinIDs->SetValue(T,5); }
			}
			Turn(2,C,false,{{.362,-.005},{.366,-.004},{.366,.004},{.362,.005}});
			Turn(2,C,false,{{0,.072},{.116,.072},{.101,.081},{0,.081}});
			Turn(0,C,false,{{0,.08},{.082,.08},{.065,.091},{0,.093}});
			// Keep the painted underside continuous across the thinner fan and wings.
			constexpr double SkinDepth=.036;
			constexpr double SkinMid=Belly+SkinDepth*.5;
			const int32 FirstFan=Skin.MaxVertexID();
			Plate(0,Z*SkinMid,X,Y,SkinDepth,{
				{-.5,-.244},{-.282,-Root},{.135,-Root},{.235,-.322},{.326,-.282},
				{.407,-.209},{.456,-.119},{.474,0},{.456,.119},{.407,.209},{.326,.282},
				{.235,.322},{.135,Root},{-.282,Root},{-.5,.244},{-.465,.185},
				{-.44,.116},{-.428,.052},{-.425,0},{-.428,-.052},{-.44,-.116},{-.465,-.185}});
			// Lower only the dorsal trailing edge. Keep the fold at full
			// thickness and leave the flat ventral painting plane untouched.
			for (int32 V=FirstFan; V<Skin.MaxVertexID(); ++V)
			{
				FVector P=Skin.GetVertex(V);
				if (P.X<-.4*L && P.Z>0)
				{
					P.Z=(Belly+SkinDepth*.5)*L;
					Skin.SetVertex(V,P);
				}
			}
			Body(0,0,{{-.423,.027,.012,-.007},{-.302,.126,.029,.015},
				{-.134,.208,.045,.021},{.039,.194,.053,.028},{.172,.101,.042,.028}});
			Plate(0,{},X,Z,.009,{{-.454,-.018},{-.445,.125},{-.425,.122},{-.138,.055},{-.192,.027},{-.409,-.024}});
			Plate(2,{},X,Z,.010,{{-.451,.023},{-.441,.105},{-.428,.099},{-.427,.029}});
			for (int I=-10; I<=10; ++I)
			{
				const FRotator Rot(0,I*6.,0);
				if (I%4) { SlonkGlass::PaneAt(L,W,C+Rot.Vector()*.366,{.003,.007,.003},Rot); }
			}
			Panel(1,{.5,0,0},{.003,.026,.014});
			Light(G,{.501,0,0},{.001,.014,.005});

			// Thin, layered inlays use the existing dark, vermilion and gold
			// material slots. Keep each color at its own depth on the silver skin.
			auto Paint=[&](int Slot,int Layer,FVector Across,std::initializer_list<FVector2D> Shape)
			{
				Plate(Slot,Z*(Belly-.00045-.00048*Layer),X,Across,.00062,Shape);
			};
			// The central bird sits between the innermost scallops.
			// Pale breast and short hooked beak, with a three-lobed tail.
			Paint(1,5,Y,{{-.344,0},{-.327,-.036},{-.222,-.062},{-.128,-.077},{-.047,-.096},
				{.095,-.101},{.174,-.075},{.214,-.036},{.291,0},{.214,.036},{.174,.075},
				{.095,.101},{-.047,.096},{-.128,.077},{-.222,.062},{-.327,.036}});
			Paint(3,6,Y,{{-.338,0},{-.319,-.033},{-.115,-.071},{.088,-.095},{.171,-.07},
				{.211,-.03},{.278,0},{.211,.03},{.171,.07},{.088,.095},{-.115,.071},{-.319,.033}});
			Paint(4,7,Y,{{-.297,0},{-.282,-.028},{-.154,-.052},{-.052,-.083},{.093,-.09},
				{.163,-.068},{.205,-.032},{.248,0},{.205,.032},{.163,.068},{.093,.09},
				{-.052,.083},{-.154,.052},{-.282,.028}});

			for (double S : {-1.,1.})
			{
				const FVector Across=Y*S;
				Paint(1,8,Across,{{-.106,.075},{-.061,.042},{-.036,.034},{-.009,.047},{-.024,.064},{-.055,.071}});
				Paint(3,9,Across,{{-.073,.066},{-.037,.042},{-.021,.048},{-.035,.06}});
				Paint(1,8,Across,{{.106,.065},{.141,.031},{.165,.022},{.184,.026},{.162,.045}});
				Paint(4,9,Across,{{.14,.049},{.163,.03},{.17,.032},{.156,.043}});
				Paint(1,0,Across,{{-.363,.173},{-.328,.109},{-.305,.047},{-.141,.031},{-.119,.066},{-.246,.124}});
				Paint(3,1,Across,{{-.35,.162},{-.321,.103},{-.3,.052},{-.145,.038},{-.134,.066},{-.249,.119}});
				Paint(4,2,Across,{{-.305,.133},{-.284,.095},{-.269,.063},{-.155,.043},{-.141,.063},{-.243,.113}});

				// Extrude and color the outer panel in plan, then shear the
				// entire tip assembly through the same dihedral about the root.
				const int32 First=H->GetMeshRef().MaxVertexID();
				Plate(0,Z*SkinMid,X,Across,SkinDepth,{{-.282,Root},{.135,Root},{.346,Span},{.147,Span}});
				Plate(5,Z*(Belly+SkinDepth+.0003),X,Across,.0014,{{-.255,.346},{-.225,.346},{.163,Span},{.146,Span}});
				auto Feathers=[&](double Start,double End,int Num,double Back,double LastBack,double Front,double LastFront)
				{
					for (int I=0; I<Num; ++I)
					{
						const double A=double(I)/Num, B=double(I+1)/Num;
						const double U=FMath::Lerp(Start,End,A), V=FMath::Lerp(Start,End,B);
						const double F0=FMath::Lerp(Front,LastFront,A), F1=FMath::Lerp(Front,LastFront,B);
						const double R0=FMath::Lerp(Back,LastBack,A), R1=FMath::Lerp(Back,LastBack,B);
						const double Tip=(R0+R1)*.5+(I%2?.007:0.);
						const double Mid=(U+V)*.5;
						Paint(1,0,Across,{{F0,U},{F1,V},{R1+.066,V},{Tip+.014,Mid+.013},{Tip+.003,Mid+.007},{Tip,Mid},{Tip+.003,Mid-.007},{Tip+.014,Mid-.013},{R0+.066,U}});
						Paint(3,1,Across,{{F0-.004,U+.002},{F1-.004,V-.002},{R1+.069,V-.002},{Tip+.022,Mid+.009},{Tip+.012,Mid},{Tip+.022,Mid-.009},{R0+.069,U+.002}});
						Paint(4,2,Across,{{F0-.008,U+.003},{F1-.008,V-.003},{R1+.081,V-.003},{Tip+.045,Mid+.01},{Tip+.033,Mid},{Tip+.045,Mid-.01},{R0+.081,U+.003}});
						// Two courses of rounded coverts break up the long primaries.
						const double Scallop=(F0+F1)*.5-(F0-R0)*.52;
						Paint(1,3,Across,{{F0,U+.001},{F1,V-.001},{Scallop+.021,V-.003},{Scallop+.004,Mid+.011},{Scallop,Mid},{Scallop+.004,Mid-.011},{Scallop+.021,U+.003}});
						Paint(4,4,Across,{{F0-.002,U+.003},{F1-.002,V-.003},{Scallop+.023,V-.005},{Scallop+.008,Mid+.01},{Scallop+.004,Mid},{Scallop+.008,Mid-.01},{Scallop+.023,U+.005}});
						const double Inner=Scallop+(F0-R0)*.25;
						Paint(1,5,Across,{{F0,U+.001},{F1,V-.001},{Inner,Mid+.01},{Inner-.012,Mid},{Inner,Mid-.01}});
						Paint(4,6,Across,{{F0-.002,U+.004},{F1-.002,V-.004},{Inner+.007,Mid+.008},{Inner,Mid},{Inner+.007,Mid-.008}});
					}
				};
				Feathers(Root,Span,6,-.25,.156,.117,.324);
				auto& Wing=H->GetMeshRef();
				for (int32 V=First; V<Wing.MaxVertexID(); ++V)
				{
					FVector P=Wing.GetVertex(V);
					P.Z+=Slope*(S*P.Y-Root*L);
					Wing.SetVertex(V,P);
				}
				Feathers(.103,Root,5,-.176,-.25,.158,.117);

				// Long silver tubes with dark recessed end bells and cool collectors.
				const FVector Engine(0,S*Span,TipHeight);
				Turn(0,Engine,true,{{0,-.177},{.034,-.177},{.041,-.158},{.045,-.059},
					{.046,.401},{.044,.45},{.039,.465},{0,.465}});
				Turn(5,Engine,true,{{.033,-.188},{.042,-.184},{.045,-.174},{.045,-.113},{.038,-.099}});
				Turn(2,Engine,true,{{.042,-.116},{.046,-.115},{.046,-.102},{.042,-.101}});
				// Rolled silver rim around a recessed, unlit exhaust.
				Turn(0,Engine,true,{{.031,-.178},{.031,-.19},{.034,-.193},{.039,-.192},{.043,-.183},{.042,-.177}});
				Turn(1,Engine,true,{{0,-.179},{.027,-.179},{.0315,-.189},{.032,-.178},{0,-.176}});
				Turn(2,Engine,true,{{.017,-.178},{.018,-.181},{.022,-.181},{.023,-.178}});
				Turn(1,Engine,true,{{0,.461},{.046,.453},{.047,.467},{.038,.48},{.024,.488},{0,.49}});
				Turn(5,Engine,true,{{.043,.454},{.047,.455},{.048,.463},{.047,.468},{.044,.469}});
				Turn(2,Engine,true,{{.018,.486},{.019,.49},{.023,.49},{.026,.486}});
				Turn(2,Engine,true,{{.044,.443},{.047,.444},{.047,.452},{.044,.453}});
				CurrentMaterialID()=0;
				RevolveX(G,Engine*L,Scaled({{0,.488},{.019,.485},{.012,.492},{0,.495}},L,L),24);
				for (int J=0; J<5; ++J)
				{
					Panel(2,Engine+FVector(-.164+.01*J,S*.044,0),{.004,.002,.013});
				}
				Lamps.Emplace((Engine+FVector(.401,S*.046,.006))*L,URunningLightsComponent::FormationAmber(),
					ERunningLightMode::Blink,2.f,0.f,.0016f*L);
			}
			return;
		}

		if (Large)
		{
			// Keep mounted fittings in the same local frame as their parent loft.
			// Each pass consumes only newly appended geometry, including emissives.
			UDynamicMesh* Parts[]={H,G,W};
			int32 First[]={H->GetMeshRef().MaxVertexID(),G->GetMeshRef().MaxVertexID(),W->GetMeshRef().MaxVertexID()};
			auto FitSection=[&](auto Shape)
			{
				for (int32 I=0; I<3; ++I)
				{
					auto& Mesh=Parts[I]->GetMeshRef();
					for (int32 V=First[I]; V<Mesh.MaxVertexID(); ++V)
					{
						Mesh.SetVertex(V,Shape(Mesh.GetVertex(V)/L)*L);
					}
					First[I]=Mesh.MaxVertexID();
				}
			};
			auto Prow=[Heavy](FVector P)
			{
				if (Heavy)
				{
					// Broad, raked flag bridge with a central ram and swept cheeks.
					const double Jaw=FMath::SmoothStep(.055,.155,-P.Z);
					const double Cheek=FMath::Abs(P.Y);
					P.X+=.043*Jaw-.53*Cheek-.36*FMath::Max(0.,P.Z+.041);
					P.Y*=1.16-.48*Jaw;
					P.Z*=1.-.21*Jaw;
					return P;
				}
				// Roll the forehead back, pinch the cheeks and project the last
				// three ventral rings into a descending point.
				const double Tip=FMath::Clamp((-.067-P.Z)/.092,0.,1.);
				P.X=.481+.86*(P.X-.5)+.020*Tip+.147*FMath::Pow(Tip,5.);
				// Break the rounded cheeks into a central ridge and two raked
				// planes. Apply the same shear to the glazing and brow lights.
				const double Cheek=FMath::Abs(P.Y);
				const double Rake=FMath::Clamp((P.Z+.10)/.19,0.,1.);
				P.X-=(.026*Rake+.37*Cheek+.55*FMath::Max(0.,Cheek-.067))*(1.-Tip);
				P.Y*=.54-.23*Tip*Tip;
				P.Z=.78*P.Z-.017;
				return P;
			};
			auto Tail=[Heavy](FVector P)
			{
				if (Heavy) { return P; }
				// Narrow the aft bridge at the waterline and flare into both wings.
				const double Flare=FMath::SmoothStep(.03,.155,FMath::Abs(P.Z));
				const double Waist=FMath::Max(0.,1.-FMath::Abs(P.Z)/.125);
				return FVector(-.5+(.94+.22*Flare+.29*Waist)*(P.X+.5),(.45+.33*Flare)*P.Y,.50*P.Z);
			};
			auto FitFlood=[&](auto Shape)
			{
				auto& Fixture=Floods.Last();
				Fixture.LampPosition=Shape(Fixture.LampPosition/L)*L;
				Fixture.TargetPosition=Shape(Fixture.TargetPosition/L)*L;
			};

			// Profiles run along either the ship axis or the vertical axis. Both
			// command decks and window rows use the same elliptical cross sections.
			const FQuat Vertical=FRotationMatrix::MakeFromXY(Z,X).ToQuat();
			auto Loft=[&](UDynamicMesh* Mesh,int Slot,FVector Base,FQuat Frame,
				const TArray<FStation>& Sections,int Segments)
			{
				TArray<FTransform> Path;
				for (const auto& P : Sections)
				{
					Path.Emplace(Frame,(Base+Frame.RotateVector({P.At,P.Center,0}))*L,
						FVector(1,P.Width*L,P.Height*L));
				}
				TArray<FVector2D> Ring;
				for (int I=0; I<Segments; ++I)
				{
					const double A=2.*UE_DOUBLE_PI*I/Segments;
					Ring.Emplace(FMath::Cos(A),FMath::Sin(A));
				}
				CurrentMaterialID()=Slot;
				PF::AppendSweepPolygon(Mesh,Opts(),FTransform::Identity,Ring,Path);
			};

			// Vertical stations are height, longitudinal radius, beam radius and
			// longitudinal center. Sweep the chin forward and roll the crown aft.
			const TArray<FStation> Head={
				{-.159,.019,.018,.308},{-.153,.051,.044,.325},{-.14,.081,.067,.341},
				{-.122,.096,.083,.358},{-.104,.103,.091,.373},{-.087,.106,.094,.383},
				{-.067,.106,.094,.391},{-.049,.102,.093,.398},{-.033,.097,.093,.401},
				{-.012,.091,.096,.399},{.014,.087,.099,.391},{.042,.087,.102,.38},
				{.069,.091,.106,.364},{.094,.096,.108,.344},{.117,.102,.104,.32},
				{.138,.103,.093,.293},{.156,.096,.076,.268},{.17,.081,.054,.246},
				{.18,.055,.032,.229},{.184,.031,.015,.217}};
			Loft(H,0,{},Vertical,Head,72);
			// Interpolate each actual pair of rings. Windows straddle the skin,
			// including at the rounded corners where a flat panel would float.
			auto Row=[&](const TArray<FStation>& Rings,int K,double Blend,int FirstIndex,int LastIndex,int Step,int Phase,double Start=0.)
			{
				const auto& A=Rings[K];
				const auto& B=Rings[K+1];
				auto Point=[&](const FStation& P,double Angle)
				{
					return FVector(P.Center+P.Width*FMath::Cos(Angle),P.Height*FMath::Sin(Angle),P.At);
				};
				for (int I=FirstIndex; I<=LastIndex; I+=Step)
				{
					if ((I+Phase+260)%13==0 || (I+480)%24==0 || R.FRand()<.14f) { continue; }
					const double Angle=Start+I*UE_DOUBLE_PI/120.;
					const FVector P=FMath::Lerp(Point(A,Angle),Point(B,Angle),Blend);
					const FVector Along=Point(A,Angle+.01)-Point(A,Angle-.01);
					const FVector Up=Point(B,Angle)-Point(A,Angle);
					// Vary the apertures along the curved course without advancing the design stream.
					const bool Narrow = ((I+Phase+260)%5) < 2;
					SlonkGlass::PaneAt(L,W,P,{.00135,Narrow?.00084:.00148,Narrow?.00074:.00062},FRotationMatrix::MakeFromYZ(Along,Up).Rotator(),true);
				}
			};
			for (int I=0; I<3; ++I)
			{
				Row(Head,13,.19+.29*I,-59,59,2,I);
				Row(Head,6,.17+.3*I,26,94,2,I+3);
				Row(Head,6,.17+.3*I,-94,-26,2,I+3);
			}
			Row(Head,4,.5,-44,44,2,5);
			Row(Head,10,.45,-51,51,2,2);
			Row(Head,15,.45,-33,33,3,6);

			// Narrow raised courses register the decks against the main surface.
			auto Course=[&](int Ring,int Slot,double Center,double HalfHeight)
			{
				const auto& A=Head[Ring];
				const auto& B=Head[Ring+1];
				TArray<FStation> Profile;
				for (double Step : {-1.,-.55,.55,1.})
				{
					const double F=Center+Step*HalfHeight/(B.At-A.At);
					const double Lip=FMath::Abs(Step)<.8?.00125:-.00045;
					Profile.Add({FMath::Lerp(A.At,B.At,F),FMath::Lerp(A.Width,B.Width,F)+Lip,
						FMath::Lerp(A.Height,B.Height,F)+Lip,FMath::Lerp(A.Center,B.Center,F)});
				}
				Loft(H,Slot,{},Vertical,Profile,72);
			};
			Course(5,2,.45,.0022);
			Course(7,2,.39,.0015);
			Course(9,2,.83,.0022);
			Course(11,2,.13,.0016);
			Course(12,2,.82,.0024);
			Course(14,2,.19,.0016);
			Course(14,3,.38,.0013);

			// A small swept insignia follows the forehead instead of a flat decal.
			// Trace it in the curved surface's height and azimuth coordinates.
			auto Mark=[&](double Angle,double At)
			{
				int K=0;
				while (Head[K+1].At<At) { ++K; }
				const auto& A=Head[K];
				const auto& B=Head[K+1];
				const double F=(At-A.At)/(B.At-A.At);
				return FVector(FMath::Lerp(A.Center,B.Center,F)+FMath::Lerp(A.Width,B.Width,F)*FMath::Cos(Angle)+.0005,
					FMath::Lerp(A.Height,B.Height,F)*FMath::Sin(Angle),At);
			};
			for (double S : {-1.,1.})
			{
				for (int I=0; I<6; ++I)
				{
					const double A=.065*I;
					CurrentMaterialID()=4;
					CylinderBetween(H,Mark(S*A,.062+A*.06)*L,Mark(S*(A+.065),.062+(A+.065)*.06)*L,.0012*L,8);
					CylinderBetween(H,Mark(S*A,.062+A*.06)*L,Mark(S*(A+.015),.052+A*.077)*L,.00085*L,8);
				}
				CurrentMaterialID()=4;
				CylinderBetween(H,Mark(0,.055)*L,Mark(S*.046,.076)*L,.0015*L,8);
			}

			// A narrow raised crest, the dark sensor throat and a ventral mandible.
			Body(2,0,{{.116,.018,.009,.164},{.193,.032,.017,.173},{.25,.036,.017,.168},
				{.303,.029,.013,.158},{.364,.014,.004,.133}});
			Body(3,0,{{.155,.005,.004,.177},{.222,.011,.006,.185},{.281,.006,.003,.177}});
			if (Heavy)
			{
				Body(2,0,{{.18,.016,.011,-.144},{.266,.043,.023,-.143},{.327,.053,.021,-.141},
					{.401,.032,.014,-.128},{.456,.008,.005,-.111}});
			}
			Body(1,0,{{.483,.018,.012,-.041},{.497,.029,.012,-.044},{.5,.019,.007,-.044}});
			Light(G,{.4999,0,-.044},{.001,.027,.003});
			for (double S : {-1.,1.})
			{
				// Sweep a layered orbital ridge from the neck into the beak.
				Body(2,S*.086,{{.271,.005,.006,.1},{.308,.021,.012,.078},{.35,.028,.017,.056},
					{.391,.023,.016,.039},{.428,.01,.007,.026}});
				Body(3,S*.093,{{.305,.006,.005,.089},{.35,.019,.007,.069},{.399,.009,.005,.049}});
				Body(1,S*.097,{{.315,.004,.005,.046},{.354,.012,.009,.033},{.391,.01,.007,.026},
					{.419,.003,.003,.022}});
				for (int I=0; I<9; ++I)
				{
					const double F=I/8.;
					Light(G,{.333+.059*F,S*(.106+.002*F),.04-.014*F},{.0076,.0026,.0018},FRotator(-13,0,0));
				}
				Body(2,S*.077,{{.29,.004,.004,-.078},{.343,.014,.012,-.092},
					{.395,.016,.012,-.103},{.438,.006,.004,-.101}});
			}

			FitSection(Prow);
			if (Heavy)
			{
				// Raised operations gallery, paired communications arrays and
				// inset gold command stripes on the protective brow.
				Body(2,0,{{.042,.026,.009,.155},{.119,.072,.022,.172},
					{.191,.068,.018,.185},{.252,.037,.009,.178}});
				Body(1,0,{{.101,.047,.005,.19},{.168,.058,.009,.198},{.216,.035,.004,.191}});
				// Nested octagonal bridge tiers on top of the dark observation band.
				Loft(H,3,{},Vertical,{{.201,.061,.049,.159},{.208,.057,.047,.159},
					{.218,.043,.033,.151}},8);
				Loft(H,4,{},Vertical,{{.217,.041,.031,.151},{.22,.038,.029,.151}},8);
				Loft(H,2,{},Vertical,{{.219,.033,.024,.151},{.226,.021,.015,.145}},8);
				for (double S : {-1.,1.})
				{
					const FVector Side=Y*S;
					// The upper bezel follows the narrowing tip of the cheek.
					const int32 BrowStart=H->GetMeshRef().MaxVertexID();
					Plate(2,Z*.061,X,Side,.039,{{.119,.022},{.246,.012},{.401,.035},
						{.337,.115},{.208,.171},{.234,.122},{.166,.088}});
					Plate(3,Z*.083,X,Side,.009,{{.167,.06},{.357,.054},{.322,.104},{.218,.154},{.244,.114}});
					Plate(4,Z*.088,X,Side,.003,{{.339,.078},{.316,.105},{.234,.144},{.245,.134},{.309,.099}});
					auto& Brow=H->GetMeshRef();
					for (int32 V=BrowStart; V<Brow.MaxVertexID(); ++V)
					{
						FVector P=Brow.GetVertex(V);
						P.Z+=L*(.027*FMath::SmoothStep(.08,.17,FMath::Abs(P.Y)/L)
							-.041*FMath::SmoothStep(.30,.405,P.X/L));
						Brow.SetVertex(V,P);
					}
					Body(2,S*.079,{{.056,.009,.006,.147},{.128,.022,.019,.166},
						{.22,.017,.015,.151},{.279,.005,.005,.103}});
					Plate(2,Side*.079,X,Z,.009,{{.07,.15},{.063,.214},{.084,.217},{.172,.172}});
					Plate(4,Side*.079,X,Z,.011,{{.072,.194},{.073,.201},{.12,.18},{.115,.177}});
					Light(W,{.078,S*.079,.216},{.008,.005,.003});
					// (Forward of this the brow falls away from the line they are on.)
					for (int J=6; J<13; ++J)
					{
						SlonkGlass::PaneAt(L,W,{.114+.0048*J,S*(.052+.00065*J),.198},{.003,.002,.0018});
					}
					// Angled lower cheek guards leave the sensor throat exposed.
					const int32 JawStart=H->GetMeshRef().MaxVertexID();
					Plate(2,Side*.062,X,Z,.028,{{.236,-.069},{.375,-.041},{.454,-.078},
						{.481,-.114},{.376,-.108},{.286,-.122}});
					Plate(4,Side*.077,X,Z,.003,{{.348,-.069},{.414,-.071},{.46,-.102},{.397,-.079}});
					for (int32 V=JawStart; V<Brow.MaxVertexID(); ++V)
					{
						FVector P=Brow.GetVertex(V);
						P.Y*=1.-.59*FMath::SmoothStep(.377,.483,P.X/L);
						Brow.SetVertex(V,P);
					}
				}
				First[0]=H->GetMeshRef().MaxVertexID();
				First[2]=W->GetMeshRef().MaxVertexID();
			}
			if (!Heavy)
			{
				// Fair the keel into the lower neck below the window courses.
				Body(2,0,{{.224,.005,.004,-.086},{.29,.021,.01,-.091},
					{.36,.031,.013,-.107},{.424,.022,.009,-.124},{.487,.005,.003,-.139}});
				First[0]=H->GetMeshRef().MaxVertexID();
			}

			if (!Heavy)
			{
				// Tuck the narrow ends of the cheek and jaw into the prow.
				const int32 FirstBrow=H->GetMeshRef().MaxVertexID();
				for (double S : {-1.,1.})
				{
					Plate(2,Y*(S*.044),X,Z,.014,{{.285,.065},{.316,.077},{.408,.023},{.438,-.013},{.37,.014},{.312,.04}});
					Plate(3,Y*(S*.051),X,Z,.004,{{.302,.064},{.328,.063},{.408,.018},{.38,.027}});
					Plate(2,Y*(S*.031),X,Z,.012,{{.344,-.061},{.399,-.074},{.478,-.129},{.422,-.108}});
				}
				auto& BrowMesh=H->GetMeshRef();
				for (int32 V=FirstBrow; V<BrowMesh.MaxVertexID(); ++V)
				{
					FVector P=BrowMesh.GetVertex(V);
					const double XPos=P.X/L;
					const bool Jaw=P.Z<-.05*L;
					const double End=Jaw?FMath::SmoothStep(.382,.478,XPos):FMath::SmoothStep(.347,.442,XPos);
					P.Y*=.95-.68*End;
					P.X-=L*End*(Jaw?.011:.009);
					BrowMesh.SetVertex(V,P);
				}
				First[0]=H->GetMeshRef().MaxVertexID();
			}

			// Place the aft rows on the opposite side by turning the window
			// rows half a revolution. The same curved deck layout serves both ends.
			const TArray<FStation> Stern={
				{-.158,.028,.027,-.41},{-.139,.05,.067,-.415},{-.115,.055,.077,-.419},
				{-.091,.054,.078,-.428},{-.059,.047,.07,-.441},{-.028,.041,.06,-.45},
				{0,.04,.056,-.453},{.032,.043,.063,-.449},{.06,.049,.072,-.44},
				{.092,.054,.08,-.428},{.115,.056,.076,-.42},{.144,.052,.062,-.412},{.16,.03,.021,-.404}};
			Loft(H,0,{},Vertical,Stern,64);
			for (int I=0; I<3; ++I)
			{
				Row(Stern,3,.26+.21*I,-72,72,2,3+I,UE_DOUBLE_PI);
				Row(Stern,9,.18+.27*I,-70,70,2,5+I,UE_DOUBLE_PI);
			}

			if (!Heavy)
			{
				// Lit observation decks on the inside of the aft bridge.
				for (int Deck : {4,5,6,7,8})
				{
					Row(Stern,Deck,.26,-46,46,3,Deck);
					Row(Stern,Deck,.58,-46,46,3,Deck+2);
				}
				Body(2,0,{{-.495,.010,.008,.076},{-.484,.019,.016,.103},
					{-.446,.022,.018,.136},{-.394,.017,.012,.161},{-.33,.009,.006,.168}});
			}

			// Taper the spine into the feather roots and layer the aft observation cap.
			Body(2,0,{{-.475,.009,.015,.122},{-.441,.042,.023,.14},{-.399,.058,.026,.148},
				{-.344,.045,.019,.158},{-.254,.019,.009,.164},{-.213,.004,.003,.161}});
			Body(0,0,{{-.45,.013,.009,.156},{-.414,.038,.017,.166},
				{-.375,.041,.016,.169},{-.302,.009,.004,.171}});
			// Raised tapered sensor spine and narrow stepped cap.
			Body(2,0,{{-.444,.008,.004,.17},{-.412,.022,.008,.182},
				{-.376,.024,.008,.184},{-.339,.017,.006,.18},{-.314,.006,.004,.174}});
			Body(3,0,{{-.431,.006,.003,.18},{-.401,.012,.004,.189},
				{-.374,.013,.004,.19},{-.338,.005,.002,.185}});
			Body(0,0,{{-.406,.003,.002,.192},{-.392,.008,.003,.194},{-.35,.002,.001,.189}});
			Body(2,0,{{-.469,.009,.011,-.129},{-.422,.043,.016,-.145},
				{-.348,.035,.013,-.155},{-.28,.012,.004,-.163}});

			// A shadowed shutter between two projecting lips. The doors are visual only.
			Body(2,0,{{-.496,.036,.025,.053},{-.473,.06,.036,.058},{-.442,.054,.028,.068}});
			Panel(1,{-.497,0,.053},{.003,.066,.033});
			for (int I=-3; I<=3; ++I)
			{
				Panel(2,{-.4985,0,.053+I*.0037},{.0018,.055,.0028});
			}
			Panel(0,{-.499,0,.053},{.0015,.0016,.025});
			Light(W,{-.499,0,.038},{.0016,.057,.0013});
			Body(3,0,{{-.5,.033,.002,.071},{-.486,.049,.006,.075},{-.464,.052,.008,.079}});
			Body(0,0,{{-.5,.033,.002,.035},{-.482,.052,.006,.032},{-.469,.053,.01,.028}});
			for (double S : {-1.,1.})
			{
				if (!Heavy)
				{
					// Tapered ribs tie the bay to the upper and lower gallery lips.
					Loft(H,2,Y*(S*.038),Vertical,{{-.134,.006,.006,-.44},{-.081,.011,.010,-.478},
						{-.016,.008,.009,-.489},{.044,.007,.009,-.489},{.093,.012,.012,-.476},
						{.143,.009,.006,-.433}},8);
					// Recessed banks flanking the aft shutter.
					Panel(1,{-.499,S*.044,.053},{.002,.015,.027});
					for (int J=0; J<5; ++J)
					{
						Panel(2,{-.5,S*.044,.043+.005*J},{.001,.013,.0015});
						Light(W,{-.5002,S*.044,.045+.005*J},{.001,.008,.001});
					}
				}
				// Splayed buttresses hold the gallery above the split drive bank.
				Loft(H,2,Y*(S*.048),Vertical,{
					{-.112,.009,.009,-.449},{-.083,.016,.018,-.463},
					{-.034,.021,.021,-.468},{.027,.022,.02,-.469},
					{.076,.016,.018,-.458},{.097,.008,.01,-.441}},24);
				Body(1,S*.026,{{-.497,.018,.009,-.014},{-.488,.023,.02,-.014},{-.463,.019,.027,-.012}});
				Panel(1,{-.497,S*.026,-.014},{.002,.035,.017});
				for (int I=-3; I<=3; ++I)
				{
					Light(G,{-.498,S*.026+I*.0044,-.014},{.0016,.0032,.007-.0004*FMath::Abs(I)});
				}
				for (double D : {-1.,1.})
				{
					Panel(0,{-.495,S*.026,-.014+D*.009},{.009,.034,.003},FRotator(D*16,0,0));
				}
				Body(0,S*.05,{{-.481,.005,.008,.056},{-.467,.013,.022,.061},{-.432,.017,.024,.064}});
				Body(2,S*.045,{{-.455,.005,.007,.141},{-.401,.019,.016,.155},{-.334,.011,.009,.16}});
				// The vent fins follow the changing height of the dorsal housing.
				Body(1,S*.046,{{-.436,.007,.005,.161},{-.405,.015,.006,.171},
					{-.372,.013,.006,.17},{-.35,.004,.003,.166}});
				for (int J=0; J<9; ++J)
				{
					const double A=-.428+.008*J;
					const double Top=.177-.007*FMath::Square((A+.394)/.037);
					Panel(J==0?4:3,{A,S*.047,Top},{.003,.021,.005},FRotator(0,S*21,0));
				}
				for (int J=0; J<5; ++J)
				{
					Panel(2,{-.48+.001*J,S*.02,-.044-.004*J},{.014,.029,.0023},FRotator(15,0,0));
				}

				// A stepped bezel around the shutter carries the approach markers.
				for (int J=0; J<4; ++J)
				{
					const FVector ApproachLamp(-.499,S*.031,.042+.005*J);
					Panel(0,ApproachLamp,{.002,.004,.004});
					Light(W,ApproachLamp-X*.001,{.001,.0016,.0011});
				}
				Body(3,S*.016,{{-.499,.002,.002,.029},{-.493,.005,.003,.025},{-.485,.003,.004,.018}});
				// Lamps sit on the bay cheeks and the inner face of the stern.
				const FVector Bay(-.5002,S*.036,.064);
				Panel(2,Bay+X*.004,{.01,.007,.009});
				Light(W,Bay-X*.001,{.0015,.004,.003});
				Floods.Emplace(Bay*L,FVector(-.499,S*.012,.05)*L,L*.021,9.f);
				FitFlood(Tail);
				const FVector Root(-.397,S*.049,.077);
				Body(2,S*.049,{{-.439,.009,.007,.082},{-.414,.013,.011,.08},{-.397,.005,.005,.077}});
				Light(W,Root,{.002,.006,.003});
				auto& Wash=Floods.Emplace_GetRef(Root*L,FVector(-.34,S*.109,Rise*.94-.019)*L,L*.065,10.f);
				Wash.Color=FLinearColor(.55f,1.f,.82f);
				FitFlood(Tail);
				FitSection(Tail);
				const FVector Bow(.389,S*.118,.05);
				Body(2,S*.105,{{.362,.003,.004,.057},{.383,.014,.009,.051},{.396,.01,.005,.046}});
				Panel(2,Bow-Y*(S*.003),{.013,.009,.007},FRotator(-18,0,0));
				Light(W,Bow+Y*(S*.002),{.006,.002,.002});
				auto& BrowLight=Floods.Emplace_GetRef(Bow*L,FVector(.421,S*.07,.061)*L,L*.039,10.f);
				BrowLight.Color=FLinearColor(.73f,.92f,1.f);
				FitFlood(Prow);
				FitSection(Prow);
			}

			// Use equal angular steps along the arch to keep the tight bends at
			// the engine saddles smooth. The lower wing has a shorter chord.
			const int32 WingStart=H->GetMeshRef().MaxVertexID();
			const FQuat Lateral=FRotator(0,90,0).Quaternion();
			TArray<FVector2D> Foil,Blade;
			for (int J=0; J<32; ++J)
			{
				const double Angle=J*UE_DOUBLE_PI/16.;
				Foil.Emplace(FMath::Cos(Angle),FMath::Sin(Angle));
				if (J%4==0) { Blade.Add(Foil.Last()); }
			}
			for (double Face : {-1.,1.})
			{
				// Each feather follows the local slope of the elliptic section.
				// End the shafts at different spans and draw the tips aft.
				auto Ribbon=[&](int Slot,double Root,double Width,double End,double Height,double Offset,double Surface=1.)
				{
					const bool Cover=Height>0;
					TArray<FTransform> Path;
					const int32 Stride=!Heavy && Cover && Width>.025 && Surface>0.?2:1;
					for (int J=-36; J<=36; J+=Stride)
					{
						const double V=double(J)/36.;
						const double A=1.51*End*V;
						const double T=FMath::Sin(A);
						const double U=T*T;
						const double Crest=FMath::Cos(A);
						double Front=.314-.299*U-.056*FMath::Square(FMath::Sin(T*UE_DOUBLE_PI))-(Face<0?.031:0.);
						double Rear=-.475+.222*U+(Face<0?.023:0.)-(Heavy?.082*U:0.);
						double Mid=Face*Rise*Crest;
						double Ht=(Face>0?.026:.022)*(.48+.52*Crest);
						if (Heavy)
						{
							// A recessed shoulder steps forward to meet the paired drives.
							const double Shoulder=FMath::SmoothStep(.24,.68,U);
							Front-=.115*FMath::Sin(UE_DOUBLE_PI*U);
							Front+=.073*Shoulder;
							Rear+=.082*Shoulder;
							Ht*=1.19;
						}
						else
						{
							// Narrow neck, concave leading edge and swept trailing edge.
							// Hold the inner arch clear until the turn into the saddle.
							const double Neck=FMath::Exp(-U/.015);
							Front=.016+.070*U*U+(.312-(Face<0?.014:0.))*Neck;
							Rear=-.475+.386*(FMath::Sqrt(U+.004)-.063)+(Face<0?.014:0.);
							// The crown rises more steeply than the shallower keel.
							// Ease both into the engine rails without a vertical corner.
							const double Arch=Face>0
								? .118*FMath::Sqrt(1.-.90*U)-.023*FMath::Pow(U,10.)
								: .096*FMath::Sqrt(1.-.61*U)-.043*FMath::Pow(U,8.);
							Mid=Face*(Arch+.15*(Rise-.142)*Crest);
							Ht=(Face>0?.019:.013)*(.5+.5*Crest);
							// Build inwards, holding the outer crown fixed. Keep room for
							// the cover ribs and the straight flight corridor at the bend.
							const double Depth=FMath::Max(0.,Arch-Ht-.065);
							Ht+=Depth*.48;
							Mid-=Face*Depth*.48;
						}
						const double Chord=Front-Rear;
						// Fan the feather shafts aft at the shoulder. Keep the same
						// mapping for each raised shaft and its underlying cover.
						const double Sweep=Heavy?.061:.042+.125*Root*(1.-Root)+.024*Root;
						// Fan adjacent vanes together at the tips without changing
						// their order, then taper sharply at each individual end.
						const double Fan=Heavy?0.:.115*(Root-.54)*FMath::Sin(UE_DOUBLE_PI*U);
						const double F=Root-(Cover?Sweep*U+Fan:0.);
						const double Section=FMath::Sqrt(1.-FMath::Square(2.*F-1.));
						const double Lift=Cover?Face*Surface*(Ht*Section+Offset):0.;
						const double Fade=Cover?1.-.965*FMath::Pow(FMath::Abs(V),Heavy?5.:3.+4.*Root):1.;
						const double Pitch=Cover?FMath::Atan2(Face*Surface*Ht*(2.-4.*F),Section*Chord):0.;
						const FQuat Q=FQuat(Y,-Pitch)*Lateral;
						Path.Emplace(Q,FVector(Rear+Chord*F,T*Span,Mid+Lift)*L,
							FVector(1,Chord*Width*.5*Fade*L,(Cover?Height*(.35+.65*Fade):Ht)*L));
					}
					CurrentMaterialID()=Slot;
					PF::AppendSweepPolygon(H,Opts(),FTransform::Identity,Cover?Blade:Foil,Path);
				};
				Ribbon(0,.5,1.,1.,0.,0.);
				// Only the closed secondary sweeps can be dropped at distance.
				// The structural foil above remains continuous across the span.
				TArray<FVector2D> Shafts;
				const int Feathers=Heavy?Count:Count+5;
				for (int J=0; J<Feathers; ++J)
				{
					const double Fraction=double(J)/(Feathers-1);
					const double F=.112+.808*(Heavy?Fraction:Fraction+.038*FMath::Sin(2.*UE_DOUBLE_PI*Fraction));
					const double Tip=R.FRandRange(.795f,.842f)+.145*FMath::Sin((J+1.)*UE_DOUBLE_PI/(Feathers+1))-.034*(J%3);
					const double Width=R.FRandRange(.68f,.86f)/Feathers;
					if (Heavy)
					{
						// Overlapping broad courses with recessed joints at the tips.
						const double Reach=Tip-(J%2?.095:.012);
						Ribbon(J%3==1?2:0,F,Width,Reach,.005,.0003);
						Shafts.Emplace(F,Reach);
					}
					else
					{
						const double Spacing=1.+.23*FMath::Cos(2.*UE_DOUBLE_PI*Fraction);
						const double Reach=Tip-(J%3==1?.115:J%3==2?.052:0.);
						Ribbon(J%5==1?3:J%5==3?2:0,F,Width*Spacing,Reach,.0021,.0002);
						Shafts.Emplace(F,Reach);
					}
				}
				Ribbon(2,.962,.029,.99,.0021,0.);
				// Retain the broad feather color blocks at every distance.
				const int32 StartTrim=H->GetMeshRef().MaxTriangleID();
				for (int32 J=0; J<Shafts.Num(); ++J)
				{
					const FVector2D& Shaft=Shafts[J];
					if (J%3==0) { Ribbon(2,Shaft.X+.012,.003,Shaft.Y*.76,.0011,.0017); }
					Ribbon(2,Shaft.X-.015,.0045,Shaft.Y*.89,.0014,.0026);
				}
				// Slim ribs outline the inside of the open hull without closing it.
				for (int J=0; J<9; ++J)
				{
					Ribbon(J%3==0?2:0,.135+J*.096,Heavy?.023:.054,.915,.002,.0003,-1.);
				}
				if (FineRanges)
				{
					FineRanges->Emplace(StartTrim,H->GetMeshRef().MaxTriangleID());
				}
			}

			// Lower the spine at each end so every feather terminates inside
			// the neck or stern. Leave the clear midship passage untouched.
			if (!Heavy)
			{
				auto& ShellMesh=H->GetMeshRef();
				for (int32 V=WingStart; V<ShellMesh.MaxVertexID(); ++V)
				{
					FVector P=ShellMesh.GetVertex(V);
					const double Along=P.X/L;
					const double End=FMath::SmoothStep(.11,.30,Along)+FMath::SmoothStep(.27,.47,-Along);
					P.Z*=1.-(P.Z>0?.24:.12)*End;
					ShellMesh.SetVertex(V,P);
				}
			}

			// Start a fresh range after the wings. Advance the engines to the
			// shoulder and carry the formation lights with their housings.
			for (int32 I=0; I<3; ++I) { First[I]=Parts[I]->GetMeshRef().MaxVertexID(); }
			for (double S : {-1.,1.})
			{
				const double B=S*Span;
				const FVector Base(0,B,0);
				if (Heavy)
				{
					// Two load-bearing ridges cross the upper shell and end in split fins.
					const double Rail=S*Span*.4;
					// Layered shoulder plates follow the high point of the rail.
					for (int J=0; J<6; ++J)
					{
						const double A=-.316+.061*J;
						const double Arch=.193-.016*FMath::Square((A+.176)/.18);
						Plate(J%3==0?3:0,Y*Rail+X*A+Z*Arch,X,Y*S,.012,
							{{-.037,-.021},{.009,-.033},{.036,-.018},{.019,.027},{-.044,.042},{-.023,.012}});
						if (J==1 || J==4)
						{
							Plate(4,Y*Rail+X*A+Z*(Arch+.006),X,Y*S,.003,
								{{.015,-.022},{.021,-.017},{.003,.024},{-.006,.026}});
						}
					}
					Body(2,Rail,{{-.448,.008,.011,.14},{-.357,.038,.035,.151},
						{-.182,.056,.042,.145},{.042,.047,.034,.141},{.176,.009,.012,.121}});
					Body(3,Rail,{{-.402,.005,.009,.172},{-.237,.027,.018,.177},{.112,.009,.006,.148}});
					Plate(2,Y*Rail,X,Z,.019,{{-.414,.162},{-.421,.239},{-.386,.234},{-.212,.171}});
					Plate(4,Y*Rail,X,Z,.021,{{-.407,.212},{-.408,.219},{-.38,.215},{-.287,.178}});
					for (int J=0; J<14; ++J)
					{
						const double At=-.24+.012*J;
						const double Edge=At<-.182 ? FMath::Lerp(.038,.056,(At+.357)/.175) :
							FMath::Lerp(.056,.047,(At+.182)/.224);
						if (J%5!=4) { SlonkGlass::PaneAt(L,W,{At,Rail+S*Edge,.15},{.0028,.002,.00125}); }
					}
					// The carrier ends in two separated drive housings at each
					// wingtip. A swept saddle joins them to both structural foils.
					const double Stagger=.038+.009*(Count-7);
					// Two inclined roots carry the engines, with open space
					// between them instead of one continuous center housing.
					for (double Mount : {-.205,-.025})
					{
						Loft(H,2,Y*B,Vertical,{{-.061,.045,.019,Mount-Stagger},
							{-.022,.022,.024,Mount-.014},{.022,.022,.024,Mount+.014},
							{.061,.045,.019,Mount+Stagger}},8);
					}
					for (double D : {-1.,1.})
					{
						const double ZDrive=D*.062;
						const double Offset=D*Stagger;
						const FVector Hub(Offset,B,ZDrive);
						Loft(H,0,Hub,FQuat::Identity,{{-.381,.013,.013,0},{-.353,.024,.024,0},
							{-.224,.039,.032,0},{-.066,.043,.034,0},{.062,.032,.029,0},
							{.112,.023,.019,0},{.123,.017,.014,0}},8);
						Plate(2,Hub+Z*(D*.027),X,Y*S,.014,{{-.338,-.009},{-.158,-.028},
							{.106,-.007},{.059,.022},{-.197,.029},{-.305,.012}});
						Loft(H,1,Hub,FQuat::Identity,{{-.33,.009,.008,S*.023},
							{-.224,.009,.016,S*.036},{-.064,.009,.019,S*.039},
							{.058,.008,.014,S*.03},{.108,.004,.006,S*.023}},8);
						// Match the outer edge of the octagonal channel at each grille.
						for (int J=0; J<19; ++J)
						{
							const double A=-.294+.02*J;
							const double Out=.009+(A<-.224?FMath::Lerp(.023,.036,(A+.33)/.106):
								A<-.064?FMath::Lerp(.036,.039,(A+.224)/.16):
								A<.058?FMath::Lerp(.039,.03,(A+.064)/.122):
								FMath::Lerp(.03,.023,(A-.058)/.05));
							Light(G,Hub+FVector(A,S*Out,0),{J%5==4?.007:.016,.004,.005});
						}
						for (double End : {-1.,1.})
						{
							const FVector Cap=Hub+X*(End>0?.123:-.381);
							Panel(1,Cap,{.006,.034,.025});
							Light(G,Cap+X*(End*.003),{.002,.025,.01});
						}
					}
					Lamps.Emplace(FVector(-.205,B+S*.024,0)*L,URunningLightsComponent::FormationAmber(),
						ERunningLightMode::Blink,2.7f,0.f,.001f*L);
					continue;
				}
				// Narrow tail, a pinched forward intake and two curved outer rails.
				Body(0,B,{{-.331,.004,.006,0},{-.303,.014,.014,0},{-.261,.022,.022,0},
					{-.211,.029,.029,0},{-.136,.034,.032,0},{-.061,.033,.033,.001},
					{-.006,.027,.026,.002},{.027,.018,.018,.002},{.045,.008,.007,0}});
				for (double D : {-1.,1.})
				{
					Body(2,B-S*.009,{{-.289,.004,.004,D*.011},{-.225,.025,.012,D*.023},
						{-.147,.036,.016,D*.032},{-.072,.035,.014,D*.035},{-.013,.024,.012,D*.025},{.021,.006,.005,D*.012}});
					Body(3,B+S*.006,{{-.254,.004,.004,D*.021},{-.17,.015,.006,D*.041},
						{-.083,.019,.006,D*.044},{-.035,.008,.004,D*.036}});
				}
				// In profile these concentric channels arc back into the nacelle.
				auto Channel=[&](UDynamicMesh* Mesh,int Slot,double Out,double Height,double Depth,double Start,double End)
				{
					TArray<FStation> Rows;
					for (int J=0; J<=20; ++J)
					{
						const double T=J*.05;
						const double A=FMath::Lerp(Start,End,T);
						const double Arc=1.-FMath::Square((A+.119)/.156);
						const double Scale=.12+.88*FMath::Sin(UE_DOUBLE_PI*T);
						Rows.Add({A,Depth,Height*Scale,S*(.019+.016*Arc+Out)});
					}
					Loft(Mesh,Slot,Base,FQuat::Identity,Rows,12);
				};
				Channel(H,1,0,.018,.005,-.273,.029);
				{
					// Chined nacelle shoulders with a clipped intake and swept
					// trailing corners. The center stays open for the louver bank.
					for (double D : {-1.,1.})
					{
						Plate(0,Y*B+Z*(D*.016),X,Y*S,.017,{{-.325,-.012},{-.305,-.025},{-.091,-.029},{.052,-.012},
							{.041,.017},{-.028,.031},{-.22,.031},{-.309,.016}});
						Plate(2,Y*(B+S*.015),X,Z,.022,{{-.323,D*.009},{-.246,D*.035},{-.071,D*.042},
							{.052,D*.017},{.003,D*.015},{-.132,D*.025},{-.24,D*.021}});
					}
					// Armored cheeks enclose a dark louvered side channel. The
					// engine apertures are visible from inside the arch as well.
					for (double D : {-1.,1.})
					{
						Body(2,B+S*.018,{{-.289,.006,.005,D*.012},{-.222,.016,.009,D*.022},
							{-.12,.022,.011,D*.026},{-.032,.017,.008,D*.018},{.025,.006,.005,D*.011}});
					}
					Channel(G,0,.0049,.0021,.0015,-.25,-.194);
					Channel(G,0,.0049,.0023,.0015,-.054,.012);
					Body(0,B,{{-.328,.014,.014,0},{-.311,.020,.021,0},{-.278,.024,.024,0},{-.228,.028,.026,0}});
					Body(1,B,{{-.331,.012,.011,0},{-.327,.016,.016,0},{-.322,.014,.013,0}});
					Light(G,{-.331,B,0},{.002,.022,.009});
					Body(0,B,{{-.025,.026,.023,0},{.014,.024,.021,0},{.039,.020,.018,0},{.046,.015,.014,0}});
					for (double Side : {-1.,1.})
					{
						Panel(1,{.024,B+Side*.021,0},{.033,.004,.017});
						Light(G,{.032,B+Side*.023,0},{.012,.002,.011});
						Light(G,{-.294,B+Side*.021,0},{.019,.003,.008});
					}
				}
				for (int I=0; I<18; ++I)
				{
					const double A=-.231+.013*I;
					const double Arc=1.-FMath::Square((A+.119)/.156);
					Panel(2,{A,B+S*(.024+.016*Arc),0},{.0013,.0038,.018*Arc},FRotator(29,0,0));
				}
				for (int I=0; I<8; ++I)
				{
					const double A=-.215+.018*I;
					for (double D : {-1.,1.})
					{
						Panel(2,{A,B+S*.021,D*(.025+I*.001)},{.003,.006,.011},FRotator(28*D,0,0));
					}
				}
				Body(1,B,{{.032,.016,.012,0},{.043,.012,.011,0},{.047,.007,.007,0}});
				Light(G,{.047,B,0},FVector(.003,.024,.015));
				// A small cast boss above the aft grille. The old lamp sat inside
				// the later armored cheek and was invisible from outside.
				Panel(2,{-.294,B+S*.0225,.0066},{.0015,.003,.0016});
				Lamps.Emplace(FVector(-.294,B+S*.024,.0066)*L,URunningLightsComponent::FormationAmber(),
					ERunningLightMode::Blink,2.7f,0.f,.001f*L);
				auto Drive=[B](FVector P)
				{
					// Cant the front and rear faces, flatten the long runs
					// and retain a hard break at each end of the channel.
					const double Nose=FMath::SmoothStep(-.09,.04,P.X);
					const double Aft=FMath::SmoothStep(.21,.33,-P.X);
					const double Rake=(Nose-.68*Aft)*(.70*P.Z-.47*FMath::Abs(P.Y-B));
					return FVector(.159+.91*P.X+Rake,B+.84*(P.Y-B),.92*P.Z);
				};
				FitSection(Drive);
				Lamps.Last().LocalPosition=Drive(Lamps.Last().LocalPosition/L)*L;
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
					const double Sweep=FMath::Abs(T);
					const double Arch=1.-.95*Sweep*Sweep;
					double Fore=.246-.407*Sweep+.115*FMath::Sin(UE_DOUBLE_PI*Sweep);
					// Two trailing lobes straddle a deep centerline notch.
					const double Fork=1.-FMath::SmoothStep(0.,.235,FMath::Abs(Sweep-.20));
					double Aft=-.142-.206*Sweep-.229*Fork;
					if (Lower)
					{
						Fore-=.124*(1.-Sweep);
						Aft+=.047;
					}
					const double Center=Side*Rise*1.24*Arch;
					const double Half=.024*(1.-.56*T*T);
					const double F=Start+Width*.5;
					// Ease the feather courses toward a smooth leading edge.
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
				Shell(J%5==1?3:0,.072+J*.85/Count,.78/Count,.0036);
				if (J==1 || J==Count-2) { Shell(2,.066+J*.85/Count,.009,.0031); }
			}
		}

		// Stormwing. Both fins share one rake and height for this hull.
		const double FinHeight=R.FRandRange(.157f,.205f);
		const double FinRake=R.FRandRange(.46f,.86f);
		Body(0,0,{{.006,.035,.024,.059},{.156,.092,.061,.042},{.289,.145,.074,.004},
			{.387,.129,.059,-.004},{.469,.053,.032,-.016},{.5,.014,.012,-.024}});
		Body(2,0,{{.003,.029,.018,-.069},{.136,.061,.02,-.05},{.306,.12,.037,-.029},{.401,.074,.024,-.03}});
		Body(4,0,{{.137,.009,.006,.092},{.231,.036,.009,.094},{.341,.013,.006,.066}});
		Body(3,0,{{.073,.014,.016,.081},{.234,.063,.031,.066},{.395,.045,.012,.046}});

		Body(2,0,{{-.283,.032,.026,.064},{-.20,.044,.037,.074},{-.024,.028,.027,.076},{.115,.014,.011,.08}});
		Light(G,{.499,0,-.023},{.003,.019,.007});

		for (double S : {-1.,1.})
		{
			// Cant the matched stabilizers out from the fork.
			const int32 TailStart=H->GetMeshRef().MaxVertexID();
			Body(0,S*.079,{{-.5,.008,.018,.01},{-.429,.031,.069,0},{-.376,.027,.078,0},{-.293,.011,.018,.06}});
			Light(G,{-.497,S*.079,.011},{.006,.014,.012});
			Plate(0,Y*(S*.079),X,Z,.024,{{-.481,.015},{-.45,.117},{-.347,.171},{-.391,.053}});
			Plate(4,Y*(S*.079),X,Z,.025,{{-.451,.096},{-.445,.108},{-.373,.145},{-.382,.131}});
			auto& HullMesh=H->GetMeshRef();
			for (int32 V=TailStart; V<HullMesh.MaxVertexID(); ++V)
			{
				FVector P=HullMesh.GetVertex(V);
				P.Y+=S*FinRake*FMath::Max(0.,P.Z-.064*L);
				P.Z+=((FinHeight-.171)/.107)*FMath::Max(0.,P.Z-.064*L);
				HullMesh.SetVertex(V,P);
			}
			Body(2,S*.092,{{-.338,.009,.013,.052},{-.23,.036,.031,.054},{-.03,.031,.027,.044},{.16,.01,.011,.019}});
			// Recessed propulsion channels are bounded above and below by the shell tips.
			const double B=S*Span;
			const double D=-.084;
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
			const double EyeX=.321;
			const double EyeY=.138;
			const double EyeZ=.006;
			const FVector Brow(EyeX,S*EyeY,EyeZ);
			Body(2,S*(EyeY-.012),{{EyeX-.084,.004,.009,EyeZ+.051},{EyeX-.038,.017,.024,EyeZ+.019},
				{EyeX,.021,.024,EyeZ},{EyeX+.055,.008,.01,EyeZ-.014}});
			// Sink the light strip into a sloped armored cheek, with a solid window reveal.
			const FRotator Cant(-13,0,0);
			const FVector Gallery=Brow+FVector(0,0,-.022);
			Panel(2,Gallery-Y*(S*.008),{.093,.031,.024},Cant);
			Panel(1,Gallery+Y*(S*.007),{.078,.003,.014},Cant);
			Panel(1,Brow+Y*(S*.009),{.065,.006,.014},FRotator(-17,0,0));
			Light(G,Brow+Y*(S*.012),{.049,.003,.005},FRotator(-17,0,0));
			Panel(4,Brow+Y*(S*.012)+Z*.01,{.063,.003,.0025},FRotator(-17,0,0));
			for (int Row=0; Row<2; ++Row)
			{
				for (int J=0; J<17; ++J)
				{
					if (J%6==5 || (J+Row*3)%7==0) { continue; }
					const double A=J*.004-.032;
					SlonkGlass::PaneAt(L,W,Gallery+Cant.RotateVector({A,S*.0088,(.5-Row)*.0056}),
						{.00145,.0016,.00125},Cant,false,Cant.RotateVector(Y*S));
				}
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
	for (const auto Class : {EStarshipClass::RomulanBirdOfPrey,EStarshipClass::RomulanStormwing,EStarshipClass::Dderidex,
		EStarshipClass::RomulanScout,EStarshipClass::RomulanEscort,EStarshipClass::RomulanHeavyWarbird})
	{
		TestFalse(TEXT("Separate from Starfleet"),SlonkDesign::IsFleetClass(Class));
		const bool Heavy=Class==EStarshipClass::RomulanHeavyWarbird;
		const bool Small=Class==EStarshipClass::RomulanScout || Class==EStarshipClass::RomulanEscort;
		const bool Large=SlonkDesign::IsWarbird(Class);
		TestTrue(TEXT("Romulan plating"),SlonkDesign::IsRomulan(Class) && SlonkDesign::UsesPlating(Class));
		const float L=Heavy?158000.f:Large?135300.f:Class==EStarshipClass::RomulanScout?9600.f:
			Class==EStarshipClass::RomulanEscort?24600.f:Class==EStarshipClass::RomulanBirdOfPrey?13100.f:34000.f;
		double Span=0;
		for (int Seed : {17,17,14,24})
		{
			auto* H=NewObject<UDynamicMesh>();
			auto* G=NewObject<UDynamicMesh>();
			auto* W=NewObject<UDynamicMesh>();
			TArray<FRunningLight> Lamps;
			TArray<FHullFloodlight> Floods;
			TArray<FIntPoint> Trim;
			SlonkDesign::BuildRomulan(Class,Seed,L,H,G,W,Lamps,Floods,&Trim);
			TestEqual(TEXT("Detail sweeps on both warbirds"),Trim.Num(),Large?2:0);
			int32 Last=0;
			for (const FIntPoint& Range : Trim)
			{
				TestTrue(TEXT("Disjoint wing detail ranges"),Range.X>Last && Range.Y>Range.X &&
					Range.Y<=H->GetMeshRef().MaxTriangleID());
				Last=Range.Y;
			}
			TestEqual(TEXT("Paired bay, wing and brow lights"),Floods.Num(),Large?6:Small?2:0);
			for (const auto& F : Floods)
			{
				const double Range=(F.TargetPosition-F.LampPosition).Size()/L;
				TestTrue(TEXT("Fixture throws stay local"),Range>.01 && Range<.14 && F.Lux<=10);
			}
			FBox Bounds(ForceInit);
			int Bad=0;
			const FBox Tunnel(FVector(-.27,-.21,-.058)*L,FVector(.11,.21,.058)*L);
			for (auto* Part : {H,G,W})
			{
				const auto& Mesh=Part->GetMeshRef();
				const auto* IDs=Mesh.Attributes()->GetMaterialID();
				const int HullSlots=Class==EStarshipClass::RomulanBirdOfPrey?6:5;
				const int RequiredSlots=Part==H?HullSlots:1;
				int Mask=0;
				for (int T : Mesh.TriangleIndicesItr())
				{
					const int Slot=IDs->GetValue(T);
					if (!(Mesh.GetTriArea(T)>.001) || Slot<0 || Slot>=RequiredSlots) { ++Bad; }
					else { Mask|=1<<Slot; }
					if (Large)
					{
						FBox Box(ForceInit);
						const auto Tri=Mesh.GetTriangle(T);
						for (int V : {Tri.A,Tri.B,Tri.C}) { Box+=Mesh.GetVertex(V); }
						if (Box.Intersect(Tunnel)) { ++Bad; }
					}
				}
				TestEqual(TEXT("Material coverage"),Mask,(1<<RequiredSlots)-1);
				for (int V : Mesh.VertexIndicesItr()) { Bounds+=Mesh.GetVertex(V); }
			}
			if (Large)
			{
				if (!Heavy)
				{
					const FVector Size=Bounds.GetSize()/L;
					TestTrue(TEXT("Warbird proportions"),Size.Y>.60 && Size.Y<.66 && Size.Z>.25 && Size.Z<.30);
					FBox InnerDecks(ForceInit);
					const auto& Decks=W->GetMeshRef();
					for (int V : Decks.VertexIndicesItr())
					{
						const FVector P=Decks.GetVertex(V)/L;
						if (P.X<-.30 && P.X>-.44 && FMath::Abs(P.Z)<.025) { InnerDecks+=P; }
					}
					TestTrue(TEXT("Inner stern galleries"),InnerDecks.IsValid && InnerDecks.GetSize().Z>.025);
					FBox TipBounds(ForceInit);
					const auto& Hull=H->GetMeshRef();
					for (int V : Hull.VertexIndicesItr())
					{
						const FVector Point=Hull.GetVertex(V)/L;
						if (Point.X>.496) { TipBounds+=Point; }
					}
					TestTrue(TEXT("Downturned prow"),TipBounds.IsValid && TipBounds.Max.Z<-.12);
				}
				const auto& Windows=W->GetMeshRef();
				FBox AftWindows(ForceInit);
				for (int V : Windows.VertexIndicesItr())
				{
					const FVector P=Windows.GetVertex(V)/L;
					if (P.X<-.36) { AftWindows+=P; }
				}
				TestTrue(TEXT("Aft decks above and below the bay"),AftWindows.IsValid &&
					AftWindows.Min.Z<(Heavy?-.066:-.033) && AftWindows.Max.Z>(Heavy?.093:.046) &&
					AftWindows.GetSize().Y>(Heavy?.12:.082));
				// The forehead slits must span both sides of the curved cap.
				// Map the shared loft heights through the standard prow fit.
				for (const double Height : {.0984,.1050,.1117})
				{
					FBox RowBounds(ForceInit);
					for (int V : Windows.VertexIndicesItr())
					{
						const FVector P=Windows.GetVertex(V)/L;
						if (P.X>0 && FMath::Abs(P.Z-(Heavy?Height:.78*Height-.017))<.002) { RowBounds+=P; }
					}
					TestTrue(TEXT("Forehead row wraps across the bow"),RowBounds.IsValid &&
						RowBounds.Min.Y<(Heavy?-.08:-.043) && RowBounds.Max.Y>(Heavy?.08:.043) &&
						RowBounds.GetSize().X>(Heavy?.055:.047));
				}
			}
			TestEqual(TEXT("Invalid triangles or blocked central opening"),Bad,0);
			TestTrue(TEXT("Length"),FMath::Abs(Bounds.GetSize().X-L)<.003*L);
			TestTrue(TEXT("Symmetric span"),FMath::Abs(Bounds.Min.Y+Bounds.Max.Y)<.2);
			if (Heavy)
			{
				TestTrue(TEXT("Heavy fins and shoulders"),Bounds.Max.Z>.23*L && Bounds.Max.Y>.43*L);
				uint32 Drives=0;
				const auto& Engines=G->GetMeshRef();
				for (int V : Engines.VertexIndicesItr())
				{
					const FVector P=Engines.GetVertex(V)/L;
					if (FMath::Abs(P.Y)>.39 && FMath::Abs(P.Z)>.045 && P.X>.04)
					{
						Drives|=1u<<((P.Y>0?2:0)+(P.Z>0?1:0));
					}
				}
				TestEqual(TEXT("Four separate heavy drive faces"),Drives,15u);
			}
			if (Class==EStarshipClass::RomulanScout)
			{
				TestTrue(TEXT("Wide, low survey arc"),Bounds.Max.Y>.64*L && Bounds.GetSize().Z<.24*L);
				for (const auto& Fixture : Lamps)
				{
					TestTrue(TEXT("Lamp follows short drooping drive"),Fixture.LocalPosition.Z<-.03*L &&
						FMath::Abs(Fixture.LocalPosition.Y)>.64*L);
				}
			}
			if (Class==EStarshipClass::RomulanEscort)
			{
				int32 Emitters=0;
				const auto& Glow=G->GetMeshRef();
				for (int V : Glow.VertexIndicesItr())
				{
					const FVector P=Glow.GetVertex(V)/L;
					if (P.X>.35 && FMath::Abs(P.Y)>.18) { Emitters|=P.Y>0?1:2; }
				}
				TestEqual(TEXT("Twin forward emitter fairings"),Emitters,3);
				TestTrue(TEXT("Compact armored escort"),Bounds.Max.Y<.39*L && Bounds.GetSize().Z>.29*L);
			}
			if (Class==EStarshipClass::RomulanStormwing)
			{
				int32 Fins=0;
				const auto& Hull=H->GetMeshRef();
				for (int V : Hull.VertexIndicesItr())
				{
					const FVector P=Hull.GetVertex(V)/L;
					if (P.X<-.3 && P.Z>.15 && FMath::Abs(P.Y)>.115) { Fins|=P.Y>0?1:2; }
				}
				TestEqual(TEXT("Two splayed aft fins"),Fins,3);
			}
			if (Class==EStarshipClass::RomulanBirdOfPrey)
			{
				FBox Collectors(ForceInit);
				const auto& Emission=G->GetMeshRef();
				for (int V : Emission.VertexIndicesItr())
				{
					const FVector P=Emission.GetVertex(V)/L;
					if (FMath::Abs(P.Y)>.55) { Collectors+=P; }
				}
				TestTrue(TEXT("Paired raised collectors near the bow"),Collectors.IsValid &&
					Collectors.Min.Z>.18 && Collectors.Min.X>.46 && Collectors.GetSize().Y>1.2);
				int32 PaintedTips=0;
				FBox TailEdge(ForceInit);
				for (int V : H->GetMeshRef().VertexIndicesItr())
				{
					const FVector P=H->GetMeshRef().GetVertex(V)/L;
					if (P.X<-.48) { TailEdge+=P; }
				}
				TestTrue(TEXT("Thin fan edge spanning both corners"),TailEdge.IsValid &&
					TailEdge.GetSize().Y>.45 && TailEdge.GetSize().Z<.02);
				const auto& Shell=H->GetMeshRef();
				const auto* IDs=Shell.Attributes()->GetMaterialID();
				for (int T : Shell.TriangleIndicesItr())
				{
					if (IDs->GetValue(T)!=4) { continue; }
					const FVector P=Shell.GetTriCentroid(T)/L;
					if (FMath::Abs(P.Y)>.50 && P.Z>.05) { PaintedTips|=P.Y>0?1:2; }
				}
				TestEqual(TEXT("Gold feathers on both raised wings"),PaintedTips,3);
				TestTrue(TEXT("Fan extends behind both engines"),Bounds.Min.X<-.49*L);
			}
			TestEqual(TEXT("Engine lights"),Lamps.Num(),2);
			if (Span>0.) { TestEqual(TEXT("Seed repeatability"),FMath::IsNearlyEqual(Span,Bounds.Max.Y,.01),Seed==17); }
			Span=Bounds.Max.Y;
		}
	}
	return true;
}
#endif
