// Surface material and transport history shared by the terrain and its scatter.
#pragma once

#include "LandModel.h"

namespace SlonkSurface
{
	// XYZ of the terrain material's GroundRegime. Airless alone is ambiguous
	// (it also describes exposed, layered ground on Mars).
	inline FLinearColor Regime(const FPlanetTerrainParams& P)
	{
		const ECrust Crust = (ECrust)P.Crust;
		const float Flow = Crust == ECrust::Volcanic || P.bLava ? 1.f : FMath::SmoothStep(0.3f, 0.9f, P.Volcanic);
		const float Frost = Crust == ECrust::Icy ? 1.f : 0.f;
		const float Impact = Crust == ECrust::Lunar ? 1.f : (!P.bRained ? P.Craters * (1.f - P.Strata) : 0.f);
		return FLinearColor(Impact * (1.f - Flow) * (1.f - Frost), Flow, Frost, 1.f);
	}

	// A bed starts and ends at exactly the shared contacts. Soft beds
	// weather back to an incline, resistant beds keep a steeper lip.
	inline double BeddedRise(double Fraction, double Resistance, double Break)
	{
		const double T = FMath::Clamp(Fraction, 0., 1.);
		const double Toe = 0.16 + 0.49 * Resistance;
		const double Stand = FMath::SmoothStep(Toe, 1., T);
		return FMath::Lerp(T, Stand, Resistance * (0.92 - 0.74 * Break));
	}

	// Negative values share the ground material's Layer channel with non-negative stratum indices.
	enum class EFinish : int8 { Plain = -1, Impact = -2, Lava = -3, Ice = -4, Washed = -5, Bedded = -6 };

	struct FSite
	{
		ERock Rock = ERock::Granite;
		double Abrasion = 0., Dissolved = 0., Exposure = 0., Deposit = 0.;
		double Impact = 0., Flow = 0., Bedding = 0., Stable = 1.;
		bool bIce = false;
		EFinish Finish() const
		{
			if (bIce) { return EFinish::Ice; }
			if (Abrasion > 0.36) { return EFinish::Washed; }
			if (Flow > 0.45) { return EFinish::Lava; }
			if (Impact > 0.45) { return EFinish::Impact; }
			return Bedding > 0.36 ? EFinish::Bedded : EFinish::Plain;
		}
	};

	inline FSite Site(const FPlanetTerrainParams& P, const FVector& Dir, const FPlanetTerrainSample& S)
	{
		FSite G;
		const FLandModel* Land = P.Land && P.Land->IsValid() ? P.Land.Get() : nullptr;
		G.Rock = Land ? Land->RockAt(Dir) : SlonkLand::RockAt(P, Dir, S);
		const FRockTraits& T = SlonkLand::Traits(G.Rock);
		const FLinearColor World = Regime(P);
		G.bIce = G.Rock == ERock::Ice;
		const double Grade = FMath::Tan(FMath::DegreesToRadians((double)T.ReposeDeg));
		G.Stable = 1. - FMath::SmoothStep(0.72 * Grade, 1.32 * Grade, (double)S.Slope);
		const double Delta = Land ? Land->DeltaAt(Dir) : 0.;
		G.Exposure = FMath::SmoothStep(50., 1800., -Delta);
		G.Deposit = FMath::SmoothStep(30., 950., Delta) * G.Stable;
		const double Wear = P.bRained ? SlonkLand::SolventStrength(P, G.Rock) : 0.;
		const double Channel = FMath::Max3((double)S.River, (double)S.Bank, (double)S.Wet * S.Canyon);
		const double Transport = FMath::Max((double)P.Cobbles, Channel + 0.48 * G.Deposit * S.Wet);
		G.Abrasion = FMath::Clamp(Wear * Transport * G.Stable * (1.25 - 0.36 * T.Hardness), 0., 1.);
		G.Dissolved = FMath::Clamp(Wear * T.Solubility * FMath::Max((double)S.Wet, Channel), 0., 1.);
		G.Flow = World.G;
		G.Impact = FMath::Max((double)World.R, P.bRained ? 0. : (double)S.Crater * (1. - G.Flow));
		const bool bSedimentary = G.Rock == ERock::Shale || G.Rock == ERock::Sandstone || G.Rock == ERock::Limestone;
		G.Bedding = (bSedimentary ? 1. : 0.18) * P.Strata * (1. - G.Flow) * (1. - G.Impact) * (1. - World.B);
		return G;
	}
}
