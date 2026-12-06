// Slonk - a wormhole's shape and the paths of light (and of ships coasting) through it, in plain C++ the tests can run
// without the engine (docs/research/wormholes.md). Two mouths, each a sphere in its own part of space, are joined by
// a throat; nothing is pulled in and nothing is redshifted (the metric is ultrastatic, g_tt = -1), so light and a
// coasting ship follow the same great circles of the space about it, bent by its shape alone.
//
// The shape is the "Dneg" wormhole of James, von Tunzelmann, Franklin and Thorne, "Visualizing Interstellar's Wormhole"
// (Am. J. Phys. 83, 486, 2015): ds^2 = -dt^2 + dl^2 + r(l)^2 dOmega^2, r = rho along a cylinder |l| <= a, flaring out
// beyond it as rho + M (x atan x - ln(1 + x^2) / 2), x = 2 (|l| - a) / (pi M); M sets how gently it flares, and the
// "lensing width" W = 1.429527 M how wide the flare looks. The Ellis wormhole, r = sqrt(l^2 + rho^2), is the other
// shape it can take (no cylinder, no lensing mass: the one Mueller drew).
//
// Everything here is in units of the throat's radius rho (rho = 1). A ray seen by a camera at proper distance l
// (signed: + on mouth A's side, - on B's) looking at angle chi to +e_l (the direction l grows in) keeps its impact
// parameter B = r(l) sin chi, and its fate is decided by B against rho alone: looking away from the throat it stays
// on this side; looking toward it, with B < 1 it goes through, with B > 1 it turns where r = B and comes back. How
// far round the wormhole's centre it sweeps on the way out to the sky is the sweep psi; the sky point it came from is
// psi from the camera's own direction about the centre, in the plane of that direction and the ray.
//
// The sweeps are quadratures of 1 / r' over the flat-space angle theta = arccos(B / r) (dtheta = B dr / (r sqrt(r^2 -
// B^2)), so the turning point is no singularity and the far tail is the last stretch to pi / 2), and the game reads
// them from three small tables: G(B) through the throat, H(B) turned back, and F(sin chi, 1 / r_camera) from the
// camera out; a ray's sweep is F, G - F or H - F (the tables of the research report, checked there to 0.16 arcmin).

#pragma once

#include "CoreMinimal.h"

/** The wormhole's shape. */
enum class EWormholeShape : uint8
{
	/** A cylinder 2a long, flaring out with a lensing mass M (James et al. 2015). */
	Dneg,
	/** r = sqrt(l^2 + 1): no cylinder, no lensing mass (Ellis 1973). */
	Ellis,
};

/** Where a ray seen by a camera came from: which side's sky (+1 mouth A's, -1 B's) and how far round the wormhole's centre
 *  it swept from the camera's own direction about it (radians, >= 0). */
struct FWormholeRay
{
	int32 Side = 1;
	double Psi = 0.0;
};

/** The shape, in units of the throat's radius. */
struct SLONK_API FWormholeMetric
{
	EWormholeShape Shape = EWormholeShape::Dneg;
	/** Half the cylinder's length (Dneg). */
	double A = 0.005;
	/** The lensing mass (Dneg). */
	double M = 0.05 / 1.4295270;

	/** The lensing width over the lensing mass: the flare turns from upright to 45 degrees over W = this x M
	 *  (pi / (2 sqrt 2) tan(pi / (2 sqrt 2)) - ln sec(pi / (2 sqrt 2)) = 1.429527; the paper's eq. 7, its footnote's
	 *  1.42053 a misprint). */
	static double WidthOverMass();
	/** A Dneg wormhole by its cylinder's whole length 2a and its lensing width W, over the throat's radius. */
	static FWormholeMetric Dneg(double TwoA, double Width);
	/** The Ellis wormhole. */
	static FWormholeMetric Ellis();
	/** Interstellar's: 2a = 0.01, W = 0.05. */
	static FWormholeMetric Interstellar() { return Dneg(0.01, 0.05); }

	/** The areal radius (circumference / 2 pi) at proper distance L, and its first and second derivatives. */
	double R(double L) const;
	double DR(double L) const;
	double DDR(double L) const;
	/** The half-length of the cylinder (0 for Ellis). */
	double HalfLength() const { return Shape == EWormholeShape::Dneg ? A : 0.0; }
	/** The proper distance >= the cylinder's end at which the areal radius is Rad (>= 1). */
	double LOfR(double Rad) const;
	/** dr/dl where the areal radius is 1 + Excess, outside the cylinder: the slope the sweeps divide by. */
	double SlopeAtExcess(double Excess) const;
	/** The height of the embedding diagram at L (signed like L): z = integral of sqrt(1 - r'^2) dl from 0. */
	double EmbeddingZ(double L) const;

	/** The sweep of a ray of impact B from a camera at areal radius RCam (>= 1, outside the cylinder) out to its own
	 *  side's sky, looking away from the throat (B <= RCam): the table F at sin chi = B / RCam, 1 / RCam. */
	double SweepOut(double B, double RCam) const;
	/** The full sweep of a ray through the throat, from one sky to the other (B < 1): the table G. */
	double SweepThrough(double B) const;
	/** The full sweep of a ray that turns back where r = B (B > 1), from a sky back to it: the table H. */
	double SweepBack(double B) const;
	/** A camera at signed proper distance L looking at angle chi to +e_l (by its cosine): where the ray came from, by
	 *  the quadratures (what the tables hold, exactly). */
	FWormholeRay Look(double L, double CosChi) const;
	/** The same by tracing the ray back step by step (RK4 in the affine parameter, the paper's eqs. A.7 in the ray's
	 *  plane): the reference the quadratures and the tables are tested against. Slow. */
	FWormholeRay Trace(double L, double CosChi, double FarL = 4000.0) const;

	/** The angular radius of the other side's disc seen from areal radius RCam: asin(1 / RCam), whatever the shape. */
	static double DiscRadius(double RCam) { return FMath::Asin(FMath::Clamp(1.0 / FMath::Max(RCam, 1.0), 0.0, 1.0)); }
	/** The angular radius of the Einstein ring seen from areal radius RCam (> 1): where rays turned back have swept
	 *  half a turn and come from the point of this side's sky straight behind the wormhole. 0 if there is none. */
	double RingRadius(double RCam) const;

	/** The sideways tidal stretch felt across a body LengthM long crossing at SpeedMs (m/s^2), at L, for a throat RhoM
	 *  metres in radius: gamma^2 v^2 |r''| / r x length (none along the way: the metric is ultrastatic). */
	double TideMs2(double L, double SpeedMs, double LengthM, double RhoM) const;
	/** Its greatest |r''| / r anywhere, per throat radius squared (Dneg: 4 / (pi^2 M) at the cylinder's ends). */
	double MaxCurvature() const;
};

/** The sweeps as the game reads them: G and H by B in two 1D tables, F by (sin chi, 1 / r_camera) in a 2D one, each
 *  texel's coordinates crowded toward where the sweep changes fastest (log-spaced to B = 1 within 1e-7; F's columns
 *  as sin(u pi / 2), its rows as 1 - 0.999 (1 - u)^2). Stored as floats, as their textures hold them. */
struct SLONK_API FWormholeTables
{
	static constexpr int32 N1 = 1024;
	static constexpr int32 NS = 64;
	static constexpr int32 NZ = 64;
	TArray<float> G, H, F;
	/** How H's bending falls off past its table, as B to this power: 1 for Dneg (a lensing mass's), 2 for Ellis's. */
	double HTailPower = 1.0;

	/** Fills the tables for a shape (on as many workers as there are). */
	void Build(const FWormholeMetric& W);
	bool IsBuilt() const { return G.Num() == N1 && H.Num() == N1 && F.Num() == NS * NZ; }

	/** B at a G / H texel coordinate u in [0, 1], and back. */
	static double BetaG(double U);
	static double UOfBetaG(double Beta);
	static double BetaH(double U);
	static double UOfBetaH(double Beta);
	/** sin chi and 1 / r_camera at an F texel coordinate, and back. */
	static double SigmaF(double U);
	static double UOfSigmaF(double Sigma);
	static double ZetaF(double U);
	static double UOfZetaF(double Zeta);

	/** The tables' sweeps, interpolated as the GPU's bilinear filter would. */
	double SweepThrough(double Beta) const;
	double SweepBack(double Beta) const;
	double SweepOut(double Sigma, double Zeta) const;
	/** FWormholeMetric::Look, from the tables. */
	FWormholeRay Look(const FWormholeMetric& W, double L, double CosChi) const;
	/** The other way about (the lens equation): where someone at L, in direction N about the centre, sees the point SkyN of
	 *  Side's sky (+1 A's, -1 B's; SkyN in the sphere coordinates both mouths share, as A's frame holds them: a direction
	 *  about B is BToA of it). Its first image, the least bent: the direction to look, in A's frame, its angle to +e_l (+N)
	 *  found by halving on the sweep, which grows steadily from the straight ray to each side's edge. */
	FVector ImageDir(const FWormholeMetric& W, double L, const FVector& N, int32 Side, const FVector& SkyN) const;
};

/** How the two mouths are joined. Each mouth's sphere carries the same coordinates, the unit vector n from its centre:
 *  a direction n out of mouth A is the direction -R n out of B, R a rotation (the minus keeps space from turning
 *  mirror-wise: the antipodal map reverses the sphere). With R a half turn about the line from A to B, flying through
 *  along that line is a straight run that skips the space between. */
struct SLONK_API FWormholeGlue
{
	FQuat Rot = FQuat::Identity;

	/** Joined so that flying from A toward B through the wormhole goes straight on (R a half turn about AToB). */
	static FWormholeGlue Straight(const FVector& AToB);
	/** A direction about mouth A as the direction about mouth B, and back. */
	FVector AToB(const FVector& NA) const { return -(Rot.RotateVector(NA)); }
	FVector BToA(const FVector& NB) const { return -(Rot.UnrotateVector(NB)); }
	/** What crossing at the point NA of A's sphere does to vectors and orientations: R times a half turn about NA
	 *  (a proper rotation: the hand a crew member raises stays the hand). */
	FQuat FrameAToB(const FVector& NA) const;
	FQuat FrameBToA(const FVector& NB) const;
};

/** A ship (or a camera) in the wormhole's own terms, for flying through it: how far along it is (L, signed as for light:
 *  + on mouth A's side), its direction about the centre (N, a unit vector of the sphere coordinates both mouths share,
 *  as A's frame holds them), its velocity along (VL) and about (VT, at right angles to N), in throat radii a second, and
 *  its orientation as A's side would see it (Q, with +e_l along +N). A coasting ship keeps its speed and follows the
 *  space's great circles, as light does: along, VL' = (r' / r) VT^2; about, VT keeps r |VT| and turns with N. What it
 *  carries is carried along with it (parallel transport): against A's frame it turns (1 - r') times as fast as N does,
 *  about N x VT, so not at all far out, as N does at the throat, and back again past it.
 *
 *  Its place, velocity and orientation in the world are drawn from these on either side: about A in A's frame, or about
 *  B in B's through the glue (the direction -R N, and vectors and orientations turned by R times a half turn about N),
 *  the two agreeing where they meet at L = 0. Which side's world it is drawn in is the caller's to say (the side its
 *  camera is on): a point a little past the middle of the throat drawn on the other side is where its mirror would be,
 *  which inside the cylinder is the same place. */
struct SLONK_API FWormholeTransit
{
	double L = 0.0;
	FVector N = FVector::XAxisVector;
	double VL = 0.0;
	FVector VT = FVector::ZeroVector;
	FQuat Q = FQuat::Identity;

	/** Taken up from a place, velocity and orientation about a mouth (Side +1 A, -1 B), in throat radii, throat radii a
	 *  second and that side's frame, outside its cylinder: L from the areal radius, the velocity's parts along and about
	 *  as they are (the space there all but flat). */
	static FWormholeTransit From(const FWormholeMetric& W, const FWormholeGlue& G, int32 Side, const FVector& Pos, const FVector& Vel, const FQuat& Rot);

	/** Moved on by Dt seconds, coasting, or pushed by Accel (throat radii a second squared, in A's frame as Q holds the
	 *  ship: a push in the world of a side turned back by Frame's inverse). Sub-stepped so that no step goes more than a
	 *  fiftieth of the radius there, or a quarter of the lensing mass over a Dneg flare's onset. */
	void Step(const FWormholeMetric& W, double Dt, const FVector& Accel = FVector::ZeroVector);

	int32 Side() const { return L >= 0.0 ? 1 : -1; }
	/** How A's frame (in which Q, N and the velocities are held) turns into the frame of the world of Side: none on A's,
	 *  the glue's turn at N on B's. */
	FQuat Frame(const FWormholeGlue& G, int32 OnSide) const { return OnSide >= 0 ? FQuat::Identity : G.FrameAToB(N); }
	/** Its direction about the mouth of Side, in that side's frame. */
	FVector Dir(const FWormholeGlue& G, int32 OnSide) const { return OnSide >= 0 ? N : G.AToB(N); }
	/** Its place about the mouth of Side (throat radii, that side's frame). */
	FVector Pos(const FWormholeMetric& W, const FWormholeGlue& G, int32 OnSide) const { return W.R(L) * Dir(G, OnSide); }
	/** The rate its place there changes: r' times the rate along, plus the rate about (the world's image of the space is
	 *  squeezed along it toward the throat, where the image of a ship going through stands still). */
	FVector ImageVel(const FWormholeMetric& W, const FWormholeGlue& G, int32 OnSide) const;
	/** Its velocity as it is aboard (along and about at their own rates), in that side's frame. */
	FVector Vel(const FWormholeGlue& G, int32 OnSide) const { return Frame(G, OnSide).RotateVector(VL * N + VT); }
	/** Its orientation in that side's frame. */
	FQuat Rot(const FWormholeGlue& G, int32 OnSide) const { return Frame(G, OnSide) * Q; }
	/** Its speed, throat radii a second. */
	double Speed() const { return FMath::Sqrt(VL * VL + VT.SizeSquared()); }
	/** The point Off away from it (throat radii, in A's frame as Q holds things), carried with it as a state of its own:
	 *  a camera on a boom (to first order in Off over r, its velocity and orientation the ship's). */
	FWormholeTransit Offset(const FWormholeMetric& W, const FVector& Off) const;
};
