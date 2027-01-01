#pragma once

#include "CoreMinimal.h"

class UDynamicMesh;

// Station coordinates normalized by diameter. X points out through each entrance.
namespace SlonkDock
{
	constexpr int32 Ports = 3;
	constexpr double Deck = .429, Roof = .471, Mid = (Deck + Roof) / 2;
	constexpr double LeafX = .393, HalfWidth = .041, Travel = .045;
	/** The way in through the wall is narrower than its doors: its inner mouth, and half the way between its sides there, where it is
	 *  narrowest. And the line across the apron that is as far from that wall as from the ends of the cradles. */
	constexpr double MouthX = .3415, MouthHalf = .0336, CradleEnd = .252, ApronX = .2965;
	constexpr double BerthX = .205;
	constexpr double BerthY = .084;
	constexpr double Slope = 2.5;
	inline FVector Berth(int Side) { return {BerthX, Side*BerthY, Mid}; }
	inline bool OccupiedBerth(int Seed,int Port,int Side)
	{
		return Side==((Port+int(uint32(Seed)%2))%2 ? 1 : -1);
	}
	FTransform BeePose(int Index,double Seconds,double Diameter);
	void BuildBee(UDynamicMesh* Mesh);
	inline FRotator Bearing(int32 Index) { return FRotator(0., 60.+120.*Index, 0.); }
	inline FVector LocalPoint(int32 Index, double Diameter, const FVector& At)
	{
		return Bearing(Index).RotateVector(At * Diameter);
	}

	// One service vessel per port. Seconds are station simulation time. A
	// negative clock is a dwell alongside. At the outer holding point the
	// inbound vessel requests a new berth, without occupying the channel.
	constexpr double TransferX=.302;
	struct FLane
	{
		double Clock=-1.;
		int Side=1;
		bool InFlight() const { return Clock>0. && Clock<70.; }
		bool OwnsChannel() const { return (Clock>0. && Clock<32.) || Clock>44.; }
		bool Alongside() const { return Clock<=2. || Clock>=70.; }
		/** Coming about outside the doors, or about to, which she does without a look at who is there. */
		bool ComesAbout() const { return Clock>24. && Clock<40.; }
		int ReservedSide() const { return Clock>=32. && Clock<=44. ? 0 : Side; }
		double Extension() const;
		void Advance(double Seconds,bool Blocked,bool Clear);
		FTransform Pose() const;
		/** Whether a ship in the lane, X along it, stands in this vessel's way: outside her as she sets out, inside her as she comes in. */
		bool Meets(double X) const;
		/** Gives way to one: back to her berth, or to the outer holding point, and the channel is free. */
		void Yield(double Seconds);
	};
	// Pilots approach bow first. Translate across the open apron before
	// entering the cradle, never through its structural side frames.
	inline FVector PilotTarget(FVector Q,int Side)
	{
		if (Q.X>TransferX+.009) { return {TransferX,0,Mid}; }
		if (FMath::Abs(Q.Y-Side*BerthY)>.005) { return {TransferX,Side*BerthY,Mid}; }
		return Berth(Side);
	}

	struct FGate
	{
		double Aperture = 0;
		double Hold = 0;

		// An inbound ship opens the gate before reaching the mouth. The wider
		// retention zone keeps it open while the stern or wings are still inside.
		void Step(double Seconds, bool Approach, bool Occupied)
		{
			const bool Active = Approach || Occupied;
			const double Opening = Active ? Seconds : FMath::Min(Seconds, Hold);
			Hold = Active ? 8. : FMath::Max(0., Hold-Seconds);
			Aperture = FMath::Max(0., FMath::Min(1., Aperture+Opening/6.) - (Seconds-Opening)/8.);
		}
		double Offset() const { return .5*HalfWidth + Travel*FMath::SmoothStep(0.,1.,Aperture); }
	};
	inline bool InApproach(const FVector& P)
	{
		return P.X >= .155 && P.X <= .84 && FMath::Abs(P.Y) < .112 && FMath::Abs(P.Z-Mid) < .065;
	}
	inline bool InThreshold(const FVector& P)
	{
		return FMath::Abs(P.X-LeafX) < .085 && FMath::Abs(P.Y) < .17 && FMath::Abs(P.Z-Mid) < .078;
	}
	/** The water a ship is handled in with care: inside the crown, between its deck and its roof, and the lane out from each entrance
	 *  to 1.25 diameters from the middle, past where a ship is told to stand clear. P in station space, in diameters. */
	inline bool InHarbour(const FVector& P)
	{
		// (Both a little generous: BuildCrown has the sections.)
		const double R=P.Size2D();
		if (R<.4625 && P.Z<.545-FMath::Max(0.,R-.208)*.435 && P.Z>FMath::Min(.41,.32+FMath::Max(0.,R-.1)*.37)) { return true; }
		if (FMath::Abs(P.Z-Mid)>.09) { return false; }
		for (int32 I=0; I<Ports; ++I)
		{
			const FVector Q=Bearing(I).UnrotateVector(P);
			if (Q.X>.15 && Q.X<1.25 && FMath::Abs(Q.Y)<.15) { return true; }
		}
		return false;
	}
	/** A ship lying off an entrance, in the lane but not yet let in: nothing sets out from the bays while she is there. Q in the
	 *  entrance's frame. */
	inline bool LiesOff(const FVector& Q) { return Q.X>.84 && Q.X<1.2 && FMath::Abs(Q.Y)<.112 && FMath::Abs(Q.Z-Mid)<.065; }

	void BuildCrown(UDynamicMesh* Hull, UDynamicMesh* Lights, UDynamicMesh* Warm, float Diameter, int32 Seed=0);
	void BuildLeaf(UDynamicMesh* Hull, float Diameter);
}
