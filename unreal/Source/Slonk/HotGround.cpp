#include "HotGround.h"
#include "LandLiquids.h"
#include "PlanetTerrain.h"
#include "WorldGenome.h"

namespace
{
	uint32 Mix(uint32 A, uint32 B) { uint32 H = A ^ (B + 0x9e3779b9u + (A << 6) + (A >> 2)); H = (H ^ (H >> 13)) * 0x5bd1e995u; return H ^ (H >> 15); }
	double Unit(uint32 H) { return (H & 0xffffffu) / 16777216.0; }
	/** The basins' lattice: about one site in each square this wide, cm. */
	constexpr double SiteCm = 6.0e5;
	/** Two ways along the ground at a place. */
	void Tangents(const FVector& Up, FVector& E, FVector& N)
	{
		E = FVector::CrossProduct(FMath::Abs(Up.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Up).GetSafeNormal();
		N = FVector::CrossProduct(Up, E);
	}
	/** How steep the ground is over a distance about a place, rise over run, by its structure. */
	double TiltOver(const FPlanetTerrainParams& P, const FVector& Dir, double AcrossCm)
	{
		FVector E, N;
		Tangents(Dir, E, N);
		auto H = [&](const FVector& T) { return SlonkTerrain::SampleStructure(P, (Dir + T * (AcrossCm / P.RadiusCm)).GetSafeNormal(), 2.0e3).HeightCm; };
		return FMath::Sqrt(FMath::Square(H(E) - H(-E)) + FMath::Square(H(N) - H(-N))) / (2.0 * AcrossCm);
	}
}

bool SlonkHot::HasSprings(const FPlanetTerrainParams& P)
{
	return P.bRained && !P.bAirless && !P.bLava && !P.bBareSphere && P.Solvent == (uint8)ESolvent::Water && P.Crust != (uint8)ECrust::Icy;
}

void SlonkHot::BasinsAround(const FPlanetTerrainParams& P, const FVector& Dir, double ReachCm, TArray<FHotBasin>& Out)
{
	Out.Reset();
	if (!HasSprings(P)) { return; }
	const double Quarter = 0.5 * UE_DOUBLE_PI * P.RadiusCm;
	const int32 G = FMath::Max(1, FMath::RoundToInt32(Quarter / SiteCm));
	// (A step on a face's grid is as little as 0.7 of one at its middle.)
	const double Span = FMath::Min(2.0 * ReachCm / Quarter / 0.67 + 2.0 / G, 2.0);
	for (int32 F = 0; F < 6; ++F)
	{
		const FVector Mid = SlonkTerrain::CubeDir(F, 0.0, 0.0), Au = SlonkTerrain::CubeDir(F, 1.0, 0.0) * UE_DOUBLE_SQRT_2 - Mid, Av = SlonkTerrain::CubeDir(F, 0.0, 1.0) * UE_DOUBLE_SQRT_2 - Mid;
		const double Out1 = FVector::DotProduct(Dir, Mid);
		if (Out1 < 0.2) { continue; }
		const double U = FMath::Atan(FVector::DotProduct(Dir, Au) / Out1) * 4.0 / UE_DOUBLE_PI, V = FMath::Atan(FVector::DotProduct(Dir, Av) / Out1) * 4.0 / UE_DOUBLE_PI;
		const int32 I0 = FMath::Max(0, FMath::FloorToInt32((U - Span + 1.0) * 0.5 * G)), I1 = FMath::Min(G - 1, FMath::FloorToInt32((U + Span + 1.0) * 0.5 * G));
		const int32 J0 = FMath::Max(0, FMath::FloorToInt32((V - Span + 1.0) * 0.5 * G)), J1 = FMath::Min(G - 1, FMath::FloorToInt32((V + Span + 1.0) * 0.5 * G));
		for (int32 J = J0; J <= J1; ++J)
		{
			for (int32 I = I0; I <= I1; ++I)
			{
				const uint32 H = Mix(Mix(Mix((uint32)F * 7919u + 0x4807u, (uint32)I), (uint32)J), GetTypeHash(P.Seed));
				const double Ui = -1.0 + 2.0 * (I + 0.2 + 0.6 * Unit(Mix(H, 1u))) / G, Vj = -1.0 + 2.0 * (J + 0.2 + 0.6 * Unit(Mix(H, 2u))) / G;
				const FVector D = SlonkTerrain::CubeDir(F, Ui, Vj);
				if (FVector::Dist(D, Dir) * P.RadiusCm > ReachCm + 1.5e5) { continue; }
				const double Heat = FLandLiquids::HeatAt(P, D);
				if (Unit(Mix(H, 3u)) >= 0.8 * FMath::SmoothStep(0.05, 0.6, Heat)) { continue; }
				// The lowest dry, level ground of a few places about the site: where the water gathers.
				FVector E, N;
				Tangents(D, E, N);
				double Best = TNumericLimits<double>::Max();
				FPlanetTerrainSample At;
				FVector Where = D;
				for (int32 K = 0; K < 9; ++K)
				{
					const double A = K * 2.399963, R = K == 0 ? 0.0 : 1.4e5 * FMath::Sqrt(K / 8.0);
					const FVector Dk = (D + (E * FMath::Cos(A) + N * FMath::Sin(A)) * (R / P.RadiusCm)).GetSafeNormal();
					const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, Dk, 2.0e4);
					if (S.bWater || S.HeightCm < 300.0 || S.Canyon > 0.3f || S.Salt > 0.2f || S.HeightCm >= Best) { continue; }
					Best = S.HeightCm; At = S; Where = Dk;
				}
				if (Best == TNumericLimits<double>::Max() || TiltOver(P, Where, 1.5e4) > 0.16) { continue; }
				if (FVector::Dist(Where, Dir) * P.RadiusCm > ReachCm) { continue; }
				FHotBasin& B = Out.AddDefaulted_GetRef();
				B.Dir = Where; B.GroundCm = Best; B.Heat = (float)Heat; B.Seed = H;
				B.RadiusCm = 1.8e4 + 5.2e4 * FMath::Square(Unit(Mix(H, 4u))) * (0.4 + 0.6 * Heat);
				// Water where the ground is wet and low; steam and acid on the dry and the high.
				B.Acid = (float)FMath::Clamp(0.75 - 0.9 * At.Wet + 0.35 * FMath::SmoothStep(5.0e4, 2.5e5, Best) + 0.7 * (Unit(Mix(H, 5u)) - 0.5), 0.0, 1.0);
			}
		}
	}
	Out.Sort([&Dir](const FHotBasin& A, const FHotBasin& B) { return FVector::DistSquared(A.Dir, Dir) < FVector::DistSquared(B.Dir, Dir); });
}

void SlonkHot::VentsOf(const FPlanetTerrainParams& P, const FHotBasin& B, TArray<FHotVent>& Out)
{
	Out.Reset();
	FVector E, N;
	Tangents(B.Dir, E, N);
	const int32 Tries = 14 + (int32)(50.0 * (B.RadiusCm / 7.0e4) * (0.5 + 0.5 * B.Heat)) + (int32)(12.0 * Unit(Mix(B.Seed, 6u)));
	struct FTry { double R; uint32 H; };
	TArray<FTry> All;
	for (int32 K = 0; K < Tries; ++K)
	{
		// Most are a stride or a few across, one in some dozens tens of metres.
		const uint32 H = Mix(B.Seed, 0x100u + (uint32)K);
		All.Add({ FMath::Min(120.0 * FMath::Exp(3.6 * FMath::Pow(Unit(Mix(H, 1u)), 2.2)), 4500.0), H });
	}
	All.Sort([](const FTry& X, const FTry& Y) { return X.R != Y.R ? X.R > Y.R : X.H < Y.H; });
	for (const FTry& T : All)
	{
		// Thickest in the middle of the basin.
		const double A = UE_DOUBLE_TWO_PI * Unit(Mix(T.H, 2u)), Off = B.RadiusCm * FMath::Pow(Unit(Mix(T.H, 3u)), 0.75);
		const FVector D = (B.Dir + (E * FMath::Cos(A) + N * FMath::Sin(A)) * (Off / P.RadiusCm)).GetSafeNormal();
		const double Roll = Unit(Mix(T.H, 4u));
		const float Acid = (float)FMath::Clamp(B.Acid + 0.4 * (Unit(Mix(T.H, 5u)) - 0.5), 0.0, 1.0);
		EVent Kind = Roll < 0.14 ? EVent::Geyser : Roll < 0.3 ? EVent::Steam : EVent::Pool;
		if (Acid > 0.55f) { Kind = Roll < 0.45 ? EVent::Steam : Roll < 0.8 ? EVent::Mud : EVent::Pool; }
		double R = T.R;
		if (Kind == EVent::Geyser) { R = FMath::Clamp(R, 100.0, 700.0); }
		else if (Kind == EVent::Steam) { R = FMath::Clamp(0.4 * R, 30.0, 200.0); }
		else if (Kind == EVent::Mud) { R = FMath::Clamp(0.7 * R, 80.0, 900.0); }
		// Clear of the others, their aprons just meeting.
		bool bFree = true;
		for (const FHotVent& O : Out) { bFree &= FVector::Dist(O.Dir, D) * P.RadiusCm > 1.25 * (O.RadiusCm + R) + 300.0; }
		if (!bFree) { continue; }
		SlonkTerrain::FHillside Hill;
		const FPlanetTerrainSample S = SlonkTerrain::Sample(P, D, 100.0, Hill);
		if (S.bWater || S.HeightCm < 100.0 || FMath::Abs(S.RiverS) < 2.5f) { continue; }
		// (Water stands level: a pool a metre and a half out of true across is no pool; a vent opens anywhere but on a cliff.)
		const double Tilt = Hill.Slope.Size();
		if (Kind == EVent::Steam ? Tilt > 0.6 : (Tilt > 0.12 || 2.0 * R * Tilt > 150.0)) { continue; }
		FHotVent& V = Out.AddDefaulted_GetRef();
		V.Kind = Kind; V.Dir = D; V.GroundCm = S.HeightCm; V.RadiusCm = R; V.Acid = Acid; V.Seed = T.H;
		V.Heat = (float)FMath::Clamp(0.35 + 0.5 * B.Heat + 0.5 * (Unit(Mix(T.H, 6u)) - 0.4), 0.05, 1.0);
		if (Kind == EVent::Geyser)
		{
			// The low ones play every few minutes, the highest about once an hour.
			const double Big = FMath::Square(Unit(Mix(T.H, 7u)));
			V.HeightCm = 250.0 + 5200.0 * Big;
			V.PeriodS = (150.0 + 3300.0 * Big) * (0.7 + 0.6 * Unit(Mix(T.H, 8u)));
			V.EruptS = 25.0 + 170.0 * FMath::Sqrt(Big) * (0.6 + 0.8 * Unit(Mix(T.H, 9u)));
		}
	}
}

bool SlonkHot::Nearest(const FPlanetTerrainParams& P, const FVector& From, EVent Kind, FHotBasin& OutBasin, FHotVent& OutVent)
{
	TArray<FHotBasin> Basins;
	TArray<FHotVent> Vents;
	for (const double ReachCm : { 4.0e6, 2.0e7, 8.0e7, 2.5e8 })
	{
		BasinsAround(P, From, FMath::Min(ReachCm, 1.2 * P.RadiusCm), Basins);
		for (int32 b = 0; b < FMath::Min(Basins.Num(), 40); ++b)
		{
			VentsOf(P, Basins[b], Vents);
			const FHotVent* Best = nullptr;
			for (const FHotVent& V : Vents)
			{
				if (V.Kind == Kind && (!Best || (Kind == EVent::Geyser ? V.HeightCm > Best->HeightCm : V.RadiusCm > Best->RadiusCm))) { Best = &V; }
			}
			if (Best) { OutBasin = Basins[b]; OutVent = *Best; return true; }
		}
	}
	return false;
}

double SlonkHot::PlaysAt(const FHotVent& V, double TimeS)
{
	if (V.Kind != EVent::Geyser || V.PeriodS <= 0.0) { return 0.0; }
	const double Turn = TimeS / V.PeriodS + Unit(Mix(V.Seed, 10u));
	const double Since = (Turn - FMath::FloorToDouble(Turn)) * V.PeriodS;
	if (Since >= V.EruptS) { return 0.0; }
	return FMath::SmoothStep(0.0, 6.0, Since) * FMath::Pow(1.0 - Since / V.EruptS, 0.6);
}

const TCHAR* SlonkHot::KindName(EVent Kind)
{
	switch (Kind) { case EVent::Pool: return TEXT("hot spring"); case EVent::Geyser: return TEXT("geyser"); case EVent::Steam: return TEXT("steam vent"); case EVent::Mud: return TEXT("mud pot"); default: return TEXT("vent"); }
}
