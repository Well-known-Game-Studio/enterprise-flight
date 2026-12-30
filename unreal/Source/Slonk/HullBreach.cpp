// Local cutaway detail above an impact decal. No collision or changes to the flight mesh.
#include "HullScarComponent.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "UDynamicMesh.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ExplosionEffect.h"
#include "HullDebris.h"
#include "Materials/MaterialInterface.h"
#include "SpaceVessel.h"
#include "Misc/AutomationTest.h"

namespace
{
	using namespace UE::Geometry;
	using FTint = FVector4f;
	const FTint BreachSteel(.17f,.19f,.21f,0.f), BreachIron(.06f,.072f,.084f,0.f), BreachChar(.012f,.009f,.008f,0.f);
	const FTint BreachCopper(.31f,.125f,.046f,0.f), BreachHot(1.f,.15f,.015f,.65f), BreachLamp(.4f,.76f,1.f,.8f);

	// X/Y run along the wound, Z rises outward. The component's projection axis points in.
	struct FCutaway
	{
		FDynamicMesh3 Mesh;
		double Width, Height;
		const bool bExplosion;
		const int32 Severity;
		FRandomStream Rng;
		FCutaway(float Radius, bool bBlast, int32 Seed, int32 Loss=0)
			: Width(Radius * (bBlast ? .43 : .39)), Height(Width * (bBlast ? .67+.145*((uint32(Seed)>>9)&255)/255. : .44)), bExplosion(bBlast), Severity(Loss), Rng(Seed)
		{
			if (!bExplosion)
			{
				// Vary the beam footprint independently of its burn radius.
				Width *= Rng.FRandRange(.87f,1.17f);
				Height = Width * Rng.FRandRange(.26f,.61f);
			}
			Mesh.EnableAttributes();
			Mesh.Attributes()->EnablePrimaryColors();
			Mesh.Attributes()->EnableMaterialID();
		}

		// Sample the local skin only when the mesh changes. Limit the projection
		// depth so an adjacent deck cannot pull one corner across the superstructure.
		static constexpr int32 MaxIndex = 8;
		double Skin[MaxIndex+1][MaxIndex+1] = {};
		int32 Last = 4;
		double GridPitch = .65;
		double Clearance = .017;
		void Fit(UPrimitiveComponent& Hull, const FTransform& Frame, bool bAperture=false)
		{
			// Wide openings need closer samples across curved secondary hulls.
			// Leave the cheaper grid for narrow trenches. Plates reuse the opening grid.
			if (bAperture)
			{
				Last = MaxIndex;
				GridPitch = 2.6/Last;
				Clearance = .057;
			}
			const FVector Out = -Frame.GetUnitAxis(EAxis::X);
			const FVector Reach = .68 * Height * Out;
			const FCollisionQueryParams Query(SCENE_QUERY_STAT(BreachPlating), true);
			for (int32 I=0; I<=Last; ++I)
			{
				for (int32 J=0; J<=Last; ++J)
				{
					const FVector Point = Frame.TransformPositionNoScale(FVector(0.,(I-Last/2)*Width*GridPitch,(J-Last/2)*Height*GridPitch));
					FHitResult Hit;
					if (Hull.LineTraceComponent(Hit,Point+Reach,Point-Reach,Query) && Hit.ImpactNormal.Dot(Out) > .76)
					{
						Skin[I][J] = FMath::Clamp(FVector(Hit.ImpactPoint-Point).Dot(Out),-.54*Height,.24*Height);
					}
				}
			}
		}

		FVector Map(FVector P) const
		{
			const double X = FMath::Clamp(P.X/GridPitch+Last*.5,0.,double(Last));
			const double Y = FMath::Clamp(P.Y/GridPitch+Last*.5,0.,double(Last));
			const int32 I = FMath::Min(int32(X),Last-1), J = FMath::Min(int32(Y),Last-1);
			const double Lift = FMath::BiLerp(Skin[I][J],Skin[I+1][J],Skin[I][J+1],Skin[I+1][J+1],X-I,Y-J);
			return FVector(-Lift-(Clearance+.52*P.Z)*Height,P.X*Width,P.Y*Height);
		}

		// Work in centimetres, including the sampled hull curvature. The
		// aperture follows the impact, but every floor is a ship-space plane.
		static constexpr double DeckPitch = 305.;
		FVector Across = FVector::RightVector;
		FVector Rise = FVector::UpVector;
		double Datum = 0.;

		void AlignDecks(const FQuat& ToShip, FVector Origin)
		{
			const FVector In = ToShip.GetAxisX();
			// Near a dorsal or ventral strike look down onto the deck grid.
			const FVector Vertical = FMath::Abs(In.Z)>.90 ? FVector::RightVector : FVector::UpVector;
			const FVector Along = FVector::CrossProduct(In,Vertical).GetSafeNormal();
			Across = ToShip.UnrotateVector(Along);
			Rise = ToShip.UnrotateVector(Vertical);
			Datum = FMath::Fmod(Origin.Dot(Vertical),DeckPitch);
		}

		FVector2D DeckUV(FVector P) const
		{
			const FVector V = Map(P);
			return FVector2D(V.Dot(Across),V.Dot(Rise)+Datum)/DeckPitch;
		}

		// Invert the tangent projection, then correct the height for hull
		// curvature. The rim can sit on a slope or straddle a panel seam.
		FVector OnDeck(double U, double V, double Lift) const
		{
			const FVector Tangent(0.,Rise.Y,Rise.Z);
			const FVector Climb = Tangent/Tangent.SizeSquared();
			FVector Offset = Across*(U*DeckPitch)+Climb*(V*DeckPitch-Datum);
			FVector P(Offset.Y/Width,Offset.Z/Height,Lift);
			for (int32 I=0; I<3; ++I)
			{
				const double Correction = (V-DeckUV(P).Y)*DeckPitch;
				P.X += Correction*Climb.Y/Width;
				P.Y += Correction*Climb.Z/Height;
			}
			return P;
		}

		void Face(FVector A, FVector B, FVector C, FVector D, FTint Tint, int32 Slot=0, int32 Strand=0, int32 Segment=0, int32 Sheet=-1)
		{
			const FVector Normal = FVector::CrossProduct(Map(C)-Map(A), Map(B)-Map(A)).GetSafeNormal();
			const int32 Start = Mesh.VertexCount();
			int32 Corner=0;
			for (const FVector P : {A,B,C,D})
			{
				Mesh.AppendVertex(Map(P));
				Mesh.Attributes()->PrimaryNormals()->AppendElement(FVector3f(Normal));
				// Slot one needs both ship-aligned deck coordinates and the
				// normalised aperture position to open a connected cavity.
				const FTint Colour = Slot==1 ? FTint(.5f+float(P.X)/3.f,.5f+float(P.Y)/3.f,0.f,1.f) : Tint;
				Mesh.Attributes()->PrimaryColors()->AppendElement(Colour);
				FVector2f UV(float(P.X),float(P.Y));
				if (Slot==1) { UV = FVector2f(DeckUV(P)); }
				else if (Sheet>=0)
				{
					const float U = Corner==1 || Corner==2 ? .998f : .002f;
					UV = FVector2f(8.f+float(Sheet)+U,Corner>=2?.998f:.002f);
				}
				else if (Slot==2)
				{
					const int32 K = (Corner==1 || Corner==2) ? Segment : Segment-1;
					UV = FVector2f(float(Strand)+float(K)/13.01f,Corner<2?-1.f:1.f);
				}
				Mesh.Attributes()->PrimaryUV()->AppendElement(UV);
				++Corner;
			}
			for (int32 K=1; K<=2; ++K)
			{
				const FIndex3i Tri(Start,Start+K,Start+K+1);
				const int32 Index = Mesh.AppendTriangle(Tri);
				Mesh.Attributes()->GetMaterialID()->SetValue(Index,Slot);
				Mesh.Attributes()->PrimaryNormals()->SetTriangle(Index,Tri);
				Mesh.Attributes()->PrimaryColors()->SetTriangle(Index,Tri);
				Mesh.Attributes()->PrimaryUV()->SetTriangle(Index,Tri);
			}
		}

		void Strip(FVector A, FVector B, double Span, double Thickness, FTint Tint, int32 Sheet=-1)
		{
			const FVector Along = B-A;
			const FVector Side = FVector(-Along.Y,Along.X,0.).GetSafeNormal() * (.5 * Span);
			const FVector Down(0.,0.,-Thickness);
			Face(A-Side,B-Side,B+Side,A+Side,Tint,0,0,0,Sheet);
			Face(A-Side+Down,B-Side+Down,B-Side,A-Side,Tint);
			Face(B+Side+Down,A+Side+Down,A+Side,B+Side,Tint);
			Face(A+Side+Down,A-Side+Down,A-Side,A+Side,Tint);
			Face(B-Side+Down,B+Side+Down,B+Side,B-Side,Tint);
		}

		// Leave a broken, raised edge on a cooled phaser cut. Both endpoints
		// stay inside the capsule so neighboring sections never share a face.
		void Trench(bool bPatched)
		{
			const int32 Count = FMath::Clamp(FMath::RoundToInt(2.*Width/Height),3,24);
			for (int32 Side : {-1,1})
			{
				FVector A(-.997,Side*.72,.06);
				for (int32 I=0; I<Count; ++I)
				{
					const double U = (I+1.)/Count;
					const FVector B(1.994*U-.997,Side*Rng.FRandRange(.52f,.98f),Rng.FRandRange(.06f,.34f));
					const FVector Seam(0.,Side*.32,-.039);
					Face(A,B,B+Seam,A+Seam,I%4==1?BreachCopper:BreachIron);
					Face(A,B,B+FVector(0.,0.,-B.Z),A+FVector(0.,0.,-A.Z),BreachChar);
					if (Side==1 && bPatched)
					{
						const double X = A.X+.16/Count;
						Face({X,-1.28,.42},{B.X,-1.28,.42},{B.X,1.28,.42},{X,1.28,.42},I%3==0?BreachIron:BreachSteel,0,0,0,I);
					}
					else if (Side==1 && Rng.FRand()<.29f)
					{
						Strip({A.X,.55,.074},{B.X,-.47,.044},.053,.05,BreachIron);
						Strip({A.X,.52,.13},{A.X+.29/Count,.25,.12},.052,.04,I%2==0?BreachHot:BreachLamp);
					}
					A=B;
				}
			}
		}

		// Sweep a web and two flanges from a level attachment into a torn,
		// twisted cantilever. Cross-section dimensions are in centimetres.
		FVector Girder(double Start, double End, double Floor, double Lift, double Bend, double Roll, double Size)
		{
			const double H=FMath::Min(25.,.065*Height);
			const double Bow=FMath::Min(.56,.52*FMath::Abs(End-Start));
			const double Direction=FMath::Sign(End-Start);
			FVector Previous[6];
			FVector Tip=FVector::ZeroVector;
			constexpr int32 Sections=7;
			for (int32 I=0; I<=Sections; ++I)
			{
				const double T=double(I)/Sections;
				const double Warp=FMath::SmoothStep(.16,.96,T);
				const double Angle=Roll*Warp;
				const double C=FMath::Cos(Angle), S=FMath::Sin(Angle);
				// The attached portion stays straight until the first joint.
				const double Y=Floor+Bend*Bow*(Warp-.21*FMath::Sin(T*UE_DOUBLE_PI));
				const double Z=Lift+.087*Warp+.129*FMath::Sin(UE_DOUBLE_PI*T)*Size;
				Tip=OnDeck(FMath::Lerp(Start,End,T),Y,Z);
				const FVector V(0.,Rise.Y,Rise.Z);
				const FVector Deck=V.GetSafeNormal();
				const FVector Up(Deck.Y*H*C/Width,Deck.Z*H*C/Height,H*S/(.52*Height));
				const FVector Side(-Deck.Y*H*S/Width,-Deck.Z*H*S/Height,H*C/(.52*Height));
				const FVector Flange=Side*(.67+.18*Warp);
				const FVector Rip=I==Sections ? FVector(Across.Y,Across.Z,0.)*Direction*.036 : FVector::ZeroVector;
				const FVector Current[6]={Tip-Up-Flange,Tip-Up,Tip-Up+Flange+Rip,
					Tip+Up-Flange-Rip,Tip+Up,Tip+Up+Flange};
				if (I>0)
				{
					Face(Previous[1],Current[1],Current[4],Previous[4],I==Sections?BreachCopper:BreachIron);
					Face(Previous[0],Current[0],Current[2],Previous[2],BreachSteel);
					Face(Previous[3],Current[3],Current[5],Previous[5],FTint(.61f,.56f,.46f,0.f));
				}
				for (int32 K=0; K<6; ++K) { Previous[K]=Current[K]; }
			}
			return Tip;
		}

		// Clip each structural run to the actual tear. A folded lip may
		// cross one deck several times, so pair all the sorted intersections.
		void Frames(TConstArrayView<FVector> Lip, bool bTrimmed)
		{
			const double Loss=Severity/3.;
			const double Twist=bTrimmed ? 0. : Loss;
			double Low=UE_DOUBLE_BIG_NUMBER, High=-UE_DOUBLE_BIG_NUMBER;
			TArray<FVector2D,TInlineAllocator<64>> Outline;
			for (FVector P : Lip)
			{
				const FVector2D UV=DeckUV(P);
				Low=FMath::Min(Low,UV.Y);
				High=FMath::Max(High,UV.Y);
				Outline.Add(UV);
			}
			for (int32 Floor=FMath::CeilToInt(Low); Floor<=High; ++Floor)
			{
				TArray<double,TInlineAllocator<8>> Crossings;
				FVector2D A=Outline.Last();
				for (const FVector2D B : Outline)
				{
					if ((A.Y>Floor)!=(B.Y>Floor))
					{
						Crossings.Add(FMath::Lerp(A.X,B.X,(Floor-A.Y)/(B.Y-A.Y)));
					}
					A=B;
				}
				Crossings.Sort();
				for (int32 Pair=1; Pair<Crossings.Num(); Pair+=2)
				{
					const double Left=Crossings[Pair-1], Right=Crossings[Pair];
					if (Right-Left<.32) { continue; }
					// Independent streams keep the surviving floors and sides
					// stable as the aperture grows across a new deck.
					const int32 Key=Rng.GetInitialSeed() ^ (Floor*3571) ^ (Pair*7919);
					FRandomStream Course(Key);
					const double Gap=FMath::Lerp(Left,Right,double(Course.FRandRange(.33f,.67f)));
					for (int32 Sign : {-1,1})
					{
						FRandomStream Damage(Key ^ (Sign*1657));
						const double Start=Sign<0 ? Left : Right;
						const double Eaten=(Right-Left)*(.035+.24*Loss)*Damage.FRandRange(.41f,1.16f);
						const double End=Gap+Sign*Eaten;
						const double Length=(Start-End)*Sign;
						if (Length<.17 || Damage.FRand()<.06f+.16f*Loss) { continue; }
						const double Z=Damage.FRandRange(.112f,.147f);
						const FVector Root=OnDeck(Start,Floor,Z);
						const double Size=FMath::Min(.11,19./Height);
						const double Bend=(Damage.FRand()<.67f?-1.:1.)*Damage.FRandRange(.72f,1.49f)*Twist;
						const double Roll=Damage.FRandRange(1.48f,2.85f)*Twist*Sign;
						const bool bBent=Twist>0. && Length>.28 && Damage.FRand()<.54+.42*Twist;
						const FVector Tip=bBent ? Girder(Start,End,Floor,Z,Bend,Roll,Twist) : OnDeck(End,Floor,Z);
						if (!bBent)
						{
							const FVector Flange(0.,0.,.021);
							Strip(Root,Tip,Size,.072,BreachIron);
							Strip(Root+Flange,Tip+Flange,.31*Size,.025,BreachSteel);
						}
						const FVector2D Socket=DeckUV(Tip);
						const FVector Bracket=OnDeck(Socket.X+Sign*FMath::Min(.09,.27*Length),Socket.Y-.108,Tip.Z+.026);
						Strip(Tip,Bracket,.41*Size,.043,BreachCopper);
						if (Damage.FRand()<.61f-.23f*Loss)
						{
							const double Stop=FMath::Lerp(Start,End,bBent?.21:.64);
							Strip(OnDeck(Start,Floor-.056,Z+.043),OnDeck(Stop,Floor-.056,Z+.043),
								.29*Size,.021,Damage.FRand()<.72f?BreachLamp:BreachHot);
						}
						if (bTrimmed || Damage.FRand()>.29+.57*Loss) { continue; }
						// A loose line trails from the deformed socket.
						const FVector2D Anchor=DeckUV(Bracket);
						FVector LastPoint=Bracket;
						const double Drop=FMath::Min(Height*.54/DeckPitch,double(Damage.FRandRange(.28f,.74f)));
						const bool bHarness=bBent && Length>.51 && Severity>=2 && Damage.FRand()<.62f;
						FVector LastCable=Bracket;
						const double Swing=Damage.FRandRange(-.22f,.28f);
						const double Span=FMath::Min(.32,FMath::Abs(Start-End)*.71);
						for (int32 I=1; I<=7; ++I)
						{
							const double T=I/7.;
							const double U=Anchor.X+Sign*Span*T+Swing*FMath::Sin(T*4.2);
							const FVector Point=OnDeck(U,Anchor.Y-Drop*T,Bracket.Z+.093*FMath::Sin(3.1*T));
							Strip(LastPoint,Point,.33*Size,.02,I==7?BreachSteel:BreachCopper);
							if (bHarness)
							{
								const double Slack=FMath::Sin(UE_DOUBLE_PI*T);
								const FVector Cable=OnDeck(U+Sign*(.065*Slack+.047*T),Anchor.Y-Drop*T-.12*Slack,Point.Z+.032*Slack);
								Strip(LastCable,Cable,.46*Size,.024,I==7?BreachHot:BreachSteel);
								LastCable=Cable;
							}
							LastPoint=Point;
						}
					}
				}
			}
		}

		// The central aperture is dark and uninterrupted between the severed
		// frames. Recessed deck edges move in parallax below the broken skin.
		void Opening(bool bTrimmed)
		{
			constexpr int32 N = 64;
			FVector Lip[N], Shoulder[N], Skirt[N];
			const double Bend=Rng.FRandRange(0.f,6.28f);
			const int32 Lobes=Rng.RandRange(3,6);
			const double Kink=Rng.FRandRange(-.46f,.46f);
			const double Bias=Rng.FRandRange(-.32f,.32f);
			for (int32 I=0; I<N; ++I)
			{
				const double Angle = 2.*UE_DOUBLE_PI*I/N;
				const FVector Radial(FMath::Cos(Angle),FMath::Sin(Angle),0.);
				// Keep angular order around the aperture even at a deep notch.
				const double Ripple = FMath::Sin(Angle*Lobes+Bend);
				const double Split = FMath::Sin(Angle*2.+Bend);
				const double Grain=.037*FMath::Sin(Angle*11.+Bend)+.022*FMath::Cos(Angle*17.-Bend);
				const double Failure=Severity/3.;
				const double Lobe=.5+.5*FMath::Sin(Angle*3.+Bend+Ripple);
				const double R = bExplosion ? .73+.073*Ripple+.067*Split+Grain+Failure*(.088+.19*Lobe) :
					FMath::Clamp(.76+Failure*(.065+.17*Lobe)+.12*Ripple+.18*Split+Bias*Radial.X+Kink*Radial.Y*FMath::Cos(3.*Angle)
						+Grain,.34,1.17);
				const double Fold=.5+.5*FMath::Cos(Angle*7.+3.*Split+Bend);
				const double Peel=.5+.5*FMath::Sin(Angle*5.-Bend+.61*Ripple);
				Lip[I]=Radial*R;
				Shoulder[I]=Radial*(R+.026+.095*Fold*Peel);
				Shoulder[I].Z=bTrimmed?.092:.069+.26*Fold;
				Skirt[I]=Radial*(R+.054+.233*Peel+.043*Fold);
				Skirt[I].Z=.006;
			}
			for (int32 I=0; I<N; ++I)
			{
				const int32 J=(I+1)%N;
				const FVector A=Lip[I], B=Lip[J], L=Shoulder[I], R=Shoulder[J];
				// The hole narrows inwards. A tiny central fan avoids duplicated vertices.
				// A single chord across a convex hull can bury the deck shader.
				// Keep the angular sectors joined and preserve signed UVs.
				double Previous=.001;
				for (int32 Ring=1; Ring<=4; ++Ring)
				{
					const double T=Ring*.25;
					Face(A*Previous,A*T,B*T,B*Previous,BreachChar,1);
					Previous=T;
				}
				const FVector Recess(0.,0.,.049);
				Face(A,B,B+Recess,A+Recess,BreachChar);
				Face(A+Recess,B+Recess,R,L,BreachIron);
				// Roll the scorched skin away from the lip, keeping a bright
				// highlight along the fracture and a thin oxidised outer seam.
				FVector PrevL=L, PrevR=R;
				const bool bBurnt=L.Z<.13 || R.Z<.13;
				const FTint Torn = bBurnt ? BreachIron : FTint(.39f,.36f,.32f,0.f);
				for (int32 K=1; K<=4; ++K)
				{
					const double Arc=K*UE_DOUBLE_PI/8.;
					FVector NextL=FMath::Lerp(L,Skirt[I],1.-FMath::Cos(Arc));
					FVector NextR=FMath::Lerp(R,Skirt[J],1.-FMath::Cos(Arc));
					NextL.Z=FMath::Lerp(L.Z,Skirt[I].Z,FMath::Sin(Arc));
					NextR.Z=FMath::Lerp(R.Z,Skirt[J].Z,FMath::Sin(Arc));
					Face(PrevL,PrevR,NextR,NextL,K==1?Torn:K==4 || bBurnt?BreachChar:BreachIron);
					PrevL=NextL;
					PrevR=NextR;
				}
				if (bTrimmed || I%3!=0 || Rng.FRand()<.38f) { continue; }
				// A curled strip of separated laminate tapers towards a torn end.
				const int32 M=(I+2)%N;
				const double FailureScale=Severity/3.;
				const double Lift=Rng.FRandRange(.11f,.31f)*(1.+.16*Severity);
				const double Length=Rng.FRandRange(.103f,.34f)*(1.-.24*FailureScale);
				const double Twist=Rng.FRandRange(-.14f,.14f);
				const double Curl=Rng.FRandRange(1.7f,2.83f);
				const FVector Center=(L+Shoulder[M])*.5;
				const FVector Half=(Shoulder[M]-L)*.5;
				const FVector Sweep(-Center.Y,Center.X,0.);
				const FVector Radial=FVector(Center.X,Center.Y,0.).GetSafeNormal();
				FVector U=L, V=Shoulder[M];
				for (int32 K=1; K<=6; ++K)
				{
					const double T=K/6.;
					const FVector Mid=Center+Sweep*(T*T*Twist)+Radial*(Length*(1.-FMath::Cos(T*1.84)))+
						FVector(0.,0.,Lift*FMath::Sin(T*Curl));
					const FVector Edge=Half*(1.-.45*T)+FVector(0.,0.,Twist*T);
					const FVector NextU=Mid-Edge, NextV=Mid+Edge-Radial*(T*T*.084);
					Face(U,V,NextV,NextU,K==6?Torn:K>3?BreachSteel:BreachIron);
					Face(U,NextU,NextU-Recess*.31,U-Recess*.31,K<4?BreachCopper:BreachSteel);
					U=NextU;
					V=NextV;
				}
			}
			Frames(Lip,bTrimmed);
			if (bTrimmed) { return; }
			Strip({-.74,-.52,.22},{-.38,-.21,.31},.062,.08,BreachCopper);
			Strip({-.42,-.25,.322},{-.37,-.2,.32},.05,.064,BreachHot);
			Strip({.82,.31,.24},{.47,.19,.29},.07,.08,BreachIron);
			Strip({.52,.2,.30},{.46,.18,.30},.048,.064,BreachLamp);
		}

		void Arcs()
		{
			for (int32 Strand=0; Strand<4; ++Strand)
			{
				const FVector From = Strand<2 ? FVector(-.37,-.2,.32) : FVector(.46,.18,.30);
				const FVector To = Strand==0 ? FVector(.46,.18,.3) : Strand==1 ? FVector(-.52,.56,.16)
					: Strand==2 ? FVector(.28,-.74,.18) : FVector(-.36,.56,.22);
				const FVector V=To-From;
				const FVector Side=FVector(-V.Y,V.X,0.).GetSafeNormal();
				FVector A=From;
				for (int32 J=1; J<=13; ++J)
				{
					const double T=J/13.;
					const double Bow=FMath::Sin(UE_DOUBLE_PI*T);
					const FVector B=From+V*T+Bow*(Side*Rng.FRandRange(-.115f,.115f)+FVector(0.,0.,Rng.FRandRange(.11f,.32f)));
					const FVector W=Side*(Strand==0?.092:.067);
					Face(A-W,B-W,B+W,A+W,BreachLamp,2,Strand,J);
					A=B;
				}
			}
		}

		// Walk across adjacent courses, stopping at a gap or sharp change
		// of hull normal. Each branch belongs to the parent wound's repair.
		void Buckle(UPrimitiveComponent& Hull, const FTransform& Frame, int32 Steps)
		{
			const FVector Out=-Frame.GetUnitAxis(EAxis::X);
			const FVector Reach=Height*.43*Out;
			const FCollisionQueryParams Query(SCENE_QUERY_STAT(BreachSpread),true);
			for (int32 Side : {-1,1})
			{
				FRandomStream Chain(Rng.GetInitialSeed() ^ (Side*1657));
				double Y=Side*Chain.FRandRange(-.25f,.25f);
				for (int32 I=0; I<Steps; ++I)
				{
					const double X=Side*(1.06+I*.24);
					Y+=Chain.FRandRange(-.13f,.17f);
					const double Span=Chain.FRandRange(.09f,.21f)/(1.+I*.37);
					const double Tip=X+Side*Chain.FRandRange(.159f,.227f);
					FVector Corners[]={{X,Y-Span,0.},{Tip,Y-Span*.54,0.},{Tip,Y+Span*.72,0.},{X,Y+Span,0.}};
					bool bSupported=true;
					for (auto& P : Corners)
					{
						const FVector At=Frame.TransformPositionNoScale({0.,P.X*Width,P.Y*Height});
						FHitResult Hit;
						if (!Hull.LineTraceComponent(Hit,At+Reach,At-Reach,Query) || Hit.ImpactNormal.Dot(Out)<.8)
						{
							bSupported=false;
							break;
						}
						P.Z=((FVector(Hit.ImpactPoint-At).Dot(Out)+Map(P).X)/Height+.024)/.52;
					}
					if (!bSupported) { break; }
					const FVector A=Corners[0],B=Corners[1],C=Corners[2],D=Corners[3];
					const FVector F(0.,0.,Chain.FRandRange(.065f,.245f)/(1.+I*.5));
					Face(A,B,C,D,BreachChar);
					const FVector L=A+F, R=D+F*.38;
					const FVector Joint=L*.38+R*.62;
					const FVector Bend=B*.38+C*.62;
					Face(L,B,Bend,Joint,I==0?BreachIron:BreachSteel);
					Face(Joint,Bend,C,R,FTint(.065f,.08f,.10f,0.f));
					const FVector Shim(0.,0.,.014);
					Strip(Joint+Shim,Bend+Shim,.022,.02,BreachChar);
					Strip(L+Shim,R+Shim,.025,.028,I==0?BreachCopper:BreachIron);
					for (double T : {.18,.79})
					{
						const FVector Bolt=FMath::Lerp(L,R,T)+Shim;
						Strip(Bolt,Bolt+FVector(Side*.033,0.,0.),.047,.019,BreachSteel);
					}
					Face(A,D,D+F*.38,A+F,BreachCopper);
					Strip(A+F,B,.025,.037,I==0?BreachCopper:BreachIron);
				}
			}
		}

		void Patch(int32 Step)
		{
			// Allocate the whole patch first, including the missing plates. As
			// the repair progresses the sheets already fitted stay in place.
			const int32 Rows = bExplosion ? Rng.RandRange(3,4) : 2;
			const double Pitch = 2.16/Rows;
			const int32 Offset = Rng.RandRange(0,1);
			for (int32 Row=0; Row<Rows; ++Row)
			{
				const double Y = (Row-(Rows-1)*.5)*Pitch;
				const bool bEdge = Row==0 || Row==Rows-1;
				const int32 Count = Rng.RandRange(2,3);
				const double Half = Pitch*.5;
				const double Start = Rng.FRandRange(-1.29f,-1.05f)+(bEdge?.135:0.);
				const double End = Rng.FRandRange(1.05f,1.29f)-(bEdge?.135:0.);
				double L=Start;
				for (int32 Column=0; Column<Count; ++Column)
				{
					const double R = Column==Count-1 ? End :
						FMath::Lerp(Start,End,(Column+Rng.FRandRange(.65f,1.35f))/Count);
					const double Z = .273 + .013*Row + .009*Column;
					const float Shade = Rng.FRandRange(.23f,.55f);
					const bool bWarm = Rng.FRand()<.23f;
					const FTint Metal = bWarm ? FTint(Shade,Shade*.95f,Shade*.86f,0.f) : FTint(.73f*Shade,.87f*Shade,Shade,0.f);
					const int32 Stamp = Rng.RandRange(0,4);
					const bool bOuter = Column==((Row+Offset)%2==0 ? 0 : Count-1);
					const bool bFit = Step!=1 || bOuter || (bEdge && Count==3 && Column==1 && Row==0);
					const double X = L;
					L=R;
					if (!bFit) { continue; }
					Strip({X,Y,Z-.047},{R,Y,Z-.047},Pitch,.17,BreachIron);
					const int32 Sheet=(uint32(Rng.GetInitialSeed())+Row*13+Column*7)%128;
					Strip({X+.012,Y,Z},{R-.012,Y,Z},Pitch-.025,.05,Metal,Sheet);
					for (double Edge : {X+.056,R-.056})
					{
						for (double J : {Y-Half+.071,Y+Half-.071})
						{
							Strip({Edge-.018,J,Z+.018},{Edge+.018,J,Z+.018},.038,.023,BreachIron);
						}
					}
					const double Seam = Y+Half-.038;
					Strip({X+.034,Seam,Z+.011},{R-.034,Seam,Z+.011},.023,.013,BreachSteel);
					if (Stamp<2)
					{
						const FTint Paint = Stamp==0 ? FTint(.45f,.048f,.026f,0.f) : FTint(.77f,.43f,.08f,0.f);
						Strip({X+.104,Y-Half*.51,Z+.012},{X+.231,Y-Half*.51,Z+.012},.034,.014,Paint);
						Strip({X+.104,Y-Half*.51+.052,Z+.011},{X+.192,Y-Half*.51+.052,Z+.011},.018,.014,BreachIron);
					}
					else if (Stamp==2 || (Step==3 && bOuter))
					{
						Strip({X+.095,Y+.06,Z+.027},{R-.095,Y+.06,Z+.027},.06,.032,BreachSteel);
					}
				}
			}
		}
	};
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDeckAlignment, "Slonk.Combat.DeckAlignment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FSlonkDeckAlignment::RunTest(const FString&)
{
	const FVector Contact(-1480.,-1494.,-1770.);
	const FQuat ShipPose=FRotator(32.,-71.,48.).Quaternion();
	for (double Pitch : {0.,23.,-35.,90.,-90.})
	{
		for (double Roll : {0.,38.,-87.,163.})
		{
			const FQuat Impact=FRotator(Pitch,90.,Roll).Quaternion();
			FCutaway Model(2120.f,true,911);
			Model.AlignDecks(Impact,Contact);
			// A gently rounded hull keeps this from passing on flat planes alone.
			for (int32 I=0; I<=Model.Last; ++I)
			{
				for (int32 J=0; J<=Model.Last; ++J)
				{
					Model.Skin[I][J]=-2.*((I-2)*(I-2)+(J-2)*(J-2));
				}
			}
			const FVector Axis=FMath::Abs(Pitch)>80. ? FVector::RightVector : FVector::UpVector;
			for (double X : {-.43,.04,.31})
			{
				const FVector Point=Model.OnDeck(X,0.,.123);
				const FVector Offset=Impact.RotateVector(Model.Map(Point));
				const FVector World=ShipPose.RotateVector(Contact+Offset);
				const double Height=World.Dot(ShipPose.RotateVector(Axis));
				const double Row=Height/FCutaway::DeckPitch;
				TestTrue(TEXT("Beam stays on a ship plane through pitch, yaw and roll"),
					FMath::IsNearlyEqual(Row,double(FMath::RoundToInt(Row)),.00001));
				TestTrue(TEXT("Depth material and visible frame share coordinates"),
					Model.DeckUV(Point).Equals(FVector2D(X,0.),.00001));
			}
		}
	}
	return true;
}
#endif

void UHullScarComponent::UpdateDetail()
{
	if (CutLength>0.f)
	{
		if (Heat>5.f || CutLength<.53f*Radius || Coverage<.2f)
		{
			if (Detail) { Detail->DestroyComponent(); Detail=nullptr; }
			return;
		}
		const int32 Desired = Coverage<.78f ? 2 : 0;
		if (!Detail || Stage!=Desired) { Stage=Desired; BuildDetail(); }
		return;
	}
	const bool bDeep = Energy >= (bCrater ? 8.f : 12.f);
	const int32 Next = !bDeep || Coverage < .065f ? -1 : Coverage > .88f ? 0 : Coverage > .63f ? 1 : Coverage > .24f ? 2 : 3;
	const int32 MaxSteps = FMath::Min(3,1+GetBreachSeverity());
	const int32 Reached = BurstAge < 0.f || BurstAge >= 1.45f ? 3 : BurstAge >= .84f ? 2 : BurstAge >= .36f ? 1 : 0;
	const int32 Steps = Next==0 ? FMath::Min(FMath::Max(Reached,PanelSteps),MaxSteps) : Next==1 ? FMath::Min(1,Reached) : 0;
	const bool bLive = Next==0 && BurstAge>=0.f;
	if (Next == Stage && Steps == PanelSteps && bLive == bDischarging && (Stage < 0 || Radius < BuiltRadius * 1.18f)) { return; }
	Stage = Next;
	PanelSteps = Steps;
	bDischarging = bLive;
	if (!bLive) { ClearVent(); }
	if (Stage < 0)
	{
		if (Detail) { Detail->DestroyComponent(); Detail = nullptr; }
		return;
	}
	BuildDetail();
}

void UHullScarComponent::BuildDetail()
{
	if (!Detail)
	{
		auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Slonk/Materials/M_BreachMetal.M_BreachMetal"));
		auto* Depth = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Slonk/Materials/M_BreachWell.M_BreachWell"));
		if (!Material || !Depth) { return; }
		Detail = NewObject<UDynamicMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		Detail->SetupAttachment(this);
		Detail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Detail->SetGenerateOverlapEvents(false);
		Detail->SetReceivesDecals(false);
		Detail->SetCastShadow(false);
		Detail->SetMaterial(0,Material);
		Well = UMaterialInstanceDynamic::Create(Depth,Detail);
		Well->SetScalarParameterValue(TEXT("Seed"),float(PatternSeed & 1023));
		Detail->SetMaterial(1,Well);
		Detail->RegisterComponent();
	}
	FCutaway Model(Radius,bCrater,PatternSeed,GetBreachSeverity());
	if (bCrater)
	{
		// Above a full photon hit the extra spread runs primarily along
		// the hull. Keep the rim and its repair sheets on the curved flank.
		Model.Height *= FMath::Lerp(1.,.77,FMath::SmoothStep(60.,100.,double(Energy)));
	}
	if (CutLength>0.f)
	{
		Model.Width=CutLength*.5;
		Model.Height=Radius*.24;
		if (Surface.IsValid()) { Model.Fit(*Surface.Get(),GetComponentTransform()); }
		Model.Trench(Stage>0);
		Detail->GetDynamicMesh()->SetMesh(MoveTemp(Model.Mesh));
		return;
	}
	if (Surface.IsValid()) { Model.Fit(*Surface.Get(),GetComponentTransform(),true); }
	if (Stage <= 1)
	{
		Well->SetScalarParameterValue(TEXT("Collapse"),GetBreachSeverity()/3.f);
		Model.AlignDecks(GetRelativeRotation().Quaternion(),GetRelativeLocation());
		Well->SetVectorParameterValue(TEXT("Across"),FLinearColor(FVector3f(Model.Across)));
		Well->SetVectorParameterValue(TEXT("Rise"),FLinearColor(FVector3f(Model.Rise)));
		Model.Opening(Stage==1);
	}
	if (bDischarging)
	{
		if (!Discharge)
		{
			if (auto* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Slonk/Materials/M_BreachArc.M_BreachArc")))
			{
				Discharge = UMaterialInstanceDynamic::Create(Mat,Detail);
				Discharge->SetScalarParameterValue(TEXT("Seed"),float(PatternSeed & 1023));
				Detail->SetMaterial(2,Discharge);
			}
		}
		if (Discharge) { Model.Arcs(); }
		OpenVent();
	}
	if (Surface.IsValid() && PanelSteps > 0) { Model.Buckle(*Surface.Get(),GetComponentTransform(),PanelSteps); }
	if (Stage > 0) { Model.Rng.Initialize(PatternSeed); Model.Patch(Stage); }
	Detail->GetDynamicMesh()->SetMesh(MoveTemp(Model.Mesh));
	BuiltRadius = Radius;
}

void UHullScarComponent::OpenVent()
{
	// One ray-integrated volume per active breach. No simulation after blowdown.
	if (!Vent)
	{
		auto* Material = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Slonk/Materials/M_BreachVent.M_BreachVent"));
		auto* Box = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (!Material || !Box) { return; }
		Vent = NewObject<UStaticMeshComponent>(GetOwner(),NAME_None,RF_Transient);
		Vent->SetupAttachment(this);
		Vent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Vent->SetGenerateOverlapEvents(false);
		Vent->SetReceivesDecals(false);
		Vent->SetCastShadow(false);
		Vent->SetStaticMesh(Box);
		Gas = UMaterialInstanceDynamic::Create(Material,Vent);
		Gas->SetScalarParameterValue(TEXT("Seed"),float(PatternSeed & 255));
		Vent->SetMaterial(0,Gas);
		Vent->RegisterComponent();
	}
	Vent->SetRelativeLocation(FVector(-Radius*.84,0.,0.));
	Vent->SetRelativeScale3D(FVector(Radius*.0168));
}

void UHullScarComponent::ClearVent()
{
	if (IsValid(Vent)) { Vent->DestroyComponent(); }
	Vent = nullptr;
	Gas = nullptr;
	if (Discharge && IsValid(Detail)) { Detail->SetMaterial(2,nullptr); }
	Discharge = nullptr;
}

void UHullScarComponent::Eject()
{
	if (!Surface.IsValid() || !Surface->IsVisible() || GetOwner()->IsHidden()) { return; }
	const auto* Vessel = Cast<AProceduralStarship>(GetOwner());
	if (Vessel && Vessel->GetCloakPhase() > 0.f) { return; }
	const FVector Base = Vessel ? Vessel->Velocity : GetOwner()->GetVelocity();
	const FVector Out = -GetForwardVector();
	FRandomStream Rng(PatternSeed ^ (GetBreachSeverity()*4099));
	for (int32 I=0; I<(bCrater ? 6 : 3)+GetBreachSeverity()*2; ++I)
	{
		const FVector Dir = Rng.VRandCone(Out,1.16f);
		auto* Fragment = GetWorld()->SpawnActor<AHullDebris>(GetComponentLocation()+Dir*Radius*.22,Dir.Rotation());
		if (!Fragment) { continue; }
		const double Length = Radius*Rng.FRandRange(.073f,.209f);
		Fragment->Mesh->SetRelativeScale3D(FVector(Length,Length*Rng.FRandRange(.31f,.92f),Length*.095)/100.);
		Fragment->Mesh->SetMaterial(0,Surface->GetMaterial(0));
		Fragment->Velocity = Base + Dir*Radius*Rng.FRandRange(.56f,2.1f);
		Fragment->Tumble = FRotator(Rng.FRandRange(-160.f,160.f),Rng.FRandRange(-250.f,250.f),75.);
		Fragment->LifeSeconds = Rng.FRandRange(2.1f,4.8f);
	}
}

void UHullScarComponent::Pulse(float Scale)
{
	const FVector Site = GetComponentLocation() + Radius * (.13 * -GetForwardVector() + (Scale > .3f ? .22 : -.28)*GetRightVector());
	if (auto* Fx = AExplosionEffect::SpawnExplosion(GetWorld(),Site,Radius*Scale,.39f))
	{
		Fx->AttachToComponent(this,FAttachmentTransformRules::KeepWorldTransform);
		Fx->LightIntensity *= .08f;
	}
}
