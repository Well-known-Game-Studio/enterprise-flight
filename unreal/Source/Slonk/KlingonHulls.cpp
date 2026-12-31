#include "VesselDesign.h"
#include "MeshPrims.h"
#include "CabinGlass.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

namespace SlonkDesign
{
	using namespace SlonkMesh;

	void BuildKlingon(EStarshipClass Class, int32 Seed, float L, UDynamicMesh* H,
		UDynamicMesh* G, UDynamicMesh* W, TArray<FRunningLight>& Lamps, TArray<FHullFloodlight>& Floods,
		AProceduralStarship* Vessel)
	{
		TGuardValue<int32> Restore(CurrentMaterialID(),0);
		const int HullBegin=H->GetMeshRef().MaxVertexID();
		const int GlowBegin=G->GetMeshRef().MaxVertexID();
		const int WarmBegin=W->GetMeshRef().MaxVertexID();
		const int FloodBegin=Floods.Num();
		const bool Refit = IsKtinga(Class);
		const bool Flagship = Class == EStarshipClass::KtingaFlagship;
		FRandomStream R(Seed);
		const double Span = R.FRandRange(.318f,.345f);
		const double Drop = Refit ? .310 : .300;
		const double Neck = Refit ? .015 : .013;
		const int Ribs = R.RandRange(5,8);
		const double Tower = R.FRandRange(.085f,.098f);
		const FVector X = FVector::ForwardVector;
		const FVector Z = FVector::UpVector;

		// Slot 0 painted metal, 1 recess, 2 secondary paint, 3 livery, 4 bright alloy, 5 flagship lacquer.
		auto Block = [&](int Slot, FVector P, FVector Size, FRotator Rot=FRotator::ZeroRotator)
		{
			CurrentMaterialID() = Slot;
			Box(H,P*L,Size*L,Rot);
		};
		auto Port = [&](UDynamicMesh* M, FVector P, FVector Size, FRotator Rot=FRotator::ZeroRotator)
		{
			CurrentMaterialID() = 0;
			Box(M,P*L,Size*L,Rot);
		};
		struct FSection { double At, Width, Height, Lift; };
		auto Spine = [&](int Slot, FVector Origin, std::initializer_list<FSection> Stations)
		{
			CurrentMaterialID() = Slot;
			TArray<FTransform> Path;
			for (auto S : Stations)
			{
				Path.Emplace(FQuat::Identity,FVector(S.At,0,S.Lift)*L,FVector(1,S.Width*L,S.Height*L));
			}
			PF::AppendSweepPolygon(H,Opts(),FTransform(Origin*L),
				Scaled({{-.68,-1},{.68,-1},{1,-.47},{1,.42},{.64,1},{-.64,1},{-1,.42},{-1,-.47}},1,1),Path);
		};
		auto Turn = [&](int Slot, FVector P, bool Axial, std::initializer_list<FVector2D> Profile)
		{
			CurrentMaterialID() = Slot;
			const int First = H->GetMeshRef().MaxTriangleID();
			if (Axial) { RevolveX(H,P*L,Scaled(Profile,L,L),40); }
			else { RevolveZ(H,P*L,Scaled(Profile,L,L),48); }
			// The revolve primitive does not propagate the selected material in UE 5.8.
			auto& Mesh = H->GetMeshRef();
			Mesh.EnableAttributes();
			Mesh.Attributes()->EnableMaterialID();
			auto* IDs = Mesh.Attributes()->GetMaterialID();
			for (int T=First; T<Mesh.MaxTriangleID(); ++T) { IDs->SetValue(T,Slot); }
		};

		// The keel rises aft into a stepped dorsal citadel. The boom flares at both sockets.
		Spine(0,{},{{-.422,.078,.024,-.012},{-.39,.087,.042,-.006},
			{-.341,.097,.049,-.002},{-.284,.112,.050,0},
			{-.202,.117,.049,.004},{-.128,.066,.036,.012},{-.082,.033,.023,.018}});
		Spine(2,{},{{-.401,.069,.016,.034},{-.365,.084,.027,.036},
			{-.318,.088,.032,.036},{-.228,.068,.029,.036},{-.159,.035,.016,.036}});
		Spine(0,{},{{-.341,.053,.018,.066},{-.302,.061,Tower-.066,.066},{-.254,.048,.021,.066},{-.219,.03,.009,.064}});
		// Two deep impulse throats with separate grills, flared lips and central divider.
		Block(2,{-.417,0,-.012},{.012,.147,.032});
		Block(0,{-.424,0,-.012},{.009,.012,.035});
		for (double S : {-1.,1.})
		{
			const FVector Bank(-.424,S*.039,-.012);
			Block(1,Bank,{.005,.063,.025});
			for (double Hinge : {-1.,1.})
			{
				Block(0,Bank+FVector(-.002,0,Hinge*.014),{.014,.066,.006},FRotator(Hinge*13,0,0));
				Block(Flagship?3:4,Bank+FVector(-.008,0,Hinge*.014),{.002,.058,.002});
				Port(G,Bank+Z*(Hinge*.005)-X*.003,{.002,.055,.005});
			}
			const int Vanes=Refit?9:5;
			for (int I=0; I<=Vanes; ++I)
			{
				Block(2,Bank+FVector(-.0055,.056*(double(I)/Vanes-.5),0),{.006,.0018,.022});
			}
			Block(0,Bank+FVector(0,S*.032,0),{.013,.006,.028});
		}

		// The service keel encloses the ventral sensor, between the wing roots.
		Spine(2,{},{{-.398,.033,.006,-.033},{-.335,.074,.015,-.044},
			{-.256,.066,.018,-.045},{-.159,.029,.01,-.028},{-.114,.013,.006,-.011}});
		const FVector Belly(-.268,0,-.06);
		Turn(0,Belly,false,{{0,-.012},{.037,-.012},{.049,-.006},{.052,.003},{0,.008}});
		Turn(1,Belly,false,{{0,-.016},{.034,-.016},{.037,-.011},{0,-.009}});
		Turn(Flagship?3:4,Belly,false,{{.026,-.018},{.032,-.018},{.033,-.015},{.026,-.015}});
		Turn(0,Belly,false,{{0,-.023},{.016,-.022},{.025,-.018},{.026,-.014},{0,-.013}});
		if (Refit)
		{
			for (int I=0; I<12; ++I)
			{
				const FRotator Radial(0,I*30.,0);
				Block(I%3?2:4,Belly+Radial.RotateVector({.041,0,-.01}),{.012,.006,.004},FRotator(24,I*30.,0));
			}
			for (int I=0; I<6; ++I)
			{
				Block(0,{-.381+I*.01,0,-.043-I*.003},{.007,.058,.008},FRotator(-15,0,0));
			}
		}
		// Narrow service trunk along the lower edge of the command boom.
		Spine(2,{},{{-.118,.016,.006,-.005},{-.044,.013,.005,.003},
			{.218,.011,.005,.004},{.316,.018,.009,-.001}});
		// Shuttered aft bay above the engine bank, flanked by beacon housings.
		Spine(0,{},{{-.408,.055,.018,.035},{-.39,.063,.02,.036},{-.352,.067,.019,.037}});
		Block(1,{-.409,0,.037},{.007,.093,.028});
		for (int I=-2; I<=2; ++I)
		{
			Block(2,{-.413,0,.037+.005*I},{.003,.083,.0035});
		}
		// Flared cheeks and a projecting brow above the recessed service bay.
		for (double Side : {-1.,1.})
		{
			Spine(2,{0,Side*.057,.034},{{-.421,.006,.017,0},{-.396,.012,.022,0},{-.356,.015,.021,0}});
			Block(1,{-.411,Side*.056,.035},{.022,.013,.020});
			Port(W,{-.4225,Side*.056,.035},{.002,.008,.003});
		}
		Block(0,{-.403,0,.054},{.036,.108,.005});
		// Raised radiator deck, armored sensor turret and paired service galleries.
		Spine(2,{},{{-.364,.046,.007,.066},{-.326,.052,.011,.073},
			{-.27,.039,.009,Tower-.009},{-.202,.019,.005,.064}});
		if (Refit)
		{
			const FVector Turret(-.303,0,Tower);
			Block(1,Turret-Z*.003,{.052,.059,.011});
			Block(0,Turret+Z*.003,{.046,.052,.005});
			Turn(2,Turret,false,{{0,.005},{.021,.005},{.019,.009},{.016,.011},{0,.011}});
			Turn(1,Turret,false,{{0,.01},{.016,.01},{.016,.014},{0,.014}});
			Turn(Flagship?3:4,Turret,false,{{0,.013},{.018,.013},{.015,.015},{0,.015}});
			Turn(0,Turret,false,{{0,.014},{.013,.014},{.01,.018},{0,.019}});
			Spine(0,{},{{-.275,.021,.004,Tower-.002},{-.254,.017,.006,.086},{-.207,.011,.004,.069}});
			for (int I=0; I<6; ++I)
			{
				Block(2,{-.258+.008*I,0,.092-.0027*I},{.004,.022,.003},FRotator(-19,0,0));
			}
			for (double S : {-1.,1.})
			{
				const FVector Rail(0,S*.043,0);
				Spine(2,Rail,{{-.356,.007,.004,.073},{-.325,.014,.008,.08},
					{-.278,.012,.009,.082},{-.241,.006,.006,.071}});
				Block(1,{-.3,S*.044,.089},{.066,.014,.004});
				for (int I=0; I<11; ++I)
				{
					Block(Flagship && I%5==0?3:4,{-.33+.006*I,S*.044,.091},{.0025,.015,.003},FRotator(-24,0,0));
				}
				Spine(0,{0,S*.079,0},{{-.383,.006,.005,.044},{-.342,.017,.013,.049},
					{-.25,.015,.009,.05},{-.211,.007,.004,.046}});
				Block(1,{-.364,S*.057,.061},{.032,.015,.009},FRotator(31,0,0));
				for (int I=0; I<5; ++I)
				{
					Block(4,{-.376+.006*I,S*.057,.059+.0036*I},{.002,.015,.004},FRotator(31,0,0));
				}
				CurrentMaterialID()=Flagship?3:4;
				CylinderBetween(H,FVector(-.338,S*.091,.058)*L,FVector(-.254,S*.091,.055)*L,.0016*L,8);
			}
		}
		// Carry the service trunk and the side ports on a tapered boom.
		auto BoomWidth=[&](double A)
		{
			return FMath::Lerp(.032,Neck,FMath::Clamp((A+.055)/.305,0.,1.));
		};
		Spine(0,{},{{-.135,.057,.029,.024},{-.067,.049,.022,.021},{-.038,BoomWidth(-.038),.018,.021},
			{.25,Neck,.014,.019},{.30,.021,.018,.018},{.354,.038,.024,.014}});
		Spine(2,{},{{-.096,.013,.006,.038},{-.062,.012,.005,.039},{.25,.009,.004,.034},{.32,.015,.008,.032}});
		for (double A : {-.054,.239,.261})
		{
			const double Half=BoomWidth(A)+.003;
			Spine(2,{},{{A-.004,Half,.018,.02},{A+.003,Half,.017,.02}});
		}

		// The rounded lower pod sits below a separate fan-shaped command deck.
		const FVector Head(.408,0,0);
		Turn(0,Head,false,{{0,-.081},{.023,-.08},{.041,-.074},{.053,-.065},{.065,-.05},
			{.071,-.031},{.072,-.015},{.067,-.008},{.068,.002},{.058,.011},{0,.011}});
		// Each station gives the longitudinal position and half-beam. Both rim
		// courses follow the same curved front and straight, diverging sides.
		const double Beam=Refit?.105:.111;
		const FVector2D Fan[]={{.291,.018},{.31,.029},{.392,.078},{.444,Beam},
			{.453,Beam*.99},{.469,Beam*.87},{.482,Beam*.69},{.492,Beam*.46},
			{.497,Beam*.26},{.4985,Beam*.11}};
		auto Cap=[&](int Slot,double Depth,double HalfHeight,double Scale)
		{
			CurrentMaterialID()=Slot;
			TArray<FTransform> Path;
			for (const auto& Station : Fan)
			{
				Path.Emplace(FQuat::Identity,FVector(.408+(Station.X-.408)*Scale,0,Depth)*L,
					FVector(1,Station.Y*Scale*L,HalfHeight*L));
			}
			PF::AppendSweepPolygon(H,Opts(),FTransform::Identity,
				Scaled({{-.91,-1},{.91,-1},{1,-.43},{1,.46},{.93,1},{-.93,1},{-1,.46},{-1,-.43}},1,1),Path);
		};
		Cap(0,.018,.013,.966);
		Cap(1,.018,.005,1.);
		Cap(Flagship?3:2,.026,.0035,1.003);
		Cap(2,.009,.0028,.997);
		Turn(2,Head,false,{{0,-.079},{.034,-.078},{.029,-.083},{.018,-.085},{0,-.085}});
		Turn(1,Head,false,{{.066,-.009},{.071,-.006},{.071,-.002},{.066,0}});
		Turn(2,Head,false,{{0,.031},{.064,.033},{.055,.041},{.035,.046},{0,.046}});
		Turn(1,Head,false,{{0,.044},{.035,.044},{.035,.051},{0,.051}});
		Turn(0,Head,false,{{0,.05},{.039,.051},{.037,.054},{.026,.059},{.017,.061},{0,.061}});
		Turn(4,Head,false,{{0,.06},{.015,.06},{.011,.066},{0,.068}});
		const int Edging=Flagship?3:4;
		if (Refit)
		{
			Turn(Edging,Head,false,{{.057,.036},{.062,.034},{.06,.037},{.057,.038}});
			Turn(Edging,Head,false,{{.036,.052},{.04,.051},{.04,.0525},{.036,.054}});
			Turn(2,Head,false,{{0,.058},{.020,.058},{.022,.063},{.019,.068},{.012,.07},{0,.07}});
			Turn(Edging,Head,false,{{0,.069},{.013,.069},{.011,.071},{0,.072}});
			Spine(0,Head,{{-.068,.014,.004,.041},{-.039,.021,.01,.046},{-.016,.011,.005,.057}});
			for (double Side : {-1.,1.})
			{
				Block(2,Head+FVector(-.009,Side*.014,.064),{.026,.009,.009});
				Block(Edging,Head+FVector(-.009,Side*.014,.069),{.021,.003,.002});
			}
		}
		if (Flagship)
		{
			Turn(3,Head,false,{{.063,-.053},{.067,-.049},{.067,-.047},{.062,-.05}});
			Turn(3,Head,false,{{.069,-.009},{.073,-.008},{.073,-.006},{.069,-.005}});
			// Lacquer along the boom, framed with two thin brass rails.
			Spine(5,{},{{-.071,.011,.002,.043},{.19,.008,.002,.039},{.29,.009,.003,.039}});
			for (double Side : {-1.,1.})
			{
				CurrentMaterialID()=3;
				CylinderBetween(H,FVector(-.066,.010*Side,.044)*L,FVector(.254,.007*Side,.039)*L,.0012*L,6);
			}
			for (int I=0; I<9; ++I)
			{
				const double A=-.042+I*.031;
				Block(3,{A,0,.04-.016*A},{.002,.034,.003});
			}
		}
		// Concentric armor, dark throat and a small inner emitter leave the muzzle readable.
		const FVector Muzzle(.408,0,-.032);
		Turn(2,Muzzle,true,{{0,.044},{.033,.048},{.029,.062},{.023,.069},{.020,.074},{0,.074}});
		Turn(1,Muzzle,true,{{0,.073},{.019,.073},{.018,.079},{.015,.080},{.013,.075},{0,.075}});
		Turn(Edging,Muzzle,true,{{.018,.074},{.020,.074},{.019,.078},{.017,.078}});
		CurrentMaterialID()=0;
		if (Flagship || !Refit)
		{
			// Unlit aperture on the ceremonial cruiser and the original D7.
			Turn(1,Muzzle,true,{{0,.074},{.012,.074},{.013,.076},{0,.076}});
		}
		else { CylinderX(G,(Muzzle+X*.075)*L,.007f*L,.0018f*L,32); }
		for (int I=-10; I<=10; ++I)
		{
			const double A=I*12.;
			const FRotator Rot(0,A,0);
			SlonkGlass::PaneAt(L,W,Head+Rot.RotateVector({.035,0,.0475}),{.0016,.003,.0021},Rot,true);
			if (!Refit || FMath::Abs(I)>8) { continue; }

			// Narrow at the hub, each armored petal fits the slope of the rim.
			const FVector P=Head+Rot.RotateVector({.071,0,.032});
			const FVector Out=FRotator(-5,A,0).Vector();
			const FVector Across=Rot.RotateVector(FVector::RightVector);
			CurrentMaterialID()=I%3 ? 0:2;
			Extrude(H,P*L,Out,Across,Scaled({{-.016,-.005},{.012,-.008},{.017,-.004},
				{.017,.004},{.012,.008},{-.016,.005}},L,L),.0028*L);
			Block(Edging,P+Out*.012+Z*.0016,{.003,.008,.0013},FRotator(-12,A,0));
			if (Flagship)
			{
				for (double Side : {-1.,1.})
				{
					Block(3,P+Across*(Side*.0034)+Z*.0016,{.025,.0013,.0012},FRotator(-12,A,0));
				}
				Block(3,Head+Rot.RotateVector({.05,0,.042}),{.013,.002,.002},FRotator(-21,A,0));
			}
			if (FMath::Abs(I)<3) { continue; }
			const FVector Cheek=Head+Rot.RotateVector({.071,0,-.024});
			Block(Flagship?(I%4==0?5:4):(I%3?0:2),Cheek,{.004,.012,.031},FRotator(-4,A,0));
			Block(Edging,Cheek+Rot.Vector()*.002,{.002,.002,.028},FRotator(-4,A,0));
			Block(Flagship?4:2,Head+Rot.RotateVector({.064,0,-.05}),{.004,.010,.024},FRotator(-28,A,0));
		}

		for (double S : {-1.,1.})
		{
			// A broad shoulder sweeps into a pinched waist and flares over the drive.
			// Each station gives the aft and forward edges and the local skin thickness.
			const FVector Root(0,0,.015);
			const FVector V(0,S,-Drop);
			const FVector N=FVector(0,S*Drop,1).GetSafeNormal();
			struct FWingSection { double Y, Aft, Fore, Thickness; };
			// Displace the inner panel and its surface fittings together.
			// The outboard end remains fixed at the nacelle saddle.
			auto SweepOffset=[&](double Y)
			{
				const double Advance=Refit?.092:.098;
				return Advance*FMath::SmoothStep(.058,.148,Y)*
					(1.-FMath::SmoothStep(.19,Span-.009,Y));
			};
			// The shoulder and elbow are hard chines. Straight runs between
			// stations preserve the corners in plan and in the bow silhouette.
			const double Shoulder=Refit?.182:.202;
			const double Elbow=Span-.041;
			auto Rise=[&](double Y)
			{
				const double Inboard=FMath::Clamp((Y-.08)/(Elbow-.08),0.,1.);
				const double Outboard=FMath::Clamp((Span-Y)/(Span-Elbow),0.,1.);
				return (Refit?.041:.037)*FMath::Min(Inboard,Outboard);
			};
			// Stations here are final chord coordinates. SweepOffset is only
			// needed to map the older panel outlines onto this planform.
			const double Peak=Refit?-.009:-.006;
			const double Notch=Refit?-.245:-.213;
			const double Rear=Refit?-.441:-.424;
			const FWingSection Sections[] = {
				{.021,-.338,-.042,.026},{.053,-.335,-.047,.029},
				{.091,-.348,-.056,.029},{.117,Refit?-.382:-.347,-.045,.026},
				{.15,Refit?-.355:-.322,Refit?-.027:-.025,.023},
				{Shoulder,Refit?-.369:-.348,Peak,.019},
				{Elbow,Rear,Notch,.011},
				{Span-.022,-.414,Notch+.012,.012},{Span,-.398,Notch+.022,.014}
			};
			// Local sweep X points outboard, Y toward the trailing edge on starboard.
			TArray<FTransform> Rails;
			for (const auto& Section : Sections)
			{
				const double Mid=(Section.Fore+Section.Aft)*.5;
				const FVector Center=Root+V*Section.Y+X*Mid+Z*Rise(Section.Y);
				Rails.Emplace(FRotationMatrix::MakeFromXY(V,-S*X).ToQuat(),Center*L,
					FVector(1,(Section.Fore-Section.Aft)*.5*L,Section.Thickness*L));
			}
			CurrentMaterialID()=0;
			PF::AppendSweepPolygon(H,Opts(),FTransform::Identity,
				Scaled({{-.85,-1},{.85,-1},{1,-.26},{1,.3},{.85,1},{-.85,1},{-1,.3},{-1,-.26}},1,1),Rails);

			// Upper armor follows the changing section depth. The underside pitches the other way.
			auto Wing = [&](int Slot, double Offset, double Depth, std::initializer_list<FVector2D> Shape)
			{
				const FVector Plane=V-N*(Offset>0?.078:-.078);
				const FVector Start=Root+N*(Offset+(Offset>0?.015:-.015));
				CurrentMaterialID()=Slot;
				auto& Mesh=H->GetMeshRef();
				const int First=Mesh.MaxVertexID();
				Extrude(H,Start*L,X,Plane.GetSafeNormal(),Scaled(Shape,L,L*Plane.Size()),Depth*L);
				for (int I=First; I<Mesh.MaxVertexID(); ++I)
				{
					const FVector Q=Mesh.GetVertex(I);
					const double Y=FVector::DotProduct(Q/L-Start,Plane)/Plane.SizeSquared();
					// Keep surface decoration clear of the sharply swept leading edge.
					const double T=FMath::Clamp((Y-Shoulder)/(Elbow-Shoulder),0.,1.);
					const double Fore=FMath::Lerp(Peak,Notch,T);
					const double Along=Q.X/L+SweepOffset(Y);
					const double Fit=FMath::Clamp((Along+.36)/.18,0.,1.);
					const double Inset=Refit?.090:.044;
					const double XFit=FMath::Min(Along-Inset*T*Fit,Fore-.006);
					Mesh.SetVertex(I,FVector(XFit*L,Q.Y,Q.Z+Rise(Y)*L));
				}
			};
			Wing(2,.005,.033,{{-.386,.09},{-.367,.165},{-.324,.236},{-.318,.271},
				{-.225,.271},{-.19,.195},{-.139,.083}});
			Wing(0,.016,.024,{{-.373,.089},{-.35,.15},{-.306,.188},{-.219,.163},{-.156,.083}});
			Wing(Flagship?5:3,.019,.004,{{-.207,.263},{-.18,.21},{-.188,.21},{-.222,.263}});
			// Continuous underside plating supports the painted pennant and yard marks.
			Wing(2,-.013,.017,{{-.384,.117},{-.357,.196},{-.32,.267},{-.312,.29},
				{-.23,.29},{-.19,.19},{-.157,.116}});
			Wing(0,-.022,.005,{{-.365,.124},{-.335,.185},{-.327,.25},{-.247,.252},
				{-.219,.216},{-.188,.143},{-.209,.117}});
			Wing(3,-.025,.002,{{-.35,.139},{-.301,.153},{-.216,.141},{-.257,.154},
				{-.281,.166},{-.312,.16}});
			Wing(3,-.025,.002,{{-.279,.169},{-.266,.165},{-.269,.182},{-.307,.224}});
			Wing(4,-.025,.002,{{-.263,.164},{-.249,.157},{-.223,.192},{-.249,.18}});
			// Short and long strokes encode the low five bits of the yard sequence.
			for (int I=0; I<5; ++I)
			{
				const double A=-.304+.012*I;
				const double End=(uint32(Seed)&(1u<<I))?.239:.231;
				Wing(Flagship?3:4,-.025,.002,{{A,.223},{A+.005,.223},{A+.009,End},{A+.004,End}});
			}
			if (Refit)
			{
				Spine(0,{0,S*.082,0},{{-.371,.009,.008,-.038},{-.331,.023,.012,-.046},
					{-.236,.021,.012,-.044},{-.183,.012,.009,-.031}});
				Block(1,{-.29,S*.082,-.057},{.078,.025,.005});
				for (int I=0; I<8; ++I)
				{
					Block(2,{-.323+I*.009,S*.082,-.06},{.005,.027,.004},FRotator(25,0,0));
				}
				CurrentMaterialID()=Flagship?3:4;
				CylinderBetween(H,FVector(-.34,S*.058,-.053)*L,FVector(-.224,S*.058,-.054)*L,.002*L,8);
			}

			// Both floods start at physical fixtures. Keep the cones on their own hull.
			const FVector Lens(.384,S*.056,.059);
			Block(2,Lens+FVector(-.005,0,.002),{.013,.008,.008});
			Port(W,Lens,{.003,.005,.003});
			auto& BowLight=Floods.Emplace_GetRef(Lens*L,FVector(.436,S*.067,.032)*L,L*.03,14.f);
			BowLight.Color=FLinearColor(1.f,.82f,.63f);
			const FVector KeelLamp(-.292,S*.104,-.079);
			// A tapered fairing bridges the height difference between the keel rail
			// and the lens. The outer facet faces the wing instead of the stern.
			Spine(2,{0,S*.097,0},{{-.343,.008,.007,-.044},{-.315,.016,.017,-.049},
				{-.293,.012,.019,-.058},{-.281,.009,.013,-.058},{-.247,.007,.007,-.043}});
			Spine(0,{0,S*.099,0},{{-.308,.004,.003,-.067},{-.296,.008,.007,-.072},
				{-.287,.007,.006,-.073},{-.28,.004,.003,-.066}});
			Port(W,KeelLamp,{.009,.006,.004});
			auto& KeelLight=Floods.Emplace_GetRef(KeelLamp*L,FVector(-.266,S*.172,.015-Drop*.174-.028+Rise(.172))*L,L*.062,12.f);
			KeelLight.Color=FLinearColor(1.f,.77f,.55f);
			// Swept rails carry the wing surface into the nacelle saddle.
			Wing(2,.015,.009,{{-.336,.224},{-.323,Span-.006},{-.303,Span-.006},{-.307,.24}});
			Wing(Refit?4:0,.016,.008,{{-.238,.225},{-.249,Span-.007},{-.219,Span-.007},{-.217,.241}});
			if (Flagship)
			{
				// Paired chevrons, fine inlaid borders and a stepped central spine.
				for (int I=0; I<5; ++I)
				{
					const double Y=.154+I*.022;
					const double A=-.349+.01*I;
					const double B=-.177-.009*I;
					for (double Shift : {0.,.005})
					{
						const double V0=Y+Shift;
						Wing(3,.026,.005,{{A,V0},{-.259,V0+.014},{B,V0},{B-.003,V0+.002},{-.259,V0+.016},{A+.003,V0+.002}});
					}
				}
				Wing(3,.027,.008,{{-.279,.119},{-.272,.264},{-.26,.282},{-.252,.264},{-.254,.119}});
				Wing(5,.032,.004,{{-.275,.129},{-.268,.258},{-.261,.272},{-.256,.258},{-.257,.129}});
				for (int I=0; I<8; ++I)
				{
					const double Y=.145+.014*I;
					const double A=-.266+.0006*I;
					Wing(3,.034,.003,{{A-.003,Y},{A,Y+.006},{A+.003,Y},{A,Y-.004}});
				}
				Wing(5,.016,.004,{{-.389,.13},{-.376,.173},{-.342,.215},{-.326,.249},{-.334,.215},{-.37,.169},{-.382,.13}});
			}
			for (int I=0; I<Ribs; ++I)
			{
				const double A=-.344+I*.092/Ribs;
				Block(Refit?4:2,{A,S*.073,.068},{.005,.029,.012});
			}
			// Raised side gallery follows the shoulder of the central hull.
			Spine(0,{0,S*.097,0},{{-.332,.009,.008,.027},{-.287,.019,.015,.032},
				{-.216,.016,.013,.032},{-.184,.006,.007,.027}});
			Block(1,{-.268,S*.104,.044},{.107,.014,.012});
			for (int I=0; I<9; ++I)
			{
				if (I%3!=2) { SlonkGlass::PaneAt(L,W,{-.308+I*.01,S*.111,.046},{.004,.003,.003}); }
			}
			if (Refit)
			{
				for (int I=0; I<4; ++I)
				{
					// Keep the outer ends on the sloping root below the gallery.
					Block(I==0?3:2,{-.293+.021*I,S*.113,.023},{.016,.030,.008},FRotator(0,0,35*S));
				}
				Block(2,{-.294,S*.029,Tower-.003},{.051,.006,.009});
				Block(3,{-.337,S*.054,.071},{.012,.031,.004});
				for (int I=0; I<6; ++I)
				{
					const double Y=.155+I*.024;
					const double A=-.338+.009*I;
					const double B=-.157-.011*I;
					Wing(I%3==0 ? 4:0,.021,.007,{{A,Y},{A+.009,Y+.02},{B-.012,Y+.02},{B,Y}});
					Wing(2,-.018,.006,{{A,Y},{A+.012,Y+.019},{B-.015,Y+.019},{B,Y}});
				}
				for (int I=0; I<5; ++I)
				{
					const double A=-.329+.023*I;
					Wing(I==2?3:2,.031,.005,{{A,.095},{A+.018,.15},{A+.034,.15},{A+.016,.095}});
				}
				for (int I=0; I<12; ++I)
				{
					const double A=-.036+I*.022;
					const double Width=BoomWidth(A);
					Block(I%4==0?4:2,{A,S*Width,.02},{.015,.005,.014},FRotator(0,0,15*S));
					// Interrupt the lit course at the structural bands along the boom.
					if (I%4 != 0) { SlonkGlass::PaneAt(L,W,{A,S*(Width+.0028),.02},{I%4==2?.0046:.0033,.002,.0019}); }
				}
				CurrentMaterialID()=3;
				CylinderBetween(H,FVector(-.069,S*.016,.036)*L,FVector(.265,S*.009,.032)*L,.002f*L);
			}
			if (Flagship)
			{
				Block(3,{-.303,S*.027,Tower+.003},{.047,.002,.003});
				for (int I=0; I<7; ++I)
				{
					Block(3,{-.333+.012*I,S*.065,.073},{.002,.023,.004},FRotator(0,18*S,0));
				}
				Block(5,{.385,S*.045,.043},{.041,.009,.004});
			}
			// Side sensor housings and angled ears above the shoulder of the pod.
			Spine(2,{0,S*.041,0},{{.35,.009,.008,.028},{.382,.016,.013,.03},{.416,.011,.009,.031}});
			CurrentMaterialID()=0;
			CylinderBetween(H,FVector(.388,S*.044,.035)*L,FVector(.381,S*.057,.061)*L,.0024f*L);
			Block(1,{.381,S*.057,.061},{.019,.007,.005});
			for (int I=2; I+1<int(UE_ARRAY_COUNT(Fan)); ++I)
			{
				const FVector2D A=Fan[I],B=Fan[I+1];
				const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(S*(B.Y-A.Y),B.X-A.X));
				const FVector Pane((A.X+B.X)*.5,S*((A.Y+B.Y)*.5+.00025),.018);
				const FRotator Rake(0,Yaw,0);
				Block(1,Pane,{.0076,.0014,.0038},Rake);
				SlonkGlass::PaneAt(L,W,Pane+Rake.RotateVector(FVector(0,S*.00067,0)),{I%3==0?.0038:.0054,.0009,.0021},Rake,false,Rake.RotateVector(FVector(0,S,0)));
			}

			// Cut the engine in side elevation. Flat cheeks, a stepped roof and a raked
			// keel keep the silhouette angular even when the ship is only a few pixels wide.
			const FVector P(0,S*Span,.015-Drop*Span-.028);
			const int EngineBegin=H->GetMeshRef().MaxVertexID();
			const int StripBegin=G->GetMeshRef().MaxVertexID();
			const int StripFace=G->GetMeshRef().MaxTriangleID();
			auto Case = [&](int Slot, double Out, double Width, std::initializer_list<FVector2D> Outline)
			{
				CurrentMaterialID()=Slot;
				Extrude(H,(P+FVector(0,S*Out,0))*L,X,Z,Scaled(Outline,L,L),Width*L);
			};
			// Chamfered casing with separate stern collar, keel and wing saddle.
			Spine(0,P,{{-.499,.017,.018,-.002},{-.484,.023,.025,-.002},
				{-.454,.023,.028,-.001},{-.29,.022,.026,-.001},{-.212,.021,.023,0},
				{-.172,.019,.022,.001},{-.148,.014,.017,.001}});
			Case(2,0,.037,{{-.41,.011},{-.381,.034},{-.237,.035},{-.203,.021},{-.193,.012}});
			Case(2,0,.038,{{-.482,-.018},{-.463,-.032},{-.304,-.031},{-.266,-.019}});
			Case(1,0,.047,{{-.476,-.014},{-.293,-.014},{-.244,-.006},{-.244,.009},{-.48,.009}});
			Spine(2,P,{{-.496,.019,.020,-.002},{-.485,.024,.027,-.001},{-.478,.024,.027,-.001}});
			// Recess the luminous strip between continuous load-bearing rails.
			for (double Face : {-1.,1.})
			{
				Port(G,P+FVector(-.368,Face*.024,-.004),{.193,.002,Flagship?.008:.004});
				const int Bars=Refit?22:7;
				for (int I=0; I<=Bars; ++I)
				{
					const double A=-.465+.194*I/Bars;
					Block(Refit?2:0,P+FVector(A,Face*.025,-.003),{.0025,.004,.019},FRotator(Refit?-23.:0,0,0));
				}
			}
			Case(0,0,.055,{{-.483,.007},{-.239,.007},{-.213,.017},{-.456,.023}});
			Case(2,0,.054,{{-.478,-.013},{-.276,-.013},{-.309,-.022},{-.468,-.022}});
			Case(Refit?3:2,0,.041,{{-.464,.021},{-.441,.028},{-.411,.028},{-.391,.021}});
			Case(2,0,.049,{{-.25,-.02},{-.207,-.029},{-.161,-.018},{-.146,-.004},{-.146,.018},{-.21,.02}});
			Case(0,0,.052,{{-.225,-.012},{-.166,-.012},{-.152,.012},{-.205,.012}});
			Case(1,0,.037,{{-.165,-.01},{-.131,-.01},{-.131,.012},{-.165,.012}});
			Spine(2,P,{{-.160,.021,.022,.001},{-.145,.021,.022,.001},{-.134,.018,.017,.001}});
			Block(4,P+FVector(-.135,0,.001),{.009,.039,.027});
			Block(1,P+FVector(-.129,0,.001),{.005,.034,.021});
			Port(G,P+FVector(-.126,0,.001),{.002,.021,.007});
			Block(1,P+FVector(-.499,0,-.007),{.003,.031,.021});
			Port(G,P+FVector(-.501,0,-.007),{.001,.026,.008});
			if (Refit)
			{
				for (int I=0; I<5; ++I)
				{
					const double A=-.225+.012*I;
					Block(Flagship?3:4,P+FVector(A,S*.026,-.001),{.004,.003,.015},FRotator(-27,0,0));
				}
				for (double A : {-.407,-.283})
				{
					Block(Flagship?3:2,P+FVector(A,0,-.004),{.009,.057,.055});
				}
			}
			if (Flagship)
			{
				Case(3,.028,.003,{{-.472,.012},{-.265,.012},{-.285,.016},{-.455,.021}});
				Case(3,.027,.003,{{-.473,-.017},{-.309,-.017},{-.328,-.021},{-.46,-.021}});
				for (int I=0; I<6; ++I)
				{
					Block(3,P+FVector(-.371+I*.018,S*.017,.035),{.009,.012,.003});
				}
			}
			// Shorten from the nose, keeping the stern datum. The outer
			// shoulder leans away from the keel on both mirrored engines.
			auto DrivePoint=[&](FVector Q)
			{
				const FVector Local=Q/L-P;
				const double Axial=Refit?.847:.902;
				return (P+FVector(-.5+(Local.X+.5)*Axial,Local.Y+S*.28*Local.Z,Local.Z))*L;
			};
			auto FitDrive=[&](UDynamicMesh* Part,int First)
			{
				auto& Mesh=Part->GetMeshRef();
				for (int Vtx=First; Vtx<Mesh.MaxVertexID(); ++Vtx)
				{
					Mesh.SetVertex(Vtx,DrivePoint(Mesh.GetVertex(Vtx)));
				}
			};
			if (Vessel)
			{
				Vessel->DriveZones.Add({DrivePoint((P+FVector(-.499,0,0))*L),
					DrivePoint((P+FVector(-.148,0,0))*L),.047*L});
			}
			FitDrive(H,EngineBegin);
			FitDrive(G,StripBegin);
			// Assign only this engine's light strips and end faces to the drive
			// material. The central impulse banks stay on glow slot zero.
			auto& Emission=G->GetMeshRef();
			Emission.EnableAttributes();
			Emission.Attributes()->EnableMaterialID();
			auto* DriveIDs=Emission.Attributes()->GetMaterialID();
			for (int T=StripFace; T<Emission.MaxTriangleID(); ++T) { DriveIDs->SetValue(T,1); }
			auto& Lamp=Lamps.AddDefaulted_GetRef();
			Lamp.LocalPosition=DrivePoint((P+FVector(-.47,S*.027,.012))*L);
			Lamp.RadiusCm=.0013f*L;
			Lamp.Color=URunningLightsComponent::FormationAmber();
		}

		// Shorten the center hull about its forward bulkhead. Blend into the
		// wing shoulders before reaching the outer panels or drive saddles.
		auto EngineeringPoint=[&](FVector Q)
		{
			const FVector A=Q/L;
			const double Blend=1.-FMath::SmoothStep(.106,.166,FMath::Abs(A.Y));
			const double Depth=FMath::Max(0.,-.072-A.X);
			const double Deck=Blend*FMath::SmoothStep(.0,.128,Depth);
			const double Forward=(Refit?.304:.285)*Depth*Blend;
			return Q+FVector(Forward,0.,-Deck*(.25*A.Z+.005))*L;
		};
		auto FitHull=[&](UDynamicMesh* Part,int First)
		{
			auto& Mesh=Part->GetMeshRef();
			for (int Vtx=First; Vtx<Mesh.MaxVertexID(); ++Vtx)
			{
				Mesh.SetVertex(Vtx,EngineeringPoint(Mesh.GetVertex(Vtx)));
			}
		};
		FitHull(H,HullBegin);
		FitHull(G,GlowBegin);
		FitHull(W,WarmBegin);
		for (int I=FloodBegin; I<Floods.Num(); ++I)
		{
			auto& Flood=Floods[I];
			Flood.LampPosition=EngineeringPoint(Flood.LampPosition);
			Flood.TargetPosition=EngineeringPoint(Flood.TargetPosition);
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKlingonCruiserTest,"Slonk.Vessel.KlingonCruisers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FKlingonCruiserTest::RunTest(const FString&)
{
	for (auto Class : {EStarshipClass::D7,EStarshipClass::Ktinga,EStarshipClass::KtingaFlagship})
	{
		TestFalse(TEXT("Not a Starfleet patrol"),SlonkDesign::IsFleetClass(Class));
		const float Length = Class == EStarshipClass::D7 ? 22800.f : 21400.f;
		FVector Previous=FVector::ZeroVector;
		for (int Seed : {14,14,17,24})
		{
			auto* H=NewObject<UDynamicMesh>();
			auto* G=NewObject<UDynamicMesh>();
			auto* W=NewObject<UDynamicMesh>();
			TArray<FRunningLight> Lamps;
			TArray<FHullFloodlight> Floods;
			SlonkDesign::BuildKlingon(Class,Seed,Length,H,G,W,Lamps,Floods);
			TestEqual(TEXT("Bow and keel fixtures"),Floods.Num(),4);
			for (const auto& Flood : Floods)
			{
				const FVector Ray=(Flood.TargetPosition-Flood.LampPosition)/Length;
				TestTrue(TEXT("Local fixture aimed at the hull"),Ray.Size()>.02 && Ray.Size()<.11 &&
					(Flood.LampPosition.Z<0 ? Ray.Z>0 : Ray.Z<0));
			}
			FBox Bounds(ForceInit);
			int Invalid=0;
			for (auto* Part : {H,G,W})
			{
				const auto& Mesh=Part->GetMeshRef();
				TestTrue(TEXT("Populated mesh"),Mesh.TriangleCount()>0);
				const auto* IDs=Mesh.Attributes()->GetMaterialID();
				const int LastSlot=Part==H?(Class==EStarshipClass::KtingaFlagship?5:4):Part==G?1:0;
				int Slots=0;
				for (int T : Mesh.TriangleIndicesItr())
				{
					const int Index=IDs->GetValue(T);
					if (!(Mesh.GetTriArea(T)>.001) || Index<0 || Index>LastSlot) { ++Invalid; }
					else
					{
						Slots|=1<<Index;
						if (Part==G && (FMath::Abs(Mesh.GetTriCentroid(T).Y)>.25*Length)!=(Index==1)) { ++Invalid; }
					}
				}
				TestEqual(TEXT("Material coverage"),Slots,(1<<(LastSlot+1))-1);
				for (int V : Mesh.VertexIndicesItr()) { Bounds+=Mesh.GetVertex(V); }
			}
			// Check the longitudinal rails at both engine ends, including their flat outer faces.
			for (auto Light : Lamps)
			{
				int Corners=0;
				const auto& Hull=H->GetMeshRef();
				for (int V : Hull.VertexIndicesItr())
				{
					const FVector Local=(Hull.GetVertex(V)-Light.LocalPosition)/Length;
					if (FMath::Abs(Local.Y-FMath::Sign(Light.LocalPosition.Y)*.28*Local.Z)<.001 && Local.X>-.03 && Local.X<.27) { ++Corners; }
				}
				TestTrue(TEXT("Outboard rail vertices"),Corners>=4);
			}
			// Check the actual planform on both sides, independent of the
			// number of wing sections and the choice of armor or livery.
			auto Covered=[&](double X,double Y)
			{
				const auto& Mesh=H->GetMeshRef();
				const FVector Start=FVector(X,Y,.25)*Length;
				const FVector End=FVector(X,Y,-.25)*Length;
				for (int T : Mesh.TriangleIndicesItr())
				{
					FVector A,B,C,Hit,Normal;
					Mesh.GetTriVertices(T,A,B,C);
					if (FMath::SegmentTriangleIntersection(Start,End,A,B,C,Hit,Normal)) { return true; }
				}
				return false;
			};
			for (double Side : {-1.,1.})
			{
				TestTrue(TEXT("Forward wing shoulder"),Covered(-.058,.15*Side));
				TestTrue(TEXT("Pointed leading corner"),Covered(-.023,(Class==EStarshipClass::D7?.201:.182)*Side));
				TestTrue(TEXT("Swept trailing edge"),Covered(-.344,.244*Side));
				TestFalse(TEXT("Clipped rear wing"),Covered(-.37,.155*Side));
				TestTrue(TEXT("Flared forward cap"),Covered(.443,.098*Side));
				TestFalse(TEXT("Narrow aft cap"),Covered(.335,.078*Side));
				TestTrue(TEXT("Boom root"),Covered(.018,.023*Side));
				TestFalse(TEXT("Boom tapers toward head"),Covered(.215,.026*Side));
			}
			TestFalse(TEXT("Inset stern"),Covered(-.36,.008));
			TestTrue(TEXT("Engineering hull"),Covered(-.28,.008));
			for (const auto& Lamp : Lamps)
			{
				const double Axis=Lamp.LocalPosition.Y/Length-FMath::Sign(Lamp.LocalPosition.Y)*(.027+.28*.012);
				TestTrue(TEXT("Drive saddle"),Covered(-.27,Axis));
				TestTrue(TEXT("Drive stern"),Covered(-.48,Axis));
				TestFalse(TEXT("Short nose"),Covered(-.144,Axis));
			}
			TestEqual(TEXT("Invalid triangles"),Invalid,0);
			TestTrue(TEXT("Overall length"),FMath::Abs(Bounds.GetSize().X-Length)<Length*.002);
			TestTrue(TEXT("Paired wings"),FMath::Abs(Bounds.Max.Y+Bounds.Min.Y)<.1);
			TestEqual(TEXT("Aft lamps"),Lamps.Num(),2);
			if (Lamps.Num()!=2) { return false; }
			const FVector P=Lamps[0].LocalPosition;
			TestTrue(TEXT("Dropped engine pair"),P.Z<-.07*Length && (P*FVector(1,-1,1)).Equals(Lamps[1].LocalPosition));
			if (!Previous.IsZero()) { TestEqual(TEXT("Seeded span"),Previous.Equals(P),Seed==14); }
			Previous=P;
		}
	}
	return true;
}
#endif
