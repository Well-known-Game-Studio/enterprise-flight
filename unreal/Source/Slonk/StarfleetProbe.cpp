#include "StarfleetProbe.h"
#include "MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace SlonkProbes
{
	using namespace SlonkMesh;
	enum ESurface { Heat=-2, Light=-1, Shell, Carbon, Alloy, Red, Foil, Cell };
	const FVector X=FVector::ForwardVector,Y=FVector::RightVector,Z=FVector::UpVector;

	// Local +X is forward. Coordinates are fractions of axial length.
	struct FAssembly
	{
		UDynamicMesh *Body,*Cool,*Warm;
		double L;
		int Kit;
		FRandomStream Dice;

		UDynamicMesh* Part(int Slot) const { return Slot==Light?Cool:Slot==Heat?Warm:Body; }
		void Block(FVector P,FVector Size,int Slot)
		{
			TGuardValue<int32> Use(CurrentMaterialID(),FMath::Max(0,Slot));
			Box(Part(Slot),P*L,Size*L);
		}
		void Rod(FVector A,FVector B,double Radius,int Slot,int Steps=12)
		{
			TGuardValue<int32> Use(CurrentMaterialID(),FMath::Max(0,Slot));
			CylinderBetween(Part(Slot),A*L,B*L,float(Radius*L),Steps);
		}
		void Turn(FVector P,int Slot,TArray<FVector2D> Profile,int Steps=40)
		{
			for(auto& V:Profile) { V*=L; }
			TGuardValue<int32> Use(CurrentMaterialID(),Slot);
			auto& Mesh=Body->GetMeshRef();
			const int First=Mesh.MaxTriangleID();
			RevolveX(Body,P*L,MoveTemp(Profile),Steps);
			Mesh.EnableAttributes();
			Mesh.Attributes()->EnableMaterialID();
			for(int I=First;I<Mesh.MaxTriangleID();++I) { Mesh.Attributes()->GetMaterialID()->SetValue(I,Slot); }
		}
		void Collar(FVector P,double Radius,double Half,int Slot)
		{
			Turn(P,Slot,{{.78*Radius,-Half},{Radius*.97,-Half},{Radius,-Half*.69},
				{Radius,Half*.69},{Radius*.97,Half},{.78*Radius,Half}});
		}
		void Engine(FVector Tail,double R)
		{
			Turn(Tail,Alloy,{{R*.81,0},{R,0},{R*.83,R*.54},{R,R*1.22},{R*.52,R*1.22},{R*.53,R*.7}},28);
			Collar(Tail+X*(R*.79),R*.98,R*.08,Carbon);
			Rod(Tail+X*(R*.26),Tail+X*(R*.73),R*.64,Light,28);
		}
		void Optic(FVector P,FVector Axis,double R)
		{
			Rod(P-Axis*R,P+Axis*(R*.12),R,Carbon,24);
			Rod(P+Axis*(R*.1),P+Axis*(R*.22),R*.84,Alloy,24);
			Rod(P+Axis*(R*.2),P+Axis*(R*.26),R*.72,Cell,24);
			Rod(P+Axis*(R*.25),P+Axis*(R*.30),R*.39,Light,24);
		}
		void Recon()
		{
			Turn(FVector::ZeroVector,Shell,{{0,-.428},{.078,-.428},{.105,-.35},{.108,.138},
				{.102,.23},{.08,.349},{.058,.421},{.042,.482},{0,.482}});
			Engine(-X*.5,.082);
			Collar(-X*.326,.11,.02,Carbon);
			Collar(X*.192,.109,.022,Red);
			Collar(X*.238,.104,.006,Alloy);
			Optic(X*.488,X,.04);
			const int Vanes=Kit==0?3:Kit==1?4:6;
			const double Reach=Dice.FRandRange(.166f,.215f);
			for(int I=0;I<Vanes;++I)
			{
				const double A=I*2.*PI/Vanes+PI/Vanes;
				const FVector Out=Y*FMath::Cos(A)+Z*FMath::Sin(A);
				TGuardValue<int32> Use(CurrentMaterialID(),Alloy);
				Extrude(Body,FVector::ZeroVector,X,Out,Scaled({{-.414,.086},{-.451,Reach},{-.362,Reach},
					{-.142,.115},{-.13,.091}},float(L),float(L)),float(.018*L));
				Rod(Out*Reach-X*.453,Out*Reach-X*.337,.012,Red);
				Rod(Out*Reach-X*.341,Out*Reach-X*.326,.009,Heat);
				const FVector Base=Out*.106;
				Rod(Base-X*.133,Base+X*.127,.014,Carbon);
				for(int K=0;K<5;++K)
				{
					const FVector Slit=Out*.119+X*(.098-.026*K);
					Rod(Slit-X*.009,Slit+X*.009,.004,K==0?Heat:Foil);
				}
			}
			for(double S:{-1.,1.})
			{
				Optic(X*.291+Y*(.09*S),Y*S,.032);
				Block({-.028,.106*S,0},{.228,.009,.019},Red);
			}
		}
		void Survey()
		{
			Turn(FVector::ZeroVector,Foil,{{0,-.364},{.109,-.364},{.166,-.285},{.166,.216},{.116,.308},{0,.308}},10);
			Engine(-X*.5,.119);
			Collar(-X*.272,.172,.034,Shell);
			Collar(X*.197,.173,.028,Shell);
			Collar(-X*.234,.171,.009,Red);
			Rod(X*.286,X*.395,.103,Carbon,24);
			Collar(X*.358,.113,.016,Red);
			Rod(X*.388,X*.477,.083,Shell,32);
			Optic(X*.479,X,.07);
			Block({-.034,0,.151},{.289,.147,.048},Shell);
			for(int I=0;I<9;++I) { Block({-.15+.029*I,0,.176},{.015,.114,.007},Carbon); }
			const int Panels=Kit+2;
			for(double S:{-1.,1.})
			{
				Rod(Y*(S*.125),Y*(S*.26),.036,Alloy);
				Rod(Y*(S*.18),Y*(S*.227),.051,Red);
				for(int I=0;I<Panels;++I)
				{
					const double V=S*(.311+.129*I);
					Block({0,V,0},{.339,.126,.015},Alloy);
					for(int J=0;J<6;++J)
					{
						for(double Side:{-1.,1.})
						{
							Block({-.135+.054*J,V+Side*.029,0},{.05,.054,.019},Cell);
						}
					}
					for(double K:{-1.,1.}) { Rod({.17*K,V-.065,0},{.17*K,V+.065,0},.008,Shell); }
				}
				const FVector Foot(.114,S*.191,-.265);
				Rod({.184,S*.094,-.083},Foot,.017,Alloy);
				Rod({-.083,S*.119,-.094},Foot,.011,Carbon);
				Optic(Foot,-Z,.039);
				Block({.216,.149*S,.084},{.034,.016,.013},Heat);
			}
			const double Boom=Dice.FRandRange(.215f,.30f);
			Rod({-.18,0,.148},{-.299,0,Boom},.012,Alloy);
			Rod({-.299,-.058,Boom},{-.299,.058,Boom},.027,Carbon);
			Optic({-.299,-.058,Boom},-Y,.022);
		}
		void Science()
		{
			const double Radius=Dice.FRandRange(.221f,.269f);
			Turn(X*.262,Shell,{{0,-.047},{.074,-.038},{Radius*.69,.009},{Radius,.085},
				{Radius,.102},{Radius*.66,.031},{Radius*.32,-.004},{0,-.012}},64);
			Turn(X*.354,Alloy,{{Radius-.009,-.011},{Radius+.003,-.011},{Radius+.003,.011},{Radius-.009,.011}},64);
			Rod(X*.228,X*.486,.016,Carbon);
			Rod(X*.441,X*.491,.029,Foil);
			Rod(X*.491,X*.5,.018,Light);
			for(int I=0;I<3;++I)
			{
				const double A=2.*PI*I/3.;
				const FVector V=Y*FMath::Sin(A)+Z*FMath::Cos(A);
				Rod(X*.346+V*(Radius*.968),X*.463,.005,Alloy);
			}
			Rod(-X*.369,X*.249,.041,Alloy);
			Rod(X*.033,X*.234,.111,Foil,12);
			Collar(X*.173,.116,.025,Shell);
			Collar(X*.142,.117,.006,Red);
			Rod(-X*.404,-X*.255,.097,Shell,24);
			Collar(-X*.34,.101,.019,Carbon);
			Engine(-X*.5,.083);
			const int Trays=Kit+3;
			for(int I=0;I<Trays;++I)
			{
				const double U=-.26+.30*I/Trays;
				Collar(X*U,.051,.008,Foil);
				for(double S:{-1.,1.})
				{
					Rod({U,0,S*.074},{U+.30/Trays,0,-S*.074},.006,Alloy);
					Rod({U,0,S*.074},{U+.30/Trays,0,S*.074},.008,Shell);
				}
			}
			for(double S:{-1.,1.})
			{
				const FVector Pod(-.233,S*(.18+.036*Kit),-.052);
				Rod(-X*.312,Pod-X*.057,.019,Alloy);
				Rod(X*.078,Pod+X*.091,.018,Shell);
				Turn(Pod,Shell,{{0,-.182},{.038,-.182},{.048,-.151},{.048,.099},{.042,.149},{.029,.173},{0,.173}},28);
				Collar(Pod+X*.106,.05,.013,Red);
				Engine(Pod-X*.221,.04);
				Optic(Pod+X*.173,X,.031);
				Block(Pod+FVector(-.034,.047*S,0),{.235,.009,.034},Carbon);
				Block(Pod+FVector(-.034,.052*S,0),{.201,.004,.013},Light);
				Rod(Pod+X*.132+Z*.04,Pod+X*.132+Z*.05,.012,Heat);
			}
		}
	};

	void Generate(EProbeMission Type,int32 Seed,float Length,UDynamicMesh* Body,UDynamicMesh* Cool,UDynamicMesh* Warm)
	{
		FAssembly Package{Body,Cool,Warm,Length,int(uint32(Seed)%3u),FRandomStream(Seed)};
		switch(Type)
		{
		case EProbeMission::Reconnaissance: Package.Recon(); break;
		case EProbeMission::PlanetarySurvey: Package.Survey(); break;
		case EProbeMission::LongRangeScience: Package.Science(); break;
		}
	}
}

AStarfleetProbe::AStarfleetProbe()
{
	SizeCm=LengthCm(Mission);
	MaxHealth=8.f;
	WindowGlow=0.f;
	HullColor={.74f,.753f,.74f};
	HullAccentColors={{.02f,.025f,.034f},{.205f,.255f,.29f},{.59f,.037f,.023f},{.79f,.426f,.11f},{.026f,.077f,.16f}};
	GlowColor={.094f,.56f,1.f};
	WarmGlowColor={1.f,.203f,.036f};
	GlowIntensity=7.f;
}

float AStarfleetProbe::LengthCm(EProbeMission Type)
{
	return Type==EProbeMission::Reconnaissance?240.f:Type==EProbeMission::PlanetarySurvey?360.f:580.f;
}

void AStarfleetProbe::BuildMeshes(UDynamicMesh* HullMesh,UDynamicMesh* GlowMesh,FRandomStream&)
{
	SizeCm=LengthCm(Mission);
	SlonkProbes::Generate(Mission,Seed,SizeCm,HullMesh,GlowMesh,WarmMesh);
}

void AStarfleetProbe::OnMeshesBuilt()
{
	constexpr float Roughness[]={.51f,.33f,.31f,.41f,.19f};
	for(int I=0;I<AccentMIDs.Num() && I<UE_ARRAY_COUNT(Roughness);++I)
	{
		if(auto* Mat=AccentMIDs[I].Get())
		{
			Mat->SetScalarParameterValue(TEXT("Metallic"),I==3?.78f:.39f);
			Mat->SetScalarParameterValue(TEXT("Roughness"),Roughness[I]);
		}
	}
}

AStarfleetProbe* AStarfleetProbe::SpawnProbe(UWorld* World,const FTransform& Pose,EProbeMission Type,int32 DesignSeed)
{
	if(!World) { return nullptr; }
	auto* Probe=World->SpawnActorDeferred<AStarfleetProbe>(StaticClass(),Pose,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if(Probe)
	{
		Probe->Mission=Type;
		Probe->Seed=DesignSeed;
		Probe->SizeCm=LengthCm(Type);
		Probe->VesselName=Type==EProbeMission::Reconnaissance?TEXT("Reconnaissance probe"):
			Type==EProbeMission::PlanetarySurvey?TEXT("Planetary survey probe"):TEXT("Long-range science probe");
		Probe->FinishSpawning(Pose);
	}
	return Probe;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkProbeGeometryTest,"Slonk.Vessel.StarfleetProbes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkProbeGeometryTest::RunTest(const FString&)
{
	TSet<uint32> Shapes;
	for(auto Type:{EProbeMission::Reconnaissance,EProbeMission::PlanetarySurvey,EProbeMission::LongRangeScience})
	{
		const float Length=AStarfleetProbe::LengthCm(Type);
		for(int SeedValue:{0,1,2,96,98,-1})
		{
			uint32 First=0;
			for(int Pass=0;Pass<2;++Pass)
			{
				auto* Skin=NewObject<UDynamicMesh>();
				auto* Cool=NewObject<UDynamicMesh>();
				auto* Warm=NewObject<UDynamicMesh>();
				SlonkProbes::Generate(Type,SeedValue,Length,Skin,Cool,Warm);
				uint32 Hash=0;
				FBox Bounds(ForceInit);
				int Invalid=0;
				for(auto* Part:{Skin,Cool,Warm})
				{
					const auto& Mesh=Part->GetMeshRef();
					TSet<int> Slots;
					for(int I:Mesh.TriangleIndicesItr())
					{
						const int Id=Mesh.Attributes()->GetMaterialID()->GetValue(I);
						Slots.Add(Id);
						if(Id<0 || Id>(Part==Skin?5:0) || !(Mesh.GetTriArea(I)>.00001)) { ++Invalid; }
						Hash=HashCombineFast(Hash,GetTypeHash(Id));
					}
					TestEqual(TEXT("Probe finishes"),Slots.Num(),Part==Skin?6:1);
					for(int I:Mesh.VertexIndicesItr())
					{
						const FVector V=Mesh.GetVertex(I);
						Bounds+=V;
						if(!(V.Size()<Length*.85)) { ++Invalid; }
						Hash=HashCombineFast(Hash,GetTypeHash(V));
					}
				}
				TestEqual(TEXT("Valid faces and bounds"),Invalid,0);
				TestTrue(TEXT("Nominal length"),FMath::Abs(Bounds.GetSize().X-Length)<.01);
				if(Pass) { TestEqual(TEXT("Repeatable geometry"),Hash,First); }
				else { First=Hash; Shapes.Add(Hash); }
			}
		}
	}
	TestEqual(TEXT("Distinct probe layouts"),Shapes.Num(),18);
	return true;
}
#endif
