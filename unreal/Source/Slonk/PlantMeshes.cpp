#include "PlantMeshes.h"

#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProcMeshBuild.h"
#include "StrangePlants.h"
#include "UObject/Package.h"

using namespace UE::Geometry;

namespace
{
	/** The meshes made, by their forms' hashes, and each holder's forms (SlonkPlants::HoldForms). */
	TMap<uint32, UStaticMesh*> GPlants;
	TMap<const void*, TSet<uint32>> GHeldForms;

	using SlonkProcMesh::FBuild;
	// Vertex colour alpha: the surface kind the material masks by.
	using SlonkProcMesh::SolidSurface;
	constexpr float LeafCard = 0.4f, NeedleCard = 1.f;
	/** The screen size at which a tree goes to its far crown: the engine's, the diameter over the screen's of the sphere
	 *  round the box the GPU bounds an instance by (UPlanetInstancesComponent's, padded for the wind: about 1.27 of the
	 *  tree's height across), so a 15 m tree about 2 km off, 6-7 pixels tall. slonk.Plants.FarCrownScreenSize overrides
	 *  it if set before the first world (the meshes are made once a process); it is kept between the screen sizes the
	 *  engine can tell apart from none (1/1024) and the LOD before's. */
	float FarCrownScreenSize = 0.016f;
	FAutoConsoleVariableRef CVarFarCrownScreenSize(TEXT("slonk.Plants.FarCrownScreenSize"), FarCrownScreenSize,
		TEXT("Screen size at which a tree's mesh goes to its solid far crown (0.002-0.06; read when the plant meshes are made, once a process)"));

	/** A random direction with a lean toward the sky: crowns are lit and seen from above. */
	FVector Upward(FRandomStream& Rng, double Lean)
	{
		FVector D = Rng.GetUnitVector();
		D.Z = FMath::Lerp(D.Z, FMath::Abs(D.Z), Lean);
		return D.GetSafeNormal();
	}

	/** Cards scattered through an ellipsoid of leaves, facing out of it. */
	void Crown(FBuild& B, FRandomStream& Rng, const FVector& Centre, const FVector& Radii, int32 Cards, double Size, const FVector& MassCentre, float Rand)
	{
		for (int32 i = 0; i < Cards; ++i)
		{
			const FVector D = Upward(Rng, 0.5);
			const double Depth = 0.55 + 0.45 * FMath::Sqrt(Rng.FRand());
			const FVector P = Centre + D * Radii * Depth;
			const FVector Out = (D + Rng.GetUnitVector() * 0.35).GetSafeNormal();
			const FVector Right = FVector::CrossProduct(Out, Rng.GetUnitVector()).GetSafeNormal();
			const FVector Bend = (P - MassCentre).GetSafeNormal();
			const double S = Size * Rng.FRandRange(0.8f, 1.2f);
			const float Sw = (float)FMath::Clamp(0.3 + 0.7 * P.Z / SlonkPlants::UnitCm, 0.0, 1.0);
			B.Card(P, Out, Right, S, S, Bend, Sw * 0.85f, Sw, FMath::Clamp(Rand + Rng.FRandRange(-0.1f, 0.1f), 0.f, 1.f), LeafCard);
		}
	}

	void BuildGrass(FBuild& B, int32 Lod)
	{
		FRandomStream Rng(911);
		const int32 Blades = Lod == 0 ? 16 : (Lod == 1 ? 7 : 3);
		const int32 Segs = Lod == 0 ? 3 : (Lod == 1 ? 2 : 1);
		for (int32 b = 0; b < Blades; ++b)
		{
			const double A = Rng.FRandRange(0.f, UE_TWO_PI), R = 12.0 * FMath::Sqrt(Rng.FRand());
			const FVector Base(R * FMath::Cos(A), R * FMath::Sin(A), 0.0);
			const double Out = A + Rng.FRandRange(-0.5f, 0.5f);
			const FVector O(FMath::Cos(Out), FMath::Sin(Out), 0.0), S(-O.Y, O.X, 0.0);
			const double Lean = FMath::DegreesToRadians(Rng.FRandRange(10.f, 40.f)), H = Rng.FRandRange(60.f, 100.f), W = Rng.FRandRange(3.0f, 4.5f);
			const float Rand = Rng.FRand();
			// Lit as if facing the sky and a little outward: a tuft reads as a soft mass, not a fan of flat strips.
			const FVector Nrm = FVector::ZAxisVector * 0.6 + O * 0.4;
			TArray<int32> L, Rt;
			for (int32 i = 0; i <= Segs; ++i)
			{
				const double T = (double)i / Segs;
				const FVector P = Base + O * (H * 0.55 * FMath::Sin(Lean) * FMath::Pow(T, 1.6)) + FVector::ZAxisVector * (H * T * FMath::Cos(Lean * 0.5 * T));
				const double Wd = W * FMath::Pow(1.0 - T, 0.9) * 0.5;
				const float Sw = (float)FMath::Pow(T, 1.5);
				if (i < Segs)
				{
					L.Add(B.Vert(P - S * Wd, Nrm, FVector2f(0.f, (float)T), FVector4f(1.f, Sw, Rand, SolidSurface)));
					Rt.Add(B.Vert(P + S * Wd, Nrm, FVector2f(1.f, (float)T), FVector4f(1.f, Sw, Rand, SolidSurface)));
				}
				else
				{
					const int32 Tip = B.Vert(P, Nrm, FVector2f(0.5f, 1.f), FVector4f(1.f, 1.f, Rand, SolidSurface));
					B.Tri(L.Last(), Rt.Last(), Tip);
				}
				// The blade's front is its side toward the sky (it leans outward, so that side faces up and in): seen from
				// above, as it mostly is, its face is lit by its sky-leaning normal rather than the reverse of it.
				if (i > 0 && i < Segs) { B.Quad(L[i - 1], Rt[i - 1], Rt[i], L[i]); }
			}
		}
	}

	/** A ribbon along a curve, as wide as Width says at each point and to a point at its end, lit as facing Nrm: a stem, a
	 *  leaf or a plume. Side gives the way across it; its face, the side its winding shows, is the way along it crossed with
	 *  Side (as the engine takes a triangle's normal). */
	void Ribbon(FBuild& B, TFunctionRef<FVector(double)> At, TFunctionRef<double(double)> Width, const FVector& Side, const FVector& Nrm, int32 Segs, float Part, float Rand, double SwayFrom, double SwayTo)
	{
		TArray<int32, TInlineAllocator<8>> L, Rt;
		for (int32 i = 0; i <= Segs; ++i)
		{
			const double T = (double)i / Segs;
			const FVector P = At(T);
			const float Sw = (float)FMath::Lerp(SwayFrom, SwayTo, FMath::Pow(T, 1.5));
			if (i < Segs)
			{
				const double Wd = 0.5 * Width(T);
				L.Add(B.Vert(P - Side * Wd, Nrm, FVector2f(0.f, (float)T), FVector4f(Part, Sw, Rand, SolidSurface)));
				Rt.Add(B.Vert(P + Side * Wd, Nrm, FVector2f(1.f, (float)T), FVector4f(Part, Sw, Rand, SolidSurface)));
				if (i > 0) { B.Quad(L[i - 1], Rt[i - 1], Rt[i], L[i]); }
			}
			else
			{
				B.Tri(L.Last(), Rt.Last(), B.Vert(P, Nrm, FVector2f(0.5f, 1.f), FVector4f(Part, Sw, Rand, SolidSurface)));
			}
		}
	}

	/**
	 * Reeds: a clump of stems from a foot 22 across, 72 to 92 tall (their plumes to the unit height), leaning a little out
	 * and all a few degrees one way (as the wind lays a bed of them), each with long, broad leaves arching out and drooping
	 * from a third, a half and two thirds of the way up, round it, so a bed of clumps is a mass of leaves seen from above,
	 * and a plume at its top bowing over the same way: a spindle a sixth of its height, in its species' stem colour (the
	 * Earth's reeds' a pale buff, as a reed's flowering head is). Ten stems of three leaves close to, five of two further
	 * off and three of one as the last; the plumes on every level.
	 */
	void BuildReed(FBuild& B, int32 Lod)
	{
		FRandomStream Rng(4409);
		const int32 Stems = Lod == 0 ? 10 : (Lod == 1 ? 5 : 3);
		const int32 Leaves = Lod == 0 ? 3 : (Lod == 1 ? 2 : 1);
		const int32 StemSegs = Lod == 2 ? 1 : 2, LeafSegs = Lod == 2 ? 1 : 2;
		const FVector Wind = FVector(1.0, 0.25, 0.0).GetSafeNormal();
		for (int32 s = 0; s < Stems; ++s)
		{
			const double A = UE_DOUBLE_TWO_PI * (s + Rng.FRandRange(-0.3f, 0.3f)) / Stems, Rf = 22.0 * FMath::Sqrt(Rng.FRandRange(0.05f, 1.f));
			const FVector Base(Rf * FMath::Cos(A), Rf * FMath::Sin(A), -2.0);
			const FVector Out(FMath::Cos(A), FMath::Sin(A), 0.0);
			const double H = Rng.FRandRange(72.f, 92.f);
			// Its lean: a little out from the clump's middle, and the bed's way.
			const FVector Lean = Out * FMath::Tan(FMath::DegreesToRadians(Rng.FRandRange(2.f, 7.f))) + Wind * FMath::Tan(FMath::DegreesToRadians(Rng.FRandRange(3.f, 7.f)));
			auto StemAt = [&](double T) { return Base + FVector(0.0, 0.0, H * T) + Lean * (H * T * (0.6 + 0.4 * T)); };
			const float Rand = Rng.FRand();
			const FVector Side = FVector::CrossProduct(FVector::ZAxisVector, Rng.GetUnitVector()).GetSafeNormal2D();
			const FVector Across = Side.IsNearlyZero() ? FVector::XAxisVector : Side;
			// (A ribbon's face, the side its winding shows, is the way along it crossed with the way across it, as the engine
			// takes a triangle's normal: a stem's looks out level, a leaf's up.)
			const FVector StemN = (FVector::CrossProduct(FVector::ZAxisVector, Across) + FVector::ZAxisVector * 0.6).GetSafeNormal();
			Ribbon(B, StemAt, [](double T) { return FMath::Lerp(1.3, 0.6, T); }, Across, StemN, StemSegs, 1.f, Rand, 0.0, 0.9);
			// Its leaves: long, narrow, arching out and down from the stem.
			for (int32 l = 0; l < Leaves; ++l)
			{
				const double At = (Leaves == 1 ? 0.5 : FMath::Lerp(0.32, 0.68, (double)l / (Leaves - 1))) + Rng.FRandRange(-0.05f, 0.05f);
				const double Ang = A + Rng.FRandRange(-0.9f, 0.9f) + UE_DOUBLE_TWO_PI * l / Leaves;
				const FVector Way(FMath::Cos(Ang), FMath::Sin(Ang), 0.0);
				const double Len = Rng.FRandRange(24.f, 34.f), Rise = FMath::DegreesToRadians(Rng.FRandRange(30.f, 50.f));
				const FVector From = StemAt(At);
				auto LeafAt = [&](double T) { return From + Way * (Len * FMath::Cos(Rise) * T) + FVector(0.0, 0.0, Len * (FMath::Sin(Rise) * T - 0.75 * T * T)); };
				const FVector LeafSide(-Way.Y, Way.X, 0.0);
				Ribbon(B, LeafAt, [](double T) { return 3.4 * FMath::Sin(UE_DOUBLE_PI * FMath::Lerp(0.15, 1.0, T)) + 0.4; }, LeafSide, (FVector::ZAxisVector + Way * 0.3).GetSafeNormal(),
					LeafSegs, 1.f, FMath::Clamp(Rand + Rng.FRandRange(-0.1f, 0.1f), 0.f, 1.f), 0.3 + 0.6 * At, 1.0);
			}
			// Its plume: a closed spindle bowing over the bed's way, three-sided, so it is lit as a solid from every side (a
			// flat one, seen from behind in the two-sided material, was lit from below and drawn black).
			const FVector Top = StemAt(1.0);
			const double Pl = H * Rng.FRandRange(0.14f, 0.19f);
			const FVector Bow = (Wind * 0.55 + FVector::ZAxisVector).GetSafeNormal();
			auto PlumeAt = [&](double T) { return Top + Bow * (Pl * T) - FVector::ZAxisVector * (Pl * 0.35 * T * T) - FVector::ZAxisVector * (Pl * 0.25); };
			if (Lod == 2) { B.Tube({ PlumeAt(0.0), PlumeAt(1.0) }, { 1.2, 0.3 }, 3, 0.95, 1.0, Rand); }
			else { B.Tube({ PlumeAt(0.0), PlumeAt(0.4), PlumeAt(1.0) }, { 0.4, 1.4, 0.15 }, 3, 0.95, 1.0, Rand); }
		}
	}

	void BuildShrub(FBuild& B, int32 Lod)
	{
		FRandomStream Rng(1201);
		const FVector Centre(0.0, 0.0, 58.0), Radii(55.0, 55.0, 42.0);
		if (Lod < 2)
		{
			const int32 Stems = Lod == 0 ? 5 : 3;
			for (int32 s = 0; s < Stems; ++s)
			{
				const FVector Top = Centre + FVector(Rng.FRandRange(-25.f, 25.f), Rng.FRandRange(-25.f, 25.f), Rng.FRandRange(-20.f, 5.f));
				const FVector Foot(Rng.FRandRange(-6.f, 6.f), Rng.FRandRange(-6.f, 6.f), -3.0);
				B.Tube({ Foot, FMath::Lerp(Foot, Top, 0.5) + FVector(0.0, 0.0, 4.0), Top }, { 1.6, 1.1, 0.5 }, Lod == 0 ? 4 : 3, 0.0, 0.3, 0.f);
			}
		}
		const int32 Cards = Lod == 0 ? 90 : (Lod == 1 ? 32 : 10);
		const double Size = Lod == 0 ? 24.0 : (Lod == 1 ? 38.0 : 62.0);
		Crown(B, Rng, Centre, Radii, Cards, Size, Centre - FVector(0.0, 0.0, 15.0), 0.5f);
	}

	void BuildBroadleaf(FBuild& B, int32 Lod)
	{
		FRandomStream Rng(2203);
		// The trunk leans and bends a little, then forks into the branches under the crown.
		const FVector Lean(Rng.FRandRange(-2.f, 2.f), Rng.FRandRange(-2.f, 2.f), 0.0);
		const TArray<FVector> Trunk = { FVector(0.0, 0.0, -4.0), FVector(0.0, 0.0, 15.0) + Lean * 0.4, FVector(0.0, 0.0, 30.0) + Lean, FVector(0.0, 0.0, 46.0) + Lean * 1.3 };
		B.Tube(Trunk, { 3.6, 3.0, 2.6, 2.1 }, Lod == 0 ? 7 : (Lod == 1 ? 5 : 4), 0.0, 0.15, 0.f);
		const FVector Mass(0.0, 0.0, 66.0);
		const int32 Clusters = 6;
		TArray<FVector> Tops;
		for (int32 c = 0; c < Clusters; ++c)
		{
			const double A = UE_DOUBLE_TWO_PI * (c + Rng.FRandRange(-0.25f, 0.25f)) / Clusters;
			const double Rr = c == 0 ? 0.0 : Rng.FRandRange(14.f, 22.f);
			Tops.Add(FVector(Rr * FMath::Cos(A), Rr * FMath::Sin(A), c == 0 ? 82.0 : Rng.FRandRange(58.f, 74.f)) + Lean * 1.3);
		}
		if (Lod < 2)
		{
			for (int32 c = 0; c < (Lod == 0 ? Clusters : 3); ++c)
			{
				const FVector From = Trunk.Last() - FVector(0.0, 0.0, Rng.FRandRange(0.f, 10.f));
				B.Tube({ From, FMath::Lerp(From, Tops[c], 0.55) + FVector(0.0, 0.0, 3.0), Tops[c] }, { 1.5, 1.0, 0.5 }, Lod == 0 ? 4 : 3, 0.15, 0.5, 0.f);
			}
		}
		const int32 Cards = Lod == 0 ? 34 : (Lod == 1 ? 12 : 4);
		const double Size = Lod == 0 ? 13.0 : (Lod == 1 ? 21.0 : 36.0);
		for (int32 c = 0; c < Clusters; ++c)
		{
			const double R = Rng.FRandRange(16.f, 22.f);
			Crown(B, Rng, Tops[c], FVector(R, R, R * 0.8), Cards, Size, Mass, (float)c / Clusters);
		}
	}

	/**
	 * A mangrove: a short trunk from 22 up to half the height, standing on arching prop roots that reach the ground a
	 * quarter to a third of the height out from it, under a low, broad crown of leaf clusters (six, 18 to 30 out, their
	 * middles 58 to 72 up, flattened to two thirds as deep as they are wide: about 100 across from 42 to 95). Six roots and
	 * four branches close to, four and two further off, none as the last but the trunk.
	 */
	void BuildMangrove(FBuild& B, int32 Lod)
	{
		FRandomStream Rng(5519);
		const FVector Lean(Rng.FRandRange(-2.f, 2.f), Rng.FRandRange(-2.f, 2.f), 0.0);
		// (Without its roots, the simplest, the trunk stands on the ground itself.)
		const TArray<FVector> Trunk = { FVector(0.0, 0.0, Lod >= 2 ? 0.0 : 20.0), FVector(0.0, 0.0, 36.0) + Lean * 0.5, FVector(0.0, 0.0, 52.0) + Lean };
		B.Tube(Trunk, { 3.0, 2.6, 2.1 }, Lod == 0 ? 5 : (Lod == 1 ? 4 : 3), 0.0, 0.15, 0.f);
		// The prop roots: from the trunk's foot and a little up it, arching out and down to the ground.
		const int32 Roots = Lod == 0 ? 6 : (Lod == 1 ? 4 : 0);
		for (int32 r = 0; r < Roots; ++r)
		{
			const double A = UE_DOUBLE_TWO_PI * (r + Rng.FRandRange(-0.2f, 0.2f)) / Roots, Out = Rng.FRandRange(24.f, 32.f), From = Rng.FRandRange(20.f, 30.f);
			const FVector Way(FMath::Cos(A), FMath::Sin(A), 0.0);
			B.Tube({ FVector(0.0, 0.0, From) + Way * 1.5, Way * (Out * 0.55) + FVector(0.0, 0.0, From * 0.75), Way * Out + FVector(0.0, 0.0, -3.0) }, { 1.0, 0.75, 0.55 }, Lod == 0 ? 4 : 3, 0.0, 0.05, 0.f);
		}
		const FVector Mass(0.0, 0.0, 66.0);
		const int32 Clusters = 6;
		TArray<FVector> Tops;
		for (int32 c = 0; c < Clusters; ++c)
		{
			// (The five about the middle one evenly round it, so the crown is as broad every way.)
			const double A = UE_DOUBLE_TWO_PI * (FMath::Max(c - 1, 0) + Rng.FRandRange(-0.2f, 0.2f)) / (Clusters - 1);
			const double Rr = c == 0 ? 0.0 : Rng.FRandRange(18.f, 30.f);
			Tops.Add(FVector(Rr * FMath::Cos(A), Rr * FMath::Sin(A), c == 0 ? 72.0 : Rng.FRandRange(58.f, 68.f)) + Lean);
		}
		const int32 Branches = Lod == 0 ? 4 : (Lod == 1 ? 2 : 0);
		for (int32 c = 1; c <= Branches; ++c)
		{
			const FVector From = Trunk.Last() - FVector(0.0, 0.0, Rng.FRandRange(0.f, 6.f));
			B.Tube({ From, FMath::Lerp(From, Tops[c], 0.55) + FVector(0.0, 0.0, 3.0), Tops[c] }, { 1.4, 1.0, 0.5 }, Lod == 0 ? 4 : 3, 0.15, 0.5, 0.f);
		}
		const int32 Cards = Lod == 0 ? 30 : (Lod == 1 ? 11 : 4);
		const double Size = Lod == 0 ? 14.0 : (Lod == 1 ? 23.0 : 38.0);
		for (int32 c = 0; c < Clusters; ++c)
		{
			const double R = Rng.FRandRange(18.f, 24.f);
			Crown(B, Rng, Tops[c], FVector(R, R, R * 0.65), Cards, Size, Mass, (float)c / Clusters);
		}
	}

	void BuildConifer(FBuild& B, int32 Lod)
	{
		FRandomStream Rng(3307);
		B.Tube({ FVector(0.0, 0.0, -4.0), FVector(0.0, 0.0, 40.0), FVector(0.0, 0.0, 97.0) }, { 2.6, 1.8, 0.4 }, Lod == 0 ? 6 : (Lod == 1 ? 4 : 3), 0.0, 0.25, 0.f);
		const int32 Tiers = Lod == 0 ? 9 : (Lod == 1 ? 6 : 3);
		const int32 PerTier = Lod == 0 ? 9 : (Lod == 1 ? 6 : 4);
		const int32 Layers = Lod == 0 ? 2 : 1;
		for (int32 t = 0; t < Tiers; ++t)
		{
			const double F = (double)t / FMath::Max(Tiers - 1, 1);
			const double Z = FMath::Lerp(16.0, 94.0, F);
			// The skirt narrows to the leader in a slightly concave taper, as a spruce does.
			const double Rr = 31.0 * FMath::Pow(1.0 - F, 1.1) + 3.0;
			const float Rand = Rng.FRand();
			for (int32 L = 0; L < Layers; ++L)
			{
				const double Offset = Rng.FRandRange(0.f, UE_TWO_PI) + L * UE_DOUBLE_PI / PerTier;
				const double Zl = Z + L * 3.0, Rl = Rr * (1.0 - 0.15 * L);
				for (int32 m = 0; m < PerTier; ++m)
				{
					const double A = Offset + UE_DOUBLE_TWO_PI * (m + Rng.FRandRange(-0.15f, 0.15f)) / PerTier;
					const FVector O(FMath::Cos(A), FMath::Sin(A), 0.0), S(-O.Y, O.X, 0.0);
					const FVector In = FVector(0.0, 0.0, Zl) + O * 1.5;
					const FVector Tip = FVector(0.0, 0.0, Zl) + O * Rl - FVector::ZAxisVector * (Rl * 0.38);
					const double Wi = 2.0, Wo = UE_DOUBLE_TWO_PI * Rl / PerTier * 1.3;
					// A drooping fan of needles from the stem to the tier's edge, lit from above and outward.
					const FVector Nrm = FVector::ZAxisVector * 0.7 + O * 0.5;
					const float SwIn = (float)(0.1 + 0.4 * Zl / 100.0), SwOut = (float)FMath::Min(0.4 + 0.6 * Zl / 100.0, 1.0);
					const int32 V0 = B.Vert(In - S * Wi * 0.5, Nrm, FVector2f(0.f, 0.f), FVector4f(1.f, SwIn, Rand, NeedleCard));
					const int32 V1 = B.Vert(In + S * Wi * 0.5, Nrm, FVector2f(1.f, 0.f), FVector4f(1.f, SwIn, Rand, NeedleCard));
					const int32 V2 = B.Vert(Tip + S * Wo * 0.5, Nrm, FVector2f(1.f, 1.f), FVector4f(1.f, SwOut, Rand, NeedleCard));
					const int32 V3 = B.Vert(Tip - S * Wo * 0.5, Nrm, FVector2f(0.f, 1.f), FVector4f(1.f, SwOut, Rand, NeedleCard));
					B.Quad(V0, V1, V2, V3);
				}
			}
		}
	}

	/**
	 * A tree a kilometre and more off, a few pixels tall: its crown alone, one closed solid shape of foliage (no cards
	 * to mask, no trunk), Sides round from Bottom up to Top through a ring of Radius at Waist (Bottom at the waist makes
	 * a cone). The far levels of the forest are thousands of these, so a handful of triangles apiece. Wound outward (as
	 * the mesh reads it, the side the renderer shows), normals out from the crown's middle so it is lit as a mass,
	 * brighter toward the top as the cards are.
	 */
	void FarCrown(FBuild& B, double Bottom, double Waist, double Top, double Radius, int32 Sides, double Twist)
	{
		const FVector Mid(0.0, 0.0, (Bottom + Top) * 0.5);
		const double Half = FMath::Max((Top - Bottom) * 0.5, 1.0);
		auto Normal = [&](const FVector& P) { const FVector D = P - Mid; return FVector(D.X / (Radius * Radius), D.Y / (Radius * Radius), D.Z / (Half * Half)); };
		auto Sway = [](double Z) { return (float)FMath::Clamp(0.3 + 0.7 * Z / SlonkPlants::UnitCm, 0.0, 1.0); };
		const FVector Up(0.0, 0.0, Top), Down(0.0, 0.0, Bottom);
		const bool bCone = Bottom >= Waist - 1e-3;
		for (int32 s = 0; s < Sides; ++s)
		{
			const double A0 = Twist + UE_DOUBLE_TWO_PI * s / Sides, A1 = Twist + UE_DOUBLE_TWO_PI * (s + 1) / Sides;
			const FVector E0(Radius * FMath::Cos(A0), Radius * FMath::Sin(A0), Waist), E1(Radius * FMath::Cos(A1), Radius * FMath::Sin(A1), Waist);
			// A cone's sides lean in to the top, and the conifer's needle cards it stands for are lit as facing 54 degrees
			// above the horizon (their normals, up 0.7 and out 0.5), steeper than the slope: its normals take theirs, so
			// it is as bright, and holds snow as well, where a tree goes to it.
			const FVector N0 = bCone ? FVector(FMath::Cos(A0), FMath::Sin(A0), 1.4) : Normal(E0);
			const FVector N1 = bCone ? FVector(FMath::Cos(A1), FMath::Sin(A1), 1.4) : Normal(E1);
			const FVector4f CW(1.f, Sway(Waist), 0.5f, SolidSurface), CT(1.f, Sway(Top), 0.5f, SolidSurface), CB(1.f, Sway(Bottom), 0.5f, SolidSurface);
			B.Tri(B.Vert(E1, N1, FVector2f(1.f, 0.f), CW), B.Vert(E0, N0, FVector2f(0.f, 0.f), CW), B.Vert(Up, FVector::ZAxisVector, FVector2f(0.5f, 1.f), CT));
			if (!bCone) { B.Tri(B.Vert(Down, -FVector::ZAxisVector, FVector2f(0.5f, 0.f), CB), B.Vert(E0, N0, FVector2f(0.f, 0.5f), CW), B.Vert(E1, N1, FVector2f(1.f, 0.5f), CW)); }
		}
	}

	/** The size class an Earth plan is built for, whatever a form says of it. */
	EFloraClass ClassOfForm(const FFloraForm& Form)
	{
		switch (Form.Plan)
		{
		case EFloraPlan::Tuft: return EFloraClass::Grass;
		case EFloraPlan::Bush: case EFloraPlan::Reed: return EFloraClass::Shrub;
		case EFloraPlan::Crown: case EFloraPlan::Tiers: case EFloraPlan::Mangrove: return EFloraClass::Tree;
		default: return Form.Class;
		}
	}
	bool IsTreeLike(const FFloraForm& Form)
	{
		const EFloraClass C = ClassOfForm(Form);
		return C == EFloraClass::Tree || C == EFloraClass::Giant;
	}

	/** An Earth plan's level of detail: three for all, and the trees a fourth (FarCrown) for their far levels. */
	void BuildEarthLod(EFloraPlan Plan, int32 Lod, FDynamicMesh3& Out)
	{
		FBuild B;
		switch (Plan)
		{
		case EFloraPlan::Tuft: BuildGrass(B, Lod); break;
		case EFloraPlan::Bush: BuildShrub(B, Lod); break;
		case EFloraPlan::Reed: BuildReed(B, Lod); break;
		// The mangrove's far crown a low, broad dome from 42 to 92, 80 across.
		case EFloraPlan::Mangrove: if (Lod >= 3) { FarCrown(B, 42.0, 62.0, 92.0, 40.0, 5, 0.3); } else { BuildMangrove(B, Lod); } break;
		// The broadleaf's six clusters (tops 14-22 out at 58-82 up, 16-22 across) make a crown about 80 wide from 45 to
		// 100; the conifer's tiers a cone from its lowest skirt, drooping to about 8, to its leader at 97.
		case EFloraPlan::Crown: if (Lod >= 3) { FarCrown(B, 42.0, 68.0, 100.0, 37.0, 4, 0.4); } else { BuildBroadleaf(B, Lod); } break;
		default: if (Lod >= 3) { FarCrown(B, 8.0, 8.0, 99.0, 30.0, 5, 0.0); } else { BuildConifer(B, Lod); } break;
		}
		Out = MoveTemp(B.Mesh);
	}

	/** Every cached mesh of a form no holder holds, but the Earth's (its four, its reeds and its mangroves), out of the cache
	 *  and the root set. */
	void LetGoUnheldPlants()
	{
		TSet<uint32> Kept;
		for (const TPair<const void*, TSet<uint32>>& H : GHeldForms) { Kept.Append(H.Value); }
		for (int32 K = 0; K < SlonkPlants::NumKinds; ++K) { Kept.Add(SlonkPlants::EarthForm((EPlant)K).Hash()); }
		Kept.Add(SlonkFlora::EarthSpecies(SlonkFlora::Slot::Reed).Form.Hash());
		Kept.Add(SlonkFlora::EarthSpecies(SlonkFlora::Slot::Mangrove).Form.Hash());
		for (auto It = GPlants.CreateIterator(); It; ++It)
		{
			if (Kept.Contains(It.Key())) { continue; }
			if (UStaticMesh* M = It.Value(); M && IsValid(M))
			{
				// A name of its own, so the form's name is free for its mesh made again; freed once nothing draws it.
				M->RemoveFromRoot();
				M->Rename(*MakeUniqueObjectName(GetTransientPackage(), UStaticMesh::StaticClass(), TEXT("SlonkPlant_LetGo")).ToString(), nullptr,
					REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
			}
			It.RemoveCurrent();
		}
	}
}

int32 SlonkPlants::NumLods(const FFloraForm& Form)
{
	return IsTreeLike(Form) ? 4 : 3;
}

bool SlonkPlants::BuildLod(const FFloraForm& Form, int32 Lod, FDynamicMesh3& Out)
{
	if (Lod < 0 || Lod >= NumLods(Form)) { return false; }
	if (!Form.IsEarth()) { return SlonkStrangePlants::BuildLod(Form, Lod, Out); }
	BuildEarthLod(Form.Plan, Lod, Out);
	return true;
}

double SlonkPlants::CrownWideCm(const FFloraForm& Form)
{
	switch (Form.Plan)
	{
	// A tuft's blades lean out to about 30 either way; the bush's crown is 55 round, which the scatter fits to the
	// scrub's dots; the broadleaf's crown about 80 across, the conifer's lowest skirt 68.
	case EFloraPlan::Tuft: return 60.0;
	case EFloraPlan::Bush: return 110.0;
	case EFloraPlan::Crown: return 80.0;
	case EFloraPlan::Tiers: return 68.0;
	// The reeds' clump: stems from a foot 22 round, leaning out, their leaves arching out round them.
	case EFloraPlan::Reed: return 70.0;
	// The mangrove's crown about 100 across.
	case EFloraPlan::Mangrove: return 100.0;
	default: return SlonkStrangePlants::WideCm(Form);
	}
}

double SlonkPlants::FootRadiusCm(const FFloraForm& Form)
{
	switch (Form.Plan)
	{
	case EFloraPlan::Tuft: return 12.0;
	case EFloraPlan::Bush: return 8.0;
	case EFloraPlan::Crown: return 4.0;
	case EFloraPlan::Tiers: return 3.0;
	case EFloraPlan::Reed: return 22.0;
	case EFloraPlan::Mangrove: return 30.0;
	default: return SlonkStrangePlants::FootCm(Form);
	}
}

bool SlonkPlants::TrunkOf(const FFloraForm& Form, FTrunk& Out)
{
	// A capsule round a tree's trunk, so the crew walk round it; grass and bushes are walked through.
	if (Form.Plan == EFloraPlan::Crown) { Out.Radius = 3.0f; Out.Length = 40.f; Out.Centre = FVector(0.0, 0.0, 22.0); return true; }
	if (Form.Plan == EFloraPlan::Tiers) { Out.Radius = 2.5f; Out.Length = 60.f; Out.Centre = FVector(0.0, 0.0, 32.0); return true; }
	if (Form.Plan == EFloraPlan::Mangrove) { Out.Radius = 3.0f; Out.Length = 28.f; Out.Centre = FVector(0.0, 0.0, 36.0); return true; }
	if (Form.IsEarth()) { return false; }
	return SlonkStrangePlants::TrunkOf(Form, Out);
}

bool SlonkPlants::FarCrownStats(const FFloraForm& Form, int32& OutTriangles, double& OutVolume, double& OutWorstFacing, FBox& OutBox, FBox& OutNearBox)
{
	if (NumLods(Form) < 4) { return false; }
	FDynamicMesh3 Far, Near;
	if (!BuildLod(Form, 3, Far) || !BuildLod(Form, 0, Near)) { return false; }
	OutBox = FBox(ForceInit);
	for (int32 V : Far.VertexIndicesItr()) { OutBox += (FVector)Far.GetVertex(V); }
	OutNearBox = FBox(ForceInit);
	for (int32 V : Near.VertexIndicesItr()) { OutNearBox += (FVector)Near.GetVertex(V); }
	OutTriangles = Far.TriangleCount();
	OutVolume = 0.0;
	OutWorstFacing = 1.0;
	const FVector3d Ref(0.0, 0.0, OutBox.Min.Z);
	const FDynamicMeshNormalOverlay* N = Far.Attributes()->PrimaryNormals();
	for (int32 T : Far.TriangleIndicesItr())
	{
		// The face's normal as the mesh reads its winding (the side the renderer shows), against its corners' normals.
		FVector3d Fn, Centroid; double Area;
		Far.GetTriInfo(T, Fn, Area, Centroid);
		OutVolume += Area * Fn.Dot(Centroid - Ref) / 3.0 / FMath::Pow(UnitCm, 3.0);
		const FIndex3i E = N->GetTriangle(T);
		const FVector3d Corner = Normalized(FVector3d(N->GetElement(E.A) + N->GetElement(E.B) + N->GetElement(E.C)));
		OutWorstFacing = FMath::Min(OutWorstFacing, Fn.Dot(Corner));
	}
	return true;
}

void SlonkPlants::FacingShares(const FFloraForm& Form, int32 Lod, double& OutBark, double& OutFoliage, double& OutSkyward)
{
	FDynamicMesh3 M;
	OutBark = OutFoliage = OutSkyward = 1.0;
	if (!BuildLod(Form, Lod, M)) { return; }
	const FDynamicMeshNormalOverlay* N = M.Attributes()->PrimaryNormals();
	const FDynamicMeshColorOverlay* C = M.Attributes()->PrimaryColors();
	int32 Bark = 0, BarkOut = 0, Leaf = 0, LeafOut = 0, LeafUp = 0;
	for (int32 T : M.TriangleIndicesItr())
	{
		FVector3d Fn, Centroid; double Area;
		M.GetTriInfo(T, Fn, Area, Centroid);
		const FIndex3i E = N->GetTriangle(T);
		const FVector3d Corner = FVector3d(N->GetElement(E.A) + N->GetElement(E.B) + N->GetElement(E.C));
		const bool bOut = Fn.Dot(Corner) > 0.0;
		if (C->GetElement(C->GetTriangle(T).A).X < 0.5f) { ++Bark; BarkOut += bOut; } else { ++Leaf; LeafOut += bOut; LeafUp += Fn.Z > 0.0; }
	}
	OutBark = Bark ? (double)BarkOut / Bark : 1.0;
	OutFoliage = Leaf ? (double)LeafOut / Leaf : 1.0;
	OutSkyward = Leaf ? (double)LeafUp / Leaf : 1.0;
}

void SlonkPlants::HoldForms(const void* Holder, TConstArrayView<FFloraForm> Forms, bool bLetGoNow)
{
	if (Forms.Num() == 0) { GHeldForms.Remove(Holder); }
	else
	{
		TSet<uint32>& Held = GHeldForms.FindOrAdd(Holder);
		Held.Reset();
		for (const FFloraForm& F : Forms) { Held.Add(F.Hash()); }
	}
	if (bLetGoNow) { LetGoUnheldPlants(); }
}

int32 SlonkPlants::NumCachedMeshes()
{
	return GPlants.Num();
}

bool SlonkPlants::IsMeshCached(const FFloraForm& Form)
{
	return GPlants.Contains(Form.Hash());
}

UStaticMesh* SlonkPlants::GetMesh(const FFloraForm& Form)
{
	const uint32 Key = Form.Hash();
	if (UStaticMesh* const* Found = GPlants.Find(Key))
	{
		if (*Found && IsValid(*Found)) { return *Found; }
	}
	const int32 Lods = NumLods(Form);
	FDynamicMesh3 Built[4];
	for (int32 L = 0; L < Lods; ++L)
	{
		if (!BuildLod(Form, L, Built[L])) { return nullptr; }
	}
	// Trees hold their detail further than a tuft of grass does, and go to their solid crown (FarCrown) a few pixels
	// tall: a 15 m tree about 2 km off.
	const bool bTree = IsTreeLike(Form);
	const float ScreenSizes[4] = { 1.f, bTree ? 0.25f : 0.12f, bTree ? 0.07f : 0.035f, FMath::Clamp(FarCrownScreenSize, 0.002f, 0.06f) };
	// The wind (M_Foliage) bends a plant by up to 3% of its height and flutters its leaves a centimetre on top, past the
	// mesh's own box: the instances are culled by these bounds, so they take the sway in, in the unit mesh's own
	// terms (a percent of the height is a unit; a centimetre is several on a tuft of grass a quarter of a metre tall).
	const FVector Sway = ClassOfForm(Form) == EFloraClass::Grass ? FVector(6.0) : FVector(4.0, 4.0, 2.0);
	UStaticMesh* Mesh = SlonkProcMesh::MakeStaticMesh(*FString::Printf(TEXT("SlonkPlant_%08x"), Key), TEXT("Plant"), TArrayView<const FDynamicMesh3>(Built, Lods), ScreenSizes, Sway);
	// A capsule round a tree's trunk or a giant's stalk, so the crew walk round it; grass and bushes are walked through.
	FTrunk Trunk;
	if (TrunkOf(Form, Trunk))
	{
		Mesh->CreateBodySetup();
		if (UBodySetup* BS = Mesh->GetBodySetup())
		{
			FKSphylElem Capsule(Trunk.Radius, Trunk.Length);
			Capsule.Center = Trunk.Centre;
			BS->AggGeom.SphylElems.Add(Capsule);
			BS->CollisionTraceFlag = CTF_UseSimpleAsComplex;
			BS->CreatePhysicsMeshes();
		}
	}
	GPlants.Add(Key, Mesh);
	return Mesh;
}
