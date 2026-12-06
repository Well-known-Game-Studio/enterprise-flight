// Slonk - automation tests for the wormholes' model (Wormhole.h): the shape as the paper gives it, the sweeps against the
// Ellis wormhole's closed forms, the sharp and weak limits and a ray traced step by step, the tables against the sweeps,
// the disc and the Einstein ring where the research report measured them, the gluing of the two mouths, the tides,
// a ship flown through (stage 4) and the lens equation turned round.
// Under "Slonk.Wormhole."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "../Wormhole.h"
#include "../WormholeMouth.h"
#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkWormholeTestHelpers
{
	constexpr double WhDeg = 180.0 / UE_DOUBLE_PI;
	/** The four shapes the report tested its tables on: short and long, narrow and wide flares. */
	TArray<FWormholeMetric> WhShapes()
	{
		return { FWormholeMetric::Dneg(0.01, 0.05), FWormholeMetric::Dneg(0.01, 0.43), FWormholeMetric::Dneg(1.0, 0.05), FWormholeMetric::Dneg(1.0, 0.43) };
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWormholeShapeTest, "Slonk.Wormhole.Shape", SLONK_TEST_FLAGS)
bool FSlonkWormholeShapeTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("the lensing width over the mass is 1.429527 (the paper's eq. 7; its footnote's 1.42053 a misprint)"), FMath::IsNearlyEqual(FWormholeMetric::WidthOverMass(), 1.429527, 2.0e-6));
	// The paper's Fig. 3: a = 1, M = 0.5, so W = 0.715.
	const FWormholeMetric Fig3 = FWormholeMetric::Dneg(2.0, 0.5 * FWormholeMetric::WidthOverMass());
	TestTrue(TEXT("Fig. 3's lensing mass is 0.5"), FMath::IsNearlyEqual(Fig3.M, 0.5, 1.0e-12));
	// Where the flare's surface stands at 45 degrees (r' = 1 / sqrt 2) it has spread W from the throat.
	const double L45 = Fig3.A + 0.5 * UE_DOUBLE_PI * Fig3.M * FMath::Tan(UE_DOUBLE_PI / (2.0 * UE_DOUBLE_SQRT_2));
	TestTrue(TEXT("the flare at 45 degrees where it has spread W"), FMath::IsNearlyEqual(Fig3.DR(L45), 1.0 / UE_DOUBLE_SQRT_2, 1.0e-12) && FMath::IsNearlyEqual(Fig3.R(L45) - 1.0, 0.715, 1.0e-3));

	const FWormholeMetric W = FWormholeMetric::Interstellar();
	const double E = 1.0e-9;
	TestTrue(TEXT("r is the throat's all along the cylinder"), W.R(0.0) == 1.0 && W.R(W.A) == 1.0 && W.R(-W.A) == 1.0);
	TestTrue(TEXT("r and r' continuous at the cylinder's ends"), FMath::Abs(W.R(W.A + E) - 1.0) < 1.0e-12 && FMath::Abs(W.DR(W.A + E)) < 1.0e-6);
	TestTrue(TEXT("r'' jumps to 4 / (pi^2 M) there"), W.DDR(W.A - E) == 0.0 && FMath::IsNearlyEqual(W.DDR(W.A + E), 4.0 / (UE_DOUBLE_PI * UE_DOUBLE_PI * W.M), 1.0e-6));
	TestTrue(TEXT("r is even in l, r' odd"), W.R(-3.0) == W.R(3.0) && W.DR(-3.0) == -W.DR(3.0));
	TestTrue(TEXT("far off, r' = 1 - M / r (the spatial half of a mass M's field)"), FMath::Abs(W.DR(1000.0) - (1.0 - W.M / W.R(1000.0))) < 1.0e-6);
	for (const double Rad : { 1.0 + 1.0e-9, 1.001, 1.5, 7.0, 60.0, 5000.0 })
	{
		TestTrue(FString::Printf(TEXT("l of r undoes r at %g"), Rad), FMath::IsNearlyEqual(W.R(W.LOfR(Rad)), Rad, 1.0e-11 * Rad));
	}
	const FWormholeMetric El = FWormholeMetric::Ellis();
	TestTrue(TEXT("the Ellis wormhole's embedding height is asinh l"), FMath::IsNearlyEqual(El.EmbeddingZ(2.5), std::asinh(2.5), 1.0e-8) && FMath::IsNearlyEqual(El.EmbeddingZ(-1.0), -std::asinh(1.0), 1.0e-8));
	TestTrue(TEXT("a Dneg embedding climbs the cylinder at the full rate"), FMath::IsNearlyEqual(Fig3.EmbeddingZ(0.8), 0.8, 1.0e-12));
	return true;
}

namespace
{
	/** Carlson's symmetric elliptic integral R_F(x, y, z), by his duplication (B. C. Carlson, "Numerical computation of real
	 *  or complex elliptic integrals", 1995): each step moves the three toward their mean, and once they agree within
	 *  0.0025 the series in their spread is good to the last digits. The tests' own, since std::ellint_1 and
	 *  std::comp_ellint_1 are in MSVC's library and not libc++'s. */
	double WhCarlsonRF(double X, double Y, double Z)
	{
		for (int32 It = 0; It < 200; ++It)
		{
			const double Mean = (X + Y + Z) / 3.0;
			const double Dx = 1.0 - X / Mean, Dy = 1.0 - Y / Mean, Dz = 1.0 - Z / Mean;
			if (FMath::Max3(FMath::Abs(Dx), FMath::Abs(Dy), FMath::Abs(Dz)) < 0.0025)
			{
				const double E2 = Dx * Dy - Dz * Dz, E3 = Dx * Dy * Dz;
				return (1.0 + (E2 / 24.0 - 0.1 - 3.0 * E3 / 44.0) * E2 + E3 / 14.0) / FMath::Sqrt(Mean);
			}
			const double Sx = FMath::Sqrt(X), Sy = FMath::Sqrt(Y), Sz = FMath::Sqrt(Z);
			const double Lam = Sx * Sy + Sx * Sz + Sy * Sz;
			X = 0.25 * (X + Lam); Y = 0.25 * (Y + Lam); Z = 0.25 * (Z + Lam);
		}
		return 1.0 / FMath::Sqrt((X + Y + Z) / 3.0);
	}
	/** The incomplete elliptic integral of the first kind F(phi | k), modulus k, |phi| <= pi / 2, and the complete K(k). */
	double WhEllF(double K, double Phi) { const double S = FMath::Sin(Phi), C = FMath::Cos(Phi); return S * WhCarlsonRF(C * C, 1.0 - K * K * S * S, 1.0); }
	double WhEllK(double K) { return WhCarlsonRF(0.0, 1.0 - K * K, 1.0); }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWormholeEllisTest, "Slonk.Wormhole.EllisExact", SLONK_TEST_FLAGS)
bool FSlonkWormholeEllisTest::RunTest(const FString& Parameters)
{
	// The Ellis wormhole's sweeps in closed form (elliptic integrals, modulus k): through 2 b K(b), turned back 2 K(1 / b)
	// (its bending 2 K(1 / b) - pi, Nakajima and Asada's), and from a camera at r: b F(asin(1 / r) | b) below the throat's
	// radius, F(asin(b / r) | 1 / b) above.
	const FWormholeMetric El = FWormholeMetric::Ellis();
	double Worst = 0.0;
	for (const double B : { 0.1, 0.3, 0.5, 0.7, 0.9, 0.99, 0.999 })
	{
		Worst = FMath::Max(Worst, FMath::Abs(El.SweepThrough(B) - 2.0 * B * WhEllK(B)));
	}
	for (const double B : { 1.001, 1.01, 1.1, 1.5, 2.0, 5.0, 20.0 })
	{
		Worst = FMath::Max(Worst, FMath::Abs(El.SweepBack(B) - 2.0 * WhEllK(1.0 / B)));
	}
	for (const double Rc : { 1.2, 3.0, 25.0 })
	{
		for (const double B : { 0.2, 0.6, 0.95 })
		{
			Worst = FMath::Max(Worst, FMath::Abs(El.SweepOut(B, Rc) - B * WhEllF(B, FMath::Asin(1.0 / Rc))));
		}
		for (const double Frac : { 0.3, 0.8, 0.999 })
		{
			const double B = 1.0 + (Rc - 1.0) * Frac;
			Worst = FMath::Max(Worst, FMath::Abs(El.SweepOut(B, Rc) - WhEllF(1.0 / B, FMath::Asin(B / Rc))));
		}
	}
	AddInfo(FString::Printf(TEXT("Ellis sweeps against the closed forms: worst %.2e rad"), Worst));
	TestTrue(TEXT("the quadratures match the closed forms to 1e-9 rad"), Worst < 1.0e-9);

	// And a ray traced step by step, both ways from a camera, through and back.
	double WorstTrace = 0.0;
	for (const double CosChi : { -0.99, -0.9, -0.5, 0.3 })
	{
		const FWormholeRay A = El.Look(3.0, CosChi), T = El.Trace(3.0, CosChi);
		TestEqual(FString::Printf(TEXT("traced to the same side at cos chi %.2f"), CosChi), T.Side, A.Side);
		WorstTrace = FMath::Max(WorstTrace, FMath::Abs(T.Psi - A.Psi));
	}
	AddInfo(FString::Printf(TEXT("Ellis rays traced against the quadratures: worst %.2e rad"), WorstTrace));
	TestTrue(TEXT("the traced rays agree to 1e-6 rad"), WorstTrace < 1.0e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWormholeLimitsTest, "Slonk.Wormhole.Limits", SLONK_TEST_FLAGS)
bool FSlonkWormholeLimitsTest::RunTest(const FString& Parameters)
{
	// A sharp flare (M to 0): out of the cylinder straight into flat space, the sweep through 2 asin b + 2a b / sqrt(1 - b^2),
	// reached as M ln M.
	for (const double B : { 0.1, 0.5, 0.9 })
	{
		const double Sharp = 2.0 * FMath::Asin(B) + 1.0 * B / FMath::Sqrt(1.0 - B * B);
		const double D3 = FMath::Abs(FWormholeMetric::Dneg(1.0, 1.0e-3 * FWormholeMetric::WidthOverMass()).SweepThrough(B) - Sharp);
		const double D4 = FMath::Abs(FWormholeMetric::Dneg(1.0, 1.0e-4 * FWormholeMetric::WidthOverMass()).SweepThrough(B) - Sharp);
		AddInfo(FString::Printf(TEXT("sharp limit at b %.1f: %.2e at M 1e-3, %.2e at 1e-4"), B, D3, D4));
		TestTrue(FString::Printf(TEXT("the sweep through nears the sharp limit at b %.1f"), B), D4 < 5.0e-3 && D4 < 0.5 * D3);
	}
	// Far off, a Dneg wormhole bends light 2 M / b (half a mass M's: only the spatial curvature), an Ellis one
	// (pi / 4) / b^2.
	const FWormholeMetric Heavy = FWormholeMetric::Dneg(0.01, 0.5 * FWormholeMetric::WidthOverMass());
	const double BendD = Heavy.SweepBack(100.0) - UE_DOUBLE_PI;
	const double BendE = FWormholeMetric::Ellis().SweepBack(100.0) - UE_DOUBLE_PI;
	AddInfo(FString::Printf(TEXT("weak field at b = 100: Dneg (M 0.5) %.5f against 2M/b %.5f; Ellis %.3e against pi/4/b^2 %.3e"), BendD, 2.0 * 0.5 / 100.0, BendE, 0.25 * UE_DOUBLE_PI * 1.0e-4));
	TestTrue(TEXT("the Dneg bending within 2% of 2 M / b"), FMath::Abs(BendD / (2.0 * 0.5 / 100.0) - 1.0) < 0.02);
	TestTrue(TEXT("the Ellis bending within 2% of (pi / 4) / b^2"), FMath::Abs(BendE / (0.25 * UE_DOUBLE_PI * 1.0e-4) - 1.0) < 0.02);
	TestTrue(TEXT("and the traced ray bends the same"), FMath::Abs(Heavy.Trace(Heavy.LOfR(200.0), -FMath::Sqrt(1.0 - 0.25)).Psi - Heavy.Look(Heavy.LOfR(200.0), -FMath::Sqrt(1.0 - 0.25)).Psi) < 1.0e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWormholeSidesTest, "Slonk.Wormhole.Sides", SLONK_TEST_FLAGS)
bool FSlonkWormholeSidesTest::RunTest(const FString& Parameters)
{
	// Whether a ray goes through is B against the throat's radius: the far sky fills a disc of radius asin(1 / r) about
	// the mouth, whatever the shape. Each ray's side and sweep against one traced step by step, from cameras outside,
	// in the cylinder and on the far side.
	double WorstPsi = 0.0;
	int32 Rays = 0, WrongSides = 0;
	for (const FWormholeMetric& W : SlonkWormholeTestHelpers::WhShapes())
	{
		for (const double L : { W.A + 6.25, W.A + 0.4, 0.3 * W.A, -(W.A + 2.0) })
		{
			const double Rc = W.R(L);
			const int32 S0 = L >= 0.0 ? 1 : -1;
			if (FMath::Abs(L) >= W.A)
			{
				// Just inside and just outside the disc's edge, looking toward the throat.
				const double Edge = FWormholeMetric::DiscRadius(Rc);
				const FWormholeRay In = W.Trace(L, -S0 * FMath::Cos(Edge - 2.0e-3)), Out = W.Trace(L, -S0 * FMath::Cos(Edge + 2.0e-3));
				TestTrue(FString::Printf(TEXT("the disc's edge at asin(1 / r) (2a %.2f, W %.2f, l %.2f)"), 2.0 * W.A, W.M * FWormholeMetric::WidthOverMass(), L), In.Side == -S0 && Out.Side == S0);
			}
			for (const double CosChi : { -0.995, -0.8, -0.3, 0.0, 0.4, 0.97 })
			{
				const FWormholeRay A = W.Look(L, CosChi);
				const double B = Rc * FMath::Sqrt(1.0 - CosChi * CosChi);
				if (FMath::Abs(B - 1.0) < 0.02) { continue; }
				const FWormholeRay T = W.Trace(L, CosChi);
				++Rays;
				WrongSides += A.Side != T.Side ? 1 : 0;
				WorstPsi = FMath::Max(WorstPsi, FMath::Abs(A.Psi - T.Psi));
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d rays against the traced: %d on the wrong side, the worst sweep off by %.2e rad"), Rays, WrongSides, WorstPsi));
	TestEqual(TEXT("every ray on the side the tracer finds"), WrongSides, 0);
	TestTrue(TEXT("every sweep within 1e-5 rad of the traced"), WorstPsi < 1.0e-5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWormholeTablesTest, "Slonk.Wormhole.Tables", SLONK_TEST_FLAGS)
bool FSlonkWormholeTablesTest::RunTest(const FString& Parameters)
{
	// The tables against the quadratures over cameras from just off the mouth to 60 throat radii, and rays spread on a
	// log scale either side of the disc's edge: what matters is where on the screen a sky point lands, the sweep's error
	// over how fast the sweep turns with the angle (dpsi / dchi). The report's tables held it to 0.16 arcmin.
	for (const FWormholeMetric& W : SlonkWormholeTestHelpers::WhShapes())
	{
		const double T0 = FPlatformTime::Seconds();
		FWormholeTables T;
		T.Build(W);
		const double Built = FPlatformTime::Seconds() - T0;
		double Worst = 0.0;
		int32 WrongSides = 0;
		const int32 N = 200;
		for (int32 K = 0; K < N; ++K)
		{
			const double Q1 = FMath::Fmod(K * 0.6180339887 + 0.1, 1.0), Q2 = FMath::Fmod(K * 0.7548776662 + 0.3, 1.0), Q3 = FMath::Fmod(K * 0.5698402910 + 0.7, 1.0);
			const double Rc = 1.001 + 59.0 * Q1 * Q1, L = W.LOfR(Rc);
			const double E = std::exp(std::log(1.0e-5) * (1.0 - FMath::Fmod(Q2 * 2.0, 1.0)));
			double Beta;
			if (Q3 < 0.6) { Beta = Q2 < 0.5 ? 1.0 - E : FMath::Min(1.0 + E * (Rc - 1.0), Rc * 0.999); }
			else { Beta = Rc * (0.05 + 0.9 * Q2); }
			const double Sigma = Beta / Rc;
			const double CosChi = (Q3 < 0.85 ? -1.0 : 1.0) * FMath::Sqrt(FMath::Max(0.0, 1.0 - Sigma * Sigma));
			const FWormholeRay Ref = W.Look(L, CosChi), Tab = T.Look(W, L, CosChi);
			WrongSides += Ref.Side != Tab.Side ? 1 : 0;
			// dpsi / dchi by the quadratures either side.
			const double Chi = FMath::Acos(CosChi), D = 1.0e-6 * FMath::Max(FMath::Abs(1.0 - Beta), 1.0e-4) / Rc;
			const double Rate = FMath::Abs(W.Look(L, FMath::Cos(Chi + D)).Psi - W.Look(L, FMath::Cos(Chi - D)).Psi) / (2.0 * D);
			Worst = FMath::Max(Worst, FMath::Abs(Tab.Psi - Ref.Psi) / FMath::Max(Rate, 1.0e-12));
		}
		const double Arcmin = Worst * SlonkWormholeTestHelpers::WhDeg * 60.0;
		AddInfo(FString::Printf(TEXT("2a %.2f, W %.2f: tables built in %.2f s; %d rays, %d on the wrong side, the worst on-screen shift %.3f arcmin"), 2.0 * W.A, W.M * FWormholeMetric::WidthOverMass(), Built, N, WrongSides, Arcmin));
		TestEqual(TEXT("no ray on the wrong side"), WrongSides, 0);
		TestTrue(TEXT("no sky point more than half an arcminute off on the screen"), Arcmin < 0.5);
	}
	return true;
}

namespace SlonkWormholeTestHelpers
{
	/** A texture's bilinear filter along a row of N texels, clamped, at texture coordinate U (the GPU's arithmetic). */
	double WhFilterRow(const float* Row, int32 N, double U)
	{
		const double X = FMath::Clamp(U * N - 0.5, 0.0, (double)(N - 1));
		const int32 I = FMath::Min((int32)X, N - 2);
		const double T = X - I;
		return (1.0 - T) * Row[I] + T * Row[I + 1];
	}
	/** M_Wormhole's lookups (tools/planet_materials/wormhole_material.py: SlonkWhG, SlonkWhH, SlonkWhF), word for word in
	 *  their constants, through the filter, from the tables' textures as AWormholeMouth lays them out. */
	double WhShaderG(const FWormholeTables& T, double OneMinusB)
	{
		const double U = 1.0 - std::log(FMath::Max(OneMinusB, 1.0e-12)) / -16.11809565;
		return WhFilterRow(T.G.GetData(), FWormholeTables::N1, AWormholeMouth::TexU(U, 1024));
	}
	double WhShaderH(const FWormholeTables& T, double BMinusOne, double B)
	{
		if (B > 81.0) { return 3.14159265 + (WhFilterRow(T.H.GetData(), FWormholeTables::N1, AWormholeMouth::TexU(1.0, 1024)) - 3.14159265) * 81.0 / B; }
		const double U = (std::log(FMath::Max(BMinusOne, 1.0e-12)) + 16.11809565) / (4.38202663 + 16.11809565);
		return WhFilterRow(T.H.GetData(), FWormholeTables::N1, AWormholeMouth::TexU(U, 1024));
	}
	double WhShaderF(const FWormholeTables& T, double Sigma, double Zeta)
	{
		const double Us = FMath::Asin(FMath::Clamp(Sigma, 0.0, 1.0)) / 1.57079633;
		const double Uz = 1.0 - FMath::Sqrt(FMath::Max(0.0, (1.0 - FMath::Clamp(Zeta, 0.001, 1.0)) / 0.999));
		// The bilinear filter across the rows of 1 / r, then along them.
		const double Y = FMath::Clamp(AWormholeMouth::TexU(Uz, 64) * 64 - 0.5, 0.0, 63.0);
		const int32 J = FMath::Min((int32)Y, 62);
		const double Ty = Y - J;
		const double A0 = WhFilterRow(&T.F[J * 64], 64, AWormholeMouth::TexU(Us, 64)), A1 = WhFilterRow(&T.F[(J + 1) * 64], 64, AWormholeMouth::TexU(Us, 64));
		double F = (1.0 - Ty) * A0 + Ty * A1;
		// (Past the first row, the bending falling on as the far tail's, as the shader and the tables take it.)
		if (Zeta < 0.001)
		{
			const double Flat = FMath::Asin(FMath::Clamp(Sigma, 0.0, 1.0));
			F = Flat + (F - Flat) * FMath::Pow(FMath::Max(Zeta, 0.0) / 0.001, T.HTailPower);
		}
		return F;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWormholeShaderTablesTest, "Slonk.Wormhole.ShaderTables", SLONK_TEST_FLAGS)
bool FSlonkWormholeShaderTablesTest::RunTest(const FString& Parameters)
{
	// The lens's lookups, as the shader makes them from the textures, against the tables' own (which Slonk.Wormhole.Tables
	// holds to the quadratures): the same mappings, constants and texel centres, so the picture is the tested one.
	using namespace SlonkWormholeTestHelpers;
	FWormholeTables T;
	T.Build(FWormholeMetric::Interstellar());
	double Worst = 0.0;
	for (int32 K = 0; K < 400; ++K)
	{
		const double Q = (K + 0.5) / 400.0;
		const double OneMinusB = std::exp(std::log(1.0e-7) * (1.0 - Q));
		Worst = FMath::Max(Worst, FMath::Abs(WhShaderG(T, OneMinusB) - T.SweepThrough(1.0 - OneMinusB)) / FMath::Max(1.0, T.SweepThrough(1.0 - OneMinusB)));
		const double BMinusOne = std::exp(std::log(1.0e-7) + Q * (std::log(200.0) - std::log(1.0e-7)));
		Worst = FMath::Max(Worst, FMath::Abs(WhShaderH(T, BMinusOne, 1.0 + BMinusOne) - T.SweepBack(1.0 + BMinusOne)) / FMath::Max(1.0, T.SweepBack(1.0 + BMinusOne)));
		const double Sigma = FMath::Fmod(K * 0.6180339887, 1.0), Zeta = 0.0005 + FMath::Fmod(K * 0.7548776662, 1.0);
		Worst = FMath::Max(Worst, FMath::Abs(WhShaderF(T, Sigma, FMath::Min(Zeta, 1.0)) - T.SweepOut(Sigma, FMath::Min(Zeta, 1.0))) / FMath::Max(1.0, T.SweepOut(Sigma, FMath::Min(Zeta, 1.0))));
		// (And past the first row, cameras from a thousand to a million throat radii out, looking every way.)
		const double ZetaFar = std::exp(std::log(1.0e-6) + Q * (std::log(1.0e-3) - std::log(1.0e-6)));
		Worst = FMath::Max(Worst, FMath::Abs(WhShaderF(T, Sigma, ZetaFar) - T.SweepOut(Sigma, ZetaFar)) / FMath::Max(1.0, T.SweepOut(Sigma, ZetaFar)));
	}
	AddInfo(FString::Printf(TEXT("the shader's lookups against the tables': worst %.2e (relative)"), Worst));
	TestTrue(TEXT("the shader reads the tables as the CPU does, to 1e-6"), Worst < 1.0e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWormholeShaderFatesTest, "Slonk.Wormhole.ShaderFates", SLONK_TEST_FLAGS)
bool FSlonkWormholeShaderFatesTest::RunTest(const FString& Parameters)
{
	// A ray's way as the lens and the view from inside take it (unreal/Shaders/Wormhole.ush, SlonkWhFates), word for word over
	// the shader's lookups, against the tables' own Look from anywhere along the wormhole: out past mouth A, in the cylinder,
	// out past mouth B. (Where two ways share a pixel, at the disc's edge and the band inside, the pixel's size decides: here
	// a vanishing one, the rays clear of both.)
	using namespace SlonkWormholeTestHelpers;
	for (const FWormholeMetric& W : { FWormholeMetric::Dneg(1.0, 0.05), FWormholeMetric::Dneg(0.01, 0.43) })
	{
		FWormholeTables T;
		T.Build(W);
		const double A = W.HalfLength();
		double Worst = 0.0;
		int32 Wrong = 0, N = 0, Inside = 0, OnB = 0;
		for (int32 K = 0; K < 800; ++K)
		{
			const double Q1 = FMath::Fmod(K * 0.6180339887 + 0.1, 1.0), Q2 = FMath::Fmod(K * 0.7548776662 + 0.3, 1.0);
			// (A third of them from inside the cylinder, however short.)
			const double L = (K % 3 == 0) ? (Q1 * 2.0 - 1.0) * A * 0.999 : (Q1 * 2.0 - 1.0) * (A + 8.0);
			const double C = Q2 * 2.0 - 1.0, Sn = FMath::Sqrt(FMath::Max(0.0, 1.0 - C * C));
			double Psi, Side;
			if (FMath::Abs(L) > A)
			{
				const double S0 = L >= 0.0 ? 1.0 : -1.0, Rc = FMath::Max(W.R(L), 1.0), B = Rc * Sn;
				if (FMath::Abs(B - 1.0) < 0.01) { continue; }
				const double Fo = WhShaderF(T, Sn, 1.0 / Rc);
				if (C * S0 >= 0.0) { Psi = Fo; Side = S0; }
				else if (B < 1.0) { Psi = WhShaderG(T, FMath::Max(1.0 - B, 1.0e-7)) - Fo; Side = -S0; }
				else { Psi = WhShaderH(T, FMath::Max(B - 1.0, 1.0e-7), FMath::Max(B, 1.0 + 1.0e-7)) - Fo; Side = S0; }
				OnB += L < 0.0 ? 1 : 0;
			}
			else
			{
				if (FMath::Abs(C) < 0.02) { continue; }
				const double Fe = WhShaderF(T, Sn, 1.0), Tan = Sn / FMath::Max(FMath::Abs(C), 1.0e-6);
				if (C >= 0.0) { Psi = FMath::Min((A - L) * Tan, 1.0e4) + Fe; Side = 1.0; }
				else { Psi = FMath::Min((A + L) * Tan, 1.0e4) + Fe; Side = -1.0; }
				++Inside;
			}
			const FWormholeRay Ref = T.Look(W, L, C);
			++N;
			Wrong += (int32)Side != Ref.Side ? 1 : 0;
			Worst = FMath::Max(Worst, FMath::Abs(Psi - Ref.Psi) / FMath::Max(1.0, Ref.Psi));
		}
		AddInfo(FString::Printf(TEXT("2a %.2f: %d rays (%d in the cylinder, %d past mouth B): %d on the wrong side, the worst sweep off by %.2e (relative)"), 2.0 * A, N, Inside, OnB, Wrong, Worst));
		TestEqual(TEXT("every ray to the side the tables send it"), Wrong, 0);
		TestTrue(TEXT("every sweep the tables', to 1e-6"), Worst < 1.0e-6);
		TestTrue(TEXT("rays from inside the cylinder and past mouth B among them"), Inside > 100 && OnB > 100);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWormholeRingTest, "Slonk.Wormhole.Ring", SLONK_TEST_FLAGS)
bool FSlonkWormholeRingTest::RunTest(const FString& Parameters)
{
	using SlonkWormholeTestHelpers::WhDeg;
	// The disc and the Einstein ring where the report traced them, from 6.25 throat radii off the mouth's edge: for
	// Interstellar's wormhole 8.155 and 9.830 degrees, for an Ellis one 9.090 and 16.635.
	const FWormholeMetric W = FWormholeMetric::Interstellar(), El = FWormholeMetric::Ellis();
	const double Rc = W.R(W.A + 6.25), Re = El.R(6.25);
	TestTrue(TEXT("6.25 off Interstellar's mouth is 7.049 throat radii round"), FMath::IsNearlyEqual(Rc, 7.0494, 1.0e-3));
	TestTrue(TEXT("its disc 8.155 degrees across the radius"), FMath::IsNearlyEqual(FWormholeMetric::DiscRadius(Rc) * WhDeg, 8.1552, 1.0e-3));
	TestTrue(TEXT("its ring at 9.830 degrees"), FMath::IsNearlyEqual(W.RingRadius(Rc) * WhDeg, 9.8295, 5.0e-3));
	TestTrue(TEXT("the Ellis disc at 9.090 degrees"), FMath::IsNearlyEqual(FWormholeMetric::DiscRadius(Re) * WhDeg, 9.0903, 1.0e-3));
	TestTrue(TEXT("the Ellis ring at 16.635 degrees"), FMath::IsNearlyEqual(El.RingRadius(Re) * WhDeg, 16.635, 1.0e-2));
	// Farther off, the disc shrinks as 1 / D and the ring only as 1 / sqrt(D): seen from afar a wormhole with a lensing
	// mass is mostly its ring.
	double Last = 0.0;
	for (const double D : { 6.25, 25.0, 100.0, 400.0 })
	{
		const double R = W.R(W.A + D);
		const double Ratio = W.RingRadius(R) / FWormholeMetric::DiscRadius(R);
		AddInfo(FString::Printf(TEXT("D %.2f: disc %.4f deg, ring %.4f deg, ring / disc %.3f"), D, FWormholeMetric::DiscRadius(R) * WhDeg, W.RingRadius(R) * WhDeg, Ratio));
		TestTrue(FString::Printf(TEXT("the ring stands farther out of the disc at D %.0f"), D), Ratio > Last);
		Last = Ratio;
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWormholeGluingTest, "Slonk.Wormhole.Gluing", SLONK_TEST_FLAGS)
bool FSlonkWormholeGluingTest::RunTest(const FString& Parameters)
{
	const FVector F = FVector(0.3, -0.8, 0.52).GetSafeNormal();
	const FWormholeGlue Glue = FWormholeGlue::Straight(F);
	FRandomStream Rand(7);
	double Worst = 0.0, WorstDet = 0.0;
	for (int32 K = 0; K < 64; ++K)
	{
		const FVector NA = Rand.GetUnitVector();
		const FVector NB = Glue.AToB(NA);
		Worst = FMath::Max(Worst, (Glue.BToA(NB) - NA).Size());
		// Through and back is nothing at all.
		const FQuat There = Glue.FrameAToB(NA), Back = Glue.FrameBToA(NB);
		const FVector V = Rand.GetUnitVector();
		Worst = FMath::Max(Worst, (Back.RotateVector(There.RotateVector(V)) - V).Size());
		// Falling into A (along -NA) is climbing out of B (along +NB); a step along A's sphere is the mirrored step along B's.
		Worst = FMath::Max(Worst, (There.RotateVector(-NA) - NB).Size());
		const FVector Tan = FVector::CrossProduct(NA, V).GetSafeNormal();
		Worst = FMath::Max(Worst, (Glue.AToB((NA + 1.0e-6 * Tan).GetSafeNormal()) - (NB + 1.0e-6 * There.RotateVector(Tan))).Size() * 1.0e3);
		// A proper rotation: no hand becomes the other.
		const FVector X = There.RotateVector(FVector::XAxisVector), Y = There.RotateVector(FVector::YAxisVector), Z = There.RotateVector(FVector::ZAxisVector);
		WorstDet = FMath::Max(WorstDet, FMath::Abs(FVector::DotProduct(FVector::CrossProduct(X, Y), Z) - 1.0));
	}
	TestTrue(TEXT("the gluing undoes itself, falls in as it climbs out, and keeps the sphere's steps"), Worst < 1.0e-6);
	TestTrue(TEXT("crossing is a proper rotation (det +1)"), WorstDet < 1.0e-9);
	// Flown in along the line from A to B, out of B the same way: a straight run past the space between. And the sky seen
	// straight ahead through A is B's sky straight ahead.
	const FVector NIn = -F;
	TestTrue(TEXT("flown in along A to B, out of B the far side, heading on"), (Glue.AToB(NIn) - F).Size() < 1.0e-9 && (Glue.FrameAToB(NIn).RotateVector(F) - F).Size() < 1.0e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWormholeTidesTest, "Slonk.Wormhole.Tides", SLONK_TEST_FLAGS)
bool FSlonkWormholeTidesTest::RunTest(const FString& Parameters)
{
	// Interstellar's wormhole, a kilometre in radius: the sideways stretch is greatest where the cylinder flares, r''/r =
	// 1.159e-5 per square metre, so 10 m/s^2 across 2 m comes at 657 m/s, across a 300 m ship at 54 m/s.
	const FWormholeMetric W = FWormholeMetric::Interstellar();
	const double Rho = 1000.0;
	const double Curv = W.MaxCurvature() / (Rho * Rho);
	TestTrue(TEXT("the greatest curvature 1.159e-5 per square metre"), FMath::IsNearlyEqual(Curv, 1.1587e-5, 1.0e-8));
	const double V2 = FMath::Sqrt(10.0 / (Curv * 2.0)), V300 = FMath::Sqrt(10.0 / (Curv * 300.0));
	AddInfo(FString::Printf(TEXT("10 m/s^2 of stretch across 2 m at %.0f m/s, across 300 m at %.1f m/s"), V2, V300));
	TestTrue(TEXT("657 m/s across a body"), FMath::IsNearlyEqual(V2, 657.0, 1.5));
	TestTrue(TEXT("54 m/s across a 300 m ship"), FMath::IsNearlyEqual(V300, 53.7, 0.5));
	TestTrue(TEXT("the readout there is the stretch"), FMath::IsNearlyEqual(W.TideMs2(W.A + 1.0e-9, V300, 300.0, Rho), 10.0, 1.0e-3));
	TestTrue(TEXT("none along the cylinder"), W.TideMs2(0.0, 1000.0, 300.0, Rho) == 0.0);
	return true;
}

namespace SlonkWormholeTestHelpers
{
	/** A ship coasting from L0 on A's side toward the centre, impact parameter Beta, at one throat radius a second, flown
	 *  until it is past |LEnd| on either side heading out; how far round its direction swept (summed step by step). */
	/** How far apart two orientations are, by their quaternions' parts (either sign the same turn): fine to 1e-16, where
	 *  FQuat::AngularDistance's acos stops at about 2e-8. */
	double WhQuatOff(const FQuat& A, const FQuat& B)
	{
		const double D = FMath::Square(A.X - B.X) + FMath::Square(A.Y - B.Y) + FMath::Square(A.Z - B.Z) + FMath::Square(A.W - B.W);
		const double S = FMath::Square(A.X + B.X) + FMath::Square(A.Y + B.Y) + FMath::Square(A.Z + B.Z) + FMath::Square(A.W + B.W);
		return 2.0 * FMath::Sqrt(FMath::Min(D, S));
	}
	struct FWhFlight { FWormholeTransit T; double Swept = 0.0; double WorstSpeed = 0.0, WorstB = 0.0; int32 Steps = 0; };
	FWhFlight WhFly(const FWormholeMetric& W, double L0, double Beta, double LEnd, const FQuat& Q0 = FQuat::Identity)
	{
		FWhFlight F;
		const double R0 = W.R(L0), S = Beta / R0;
		F.T.L = L0;
		F.T.N = FVector::XAxisVector;
		F.T.VL = -FMath::Sqrt(FMath::Max(0.0, 1.0 - S * S));
		F.T.VT = FVector::YAxisVector * S;
		F.T.Q = Q0;
		for (int32 It = 0; It < 200000; ++It)
		{
			const FVector N0 = F.T.N;
			F.T.Step(W, 0.01);
			F.Swept += FMath::Acos(FMath::Clamp(FVector::DotProduct(N0, F.T.N), -1.0, 1.0));
			F.WorstSpeed = FMath::Max(F.WorstSpeed, FMath::Abs(F.T.Speed() - 1.0));
			F.WorstB = FMath::Max(F.WorstB, FMath::Abs(W.R(F.T.L) * F.T.VT.Size() - Beta));
			++F.Steps;
			if (FMath::Abs(F.T.L) > LEnd && F.T.L * F.T.VL > 0.0) { break; }
		}
		return F;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWormholeTransitTest, "Slonk.Wormhole.Transit", SLONK_TEST_FLAGS)
bool FSlonkWormholeTransitTest::RunTest(const FString& Parameters)
{
	using namespace SlonkWormholeTestHelpers;
	// A coasting ship goes as light does: through, its direction sweeps G - F - F (the sweeps from where it starts and
	// where it stops out to the sky left out); turned back, H - F - F; its speed and r |VT| kept all the way.
	const TArray<FWormholeMetric> Shapes = { FWormholeMetric::Dneg(1.0, 0.05), FWormholeMetric::Dneg(0.01, 0.43), FWormholeMetric::Ellis() };
	double WorstPsi = 0.0, WorstKept = 0.0, WorstNose = 0.0;
	int32 WrongSide = 0;
	for (const FWormholeMetric& W : Shapes)
	{
		for (const double Beta : { 0.0, 0.3, 0.7, 0.95, 1.2, 2.0, 5.0 })
		{
			// Its nose along its way, rolled a little: carried along with it, the nose stays along its way.
			const FQuat Q0 = FRotationMatrix::MakeFromXZ(FVector(-FMath::Sqrt(1.0 - FMath::Square(Beta / W.R(20.0))), Beta / W.R(20.0), 0.0), FVector(0.0, 0.3, 1.0)).ToQuat();
			const FWhFlight F = WhFly(W, 20.0, Beta, 20.0, Q0);
			const double R0 = W.R(20.0), R1 = W.R(F.T.L);
			const bool bThrough = Beta < 1.0;
			const double Want = (bThrough ? W.SweepThrough(Beta) : W.SweepBack(Beta)) - W.SweepOut(Beta, R0) - W.SweepOut(Beta, R1);
			WrongSide += (F.T.Side() == (bThrough ? -1 : 1)) ? 0 : 1;
			WorstPsi = FMath::Max(WorstPsi, FMath::Abs(F.Swept - Want));
			WorstKept = FMath::Max3(WorstKept, F.WorstSpeed, F.WorstB);
			const FVector Way = (F.T.VL * F.T.N + F.T.VT).GetSafeNormal();
			WorstNose = FMath::Max(WorstNose, FMath::Acos(FMath::Clamp(FVector::DotProduct(F.T.Q.GetForwardVector(), Way), -1.0, 1.0)));
			if (FMath::Abs(F.Swept - Want) > 1.0e-4) { AddInfo(FString::Printf(TEXT("shape a %.3f M %.3f, B %.2f: swept %.6f, the sweeps say %.6f"), W.A, W.M, Beta, F.Swept, Want)); }
		}
	}
	AddInfo(FString::Printf(TEXT("21 flights: worst sweep %.2e rad, speed and r|VT| kept to %.2e, the nose off its way by %.2e rad"), WorstPsi, WorstKept, WorstNose));
	TestEqual(TEXT("through under the throat's radius, turned back over it"), WrongSide, 0);
	TestTrue(TEXT("the ship's sweep is light's (within 1e-4 rad)"), WorstPsi < 1.0e-4);
	TestTrue(TEXT("its speed and r |VT| are kept (within 1e-7)"), WorstKept < 1.0e-7);
	TestTrue(TEXT("what it carries is carried along: its nose stays along its way (within 1e-5 rad)"), WorstNose < 1.0e-5);

	// Flown in along the line from A to B: out of B along it, heading on, turned not at all, wherever it is drawn.
	const FVector Fw = FVector(0.3, -0.8, 0.52).GetSafeNormal();
	const FWormholeGlue Glue = FWormholeGlue::Straight(Fw);
	const FWormholeMetric W = FWormholeMetric::Dneg(1.0, 0.05);
	const FQuat Q0 = FRotationMatrix::MakeFromXZ(Fw, FVector(0.2, 0.1, 1.0)).ToQuat();
	FWormholeTransit T = FWormholeTransit::From(W, Glue, 1, -20.0 * Fw, Fw, Q0);
	const FWormholeTransit T0 = T;
	for (int32 It = 0; It < 10000 && T.L > -W.LOfR(20.0); ++It) { T.Step(W, 0.01); }
	const double Run = (T.Pos(W, Glue, -1).GetSafeNormal() - Fw).Size() + (T.Vel(Glue, -1) - Fw).Size() + WhQuatOff(T.Rot(Glue, -1), Q0);
	AddInfo(FString::Printf(TEXT("a straight run: out of B %.3e from the line, its velocity and orientation off by that much in all"), Run));
	TestTrue(TEXT("a straight run comes out along the line, heading on, turned not at all"), Run < 1.0e-6);
	// Taken up again from B's side, the same state.
	const FWormholeTransit TB = FWormholeTransit::From(W, Glue, -1, T.Pos(W, Glue, -1), T.Vel(Glue, -1), T.Rot(Glue, -1));
	TestTrue(TEXT("taken up from B's side, the same state"), FMath::Abs(TB.L - T.L) < 1.0e-6 && (TB.N - T.N).Size() < 1.0e-9 && FMath::Abs(TB.VL - T.VL) < 1.0e-9 && (TB.VT - T.VT).Size() < 1.0e-9 && WhQuatOff(TB.Q, T.Q) < 1.0e-9);

	// There and back: off the line through A to B, turned round, the same time back: where it began, as it began.
	// (Aimed past the centre at half the throat's radius.)
	const FVector P0 = FVector(-0.9, 0.3, 0.2).GetSafeNormal(), Side0 = FVector::CrossProduct(P0, FVector::ZAxisVector).GetSafeNormal();
	const double Aim = 0.5 / W.R(W.LOfR(20.0));
	FWormholeTransit Off = FWormholeTransit::From(W, Glue, 1, 20.0 * P0, (-P0 * FMath::Sqrt(1.0 - Aim * Aim) + Side0 * Aim) * 0.8, FQuat(FVector(0.1, 0.7, 0.2).GetSafeNormal(), 0.9));
	const FWormholeTransit Start = Off;
	int32 Steps = 0;
	for (; Steps < 20000 && !(Off.L < -5.0 && Off.VL < 0.0); ++Steps) { Off.Step(W, 0.01); }
	const bool bWentThrough = Off.L < 0.0;
	Off.VL = -Off.VL; Off.VT = -Off.VT;
	for (int32 It = 0; It < Steps; ++It) { Off.Step(W, 0.01); }
	const double Back = FMath::Abs(Off.L - Start.L) + (Off.N - Start.N).Size() + WhQuatOff(Off.Q, Start.Q) + FMath::Abs(Off.VL + Start.VL) + (Off.VT + Start.VT).Size();
	AddInfo(FString::Printf(TEXT("there and back (%d steps each way): %.2e from where and how it began"), Steps, Back));
	TestTrue(TEXT("off the line it still went through"), bWentThrough);
	TestTrue(TEXT("there and back is where it began (within 1e-6)"), Back < 1.0e-6);

	// Where the two sides meet (L = 0, where r' = 0), a state drawn on either is the same through the glue.
	double Seam = 0.0;
	for (const FWormholeMetric& S : Shapes)
	{
		FWormholeTransit At = Start;
		At.L = 1.0e-12;
		const FQuat X = Glue.FrameAToB(At.N);
		Seam = FMath::Max(Seam, (At.Pos(S, Glue, -1) - Glue.AToB(At.Pos(S, Glue, 1))).Size());
		Seam = FMath::Max(Seam, (At.ImageVel(S, Glue, -1) - X.RotateVector(At.ImageVel(S, Glue, 1))).Size());
		Seam = FMath::Max(Seam, (At.Vel(Glue, -1) - X.RotateVector(At.Vel(Glue, 1))).Size());
		Seam = FMath::Max(Seam, WhQuatOff(At.Rot(Glue, -1), X * At.Rot(Glue, 1)));
	}
	TestTrue(TEXT("at the middle the two sides draw the same place, velocity and orientation"), Seam < 1.0e-9);

	// A camera on a boom: along the way its L, about it its direction turned by the arc over r.
	FWormholeTransit Ship;
	Ship.L = 3.0; Ship.N = FVector::XAxisVector;
	const FWormholeTransit Cam = Ship.Offset(W, FVector(-0.01, 0.002, 0.0));
	TestTrue(TEXT("a camera on a boom is carried with the ship"), FMath::IsNearlyEqual(Cam.L, 2.99, 1.0e-12) && FMath::IsNearlyEqual(FMath::Acos(Cam.N.X), 0.002 / W.R(3.0), 1.0e-9));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWormholeImagesTest, "Slonk.Wormhole.Images", SLONK_TEST_FLAGS)
bool FSlonkWormholeImagesTest::RunTest(const FString& Parameters)
{
	// The lens equation turned round: where a point of either sky shows to someone anywhere along the wormhole, and back
	// through Look the same point.
	FRandomStream Rand(11);
	double Worst = 0.0;
	int32 Tried = 0, Wrong = 0;
	for (const FWormholeMetric& W : { FWormholeMetric::Dneg(1.0, 0.05), FWormholeMetric::Dneg(0.01, 0.43) })
	{
		FWormholeTables T;
		T.Build(W);
		for (const double L : { 30.0, 5.0, 1.2, 0.3, -0.2, -3.0 })
		{
			for (int32 K = 0; K < 200; ++K)
			{
				const FVector N = Rand.GetUnitVector(), Sky = Rand.GetUnitVector();
				const int32 Side = (K & 1) ? 1 : -1;
				const FVector E = T.ImageDir(W, L, N, Side, Sky);
				const FWormholeRay Ray = T.Look(W, L, FVector::DotProduct(E, N));
				const double Psi = FMath::Acos(FMath::Clamp(FVector::DotProduct(N, Sky), -1.0, 1.0));
				// In the plane of N and the sky point, on its side of N.
				const FVector TanE = (E - FVector::DotProduct(E, N) * N).GetSafeNormal(), TanS = (Sky - FVector::DotProduct(Sky, N) * N).GetSafeNormal();
				const bool bPlane = Psi < 1.0e-6 || FVector::DotProduct(TanE, TanS) > 1.0 - 1.0e-9;
				++Tried;
				if (Ray.Side != Side || !bPlane) { ++Wrong; continue; }
				Worst = FMath::Max(Worst, FMath::Abs(Ray.Psi - Psi));
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d sky points: %d shown on the wrong side or out of their plane; the worst sweep off by %.2e rad"), Tried, Wrong, Worst));
	TestEqual(TEXT("each point's image looks back to its own sky"), Wrong, 0);
	TestTrue(TEXT("and to the point itself (within 1e-6 rad)"), Worst < 1.0e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWormholeEdgesTest, "Slonk.Wormhole.Edges", SLONK_TEST_FLAGS)
bool FSlonkWormholeEdgesTest::RunTest(const FString& Parameters)
{
	// A cylinder of no length: its two flares meet at the middle, curved most there, and the tides are felt there.
	const FWormholeMetric Z = FWormholeMetric::Dneg(0.0, 0.05);
	TestTrue(TEXT("no cylinder: curved most at the middle, where the tides are felt"),
		FMath::IsNearlyEqual(Z.DDR(0.0), 4.0 / (UE_DOUBLE_PI * UE_DOUBLE_PI * Z.M), 1.0e-9) && Z.TideMs2(0.0, 100.0, 300.0, 1000.0) > 0.0);
	// A long cylinder: a ray running along it all but sideways is traced across it (nothing bends there) to the far side,
	// sweeping as Look finds; a ray that never gets away is said to sweep endlessly, with no far tail laid on.
	const FWormholeMetric Long = FWormholeMetric::Dneg(10.0, 0.05);
	const FWormholeRay Tr = Long.Trace(3.0, -0.0001), Lk = Long.Look(3.0, -0.0001);
	AddInfo(FString::Printf(TEXT("along a cylinder 10 throat radii long from L 3, cos chi -0.0001: traced to side %d sweeping %.1f rad, Look side %d %.1f rad"), Tr.Side, Tr.Psi, Lk.Side, Lk.Psi));
	TestTrue(TEXT("along a long cylinder through to the far side, sweeping as Look says"), Tr.Side == -1 && Lk.Side == -1 && FMath::Abs(Tr.Psi - Lk.Psi) < 1.0e-3 * Lk.Psi);
	// The tables' grazing rays where the cylinder flares (their corner a ray along the throat itself, whose sweep has no
	// end): as the sweeps say, to a few percent.
	const FWormholeMetric I = FWormholeMetric::Interstellar();
	FWormholeTables TI;
	TI.Build(I);
	double Worst = 0.0;
	for (const double C : { 0.01, 0.02, 0.05, 0.1, 0.2 })
	{
		const FWormholeRay Ex = I.Look(I.A, C), Tb = TI.Look(I, I.A, C);
		const double Off = Ex.Side == Tb.Side ? FMath::Abs(Ex.Psi - Tb.Psi) / FMath::Max(Ex.Psi, 1.0) : 1.0;
		AddInfo(FString::Printf(TEXT("where Interstellar's cylinder flares, cos chi %.2f: the sweep %.4f rad, the tables' %.4f"), C, Ex.Psi, Tb.Psi));
		Worst = FMath::Max(Worst, Off);
	}
	TestTrue(TEXT("the tables' grazing rays by the throat as the sweeps say (within 5%)"), Worst < 0.05);
	// Ellis past H's table (B 81): its bending falls off as 1 / B^2, not a lensing mass's 1 / B.
	const FWormholeMetric E = FWormholeMetric::Ellis();
	FWormholeTables TE;
	TE.Build(E);
	double WorstE = 0.0;
	for (const double Bt : { 100.0, 162.0, 400.0 })
	{
		const double Ex = E.SweepBack(Bt) - UE_DOUBLE_PI, Tb = TE.SweepBack(Bt) - UE_DOUBLE_PI;
		WorstE = FMath::Max(WorstE, FMath::Abs(Tb - Ex) / FMath::Abs(Ex));
	}
	AddInfo(FString::Printf(TEXT("Ellis past its table: the bending off by %.1f%% at most"), WorstE * 100.0));
	TestTrue(TEXT("Ellis's bending past its table as the sweeps say (within 5%)"), WorstE < 0.05);
	// Square across the throat at the throat (Ellis's, at its middle): circling it for ever, by the sweeps and the tables.
	const FWormholeRay Ce = E.Look(0.0, 0.0), Ct = TE.Look(E, 0.0, 0.0);
	AddInfo(FString::Printf(TEXT("square across Ellis's throat at its middle: the sweep %.3g rad, the tables' %.3g"), Ce.Psi, Ct.Psi));
	TestTrue(TEXT("a ray square across the throat at the throat circles it for ever"), Ce.Psi >= 1.0e8 && Ct.Psi >= 1.0e8);
	// A million throat radii out (Dneg(1, 0.43)), looking square across: past the tables' first row (1000 radii) the
	// bending falls on toward nothing as the sweep's does, within 0.1 arcminute (held at the first row's, 1 arcminute off).
	const FWormholeMetric Dn = FWormholeMetric::Dneg(1.0, 0.43);
	FWormholeTables TD;
	TD.Build(Dn);
	double FarWorst = 0.0;
	for (const double Rfar : { 2.0e3, 3.0e4, 1.0e6 })
	{
		const double Lfar = Dn.LOfR(Rfar);
		const FWormholeRay Fe = Dn.Look(Lfar, 0.0), Ft = TD.Look(Dn, Lfar, 0.0);
		FarWorst = FMath::Max(FarWorst, Fe.Side == Ft.Side ? FMath::Abs(Fe.Psi - Ft.Psi) : 1.0);
	}
	AddInfo(FString::Printf(TEXT("from 2,000 to a million throat radii out, square across: the tables %.3f arcminutes off the sweep at most"), FMath::RadiansToDegrees(FarWorst) * 60.0));
	TestTrue(TEXT("far off, the tables' bending as the sweep's"), FMath::RadiansToDegrees(FarWorst) * 60.0 < 0.1);
	// At a long cylinder's ends exactly, all but sideways and heading in: the sweep as a hair inside the end, by the
	// sweeps and the tables (the tables' fell from 100,003 rad to 22,365 at the end).
	{
		FWormholeTables TL;
		TL.Build(Long);
		double EndWorst = 0.0;
		for (const int32 Sg : { 1, -1 })
		{
			const double La = Sg * Long.HalfLength(), Lin = Sg * (Long.HalfLength() - 1.0e-9), C = -Sg * 0.0001;
			const FWormholeRay E0 = Long.Look(La, C), E1 = Long.Look(Lin, C), T0 = TL.Look(Long, La, C), T1 = TL.Look(Long, Lin, C);
			EndWorst = FMath::Max(EndWorst, FMath::Max(FMath::Abs(E0.Psi - E1.Psi) / E1.Psi, FMath::Abs(T0.Psi - T1.Psi) / T1.Psi));
			EndWorst = FMath::Max(EndWorst, (E0.Side == E1.Side && T0.Side == T1.Side && E0.Side == T0.Side) ? 0.0 : 1.0);
			AddInfo(FString::Printf(TEXT("at the cylinder's %s end, heading in all but sideways: the sweep %.1f rad there, %.1f a hair inside; the tables' %.1f, %.1f"), Sg > 0 ? TEXT("A") : TEXT("B"), E0.Psi, E1.Psi, T0.Psi, T1.Psi));
		}
		TestTrue(TEXT("a long cylinder's ends swept as a hair inside them"), EndWorst < 1.0e-3);
	}
	return true;
}

#endif
