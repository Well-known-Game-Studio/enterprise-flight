#include "IcePlumes.h"
#include "PlanetTerrain.h"

namespace
{
	uint32 PlumeMix(uint32 A, uint32 B) { uint32 H = A ^ (B + 0x9e3779b9u + (A << 6) + (A >> 2)); H = (H ^ (H >> 13)) * 0x5bd1e995u; return H ^ (H >> 15); }
	double PlumeUnit(uint32 H) { return (H & 0xffffffu) / 16777216.0; }
	double Ease(double A, double B, double X) { const double T = FMath::Clamp((X - A) / (B - A), 0.0, 1.0); return T * T * (3.0 - 2.0 * T); }
	/** How far across a crack's line wanders off its straight, cm, at a place along it: the same from the land and from the jets. */
	double WanderCm(const FPlanetTerrainParams& P, const FIceCracks& C, int32 Crack, double AlongCm)
	{
		const FVector Q(AlongCm / (0.3 * C.LengthCm) + P.Seed.X * 3.7, Crack * 5.3 + P.Seed.Y, P.Seed.Z * 1.9);
		return 0.34 * C.SpacingCm * SlonkTerrain::Fbm(Q, 4, 2.3, 0.45);
	}
	/** A crack's half length, cm: no two the same. */
	double HalfCm(const FPlanetTerrainParams& P, const FIceCracks& C, int32 Crack) { return 0.5 * C.LengthCm * (0.78 + 0.22 * PlumeUnit(PlumeMix(GetTypeHash(P.Seed), 40u + (uint32)Crack))); }
}

FIceCracks SlonkPlumes::CracksOf(const FPlanetTerrainParams& P)
{
	FIceCracks C;
	const uint32 H = PlumeMix(GetTypeHash(P.Seed), 0x1ceu);
	// Near one pole, a few degrees off it.
	const double Sign = PlumeUnit(PlumeMix(H, 1u)) < 0.75 ? -1.0 : 1.0, Off = 0.12 * PlumeUnit(PlumeMix(H, 2u)), Turn = UE_DOUBLE_TWO_PI * PlumeUnit(PlumeMix(H, 3u));
	C.Pole = FVector(FMath::Sin(Off) * FMath::Cos(Turn), FMath::Sin(Off) * FMath::Sin(Turn), Sign * FMath::Cos(Off));
	const FVector E = FVector::CrossProduct(FVector::YAxisVector, C.Pole).GetSafeNormal(), N = FVector::CrossProduct(C.Pole, E);
	const double A = UE_DOUBLE_TWO_PI * PlumeUnit(PlumeMix(H, 4u));
	C.Along = E * FMath::Cos(A) + N * FMath::Sin(A);
	C.Across = FVector::CrossProduct(C.Pole, C.Along);
	// (An Enceladus's are 130 km long and 35 apart on a moon of 252 km's radius, 2 km wide and half a km deep between ridges of
	// 100 m; a bigger moon's are longer, though not in proportion.)
	C.LengthCm = FMath::Min(0.52 * P.RadiusCm, 1.3e7 + 0.12 * P.RadiusCm);
	C.SpacingCm = 0.27 * C.LengthCm;
	C.WidthCm = FMath::Clamp(0.008 * C.LengthCm, 6.0e4, 3.0e5);
	C.DepthCm = FMath::Clamp(0.42 * C.WidthCm, 2.0e4, 9.0e4);
	C.CosReach = FMath::Cos(FMath::Min(0.95 * C.LengthCm / P.RadiusCm, 1.2));
	return C;
}

SlonkPlumes::FCut SlonkPlumes::CutAt(const FPlanetTerrainParams& P, const FVector& Dir, double MinCm)
{
	FCut Out;
	if (P.Plumes <= 0.f) { return Out; }
	const FIceCracks C = CracksOf(P);
	const double Cz = FVector::DotProduct(Dir, C.Pole);
	if (Cz <= C.CosReach) { return Out; }
	const double X = FVector::DotProduct(Dir, C.Along) / Cz * P.RadiusCm, Y = FVector::DotProduct(Dir, C.Across) / Cz * P.RadiusCm;
	const double Far = FMath::Sqrt(FMath::Square(X / (0.62 * C.LengthCm)) + FMath::Square(Y / (0.58 * C.LengthCm)));
	Out.Young = 1.0 - Ease(0.9, 1.25, Far + 0.18 * SlonkTerrain::Fbm(Dir * (P.RadiusCm / (0.25 * C.LengthCm)) + P.Seed * 2.9, 3, 2.0, 0.5));
	if (Out.Young <= 0.0) { return Out; }
	for (int32 k = 0; k < FIceCracks::Num; ++k)
	{
		const double Half = HalfCm(P, C, k);
		if (FMath::Abs(X) > 1.1 * Half) { continue; }
		const double D = FMath::Abs(Y - (k - 1.5) * C.SpacingCm - WanderCm(P, C, k, X)), Ends = 1.0 - Ease(0.72, 1.05, FMath::Abs(X) / Half);
		const double T = D / C.WidthCm;
		if (Ends <= 0.0 || T > 2.6) { continue; }
		Out.Crack = FMath::Max(Out.Crack, (1.0 - Ease(0.7, 1.5, T)) * Ends);
		// (Coming in as the mesh grows fine enough to have them.)
		const double Deep = 1.0 - Ease(0.2, 1.6, MinCm / C.WidthCm);
		if (Deep <= 0.0) { continue; }
		// A trough with steep sides, between two ridges that fall away outside.
		const double Trough = 1.0 - Ease(0.12, 0.95, T), Ridge = Ease(0.7, 1.15, T) * (1.0 - Ease(1.15, 2.6, T));
		Out.Cm += Deep * Ends * (0.24 * Ridge - Trough) * C.DepthCm;
	}
	// The plains between are buckled into low ridges, more along the cracks than across them, that bend and run into each other.
	const double Fold = 1.1 * C.WidthCm, Show = 1.0 - Ease(0.08, 0.3, MinCm / Fold);
	if (Show > 0.0)
	{
		const FVector S(X / (5.0 * Fold), Y / (5.0 * Fold), P.Seed.X * 7.1);
		const double Bend = 1.6 * SlonkTerrain::Fbm(S, 2, 2.0, 0.5), Where = Ease(-0.15, 0.3, SlonkTerrain::Fbm(S * 0.7 + FVector(9.1, 3.3, 5.7), 2, 2.0, 0.5));
		const FVector Q(X / (2.6 * Fold) + Bend, Y / Fold + 2.2 * Bend, P.Seed.Y * 5.9);
		const double Ridge = 1.0 - FMath::Abs(2.0 * SlonkTerrain::Fbm(Q, MinCm < 0.1 * Fold ? 3 : 2, 2.1, 0.45));
		Out.Cm += Out.Young * Show * (0.3 + 0.7 * Where) * 0.09 * C.DepthCm * (Ridge - 0.6) * (1.0 - Out.Crack);
	}
	return Out;
}

FVector SlonkPlumes::OnCrack(const FPlanetTerrainParams& P, const FIceCracks& C, int32 Crack, double T)
{
	const double X = T * HalfCm(P, C, Crack), Y = (Crack - 1.5) * C.SpacingCm + WanderCm(P, C, Crack, X);
	return (C.Pole + C.Along * (X / P.RadiusCm) + C.Across * (Y / P.RadiusCm)).GetSafeNormal();
}

void SlonkPlumes::JetsOf(const FPlanetTerrainParams& P, double GravityCmS2, TArray<FIceJet>& Out)
{
	Out.Reset();
	if (P.Plumes <= 0.f) { return; }
	const FIceCracks C = CracksOf(P);
	const uint32 H = PlumeMix(GetTypeHash(P.Seed), 0x1e75u);
	// The grains leave at some hundreds of metres a second, as the vapour drives them, and go as high as the moon's pull lets them:
	// off a small moon most of them would never come down, and are drawn as far as they are thick enough to see.
	const double Speed = 4.2e4 + 2.8e4 * PlumeUnit(PlumeMix(H, 1u));
	const double Top = FMath::Clamp(Speed * Speed / (2.0 * FMath::Max(GravityCmS2, 0.5)), 1.5e6, 0.8 * P.RadiusCm);
	for (int32 k = 0; k < FIceCracks::Num; ++k)
	{
		const int32 Num = 7 + (int32)(6.0 * PlumeUnit(PlumeMix(H, 10u + k)));
		for (int32 i = 0; i < Num; ++i)
		{
			const uint32 Hj = PlumeMix(PlumeMix(H, 100u + k), (uint32)i);
			FIceJet& J = Out.AddDefaulted_GetRef();
			J.Crack = k; J.Seed = Hj;
			J.Dir = OnCrack(P, C, k, FMath::Clamp(-0.85 + 1.7 * (i + 0.15 + 0.7 * PlumeUnit(PlumeMix(Hj, 1u))) / Num, -0.9, 0.9));
			// Most stand nearly upright, some lean to one side of their crack.
			const FVector Up = J.Dir, E = (C.Along - Up * FVector::DotProduct(C.Along, Up)).GetSafeNormal(), N = FVector::CrossProduct(Up, E);
			J.Axis = (Up + E * (0.28 * (PlumeUnit(PlumeMix(Hj, 2u)) - 0.5)) + N * (0.5 * (PlumeUnit(PlumeMix(Hj, 3u)) - 0.5))).GetSafeNormal();
			const double Big = FMath::Pow(PlumeUnit(PlumeMix(Hj, 4u)), 1.6);
			J.Strength = (float)((0.22 + 0.78 * Big) * P.Plumes);
			J.HeightCm = Top * (0.3 + 0.7 * Big);
			J.Spread = 0.07 + 0.1 * PlumeUnit(PlumeMix(Hj, 5u));
		}
	}
	Out.Sort([](const FIceJet& A, const FIceJet& B) { return A.Strength != B.Strength ? A.Strength > B.Strength : A.Seed < B.Seed; });
}

double SlonkPlumes::BreathAt(double TimeS, double PeriodS)
{
	return PeriodS > 0.0 ? 0.7 + 0.3 * FMath::Cos(UE_DOUBLE_TWO_PI * FMath::Frac(TimeS / PeriodS)) : 1.0;
}
