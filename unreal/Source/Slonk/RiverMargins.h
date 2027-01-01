#pragma once

#include "CoreMinimal.h"

namespace SlonkMargins
{
	// The outer bank retreats into the bend. A slower, shallower shelf
	// builds on the inner bank. Both sides share the same centre and stage.
	struct FBank
	{
		double Width = 1.0;
		double Run = 1.0;
		double Bar = 0.0;
	};

	inline FBank Bank(double SignedCm, double WidthCm, double Bend, double Gravel, double Weight)
	{
		const double Side = FMath::Clamp(SignedCm / FMath::Max(0.26 * WidthCm, 1.), -1., 1.);
		const double Outer = Side * FMath::Clamp(Bend, -1., 1.) * Weight;
		const double Bar = FMath::Max(0., -Outer);
		return { 1.0 + 0.18 * Outer + 0.21 * Weight * FMath::Clamp(Gravel, -1., 1.),
			1.0 - 0.53 * Outer + 0.82 * Bar, Bar };
	}

	// Fade a subordinate channel before the vertex spacing is too
	// wide to distinguish the bar separating it from its parent.
	inline double ArmDetail(double WavelengthCm, double WidthCm)
	{
		return 1. - FMath::SmoothStep(0.58, 1.45, WavelengthCm / FMath::Max(1., WidthCm));
	}

	// A signed-distance outlet can remain visible on a coarser grid
	// than its cut bed. Keep the close paired braids on ArmDetail.
	inline double OutletCoverage(double WavelengthCm, double WidthCm)
	{
		return 1. - FMath::SmoothStep(1.15, 2.65, WavelengthCm / FMath::Max(1., WidthCm));
	}

	// Sideways migration on a floodplain. Anchor both ends and keep the
	// original centre of each parent wet where other channels join it.
	inline double MigrationCm(double Along, double Length, double Width, uint16 Stem, bool bSecondary)
	{
		if (Width <= 0. || Length <= 8. * Width || Along <= 0. || Along >= Length) { return 0.; }
		const double Phase = (Stem & 255) * (2. * UE_DOUBLE_PI / 256.);
		const double Run = Along / FMath::Max(Width * 16., 32000.);
		const double Bend = FMath::Sin(5.1 * Run + Phase + 0.86 * FMath::Sin(2.3 * Run - Phase));
		const double Gate = FMath::SmoothStep(0., 4. * Width, FMath::Min(Along, Length - Along))
			* FMath::SmoothStep(8., 20., Length / Width);
		return Gate * Width * (bSecondary ? 0.77 : 0.23)
			* (0.76 * Bend + 0.24 * FMath::Sin(8.3 * Run - Phase));
	}

	// Interior crossings make two outlets into a grid. A shared endpoint
	// at the fork itself is fine.
	inline bool Crosses(FVector2D A, FVector2D B, FVector2D C, FVector2D D)
	{
		auto Side = [](FVector2D P, FVector2D Q, FVector2D R)
		{
			return (Q.X - P.X) * (R.Y - P.Y) - (Q.Y - P.Y) * (R.X - P.X);
		};
		return Side(A, B, C) * Side(A, B, D) < 0. && Side(C, D, A) * Side(C, D, B) < 0.;
	}

	// Paired lobes flank a free central jet. Distances are in fan cells.
	// The wider channel carries sediment farther and drift favours one bank.
	inline double Deposit(double Along, double Across, double Load, double Drift)
	{
		const double Reach = 1.9 + 2.6 * Load;
		const double X = Along / Reach;
		const double Core = 0.32 + 0.32 * Load;
		const double Bank = FMath::Abs(Across) - Core;
		const double Side = Across < 0. ? -Drift : Drift;
		const double Radius = 0.9 + 0.58 * X + 0.31 * Load;
		const double Fall = 1. - FMath::SmoothStep(0.22 + 0.18 * Side, 1., X);
		const double Bar = FMath::SmoothStep(0., 0.75, Bank)
			* (1. - FMath::SmoothStep(Radius, Radius + 1.35, Bank));
		return (1.7 + 1.45 * Load) * (1. + 0.29 * Side) * Fall * Bar * FMath::SmoothStep(-1.5, 0.65, Along);
	}

	// Cross section of a secondary braid. The arm leaves and rejoins
	// its parent tangentially, travelling around a long depositional bar.
	inline double BraidOffset(double Fraction, double LengthCm, double WidthCm)
	{
		const double X = FMath::Clamp((Fraction - 0.12) / 0.76, 0., 1.);
		return FMath::Min(3.6 * WidthCm, 0.095 * LengthCm) * FMath::Square(4. * X * (1. - X)) * (0.8 + 0.4 * X);
	}

	inline double Mouth(double AcrossCm, double WidthCm, double DepthCm, double Estuary)
	{
		const double Across = AcrossCm / FMath::Max(WidthCm, 1.);
		return FMath::SmoothStep(0.35, 0.95, Estuary) * (1. - FMath::SmoothStep(0.32, 1.55, Across))
			* (1. - FMath::SmoothStep(550., 3500., DepthCm));
	}
}
