#include "VesselDesign.h"
#include "MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

namespace SlonkDesign
{
	using namespace SlonkMesh;

	void BuildKlingon(EStarshipClass Class, int32 Seed, float L, UDynamicMesh* H,
		UDynamicMesh* G, UDynamicMesh* W, TArray<FRunningLight>& Lamps)
	{
		TGuardValue<int32> Restore(CurrentMaterialID(),0);
		const bool Refit = Class == EStarshipClass::Ktinga;
		FRandomStream R(Seed);
		const double Span = R.FRandRange(.318f,.345f);
		const double Drop = Refit ? .31 : .285;
		const double Neck = Refit ? .026 : .021;
		const int Ribs = R.RandRange(5,8);
		const double Tower = R.FRandRange(.085f,.098f);
		const FVector X = FVector::ForwardVector;
		const FVector Z = FVector::UpVector;

		// Slot 0 painted metal, 1 recess, 2 secondary paint, 3 livery, 4 bright alloy.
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
		Spine(0,{},{{-.416,.084,.022,-.013},{-.389,.129,.045,-.005},{-.284,.157,.052,0},
			{-.202,.117,.049,.004},{-.128,.066,.036,.012},{-.082,.033,.023,.018}});
		Spine(2,{},{{-.376,.084,.021,.035},{-.342,.093,.036,.036},{-.228,.071,.035,.036},{-.159,.035,.016,.036}});
		Spine(0,{},{{-.341,.053,.018,.066},{-.302,.061,Tower-.066,.066},{-.254,.048,.021,.066},{-.219,.03,.009,.064}});
		Block(1,{-.417,0,-.012},{.008,.124,.032});
		for (int I=-2; I<=2; ++I) { Port(G,{-.4215,I*.022,-.011},{.002,.018,.007}); }
		// Shuttered aft bay above the engine bank, flanked by beacon housings.
		Block(1,{-.393,0,.037},{.01,.093,.028});
		for (int I=-2; I<=2; ++I)
		{
			Block(2,{-.398,0,.037+.005*I},{.003,.083,.0035});
		}
		if (Refit)
		{
			Block(2,{-.309,0,Tower-.002},{.044,.049,.009});
			Turn(1,{-.308,0,Tower},false,{{0,.001},{.017,.002},{.015,.006},{0,.006}});
			Turn(4,{-.308,0,Tower},false,{{0,.005},{.012,.006},{.009,.01},{0,.011}});
		}
		Spine(0,{},{{-.135,.057,.029,.024},{-.066,Neck+.004,.018,.021},
			{.187,Neck,.014,.019},{.276,.031,.019,.018},{.354,.054,.024,.014}});
		Spine(2,{},{{-.096,.013,.006,.038},{-.062,.012,.005,.039},{.25,.009,.004,.034},{.32,.015,.008,.032}});
		for (double A : {-.058,.239,.261})
		{
			Spine(2,{},{{A-.006,.035,.022,.02},{A+.004,.034,.021,.02}});
		}

		// Lower hull, stepped command deck, observation slit and torpedo iris.
		const FVector Head(.389,0,0);
		Turn(0,Head,false,{{0,-.083},{.028,-.08},{.048,-.071},{.066,-.05},{.072,-.024},
			{.069,-.006},{.077,.003},{.102,.014},{.105,.021},{.098,.026},{.061,.034},{0,.034}});
		Turn(2,Head,false,{{0,.031},{.064,.033},{.055,.041},{.035,.046},{0,.046}});
		Turn(1,Head,false,{{0,.044},{.035,.044},{.035,.051},{0,.051}});
		Turn(0,Head,false,{{0,.05},{.039,.051},{.032,.058},{.017,.061},{0,.061}});
		Turn(4,Head,false,{{0,.06},{.015,.06},{.011,.066},{0,.068}});
		const FVector Muzzle(.389,0,-.032);
		Turn(2,Muzzle,true,{{0,.042},{.047,.05},{.039,.077},{.031,.089},{.03,.096},{0,.096}});
		Turn(1,Muzzle,true,{{0,.095},{.028,.095},{.027,.11},{.023,.111},{.021,.099},{0,.099}});
		Turn(Refit?3:4,Muzzle,true,{{.027,.104},{.029,.104},{.029,.108},{.027,.108}});
		CurrentMaterialID()=0;
		CylinderX(G,(Muzzle+X*.098)*L,.014f*L,.003f*L,32);
		for (int I=-10; I<=10; ++I)
		{
			const double A = I*12.;
			const FRotator Rot(0,A,0);
			Port(W,Head+Rot.RotateVector({.035,0,.0475}),{.0016,.004,.0024},Rot);
			if (Refit)
			{
				const FVector P = Head+Rot.RotateVector({.083,0,.0294});
				Block(I%3 ? 2:4,P,{.032,.012,.0025},FRotator(-12,A,0));
			}
		}

		for (double S : {-1.,1.})
		{
			// Develop each swept wing in its inclined plane, including the armor courses.
			const FVector V(0,S,-Drop);
			const FVector N(0,S*Drop,1);
			const FVector Root(0,0,.015);
			auto Wing = [&](int Slot, double Offset, double Depth, std::initializer_list<FVector2D> Shape)
			{
				CurrentMaterialID()=Slot;
				Extrude(H,(Root+N.GetSafeNormal()*Offset)*L,X,V.GetSafeNormal(),Scaled(Shape,L,L*V.Size()),Depth*L);
			};
			Wing(0,0,.034,{{-.411,.062},{-.413,.128},{-.4,.178},{-.381,.21},{-.362,.247},
				{-.359,.275},{-.372,Span},{-.209,Span},{-.196,.28},{-.156,.196},{-.089,.063}});
			Wing(2,.005,.031,{{-.402,.09},{-.379,.172},{-.34,.226},{-.321,.286},
				{-.229,.286},{-.193,.204},{-.124,.083}});
			Wing(0,.019,.023,{{-.376,.086},{-.359,.146},{-.315,.193},{-.218,.169},{-.158,.081}});
			Wing(3,.018,.003,{{-.21,.29},{-.186,.24},{-.194,.24},{-.225,.29}});
			for (int I=0; I<Ribs; ++I)
			{
				const double A=-.344+I*.092/Ribs;
				Block(Refit?4:2,{A,S*.073,.068},{.005,.029,.012});
			}
			Block(2,{-.389,S*.056,.037},{.022,.012,.019});
			Port(W,{-.4,S*.056,.037},{.002,.007,.006});
			Block(1,{-.268,S*.104,.044},{.107,.014,.012});
			for (int I=0; I<9; ++I)
			{
				if (I%3!=2) { Port(W,{-.308+I*.01,S*.111,.046},{.004,.003,.003}); }
			}
			if (Refit)
			{
				for (int I=0; I<4; ++I)
				{
					Block(I==0?3:2,{-.338+.021*I,S*.112,.026},{.017,.045,.006},FRotator(0,0,35*S));
				}
				Block(2,{-.293,S*.03,.085},{.069,.009,.009});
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
					Block(I%4==0?4:2,{A,S*.025,.02},{.015,.012,.014},FRotator(0,0,15*S));
					Port(W,{A,S*.031,.02},{.005,.002,.0025});
				}
				CurrentMaterialID()=3;
				CylinderBetween(H,FVector(-.069,S*.016,.036)*L,FVector(.265,S*.016,.032)*L,.002f*L);
			}
			// Side sensor housings and angled ears above the shoulder of the pod.
			Spine(2,{0,S*.054,0},{{.318,.012,.008,.028},{.345,.018,.013,.03},{.397,.011,.009,.031}});
			CurrentMaterialID()=0;
			CylinderBetween(H,FVector(.357,S*.054,.035)*L,FVector(.351,S*.066,.066)*L,.0024f*L);
			Block(1,{.35,S*.066,.066},{.019,.007,.005});
			for (int I=0; I<8; ++I)
			{
				const double A=I*19.+10.;
				const FRotator Rot(0,S*A,0);
				Port(W,Head+Rot.RotateVector({.1048,0,.017}),{.0018,.006,.0028},Rot);
			}

			// Dropped warp engines. The cannon axis shares the forward fairing, below the wing.
			const FVector P(0,S*Span,.015-Drop*Span-.024);
			Spine(2,P,{{-.413,.017,.021,.008},{-.321,.021,.028,.01},{-.205,.014,.022,.009}});
			Spine(0,P,{{-.5,.016,.016,-.005},{-.473,.026,.026,-.005},{-.321,.026,.03,-.006},
				{-.226,.022,.025,-.005},{-.166,.016,.021,.001},{-.147,.012,.013,.004}});
			Block(1,P+FVector(-.368,S*.025,-.006),{.203,.005,.022});
			Port(G,P+FVector(-.37,S*.028,-.006),{.188,.002,.005});
			for (int I=0; I<(Refit?17:5); ++I)
			{
				Block(2,P+FVector(-.457+I*(Refit?.011:.043),S*.029,-.006),{.003,.003,.024});
			}
			Block(Refit?3:2,P+FVector(-.421,0,.019),{.097,.027,.007});
			Port(G,P+FVector(-.5,0,-.005),{.002,.019,.011});
			CurrentMaterialID()=1;
			CylinderX(H,(P+FVector(-.182,0,.004))*L,.011f*L,.05f*L,16);
			CurrentMaterialID()=4;
			CylinderX(H,(P+FVector(-.14,0,.004))*L,.012f*L,.006f*L,16);
			CurrentMaterialID()=0;
			CylinderX(G,(P+FVector(-.133,0,.004))*L,.006f*L,.002f*L,16);
			auto& Lamp=Lamps.AddDefaulted_GetRef();
			Lamp.LocalPosition=(P+FVector(-.47,S*.024,.008))*L;
			Lamp.RadiusCm=.0013f*L;
			Lamp.Color=URunningLightsComponent::FormationAmber();
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKlingonCruiserTest,"Slonk.Vessel.KlingonCruisers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FKlingonCruiserTest::RunTest(const FString&)
{
	for (auto Class : {EStarshipClass::D7,EStarshipClass::Ktinga})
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
			SlonkDesign::BuildKlingon(Class,Seed,Length,H,G,W,Lamps);
			FBox Bounds(ForceInit);
			int Invalid=0;
			for (auto* Part : {H,G,W})
			{
				const auto& Mesh=Part->GetMeshRef();
				TestTrue(TEXT("Populated mesh"),Mesh.TriangleCount()>0);
				const auto* IDs=Mesh.Attributes()->GetMaterialID();
				int Slots=0;
				for (int T : Mesh.TriangleIndicesItr())
				{
					const int Index=IDs->GetValue(T);
					if (!(Mesh.GetTriArea(T)>.001) || Index<0 || Index>(Part==H?4:0)) { ++Invalid; }
					else { Slots|=1<<Index; }
				}
				TestEqual(TEXT("Material coverage"),Slots,Part==H?31:1);
				for (int V : Mesh.VertexIndicesItr()) { Bounds+=Mesh.GetVertex(V); }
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
