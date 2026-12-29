#include "Precipitation.h"

#include "HAL/IConsoleManager.h"

// What falls from the clouds over the player (NS_Precip about the camera). 0 lets nothing fall.
static TAutoConsoleVariable<int32> CVarWeatherPrecip(TEXT("slonk.Weather.Precip"), 1,
	TEXT("Rain, drizzle, sleet, snow and ash falling about the camera from the clouds over it (1, the default; NS_Precip, none without it), or none (0)"));

// How many drops and flakes are drawn for a rate: 1 as tuned, 2 twice as many.
static TAutoConsoleVariable<float> CVarWeatherPrecipDensity(TEXT("slonk.Weather.PrecipDensity"), 1.f,
	TEXT("How many drops and flakes are drawn about the camera for a rate of fall (1, the default, as tuned; 0 none)"));

bool SlonkPrecip::Enabled() { return CVarWeatherPrecip.GetValueOnGameThread() != 0; }
float SlonkPrecip::DensityScale() { return FMath::Max(CVarWeatherPrecipDensity.GetValueOnGameThread(), 0.f); }

namespace SlonkPrecipDetail
{
	/** A well-mixed 32 bits (the murmur finalizer): GetTypeHash of a small integer is the integer itself. */
	uint32 Mix(uint32 H)
	{
		H ^= H >> 16; H *= 0x85ebca6bu;
		H ^= H >> 13; H *= 0xc2b2ae35u;
		H ^= H >> 16;
		return H;
	}

	/** Less than this, mm an hour, is nothing falling. */
	constexpr float LeastMmPerHour = 0.02f;
	constexpr double EarthGravityCmS2 = 981.0;

	/** Whether a world's solvent rains: a liquid sea's (molten rock and none do not). */
	bool Rains(ESolvent S) { return S == ESolvent::Water || S == ESolvent::Ammonia || S == ESolvent::Methane || S == ESolvent::Acid; }

	/** A drop's tint, as a share of the sky's light on it: water's faintly blue, methane's warm, ammonia's cold, sulphuric
	 *  acid's yellow. */
	FLinearColor DropTint(ESolvent S)
	{
		switch (S)
		{
		case ESolvent::Ammonia: return FLinearColor(0.72f, 0.80f, 0.92f);
		case ESolvent::Methane: return FLinearColor(0.85f, 0.80f, 0.70f);
		case ESolvent::Acid: return FLinearColor(0.88f, 0.85f, 0.50f);
		default: return FLinearColor(0.75f, 0.80f, 0.88f);
		}
	}
	/** A flake's: snow is white, a sulphuric acid's ice faintly yellow. */
	FLinearColor FlakeTint(ESolvent S)
	{
		return S == ESolvent::Acid ? FLinearColor(0.95f, 0.92f, 0.75f) : FLinearColor(0.92f, 0.94f, 0.97f);
	}
	const FLinearColor AshTint(0.18f, 0.17f, 0.16f);
}

float SlonkPrecip::LiquidDensity(ESolvent S)
{
	switch (S)
	{
	case ESolvent::Ammonia: return 0.68f;
	case ESolvent::Methane: return 0.45f;
	case ESolvent::Acid: return 1.83f;
	default: return 1.f;
	}
}

SlonkPrecip::FPrecip SlonkPrecip::GiantPrecipFor(float S, float Top, bool bZone, float Storm, double GravityCmS2, const FVector& CloudWindCmS)
{
	using namespace SlonkPrecipDetail;
	FPrecip P;
	const float St = FMath::Clamp(Storm, 0.f, 1.f);
	// The decks' depths (GiantDecks.ush): the column's top deck down from its top a sixth of the layer under a zone, a
	// tenth in a belt; under a zone's, the belts' deck from 0.25 to 0.40; the water clouds from 0.02 to 0.15.
	const float Base = Top - FMath::Lerp(0.10f, 0.16f, FMath::Clamp((Top - 0.35f) / 0.25f, 0.f, 1.f));
	const float TopSnow = (bZone ? 0.6f : 0.4f) * FMath::SmoothStep(Base - 0.12f, Base - 0.06f, S) * (1.f - FMath::SmoothStep(Top - 0.06f, Top, S));
	const float NH3Snow = bZone ? TopSnow : 0.f;
	const float NH4Snow = (bZone ? 0.f : TopSnow) + (Base > 0.44f ? 0.4f : 0.f) * FMath::SmoothStep(0.13f, 0.18f, S) * (1.f - FMath::SmoothStep(0.36f, 0.42f, S));
	const float WaterRain = 1.2f * (1.f - FMath::SmoothStep(0.12f, 0.17f, S));
	// A thunderstorm's tower: a downpour of water up to where it freezes (about 0.3), hail and graupel over it.
	const float Down = St * (1.f - FMath::SmoothStep(0.26f, 0.34f, S)) * 35.f;
	const float Hail = St * FMath::SmoothStep(0.26f, 0.34f, S) * (1.f - FMath::SmoothStep(0.75f, 0.85f, S)) * 6.f;
	const float Liquid = WaterRain + Down;
	const float Frozen = NH3Snow + NH4Snow + Hail;
	P.MmPerHour = Liquid + Frozen;
	if (P.MmPerHour < LeastMmPerHour) { return FPrecip(); }
	P.Frozen = Frozen / P.MmPerHour;
	P.Regime = Down > 5.f ? ERegime::Downpour : Liquid > 1.f ? ERegime::Steady : Liquid > 0.f ? ERegime::Drizzle : ERegime::Steady;
	const double GravityScale = FMath::Sqrt(FMath::Max(GravityCmS2, 1.0) / EarthGravityCmS2);
	if (Liquid > 0.f)
	{
		P.DropMm = (float)FMath::Clamp(0.9 * FMath::Pow((double)FMath::Max(Liquid, 0.5f), 0.21), 0.5, 4.0);
		P.DropFallMS = DropFallMS(P.DropMm, GravityCmS2, ESolvent::Water);
		P.DropColor = DropTint(ESolvent::Water);
		P.DropColor.A = P.Regime == ERegime::Downpour ? 0.55f : 0.45f;
	}
	if (Frozen > 0.f)
	{
		// Hail small and falling fast; the decks' snow fine and slow, ammonia's white, the deeper deck's tan.
		const float HailShare = Hail / Frozen;
		P.FlakeMm = FMath::Lerp(2.5f, 1.5f, HailShare);
		P.FlakeFallMS = (float)(FMath::Lerp(1.0, 6.0, (double)HailShare) * GravityScale);
		const FLinearColor Ammonia = FlakeTint(ESolvent::Ammonia), Tan(0.86f, 0.74f, 0.6f);
		P.FlakeColor = FMath::Lerp(Ammonia, Tan, NH4Snow / Frozen);
		P.FlakeColor.A = FMath::Lerp(0.8f, 0.6f, HailShare);
	}
	P.WindCmS = (CloudWindCmS * (0.1 * (1.0 + 2.0 * St))).GetClampedToMaxSize(2500.0);
	return P;
}

float SlonkPrecip::DropFallMS(float DiameterMm, double GravityCmS2, ESolvent S)
{
	using namespace SlonkPrecipDetail;
	// An Earth's raindrops in its air (Atlas, Srivastava and Sekhon 1973), to their largest; a drop falls where its weight
	// meets the air's drag, as the square root of its gravity and its density.
	const double D = FMath::Clamp((double)DiameterMm, 0.0, 6.0);
	const double Earth = FMath::Max(9.65 - 10.3 * FMath::Exp(-0.6 * D), 0.0);
	return (float)(Earth * FMath::Sqrt(FMath::Max(GravityCmS2, 0.0) / EarthGravityCmS2 * LiquidDensity(S)));
}

float SlonkPrecip::ShowerAt(const FVector& Dir, double RadiusCm, const FVector& CloudWindCmS, double TimeSec, uint32 Seed, float Share)
{
	using namespace SlonkPrecipDetail;
	const float S = FMath::Clamp(Share, 0.f, 1.f);
	if (S <= 0.f) { return 0.f; }
	const FVector Place = Dir.GetSafeNormal() * RadiusCm;
	float Sum = 0.f;
	for (int32 K = 0; K < 2; ++K)
	{
		// Two generations of cells half a life apart, each fading in as it is born and out as it dies: their weights,
		// sin^2 and cos^2 of the same angle, always sum to one.
		const double Phase = TimeSec / ShowerLifeSec + 0.5 * K;
		const double Gen = FMath::FloorToDouble(Phase);
		const double F = Phase - Gen;
		// Where the cells over the place now were when this generation was born: back up the wind by its age.
		const FVector Born = (Place - CloudWindCmS * (F * ShowerLifeSec)) / ShowerCellCm;
		const uint32 H = Mix(Seed ^ Mix((uint32)(int64)Gen * 2u + (uint32)K + 0x9e3779b9u));
		const FVector Off((double)(Mix(H) & 0xffff), (double)(Mix(H ^ 0x68e31da4u) & 0xffff), (double)(Mix(H ^ 0xb5297a4du) & 0xffff));
		const float N = FMath::PerlinNoise3D(Born + Off * (1000.0 / 65535.0));
		const float W = FMath::Square(FMath::Sin((float)(UE_DOUBLE_PI * F)));
		// The ground under a cell: the noise over a threshold, the lower the more of it.
		const float T = FMath::Lerp(0.45f, -0.25f, S);
		Sum += W * FMath::SmoothStep(T, T + 0.2f, N);
	}
	return FMath::Clamp(Sum, 0.f, 1.f);
}

double SlonkPrecip::FallsAt(double AltKm, double BaseKm, double TopKm, const FSkyOver& Sky)
{
	const double Whole = 1.0 - FMath::SmoothStep(TopKm - 1.0, TopKm, AltKm);
	const double Broken = 1.0 - FMath::SmoothStep(BaseKm - 1.0, FMath::Min(BaseKm + 0.3, TopKm), AltKm);
	const double Sheet = FMath::SmoothStep(0.6f, 0.9f, Sky.Sheet) * FMath::SmoothStep(0.85f, 1.f, Sky.Cover);
	return FMath::Lerp(Broken, Whole, FMath::Max(Sheet, (double)FMath::SmoothStep(0.2f, 0.6f, Sky.Storm)));
}

SlonkPrecip::FPrecip SlonkPrecip::PrecipFor(const FPrecipInput& In)
{
	using namespace SlonkPrecipDetail;
	FPrecip P;
	const FSkyOver& Sky = In.Sky;
	const float Storm = Sky.Kind != EStormKind::None ? FMath::Clamp(Sky.Storm, 0.f, 1.f) : 0.f;
	// The air near the ground moves at a fifth of the wind at the clouds (an Earth's 30 m/s jets, 4 to 6 m/s near the
	// ground), twice that in a storm's gusts.
	const float Gust = Sky.Kind == EStormKind::Thunder || Sky.Kind == EStormKind::Dust ? 1.f + Storm : 1.f;
	P.WindCmS = (In.CloudWindCmS * (0.2 * Gust)).GetClampedToMaxSize(2500.0);
	const double GravityScale = FMath::Sqrt(FMath::Max(In.GravityCmS2, 1.0) / EarthGravityCmS2);

	// Ash from a lava world's plumes, wherever the storm is, whatever else falls.
	if (Sky.Kind == EStormKind::Ash) { P.Ash = FMath::SmoothStep(0.1f, 0.6f, Storm); }

	if (In.bClimate && Rains(In.Solvent))
	{
		const float Cover = FMath::Clamp(Sky.Cover, 0.f, 1.f);
		const float Sheet = FMath::Clamp(Sky.Sheet, 0.f, 1.f);
		const float Masses = FMath::Clamp(Sky.Masses, 0.f, 1.f);
		// Sheet cloud: drizzle from a deck that is thin, a steady rain from the thick heart of one.
		const float Deck = FMath::SmoothStep(0.9f, 0.99f, Cover);
		const float Thick = FMath::SmoothStep(0.7f, 0.95f, Masses);
		const float Steady = Deck * Sheet * (0.15f + 3.85f * Thick);
		// Heaped cloud where the sky is nearly all cloud: showers, in cells, the more of them the denser the cells; and in a
		// deep moist mass (its masses high), from a broken sky too, from half cover, as a field of heaps with towering
		// ones among it showers: the fewer the less cloud there is, their cells over less of the ground and lighter. (Under
		// the cover's cascade a heaped sky is often partly cloudy where it was whole or clear.)
		const float Towering = FMath::Max(FMath::SmoothStep(0.75f, 0.95f, Cover), FMath::SmoothStep(0.5f, 0.9f, Cover) * FMath::SmoothStep(0.65f, 0.9f, Masses))
			* (1.f - Sheet);
		const float Cell = Towering > 0.f ? ShowerAt(In.Dir, In.RadiusCm, In.CloudWindCmS, In.TimeSec, In.Seed, FMath::SmoothStep(0.4f, 0.9f, Sky.Cells) * FMath::SmoothStep(0.45f, 0.95f, Cover)) : 0.f;
		const float Shower = Towering * Cell * 8.f * (0.5f + Masses);
		// A thunderstorm: downpours in its cells (a field of their own), a steadier rain under its anvil between them.
		const float Thunder = Sky.Kind == EStormKind::Thunder ? Storm : 0.f;
		const float Down = Thunder > 0.f
			? Thunder * (2.f + 30.f * ShowerAt(In.Dir, In.RadiusCm, In.CloudWindCmS, In.TimeSec, Mix(In.Seed ^ 0x7f4a7c15u), 0.5f + 0.5f * Thunder))
			: 0.f;
		// (Where it seldom rains, out of the hearts of its showers alone: fewer of them, each as hard as anywhere, rather than all
		// of them a drizzle; and what a sheet of cloud gives by so much less. A thunderstorm rains wherever it comes.)
		const float Often = FMath::Clamp(In.Often, 0.f, 1.f), Seldom = 0.9f * (1.f - Often);
		const float Hearts = Seldom > 0.f ? FMath::Lerp(1.f, FMath::SmoothStep(Seldom, Seldom + 0.1f, Cell), FMath::SmoothStep(0.f, 0.2f, Seldom)) : 1.f;
		const float Aloft = Steady * Often + Shower * Hearts + Down;
		// What falls through air near its boiling point dries before it reaches the ground.
		const float Dry = (float)FMath::SmoothStep(0.7, 0.9, In.TempN);
		const float R = Aloft * (1.f - Dry);
		if (Aloft >= LeastMmPerHour) { P.Virga = Dry; }
		if (R >= LeastMmPerHour)
		{
			P.MmPerHour = R;
			P.Regime = Down >= FMath::Max(Steady, Shower) ? ERegime::Downpour
				: Shower > Steady ? ERegime::Showers
				: Thick < 0.35f ? ERegime::Drizzle : ERegime::Steady;
			// Frozen at the solvent's freezing point and under; sleet a little over it (snow reaches an Earth's ground to
			// about 2 C).
			P.Frozen = 1.f - (float)FMath::SmoothStep(0.003, 0.02, In.TempN);
			// The drops: drizzle's fine ones, else the rain's median as the Marshall-Palmer spectrum has it for the rate
			// (a millimetre at 1 mm/h, two at 30). They hold together larger where they weigh less.
			const double Hold = FMath::Clamp(FMath::Pow(EarthGravityCmS2 / FMath::Max(In.GravityCmS2, 1.0) / LiquidDensity(In.Solvent), 0.25), 0.8, 2.0);
			const double Median = P.Regime == ERegime::Drizzle ? 0.3 : FMath::Clamp(0.9 * FMath::Pow((double)R, 0.21), 0.5, 4.0);
			P.DropMm = (float)(Median * Hold);
			P.DropFallMS = DropFallMS(P.DropMm, In.GravityCmS2, In.Solvent);
			P.DropColor = DropTint(In.Solvent);
			P.DropColor.A = P.Regime == ERegime::Drizzle ? 0.3f : P.Regime == ERegime::Downpour ? 0.55f : 0.45f;
			// The flakes: big wet clumps near the freezing point, small dry ones in the cold, and in sleet, pellets of ice
			// that fall nearly as fast as rain.
			const float Sleet = 4.f * P.Frozen * (1.f - P.Frozen);
			const float Mild = (float)FMath::SmoothStep(-0.1, 0.0, In.TempN);
			P.FlakeMm = FMath::Lerp(FMath::Lerp(2.5f, 7.f, Mild), 2.f, Sleet);
			P.FlakeFallMS = (float)(FMath::Lerp(1.0, 2.5, (double)Sleet) * GravityScale);
			P.FlakeColor = FlakeTint(In.Solvent);
			P.FlakeColor.A = FMath::Lerp(0.85f, 0.6f, Sleet);
		}
	}
	if (P.Ash > 0.f)
	{
		// Grey flakes of ash drift down with the snow, if any, or alone.
		if (P.FlakeMm <= 0.f) { P.FlakeMm = 2.f; P.FlakeFallMS = (float)(0.8 * GravityScale); P.FlakeColor = AshTint; P.FlakeColor.A = 0.85f; }
		else
		{
			const float Share = P.Ash / (P.Ash + FMath::Max(P.MmPerHour * P.Frozen, 0.01f));
			P.FlakeColor = FMath::Lerp(P.FlakeColor, AshTint, Share);
			P.FlakeColor.A = FMath::Max(P.FlakeColor.A, 0.85f);
		}
	}
	return P;
}

SlonkPrecip::FPrecipFx SlonkPrecip::FxFor(const FPrecip& P, const FPrecipView& V)
{
	FPrecipFx F;
	F.Radius = FxRadiusCm;
	F.Inner = FxInnerCm;
	F.Wind = V.WindWorldCmS;
	F.Carry = V.CarryWorldCmS;
	F.CamVel = V.CamVelWorldCmS;
	// A drop's streak is drawn for a forty-fifth of a second, as a camera's shutter at about that blurs one (a drop of a
	// frame's length alone is a dot; a fifteenth made every drizzle a downpour).
	F.Streak = 0.045f;
	F.Swirl = 30.f;
	// Where the camera will be over the ground in half a drop's life (it rides the turning ground, as the drops do), no
	// further than half the ball's reach.
	F.Lead = ((V.CamVelWorldCmS - V.CarryWorldCmS) * (0.5 * DropLifeSec)).GetClampedToMaxSize(0.5 * FxRadiusCm);
	F.RainFall = FMath::Max(P.DropFallMS, 0.1f) * 100.f;
	F.FlakeFall = FMath::Max(P.FlakeFallMS, 0.1f) * 100.f;
	F.RainLife = DropLifeSec;
	F.FlakeLife = FlakeLifeSec;
	// A drop's streak a little wider than the drop, so the far ones are not lost between pixels; a flake its size.
	F.RainSize = 0.12f + 0.08f * P.DropMm;
	// A flake six times its size: blurred as it falls and turns, and clumped (at three times, a moderate snowfall was a
	// scatter of specks).
	F.FlakeSize = FMath::Max(P.FlakeMm, 0.5f) * 0.6f;
	const double Night = FMath::Clamp(V.Night, 0.0, 1.0);
	if (Night >= 1.0 || !P.Falls()) { return F; }
	// It lights itself (no cloud's shadow falls on it): dimmer as the clouds keep the sun off, and less seen as the light
	// goes. Not by the sun's whole share, as the herds' dust is: a drop shows the sky it refracts more than the sun on it,
	// and a white flake is lit by the whole bright sky of an overcast, so each keeps two fifths of its light under a deck
	// (by four fifths' dimming, a flake was the ground's grey, unseen against it).
	const float Lit = (float)(1.0 - 0.6 * FMath::Clamp(V.Shade, 0.0, 1.0));
	const float Seen = (float)(1.0 - 0.7 * Night);
	F.RainColor = FLinearColor(P.DropColor.R * Lit, P.DropColor.G * Lit, P.DropColor.B * Lit, P.DropColor.A * Seen);
	F.FlakeColor = FLinearColor(P.FlakeColor.R * Lit, P.FlakeColor.G * Lit, P.FlakeColor.B * Lit, P.FlakeColor.A * Seen);
	// How many out at a time, as the square root of the rate (a downpour's streaks do not hide the world entirely), born
	// as fast as they die.
	const double Liquid = P.MmPerHour * (1.0 - P.Frozen);
	const double Frozen = P.MmPerHour * P.Frozen;
	const double Scale = FMath::Max(V.Density, 0.0);
	const double Drops = FMath::Min(FMath::Sqrt(FMath::Max(Liquid, 0.0) / FullDropsMmH) * Scale, 1.0) * MaxDrops;
	const double Flakes = FMath::Min((FMath::Sqrt(FMath::Max(Frozen, 0.0) / FullFlakesMmH) + P.Ash) * Scale, 1.0) * MaxFlakes;
	F.RainRate = (float)(Drops / F.RainLife);
	F.FlakeRate = (float)(Flakes / F.FlakeLife);
	return F;
}

const TCHAR* SlonkPrecip::RegimeName(ERegime R)
{
	switch (R)
	{
	case ERegime::Drizzle: return TEXT("drizzle");
	case ERegime::Steady: return TEXT("steady rain");
	case ERegime::Showers: return TEXT("showers");
	case ERegime::Downpour: return TEXT("downpour");
	default: return TEXT("none");
	}
}

FString SlonkPrecip::Describe(const FPrecip& P)
{
	if (!P.Falls()) { return P.Virga > 0.f ? FString::Printf(TEXT("virga (%.0f%% dries aloft)"), P.Virga * 100.f) : FString(TEXT("none")); }
	FString S;
	if (P.MmPerHour > 0.f)
	{
		const TCHAR* What = P.Frozen >= 0.8f ? TEXT("snow") : P.Frozen > 0.2f ? TEXT("sleet") : RegimeName(P.Regime);
		S = FString::Printf(TEXT("%s %.2f mm/h, drops %.1f mm at %.1f m/s"), What, P.MmPerHour, P.DropMm, P.DropFallMS);
		if (P.Frozen > 0.f) { S += FString::Printf(TEXT(", %.0f%% frozen, flakes %.1f mm at %.1f m/s"), P.Frozen * 100.f, P.FlakeMm, P.FlakeFallMS); }
		if (P.Frozen > 0.2f) { S += FString::Printf(TEXT(" (%s)"), RegimeName(P.Regime)); }
	}
	if (P.Ash > 0.f) { S += FString::Printf(TEXT("%sash %.2f"), S.IsEmpty() ? TEXT("") : TEXT(", "), P.Ash); }
	if (P.Virga > 0.f) { S += FString::Printf(TEXT(", %.0f%% dries aloft"), P.Virga * 100.f); }
	return S;
}

float SlonkPrecip::StepWetness(float Wet, const FPrecip& P, double TempN, double Shade, double DtSec)
{
	const double W = FMath::Clamp((double)Wet, 0.0, 1.0);
	const double Dt = FMath::Max(DtSec, 0.0);
	const double Liquid = (double)P.MmPerHour * (1.0 - FMath::Clamp((double)P.Frozen, 0.0, 1.0));
	if (Liquid > 0.05)
	{
		// Its first half millimetre or so wets the ground through (an e-fold of 0.6 mm).
		return (float)(W + (1.0 - W) * (1.0 - FMath::Exp(-Liquid * Dt / (0.6 * 3600.0))));
	}
	// Dried over an hour and a half in mild air: twice as fast in a desert's heat, more slowly under a deck, ten times as
	// slowly frozen.
	double Tau = 1.5 * 3600.0 * (1.0 + 1.5 * FMath::Clamp(Shade, 0.0, 1.0)) / (1.0 + 2.0 * FMath::Max(TempN - 0.3, 0.0));
	if (TempN < 0.0) { Tau *= 10.0; }
	return (float)(W * FMath::Exp(-Dt / Tau));
}

float SlonkPrecip::WetnessFor(const FPrecip& P)
{
	return P.MmPerHour * (1.f - FMath::Clamp(P.Frozen, 0.f, 1.f)) > 0.2f ? 1.f : 0.f;
}
