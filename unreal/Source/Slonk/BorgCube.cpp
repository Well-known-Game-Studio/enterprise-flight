#include "BorgCube.h"
#include "HullScarComponent.h"

#include "Components/DynamicMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "MeshPrims.h"
#include "PhysicsEngine/AggregateGeom.h"
#include "Kismet/GameplayStatics.h"
#include "PhaserBeam.h"
#include "PhotonTorpedo.h"
#include "ShipSystemsComponent.h"
#include "SlonkMaterials.h"
#include "StarshipPawn.h"
#include "UDynamicMesh.h"

ABorgCube::ABorgCube()
{
	MaxHealth = 6000.f;
	SizeCm = 300000.f;
	DeathSeconds = 3.f;
	LoadWeight = 4.f;
	// Recesses get their green spill from the depth of the geometry.
	HullMaterial=TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_BorgStructure.M_BorgStructure")));
	HullColor=FLinearColor(.054f,.068f,.062f);
	HullAccentColors={ FLinearColor(.101f,.122f,.102f), FLinearColor(.123f,.100f,.077f), FLinearColor(.084f,.099f,.106f) };
	WarmGlowColor=FLinearColor(.78f,.65f,.34f);
	// Keep a single collision box independent of the generated detail.
	if (Hull)
	{
		Hull->CollisionType = ECollisionTraceFlag::CTF_UseSimpleAsComplex;
	}
	HullRoughness=.64f;
	HullMetallic=.43f;
	HullSpecular=.35f;
	GlowColor=FLinearColor(.078f,1.f,.235f);
	GlowIntensity=38.f;
	VesselName = TEXT("Borg cube");
	bDeclares = false;
	BeamMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SlonkMaterials::BorgBeamPath));
}

namespace SlonkBorg
{
	// Coordinates are thousandths of a side. Reuse a right-handed frame on
	// each face, and rotate it a quarter turn for transverse service runs.
	struct FFrame
	{
		FVector U,V,N;
		FVector At(double X,double Y,double Height) const { return U*X+V*Y+N*Height; }
		FFrame Turn() const { return {V,-U,N}; }
	};

	struct FSurface
	{
		UDynamicMesh *Hull,*Green,*Pilot;
		FRandomStream& Stream;
		double Unit;

		double Pick(double Low,double High) { return Low+Stream.FRand()*(High-Low); }

		// Negative slots select the two emissive meshes. Their single slot
		// retains the vessel's existing power and damage behaviour.
		UDynamicMesh* Part(int32 Slot) const
		{
			SlonkMesh::CurrentMaterialID()=FMath::Max(0,Slot);
			return Slot==-1 ? Green : Slot==-2 ? Pilot : Hull;
		}

		void Block(const FFrame& F,int32 Slot,double X,double Y,double Bottom,double W,double H,double Thick)
		{
			const FVector D=F.U.GetAbs()*W+F.V.GetAbs()*H+F.N.GetAbs()*Thick;
			SlonkMesh::Box(Part(Slot),F.At(X,Y,Bottom+Thick*.5)*Unit,D*Unit);
		}

		void Pipe(int32 Slot,FVector A,FVector B,double Radius,int Sides=6)
		{
			SlonkMesh::CylinderBetween(Part(Slot),A*Unit,B*Unit,float(Radius*Unit),Sides);
		}

		// The core is visible through the gaps. Conduits sit below the
		// armour, with alternating cross ties and service bridges above.
		void Trench(const FFrame& F,double X,double Y,double Run,double Width)
		{
			const double Start=X-Run*.5, End=X+Run*.5;
			const int Count=Width>26. ? 3 : 2;
			for (int I=0; I<Count; ++I)
			{
				const double At=Y+Width*((I+.5)/Count-.5);
				const double R=Width/Count*Pick(.21,.41);
				const double Level=Pick(447.,455.)+R;
				Pipe(I==0 ? 2 : 3,F.At(Start,At,Level),F.At(End,At,Level),R);
			}
			const double Pitch=Pick(37.,69.);
			for (double T=Start+Pitch*.41; T<End-8.; T+=Pitch)
			{
				const double Top=Pick(462.,476.);
				Block(F,1,T,Y,Top,Pick(3.,7.),Width+13.,4.);
				for (double S : {-1.,1.})
				{
					Block(F,0,T,Y+S*(Width*.5-1.),443.,4.,4.,Top-442.);
				}
				if (Width>22.)
				{
					Pipe(3,F.At(T+2.,Y-Width*.55,Top+2.),F.At(T+Pitch*.41,Y+Width*.55,Top-3.),1.9);
					if (Stream.FRand()<.54f)
					{
						Block(F,-1,T+Pitch*.32,Y-Width*.28,448.,Pitch*.31,Width*.14,1.6);
					}
				}
			}
		}

		// An open slot between raised shoulders. Leave the emitting strips
		// visible between the shutters even at a shallow viewing angle.
		void Vent(const FFrame& F,double X,double Y,double W,double H,double Top)
		{
			const double Opening=H*Pick(.24,.51);
			const double Floor=Top-Pick(9.,16.);
			Block(F,0,X,Y,443.,W,H,Floor-443.);
			for (double Sign : {-1.,1.})
			{
				Block(F,3,X,Y+Sign*(H+Opening)*.25,Floor-.4,W,(H-Opening)*.5,Top-Floor+.4);
				Block(F,1,X,Y+Sign*(Opening*.5+2.),Top-.5,W*.94,3.,3.);
				Block(F,-1,X,Y+Sign*Opening*.21,Floor+.15,W*.84,Opening*.16,1.2);
			}
			const int Bars=FMath::Clamp(int(W/Pick(6.,12.)),5,16);
			for (int I=0; I<Bars; ++I)
			{
				const double A=X+W*((I+.5)/Bars-.5);
				const double Width=W*(I%4==0 ? .79 : .48)/Bars;
				Block(F,I%4==0 ? 3 : 0,A,Y,Top-5.,Width,Opening+4.,5.7);
			}
			Pipe(2,F.At(X-W*.48,Y,Top-6.),F.At(X+W*.48,Y,Top-6.),2.);
		}

		// Twin pressure drums under a perforated walkway. The transverse
		// headers carry the pipes into the two side walls of the bay.
		void Plant(const FFrame& F,double X,double Y,double W,double H,double Top)
		{
			const double R=FMath::Min3(H*.165,W*.12,(Top-448.)*.5);
			const double Level=Top-R-3.;
			const double End=W*.391;
			Block(F,0,X,Y,443.,W,H,Level-R-443.);
			for (double Side : {-1.,1.})
			{
				const double C=Y+Side*H*.226;
				Block(F,1,X+Side*W*.44,Y,444.,W*.113,H,Top-442.);
				Pipe(Side>0. ? 1 : 3,F.At(X-End,C,Level),F.At(X+End,C,Level),R,10);
				for (int J=-2; J<=2; ++J)
				{
					const double T=X+J*W*.146;
					Pipe(2,F.At(T-1.,C,Level),F.At(T+1.,C,Level),R+1.4,10);
				}
				Pipe(3,F.At(X-End,C+R*.42,Level+R),F.At(X+End,C+R*.42,Level+R),1.6);
			}
			Block(F,-1,X,Y,Level-.8,W*.735,H*.078,1.4);
			const double At=X+W*Pick(-.23,.23);
			for (int J=0; J<5; ++J)
			{
				Block(F,J%2 ? 0 : 1,At+(J-2)*3.5,Y,Top-2.,1.9,H*.9,4.5);
			}
			Pipe(0,F.At(X-End,Y-H*.43,Top+1.),F.At(X+End,Y+H*.39,Top+1.),2.2);
		}

		void Plate(const FFrame& F,double X,double Y,double W,double H)
		{
			const double Top=Pick(464.,486.);
			const double Kind=Stream.FRand();
			if (Kind<.16 && H>52.)
			{
				Vent(F,X,Y,W,H,Top);
				return;
			}
			if (Kind>=.16 && Kind<.31 && H>51.)
			{
				Plant(F,X,Y,W,H,Top);
				return;
			}
			const double Step=H*Pick(.22,.53);
			const double Join=Y-H*.5+Step;
			const double Offset=Pick(-9.,7.);
			Block(F,Stream.RandRange(0,1),X,Y+(Step+2.)*.5,443.,W,H-Step-2.,Top-443.);
			Block(F,3,X,Y-(H-Step+2.)*.5,443.,W*.96,Step-2.,Top+Offset-443.);

			// Offset a pair of trunk lines around a raised manifold.
			const double Run=Top+Offset+2.;
			const double A=X-W*.46, B=X+W*.44;
			for (int J=0; J<2; ++J)
			{
				const double Along=Join-Step*(.29+.37*J);
				Pipe(J==0 ? 2 : 0,F.At(A,Along,Run),F.At(B,Along,Run),FMath::Min(2.8,Step*.14));
			}
			for (double Side : {-1.,1.})
			{
				Block(F,1,X+Side*W*.29,Join-Step*.48,Run-3.,4.2,Step*.87,6.5);
			}
			const double Middle=Join+(H-Step)*.5;
			const double Room=H-Step-3.;
			if (Kind<.39)
			{
				// Valve hubs with a sunken emitter, annular flange and radial feeds.
				const double Radius=FMath::Min(W*.35,Room*.39);
				const FVector Base=F.At(X,Middle,Top);
				Pipe(1,Base-F.N,Base+F.N*5.,Radius,14);
				Pipe(3,Base+F.N*4.,Base+F.N*7.,Radius*.79,14);
				Pipe(Kind<.355 ? -1 : 2,Base+F.N*6.95,Base+F.N*7.8,Radius*.52,12);
				Pipe(0,Base+F.N*7.2,Base+F.N*10.,Radius*.419,12);
				for (int J=0; J<5; ++J)
				{
					const double Angle=2.*PI*J/5.;
					const FVector Arm=F.U*FMath::Cos(Angle)+F.V*FMath::Sin(Angle);
					Pipe(2,Base+Arm*(Radius*.35)+F.N*9.,Base+Arm*(Radius*1.21)+F.N,1.6);
				}
			}
			else if (Kind<.66)
			{
				const int Count=Stream.RandRange(5,10);
				const double Pitch=W*.82/Count;
				const double Length=Pick(.55,.92)*Room;
				Block(F,0,X,Middle,Top-.5,W*.91,Length,3.5);
				for (int J=0; J<Count; ++J)
				{
					Block(F,J%4==0 ? 2 : 3,X+Pitch*(J-.5*(Count-1)),Middle,Top+2.,Pitch*.48,Length*.97,Pick(3.,9.));
				}
			}
			else
			{
				for (int J=0; J<3; ++J)
				{
					const double C=X+W*(J-1)*.303;
					const double Rise=Pick(4.,11.);
					const double Len=Pick(.47,.91)*Room;
					Block(F,J,C,Middle,Top-.5,W*.277,Len,Rise+.5);
					Block(F,3,C,Middle+Len*.17,Top+Rise-.1,W*.19,Len*.24,2.1);
					if (J==1 || Stream.FRand()<.35f)
					{
						const int Lights=Stream.RandRange(2,5);
						for (int K=0; K<Lights; ++K)
						{
							Block(F,J==1 ? -1 : -2,C+W*.17*((K+.5)/Lights-.5),Middle-Len*.21,Top+Rise+.06,W*.092/Lights,1.6,.54);
						}
					}
				}
			}
		}

		// Split the longer dimension. A large split reserves a deep trunk
		// channel, smaller ones leave just enough room for a cable pair.
		void Divide(FFrame F,double X,double Y,double W,double H)
		{
			if (W<H)
			{
				F=F.Turn();
				const double OldX=X;
				X=Y; Y=-OldX;
				Swap(W,H);
			}
			if (W<Pick(119.,164.))
			{
				Plate(F,X,Y,W,H);
				return;
			}
			const double Gap=W>330. ? Pick(24.,43.) : Pick(9.,18.);
			const double Left=(W-Gap)*Pick(.415,.585);
			const double Right=W-Gap-Left;
			const double Cut=X+.5*(Left-Right);
			Trench(F.Turn(),Y,-Cut,H,Gap);
			Divide(F,X-(Right+Gap)*.5,Y,Left,H);
			Divide(F,X+(Left+Gap)*.5,Y,Right,H);
		}

		void Face(const FFrame& F)
		{
			Divide(F,0.,0.,928.,928.);
			// Interrupted runs at two elevations. Each has feet that descend
			// into the substructure, including where it spans a service gap.
			for (int I=0; I<16; ++I)
			{
				const FFrame Frame=I%2 ? F.Turn() : F;
				const double Length=Pick(145.,418.);
				const double X=Pick(-452.+Length*.5,452.-Length*.5);
				const double Y=(I/2-3.5)*110.+Pick(-31.,31.);
				const double Level=I%2 ? 498. : 490.;
				const double Dia=Pick(2.3,4.);
				const double Start=X-Length*.5,End=X+Length*.5;
				for (int K=-1; K<=1; ++K)
				{
					const double Lane=Y+K*Dia*1.48;
					Pipe(K==0 ? 2 : 3,Frame.At(Start,Lane,Level),Frame.At(End,Lane,Level),Dia*(K==0?.79:.52));
				}
				const int Steps=int(Length/57.)+1;
				for (int J=0; J<=Steps; ++J)
				{
					const double At=FMath::Lerp(Start,End,double(J)/Steps);
					Block(Frame,0,At,Y,443.,5.,Dia*4.4,Level-443.+3.1);
					Block(Frame,1,At,Y,Level+2.7,6.3,Dia*5.,1.8);
					if (J==0 || J==Steps)
					{
						const double Sign=J==0 ? -1. : 1.;
						for (double Side : {-1.,1.})
						{
							const double Lane=Y+Side*Dia*1.48;
							const FVector Elbow=Frame.At(At+Sign*6.,Lane,Level-6.);
							Pipe(3,Frame.At(At-Sign*1.3,Lane,Level),Elbow,Dia*.61);
							Pipe(3,Elbow,Frame.At(At+Sign*6.,Lane,445.),Dia*.61);
						}
					}
				}
			}
		}

		// Wrap each edge once. V points across one adjoining face, N across
		// the other. A broken sequence of straps replaces the solid picture frame.
		void Edge(const FFrame& F)
		{
			Block(F,0,0.,461.,440.,918.,36.,40.);
			for (int J=0; J<3; ++J)
			{
				Pipe(J==1 ? 2 : 3,F.At(-473.,460.+11.*J,489.-J*6.),F.At(473.,460.+11.*J,489.-J*6.),3.8);
			}
			double At=-464.;
			while (At<455.)
			{
				const double W=FMath::Min(Pick(19.,61.),464.-At);
				const double C=At+W*.5;
				const double Ridge=Pick(483.,499.);
				Block(F,1,C,471.,448.,W,16.,Ridge-448.);
				Block(F,3,C,485.,448.,W*.84,13.,Ridge-456.);
				Block(F,0,C,479.,Ridge-9.,W*.42,34.,8.);
				At+=W+Pick(3.,15.);
			}
		}
	};

	void Build(UDynamicMesh* Hull,UDynamicMesh* Green,UDynamicMesh* Pilot,FRandomStream& Stream,double Size)
	{
		TGuardValue<int32> Slot(SlonkMesh::CurrentMaterialID(),0);
		FSurface Surface{Hull,Green,Pilot,Stream,Size*.001};
		SlonkMesh::Box(Hull,FVector::ZeroVector,FVector(Size*.888));
		const FVector Axes[]={FVector::ForwardVector,FVector::RightVector,FVector::UpVector};
		for (int Axis=0; Axis<3; ++Axis)
		{
			const FVector N=Axes[Axis];
			const FVector U=Axes[(Axis+1)%3];
			const FVector V=Axes[(Axis+2)%3];
			for (double Sign : {-1.,1.})
			{
				Surface.Face({U,V*Sign,N*Sign});
				for (double Side : {-1.,1.}) { Surface.Edge({U*(Sign*Side),V*Side,N*Sign}); }
			}
		}
		for (int K=0; K<8; ++K)
		{
			const FVector Corner(K&1 ? 1. : -1.,K&2 ? 1. : -1.,K&4 ? 1. : -1.);
			SlonkMesh::Box(Hull,Corner*(Size*.463),FVector(Size*.052));
		}
	}
}

void ABorgCube::BuildMeshes(UDynamicMesh* HM, UDynamicMesh* GM, FRandomStream& Rng)
{
	SlonkBorg::Build(HM,GM,WarmMesh ? WarmMesh : GM,Rng,SizeCm);
}

void ABorgCube::OnMeshesBuilt()
{
	Super::OnMeshesBuilt();
	if (!Hull)
	{
		return;
	}
	FKAggregateGeom Geom;
	FKBoxElem Box(SizeCm, SizeCm, SizeCm);
	Geom.BoxElems.Add(Box);
	Hull->SetSimpleCollisionShapes(Geom, true);
}

EVesselPosture ABorgCube::GetPosture() const
{
	return !bHostile || IsDying() ? EVesselPosture::Passive : !bCharging ? EVesselPosture::Closing : ChargeLeft > 0.f ? EVesselPosture::Charging : EVesselPosture::Firing;
}

bool ABorgCube::ArmWeapons(double Dist, float DeltaTime)
{
	// Her weapons come up as she comes within their reach, and stay up while the fight goes on; left well behind she lets
	// them go cold, and has it all to do again.
	if (bCharging && Dist > BeamRangeCm * 1.75) { bCharging = false; }
	if (!bCharging && Dist < BeamRangeCm * 1.5) { bCharging = true; ChargeLeft = ChargeSeconds; BeamTimer = 0.f; TorpedoTimer = 3.f; bBeamOn = false; }
	if (!bCharging) { return false; }
	if (ChargeLeft > 0.f) { ChargeLeft -= DeltaTime; return false; }
	return true;
}

void ABorgCube::StopBeam()
{
	if (CuttingBeam)
	{
		CuttingBeam->Destroy();
		CuttingBeam = nullptr;
	}
	bBeamOn = false;
}

void ABorgCube::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopBeam();
	Super::EndPlay(EndPlayReason);
}

void ABorgCube::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (IsDying())
	{
		StopBeam();
		return;
	}
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (!Player || bBeyondHorizon)
	{
		StopBeam();
		return;
	}
	const FVector Here = GetActorLocation();
	const FVector ToPlayer = Player->GetActorLocation() - Here;
	const double Dist = ToPlayer.Size();
	if (Dist < 1.0)
	{
		return;
	}
	const FVector Dir = ToPlayer / Dist;
	// Hysteresis: aggro inside the range, give up at twice it. (A ship that can do nothing more to them they no longer see.)
	const AStarshipPawn* Ship = Cast<AStarshipPawn>(Player);
	const bool bNoThreat = Ship && Ship->Systems && Ship->Systems->IsCrippled();
	if (!bHostile && !bNoThreat && Dist < AggroRangeCm) { bHostile = true; }
	if (bHostile && (bNoThreat || Dist > AggroRangeCm * 2.0)) { bHostile = false; }
	if (!bHostile || bTractored)
	{
		StopBeam();
		Velocity = FVector::ZeroVector;
		bCharging = false;
		return;
	}

	// Turn a face onto the player and close to the hold range.
	const FQuat Want = FRotationMatrix::MakeFromXZ(Dir, FVector::UpVector).ToQuat();
	SetActorRotation(FQuat::Slerp(GetActorQuat(), Want, FMath::Clamp(TurnRate * DeltaTime, 0.f, 1.f)));
	const double WantSpeed = Dist > HoldRangeCm ? ApproachSpeed : 0.0;
	const FVector DesiredV = Dir * WantSpeed;
	Velocity += (DesiredV - Velocity).GetClampedToMaxSize(ApproachSpeed * 0.5 * DeltaTime);
	SetActorLocation(Here + Velocity * DeltaTime);
	if (Root) { Root->ComponentVelocity = Velocity; }
	WreckVelocity = Velocity;

	if (!ArmWeapons(Dist, DeltaTime)) { StopBeam(); return; }

	// Cutting beam: bursts with pauses, straight at the player's hull.
	BeamTimer -= DeltaTime;
	if (BeamTimer <= 0.f)
	{
		bBeamOn = !bBeamOn;
		BeamTimer = bBeamOn ? BeamBurstSeconds : BeamPauseSeconds;
		if (!bBeamOn) { StopBeam(); }
	}
	if (bBeamOn && Dist < BeamRangeCm)
	{
		if (!CuttingBeam)
		{
			FActorSpawnParameters P;
			P.Owner = this;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			CuttingBeam = World->SpawnActorDeferred<APhaserBeam>(APhaserBeam::StaticClass(), GetActorTransform(), this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (CuttingBeam)
			{
				CuttingBeam->BeamColor = WeaponColor;
				CuttingBeam->BeamMaterial = BeamMaterial;
				CuttingBeam->BeamThickness = 900.f;
				UGameplayStatics::FinishSpawningActor(CuttingBeam, GetActorTransform());
			}
		}
		if (CuttingBeam)
		{
			const FVector Start = Here + Dir * SizeCm * 0.5;
			// The player's box ignores visibility traces, so aim at the near side of the hull directly.
			const double PlayerR = Player->GetComponentsBoundingBox().GetExtent().GetMax();
			const FVector Impact = Player->GetActorLocation() - Dir * PlayerR * 0.6;
			CuttingBeam->SetBeam(Start, SlonkImpact::BeamFrom(Start, Player, Impact, Dir), true);
			FHitResult Hit;
			Hit.ImpactPoint = Impact;
			Hit.Location = Impact;
			Hit.ImpactNormal = -Dir;
			Hit.Normal = -Dir;
			Hit.HitObjectHandle = FActorInstanceHandle(Player);
			UGameplayStatics::ApplyPointDamage(Player, BeamDamagePerSecond * DeltaTime, Dir, Hit, nullptr, this, nullptr);
		}
	}
	else
	{
		StopBeam();
	}

	// Torpedoes.
	TorpedoTimer -= DeltaTime;
	if (TorpedoTimer <= 0.f && Dist < BeamRangeCm * 1.5)
	{
		TorpedoTimer = TorpedoInterval;
		FActorSpawnParameters P;
		P.Owner = this;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Tube = Here + Dir * SizeCm * 0.55;
		if (APhotonTorpedo* T = World->SpawnActorDeferred<APhotonTorpedo>(APhotonTorpedo::StaticClass(), FTransform(Dir.Rotation(), Tube), this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			T->GlowColor = WeaponColor;
			T->Damage = 14.f;
			UGameplayStatics::FinishSpawningActor(T, FTransform(Dir.Rotation(), Tube));
			T->Launch(Dir, Velocity.Size(), Player, Dir);
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "DynamicMesh/DynamicMeshAABBTree3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBorgStructureTest,"Slonk.Vessel.BorgStructure",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FBorgStructureTest::RunTest(const FString&)
{
	using namespace UE::Geometry;
	constexpr double Size=300000.;
	auto BuildSignature=[&](int32 LayoutSeed)
	{
		FRandomStream Stream(LayoutSeed);
		auto* Structure=NewObject<UDynamicMesh>();
		auto* Power=NewObject<UDynamicMesh>();
		auto* Indicators=NewObject<UDynamicMesh>();
		SlonkBorg::Build(Structure,Power,Indicators,Stream,Size);
		uint32 Signature=0;
		int32 Cost=0;
		for (auto* Part : {Structure,Power,Indicators})
		{
			const auto& Mesh=Part->GetMeshRef();
			Cost+=Mesh.TriangleCount();
			FBox Bounds(ForceInit);
			int32 Mask=0;
			for (int32 Vertex : Mesh.VertexIndicesItr())
			{
				const FVector P=Mesh.GetVertex(Vertex);
				Bounds+=P/Size;
				Signature=HashCombineFast(Signature,GetTypeHash(P));
			}
			for (int32 Tri : Mesh.TriangleIndicesItr())
			{
				const int32 Slot=Mesh.Attributes()->GetMaterialID()->GetValue(Tri);
				if (Slot<0 || Slot>3 || !(Mesh.GetTriArea(Tri)>.001))
				{
					AddError(TEXT("Invalid Borg triangle or material slot"));
					return 0u;
				}
				Mask|=1<<Slot;
			}
			TestEqual(TEXT("material coverage"),Mask,Part==Structure ? 15 : 1);
			TestTrue(TEXT("surface stays close to collision box"),Bounds.Min.GetMin()>=-.506 && Bounds.Max.GetMax()<=.506);
			TestTrue(TEXT("all six faces built"),Bounds.Min.GetMax()<-.43 && Bounds.Max.GetMin()>.43);
		}
		TestTrue(TEXT("combined geometry budget"),Cost<400000);

		// Sample rays from recessed emitters out through the shell. Looking
		// for green triangles alone used to count lamps buried in solid plates.
		const FDynamicMeshAABBTree3 Skin(&Structure->GetMeshRef());
		const auto& Lights=Power->GetMeshRef();
		int32 VisibleFaces=0;
		for (int32 Tri : Lights.TriangleIndicesItr())
		{
			const FVector P=Lights.GetTriCentroid(Tri);
			const FVector Abs=P.GetAbs();
			const int Axis=Abs.X>=FMath::Max(Abs.Y,Abs.Z) ? 0 : (Abs.Y>Abs.Z ? 1 : 2);
			const int Bit=1<<(Axis*2+(P[Axis]>0. ? 1 : 0));
			if ((VisibleFaces&Bit) || FMath::Abs(P[Axis])>.475*Size) { continue; }
			FVector Out=FVector::ZeroVector;
			Out[Axis]=FMath::Sign(P[Axis]);
			if (Lights.GetTriNormal(Tri).Dot(Out)>.99 && Skin.FindNearestHitTriangle(FRay3d(P,Out))==IndexConstants::InvalidID)
			{
				VisibleFaces|=Bit;
			}
		}
		TestEqual(TEXT("recessed power visible through all six faces"),VisibleFaces,63);
		return Signature;
	};
	const uint32 First=BuildSignature(68);
	TestEqual(TEXT("repeatable surface"),BuildSignature(68),First);
	TestTrue(TEXT("different layouts"),BuildSignature(12345)!=First);
	return true;
}
#endif
