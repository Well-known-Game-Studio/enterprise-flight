#pragma once

#include "CoreMinimal.h"

class UDynamicMesh;

// Station coordinates normalized by diameter. X points out through each entrance.
namespace SlonkDock
{
	constexpr int32 Ports = 3;
	constexpr double Deck = .429, Roof = .471, Mid = (Deck + Roof) / 2;
	constexpr double LeafX = .393, HalfWidth = .041, Travel = .045;
	constexpr double BerthX = .251;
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
	void BuildCrown(UDynamicMesh* Hull, UDynamicMesh* Lights, UDynamicMesh* Warm, float Diameter, int32 Seed=0);
	void BuildLeaf(UDynamicMesh* Hull, float Diameter);
}
