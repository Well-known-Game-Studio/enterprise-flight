// Slonk - a wormhole's shape and the paths of light through it (Wormhole.h).

#include "Wormhole.h"

#include "Async/ParallelFor.h"
#include <cmath>

namespace
{
	// Gauss-Kronrod 7-15 (QUADPACK's nodes and weights): the 15 points' nodes, from the outside in, and weights, and the
	// weights of the 7-point Gauss rule on the odd ones and the centre.
	const double WhGKX[8] = { 0.991455371120812639206854697526329, 0.949107912342758524526189684047851, 0.864864423359769072789712788640926,
		0.741531185599394439863864773280788, 0.586087235467691130294144845693013, 0.405845151377397166906606412076961,
		0.207784955007898467600689403773245, 0.0 };
	const double WhGKW[8] = { 0.022935322010529224963732008058970, 0.063092092629978553290700663189204, 0.104790010322250183839876322541518,
		0.140653259715525918745189590510238, 0.169004726639267902826583426598550, 0.190350578064785409913256402421014,
		0.204432940075298892414161999234649, 0.209482141084727828012999174891714 };
	const double WhGGW[4] = { 0.129484966168869693270611432679082, 0.279705391489276667901467771423780, 0.381830050505118944950369775488975,
		0.417959183673469387755102040816327 };

	/** The integral of Fn over [Lo, Hi], halving where the Kronrod and Gauss sums differ by more than Tol. */
	template <typename FnT>
	double WormholeIntegrate(const FnT& Fn, double Lo, double Hi, double Tol, int32 Depth = 0)
	{
		const double C = 0.5 * (Lo + Hi), Hw = 0.5 * (Hi - Lo);
		const double FC = Fn(C);
		double K = WhGKW[7] * FC, G = WhGGW[3] * FC;
		for (int32 i = 0; i < 7; ++i)
		{
			const double X = WhGKX[i] * Hw;
			const double S = Fn(C - X) + Fn(C + X);
			K += WhGKW[i] * S;
			if (i & 1) { G += WhGGW[i >> 1] * S; }
		}
		K *= Hw;
		G *= Hw;
		if (FMath::Abs(K - G) <= Tol || Depth >= 50 || Hw < 1.0e-16) { return K; }
		const double Half = FMath::Max(0.5 * Tol, 1.0e-15);
		return WormholeIntegrate(Fn, Lo, C, Half, Depth + 1) + WormholeIntegrate(Fn, C, Hi, Half, Depth + 1);
	}

	/** The Dneg flare's rise over its lensing mass at x = 2 (|l| - a) / (pi M): x atan x - ln(1 + x^2) / 2. */
	double WormholeRise(double X) { return X * FMath::Atan(X) - 0.5 * std::log1p(X * X); }

	/** Its inverse: the x at which the flare has risen Q lensing masses (Newton's method on a convex rising curve). */
	double WormholeXOfRise(double Q)
	{
		if (Q <= 0.0) { return 0.0; }
		double X = Q < 1.5 ? FMath::Sqrt(2.0 * Q) * (1.0 + Q / 6.0) : (2.0 / UE_DOUBLE_PI) * (Q + 1.0 + std::log(FMath::Max(1.0, (2.0 / UE_DOUBLE_PI) * (Q + 1.0))));
		for (int32 It = 0; It < 80; ++It)
		{
			const double At = FMath::Atan(X);
			double Xn = X - (WormholeRise(X) - Q) / FMath::Max(At, 1.0e-300);
			if (Xn <= 0.0) { Xn = 0.5 * X; }
			const bool bDone = FMath::Abs(Xn - X) <= 1.0e-15 * X;
			X = Xn;
			if (bDone) { break; }
		}
		return X;
	}

	/** The integrals' tolerance (radians): far finer than a pixel, coarse enough to stay fast. */
	constexpr double WhTol = 1.0e-11;
}

double FWormholeMetric::WidthOverMass()
{
	const double C = UE_DOUBLE_PI / (2.0 * UE_DOUBLE_SQRT_2);
	return C * FMath::Tan(C) + std::log(FMath::Cos(C));
}

FWormholeMetric FWormholeMetric::Dneg(double TwoA, double Width)
{
	FWormholeMetric W;
	W.Shape = EWormholeShape::Dneg;
	W.A = FMath::Max(0.5 * TwoA, 0.0);
	W.M = FMath::Max(Width / WidthOverMass(), 1.0e-9);
	return W;
}

FWormholeMetric FWormholeMetric::Ellis()
{
	FWormholeMetric W;
	W.Shape = EWormholeShape::Ellis;
	W.A = 0.0;
	W.M = 0.0;
	return W;
}

double FWormholeMetric::R(double L) const
{
	if (Shape == EWormholeShape::Ellis) { return FMath::Sqrt(L * L + 1.0); }
	const double Al = FMath::Abs(L);
	if (Al <= A) { return 1.0; }
	return 1.0 + M * WormholeRise(2.0 * (Al - A) / (UE_DOUBLE_PI * M));
}

double FWormholeMetric::DR(double L) const
{
	if (Shape == EWormholeShape::Ellis) { return L / FMath::Sqrt(L * L + 1.0); }
	const double Al = FMath::Abs(L);
	if (Al <= A) { return 0.0; }
	return (L > 0.0 ? 1.0 : -1.0) * (2.0 / UE_DOUBLE_PI) * FMath::Atan(2.0 * (Al - A) / (UE_DOUBLE_PI * M));
}

double FWormholeMetric::DDR(double L) const
{
	if (Shape == EWormholeShape::Ellis) { const double R2 = L * L + 1.0; return 1.0 / (R2 * FMath::Sqrt(R2)); }
	const double Al = FMath::Abs(L);
	// (Flat along a cylinder of some length; with none, the two flares meet at the middle, curved most there.)
	if (A > 0.0 && Al <= A) { return 0.0; }
	const double X = 2.0 * (Al - A) / (UE_DOUBLE_PI * M);
	return 4.0 / (UE_DOUBLE_PI * UE_DOUBLE_PI * M) / (1.0 + X * X);
}

double FWormholeMetric::LOfR(double Rad) const
{
	if (Rad <= 1.0) { return HalfLength(); }
	if (Shape == EWormholeShape::Ellis) { return FMath::Sqrt((Rad - 1.0) * (Rad + 1.0)); }
	return A + 0.5 * UE_DOUBLE_PI * M * WormholeXOfRise((Rad - 1.0) / M);
}

double FWormholeMetric::SlopeAtExcess(double Excess) const
{
	if (Excess <= 0.0) { return 0.0; }
	if (Shape == EWormholeShape::Ellis) { return FMath::Sqrt(Excess * (Excess + 2.0)) / (1.0 + Excess); }
	return (2.0 / UE_DOUBLE_PI) * FMath::Atan(WormholeXOfRise(Excess / M));
}

double FWormholeMetric::EmbeddingZ(double L) const
{
	const double Al = FMath::Abs(L), Cyl = FMath::Min(Al, HalfLength());
	double Z = Cyl;
	if (Al > Cyl)
	{
		Z += WormholeIntegrate([this](double X) { const double D = DR(X); return FMath::Sqrt(FMath::Max(0.0, 1.0 - D * D)); }, Cyl, Al, 1.0e-10);
	}
	return L < 0.0 ? -Z : Z;
}

double FWormholeMetric::SweepOut(double B, double RCam) const
{
	// Over the flat-space angle theta = arccos(B / r) the sweep is the integral of 1 / r' from the camera's theta to
	// pi / 2 (where r is infinite and r' is 1): with theta = theta0 + s^2 the start's 1 / sqrt (the mouth's edge,
	// where r' = 0) is no singularity either. r - 1 is formed from differences of sines, not of r and 1, so it keeps
	// its digits however near the edge the ray runs.
	if (B <= 0.0) { return 0.0; }
	const double R0 = FMath::Max(RCam, 1.0);
	// (A ray along the throat's circle itself, its turning point where r' is 0: it circles there for ever, the sweep
	// endless (the integral's log divergence, which the quadrature would cut off at its tolerance).)
	if (B >= 1.0 && R0 <= 1.0) { return 1.0e9; }
	const double Bc = FMath::Min(B, R0);
	const double Theta0 = FMath::Atan2(FMath::Sqrt(FMath::Max(0.0, (R0 - Bc) * (R0 + Bc))), Bc);
	const double Lead = Bc * (R0 - 1.0) / R0;
	const double Span = 0.5 * UE_DOUBLE_PI - Theta0;
	if (Span <= 0.0) { return 0.0; }
	auto Fn = [this, Theta0, Lead](double S)
	{
		const double S2 = S * S;
		const double Theta = Theta0 + S2;
		const double CosT = FMath::Cos(Theta);
		if (CosT <= 0.0) { return 2.0 * S; }
		const double Excess = (Lead + 2.0 * FMath::Sin(Theta0 + 0.5 * S2) * FMath::Sin(0.5 * S2)) / CosT;
		const double Slope = SlopeAtExcess(Excess);
		return Slope > 0.0 ? 2.0 * S / Slope : 0.0;
	};
	return WormholeIntegrate(Fn, 0.0, FMath::Sqrt(Span), WhTol);
}

double FWormholeMetric::SweepThrough(double B) const
{
	if (B <= 0.0) { return 0.0; }
	if (B >= 1.0) { return 1.0e9; }
	// Along the cylinder r = 1, so the ray sweeps tan chi over its length; then out of each mouth.
	const double Cyl = 2.0 * HalfLength() * B / FMath::Sqrt((1.0 - B) * (1.0 + B));
	return Cyl + 2.0 * SweepOut(B, 1.0);
}

double FWormholeMetric::SweepBack(double B) const
{
	if (B <= 1.0) { return 1.0e9; }
	return 2.0 * SweepOut(B, B);
}

FWormholeRay FWormholeMetric::Look(double L, double CosChi) const
{
	const double C = FMath::Clamp(CosChi, -1.0, 1.0);
	const double SinChi = FMath::Sqrt(FMath::Max(0.0, (1.0 - C) * (1.0 + C)));
	const double Half = HalfLength();
	FWormholeRay Out;
	// (Its ends with it: at an end exactly, a ray heading in runs the cylinder's length as it does a hair inside, which
	// the outside's G - F, its G held at B just under 1, read as a fifth as long.)
	if (FMath::Abs(L) <= Half)
	{
		// Inside the cylinder: out by the end it heads for, sweeping tan chi a throat radius on the way.
		const bool bUp = C >= 0.0;
		const double Dist = bUp ? Half - L : Half + L;
		Out.Side = bUp ? 1 : -1;
		Out.Psi = (FMath::Abs(C) > 0.0 ? Dist * SinChi / FMath::Abs(C) : 1.0e9) + SweepOut(SinChi, 1.0);
		return Out;
	}
	const int32 S0 = L >= 0.0 ? 1 : -1;
	const double Rc = R(L), B = Rc * SinChi;
	const double Away = C * S0;
	const double F = SweepOut(B, Rc);
	if (Away >= 0.0) { Out.Side = S0; Out.Psi = F; }
	else if (B < 1.0) { Out.Side = -S0; Out.Psi = SweepThrough(B) - F; }
	else { Out.Side = S0; Out.Psi = SweepBack(B) - F; }
	return Out;
}

FWormholeRay FWormholeMetric::Trace(double L, double CosChi, double FarL) const
{
	const double C = FMath::Clamp(CosChi, -1.0, 1.0);
	const double Rc = R(L);
	const double B = Rc * FMath::Sqrt(FMath::Max(0.0, (1.0 - C) * (1.0 + C)));
	double Lp = L, P = C, Psi = 0.0;
	auto Deriv = [this, B](double L_, double P_, double& DL, double& DPsi, double& DP)
	{
		const double Rr = R(L_);
		DL = P_;
		DPsi = B / (Rr * Rr);
		DP = B * B * DR(L_) / (Rr * Rr * Rr);
	};
	const double Half = HalfLength();
	bool bEscaped = false;
	// (What the cylinder sweeps, kept apart: the guard against a ray caught round the throat counts the integrated sweep
	// alone, so a long cylinder's many turns do not stop a ray that does get through.)
	double PsiAlong = 0.0;
	for (int32 It = 0; It < 50000000; ++It)
	{
		if (FMath::Abs(Lp) > FarL && Lp * P > 0.0) { bEscaped = true; break; }
		// (Along the cylinder, r = 1 and nothing bends: across it to the end it heads for at once, sweeping B a unit of L.)
		if (Half > 0.0 && FMath::Abs(Lp) < Half && FMath::Abs(P) > 1.0e-12)
		{
			const double End = P > 0.0 ? Half : -Half;
			PsiAlong += B * (End - Lp) / P;
			Lp = End + (P > 0.0 ? 1.0e-12 : -1.0e-12);
			continue;
		}
		const double Rr = R(Lp);
		double H = FMath::Clamp(0.002 * Rr, 2.0e-4, 2.0);
		// (Finer over a Dneg flare's onset, where r'' jumps and changes over a lensing mass.)
		if (Shape == EWormholeShape::Dneg && FMath::Abs(FMath::Abs(Lp) - Half) < 20.0 * M + 0.01) { H = FMath::Min(H, FMath::Max(0.05 * M, 2.0e-5)); }
		double K1L, K1S, K1P, K2L, K2S, K2P, K3L, K3S, K3P, K4L, K4S, K4P;
		Deriv(Lp, P, K1L, K1S, K1P);
		Deriv(Lp + 0.5 * H * K1L, P + 0.5 * H * K1P, K2L, K2S, K2P);
		Deriv(Lp + 0.5 * H * K2L, P + 0.5 * H * K2P, K3L, K3S, K3P);
		Deriv(Lp + H * K3L, P + H * K3P, K4L, K4S, K4P);
		Lp += H / 6.0 * (K1L + 2.0 * K2L + 2.0 * K3L + K4L);
		Psi += H / 6.0 * (K1S + 2.0 * K2S + 2.0 * K3S + K4S);
		P += H / 6.0 * (K1P + 2.0 * K2P + 2.0 * K3P + K4P);
		// Kept on the null cone, p^2 + B^2 / r^2 = 1, its sign kept (except at a turning point, where it changes).
		const double R2 = R(Lp), Q = 1.0 - B * B / (R2 * R2);
		if (Q > 0.0 && FMath::Abs(P) > 1.0e-3) { P = (P >= 0.0 ? 1.0 : -1.0) * FMath::Sqrt(Q); }
		if (Psi > 300.0) { break; }
	}
	// Never got away (round the throat endlessly, or along a cylinder it barely runs along): no tail, an endless sweep, as
	// Look gives such a ray.
	if (!bEscaped)
	{
		FWormholeRay Stuck;
		Stuck.Side = Lp > 0.0 ? 1 : -1;
		Stuck.Psi = 1.0e9;
		return Stuck;
	}
	Psi += PsiAlong;
	// The rest of the way out, as in flat space (with r' = 1 - M / r's first correction).
	const double Rf = R(Lp);
	const double Tail = FMath::Asin(FMath::Min(1.0, B / Rf));
	const double Corr = B > 0.0 ? (1.0 / FMath::Max(FMath::Abs(DR(Lp)), 1.0e-9) - 1.0) * Rf * (1.0 - FMath::Sqrt(FMath::Max(0.0, 1.0 - (B / Rf) * (B / Rf)))) / B : 0.0;
	FWormholeRay Out;
	Out.Side = Lp > 0.0 ? 1 : -1;
	Out.Psi = Psi + Tail + Corr;
	return Out;
}

double FWormholeMetric::RingRadius(double RCam) const
{
	if (RCam <= 1.0 + 1.0e-9) { return 0.0; }
	// The rays turned back sweep from infinity (B just over 1) down toward a half turn as they graze wider: bisect, in
	// log(B - 1), for the one that sweeps exactly pi.
	auto Swept = [this, RCam](double B) { return SweepBack(B) - SweepOut(B, RCam); };
	double Lo = std::log(1.0e-12), Hi = std::log(RCam * (1.0 - 1.0e-12) - 1.0);
	if (Swept(1.0 + std::exp(Hi)) >= UE_DOUBLE_PI) { return 0.0; }
	for (int32 It = 0; It < 80; ++It)
	{
		const double Mid = 0.5 * (Lo + Hi);
		(Swept(1.0 + std::exp(Mid)) > UE_DOUBLE_PI ? Lo : Hi) = Mid;
	}
	const double B = 1.0 + std::exp(0.5 * (Lo + Hi));
	return FMath::Asin(FMath::Clamp(B / RCam, 0.0, 1.0));
}

double FWormholeMetric::TideMs2(double L, double SpeedMs, double LengthM, double RhoM) const
{
	const double C = 299792458.0;
	const double Beta2 = FMath::Min((SpeedMs * SpeedMs) / (C * C), 0.999999);
	const double Gamma2 = 1.0 / (1.0 - Beta2);
	const double Curv = FMath::Abs(DDR(L)) / R(L) / (RhoM * RhoM);
	return Gamma2 * SpeedMs * SpeedMs * Curv * LengthM;
}

double FWormholeMetric::MaxCurvature() const
{
	if (Shape == EWormholeShape::Ellis) { return 1.0; }
	return 4.0 / (UE_DOUBLE_PI * UE_DOUBLE_PI * M);
}

// ---- The tables ----

namespace
{
	const double WhLg0 = std::log(1.0e-7);
	const double WhLg1 = std::log(80.0);

	double WhLerp1(const TArray<float>& T, double U)
	{
		const double X = FMath::Clamp(U, 0.0, 1.0) * (T.Num() - 1);
		const int32 I = FMath::Min((int32)X, T.Num() - 2);
		const double F = X - I;
		return (1.0 - F) * T[I] + F * T[I + 1];
	}
}

double FWormholeTables::BetaG(double U) { return 1.0 - std::exp(WhLg0 * (1.0 - U)); }
double FWormholeTables::UOfBetaG(double Beta) { return 1.0 - std::log(FMath::Max(1.0 - Beta, 1.0e-12)) / WhLg0; }
double FWormholeTables::BetaH(double U) { return 1.0 + std::exp(WhLg0 + (WhLg1 - WhLg0) * U); }
double FWormholeTables::UOfBetaH(double Beta) { return (std::log(FMath::Max(Beta - 1.0, 1.0e-12)) - WhLg0) / (WhLg1 - WhLg0); }
double FWormholeTables::SigmaF(double U) { return FMath::Sin(U * 0.5 * UE_DOUBLE_PI); }
double FWormholeTables::UOfSigmaF(double Sigma) { return FMath::Asin(FMath::Clamp(Sigma, 0.0, 1.0)) / (0.5 * UE_DOUBLE_PI); }
double FWormholeTables::ZetaF(double U) { return 1.0 - 0.999 * (1.0 - U) * (1.0 - U); }
double FWormholeTables::UOfZetaF(double Zeta) { return 1.0 - FMath::Sqrt(FMath::Max(0.0, (1.0 - Zeta) / 0.999)); }

void FWormholeTables::Build(const FWormholeMetric& W)
{
	G.SetNumZeroed(N1);
	H.SetNumZeroed(N1);
	F.SetNumZeroed(NS * NZ);
	ParallelFor(N1, [this, &W](int32 I)
	{
		const double U = (double)I / (N1 - 1);
		G[I] = (float)W.SweepThrough(BetaG(U));
		H[I] = (float)W.SweepBack(BetaH(U));
	});
	ParallelFor(NS * NZ, [this, &W](int32 K)
	{
		const int32 Iz = K / NS, Js = K % NS;
		if (Iz == NZ - 1 && Js == NS - 1) { return; }
		const double Rc = 1.0 / ZetaF((double)Iz / (NZ - 1));
		F[K] = (float)W.SweepOut(SigmaF((double)Js / (NS - 1)) * Rc, Rc);
	});
	// (Its corner is a ray along the throat itself, whose sweep has no end: set so the last cell's lookups along the throat
	// are right at its middle, rather than reaching toward an endless value and spoiling the grazing rays beside it.)
	const double SigMid = SigmaF((NS - 1.5) / (NS - 1));
	F[(NZ - 1) * NS + NS - 1] = (float)(2.0 * W.SweepOut(SigMid, 1.0) - (double)F[(NZ - 1) * NS + NS - 2]);
	HTailPower = W.Shape == EWormholeShape::Ellis ? 2.0 : 1.0;
}

double FWormholeTables::SweepThrough(double Beta) const
{
	return Beta <= 0.0 ? 0.0 : WhLerp1(G, UOfBetaG(Beta));
}

double FWormholeTables::SweepBack(double Beta) const
{
	const double BetaMax = BetaH(1.0);
	if (Beta > BetaMax)
	{
		// Beyond the table, far from the throat: what is left of the bending falls off as 1 / B (a lensing mass's), as
		// 1 / B^2 for Ellis.
		return UE_DOUBLE_PI + (H.Last() - UE_DOUBLE_PI) * FMath::Pow(BetaMax / Beta, HTailPower);
	}
	return WhLerp1(H, UOfBetaH(Beta));
}

double FWormholeTables::SweepOut(double Sigma, double Zeta) const
{
	// (Past the table's first row, a camera more than 1000 throat radii out: the bending over the flat sweep asin(sigma)
	// falls on toward nothing with the throat's size as seen, as the far tail does (HTailPower), rather than held at the
	// first row's.)
	if (Zeta < 0.001)
	{
		const double Flat = FMath::Asin(FMath::Clamp(Sigma, 0.0, 1.0));
		return Flat + (SweepOut(Sigma, 0.001) - Flat) * FMath::Pow(FMath::Max(Zeta, 0.0) / 0.001, HTailPower);
	}
	const double X = FMath::Clamp(UOfSigmaF(Sigma), 0.0, 1.0) * (NS - 1);
	const double Y = FMath::Clamp(UOfZetaF(FMath::Clamp(Zeta, 0.001, 1.0)), 0.0, 1.0) * (NZ - 1);
	const int32 J = FMath::Min((int32)X, NS - 2), I = FMath::Min((int32)Y, NZ - 2);
	const double Tx = X - J, Ty = Y - I;
	const double A0 = (1.0 - Tx) * F[I * NS + J] + Tx * F[I * NS + J + 1];
	const double A1 = (1.0 - Tx) * F[(I + 1) * NS + J] + Tx * F[(I + 1) * NS + J + 1];
	return (1.0 - Ty) * A0 + Ty * A1;
}

FWormholeRay FWormholeTables::Look(const FWormholeMetric& W, double L, double CosChi) const
{
	const double C = FMath::Clamp(CosChi, -1.0, 1.0);
	const double SinChi = FMath::Sqrt(FMath::Max(0.0, (1.0 - C) * (1.0 + C)));
	const double Half = W.HalfLength();
	FWormholeRay Out;
	// (Its ends with it: at an end exactly, a ray heading in runs the cylinder's length as it does a hair inside, which
	// the outside's G - F, its G held at B just under 1, read as a fifth as long.)
	if (FMath::Abs(L) <= Half)
	{
		const bool bUp = C >= 0.0;
		const double Dist = bUp ? Half - L : Half + L;
		Out.Side = bUp ? 1 : -1;
		Out.Psi = (FMath::Abs(C) > 0.0 ? Dist * SinChi / FMath::Abs(C) : 1.0e9) + SweepOut(SinChi, 1.0);
		return Out;
	}
	const int32 S0 = L >= 0.0 ? 1 : -1;
	const double Rc = W.R(L), B = Rc * SinChi;
	// (Square across the throat itself: circling it for ever, as the exact sweep does.)
	if (C == 0.0 && Rc <= 1.0) { Out.Side = S0; Out.Psi = 1.0e9; return Out; }
	const double Fo = SweepOut(SinChi, 1.0 / Rc);
	if (C * S0 >= 0.0) { Out.Side = S0; Out.Psi = Fo; }
	else if (B < 1.0) { Out.Side = -S0; Out.Psi = SweepThrough(B) - Fo; }
	else { Out.Side = S0; Out.Psi = SweepBack(B) - Fo; }
	return Out;
}

FVector FWormholeTables::ImageDir(const FWormholeMetric& W, double L, const FVector& N, int32 Side, const FVector& SkyN) const
{
	const FVector Nn = N.GetSafeNormal();
	const FVector Sky = SkyN.GetSafeNormal();
	const double Psi = FMath::Acos(FMath::Clamp(FVector::DotProduct(Nn, Sky), -1.0, 1.0));
	FVector Tan = Sky - FVector::DotProduct(Sky, Nn) * Nn;
	if (Tan.SizeSquared() < 1.0e-20) { Tan = FVector::CrossProduct(Nn, FMath::Abs(Nn.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector); }
	Tan = Tan.GetSafeNormal();
	// By u = cos chi x Sgn (Sgn: +1 inside the cylinder, else the side the camera is on): the rays to Sgn's sky have u from
	// the edge up to 1 (the sweep falling from endless to none), the rays to the other from -1 up to the edge (rising).
	const bool bInside = FMath::Abs(L) < W.HalfLength();
	const int32 Sgn = bInside ? 1 : (L >= 0.0 ? 1 : -1);
	const double Rc = W.R(L);
	const double Edge = bInside ? 0.0 : -FMath::Sqrt(FMath::Max(0.0, 1.0 - 1.0 / (Rc * Rc)));
	const bool bOwn = (Side >= 0 ? 1 : -1) == Sgn;
	double Lo = bOwn ? Edge : -1.0, Hi = bOwn ? 1.0 : Edge;
	for (int32 It = 0; It < 64; ++It)
	{
		const double Mid = 0.5 * (Lo + Hi);
		const double P = Look(W, L, Mid * Sgn).Psi;
		// Own side: the sweep falls as u rises; the other: it rises.
		if ((P > Psi) == bOwn) { Lo = Mid; } else { Hi = Mid; }
	}
	const double C = FMath::Clamp(0.5 * (Lo + Hi) * Sgn, -1.0, 1.0);
	return C * Nn + FMath::Sqrt(FMath::Max(0.0, 1.0 - C * C)) * Tan;
}

// ---- The gluing ----

FWormholeGlue FWormholeGlue::Straight(const FVector& AToB)
{
	FWormholeGlue G;
	G.Rot = FQuat(AToB.GetSafeNormal(), UE_DOUBLE_PI);
	return G;
}

FQuat FWormholeGlue::FrameAToB(const FVector& NA) const
{
	return Rot * FQuat(NA.GetSafeNormal(), UE_DOUBLE_PI);
}

FQuat FWormholeGlue::FrameBToA(const FVector& NB) const
{
	return Rot.Inverse() * FQuat(NB.GetSafeNormal(), UE_DOUBLE_PI);
}

// ---- Flying through ----

FWormholeTransit FWormholeTransit::From(const FWormholeMetric& W, const FWormholeGlue& G, int32 Side, const FVector& Pos, const FVector& Vel, const FQuat& Rot)
{
	FWormholeTransit T;
	const double Rad = FMath::Max(Pos.Size(), 1.0);
	const FVector Dir = Pos.IsNearlyZero() ? FVector::XAxisVector : Pos.GetSafeNormal();
	T.N = Side >= 0 ? Dir : G.BToA(Dir);
	T.L = (Side >= 0 ? 1.0 : -1.0) * FMath::Max(W.LOfR(Rad), 1.0e-9);
	const FQuat F = T.Frame(G, Side);
	const FVector V = F.UnrotateVector(Vel);
	T.VL = FVector::DotProduct(V, T.N);
	T.VT = V - T.VL * T.N;
	T.Q = F.Inverse() * Rot;
	return T;
}

FVector FWormholeTransit::ImageVel(const FWormholeMetric& W, const FWormholeGlue& G, int32 OnSide) const
{
	// About A, d(r N)/dt = r' VL N + VT; about B the same through the glue, r' taken on the side it is drawn on.
	const double Rp = W.DR(FMath::Abs(L)) * (Side() == (OnSide >= 0 ? 1 : -1) ? 1.0 : -1.0);
	return Frame(G, OnSide).RotateVector(Rp * VL * N + VT);
}

void FWormholeTransit::Step(const FWormholeMetric& W, double Dt, const FVector& Accel)
{
	if (Dt <= 0.0) { return; }
	const double Half = W.HalfLength();
	const double Sp = FMath::Max(Speed(), 1.0e-12);
	// The longest stride: a fiftieth of the radius, finer where a Dneg flare starts (r'' jumps there and fades over M).
	auto Stride = [&](double Lx)
	{
		double S = 0.02 * W.R(Lx);
		if (W.Shape == EWormholeShape::Dneg && FMath::Abs(FMath::Abs(Lx) - Half) < 20.0 * W.M + 0.01) { S = FMath::Min(S, FMath::Max(0.25 * W.M, 1.0e-4)); }
		return S;
	};
	const FVector AN = Accel;
	// d/dt of (L, N, VL, VT): L' = VL, N' = VT / r, VL' = (r'/r) VT^2 + a.N, VT' = -(r'/r) VL VT - (VT^2 / r) N + a's part about.
	struct FS { double L; FVector N; double VL; FVector VT; };
	auto Deriv = [&](const FS& S)
	{
		const double Rr = W.R(S.L), Rp = W.DR(S.L);
		const double VT2 = S.VT.SizeSquared();
		const double AL = FVector::DotProduct(AN, S.N);
		FS D;
		D.L = S.VL;
		D.N = S.VT / Rr;
		D.VL = Rp / Rr * VT2 + AL;
		D.VT = -(Rp / Rr) * S.VL * S.VT - (VT2 / Rr) * S.N + (AN - AL * S.N);
		return D;
	};
	auto Add = [](const FS& S, const FS& D, double H) { return FS{ S.L + H * D.L, S.N + H * D.N, S.VL + H * D.VL, S.VT + H * D.VT }; };
	// Coasting, its speed and r |VT| are kept exactly: each stride is set back on them (the steps lose a little where r''
	// jumps at a Dneg cylinder's ends).
	// (Only with no thrust at all: in throat radii a second squared a hull's thrust may be well under a tolerance, and set
	// back on the coasting speed it would not speed the ship up.)
	const bool bCoast = Accel.IsZero();
	const double Speed2 = VL * VL + VT.SizeSquared(), Spin = W.R(L) * VT.Size();
	double Left = Dt;
	for (int32 It = 0; It < 100000 && Left > 0.0; ++It)
	{
		const double Spd = FMath::Max(Speed(), Sp * 1.0e-6);
		const double H = FMath::Min(Left, Stride(L) / Spd);
		const FS S0{ L, N, VL, VT };
		const FS K1 = Deriv(S0);
		const FS K2 = Deriv(Add(S0, K1, 0.5 * H));
		const FS K3 = Deriv(Add(S0, K2, 0.5 * H));
		const FS K4 = Deriv(Add(S0, K3, H));
		FS S1;
		S1.L = S0.L + H / 6.0 * (K1.L + 2.0 * K2.L + 2.0 * K3.L + K4.L);
		S1.N = (S0.N + H / 6.0 * (K1.N + 2.0 * K2.N + 2.0 * K3.N + K4.N)).GetSafeNormal();
		S1.VL = S0.VL + H / 6.0 * (K1.VL + 2.0 * K2.VL + 2.0 * K3.VL + K4.VL);
		S1.VT = S0.VT + H / 6.0 * (K1.VT + 2.0 * K2.VT + 2.0 * K3.VT + K4.VT);
		S1.VT -= FVector::DotProduct(S1.VT, S1.N) * S1.N;
		if (bCoast)
		{
			const double VTm = FMath::Min(Spin / W.R(S1.L), FMath::Sqrt(Speed2));
			const double Len = S1.VT.Size();
			if (Len > 1.0e-300) { S1.VT *= VTm / Len; }
			S1.VL = (S1.VL >= 0.0 ? 1.0 : -1.0) * FMath::Sqrt(FMath::Max(0.0, Speed2 - VTm * VTm));
		}
		// What it carries turns against A's frame by (1 - r') times N's turn, about N x (its way round), r' at the stride's middle.
		const FVector Axis = FVector::CrossProduct(S0.N, S1.N);
		const double Sin = Axis.Size(), Cos = FVector::DotProduct(S0.N, S1.N);
		if (Sin > 1.0e-15)
		{
			const double Turn = FMath::Atan2(Sin, Cos) * (1.0 - W.DR(0.5 * (S0.L + S1.L)));
			Q = (FQuat(Axis / Sin, Turn) * Q).GetNormalized();
		}
		L = S1.L; N = S1.N; VL = S1.VL; VT = S1.VT;
		Left -= H;
	}
}

FWormholeTransit FWormholeTransit::Offset(const FWormholeMetric& W, const FVector& Off) const
{
	FWormholeTransit C = *this;
	const double Along = FVector::DotProduct(Off, N);
	const FVector About = Off - Along * N;
	C.L = L + Along;
	const double Ang = About.Size() / W.R(L);
	if (Ang > 1.0e-15) { C.N = (N * FMath::Cos(Ang) + About.GetSafeNormal() * FMath::Sin(Ang)).GetSafeNormal(); }
	return C;
}
