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

	float WorkingLength(EStarshipClass Class)
	{
		switch (Class)
		{
		case EStarshipClass::Miranda: case EStarshipClass::Freighter: return 24300.f;
		case EStarshipClass::Excelsior: return 46700.f;
		case EStarshipClass::Visitor: return 36000.f;
		case EStarshipClass::D7: return 22800.f;
		case EStarshipClass::Ktinga: case EStarshipClass::KtingaFlagship: return 21400.f;
		case EStarshipClass::RomulanBirdOfPrey: return 13100.f;
		case EStarshipClass::RomulanStormwing: return 34000.f;
		case EStarshipClass::Dderidex: return 135300.f;
		case EStarshipClass::RomulanScout: return 9600.f;
		case EStarshipClass::RomulanEscort: return 24600.f;
		case EStarshipClass::RomulanHeavyWarbird: return 158000.f;
		case EStarshipClass::OrionPirate: return 17200.f;
		case EStarshipClass::OrionMerchant: return 24800.f;
		case EStarshipClass::OrionInterceptor: return 4800.f;
		case EStarshipClass::AndorianEscort: return 15400.f;
		case EStarshipClass::AndorianCruiser: return 32400.f;
		case EStarshipClass::AndorianPatrol: return 9200.f;
		case EStarshipClass::VulcanSurvey: return 18600.f;
		case EStarshipClass::VulcanCruiser: return 35200.f;
		case EStarshipClass::VulcanLaunch: return 2992.f;
		case EStarshipClass::TellariteCruiser: return 23200.f;
		case EStarshipClass::TellariteFreighter: return 28200.f;
		case EStarshipClass::TellariteTug: return 11600.f;
		default: return 30500.f;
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
		return { Class, Key, float(Base * Dimensions.FRandRange(.92f, 1.08f)) };
	}

	FLayout Layout(EStarshipClass Class, int32 Seed)
	{
		FRandomStream Shape(Seed ^ 0x154e7b);
		if (Class == EStarshipClass::Freighter)
		{
			return { Shape.RandRange(3, 6), float(Shape.FRandRange(.155f, .195f)), float(Shape.FRandRange(.04f, .065f)) };
		}
		return { Shape.RandRange(3, 6), float(Shape.FRandRange(.23f, .34f)), float(Shape.FRandRange(.05f, .16f)) };
	}
}
