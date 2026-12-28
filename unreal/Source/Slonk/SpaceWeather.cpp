#include "SpaceWeather.h"
#include "Aurora.h"
#include "CrewRoster.h"
#include "GameClock.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

namespace
{
	constexpr double SwxAuKm = 1.495978707e8;
	/** The most ejections a day worth telling apart: a young star's flares by the hour are one long storm. */
	constexpr double SwxMostPerDay = 6.0;
	/** How far off its speed for its strength an ejection may be, either way. */
	constexpr float SwxSpeedSpread = 0.2f;

	/** A hash of an interval of a star's to 0..1. */
	float SwxHash01(uint32 Seed, int64 K, uint32 Salt)
	{
		uint32 H = HashCombine(Seed, HashCombine(GetTypeHash(K), Salt));
		H ^= H >> 16; H *= 0x7feb352du; H ^= H >> 15; H *= 0x846ca68bu; H ^= H >> 16;
		return (H & 0xFFFFFF) / 16777216.f;
	}

	float SwxSpeedKmS(float Strength) { return FMath::Lerp(400.f, 2400.f, Strength); }

	/** How long a storm lasts on a world: most of a day and a night where the Earth is, longer the further the cloud has
	 *  spread on its way and the slower it comes. */
	double SwxLastsS(double Au, float SpeedKmS)
	{
		return FMath::Clamp(26.0 * FMath::Pow(FMath::Max(Au, 0.01), 0.7) * FMath::Sqrt(900.0 / FMath::Max((double)SpeedKmS, 100.0)), 2.5, 150.0) * 3600.0;
	}
}

float FWorldStorm::At(double TimeS) const
{
	const double Age = TimeS - ArrivesS;
	if (Age <= 0.0 || Age >= LastsS) { return 0.f; }
	// Its front crosses the world in minutes; the half hour is what the field takes to answer.
	const float Up = FMath::SmoothStep(0.f, 1800.f, (float)Age);
	const float Down = 1.f - FMath::SmoothStep(0.3f, 1.f, (float)(Age / LastsS));
	return Strength * Up * Down;
}

void SlonkSpaceWeather::FlaresBetween(const FStarActivity& Star, double FromS, double ToS, TArray<FStarFlare>& Out)
{
	Out.Reset();
	if (Star.Seed == 0u || Star.FlaresPerDay < 0.01f || ToS <= FromS) { return; }
	// One an interval, at a hashed moment in it.
	const double Every = 86400.0 / FMath::Min((double)Star.FlaresPerDay, SwxMostPerDay);
	for (int64 k = (int64)FMath::FloorToDouble(FromS / Every), Last = (int64)FMath::FloorToDouble(ToS / Every); k <= Last; ++k)
	{
		FStarFlare F;
		F.TimeS = ((double)k + SwxHash01(Star.Seed, k, 0x71u)) * Every;
		if (F.TimeS < FromS || F.TimeS >= ToS) { continue; }
		// Many weak ones to each strong one, and at the cycle's maximum more of the strong.
		F.Strength = FMath::Pow(SwxHash01(Star.Seed, k, 0x72u), 3.f / (1.f + 0.7f * Star.CycleAt(F.TimeS)));
		F.bEjection = F.Strength >= EjectionFrom;
		if (F.bEjection)
		{
			// From within thirty degrees of the equator, the nearer it the more often.
			const float Lat = FMath::DegreesToRadians(30.f) * (SwxHash01(Star.Seed, k, 0x73u) + SwxHash01(Star.Seed, k, 0x74u) - 1.f);
			const float Lon = 2.f * PI * SwxHash01(Star.Seed, k, 0x75u);
			F.Dir = FVector(FMath::Cos(Lat) * FMath::Cos(Lon), FMath::Cos(Lat) * FMath::Sin(Lon), FMath::Sin(Lat));
			F.HalfWidth = FMath::DegreesToRadians(FMath::Lerp(28.f, 65.f, F.Strength));
			F.SpeedKmS = SwxSpeedKmS(F.Strength) * (1.f + SwxSpeedSpread * (2.f * SwxHash01(Star.Seed, k, 0x76u) - 1.f));
		}
		Out.Add(F);
	}
}

bool SlonkSpaceWeather::Reaches(const FStarFlare& Flare, const FVector& FromStar, double Au, FWorldStorm& Out)
{
	if (!Flare.bEjection) { return false; }
	const float Off = (float)FMath::Acos(FMath::Clamp(FVector::DotProduct(Flare.Dir, FromStar), -1.0, 1.0));
	// Whole across the inner half of its cone, nothing at its edge.
	const float Share = 1.f - FMath::SmoothStep(0.5f * Flare.HalfWidth, Flare.HalfWidth, Off);
	if (Share <= 0.01f) { return false; }
	Out.LeftS = Flare.TimeS;
	Out.ArrivesS = Flare.TimeS + FMath::Max(Au, 0.001) * SwxAuKm / FMath::Max(Flare.SpeedKmS, 1.f);
	Out.Strength = Flare.Strength * Share;
	Out.LastsS = SwxLastsS(Au, Flare.SpeedKmS);
	Out.SpeedKmS = Flare.SpeedKmS;
	return true;
}

void SlonkSpaceWeather::StormsFor(const FStarActivity& Star, const FVector& FromStar, double Au, double TimeS, TArray<FWorldStorm>& Out)
{
	Out.Reset();
	// Back to the slowest that could still be there.
	const float Slowest = SwxSpeedKmS(EjectionFrom) * (1.f - SwxSpeedSpread);
	const double Back = FMath::Max(Au, 0.001) * SwxAuKm / Slowest + SwxLastsS(Au, Slowest);
	TArray<FStarFlare> Flares;
	FlaresBetween(Star, TimeS - Back, TimeS, Flares);
	for (const FStarFlare& F : Flares)
	{
		FWorldStorm S;
		if (Reaches(F, FromStar, Au, S) && S.ArrivesS + S.LastsS > TimeS) { Out.Add(S); }
	}
	Out.Sort([](const FWorldStorm& A, const FWorldStorm& B) { return A.ArrivesS < B.ArrivesS; });
}

float SlonkSpaceWeather::StrengthNow(const TArray<FWorldStorm>& Storms, double TimeS)
{
	float Most = 0.f;
	for (const FWorldStorm& S : Storms) { Most = FMath::Max(Most, S.At(TimeS)); }
	return Most;
}

const FWorldStorm* SlonkSpaceWeather::NextOf(const TArray<FWorldStorm>& Storms, double TimeS, float AtLeast)
{
	for (const FWorldStorm& S : Storms) { if (S.ArrivesS > TimeS && S.Strength >= AtLeast) { return &S; } }
	return nullptr;
}

double SlonkSpaceWeather::Now(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (const UGameInstance* Game = World ? World->GetGameInstance() : nullptr)
	{
		if (const UCrewRosterSubsystem* Crew = Game->GetSubsystem<UCrewRosterSubsystem>()) { return Crew->GetExactHours() * 3600.0; }
	}
	if (UGameClockSubsystem* Clock = UGameClockSubsystem::Get(WorldContext)) { return Clock->GetSeconds(); }
	return World ? World->GetTimeSeconds() : 0.0;
}

FString SlonkSpaceWeather::Say(double Seconds)
{
	static const TCHAR* Words[] = { TEXT("no"), TEXT("one"), TEXT("two"), TEXT("three"), TEXT("four"), TEXT("five"), TEXT("six"), TEXT("seven"), TEXT("eight"), TEXT("nine"), TEXT("ten"), TEXT("eleven"), TEXT("twelve") };
	const auto Of = [](int32 N, const TCHAR* Unit)
	{
		return FString::Printf(TEXT("%s %s%s"), N >= 0 && N <= 12 ? Words[N] : *FString::FromInt(N), Unit, N == 1 ? TEXT("") : TEXT("s"));
	};
	const double Hours = FMath::Max(Seconds, 0.0) / 3600.0;
	if (Hours < 0.95) { return Of(FMath::Max(FMath::RoundToInt32(Hours * 6.0) * 10, 10), TEXT("minute")); }
	if (Hours < 47.5) { return Of(FMath::RoundToInt32(Hours), TEXT("hour")); }
	return Of(FMath::RoundToInt32(Hours / 24.0), TEXT("day"));
}
