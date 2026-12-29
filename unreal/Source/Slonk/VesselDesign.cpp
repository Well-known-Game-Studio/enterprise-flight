#include "VesselDesign.h"
#include "Fleet.h"
#include "Misc/Crc.h"

namespace SlonkDesign
{
	const TCHAR* ClassName(EStarshipClass Class)
	{
		switch (Class)
		{
		case EStarshipClass::Constitution: return TEXT("Constitution");
		case EStarshipClass::Miranda: return TEXT("Miranda");
		case EStarshipClass::Excelsior: return TEXT("Excelsior");
		case EStarshipClass::Freighter: return TEXT("Freighter");
		case EStarshipClass::D7: return TEXT("D7");
		case EStarshipClass::Ktinga: return TEXT("K't'inga");
		case EStarshipClass::KtingaFlagship: return TEXT("K't'inga flagship");
		case EStarshipClass::RomulanBirdOfPrey: return TEXT("Romulan Bird-of-Prey");
		case EStarshipClass::RomulanStormwing: return TEXT("Stormwing");
		case EStarshipClass::Dderidex: return TEXT("D'deridex");
		case EStarshipClass::TellariteCruiser: return TEXT("Tellarite cruiser");
		case EStarshipClass::TellariteFreighter: return TEXT("Tellarite freighter");
		case EStarshipClass::TellariteTug: return TEXT("Tellarite salvage tug");
		case EStarshipClass::VulcanLaunch: return TEXT("Vulcan auxiliary launch");
		case EStarshipClass::VulcanSurvey: return TEXT("Vulcan survey ship");
		case EStarshipClass::VulcanCruiser: return TEXT("Vulcan cruiser");
		case EStarshipClass::AndorianEscort: return TEXT("Andorian escort");
		case EStarshipClass::AndorianCruiser: return TEXT("Andorian cruiser");
		case EStarshipClass::AndorianPatrol: return TEXT("Andorian patrol ship");
		case EStarshipClass::OrionPirate: return TEXT("Orion raider");
		case EStarshipClass::OrionMerchant: return TEXT("Orion merchant");
		case EStarshipClass::OrionInterceptor: return TEXT("Orion interceptor");
		case EStarshipClass::RomulanScout: return TEXT("Romulan scout");
		case EStarshipClass::RomulanEscort: return TEXT("Romulan escort");
		case EStarshipClass::RomulanHeavyWarbird: return TEXT("Romulan heavy warbird");
		default: return TEXT("Unidentified");
		}
	}

	EStarshipClass ResolveShip(EStarshipClass Class, FRandomStream& Stream)
	{
		if (Class != EStarshipClass::Auto) { return Class; }
		const float P = Stream.FRand();
		return P < .5f ? EStarshipClass::Constitution : P < .8f ? EStarshipClass::Miranda : EStarshipClass::Excelsior;
	}

	EStationStyle ResolveStation(EStationStyle Style, FRandomStream& Stream)
	{
		if (Style != EStationStyle::Auto) { return Style; }
		const float P = Stream.FRand();
		return P < .35f ? EStationStyle::Spacedock : P < .55f ? EStationStyle::K7 : P < .70f ? EStationStyle::Regula :
			P < .82f ? EStationStyle::Ring : P < .92f ? EStationStyle::Campus : EStationStyle::Relay;
	}

	FRecipe Patrol(const FString& Registry, const FFleetShip* Record)
	{
		// Keep established assignments, including the Enterprise's original sister ships.
		// Other names (including numbered successors) resolve without consuming the traffic stream.
		FString N = Registry;
		N.RemoveFromStart(TEXT("USS "));
		const int32 Key = int32(FCrc::StrCrc32(*Registry) & 0x7fffffff);
		FRandomStream Choice(Key ^ 0x42b983);
		EStarshipClass Class = ResolveShip(EStarshipClass::Auto, Choice);
		if (N == TEXT("Reliant") || N == TEXT("Saratoga") || N == TEXT("Valiant")) { Class = EStarshipClass::Miranda; }
		if (N == TEXT("Hood") || N == TEXT("Potemkin") || N == TEXT("Lexington") || N == TEXT("Farragut") || N == TEXT("Melbourne") || N == TEXT("Repulse") || N == TEXT("Gage") || N == TEXT("Fearless") || N == TEXT("Berlin")) { Class = EStarshipClass::Excelsior; }
		if (N == TEXT("Lantree") || N == TEXT("Brattain") || N == TEXT("Tecumseh") || N == TEXT("Shenandoah")) { Class = EStarshipClass::Miranda; }
		if (N == TEXT("Excalibur") || N == TEXT("Yorktown") || N == TEXT("Exeter") || N == TEXT("Constellation") ||
			N == TEXT("Defiant") || N == TEXT("Intrepid") || N == TEXT("Kongo") || N == TEXT("Republic") || N == TEXT("Enterprise"))
		{
			Class = EStarshipClass::Constitution;
		}
		if (Record && !Record->bLost)
		{
			for (const auto Known : { EStarshipClass::Miranda, EStarshipClass::Excelsior, EStarshipClass::Constitution })
			{
				if (Record->ShipClass == ClassName(Known)) { Class = Known; break; }
			}
			if (Record->HullVersion > 0 && FMath::IsFinite(Record->HullLengthCm) && Record->HullLengthCm > 0.f)
			{
				return { Class, Record->HullSeed, Record->HullLengthCm, Record->HullVersion };
			}
		}
		const float Base = Class == EStarshipClass::Miranda ? 24300.f : Class == EStarshipClass::Excelsior ? 46700.f : 30500.f;
		FRandomStream Dimensions(Key ^ 0x59d274);
		return { Class, Key, static_cast<float>(Base * Dimensions.FRandRange(.92f, 1.08f)) };
	}

	FLayout Layout(EStarshipClass Class, int32 Seed)
	{
		FRandomStream Shape(Seed ^ 0x154e7b);
		if (Class == EStarshipClass::Freighter)
		{
			return { Shape.RandRange(3, 6), static_cast<float>(Shape.FRandRange(.155f, .195f)), static_cast<float>(Shape.FRandRange(.04f, .065f)) };
		}
		return { Shape.RandRange(3, 6), static_cast<float>(Shape.FRandRange(.23f, .34f)), static_cast<float>(Shape.FRandRange(.05f, .16f)) };
	}
}
