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

	// A central difference on an oblique cliff samples alternating steps
	// across its face. Average the gradient across three parallel rows
	// using the existing one-cell border. All four diagonal samples are
	// shared at tile edges, and the stencil reproduces a plane exactly.
	inline FVector CliffNormal(const FVector* P, int32 Row, const FVector& Up, double Exposure)
	{
		FVector Du = P[1] - P[-1];
		FVector Dv = P[Row] - P[-Row];
		if (Exposure > 0.)
		{
			const FVector A = P[Row + 1] - P[-Row - 1];
			const FVector B = P[Row - 1] - P[-Row + 1];
			Du += (A - B - Du * 2.) * (0.25 * Exposure);
			Dv += (A + B - Dv * 2.) * (0.25 * Exposure);
		}
		FVector N = FVector::CrossProduct(Du, Dv).GetSafeNormal();
		if (FVector::DotProduct(N, Up) < 0.) { N = -N; }
		return N.IsNearlyZero() ? Up : N;
	}

	// Use the same stencil for drawing, road exclusion and vegetation.
	inline FVector VertexNormal(const FVector* P, int32 Row, const FVector& Up, const FPlanetTerrainSample& S)
	{
		return S.bWater ? Up : CliffNormal(P, Row, Up, FMath::SmoothStep(0.04, 0.54, (double)S.Wall));
	}

	// A partially weathered rim exposes a narrower band behind the lip.
	// Its full strength must meet the outer face even on transitional worlds.
	inline double CapExposure(double Rim, double Layered)
	{
		if (Layered <= 0.) { return Rim > 0. ? 1. : 0.; }
		return FMath::SmoothStep(-0.38 * Layered, 0., Rim);
	}

	// In the axes of a single outcrop, cut two oblique joint planes through
	// the outer arc. A third fracture opens into a cleft on only one end.
	// All terms are nonnegative so the rock stays inside the original apron.
	inline double MesaRetreat(const FVector& Local, double Radius, double Weakness)
	{
		if (Radius <= 0.) { return 0.; }
		const FVector Q = Local / Radius;
		const double Plane = FMath::Max(0.87 * Q.Y + 0.46 * Q.Z - 0.48,
			-0.78 * Q.Z - 0.54 * Q.X - 0.57);
		// Round the arris over a narrow strip, with a linear face beyond it.
		const double Cut = FMath::Clamp(Plane, 0., 0.16);
		const double Shoulder = Cut * Cut / 0.32 + FMath::Max(0., Plane - 0.16);
		const double Joint = Q.X + 0.37 * Q.Z + 0.14 * Q.Y + 0.31 - 0.59 * Weakness;
		const double Mouth = FMath::SmoothStep(-0.26, 0.78, -Q.Y + 0.35 * Q.Z);
		const double Slot = Mouth * (1. - FMath::SmoothStep(0.015, 0.33, FMath::Abs(Joint)));
		return Radius * ((0.38 + 0.47 * Weakness) * Shoulder + (0.16 + 0.31 * Weakness) * Slot);
	}

	// Clip the curved outline along two differently spaced joint sets.
	// Work in the island's own axes. The cuts only remove material, and
	// taper away at the old foot so a cell cannot grow beyond its bounds.
	inline double MesaFacet(const FVector& Local, double Radius, double Distance, double Foot, double Wear)
	{
		if (Radius <= 0. || Distance >= Foot) { return 0.; }
		const double Across = FMath::Abs(0.87 * Local.X + 0.48 * Local.Y - 0.12 * Local.Z);
		const double Along = FMath::Abs(0.36 * Local.X - 0.88 * Local.Y + 0.30 * Local.Z);
		const double End = FMath::Abs(0.27 * Local.X - 0.15 * Local.Y - 0.95 * Local.Z);
		const double Plane = FMath::Max3(Across - Radius * (0.76 - 0.17 * Wear),
			Along - Radius * (0.57 + 0.19 * Wear), End - Radius * 0.71);
		const double Cut = FMath::Max(0., Plane - FMath::Max(0., Distance - Radius) * 0.81);
		const double Shoulder = 1. - FMath::SmoothStep(Radius, Foot, Distance);
		return 0.67 * Shoulder * Cut * FMath::SmoothStep(0., Radius * 0.09, Cut);
	}

	// Two intersecting faults run through the cap and open at opposite
	// ends of the same island. Use absolute distance to each joint plane,
	// so the slots stay aligned down the face. Their debris buries the base.
	inline double MesaCleft(const FVector& Local, double Radius, double Distance, double Foot, double Seed)
	{
		if (Radius <= 0. || Distance >= Foot) { return 0.; }
		const FVector Q = Local / Radius;
		const double First = Q.Y - 0.24 * Q.X + 0.43 * Q.Z - (Seed - 0.5) * 0.81;
		const double Second = Q.Z + 0.57 * Q.X + 0.21 * Q.Y + 0.42 - 0.36 * Seed;
		const double A = (1. - FMath::SmoothStep(0.026, 0.21, FMath::Abs(First)))
			* FMath::SmoothStep(-0.20, 0.70, Q.X + 0.45 * Q.Z);
		const double B = (1. - FMath::SmoothStep(0.018, 0.15, FMath::Abs(Second)))
			* FMath::SmoothStep(0.08, 0.77, -Q.X - 0.27 * Q.Y);
		const double Exposed = 1. - FMath::SmoothStep(Radius, Foot, Distance);
		return Radius * Exposed * FMath::Max(0.36 * A, 0.25 * B);
	}

	// The intersection of a cell with the surface need not pass through
	// the cell centre. Measure the joints from the centre of that slice.
	// Carry the same cut all the way to the lip instead of letting the far
	// end of a tilted plane carve a closed depression in the cap.
	inline double CrownCut(const FVector& Tangent, double Radius, double Distance, double Foot, double Seed)
	{
		const double Run = Tangent.Size();
		if (Radius <= 0. || Run <= 0.24 * Radius || Distance >= Foot) { return 0.; }
		const FVector Edge = Tangent * (Radius / Run);
		return MesaCleft(Edge, Radius, Distance, Foot, Seed) * FMath::SmoothStep(0.24 * Radius, 0.91 * Radius, Run);
	}

	// Flat faces meet on oblique planes. Keep a small radial component at
	// the corners and return to the original footprint under the talus.
	inline double BlockDistance(const FVector& Local, double Radius, double Distance, double Foot, double Wear)
	{
		if (Radius <= 0. || Distance >= Foot) { return Distance; }
		const double A = FMath::Abs(Local.X + 0.23 * Local.Y - 0.09 * Local.Z);
		const double B = FMath::Abs(Local.Y - 0.16 * Local.X + 0.28 * Local.Z);
		const double C = FMath::Abs(Local.Z - 0.24 * Local.Y + 0.12 * Local.X);
		const double Planes = FMath::Max3(A * (1.04 + 0.12 * Wear), B * 1.14, C * (1.14 - 0.09 * Wear));
		const double Shape = FMath::Max(0.86 * Local.Size(), Planes);
		return FMath::Lerp(Distance, Shape, 0.86 * (1. - FMath::SmoothStep(Radius, Foot, Distance)));
	}

	// A weak bed fails from one exposed end of the cap. Vary the strike,
	// remaining thickness and length of the lower shoulder independently.
	// Slice is measured from the planet's intersection with this cell.
	inline double CapLoss(const FVector& Slice, double Radius, uint32 Cell)
	{
		if (Radius <= 0.) { return 0.; }
		const double Strike = ((Cell >> 18) & 31) * (UE_DOUBLE_TWO_PI / 32.);
		const double Reach = ((Cell >> 23) & 15) / 15.;
		const double Depth = (Cell >> 27) / 31.;
		const double Along = (Slice.X * FMath::Cos(Strike) + Slice.Y * FMath::Sin(Strike)
			+ Slice.Z * (Reach - 0.5)) / Radius;
		const double Break = FMath::SmoothStep(-0.57 + 0.76 * Reach, 0.19 + 0.73 * Reach, Along);
		return Depth * (0.11 + 0.39 * Break);
	}

	// Projecting ribs and two unequally resistant beds at a tributary
	// mouth. Even the deepest recess must join the original floor and rim.
	inline double TributaryExposure(double CosAngle, double Rib, double Strength)
	{
		const double Base = 1. - FMath::SmoothStep(0.45, 0.85, CosAngle);
		if (Strength <= 0. || CosAngle <= 0.21 || CosAngle >= 0.99) { return Base; }
		const double Shift = FMath::Clamp(0.44 * Rib, -0.20, 0.14);
		const double Cut = 1. - FMath::SmoothStep(0.41 + Shift, 0.85 + Shift, CosAngle);
		const double Contact = 0.46 + 0.32 * Shift;
		const double Bench = Contact * FMath::SmoothStep(0., Contact, Cut)
			+ (1. - Contact) * FMath::SmoothStep(Contact, 1., Cut);
		return FMath::Lerp(Base, FMath::Lerp(Cut, Bench, 0.53), Strength);
	}

	// A resistant bed joins neighbouring towers at their feet. Broad
	// rises break into benches and pinch out at cross-cutting washes.
	inline double ValleyBench(double Strike, double Cross, double Wear)
	{
		const double Ridge = 1. - FMath::SmoothStep(0.06, 0.41, FMath::Abs(Strike));
		const double Spur = FMath::SmoothStep(0.025, 0.23, FMath::Abs(Cross));
		const double Lift = Ridge * Spur * FMath::SmoothStep(-0.29, 0.32, Wear);
		return 0.42 * Lift + 0.32 * FMath::SmoothStep(0.18, 0.37, Lift)
			+ 0.26 * FMath::SmoothStep(0.63, 0.77, Lift);
	}

	// BuildCliffTown searches a strip along the wall, up to 300 m either
	// side. Allow for jitter along the wall, the largest scaled half-width,
	// projecting foundations and an outcrop's footprint. Round the corners.
	inline double CliffClearanceCm(double Along, double Across, double HalfLength)
	{
		const double X = FMath::Max(0., FMath::Abs(Along) - HalfLength);
		const double Y = FMath::Max(0., FMath::Abs(Across) - 30000.);
		return FMath::Max(0., FMath::Sqrt(X * X + Y * Y) - 5200.);
	}

	// Keep buildings clear. Gravel returns close to the boundary while
	// large blocks collect farther out, over a broken front up to 180 m wide.
	inline double RubbleReturn(double ClearCm, double Band, bool bLarge, bool bFine)
	{
		const double Reach = bLarge ? 18000. : (bFine ? 6200. : 11200.);
		return FMath::SmoothStep(0., Reach * (1. - 0.39 * Band), ClearCm);
	}

	// The edge recedes into the old cap and the talus spreads into its existing
	// footprint. Match slopes at the crown, the apron and the plain, even when
	// the same wall runs from resistant rock into softer beds.
	inline double CliffProfile(double Distance, double Crest, double Toe, double Foot, double Fill, double& Side)
	{
		if (Distance <= Crest) { Side = 0.; return 1.; }
		if (Distance >= Foot) { Side = 0.; return 0.; }
		if (Distance >= Toe)
		{
			Side = (Foot - Distance) / (Foot - Toe);
			return Fill * Side * Side;
		}
		const double T = (Distance - Crest) / (Toe - Crest);
		Side = FMath::SmoothStep(0., 0.32, T);
		// Cubic Hermite interpolation with the quadratic apron's derivative at the toe.
		const double Tangent = -2. * Fill * (Toe - Crest) / (Foot - Toe);
		return 1. - (1. - Fill) * T * T * (3. - 2. * T) + Tangent * T * T * (T - 1.);
	}

	inline double MesaFlank(double Distance, double Radius, double Wear, double& Side)
	{
		const double Crest = Radius - FMath::Min(Radius * 0.42, 0.012 + 0.055 * Wear);
		const double Foot = Radius + 0.115 + 0.45 * Radius;
		const double Toe = Radius + 0.047 + 0.008 * Wear;
		const double Fill = 0.39 + 0.10 * Wear;
		return CliffProfile(Distance, Crest, Toe, Foot, Fill, Side);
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
