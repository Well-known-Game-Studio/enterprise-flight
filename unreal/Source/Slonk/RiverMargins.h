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
