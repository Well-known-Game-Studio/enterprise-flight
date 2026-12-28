// Slonk - the plumes of an icy moon with a sea under its ice, as an Enceladus has: four great cracks lie side by side about
// one of its poles, held open and warm by the tides of what it goes round, and out of them jets of vapour and ice grains
// stand up over the moon, some as high as a good part of its radius, and fall back as snow. The ground there is young, its
// craters gone under it. The cracks are cut into the land (SlonkTerrain); where the jets stand along them, how high and how
// strong, is worked out here from the world alone, and UPlanetPlumesComponent draws them.
#pragma once

#include "CoreMinimal.h"

struct FPlanetTerrainParams;

/** Where a moon's cracks lie. */
struct FIceCracks
{
	static constexpr int32 Num = 4;
	/** Their middle, about one pole (planet-local), and the ways along them and across. */
	FVector Pole = -FVector::ZAxisVector, Along = FVector::XAxisVector, Across = FVector::YAxisVector;
	/** How long each is, how far one lies from the next, how wide each is from its middle to its ridges' foot, and how deep, cm. */
	double LengthCm = 0.0, SpacingCm = 0.0, WidthCm = 0.0, DepthCm = 0.0;
	/** The cosine of the angle from the pole past which there is nothing of them. */
	double CosReach = 2.0;
};

/** One jet. */
struct FIceJet
{
	/** Its vent (a unit direction, planet-local) and the way it stands, a little off upright. */
	FVector Dir = FVector::ZAxisVector, Axis = FVector::ZAxisVector;
	/** How high its fastest grains rise, cm; how wide it opens, rise over run; how strong it is, 0..1. */
	double HeightCm = 0.0;
	double Spread = 0.1;
	float Strength = 0.f;
	uint32 Seed = 0;
	/** Which crack it stands on. */
	int32 Crack = 0;
};

namespace SlonkPlumes
{
	/** A moon's cracks (FPlanetTerrainParams::Plumes over 0). */
	SLONK_API FIceCracks CracksOf(const FPlanetTerrainParams& P);
	/** What they do to the ground at a place: how much higher or lower it is, cm (none narrower than a mesh cell MinCm wide);
	 *  how much of a crack is there, 0..1; and how young the ground is, 0..1, its craters gone. All 0 far from them. */
	struct FCut { double Cm = 0.0; double Crack = 0.0; double Young = 0.0; };
	SLONK_API FCut CutAt(const FPlanetTerrainParams& P, const FVector& Dir, double MinCm);
	/** A place on a crack: so far along it from its middle, -1 to 1 of its half length. */
	SLONK_API FVector OnCrack(const FPlanetTerrainParams& P, const FIceCracks& C, int32 Crack, double T);
	/** The jets, given the pull at the ground, cm/s2: the strongest first. */
	SLONK_API void JetsOf(const FPlanetTerrainParams& P, double GravityCmS2, TArray<FIceJet>& Out);
	/** How strong a moon's plumes are now, 0..1 of what they are at the most, by the world's clock, s: they come and go as it goes
	 *  round what pulls on it, never quite away. */
	SLONK_API double BreathAt(double TimeS, double PeriodS);
}
