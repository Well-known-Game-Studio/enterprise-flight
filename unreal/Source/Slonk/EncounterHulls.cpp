#include "VesselDesign.h"
#include "MeshPrims.h"

namespace
{
	using namespace SlonkMesh;
	using RL = URunningLightsComponent;

	// Cargo containers latch to a backbone. The transverse cradle and drive pods
	// remain at the aft end regardless of how many containers are fitted.
	void Freighter(const SlonkDesign::FLayout& Plan, float L, UDynamicMesh* H, UDynamicMesh* G,
		UDynamicMesh* W, TArray<FRunningLight>& Lamps)
	{
		CurrentMaterialID() = 1;
		Box(H, FVector(-.045, 0, 0)*L, FVector(.86,.097,.103)*L);
		Box(H, FVector(-.348,0,0)*L, FVector(.102,Plan.Span*2,.058)*L);
		CurrentMaterialID() = 0;
		// Raised control house with a recessed sensor band and two bridge decks.
		RevolveX(H, FVector::ZeroVector, Scaled({ {0,.25},{.067,.27},{.093,.31},{.093,.402},
			{.086,.414},{.081,.467},{.058,.5},{0,.5} }, L,L), 12,.78f,1.12f);
		CurrentMaterialID() = 1;
		CylinderX(H, FVector(.495,0,0)*L, .039f*L, .008f*L, 16);
		CurrentMaterialID() = 2;
		CylinderX(H, FVector(.502,0,0)*L, .031f*L, .003f*L, 16);
		CurrentMaterialID() = 0;
		CylinderX(G, FVector(.504,0,0)*L, .009f*L, .002f*L, 16);
		Box(H, FVector(.37,0,.073)*L, FVector(.135,.116,.045)*L);
		Box(H, FVector(.377,0,.099)*L, FVector(.086,.085,.011)*L);
		Box(W, FVector(.438,0,.083)*L, FVector(.003,.088,.006)*L);
		const float Pitch = .54f / Plan.Count;
		for (int32 Sign : {-1,1})
		{
			// Dockside grapple rails, fore and aft towers and dorsal drive vents.
			CurrentMaterialID() = 1;
			Box(H,FVector(.018,Sign*.033,.06)*L,FVector(.56,.012,.023)*L);
			Box(H,FVector(.385,Sign*.085,.008)*L,FVector(.115,.042,.058)*L);
			CurrentMaterialID() = 0;
			Box(H,FVector(.392,Sign*.105,.008)*L,FVector(.087,.009,.042)*L);
			Box(H,FVector(-.372,Sign*.038,.046)*L,FVector(.136,.057,.06)*L);
			CurrentMaterialID() = 1;
			for (int32 K=0; K<7; ++K)
			{
				Box(H,FVector(-.423+.016*K,Sign*.038,.077)*L,FVector(.008,.047,.007)*L);
			}
			CurrentMaterialID() = 0;
			const float Y = Sign * Plan.Span;
			const FVector Axis(0,Y,0);
			RevolveX(H, Axis*L, Scaled({ {0,-.5},{.029,-.5},{.034,-.465},{.034,-.304},
				{.028,-.275},{.014,-.257},{0,-.257} },L,L),16,1.15f,1.f);
			CurrentMaterialID() = 1;
			CylinderX(H, FVector(-.436,Y,0)*L,.036f*L,.015f*L);
			CylinderX(H, FVector(-.328,Y,0)*L,.036f*L,.012f*L);
			CurrentMaterialID() = 0;
			CylinderX(G, FVector(-.502,Y,0)*L,.021f*L,.004f*L);
			Box(G, FVector(-.374,Y+Sign*.033,0)*L, FVector(.086,.004,.008)*L);
			Lamps.Emplace(FVector(-.287,Y+Sign*.032,0)*L, Sign < 0 ? RL::PortRed() : RL::StarboardGreen(),
				ERunningLightMode::Blink,1.4f,0.f,L*.0018f);
			// The rack width follows a common loading gauge. Keep the structural
			// frames separate from the paint on the removable pods.
			for (int32 I=0; I<Plan.Count; ++I)
			{
				const double X = -.258 + Pitch*(I+.5);
				const FVector Center(X,Sign*.102,0);
				CurrentMaterialID() = 1;
				Box(H,FVector(X,Sign*.062,0)*L,FVector(Pitch*.65,.071,.082)*L);
				CurrentMaterialID() = I%3==0 ? 2 : 0;
				Extrude(H,Center*L,FVector::YAxisVector,FVector::ZAxisVector,
					RoundRect(.054f*L,Plan.Rake*L,.011f*L,2),Pitch*.93f*L);
				CurrentMaterialID() = 1;
				for (const float Offset : {-.32f,.32f})
				{
					Extrude(H,(Center+FVector(Pitch*Offset,0,0))*L,FVector::YAxisVector,FVector::ZAxisVector,
						RoundRect(.056f*L,(Plan.Rake+.002f)*L,.012f*L,2),.006f*L);
				}
				// A pair of orange lock shoes picks up the transverse clamp on each rack.
				Box(H,FVector(X,Sign*.093,Plan.Rake)*L,FVector(.026,.115,.014)*L);
				CurrentMaterialID() = 2;
				for (double Rail : {.048,.137})
				{
					Box(H,FVector(X,Sign*Rail,Plan.Rake+.007)*L,FVector(.034,.022,.014)*L);
				}
				CurrentMaterialID() = 1;
				Box(H,FVector(X,Sign*.156,0)*L,FVector(Pitch*.38,.004,.046)*L);
				CurrentMaterialID() = 0;
				for (int32 Rib=0; Rib<3; ++Rib)
				{
					Box(H,FVector(X,Sign*.158,-.014+.008*Rib)*L,FVector(.28*Pitch,.003,.004)*L);
				}
				Box(W,FVector(X,Sign*.158,.014)*L,FVector(.011,.002,.003)*L);
			}
			CurrentMaterialID() = 0;
			for (int32 I=0; I<5; ++I)
			{
				Box(W,FVector(.327+.021*I,Sign*.058,.081)*L,FVector(.011,.003,.005)*L);
			}
		}
		Lamps.Emplace(FVector(.375,0,.106)*L,RL::StrobeWhite(),ERunningLightMode::Strobe,2.f,0.f,L*.0018f);
	}

	// The visitor has no privileged "up". Each blade is a curved, hollow
	// arch between the drive collar and the forward node, in its own radial plane.
	void Visitor(const SlonkDesign::FLayout& Plan, float L, UDynamicMesh* H, UDynamicMesh* G,
		UDynamicMesh* W, TArray<FRunningLight>& Lamps)
	{
		RevolveX(H,FVector::ZeroVector,Scaled({ {0,-.5},{.021,-.47},{.05,-.366},{.064,-.321},
			{.042,-.255},{.019,-.135},{.027,.06},{.057,.24},{.082,.328},{.064,.403},{.015,.49},{0,.5} },L,L),32);
		CurrentMaterialID() = 1;
		RevolveX(H,FVector::ZeroVector,Scaled({ {0,-.362},{.056,-.362},{.075,-.327},{.063,-.306},{0,-.306} },L,L),32);
		CurrentMaterialID() = 0;
		// An articulated collar follows the spindle taper, clear of the forward crown.
		for (int32 K=0; K<5; ++K)
		{
			const double X = .105+K*.026;
			CurrentMaterialID() = K%2 == 0 ? 1 : 2;
			CylinderX(H, FVector(X,0,0)*L, (.043f+.004f*K)*L, .014f*L, 32);
		}
		CurrentMaterialID() = 0;
		CylinderX(W,FVector(-.307,0,0)*L,.064f*L,.006f*L,32);
		CylinderX(G,FVector(.405,0,0)*L,.065f*L,.005f*L,32);
		for (int32 I=0; I<Plan.Count; ++I)
		{
			const double A = 2.*PI*I/Plan.Count + PI*.5;
			const FVector Radial(0,FMath::Cos(A),FMath::Sin(A));
			// Two nested arcs leave a clear opening through the ship.
			auto Blade = [&](double Lower, double Upper, double Start, double End)
			{
				TArray<FVector2D> Points;
				for (int32 Edge : {1,-1})
				{
					for (int32 K=0; K<=24; ++K)
					{
						const double T = FMath::Lerp(Start,End,(Edge>0 ? K : 24-K)/24.);
						const double Sweep = FMath::Sin(T*PI);
						const double X = -.36+.755*T-Plan.Rake*Sweep;
						const double R = .037+Sweep*(Plan.Span-.037)+(Edge>0 ? Upper : Lower)*(.23+.77*Sweep);
						Points.Add(FVector2D(X*L,R*L));
					}
				}
				return Points;
			};
			CurrentMaterialID() = 0;
			Extrude(H,FVector::ZeroVector,FVector::XAxisVector,Radial,Blade(-.059,.012,0,1),L*.024f);
			CurrentMaterialID() = 2;
			Extrude(H,FVector::ZeroVector,FVector::XAxisVector,Radial,Blade(-.032,.001,.08,.93),L*.029f);
			CurrentMaterialID() = 0;
			Extrude(G,FVector::ZeroVector,FVector::XAxisVector,Radial,Blade(-.018,-.014,.14,.84),L*.030f);
			CurrentMaterialID() = 1;
			Extrude(H,FVector::ZeroVector,FVector::XAxisVector,Radial,Blade(-.055,-.044,.22,.79),L*.026f);
			const FVector Tip = (Radial*(Plan.Span+.007)+FVector(.0175-Plan.Rake,0,0))*L;
			Ellipsoid(H,Tip,FVector(.046,.018,.019)*L,7);
			Lamps.Emplace(Tip+Radial*(L*.019),FLinearColor(.45f,.8f,1.f),ERunningLightMode::Blink,
				3.6f,float(I)/Plan.Count,L*.0018f);
		}
	}
}

void SlonkDesign::BuildEncounter(EStarshipClass Class, const FLayout& Plan, float Length, UDynamicMesh* Hull,
	UDynamicMesh* Glow, UDynamicMesh* Warm, TArray<FRunningLight>& Lamps)
{
	TGuardValue<int32> Slot(SlonkMesh::CurrentMaterialID(),0);
	if (Class == EStarshipClass::Visitor) { Visitor(Plan,Length,Hull,Glow,Warm,Lamps); }
	else { Freighter(Plan,Length,Hull,Glow,Warm,Lamps); }
}
