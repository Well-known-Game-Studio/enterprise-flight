#include "Aurora.h"
#include "PlanetBody.h"
#include "StarSystem.h"

namespace
{
	/** Seconds in a year, for the stars' cycles. */
	constexpr double AurYearS = 3.15576e7;

	float AurLerpLog(float Lo, float Hi, float T) { return FMath::Exp(FMath::Lerp(FMath::Loge(Lo), FMath::Loge(Hi), T)); }

	/** A unit direction tilted by Tilt radians from the Z axis toward the azimuth Az. */
	FVector AurTilted(float Tilt, float Az)
	{
		return FVector(FMath::Sin(Tilt) * FMath::Cos(Az), FMath::Sin(Tilt) * FMath::Sin(Az), FMath::Cos(Tilt));
	}

	/** A hash of an integer to 0..1. */
	float AurHash01(uint32 Seed, int64 K, uint32 Salt)
	{
		uint32 H = HashCombine(Seed, HashCombine(GetTypeHash(K), Salt));
		H ^= H >> 16; H *= 0x7feb352du; H ^= H >> 15; H *= 0x846ca68bu; H ^= H >> 16;
		return (H & 0xFFFFFF) / 16777216.f;
	}

	/** How bright the ovals glow under a wind's pressure and a drive of the world's own: 1 for the Earth's under the
	 *  Sun's at 1 AU, rising slowly (the wind's power goes as the cube root of its pressure here, saturating), and the
	 *  giants' own drive added in quadrature. */
	float AurBrightness(float Pressure, float Internal)
	{
		const float Drive = FMath::Pow(FMath::Max(Pressure, 0.f), 1.f / 3.f);
		const float Wind = 1.6f * Drive / (Drive + 0.6f);
		return FMath::Sqrt(Wind * Wind + Internal * Internal);
	}
}

float FStarActivity::CycleAt(double TimeS) const
{
	if (CycleYears <= 0.f) { return 0.f; }
	return (float)FMath::Sin(2.0 * PI * (TimeS / (CycleYears * AurYearS) + CyclePhase));
}

bool FStarActivity::CycleRising(double TimeS) const
{
	return CycleYears > 0.f && FMath::Cos(2.0 * PI * (TimeS / (CycleYears * AurYearS) + CyclePhase)) > 0.0;
}

FMagneticField SlonkAurora::FieldFor(EPlanetArchetype Type, float RadiusKm, float SpinDegPerSec, bool bLocked, float Strangeness, uint32 Hash)
{
	// A stream of its own, every draw taken whatever the world is, so nothing else it rolls moves.
	FRandomStream Rng(static_cast<int32>(Hash * 2246822519u + 0xA0A0u));
	const float A = Rng.FRand(), B = Rng.FRand(), C = Rng.FRand(), D = Rng.FRand(), E = Rng.FRand(), F = Rng.FRand();
	FMagneticField M;
	const float Az = 2.f * PI * E;
	switch (Type)
	{
	case EPlanetArchetype::GasGiant:
		// Saturn's 0.7 of the Earth's to Jupiter's 14 and more, near the spin axis.
		M.Strength = AurLerpLog(0.7f, 16.f, A);
		M.Axis = AurTilted(FMath::DegreesToRadians(FMath::Lerp(0.f, 12.f, B)), Az);
		break;
	case EPlanetArchetype::IceGiant:
	{
		// Uranus's and Neptune's: about half the Earth's, tilted 45 to 60 degrees, the dipole a third to half a radius off
		// the centre (mostly across the axis).
		M.Strength = FMath::Lerp(0.3f, 0.9f, A);
		M.Axis = AurTilted(FMath::DegreesToRadians(FMath::Lerp(45.f, 60.f, B)), Az);
		const FVector Across = FVector::CrossProduct(M.Axis, FVector(FMath::Cos(2.f * PI * F), FMath::Sin(2.f * PI * F), 0.3f)).GetSafeNormal();
		M.Offset = (Across.IsNearlyZero() ? FVector::XAxisVector : Across) * FMath::Lerp(0.25f, 0.55f, C);
		break;
	}
	case EPlanetArchetype::Venus:
	case EPlanetArchetype::Mars:
	case EPlanetArchetype::Moon:
		// A Venus's core does not convect (no plates to cool it: a stagnant lid), whatever its day; a Mars's has frozen, a
		// moon's is too small.
		break;
	default:
	{
		// A rocky world: big enough to keep its core molten, turning quickly enough to stir it.
		const float Size = FMath::SmoothStep(3500.f, 5200.f, RadiusKm);
		const float DayH = FMath::Abs(SpinDegPerSec) > 1.0e-8f ? 360.f / FMath::Abs(SpinDegPerSec) / 3600.f : 1.0e6f;
		// A locked world turns once an orbit, a few days to a few weeks: a weak dynamo.
		const float Spin = bLocked ? FMath::Lerp(0.15f, 0.45f, C) : 1.f - FMath::SmoothStep(FMath::Loge(100.f), FMath::Loge(2000.f), FMath::Loge(DayH));
		M.Strength = FMath::Lerp(0.6f, 1.4f, A) * Size * Spin;
		// A strange world's core may have frozen (never a world near home's).
		if (Strangeness > 0.f && D < 0.3f * Strangeness) { M.Strength = 0.f; }
		M.Axis = AurTilted(FMath::DegreesToRadians(FMath::Lerp(3.f, 15.f, B)), Az);
		break;
	}
	}
	if (!M.HasField()) { M.Strength = 0.f; }
	return M;
}

FStarActivity SlonkAurora::ActivityFor(EStarClass Class, EStellarKind Kind, uint32 Seed)
{
	FRandomStream Rng(static_cast<int32>(Seed * 2654435761u + 0x5A5Au));
	const float A = Rng.FRand(), B = Rng.FRand(), C = Rng.FRand(), D = Rng.FRand(), Ph = Rng.FRand();
	FStarActivity S;
	S.CyclePhase = Ph;
	S.Seed = HashCombine(Seed, 0xF1A4Eu) | 1u;
	switch (Class)
	{
	case EStarClass::M:
		// Red dwarfs flare often and blow hard for their size; their worlds lie close in, where it presses hardest.
		S.Wind = FMath::Lerp(1.f, 3.f, A); S.CycleYears = FMath::Lerp(3.f, 9.f, B); S.CycleDepth = 0.4f; S.FlaresPerDay = FMath::Lerp(2.f, 8.f, C);
		S.Kind = TEXT("a flare star");
		break;
	case EStarClass::K:
		S.Wind = FMath::Lerp(0.8f, 1.5f, A); S.CycleYears = FMath::Lerp(7.f, 16.f, B); S.CycleDepth = 0.35f; S.FlaresPerDay = FMath::Lerp(0.3f, 1.2f, C);
		S.Kind = TEXT("a cycle");
		break;
	case EStarClass::F:
		S.Wind = FMath::Lerp(0.6f, 1.f, A); S.CycleYears = FMath::Lerp(2.f, 8.f, B); S.CycleDepth = 0.2f; S.FlaresPerDay = FMath::Lerp(0.1f, 0.3f, C);
		S.Kind = TEXT("a short cycle");
		break;
	case EStarClass::A:
		// Too hot for a deep convective layer: little field of its own, a thin wind, no cycle.
		S.Wind = FMath::Lerp(0.02f, 0.08f, A); S.CycleYears = 0.f; S.CycleDepth = 0.f; S.FlaresPerDay = 0.f;
		S.Kind = TEXT("quiet");
		break;
	case EStarClass::WhiteDwarf:
		S.Wind = 0.001f; S.CycleYears = 0.f; S.CycleDepth = 0.f; S.FlaresPerDay = 0.f;
		S.Kind = TEXT("quiet");
		break;
	case EStarClass::None:
		S.Wind = 0.f; S.CycleYears = 0.f; S.CycleDepth = 0.f; S.FlaresPerDay = 0.f;
		S.Kind = TEXT("none");
		break;
	default:
		// The Sun's: eleven years or so, a few big flares a week at its maximum.
		S.Wind = FMath::Lerp(0.8f, 1.2f, A); S.CycleYears = FMath::Lerp(8.f, 14.f, B); S.CycleDepth = 0.3f; S.FlaresPerDay = FMath::Lerp(0.1f, 0.5f, C);
		S.Kind = TEXT("a cycle");
		break;
	}
	switch (Kind)
	{
	case EStellarKind::YoungTTauri:
		// Still contracting, spinning fast and spotted all over: a wind a hundred times the Sun's and more, flares by the hour.
		S.Wind *= FMath::Lerp(100.f, 400.f, D); S.FlaresPerDay = FMath::Max(S.FlaresPerDay * 10.f, 10.f); S.CycleDepth = 0.5f;
		S.Kind = TEXT("young and violent");
		break;
	case EStellarKind::YoungHerbig:
		S.Wind = FMath::Lerp(20.f, 80.f, D); S.FlaresPerDay = FMath::Lerp(1.f, 3.f, C); S.CycleYears = 0.f; S.CycleDepth = 0.f;
		S.Kind = TEXT("young");
		break;
	case EStellarKind::PlanetaryNebula:
		S.Wind = 0.002f; S.CycleYears = 0.f; S.CycleDepth = 0.f; S.FlaresPerDay = 0.f;
		S.Kind = TEXT("quiet");
		break;
	case EStellarKind::ClosePair:
		// Spun up by its partner: spotted, flaring, its wind several times the Sun's.
		S.Wind *= FMath::Lerp(4.f, 12.f, D); S.FlaresPerDay = FMath::Max(S.FlaresPerDay * 5.f, 2.f);
		S.Kind = TEXT("a close pair, spun up and flaring");
		break;
	case EStellarKind::BlackHole:
		S.Wind = 0.f; S.CycleYears = 0.f; S.CycleDepth = 0.f; S.FlaresPerDay = 0.f;
		S.Kind = TEXT("none: no wind");
		break;
	default: break;
	}
	return S;
}

float SlonkAurora::StandoffRadii(float FieldStrength, float Pressure)
{
	if (FieldStrength <= 0.f) { return 1.15f; }
	const float L = 10.f * FMath::Pow(FieldStrength, 1.f / 3.f) * FMath::Pow(FMath::Max(Pressure, 1.0e-6f), -1.f / 6.f);
	return FMath::Clamp(L, 1.15f, 80.f);
}

float SlonkAurora::OvalColatitude(float StandoffRadii)
{
	return FMath::Asin(FMath::Sqrt(1.f / FMath::Max(StandoffRadii, 1.f)));
}

FAuroraSpec SlonkAurora::Make(const FMagneticField& Field, const FStarActivity& Star, float OrbitAu, EPlanetArchetype Type, bool bAtmosphere, float Strangeness,
	const FLinearColor& IonColor, float ScaleHeightKm, uint32 Seed)
{
	FAuroraSpec A;
	A.Field = Field;
	A.Star = Star;
	A.OrbitAu = FMath::Clamp(OrbitAu, 0.01f, 200.f);
	A.Seed = Seed;
	const bool bGiant = Type == EPlanetArchetype::GasGiant || Type == EPlanetArchetype::IceGiant;
	// Jupiter's main oval is lit by its own spin and its moons whatever the Sun does; an ice giant's faintly.
	A.Internal = Type == EPlanetArchetype::GasGiant ? 1.f : Type == EPlanetArchetype::IceGiant ? 0.25f : 0.f;
	const float Pressure = Star.Wind / (A.OrbitAu * A.OrbitAu);
	A.Brightness = AurBrightness(Pressure, A.Internal);
	A.bOn = Field.HasField() && (bAtmosphere || bGiant) && A.Brightness > 0.05f;

	// The colours by height, from the air.
	switch (Type)
	{
	case EPlanetArchetype::GasGiant:
		// Hydrogen: most of its light is ultraviolet; what an eye sees is a faint pink of its Balmer lines.
		A.Low = FLinearColor(0.55f, 0.35f, 0.9f); A.Main = FLinearColor(0.9f, 0.4f, 0.7f); A.High = FLinearColor(0.85f, 0.3f, 0.45f);
		A.Colours = TEXT("faint pink, hydrogen");
		break;
	case EPlanetArchetype::IceGiant:
		A.Low = FLinearColor(0.45f, 0.35f, 0.95f); A.Main = FLinearColor(0.75f, 0.45f, 0.95f); A.High = FLinearColor(0.8f, 0.35f, 0.6f);
		A.Colours = TEXT("faint violet-pink, hydrogen");
		break;
	case EPlanetArchetype::Lava:
		// Sodium and sulphur boiled off the rock: orange, red above, a blue lower edge.
		A.Low = FLinearColor(0.45f, 0.4f, 1.f); A.Main = FLinearColor(1.f, 0.6f, 0.18f); A.High = FLinearColor(1.f, 0.25f, 0.18f);
		A.Colours = TEXT("sodium orange, red above");
		break;
	default:
		// Oxygen's green line at 558 nm, its red at 630 nm above, nitrogen's blue-violet and pink along the lower edge.
		A.Low = FLinearColor(0.75f, 0.3f, 1.f); A.Main = FLinearColor(0.3f, 1.f, 0.45f); A.High = FLinearColor(1.f, 0.2f, 0.15f);
		A.Colours = TEXT("green, red above, violet below");
		break;
	}
	// A strange world's charged air glows its own colour (its ion storms' when it has them), the stranger the more so.
	const float Own = bGiant ? 0.f : FMath::SmoothStep(0.25f, 0.6f, Strangeness);
	if (Own > 0.f)
	{
		A.Main = FMath::Lerp(A.Main, IonColor, Own);
		A.Low = FMath::Lerp(A.Low, FMath::Lerp(IonColor, FLinearColor(0.5f, 0.35f, 1.f), 0.5f), Own);
		A.High = FMath::Lerp(A.High, FMath::Lerp(IonColor, FLinearColor(1.f, 0.25f, 0.3f), 0.6f), Own);
		if (Own > 0.5f) { A.Colours = TEXT("the colour of its charged air"); }
	}
	// The layer: from about 10 to 47 of the air's scale heights (90 to 400 km on an Earth's 8.5).
	const float H = ScaleHeightKm > 0.1f ? ScaleHeightKm : 8.5f;
	A.BottomKm = 10.6f * H;
	A.TopKm = 47.f * H;
	// Substorms every three hours or so on an Earth, sooner under a harder wind.
	A.SubstormEvery = 3.f * 3600.f / FMath::Clamp(FMath::Sqrt(FMath::Pow(FMath::Max(Pressure, 1.0e-6f), 1.f / 3.f)), 0.5f, 4.f);
	return A;
}

FAuroraNow SlonkAurora::At(const FAuroraSpec& A, double TimeS, float Storm)
{
	FAuroraNow N;
	if (!A.bOn) { return N; }
	N.Pressure = A.Star.WindAt(TimeS) * A.WindScale / (A.OrbitAu * A.OrbitAu);
	N.Standoff = StandoffRadii(A.Field.Strength, N.Pressure);
	N.Storm = FMath::Clamp(Storm, 0.f, 1.f);
	if (N.Storm > 0.f)
	{
		// The cloud's front is many times as dense and fast as the wind, and its own field, turned against the world's, peels
		// the outer lines off it. (Not in to the ground: a world pressed that hard already by its star's wind stays as it is.)
		const float Quiet = N.Standoff;
		N.Pressure *= 1.f + 30.f * N.Storm;
		N.Standoff = FMath::Max(StandoffRadii(A.Field.Strength, N.Pressure) * (1.f - 0.55f * N.Storm), FMath::Min(Quiet, 1.5f));
	}
	const float Colat = OvalColatitude(N.Standoff);
	// Substorms: one an interval, at a hashed moment in its middle and of a hashed strength, breaking out in ten minutes
	// and fading over the next hour or so, mostly gone before the next (two to four hours apart on an Earth).
	// (Three intervals back: at the shortest, under the hardest wind, the one before last is still fading. The spread is
	// the storms' ages weighted by their strength, so it moves smoothly as a new one overtakes an old.)
	const double Every = FMath::Max((double)A.SubstormEvery, 600.0);
	const int64 K = (int64)FMath::FloorToDouble(TimeS / Every);
	float SumS = 0.f, SumAge = 0.f;
	auto Substorm = [&N, &SumS, &SumAge](double Age, float Strength)
	{
		if (Age < 0.0) { return; }
		const float S = FMath::Clamp(Strength, 0.f, 1.f) * FMath::SmoothStep(0.f, 600.f, (float)Age) * FMath::Exp(-(float)Age / 2400.f);
		N.Substorm = FMath::Max(N.Substorm, S);
		SumS += S;
		SumAge += S * FMath::Clamp((float)Age / 5400.f, 0.f, 1.f);
	};
	for (int64 k = K - 2; k <= K; ++k)
	{
		Substorm(TimeS - ((double)k + 0.3 + 0.4 * AurHash01(A.Seed, k, 0x51u)) * Every, 0.3f + 0.7f * AurHash01(A.Seed, k, 0x52u));
	}
	if (A.KickTime >= 0.0) { Substorm(TimeS - A.KickTime, A.KickStrength); }
	N.SubstormAge = SumS > 1.0e-4f ? SumAge / SumS : 1.f;
	// (Under a storm one follows on another, and the night side is never quiet.)
	N.Substorm = FMath::Max(N.Substorm, 0.55f * N.Storm);
	// The oval stands nearer the pole on the day side and further on the night side, where it is widest; a harder wind
	// widens both, and a substorm swells the night side poleward and toward the equator.
	const float Widen = FMath::Clamp(FMath::Pow(FMath::Max(N.Pressure, 1.0e-6f), 0.08f), 0.6f, 2.2f);
	N.ColatDay = Colat * 0.75f;
	N.ColatNight = Colat * (1.2f + 0.08f * N.Substorm);
	N.WidthDay = Colat * 0.08f * Widen;
	N.WidthNight = Colat * 0.2f * Widen * (1.f + 0.8f * N.Substorm);
	N.Brightness = AurBrightness(N.Pressure, A.Internal) * (1.f + 1.2f * N.Substorm) * (1.f + N.Storm);
	return N;
}

float SlonkAurora::MeanOvalColat(const FAuroraSpec& A)
{
	if (!A.Field.HasField()) { return 0.f; }
	const float Pressure = A.Star.Wind * A.WindScale / (A.OrbitAu * A.OrbitAu);
	return OvalColatitude(StandoffRadii(A.Field.Strength, Pressure)) * 0.975f;
}

float SlonkAurora::OvalLatitudeDeg(const FAuroraNow& N)
{
	return 90.f - FMath::RadiansToDegrees(0.5f * (N.ColatDay + N.ColatNight));
}

FString SlonkAurora::Describe(const FAuroraSpec& A, double TimeS, float Storm)
{
	if (!A.Field.HasField()) { return TEXT("no magnetic field, no auroras"); }
	const FAuroraNow N = At(A, TimeS, Storm);
	FString S = FString::Printf(TEXT("field %.2f of the Earth's, tilted %.0f deg%s; star %s, wind %.3g of the Sun's at 1 AU, %.2f AU out: %.3g on it%s"),
		A.Field.Strength, A.Field.TiltDeg(), A.Field.Offset.IsNearlyZero() ? TEXT("") : *FString::Printf(TEXT(", %.2f radii off centre"), A.Field.Offset.Size()),
		A.Star.Kind, A.Star.Wind, A.OrbitAu, N.Pressure, FMath::IsNearlyEqual(A.WindScale, 1.f) ? TEXT("") : *FString::Printf(TEXT(" (x%.3g)"), A.WindScale));
	if (!A.bOn) { return S + TEXT("; too faint to see"); }
	S += FString::Printf(TEXT("; magnetopause %.1f radii; ovals at %.0f deg magnetic latitude (day %.0f, night %.0f), brightness %.2f, substorm %.2f; %s, %.0f-%.0f km up"),
		N.Standoff, OvalLatitudeDeg(N), 90.f - FMath::RadiansToDegrees(N.ColatDay), 90.f - FMath::RadiansToDegrees(N.ColatNight), N.Brightness, N.Substorm, A.Colours, A.BottomKm, A.TopKm);
	if (N.Storm > 0.f) { S += FString::Printf(TEXT("; a storm from its star, %.2f"), N.Storm); }
	return S;
}
