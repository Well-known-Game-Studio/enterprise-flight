#include "StarfleetProbe.h"
#include "MeshPrims.h"
#include "RcsThrusterComponent.h"
#include "Components/DynamicMeshComponent.h"
#include "GeometryScript/MeshNormalsFunctions.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace SlonkProbes
{
	using namespace SlonkMesh;
	enum ESurface { Heat=-2, Light=-1, Shell, Carbon, Alloy, Red, Foil, Cell };
	const FVector X=FVector::ForwardVector,Y=FVector::RightVector,Z=FVector::UpVector;

	constexpr double Pitch=.129;
	constexpr double Hinge=.246;
	int Layout(int32 Seed) { return int(uint32(Seed)%3u); }

	// Each leaf starts at the preceding hinge. Alternating rotations fold the
	// chain back on itself while a small gap keeps the panel frames separate.
	FTransform LeafPose(int Index,double Side,double Phase,double Length)
	{
		const double Angle=FMath::DegreesToRadians(73.)*(1.-FMath::SmoothStep(0.,1.,Phase));
		const FVector Pivot(0,Side*(Hinge+Index*Pitch*FMath::Cos(Angle)),Index%2?Pitch*FMath::Sin(Angle):0.);
		return FTransform(FQuat(X,Side*(Index%2?-Angle:Angle)),Pivot*Length);
	}

	// Local +X is forward. Coordinates are fractions of axial length.
	struct FAssembly
	{
		UDynamicMesh *Body,*Cool,*Warm;
		double L;
		int Kit;
		FRandomStream Dice;
		TArray<FRcsNozzle>* Nozzles=nullptr;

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
			if(Nozzles) { Nozzles->Emplace(Tail*L,-X,float(R/.082)); }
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
		// Raised pennant, command delta and three-digit equipment number.
		void Mark(FVector P,FVector Up,double Scale)
		{
			const FVector N=FVector::CrossProduct(X,Up);
			TGuardValue<int32> Use(CurrentMaterialID(),Shell);
			auto Paint=[&](double U,double V,double Width,double Height,int Slot)
			{
				CurrentMaterialID()=Slot;
				Box(Body,(P+Scale*(X*U+Up*V+N*.002))*L,FVector(Width,Height,.002)*Scale*L,
					FRotationMatrix::MakeFromXY(X,Up).Rotator());
			};
			Box(Body,(P-N*(.004*Scale))*L,FVector(.239,.061,.011)*Scale*L,FRotationMatrix::MakeFromXY(X,Up).Rotator());
			Paint(-.021,-.021,.188,.005,Red);
			Paint(-.081,.002,.067,.01,Red);
			CurrentMaterialID()=Red;
			Extrude(Body,(P+X*(.086*Scale)+N*(.002*Scale))*L,X,Up,
				Scaled({{-.024,-.024},{.03,0},{-.024,.024},{-.01,0}},float(L*Scale),float(L*Scale)),float(.002*Scale*L));
			const int Masks[]={63,6,91,79,102,109,125,7,127,111};
			const int Number=int(uint32(Dice.GetInitialSeed())%1000u);
			for(int I=0;I<3;++I)
			{
				const int Mask=Masks[(Number/(I==0?100:I==1?10:1))%10];
				const double U=-.024+.031*I;
				for(int J=0;J<7;++J)
				{
					if(!(Mask&(1<<J))) { continue; }
					const double DX[]={0,.009,.009,0,-.009,-.009,0};
					const double DY[]={.017,.0085,-.0085,-.017,-.0085,.0085,0};
					Paint(-U-DX[J]+.014,.004+DY[J],DX[J]==0?.017:.0035,DX[J]==0?.0035:.015,Carbon);
				}
			}
		}
		void Panel(double S,bool Last)
		{
			const double V=S*Pitch*.5;
			Block({0,V,0},{.339,.1,.009},Alloy);
			for(int J=0;J<6;++J)
			{
				for(double Side:{-1.,1.})
				{
					Block({-.135+.054*J,V+Side*.0235,0},{.049,.044,.012},Cell);
				}
			}
			for(double K:{-1.,1.})
			{
				const FVector Rail=X*(K*.17);
				Rod(Rail+Y*(S*.007),Rail+Y*(S*(Pitch-.007)),.005,Shell);
				Rod(Rail-X*.012,Rail+X*.012,.009,Foil);
				if(Last) { Rod(Rail+Y*(S*Pitch)-X*.012,Rail+Y*(S*Pitch)+X*.012,.009,Red); }
			}
			Rod(-X*.177,X*.177,.005,Carbon);
			if(Last) { Rod(Y*(S*Pitch)-X*.177,Y*(S*Pitch)+X*.177,.005,Shell); }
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
				// The three-vane fit puts a fin directly on the port centreline.
				// Offset its sensor rail above the pennant and serial plate.
				const FVector Rail=Out.Y<-.99 ? FVector(0,-.85,.5268).GetSafeNormal() : Out;
				const FVector Base=Rail*.106;
				Rod(Base-X*.133,Base+X*.127,.014,Carbon);
				for(int K=0;K<5;++K)
				{
					const FVector Slit=Rail*.119+X*(.098-.026*K);
					Rod(Slit-X*.009,Slit+X*.009,.004,K==0?Heat:Foil);
				}
			}
			for(double S:{-1.,1.})
			{
				Optic(X*.291+Y*(.09*S),Y*S,.032);
				Mark({-.016,.121*S,0},-Z*S,.99);
				Block({-.016,.111*S,0},{.227,.016,.056},Alloy);
				for(int I=0;I<3;++I)
				{
					const FVector Eye(.338+.025*I,(.083-.006*I)*S,.021);
					Optic(Eye,Y*S,.011);
				}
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
			Mark({-.022,0,.188},Y,.96);
			Block({-.022,0,.179},{.238,.066,.01},Alloy);
			// Downward multispectral camera and filter wheel.
			Rod({-.081,0,-.135},{-.081,0,-.218},.087,Alloy,24);
			Rod({-.081,0,-.217},{-.081,0,-.231},.081,Shell,24);
			for(int I=0;I<Kit+3;++I)
			{
				const double A=2.*PI*I/(Kit+3);
				Optic({-.081+.049*FMath::Cos(A),.049*FMath::Sin(A),-.231},-Z,.022);
			}
			for(double S:{-1.,1.})
			{
				Rod(Y*(S*.125),Y*(S*.26),.036,Alloy);
				Rod(Y*(S*.18),Y*(S*.227),.051,Red);
				Rod({-.118,S*Hinge,0},{.118,S*Hinge,0},.009,Carbon);
				for(int I=0;I<3;++I)
				{
					const FVector Port(-.108+.084*I,.127*S,-.097);
					Rod(Port,Port+Y*(S*.024),.026,Shell);
					Optic(Port+Y*(S*.024),Y*S,.019);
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
			// Kit-specific science loads share the truss hardpoints.
			Mark({-.098,0,.103},Y,.92);
			Block({-.098,0,.087},{.23,.079,.023},Alloy);
			for(double S:{-1.,1.})
			{
				Block({-.097,.039*S,.084},{.18,.008,.047},Alloy);
				Mark({-.097,.045*S,.084},-Z*S,.74);
				const FVector Base(.087,S*.079,.055);
				if(Kit==0)
				{
					const FVector Tip(-.052,.244*S,.184);
					Rod(Base,Tip,.012,Alloy);
					Rod(Tip-X*.069,Tip+X*.066,.021,Shell);
					Optic(Tip+X*.066,X,.019);
					Rod(Tip-X*.052,Tip-X*.064,.022,Red);
				}
				else if(Kit==1)
				{
					for(int I=0;I<4;++I)
					{
						const FVector Rack=Base+X*(.024*I);
						Rod(Rack,Rack+Y*(S*.133),.01,Foil);
						Rod(Rack+Y*(S*.125),Rack+Y*(S*.147),.011,Carbon);
					}
				}
				else
				{
					const FVector Scope(-.022,S*.151,.153);
					Rod(Base,Scope,.018,Alloy);
					Rod(Scope-X*.139,Scope+X*.084,.042,Shell,24);
					Collar(Scope+X*.046,.046,.011,Red);
					Optic(Scope+X*.086,X,.039);
					Rod(Scope-X*.154,Scope-X*.136,.035,Foil);
				}
			}
			for(int I=0;I<12;++I)
			{
				const double A=I*PI/6.;
				const FVector V=Y*FMath::Sin(A)+Z*FMath::Cos(A);
				Rod(X*.222+V*.076,X*.269+V*(Radius*.69),.004,Alloy);
				Rod(X*.269+V*(Radius*.69),X*.35+V*Radius,.004,Alloy);
			}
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

	void Generate(EProbeMission Type,int32 Seed,float Length,UDynamicMesh* Body,UDynamicMesh* Cool,UDynamicMesh* Warm,TArray<FRcsNozzle>* Nozzles=nullptr)
	{
		FAssembly Package{Body,Cool,Warm,Length,Layout(Seed),FRandomStream(Seed),Nozzles};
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
	Engines=CreateDefaultSubobject<URcsThrusterComponent>(TEXT("ProbeExhaust"));
	Engines->SetupAttachment(Root);
	Engines->MaxLights=0;
	Engines->PlumeColor={.19f,.62f,1.f};
	Engines->Intensity=17.f;
	Engines->FlareIntensity=23.f;
	Engines->AttackRate=10.f;
	Engines->DecayRate=7.f;
}

float AStarfleetProbe::LengthCm(EProbeMission Type)
{
	return Type==EProbeMission::Reconnaissance?240.f:Type==EProbeMission::PlanetarySurvey?360.f:580.f;
}

void AStarfleetProbe::BuildMeshes(UDynamicMesh* HullMesh,UDynamicMesh* GlowMesh,FRandomStream&)
{
	SizeCm=LengthCm(Mission);
	TArray<FRcsNozzle> Ports;
	SlonkProbes::Generate(Mission,Seed,SizeCm,HullMesh,GlowMesh,WarmMesh,&Ports);
	Engines->PlumeLength=SizeCm*.26f;
	Engines->PlumeWidth=SizeCm*.122f;
	Engines->SetNozzles(Ports);
	SetEnginePower(EnginePower);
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
	for(auto& Leaf:Leaves) { if(Leaf) { Leaf->DestroyComponent(); } }
	Leaves.Reset();
	if(Mission!=EProbeMission::PlanetarySurvey) { return; }

	const int Count=SlonkProbes::Layout(Seed)+2;
	TArray<UMaterialInterface*> Materials={HullMID.Get()};
	for(auto& Accent:AccentMIDs) { Materials.Add(Accent.Get()); }
	for(double Side:{-1.,1.})
	{
		for(int I=0;I<Count;++I)
		{
			auto* Data=NewObject<UDynamicMesh>(this,NAME_None,RF_Transient);
			SlonkProbes::FAssembly PanelBuilder{Data,nullptr,nullptr,SizeCm,0,FRandomStream(Seed)};
			PanelBuilder.Panel(Side,I+1==Count);
			FGeometryScriptCalculateNormalsOptions Normals;
			FGeometryScriptSplitNormalsOptions Split;
			Split.OpeningAngleDeg=24.f;
			UGeometryScriptLibrary_MeshNormalsFunctions::ComputeSplitNormals(Data,Split,Normals);
			auto* Leaf=NewObject<UDynamicMeshComponent>(this,NAME_None,RF_Transient);
			Leaf->SetupAttachment(Hull);
			Leaf->SetMobility(EComponentMobility::Movable);
			Leaf->SetCastShadow(false);
			Leaf->SetReceivesDecals(false);
			Leaf->SetGenerateOverlapEvents(false);
			Leaf->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Leaf->SetCollisionObjectType(ECC_WorldDynamic);
			Leaf->SetCollisionResponseToAllChannels(ECR_Block);
			Leaf->EnableComplexAsSimpleCollision();
			Leaf->SetVisibility(Hull->IsVisible());
			Leaf->RegisterComponent();
			Leaf->GetDynamicMesh()->SetMesh(MoveTemp(Data->GetMeshRef()));
			Leaf->ConfigureMaterialSet(Materials);
			Leaf->NotifyMeshUpdated();
			Leaf->UpdateCollision(false);
			Leaves.Add(Leaf);
		}
	}
	// Full reach is conservative through the fold, including the hinge caps.
	IncludeMovingExtent(float(SizeCm*FVector(.183,SlonkProbes::Hinge+Count*SlonkProbes::Pitch+.01,0).Size()));
	PoseArrays();
}

void AStarfleetProbe::PoseArrays()
{
	const int Count=Leaves.Num()/2;
	for(int I=0;I<Leaves.Num();++I)
	{
		Leaves[I]->SetRelativeTransform(SlonkProbes::LeafPose(I%Count,I<Count?-1.:1.,ArrayPhase,SizeCm));
	}
}

void AStarfleetProbe::SetArrayPhase(float Phase)
{
	ArrayTarget=ArrayPhase=FMath::Clamp(Phase,0.f,1.f);
	PoseArrays();
}

void AStarfleetProbe::DeployArrays(bool bExtend)
{
	ArrayTarget=bExtend?1.f:0.f;
}

void AStarfleetProbe::SetEnginePower(float Power)
{
	EnginePower=FMath::Clamp(Power,0.f,1.f);
	Engines->SetDemand(FVector::ZeroVector,FVector(EnginePower,0,0));
}

void AStarfleetProbe::SetMainVisible(bool bVisible)
{
	Super::SetMainVisible(bVisible);
	Engines->SetVisibility(bVisible,true);
	for(auto& Leaf:Leaves) { Leaf->SetVisibility(bVisible); }
}

void AStarfleetProbe::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if(bDying)
	{
		if(EnginePower>0.f) { SetEnginePower(0.f); }
		return;
	}
	if(ArrayPhase!=ArrayTarget && !Leaves.IsEmpty())
	{
		ArrayPhase=FMath::FInterpConstantTo(ArrayPhase,ArrayTarget,DeltaSeconds,1.f/FMath::Max(.1f,DeploymentSeconds));
		PoseArrays();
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
				TArray<FRcsNozzle> Ports;
				SlonkProbes::Generate(Type,SeedValue,Length,Skin,Cool,Warm,&Ports);
				TestEqual(TEXT("Nozzle count"),Ports.Num(),Type==EProbeMission::LongRangeScience?3:1);
				for(const auto& Port:Ports)
				{
					TestTrue(TEXT("Aft-facing nozzle"),Port.ExhaustDir.Equals(FVector::BackwardVector) &&
						Port.Position.X<=-.45*Length && Port.Position.X>=-.501*Length && Port.Size>0.f);
				}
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
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkProbeMechanismsTest,"Slonk.Vessel.ProbeMechanisms",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkProbeMechanismsTest::RunTest(const FString&)
{
	using namespace SlonkProbes;
	const double Length=AStarfleetProbe::LengthCm(EProbeMission::PlanetarySurvey);
	for(int Count=2;Count<=4;++Count)
	{
		for(double Side:{-1.,1.})
		{
			double LastReach=0;
			for(int Step=0;Step<=20;++Step)
			{
				FVector Joint=Y*(Hinge*Side*Length);
				for(int I=0;I<Count;++I)
				{
					const FTransform Pose=LeafPose(I,Side,Step/20.,Length);
					TestTrue(TEXT("Continuous hinges"),Pose.GetLocation().Equals(Joint,.001));
					Joint=Pose.TransformPosition(Y*(Pitch*Side*Length));
					TestTrue(TEXT("Outside body"),Joint.Y*Side>=Hinge*Length && Joint.Z>-.001);
				}
				TestTrue(TEXT("Increasing span"),Joint.Y*Side>LastReach);
				LastReach=Joint.Y*Side;
			}
			TestTrue(TEXT("Full extension"),FMath::Abs(LastReach-(Hinge+Count*Pitch)*Length)<.001);
			for(bool Last:{false,true})
			{
				auto* Data=NewObject<UDynamicMesh>();
				FAssembly Builder{Data,nullptr,nullptr,Length,Count-2,FRandomStream(96)};
				Builder.Panel(Side,Last);
				const auto& Mesh=Data->GetMeshRef();
				int Invalid=0;
				for(int I:Mesh.TriangleIndicesItr())
				{
					const int Slot=Mesh.Attributes()->GetMaterialID()->GetValue(I);
					if(Slot<0 || Slot>5 || !(Mesh.GetTriArea(I)>.00001)) { ++Invalid; }
				}
				TestTrue(TEXT("Rigid leaf geometry"),Mesh.TriangleCount()>0 && Invalid==0);
			}
		}
	}
	return true;
}
#endif
