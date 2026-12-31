#include "BorgCube.h"
#include "HullScarComponent.h"

#include "Components/DynamicMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "SlonkLoadSubsystem.h"
#include "Tasks/Task.h"
#include "PhysicsEngine/AggregateGeom.h"
#include "Kismet/GameplayStatics.h"
#include "PhaserBeam.h"
#include "Materials/MaterialInstanceDynamic.h"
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
	bSuppliesNormals = true;
	// Recesses get their green spill from the depth of the geometry.
	HullMaterial=TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_BorgStructure.M_BorgStructure")));
	HullColor=FLinearColor(.054f,.068f,.062f);
	HullAccentColors={ FLinearColor(.101f,.122f,.102f), FLinearColor(.123f,.100f,.077f), FLinearColor(.084f,.099f,.106f) };
	WarmGlowColor=FLinearColor(.78f,.65f,.34f);
	// Keep a single collision box independent of the generated detail.
	if (Hull)
	{
		Hull->SetComplexAsSimpleCollisionEnabled(false,false);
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

	using UE::Geometry::FDynamicMesh3;
	using UE::Geometry::FIndex3i;

	// Worker-owned geometry. No component, material instance, global slot
	// state or GeometryScript calls are needed while laying out a face.
	struct FStructure
	{
		FDynamicMesh3 Hull,Green,Pilot;
		TArray<FChamber> Chambers;
	};

	struct FWriter
	{
		FDynamicMesh3& Mesh;

		explicit FWriter(FDynamicMesh3& Target) : Mesh(Target)
		{
			Mesh.EnableAttributes();
			Mesh.Attributes()->EnableMaterialID();
		}

		void Triangle(int Slot,int A,int B,int C,int NA,int NB,int NC)
		{
			// The local frames below describe a right-handed surface.
			// Unreal takes the opposite winding for the outward normal.
			const int T=Mesh.AppendTriangle(A,C,B);
			Mesh.Attributes()->GetMaterialID()->SetValue(T,FMath::Max(Slot,0));
			Mesh.Attributes()->PrimaryNormals()->SetTriangle(T,FIndex3i(NA,NC,NB));
		}

		void Quad(int Slot,int A,int B,int C,int D)
		{
			const FVector3f N((Mesh.GetVertex(B)-Mesh.GetVertex(A)).Cross(Mesh.GetVertex(D)-Mesh.GetVertex(A)).GetSafeNormal());
			auto* Normals=Mesh.Attributes()->PrimaryNormals();
			const int NA=Normals->AppendElement(N);
			const int NB=Normals->AppendElement(N);
			const int NC=Normals->AppendElement(N);
			const int ND=Normals->AppendElement(N);
			Triangle(Slot,A,B,C,NA,NB,NC);
			Triangle(Slot,A,C,D,NA,NC,ND);
		}

		// An extruded convex outline. Axes are half-extents. An optional
		// clipped corner gives the larger armour leaves a scarf joint.
		void Slab(int Slot,FVector Center,FVector X,FVector Y,FVector Z,double Cut=0.)
		{
			const int Count=Cut>0. ? 5 : 4;
			const FVector Ring[]={Center-X-Y,Center+X-Y,Center+X+Y*(1.-Cut),Center+X*(1.-Cut)+Y,Center-X+Y};
			const int Base=Mesh.MaxVertexID();
			for (double Sign : {-1.,1.})
			{
				for (int I=0; I<Count; ++I)
				{
					Mesh.AppendVertex(Ring[I==3 && Count==4 ? 4 : I]+Sign*Z);
				}
			}
			const int Top=Base+Count;
			for (int I=0; I<Count; ++I)
			{
				const int J=(I+1)%Count;
				Quad(Slot,Base+I,Base+J,Top+J,Top+I);
			}
			if (Count==4)
			{
				Quad(Slot,Base,Base+3,Base+2,Base+1);
				Quad(Slot,Top,Top+1,Top+2,Top+3);
			}
			else { Caps(Slot,Base,Count,Z.GetSafeNormal()); }
		}

		void Caps(int Slot,int Base,int Count,const FVector& Axis)
		{
			for (int End=0; End<2; ++End)
			{
				const int Start=Base+End*Count;
				const FVector3f N(End ? Axis : -Axis);
				auto* Normals=Mesh.Attributes()->PrimaryNormals();
				const int First=Normals->AppendElement(N);
				for (int I=1; I<Count; ++I) { Normals->AppendElement(N); }
				for (int I=1; I<Count-1; ++I)
				{
					const int B=End ? I : I+1;
					const int C=End ? I+1 : I;
					Triangle(Slot,Start,Start+B,Start+C,First,First+B,First+C);
				}
			}
		}

		void Tube(int Slot,FVector A,FVector B,double Radius,int Count)
		{
			const FVector Axis=(B-A).GetSafeNormal();
			if (Axis.IsNearlyZero()) { return; }
			FVector U,V;
			Axis.FindBestAxisVectors(U,V);
			V=Axis.Cross(U);
			const int Base=Mesh.MaxVertexID();
			auto* Normals=Mesh.Attributes()->PrimaryNormals();
			const int First=Normals->MaxElementID();
			for (int End=0; End<2; ++End)
			{
				for (int I=0; I<Count; ++I)
				{
					const double Angle=2.*PI*I/Count;
					const FVector Out=U*FMath::Cos(Angle)+V*FMath::Sin(Angle);
					Mesh.AppendVertex((End ? B : A)+Out*Radius);
					Normals->AppendElement(FVector3f(Out));
				}
			}
			for (int I=0; I<Count; ++I)
			{
				const int J=(I+1)%Count;
				Triangle(Slot,Base+I,Base+J,Base+J+Count,First+I,First+J,First+J+Count);
				Triangle(Slot,Base+I,Base+J+Count,Base+I+Count,First+I,First+J+Count,First+I+Count);
			}
			Caps(Slot,Base,Count,Axis);
		}
	};

	struct FSurface
	{
		FWriter Hull,Green,Pilot;
		FRandomStream& Stream;
		double Unit;

		double Pick(double Low,double High) { return Low+Stream.FRand()*(High-Low); }
		FWriter& Part(int Slot) { return Slot==-1 ? Green : Slot==-2 ? Pilot : Hull; }

		void Block(const FFrame& F,int32 Slot,double X,double Y,double Bottom,double W,double H,double Thick,double Cut=0.)
		{
			Part(Slot).Slab(Slot,F.At(X,Y,Bottom+Thick*.5)*Unit,
				F.U*(W*Unit*.5),F.V*(H*Unit*.5),F.N*(Thick*Unit*.5),Cut);
		}

		void Pipe(int32 Slot,FVector A,FVector B,double Radius,int Sides=6)
		{
			Part(Slot).Tube(Slot,A*Unit,B*Unit,Radius*Unit,Sides);
		}

		// The core is visible through the gaps. Conduits sit below the
		// armour, with alternating cross ties and service bridges above.
		void Trench(const FFrame& F,double X,double Y,double Run,double Width)
		{
			Block(F,0,X,Y,405.,Run,Width,39.);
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
			Block(F,0,X,Y,405.,W,H,38.5);
			const double Top=Pick(461.,485.);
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
			const double Cut=Pick(.22,.87);
			Block(F,Stream.RandRange(0,1),X,Y+(Step+2.)*.5,443.,W,H-Step-2.,Top-443.,Cut);
			Block(F,3,X,Y-(H-Step+2.)*.5,443.,W*.96,Step-2.,Top+Offset-443.,Cut*.46);
			if (Kind>.67)
			{
				const double Cap=Pick(.21,.52)*W;
				Block(F,1,X+(W-Cap)*.5,Y+H*.37,442.,Cap,H*.24,Top-437.,.63);
				Block(F,2,X+W*.36,Y+H*.32,Top+4.6,W*.16,2.3,1.6);
			}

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
			if (Cut>.62 && H>60.) { Leaf(F,X,Y,W,H,Top,Cut); }
		}

		// Tie together offset clusters of plates with an oblique, stepped
		// armour leaf. Both ends stand on brackets in the underlying panel.
		void Leaf(const FFrame& F,double X,double Y,double W,double H,double Top,double Cut)
		{
			const double Tilt=(Cut-.53)*1.27;
			const double C=FMath::Cos(Tilt),S=FMath::Sin(Tilt);
			const FFrame R{C*F.U+S*F.V,C*F.V-S*F.U,F.N};
			const double A=X*C+Y*S;
			const double B=Y*C-X*S;
			const double Length=FMath::Min(W*.88,H*1.32);
			const double Width=H*(.14+.09*Cut);
			for (double Sign : {-1.,1.})
			{
				Block(R,3,A+Sign*Length*.32,B,442.,8.,Width*.76,Top-431.);
			}
			Block(R,0,A,B,Top+9.,Length,Width,5.,.68);
			Block(R,1,A-Length*.075,B,Top+13.,Length*.81,Width*.75,2.6,.52);
			Block(R,3,A-Length*.232,B,Top+15.,Length*.31,Width*.6,1.9,.4);
			Pipe(2,R.At(A-Length*.48,B-Width*.49,Top+12.),R.At(A+Length*.46,B-Width*.49,Top+12.),1.55);
		}

		// A long segmented coil and a pair of bus bars fed from opposite walls.
		void Coil(const FFrame& F,double X,double Y,double W,double H)
		{
			const double R=FMath::Min(W*.099,H*.15);
			Pipe(-1,F.At(X,Y-H*.34,439.),F.At(X,Y+H*.34,439.),R*.72,14);
			for (int J=-5; J<=5; ++J)
			{
				const double At=Y+H*.06*J;
				const double Half=H*(J%3 ? .019 : .026);
				Pipe(J%3 ? 3 : 1,F.At(X,At-Half,439.),F.At(X,At+Half,439.),R*(J%3 ? .91 : 1.09),14);
				const double S=J%2 ? 1. : -1.;
				Pipe(2,F.At(X,At,439.),F.At(X+S*R*1.29,At,456.),1.8);
			}
			for (double S : {-1.,1.})
			{
				Block(F,0,X,Y+S*H*.342,406.,R*2.35,H*.088,52.,.57);
				const double At=X+S*R*1.29;
				Pipe(1,F.At(At,Y-H*.37,456.),F.At(At,Y+H*.37,456.),2.5);
				Pipe(3,F.At(At,Y+S*H*.37,456.),F.At(At,Y+S*H*.47,431.),3.);
			}
		}

		// The exposed radiator blades have a broken crest and copper ends.
		void Radiator(const FFrame& F,double X,double Y,double W,double H)
		{
			Block(F,0,X,Y,406.,W*.37,H*.52,14.,.36);
			Block(F,-1,X,Y,419.,W*.33,H*.31,4.);
			for (int J=-5; J<=5; ++J)
			{
				const double At=X+J*W*.031;
				const double Top=Pick(449.,464.)-FMath::Abs(J)*2.;
				const double Length=H*Pick(.33,.48);
				Block(F,3,At,Y,418.,W*.017,Length,Top-418.,.65);
				Block(F,2,At,Y+Length*.21,Top-.6,W*.019,Length*.23,2.);
				Pipe(1,F.At(At,Y-Length*.46,Top-3.),F.At(At,Y-H*.31,425.),1.6);
			}
		}

		// Tapered vane banks expose a deep, narrow throat between them.
		void Splitter(const FFrame& F,double X,double Y,double W,double H)
		{
			for (int K=-2; K<=2; ++K)
			{
				const double Across=Y+H*.083*K;
				Block(F,0,X,Across,406.,W*.132,H*.078,9.,.48);
				Block(F,-1,X,Across,414.,W*.091,H*.036,1.7);
				Block(F,1,X+W*.017*K,Across,415.,W*.027,H*.076,3.);
			}
			for (double S : {-1.,1.})
			{
				for (int J=-3; J<=3; ++J)
				{
					const double At=Y+H*.068*J;
					const double Reach=W*(.144-.016*FMath::Abs(J));
					const double Root=X+S*W*.18;
					const double Tip=Root-S*Reach;
					const double Level=445.+J*3.;
					Block(F,1,Root,At,406.,8.,H*.057,Level-400.,.55);
					Block(F,3,(Root+Tip)*.5,At,Level,Reach,H*.055,9.,.74);
					Block(F,0,(Root+Tip)*.5,At,Level+8.,Reach*.78,H*.033,3.);
					Pipe(2,F.At(Root,At,418.),F.At(Tip,At,Level+2.),2.5);
					Block(F,-1,Tip,At,Level+6.,2.,H*.04,3.8);
				}
			}
		}

		// A raised diagonal transfer frame above three stepped power vaults.
		void Transfer(const FFrame& F,double X,double Y,double W,double H)
		{
			for (int J=-1; J<=1; ++J)
			{
				const double At=X+J*W*.121;
				const double Across=Y-J*H*.094;
				const double Z=430.+J*7.;
				Block(F,0,At,Across,406.,W*.109,H*.298,Z-406.,.58);
				Block(F,-1,At,Across,Z-.3,W*.081,H*.212,2.9);
				Block(F,1,At,Across,Z+2.,W*.076,H*.197,6.,.49);
				for (int K=-2; K<=2; ++K)
				{
					Block(F,3,At,Across+K*H*.034,Z+7.,W*.069,2.,3.);
				}
			}
			const FVector A=F.At(X-W*.161,Y-H*.31,454.), B=F.At(X+W*.161,Y+H*.31,454.);
			for (double S : {-1.,1.})
			{
				const FVector D=F.U*S*6.;
				Pipe(2,A+D,B+D,2.);
				Pipe(0,A+D,A+D-F.N*48.,3.);
				Pipe(0,B+D,B+D-F.N*48.,3.);
			}
			for (int K=0; K<12; ++K)
			{
				const FVector P=FMath::Lerp(A,B,K/12.);
				Pipe(1,P-F.U*6.,P+F.U*6.+(B-A)/12.,1.45);
			}
		}

		// A deep machinery well occupies a whole branch of the layout.
		// The bottom is part of the sealed core, not an opening in collision.
		void Well(const FFrame& F,double X,double Y,double W,double H,FChamber& Chamber)
		{
			const double Half=W*.5;
			const double Span=H*.5;
			const double Throat=Pick(.142,.215)*H;
			const double Side=Stream.FRand()<.5f ? -1. : 1.;
			const double Center=X+Side*W*Pick(.15,.21);
			Chamber.CenterCm=F.At(X,Y,441.)*Unit;
			Chamber.FeedCm=F.At(Center,Y,431.)*Unit;
			// Split and stagger the upper lip. The opposing halves overlap
			// the wall beneath, with access gaps around the raised buttresses.
			for (double Sign : {-1.,1.})
			{
				const double Back=Y+Sign*(Span-6.);
				Block(F,0,X,Back,405.,W,12.,48.);
				Block(F,3,X+Sign*(Half-7.),Y,405.,14.,H-23.,56.);
				Block(F,1,X+Sign*(Half-9.),Y,457.,20.,H*.76,15.,.47);
				const int Segments=Stream.RandRange(4,7);
				const double Pitch=(W-32.)/Segments;
				for (int I=0; I<Segments; ++I)
				{
					const double At=X+Pitch*(I-.5*(Segments-1));
					const double Shelf=Pick(13.,Span*.44);
					const double Level=Pick(462.,484.);
					Block(F,1,At,Back,411.,Pitch*.41,18.,Level-417.);
					Block(F,I%2 ? 0 : 3,At,Y+Sign*(Span-Shelf*.5),Level-8.,Pitch*.95,Shelf,9.,.51);
					Pipe(2,F.At(At,Back,427.),F.At(At,Y+Sign*(Span-Shelf*.68),Level-6.),2.8);
					if (I%2==0) { Block(F,-2,At,Back,Level+1.1,Pitch*.32,1.6,.7); }
				}

				const double Lane=Y+Sign*Span*.62;
				Pipe(3,F.At(X-Half+8.,Lane,425.),F.At(X+Half-8.,Lane,425.),6.5,10);
				for (int J=-3; J<=3; ++J)
				{
					const double Tap=X+W*.114*J;
					Pipe(2,F.At(Tap-2.,Lane,425.),F.At(Tap+2.,Lane,425.),8.3,10);
					Pipe(1,F.At(Tap,Lane,425.),F.At(Tap,Back,442.),2.3);
				}
				Block(F,-1,X,Y+Sign*Span*.76,407.2,W*.81,3.4,1.);
			}

			if (Chamber.Plant==EPlant::Crown)
			{
				// Concentric steps behind an interrupted outer crown.
				const FVector Base=F.At(Center,Y,406.);
				const double R=FMath::Min(Throat*1.32,W*.2);
				Pipe(0,Base,Base+F.N*19.,R,24);
				Pipe(2,Base+F.N*18.,Base+F.N*23.,R*.86,24);
				Pipe(-1,Base+F.N*22.,Base+F.N*24.,R*.715,24);
				Pipe(0,Base+F.N*23.,Base+F.N*28.,R*.64,18);
				Pipe(3,Base+F.N*27.,Base+F.N*31.,R*.39,18);
				for (int K=0; K<18; ++K)
				{
					if (K%6==4) { continue; }
					const double Angle=K*PI/9.;
					const FVector Out=F.U*FMath::Cos(Angle)+F.V*FMath::Sin(Angle);
					const FVector Start=Base+Out*(R*.9)+F.N*15.;
					Pipe(K%3 ? 3 : 1,Start,Start+F.N*Pick(12.,28.),R*.105);
					Pipe(0,Start+F.N*16.,Base+Out*(R*.49)+F.N*27.,1.8);
				}
			}
			else if (Chamber.Plant==EPlant::Accumulators)
			{
				// A bank of unequal vertical accumulators under the catwalk.
				for (int J=-2; J<=2; ++J)
				{
					const double At=Center+J*W*.067;
					const double R=W*.029;
					const double Level=Pick(431.,454.);
					Pipe(1,F.At(At,Y,405.),F.At(At,Y,Level),R,10);
					Pipe(-1,F.At(At,Y,Level-.4),F.At(At,Y,Level+2.1),R*.94,10);
					Pipe(3,F.At(At,Y,Level+2.),F.At(At,Y,Level+6.),R*.745,10);
					Pipe(2,F.At(At,Y,Level+5.9),F.At(At,Y,Level+8.),R*.47,8);
					for (int K=0; K<3; ++K)
					{
						const double Across=Y+(K-1)*R*.30;
						Block(F,0,At,Across,Level+7.5,R*.62,1.2,1.5);
					}
					Pipe(2,F.At(At,Y,Level+5.),F.At(At,Y+Span*.61,425.),2.1);
				}
			}
			else if (Chamber.Plant==EPlant::Coil) { Coil(F,Center,Y,W,H); }
			else if (Chamber.Plant==EPlant::Radiator) { Radiator(F,Center,Y,W,H); }
			else if (Chamber.Plant==EPlant::Splitter) { Splitter(F,Center,Y,W,H); }
			else { Transfer(F,Center,Y,W,H); }

			// Keep tall assemblies clear of the cantilevered service arms.
			for (double S : {-1.,1.})
			{
				if (Chamber.Plant==EPlant::Transfer || Chamber.Plant==EPlant::Coil ||
					(S<0. && Chamber.Plant!=EPlant::Crown)) { continue; }
				const double Angle=Side*(S>0. ? .37 : -.61);
				const double C=FMath::Cos(Angle),T=FMath::Sin(Angle);
				const FFrame Arm{C*F.U+T*F.V,C*F.V-T*F.U,F.N};
				const double Root=X+Side*(Half-11.);
				const double Across=Y+S*H*.31;
				const double A=Root*C+Across*T;
				const double B=Across*C-Root*T;
				const double Reach=FMath::Min(H*.52,W*(S>0. ? .35 : .225));
				const double Z=S>0. ? 456. : 444.;
				const double Tip=A-Side*Reach;
				Block(Arm,0,A-Side*Reach*.5,B,Z,Reach+4.,15.,8.,.48);
				Block(Arm,3,A-Side*Reach*.45,B,Z+7.,Reach*.91,9.,3.,.75);
				Pipe(2,Arm.At(A,B-6.,Z+8.),Arm.At(Tip,B-6.,Z+8.),2.);
				Pipe(1,Arm.At(A,B,Z-24.),Arm.At(Tip+Side*8.,B,Z+3.),3.);
				Pipe(3,Arm.At(Tip,B,Z-4.),Arm.At(Tip,B,Z+11.),7.5,10);
				Pipe(0,Arm.At(Tip,B,Z+10.),Arm.At(Tip,B,Z+13.),5.,10);
				Pipe(-2,Arm.At(Tip,B,Z+12.7),Arm.At(Tip,B,Z+14.),2.4,8);
			}

			const double Bridge=X-Side*W*Pick(.105,.235);
			for (double S : {-1.,1.})
			{
				const double Rail=Bridge+S*13.;
				Block(F,0,Rail,Y,451.,5.,H-5.,14.);
				Pipe(2,F.At(Rail,Y-Span,467.),F.At(Rail,Y+Span,467.),2.5);
				Pipe(3,F.At(Rail,Y-Span+10.,452.),F.At(X-Side*(Half-10.),Y+S*Span*.36,423.),3.);
			}
			for (double T=-Span+14.; T<Span-6.; T+=8.5)
			{
				Block(F,1,Bridge,Y+T,459.,26.,3.4,4.);
			}
			for (int J=0; J<5; ++J)
			{
				const double Lane=Y+(J-2)*7.;
				const double Level=422.+J*.71;
				const FVector Elbow=F.At(Bridge,Lane,Level);
				Pipe(J%2 ? 3 : 2,F.At(X-Side*(Half-7.),Lane,Level),Elbow,2.7);
				Pipe(1,Elbow,F.At(Bridge,Lane,461.),2.6);
			}
		}

		// A service route steps away from the well at different heights on
		// either side. Reserve every run before filling in adjacent panels.
		void ServiceRun(const FFrame& F,double Rim,double Sign)
		{
			const double Space=464.-Sign*Rim;
			const double Junction=Pick(-207.,187.);
			const double Cross=Pick(25.,38.);
			const double Shift=FMath::Min(Space*.29,Pick(46.,115.));
			const double Wide=Pick(39.,54.);
			const double Narrow=Pick(14.,21.);
			const double Step=Stream.FRand()<.5f ? -1. : 1.;
			Trench(F,Rim+Sign*Space*.5,Junction,Space,Cross);
			for (double S : {-1.,1.})
			{
				const double Width=S==Step ? Wide : Narrow;
				const double Run=464.-S*Junction-Cross*.5;
				const double Y=S*(464.-Run*.5);
				const double Gap=S==Step ? Shift : 0.;
				const double Lane=Rim+Sign*(Gap+Width*.5);
				Trench(F.Turn(),Y,-Lane,Run,Width);
				if (Gap>0.) { Divide(F,Rim+Sign*Gap*.5,Y,Gap,Run); }
				const double Remainder=Space-Gap-Width;
				Divide(F,Sign*(464.-Remainder*.5),Y,Remainder,Run);

				// Twin exposed lines dogleg across the junction. Drop their
				// outside ends into collars in the underlying conduit bed.
				for (int J=0; J<2; ++J)
				{
					const double Along=Lane+Sign*(J-.5)*6.;
					const double At=Junction+(J-.5)*6.;
					const double Level=473.+J*4.;
					const double End=Junction+S*Run*.61;
					const FVector Elbow=F.At(Along,At,Level);
					Pipe(2,Elbow,F.At(Along,End,Level),2.25);
					Pipe(3,F.At(Along,End,Level),F.At(Along,End,443.),3.5);
					if (Gap>0.)
					{
						Pipe(2,Elbow,F.At(Rim+Sign*(Narrow*.5+(J-.5)*6.),At,Level),2.25);
					}
					Pipe(1,Elbow-F.N*3.4,Elbow+F.N*3.4,3.4,8);
					for (int K=1; K<6; ++K)
					{
						const double Clamp=FMath::Lerp(At,End,K/6.);
						Pipe(1,F.At(Along,Clamp-1.2,Level),F.At(Along,Clamp+1.2,Level),3.1);
					}
				}
			}
		}

		void Layout(FFrame F,FChamber& Chamber)
		{
			const int Turns=Stream.RandRange(0,3);
			for (int I=0; I<Turns; ++I) { F=F.Turn(); }
			const double X=Pick(-114.,114.);
			const double Y=Pick(-122.,122.);
			const double W=Pick(243.,355.);
			const double H=Pick(141.,211.);
			Well(F,X,Y,W,H,Chamber);
			// Reserve space around the aperture before splitting the four
			// unequal surrounding fields. The longest races follow its rim.
			for (double S : {-1.,1.})
			{
				const double Side=X+S*W*.5;
				const double End=Y+S*(H*.5+7.);
				ServiceRun(F,Side,S);
				Trench(F,X,End,W,14.);
				const double Outer=End+S*7.;
				Divide(F,X,(Outer+S*464.)*.5,W,464.-S*Outer);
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
			if (W<Pick(118.,180.))
			{
				Plate(F,X,Y,W,H);
				return;
			}
			const double Gap=W>330. ? Pick(24.,43.) : Pick(9.,18.);
			const double Left=(W-Gap)*Pick(.391,.609);
			const double Right=W-Gap-Left;
			const double Cut=X+.5*(Left-Right);
			Trench(F.Turn(),Y,-Cut,H,Gap);
			Divide(F,X-(Right+Gap)*.5,Y,Left,H);
			Divide(F,X+(Left+Gap)*.5,Y,Right,H);
		}

		void Face(const FFrame& F,FChamber& Chamber)
		{
			Layout(F,Chamber);
			// Interrupted runs at two elevations. Each has feet that descend
			// into the substructure, including where it spans a service gap.
			double PreviousLane[]={-500.,-500.};
			for (int I=0; I<16; ++I)
			{
				const FFrame Frame=I%2 ? F.Turn() : F;
				const double Length=Pick(96.,415.);
				const double X=Pick(-452.+Length*.5,452.-Length*.5);
				double Y=(I/2-3.5)*110.+Pick(-43.,43.);
				// Keep the main feed visible. Move the nearest overhead bundle
				// to the lip if it would run straight across the equipment.
				const double Feed=Frame.V.Dot(Chamber.FeedCm)/Unit;
				if (FMath::Abs(Y-Feed)<66.) { Y=Feed+(Y<Feed ? -72. : 72.); }
				double& Previous=PreviousLane[I%2];
				Y=FMath::Max(Y,Previous+22.);
				if (FMath::Abs(Y-Feed)<66.) { Y=Feed+72.; }
				Previous=Y;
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
					Block(Frame,0,At,Y,406.,5.,Dia*4.4,Level-406.+3.1);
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
				Block(F,1,C,471.,448.,W,16.,Ridge-448.,.42);
				Block(F,3,C,485.,448.,W*.84,13.,Ridge-456.);
				Block(F,0,C,479.,Ridge-9.,W*Pick(.32,.71),34.,8.,.55);
				At+=W+Pick(3.,15.);
			}
		}
	};

	void Build(FStructure& Geometry,FRandomStream& Stream,double Size)
	{
		FSurface Surface{FWriter(Geometry.Hull),FWriter(Geometry.Green),FWriter(Geometry.Pilot),Stream,Size*.001};
		const FFrame World{FVector::ForwardVector,FVector::RightVector,FVector::UpVector};
		Surface.Block(World,0,0.,0.,-407.,814.,814.,814.);
		const FVector Axes[]={FVector::ForwardVector,FVector::RightVector,FVector::UpVector};
		// Shuffle without replacement, independently of panel detail.
		FRandomStream Order(Stream.GetInitialSeed());
		EPlant Plants[]={EPlant::Crown,EPlant::Accumulators,EPlant::Coil,EPlant::Radiator,EPlant::Splitter,EPlant::Transfer};
		for (int I=5; I>0; --I) { Swap(Plants[I],Plants[Order.RandRange(0,I)]); }
		for (int Axis=0; Axis<3; ++Axis)
		{
			const FVector N=Axes[Axis];
			const FVector U=Axes[(Axis+1)%3];
			const FVector V=Axes[(Axis+2)%3];
			for (double Sign : {-1.,1.})
			{
				const EPlant Plant=Plants[Geometry.Chambers.Num()];
				FChamber& Chamber=Geometry.Chambers.Add_GetRef({Plant,FVector::ZeroVector,FVector::ZeroVector});
				Surface.Face({U,V*Sign,N*Sign},Chamber);
				for (double Side : {-1.,1.}) { Surface.Edge({U*(Sign*Side),V*Side,N*Sign}); }
			}
		}
		for (int K=0; K<8; ++K)
		{
			const FVector Corner(K&1 ? 1. : -1.,K&2 ? 1. : -1.,K&4 ? 1. : -1.);
			Surface.Block(World,0,Corner.X*463.,Corner.Y*463.,Corner.Z*463.-26.,52.,52.,52.);
		}
	}
}

void ABorgCube::QueueBuild()
{
	if (!USlonkLoadSubsystem::Get(this) || !FPlatformProcess::SupportsMultithreading())
	{
		Super::QueueBuild();
		return;
	}
	const int32 Layout=Seed;
	const float Length=SizeCm;
	auto Result=MakeShared<SlonkBorg::FStructure>();
	// The worker only sees numerical inputs and its own mesh buffers. The
	// load queue checks the weak owner before committing on the game thread.
	const auto Task=UE::Tasks::Launch(UE_SOURCE_LOCATION,[Result,Layout,Length]()
	{
		FRandomStream Stream(Layout);
		SlonkBorg::Build(*Result,Stream,Length);
	},UE::Tasks::ETaskPriority::BackgroundNormal);
	USlonkLoadSubsystem::Enqueue(this,FString::Printf(TEXT("Building %s"),*GetDisplayName()),
		[this,Result,Layout,Length]()
		{
			if (bBuilt || IsActorBeingDestroyed()) { return; }
			if (Seed!=Layout || SizeCm!=Length) { QueueBuild(); return; }
			Prepared=Result;
			Rebuild();
			Prepared.Reset();
		},LoadWeight,[Task]() { return Task.IsCompleted(); });
}

void ABorgCube::BuildMeshes(UDynamicMesh* HM, UDynamicMesh* GM, FRandomStream& Rng)
{
	// Explicit rebuilds remain synchronous, even if a spawn is pending.
	auto Result=Prepared;
	if (!Result)
	{
		Result=MakeShared<SlonkBorg::FStructure>();
		SlonkBorg::Build(*Result,Rng,SizeCm);
	}
	Chambers=MoveTemp(Result->Chambers);
	HM->SetMesh(MoveTemp(Result->Hull));
	GM->SetMesh(MoveTemp(Result->Green));
	if (WarmMesh) { WarmMesh->SetMesh(MoveTemp(Result->Pilot)); }
}

void ABorgCube::OnMeshesBuilt()
{
	Super::OnMeshesBuilt();
	if (!Hull)
	{
		return;
	}
	// Feed parameters use fractions of a side, just like the material's local position.
	for (int32 I=0; I<Chambers.Num(); ++I)
	{
		const FName Key(*FString::Printf(TEXT("Feed%d"),I));
		const FVector P=Chambers[I].FeedCm/FMath::Max(SizeCm,1.f);
		const FLinearColor Source(float(P.X),float(P.Y),float(P.Z));
		if (HullMID) { HullMID->SetVectorParameterValue(Key,Source); }
		for (auto& Accent : AccentMIDs) { if (Accent) { Accent->SetVectorParameterValue(Key,Source); } }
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
	const double WantSpeed = Dist > HoldRangeCm && HasDrive() ? ApproachSpeed * DriveOutput() : 0.0;   // (She has no thrusters.)
	const FVector DesiredV = Dir * WantSpeed;
	Velocity += (DesiredV - Velocity).GetClampedToMaxSize(ApproachSpeed * 0.5 * DeltaTime);
	SetActorLocation(Here + Velocity * DeltaTime);
	if (Root) { Root->ComponentVelocity = Velocity; }
	WreckVelocity = Velocity;

	if (!ArmWeapons(Dist, DeltaTime) || (BeamOutput()<=0.f && LauncherOutput()<=0.f)) { StopBeam(); return; }

	// Cutting beam: bursts with pauses, straight at the player's hull.
	BeamTimer -= DeltaTime;
	if (BeamTimer <= 0.f)
	{
		bBeamOn = !bBeamOn;
		BeamTimer = bBeamOn ? BeamBurstSeconds : BeamPauseSeconds;
		if (!bBeamOn) { StopBeam(); }
	}
	if (bBeamOn && BeamOutput()>0.f && Dist < BeamRangeCm)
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
			UGameplayStatics::ApplyPointDamage(Player, BeamDamagePerSecond * BeamOutput() * DeltaTime, Dir, Hit, nullptr, this, nullptr);
		}
	}
	else
	{
		StopBeam();
	}

	// Torpedoes.
	TorpedoTimer -= DeltaTime;
	if (TorpedoTimer <= 0.f && LauncherOutput()>0.f && Dist < BeamRangeCm * 1.5)
	{
		TorpedoTimer = TorpedoInterval;
		FActorSpawnParameters P;
		P.Owner = this;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Tube = Here + Dir * SizeCm * 0.55;
		if (APhotonTorpedo* T = World->SpawnActorDeferred<APhotonTorpedo>(APhotonTorpedo::StaticClass(), FTransform(Dir.Rotation(), Tube), this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			T->GlowColor = WeaponColor;
			T->Damage = 14.f * LauncherOutput();
			UGameplayStatics::FinishSpawningActor(T, FTransform(Dir.Rotation(), Tube));
			T->Launch(Dir, Velocity.Size(), Player, Dir);
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "DynamicMesh/DynamicMeshAABBTree3.h"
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
		SlonkBorg::FStructure Geometry;
		SlonkBorg::Build(Geometry,Stream,Size);
		auto* Structure=&Geometry.Hull;
		auto* Power=&Geometry.Green;
		auto* Indicators=&Geometry.Pilot;
		uint32 Signature=0;
		TestEqual(TEXT("one chamber per face"),Geometry.Chambers.Num(),6);
		int32 Plants=0;
		for (int32 I=0; I<FMath::Min(6,Geometry.Chambers.Num()); ++I)
		{
			const auto& Chamber=Geometry.Chambers[I];
			const int32 Axis=I/2;
			const double Sign=(I%2) ? 1. : -1.;
			Plants|=1<<int32(Chamber.Plant);
			TestTrue(TEXT("chamber registered to correct side"),
				FMath::IsNearlyEqual(Chamber.CenterCm[Axis]*Sign,.441*Size) &&
				FMath::IsNearlyEqual(Chamber.FeedCm[Axis]*Sign,.431*Size) &&
				(Chamber.CenterCm-Chamber.FeedCm).Size()<.08*Size);
			Signature=HashCombineFast(Signature,GetTypeHash(Chamber.FeedCm));
			Signature=HashCombineFast(Signature,uint32(Chamber.Plant));
		}
		TestEqual(TEXT("all six plant designs used once"),Plants,63);
		int32 Cost=0;
		for (auto* Part : {Structure,Power,Indicators})
		{
			const auto& Mesh=*Part;
			Cost+=Mesh.TriangleCount();
			FBox Bounds(ForceInit);
			TestTrue(TEXT("closed machinery"),Mesh.IsClosed());
			const auto* Normals=Mesh.Attributes()->PrimaryNormals();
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
				if (!Normals->IsSetTriangle(Tri))
				{
					AddError(TEXT("Borg triangle missing normals"));
					return 0u;
				}
				const auto IDs=Normals->GetTriangle(Tri);
				const FVector FaceNormal=Mesh.GetTriNormal(Tri);
				for (int J=0; J<3; ++J)
				{
					if (!(FVector(Normals->GetElement(IDs[J])).Dot(FaceNormal)>.8))
					{
						AddError(TEXT("Borg vertex normal disagrees with winding"));
						return 0u;
					}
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
		const FDynamicMeshAABBTree3 Skin(Structure);
		const auto& Lights=*Power;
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

		// Aim the depth test at the registered well. A gap in a distant
		// trench should never compensate for a sealed machinery chamber.
		for (int Axis=0; Axis<3; ++Axis)
		{
			for (double Sign : {-1.,1.})
			{
				FVector Out=FVector::ZeroVector;
				Out[Axis]=Sign;
				const int32 Index=Axis*2+(Sign>0. ? 1 : 0);
				if (!Geometry.Chambers.IsValidIndex(Index)) { continue; }
				const FVector Center=Geometry.Chambers[Index].CenterCm/Size;
				int Samples=0;
				for (int J=-16; J<=16; ++J)
				{
					for (int K=-16; K<=16; ++K)
					{
						FVector Start=Center+Out*.079;
						Start[(Axis+1)%3]+=J*.004;
						Start[(Axis+2)%3]+=K*.004;
						double Distance=0.;
						int32 Hit=INDEX_NONE;
						if (Skin.FindNearestHitTriangle(FRay3d(Start*Size,-Out),Distance,Hit) && Distance>Size*.093) { ++Samples; }
					}
				}
				TestTrue(TEXT("exposed deep machinery on each side"),Samples>=3);
			}
		}
		return Signature;
	};
	const uint32 First=BuildSignature(68);
	TestEqual(TEXT("repeatable surface"),BuildSignature(68),First);
	TestTrue(TEXT("different layouts"),BuildSignature(12345)!=First);
	TestTrue(TEXT("alternate layout"),BuildSignature(978)!=First);
	return true;
}
#endif
