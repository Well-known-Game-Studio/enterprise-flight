#include "AlienProbe.h"
#include "MeshPrims.h"
#include "Components/DynamicMeshComponent.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RcsThrusterComponent.h"

namespace SlonkAlienProbes
{
	using namespace SlonkMesh;
	enum EFinish { Lamp=-2, Drive=-1, Shell, Gasket, Trim, Inlay, Edge };
	const FVector X=FVector::ForwardVector,Y=FVector::RightVector,Z=FVector::UpVector;

	struct FSpec { const TCHAR* Label; float Length; bool Cloaks; };
	FSpec Spec(EAlienProbeType Type)
	{
		switch(Type)
		{
		case EAlienProbeType::KlingonScout: return {TEXT("Klingon reconnaissance probe"),295.f,false};
		case EAlienProbeType::KlingonSentry: return {TEXT("Klingon sensor sentry"),385.f,false};
		case EAlienProbeType::RomulanGlider: return {TEXT("Romulan glider probe"),340.f,true};
		case EAlienProbeType::RomulanWatcher: return {TEXT("Romulan surveillance probe"),465.f,true};
		}
		checkNoEntry();
		return {TEXT("Probe"),300.f,false};
	}

	struct FSection { double U,Width,Height; };
	struct FPackage
	{
		UDynamicMesh *Skin,*Engines,*Lights;
		TArray<FRcsNozzle>& Ports;
		double L;
		int Kit;
		FRandomStream Stream;

		UDynamicMesh* Part(int Slot) const { return Slot==Drive?Engines:Slot==Lamp?Lights:Skin; }
		void Tube(FVector A,FVector B,double Radius,int Slot,int N=16)
		{
			TGuardValue<int32> Use(CurrentMaterialID(),FMath::Max(0,Slot));
			CylinderBetween(Part(Slot),A*L,B*L,float(L*Radius),N);
		}
		void Bar(FVector A,FVector B,double Width,int Slot)
		{
			TGuardValue<int32> Use(CurrentMaterialID(),FMath::Max(0,Slot));
			Box(Part(Slot),(A+B)*(.5*L),FVector((B-A).Size(),Width,Width)*L,(B-A).Rotation());
		}
		void Fairing(FVector Pivot,int Slot,TArray<FSection> Stations)
		{
			TGuardValue<int32> Use(CurrentMaterialID(),Slot);
			const TArray<FVector2D> Bevel={{-.68,-1},{.68,-1},{1,-.44},{1,.4},{.58,1},{-.58,1},{-1,.4},{-1,-.44}};
			TArray<FTransform> Path;
			for(const auto& S:Stations)
			{
				Path.Emplace(FQuat::Identity,(Pivot+X*S.U)*L,FVector(1,L*S.Width,L*S.Height));
			}
			PF::AppendSweepPolygon(Skin,Opts(),FTransform::Identity,Bevel,Path);
		}
		void Lens(FVector Nose,FVector Axis,double R)
		{
			Tube(Nose-Axis*(1.2*R),Nose-Axis*(.19*R),R,Gasket,24);
			Tube(Nose-Axis*(.21*R),Nose-Axis*(.08*R),R*.84,Edge,24);
			Tube(Nose-Axis*(.1*R),Nose,R*.62,Drive,24);
			Tube(Nose-Axis*(.01*R),Nose+Axis*.0008,R*.23,Lamp);
		}
		void Jet(FVector Tail,double R)
		{
			Ports.Emplace(Tail*L,-X,float(R/.07));
			Tube(Tail,Tail+X*(1.4*R),R,Gasket);
			Tube(Tail+X*(.28*R),Tail+X*(.54*R),1.08*R,Edge);
			Tube(Tail-X*.001,Tail+X*.002,.72*R,Drive);
		}
		void Scout()
		{
			const double Reach=Stream.FRandRange(.277f,.352f);
			Fairing(FVector::ZeroVector,Shell,{{-.431,.101,.063},{-.313,.156,.102},{-.096,.137,.082},{.044,.065,.045}});
			Jet(-X*.499,.075);
			Fairing(Z*.089,Trim,{{-.329,.067,.012},{-.22,.057,.048},{-.071,.024,.009}});
			Bar(-X*.016,X*.371,.082,Trim);
			for(int I=0;I<5+Kit;++I)
			{
				const FVector C=X*(.067+I*.034);
				Tube(C,C+X*.012,.061,I%3?Shell:Inlay,8);
			}
			Fairing(X*.366,Shell,{{-.093,.044,.045},{-.028,.123,.085},{.048,.106,.071},{.106,.054,.036}});
			Lens(X*.4992,X,.046);
			for(double S:{-1.,1.})
			{
				const FVector Root(-.147,S*.109,0),Tip(-.303,S*Reach,-.064);
				Bar(Root,Tip,.054,Shell);
				Bar(Root-X*.11,Tip-X*.041,.038,Trim);
				Bar(Root+Z*.031,Tip+Z*.031,.009,Inlay);
				Fairing(Tip,Shell,{{-.13,.028,.022},{-.061,.046,.045},{.12,.041,.038},{.174,.018,.017}});
				Jet(Tip-X*.169,.03);
				Lens(Tip+X*.19,X,.019);
				for(int K=0;K<5;++K)
				{
					const FVector Slit=Tip+FVector(-.05+.029*K,.044*S,0);
					Bar(Slit-Z*.016,Slit+Z*.016,.008,K==0?Lamp:Gasket);
				}
				Bar({.348,.115*S,.008},{.406,.106*S,.008},.011,Drive);
				Tube({.317,.072*S,.03},{.286,S*(.151+.034*Kit),.101},.008,Edge);
			}
		}
		void Sentry()
		{
			const double Span=Stream.FRandRange(.30f,.39f);
			const int Count=3+Kit;
			Fairing(FVector::ZeroVector,Trim,{{-.409,.074,.069},{-.205,.142,.14},{.095,.113,.119},{.267,.097,.094}});
			Jet(-X*.499,.089);
			Tube(X*.172,X*.31,.132,Shell,10);
			Tube(X*.294,X*.324,.116,Inlay,10);
			Tube(X*.319,X*.393,.09,Gasket,10);
			Lens(X*.439,X,.075);
			for(int I=0;I<Count;++I)
			{
				const double A=I*2.*PI/Count;
				const FVector Out=Y*FMath::Sin(A)+Z*FMath::Cos(A),T=FVector::CrossProduct(X,Out);
				const FVector Elbow=Out*(Span*.71)-X*.175,Pod=Out*Span+X*.014;
				Bar(-X*.216,Elbow,.058,Shell);
				Bar(Elbow,Pod,.048,Trim);
				Tube(Elbow-T*.039,Elbow+T*.039,.043,Inlay);
				Tube(Out*.087+X*.089,Pod,.015,Edge);
				Tube(Pod-X*.131,Pod+X*.116,.055,Shell,8);
				Tube(Pod-X*.107,Pod-X*.069,.06,Gasket,8);
				Lens(Pod+X*.159,X,.049);
				for(int J=-2;J<=2;++J)
				{
					const FVector Rib=Pod+X*(.025*J);
					Tube(Rib,Rib+X*.01,.059,J?Trim:Edge,8);
				}
				const FVector Base=Out*.11+X*.296;
				Tube(Base,Base+X*.204,.009,Edge);
				Tube(Base+X*.16,Base+X*.194,.013,Lamp);
			}
		}
		void Spindle(FVector P,double Height,double Width,int Slot,TArray<FVector2D> Profile)
		{
			for(auto& Point:Profile) { Point*=L; }
			TGuardValue<int32> Use(CurrentMaterialID(),Slot);
			auto& Mesh=Skin->GetMeshRef();
			const int Start=Mesh.MaxTriangleID();
			RevolveX(Skin,P*L,MoveTemp(Profile),36,float(Height),float(Width));
			Mesh.EnableAttributes();
			Mesh.Attributes()->EnableMaterialID();
			for(int I=Start;I<Mesh.MaxTriangleID();++I) { Mesh.Attributes()->GetMaterialID()->SetValue(I,Slot); }
		}
		// Each wing follows a curved path in increasing Y, with a lenticular section.
		void Wing(double S,double Span,double Arch,bool Loop)
		{
			auto Center=[&](double T)
			{
				const double Bend=FMath::Sin(PI*T);
				return FVector(Loop?.12-.267*T:-.006-.313*T*T,S*Span*T,Arch*Bend-.04*T);
			};
			auto Width=[&](double T) { return Loop?.159-.106*T:.224-.174*T; };
			const TArray<FVector2D> Cut={{-1,0},{-.79,-.52},{-.21,-1},{.43,-.84},{.87,-.36},
				{1,0},{.87,.36},{.43,.84},{-.21,1},{-.79,.52}};
			TGuardValue<int32> Use(CurrentMaterialID(),Arch<0?Trim:Shell);
			TArray<FTransform> Path;
			for(int J=0;J<=30;++J)
			{
				const double T=S>0?J/30.:1.-J/30.;
				Path.Emplace(FRotator(0,90,0),Center(T)*L,FVector(1.,Width(T)*L,(.053-.033*T)*L));
			}
			PF::AppendSweepPolygon(Skin,Opts(),FTransform::Identity,Cut,Path);
			const double Face=Arch<0?-1.:1.;
			for(int I=1;I<10;++I)
			{
				const double T=I*.093;
				const FVector C=Center(T)+Z*(Face*(.053-.033*T));
				const double W=Width(T);
				const FVector A=C-X*(W*.47)-Z*(Face*.006),B=C+X*(W*.36);
				Tube(A,B,.006,I%3?Inlay:Edge);
				if(I%3==0) { Tube(B,B+X*.019,.004,Lamp); }
			}
		}
		void Romulan(bool Loop)
		{
			const double Span=Stream.FRandRange(.335f,.446f);
			const double Arch=Loop?.131+.033*Kit:.042+.025*Kit;
			Spindle(FVector::ZeroVector,.72,1.,Shell,{{0,-.445},{.042,-.421},{.088,-.22},{.13,.052},
				{.113,.23},{.094,.329},{.067,.424},{.035,.482},{0,.489}});
			Spindle(X*.197+Z*.057,.54,1.,Trim,{{0,-.17},{.072,-.054},{.088,.03},{.061,.117},{0,.161}});
			Lens(X*.4992,X,.036);
			Jet(-X*.499,.067);
			for(double S:{-1.,1.})
			{
				Wing(S,Span,Arch,Loop);
				if(Loop) { Wing(S,Span,-Arch,true); }
				const FVector Tip(Loop?-.147:-.319,S*Span,-.04);
				Spindle(Tip,.82,1.,Trim,{{0,-.11},{.034,-.087},{.049,-.02},{.045,.106},{.02,.185},{0,.207}});
				Jet(Tip-X*.144,.033);
				Lens(Tip+X*.208,X,.018);
				Bar(Tip+FVector(-.048,.044*S,0),Tip+FVector(.101,.042*S,0),.009,Drive);
				Tube({.23,.09*S,.024},{.371,.071*S,.009},.012,Inlay);
				Lens({.364,.078*S,.009},Y*S,.022);
				for(int J=0;J<Kit+3;++J)
				{
					const FVector P(.123+.024*J,.116*S,0);
					Bar(P-Z*.009,P+Z*.009,.006,Lamp);
				}
			}
			if(Loop)
			{
				for(int I=-1;I<=1;++I)
				{
					const FVector P(-.045,0,.108*I);
					Tube(P-Z*.06,P+Z*.06,.029,Edge);
					Lens(P+X*.036,X,.027);
				}
			}
			else { Tube({-.105,0,.069},{.177,0,.091},.012,Edge); }
		}
	};
	void Generate(EAlienProbeType Type,int32 Seed,UDynamicMesh* Skin,UDynamicMesh* DriveMesh,UDynamicMesh* Lamps,TArray<FRcsNozzle>& Ports)
	{
		FPackage P{Skin,DriveMesh,Lamps,Ports,Spec(Type).Length,int(uint32(Seed)%3u),FRandomStream(Seed)};
		switch(Type)
		{
		case EAlienProbeType::KlingonScout: P.Scout(); break;
		case EAlienProbeType::KlingonSentry: P.Sentry(); break;
		case EAlienProbeType::RomulanGlider: P.Romulan(false); break;
		case EAlienProbeType::RomulanWatcher: P.Romulan(true); break;
		}
	}
}

AAlienProbe::AAlienProbe()
{
	SizeCm=SlonkAlienProbes::Spec(Design).Length;
	WindowGlow=0.f;
	MaxHealth=8.f;
	HullMetallic=.46f;
	HullRoughness=.41f;
	GlowIntensity=10.f;
	Engines=CreateDefaultSubobject<URcsThrusterComponent>(TEXT("ProbeExhaust"));
	Engines->SetupAttachment(Root);
	Engines->MaxLights=0;
	Engines->Intensity=15.f;
	Engines->FlareIntensity=20.f;
	Engines->AttackRate=11.f;
	Engines->DecayRate=9.f;
}

AAlienProbe* AAlienProbe::SpawnProbe(UWorld* World,const FTransform& Pose,EAlienProbeType Type,int32 DesignSeed)
{
	if(!World) { return nullptr; }
	auto* Probe=World->SpawnActorDeferred<AAlienProbe>(StaticClass(),Pose,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if(Probe)
	{
		Probe->Design=Type;
		Probe->Seed=DesignSeed;
		Probe->SizeCm=SlonkAlienProbes::Spec(Type).Length;
		Probe->VesselName=SlonkAlienProbes::Spec(Type).Label;
		Probe->FinishSpawning(Pose);
	}
	return Probe;
}

void AAlienProbe::BuildMeshes(UDynamicMesh* HullMesh,UDynamicMesh* GlowMesh,FRandomStream& Rng)
{
	ReleaseCloakVisuals();
	bConceal=false;
	const auto Data=SlonkAlienProbes::Spec(Design);
	SizeCm=Data.Length;
	if(Data.Cloaks)
	{
		HullColor={.119f,.356f,.229f};
		HullAccentColors={{.021f,.042f,.047f},{.043f,.151f,.128f},{.238f,.484f,.226f},{.49f,.325f,.12f}};
		GlowColor={.052f,1.f,.382f};
		WarmGlowColor={1.f,.75f,.37f};
	}
	else
	{
		HullColor={.206f,.253f,.177f};
		HullAccentColors={{.032f,.039f,.04f},{.083f,.121f,.108f},{.47f,.057f,.023f},{.47f,.38f,.161f}};
		GlowColor={1.f,.047f,.018f};
		WarmGlowColor={1.f,.471f,.123f};
	}
	TArray<FRcsNozzle> Ports;
	SlonkAlienProbes::Generate(Design,Seed,HullMesh,GlowMesh,WarmMesh,Ports);
	Engines->PlumeWidth=SizeCm*.105f;
	Engines->PlumeLength=SizeCm*.221f;
	Engines->SetNozzles(Ports);
	SetEnginePower(PowerSetting);
}

void AAlienProbe::OnMeshesBuilt()
{
	for(int I=0;I<AccentMIDs.Num();++I)
	{
		if(auto* Mat=AccentMIDs[I].Get())
		{
			Mat->SetScalarParameterValue(TEXT("Roughness"),I==0?.59f:I==3?.30f:.41f);
			Mat->SetScalarParameterValue(TEXT("Metallic"),I==3?.71f:.36f);
		}
	}
	SetMainVisible(!bBeyondHorizon);
}

void AAlienProbe::SetEnginePower(float Power)
{
	PowerSetting=FMath::Clamp(Power,0.f,1.f);
	Engines->SetDemand(FVector::ZeroVector,FVector(PowerSetting*(1.f-FMath::SmoothStep(0.f,.16f,CloakPhase)),0,0));
}

bool AAlienProbe::SetProbeCloaked(bool bEnable)
{
	if(!bBuilt || bDying || !SlonkAlienProbes::Spec(Design).Cloaks) { return false; }
	if(bEnable && !PrepareCloak()) { return false; }
	bConceal=bEnable;
	return true;
}

void AAlienProbe::SetMainVisible(bool bVisible)
{
	Super::SetMainVisible(bVisible && CloakPhase<1.f);
	const bool Lit=bVisible && CloakPhase<.19f;
	Glow->SetVisibility(Lit);
	GlowWarm->SetVisibility(Lit);
	Engines->SetVisibility(Lit,true);
	if(CloakField) { CloakField->SetVisibility(bVisible && CloakPhase>.1f && CloakPhase<1.f); }
}

void AAlienProbe::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if(bDying)
	{
		SetEnginePower(0.f);
		ReleaseCloakVisuals();
		return;
	}
	const float Target=bConceal?1.f:0.f;
	if(CloakPhase==Target) { return; }
	CloakPhase=FMath::FInterpConstantTo(CloakPhase,Target,DeltaSeconds,1.f/FMath::Max(.1f,TransitionSeconds));
	RevealWeight=FMath::FInterpConstantTo(RevealWeight,1.f-Target,DeltaSeconds,6.f);
	if(CloakPhase==Target) { RevealWeight=0.f; }
	ApplyCloak();
	SetEnginePower(PowerSetting);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAlienProbeTest,"Slonk.Vessel.AlienProbes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkAlienProbeTest::RunTest(const FString&)
{
	using namespace SlonkAlienProbes;
	TSet<uint32> Shapes;
	for(auto Type:{EAlienProbeType::KlingonScout,EAlienProbeType::KlingonSentry,EAlienProbeType::RomulanGlider,EAlienProbeType::RomulanWatcher})
	{
		const double Length=Spec(Type).Length;
		TestEqual(TEXT("Only Romulan probes cloak"),Spec(Type).Cloaks,Type==EAlienProbeType::RomulanGlider || Type==EAlienProbeType::RomulanWatcher);
		for(int SeedValue:{0,1,2,99,101,-1})
		{
			uint32 First=0;
			for(int Pass=0;Pass<2;++Pass)
			{
				auto* Body=NewObject<UDynamicMesh>();
				auto* Cool=NewObject<UDynamicMesh>();
				auto* Warm=NewObject<UDynamicMesh>();
				TArray<FRcsNozzle> Ports;
				Generate(Type,SeedValue,Body,Cool,Warm,Ports);
				TestEqual(TEXT("Engine layout"),Ports.Num(),Type==EAlienProbeType::KlingonSentry?1:3);
				for(const auto& Port:Ports)
				{
					TestTrue(TEXT("Outward exhaust"),Port.Position.X<0 && Port.Size>0 && Port.ExhaustDir.Equals(-X));
				}
				FBox Bounds(ForceInit);
				int Invalid=0;
				uint32 Hash=0;
				for(auto* Part:{Body,Cool,Warm})
				{
					const auto& Mesh=Part->GetMeshRef();
					TSet<int> Slots;
					for(int I:Mesh.TriangleIndicesItr())
					{
						const int Id=Mesh.Attributes()->GetMaterialID()->GetValue(I);
						Slots.Add(Id);
						if(Id<0 || Id>(Part==Body?4:0) || !(Mesh.GetTriArea(I)>.00001)) { ++Invalid; }
						Hash=HashCombineFast(Hash,GetTypeHash(Id));
					}
					TestEqual(TEXT("Populated finishes"),Slots.Num(),Part==Body?5:1);
					for(int I:Mesh.VertexIndicesItr())
					{
						const FVector V=Mesh.GetVertex(I);
						Bounds+=V;
						if(!(V.Size()<Length*.78)) { ++Invalid; }
						Hash=HashCombineFast(Hash,GetTypeHash(V));
					}
				}
				TestEqual(TEXT("Valid geometry"),Invalid,0);
				TestTrue(TEXT("Nominal length"),FMath::Abs(Bounds.GetSize().X-Length)<.02);
				if(Pass) { TestEqual(TEXT("Repeatable layout"),Hash,First); }
				else { First=Hash; Shapes.Add(Hash); }
			}
		}
	}
	TestEqual(TEXT("Distinct hulls"),Shapes.Num(),24);
	return true;
}
#endif
