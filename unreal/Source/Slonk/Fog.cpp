#include "Fog.h"

#include "HAL/IConsoleManager.h"

// What hangs in the air about the camera (M_PP_Fog over the scene). 0 draws none.
static TAutoConsoleVariable<int32> CVarWeatherFog(TEXT("slonk.Weather.Fog"), 1,
	TEXT("Fog in the low ground and off cool seas, and the veil of rain, snow, dust and ash over the distance, about the camera (1, the default; M_PP_Fog, none without it), or none (0)"));

// How thick it is drawn for its weather: 1 as worked out, 2 twice as thick.
static TAutoConsoleVariable<float> CVarWeatherFogDensity(TEXT("slonk.Weather.FogDensity"), 1.f,
	TEXT("How thick fog and the veil of what falls are drawn for their weather (1, the default, as worked out; 0 none)"));

bool SlonkFog::Enabled() { return CVarWeatherFog.GetValueOnGameThread() != 0; }
float SlonkFog::DensityScale() { return FMath::Max(CVarWeatherFogDensity.GetValueOnGameThread(), 0.f); }

namespace SlonkFogDetail
{
	/** A well-mixed 32 bits (the murmur finalizer). */
	uint32 FogMix(uint32 H)
	{
		H ^= H >> 16; H *= 0x85ebca6bu;
		H ^= H >> 13; H *= 0xc2b2ae35u;
		H ^= H >> 16;
		return H;
	}
	/** Whether a world's solvent lies as a liquid sea and so hangs as fog (molten rock and none do not). */
	bool FogLiquid(ESolvent S) { return S == ESolvent::Water || S == ESolvent::Ammonia || S == ESolvent::Methane || S == ESolvent::Acid; }
	/** A fog's albedo: water's white, methane's a little warm, ammonia's cold, sulphuric acid's faintly yellow. */
	FLinearColor FogTint(ESolvent S)
	{
		switch (S)
		{
		case ESolvent::Ammonia: return FLinearColor(0.94f, 0.97f, 1.f);
		case ESolvent::Methane: return FLinearColor(0.97f, 0.93f, 0.85f);
		case ESolvent::Acid: return FLinearColor(0.98f, 0.95f, 0.80f);
		default: return FLinearColor(0.96f, 0.97f, 1.f);
		}
	}
	const FLinearColor FogAshTint(0.34f, 0.32f, 0.30f);
	const FLinearColor FogIonTint(0.92f, 0.92f, 1.f);
	/** How far one sees through an extinction (per metre), 2% contrast. */
	constexpr double Koschmieder = 3.912;
	constexpr double FogHour = UE_DOUBLE_TWO_PI / 24.0;
	double FogWrap(double X)
	{
		X = FMath::Fmod(X, UE_DOUBLE_TWO_PI);
		return X < 0.0 ? X + UE_DOUBLE_TWO_PI : X;
	}
}

double SlonkFog::FFog::VisibilityM() const
{
	const double Ext = (double)FogExt + (double)VeilExt;
	return Ext > 1.0e-9 ? SlonkFogDetail::Koschmieder / Ext : 1.0e9;
}

SlonkFog::FDayAt SlonkFog::DayAt(const FVector& Up, const FVector& Sun, const FVector& Axis, double SpinRad, bool bLocked)
{
	FDayAt D;
	const FVector U = Up.GetSafeNormal();
	const FVector S = Sun.GetSafeNormal();
	D.SunUp = FVector::DotProduct(U, S);
	const FVector A = Axis.GetSafeNormal();
	if (bLocked || FMath::Abs(SpinRad) < 1.0e-12 || A.IsNearlyZero())
	{
		D.bTurns = false;
		return D;
	}
	D.Latitude = FMath::Asin(FMath::Clamp(FVector::DotProduct(U, A), -1.0, 1.0));
	D.Declination = FMath::Asin(FMath::Clamp(FVector::DotProduct(S, A), -1.0, 1.0));
	// The place's meridian and the way the ground goes round under it (Omega x r, as SlonkFauna::GroundCarryCmS has it):
	// a sun ahead of the place is the morning's, which it turns toward; the hour angle rises with time.
	const FVector Turn = SpinRad > 0.0 ? A : -A;
	const FVector Meridian = (U - Turn * FVector::DotProduct(U, Turn)).GetSafeNormal();
	if (Meridian.IsNearlyZero())
	{
		// At a pole the sun goes round at one height: no hour to the day.
		return D;
	}
	const FVector Ahead = FVector::CrossProduct(Turn, Meridian);
	D.HourAngle = -FMath::Atan2(FVector::DotProduct(S, Ahead), FVector::DotProduct(S, Meridian));
	return D;
}

FLinearColor SlonkFog::DeckAirLight(const FDeckAir& Air, double HeightM)
{
	const double Sh = FMath::Max((double)Air.ScaleHeightM, 1.0);
	const double Hb = FMath::Max((double)Air.BaseM, 0.0);
	const double Under = 1.0 - FMath::Exp(-FMath::Clamp(HeightM, 0.0, Hb) / Sh), AtBase = 1.0 - FMath::Exp(-Hb / Sh);
	const double Ag = 1.0 / 0.9;
	const auto F = [&](float Tau) { const double B = 0.75 * FMath::Max((double)Tau, 0.0); return (float)((Ag + B * Under) / (Ag + B * AtBase)); };
	return FLinearColor(F(Air.Tau.R), F(Air.Tau.G), F(Air.Tau.B), 1.f);
}

float SlonkFog::DeckSunShare(double Mu0)
{
	const double M = FMath::Max(Mu0, 0.0);
	return (float)FMath::Max(M * (2.0 / 3.0 + M) / (5.0 / 3.0), 0.02 * FMath::SmoothStep(-0.15, 0.05, Mu0));
}

float SlonkFog::NightFog(const FDayAt& D)
{
	using namespace SlonkFogDetail;
	if (!D.bTurns)
	{
		// No day: where the sun is down, the night's fog is always there.
		return 1.f - (float)FMath::SmoothStep(-0.2, 0.05, D.SunUp);
	}
	// The half-day: the hour angle at sunset (0 a polar night, pi a polar day).
	const double Cl = FMath::Cos(D.Latitude) * FMath::Cos(D.Declination);
	const double Sl = FMath::Sin(D.Latitude) * FMath::Sin(D.Declination);
	const double CosHalf = FMath::Abs(Cl) > 1.0e-9 ? -Sl / Cl : (Sl > 0.0 ? -1.0 : 1.0);
	const double Half = FMath::Acos(FMath::Clamp(CosHalf, -1.0, 1.0));
	const double Night = UE_DOUBLE_TWO_PI - 2.0 * Half;
	const double SinceRise = FogWrap(D.HourAngle + Half);
	const double SinceSet = FogWrap(D.HourAngle - Half);
	// It settles from two hours after sunset, full four hours on: as far as the night went by the morning, kept so
	// through the day (the fog that is left burns off; none forms by day).
	const double Formed = FMath::SmoothStep(2.0 * FogHour, 6.0 * FogHour, FMath::Min(SinceSet, Night));
	// Burnt off over two and a half hours after sunrise, longer where the sun stays low at noon (a winter's valley), never
	// past noon.
	const double SinNoon = FMath::Cos(D.Latitude - D.Declination);
	const double Burn = FMath::Min(2.5 * FogHour * FMath::Clamp(0.342 / FMath::Max(SinNoon, 0.05), 1.0, 4.0), Half);
	const double Left = SinceRise < 2.0 * Half ? 1.0 - FMath::SmoothStep(0.0, FMath::Max(Burn, 1.0e-4), SinceRise) : 1.0;
	double F = FMath::Min(Formed, Left);
	// Through a polar night it never lifts.
	F = FMath::Lerp(1.0, F, FMath::SmoothStep(0.0, 0.2, Half));
	return (float)FMath::Clamp(F, 0.0, 1.0);
}

float SlonkFog::RainExt(float MmPerHour, float DropMm, float FallMS)
{
	if (MmPerHour <= 0.f) { return 0.f; }
	// Drops of one size D falling at v carry a rate R = N (pi/6) D^3 v; they take the light of twice their cross-section,
	// N (pi/2) D^2: 3 R / (D v), with R in m/s and D in m. An Earth's 1 mm/h of 0.9 mm drops at 3.65 m/s: 0.25 a km.
	const double D = FMath::Max((double)DropMm, 0.1) * 1.0e-3;
	const double V = FMath::Max((double)FallMS, 0.3);
	return (float)(3.0 * ((double)MmPerHour / 3.6e6) / (D * V));
}

float SlonkFog::SnowExt(float MmPerHour)
{
	if (MmPerHour <= 0.f) { return 0.f; }
	// A millimetre of melt an hour leaves about a kilometre to see; three, under half a kilometre (snow's flakes are many,
	// wide and slow for the water in them).
	return (float)(3.9e-3 * FMath::Pow((double)MmPerHour, 0.75));
}

float SlonkFog::ChanceAt(const FVector& Dir, double RadiusCm, double TimeSec, double DaySec, uint32 Seed, uint32 Salt)
{
	using namespace SlonkFogDetail;
	// Cells about 400 km across (no fewer than a few over a small world), each lasting a day and a half, the next one
	// faded in over the last as it fades (keeping the field's spread), so it is smooth in place and time.
	const double K = FMath::Clamp(RadiusCm / 4.0e7, 2.0, 40.0);
	const double Life = 1.5 * (DaySec > 0.0 ? DaySec : 86400.0);
	const double T = TimeSec / Life;
	const double Gen = FMath::FloorToDouble(T);
	const double W = FMath::SmoothStep(0.0, 1.0, T - Gen);
	const uint32 Base = FogMix(Seed ^ (Salt * 0x9e3779b9u));
	auto Offset = [Base](int64 G)
	{
		const uint32 H = FogMix(Base + (uint32)G * 0x85ebca6bu);
		return FVector((double)(H & 1023u), (double)((H >> 10) & 1023u), (double)((H >> 20) & 1023u)) * 0.37;
	};
	const FVector P = Dir.GetSafeNormal() * K;
	const int64 G = (int64)Gen;
	const double N0 = FMath::PerlinNoise3D(P + Offset(G));
	const double N1 = FMath::PerlinNoise3D(P + Offset(G + 1));
	const double N = (N0 * (1.0 - W) + N1 * W) / FMath::Sqrt(FMath::Square(1.0 - W) + W * W);
	return (float)FMath::SmoothStep(-0.2, 0.25, N);
}

SlonkFog::FFog SlonkFog::FogFor(const FFogInput& In)
{
	using namespace SlonkFogDetail;
	FFog F;
	const SlonkPrecip::FSkyOver& Sky = In.Sky;
	const float Scale = DensityScale();
	const float Storm = Sky.Kind != EStormKind::None ? FMath::Clamp(Sky.Storm, 0.f, 1.f) : 0.f;

	// The fog of the world's own liquid: only where its air has a climate and its seas are a liquid's.
	if (In.bClimate && FogLiquid(In.Solvent))
	{
		const double T = In.TempN;
		const float Wind = (float)FMath::Max(In.WindMS, 0.0);
		const float Night = NightFog(In.Day);
		// In the low ground after a clear, calm night, where the world runs wet and its air is neither hot (a desert's)
		// nor deep frozen: thick at dawn in the valleys, gone by the late morning.
		{
			const float Land = FMath::SmoothStep(0.35f, 0.75f, In.LandShare);
			const float Clear = 1.f - FMath::SmoothStep(0.4f, 0.85f, Sky.Cover);
			const float Calm = 1.f - FMath::SmoothStep(2.5f, 6.f, Wind);
			const float Wet = FMath::SmoothStep(0.1f, 0.55f, In.Moisture);
			const float Mild = (1.f - (float)FMath::SmoothStep(0.45, 0.7, T)) * (float)FMath::SmoothStep(-0.25, -0.05, T);
			const float Base = Land * Clear * Calm * Wet * Mild * Night;
			F.ValleyShare = Base > 0.f ? Base * ChanceAt(In.Dir, In.RadiusCm, In.TimeSec, In.DaySec, In.Seed, 1u) : 0.f;
		}
		// Off a cool sea, where the ground holds its low deck there: over the sea and along its coasts, thickest by night,
		// lifted into the deck by a gale; on most days there.
		{
			const float Deck = FMath::SmoothStep(0.02f, 0.12f, Sky.GroundDeck);
			const float Near = 1.f - FMath::SmoothStep(0.6f, 0.95f, In.LandShare);
			const float Gale = 1.f - FMath::SmoothStep(9.f, 15.f, Wind);
			const float Mild = (float)FMath::SmoothStep(-0.1, 0.02, T) * (1.f - (float)FMath::SmoothStep(0.5, 0.75, T));
			const float Base = Deck * Near * Gale * Mild * (0.5f + 0.5f * Night);
			F.SeaShare = Base > 0.f ? Base * (0.35f + 0.65f * ChanceAt(In.Dir, In.RadiusCm, In.TimeSec, In.DaySec, In.Seed, 2u)) : 0.f;
		}
		if (In.Force == 1) { F.ValleyShare = 1.f; F.SeaShare = 0.f; }
		else if (In.Force == 2) { F.ValleyShare = 0.f; F.SeaShare = 1.f; }
		if (F.ValleyShare >= F.SeaShare && F.ValleyShare > 0.01f)
		{
			// About 200 m to see in it at its thickest; a few tens of metres deep when thin, 180 deep at its thickest, over the low
			// ground about, its top an inversion's lid a few metres across.
			const float S = F.ValleyShare;
			F.Kind = EFogKind::Valley;
			F.FogExt = 0.02f * S * Scale;
			const float Depth = 20.f + 160.f * S;
			F.FogTopM = (float)In.LowM + Depth;
			F.FogSoftM = 4.f + 0.05f * Depth;
		}
		else if (F.SeaShare > 0.01f)
		{
			// About 350 m to see in it at its thickest, up to 400 m over the sea: the hills along the coast stand out of it.
			const float S = F.SeaShare;
			F.Kind = EFogKind::Sea;
			F.FogExt = 0.011f * S * Scale;
			F.FogTopM = 100.f + 300.f * S;
			F.FogSoftM = 10.f + 0.04f * F.FogTopM;
		}
		F.FogColor = FogTint(In.Solvent);
	}

	// The veil of what falls, from the ground to the clouds, and a storm's murk: their extinctions summed, their colour,
	// top and softness by each one's share.
	// How far each reaches along the ground about the camera: a shower's or a downpour's cell a few kilometres across, a
	// deck's rain and snow and a storm's murk all about.
	struct FPart { EVeilKind Kind; float Ext; float TopM; float SoftM; FLinearColor Color; float ReachM; };
	const float Wide = 6.0e4f;
	FPart Parts[4];
	int32 N = 0;
	const SlonkPrecip::FPrecip& P = In.Precip;
	const float CloudBase = (float)FMath::Max(In.CloudBaseM, 300.0);
	if (P.MmPerHour > 0.f)
	{
		const float Frozen = FMath::Clamp(P.Frozen, 0.f, 1.f);
		const float Rain = RainExt(P.MmPerHour, P.DropMm, P.DropFallMS);
		const float Snow = SnowExt(P.MmPerHour);
		const float Ext = FMath::Lerp(Rain, Snow, Frozen);
		const float Cell = P.Regime == SlonkPrecip::ERegime::Showers ? (float)(SlonkPrecip::ShowerCellCm * 0.005) : P.Regime == SlonkPrecip::ERegime::Downpour ? 5000.f : Wide;
		Parts[N++] = { Frozen >= 0.5f ? EVeilKind::Snow : EVeilKind::Rain, Ext, CloudBase, 150.f,
			FMath::Lerp(FLinearColor(0.90f, 0.92f, 0.95f), FLinearColor(0.95f, 0.96f, 0.98f), Frozen), Cell };
	}
	if (Sky.Kind == EStormKind::Dust && Storm > 0.f)
	{
		// A dust storm's wall: 300 m to see at its thickest, up to two or three kilometres.
		const float Dust = FMath::SmoothStep(0.15f, 0.7f, Storm);
		if (Dust > 0.f) { Parts[N++] = { EVeilKind::Dust, Dust * (float)(Koschmieder / 300.0), 1500.f + 1500.f * Dust, 400.f, In.DustColor, Wide }; }
	}
	if (P.Ash > 0.f)
	{
		Parts[N++] = { EVeilKind::Ash, P.Ash * (float)(Koschmieder / 600.0), 3000.f, 500.f, FogAshTint, Wide };
	}
	if (Sky.Kind == EStormKind::Ion && Storm > 0.f)
	{
		// An ion storm's charged air: a thin haze (8 km to see) glowing faintly of itself.
		const float Ion = FMath::SmoothStep(0.2f, 0.8f, Storm);
		if (Ion > 0.f)
		{
			Parts[N++] = { EVeilKind::Ion, Ion * (float)(Koschmieder / 8000.0), CloudBase, 300.f, FogIonTint, Wide };
			F.Glow = In.IonGlow * Ion;
		}
	}
	float Sum = 0.f, Most = 0.f;
	FLinearColor Col = FLinearColor::Black;
	float Top = 0.f, Soft = 0.f;
	for (int32 I = 0; I < N; ++I)
	{
		const FPart& Q = Parts[I];
		if (Q.Ext <= 0.f) { continue; }
		Sum += Q.Ext;
		Col += Q.Color * Q.Ext;
		Top += Q.TopM * Q.Ext;
		Soft += Q.SoftM * Q.Ext;
		if (Q.Ext > Most) { Most = Q.Ext; F.Veil = Q.Kind; F.VeilReachM = Q.ReachM; }
	}
	if (Sum > 0.f)
	{
		F.VeilExt = Sum * Scale;
		F.VeilColor = Col / Sum;
		F.VeilColor.A = 1.f;
		F.VeilTopM = Top / Sum;
		F.VeilSoftM = Soft / Sum;
	}
	if (F.VeilExt <= 0.f) { F.Veil = EVeilKind::None; }
	if (F.FogExt <= 0.f) { F.Kind = EFogKind::None; }
	return F;
}

const TCHAR* SlonkFog::KindName(EFogKind K)
{
	switch (K)
	{
	case EFogKind::Valley: return TEXT("fog in the low ground");
	case EFogKind::Sea: return TEXT("sea fog");
	default: return TEXT("no fog");
	}
}

const TCHAR* SlonkFog::VeilName(EVeilKind K)
{
	switch (K)
	{
	case EVeilKind::Rain: return TEXT("rain");
	case EVeilKind::Snow: return TEXT("snow");
	case EVeilKind::Dust: return TEXT("dust");
	case EVeilKind::Ash: return TEXT("ash");
	case EVeilKind::Ion: return TEXT("charged air");
	default: return TEXT("none");
	}
}

FString SlonkFog::Describe(const FFog& F)
{
	FString S;
	if (F.Kind != EFogKind::None)
	{
		S = FString::Printf(TEXT("%s (%.0f m to see) up to %.0f m over the sea"), KindName(F.Kind), SlonkFogDetail::Koschmieder / FMath::Max(F.FogExt, 1.0e-9f), F.FogTopM);
	}
	else
	{
		S = KindName(F.Kind);
	}
	S += FString::Printf(TEXT(" (night's %.2f, sea's %.2f)"), F.ValleyShare, F.SeaShare);
	if (F.Veil != EVeilKind::None)
	{
		S += FString::Printf(TEXT("; veil of %s (%.1f km to see) up to %.0f m"), VeilName(F.Veil), SlonkFogDetail::Koschmieder / FMath::Max(F.VeilExt, 1.0e-9f) / 1000.0, F.VeilTopM);
	}
	if (F.Hangs()) { S += FString::Printf(TEXT("; %.0f m to see along the ground"), F.VisibilityM()); }
	return S;
}
