// Slonk - the sections of a ship as a captain speaks of them. (The sections themselves are in ShipSectors.cpp.)
#include "SectorNames.h"

namespace SlonkSectors
{
	const TCHAR* PartWords(EPart Part)
	{
		static const TCHAR* const Words[(int32)EPart::Count] = {
			TEXT("engine|engines|nacelle|nacelles|warp nacelle|warp nacelles|warp engine|warp engines|warp drive|impulse engine|impulse engines|impulse drive|drive|drives|coil|coils|warp coil|warp coils|propulsion"),
			TEXT("phaser|phasers|phaser bank|phaser banks|disruptor|disruptors|disruptor bank|disruptor banks|beam bank|beam banks|beam weapons|bank|banks|cutter|cutters|cutting beam|cutting beams|gun|guns"),
			TEXT("torpedo tube|torpedo tubes|tube|tubes|torpedo launcher|torpedo launchers|launcher|launchers|torpedo bay|torpedo room|torpedoes"),
			TEXT("shield|shields|shield generator|shield generators|shield grid|shield emitter|shield emitters|deflector|deflectors|deflector shield|deflector shields"),
			TEXT("weapon|weapons|weapon system|weapon systems|weapons system|weapons systems|weapons array|weapon banks|weapons banks") };
		return Words[FMath::Clamp((int32)Part, 0, (int32)EPart::Count - 1)];
	}
	const TCHAR* WhereWords(EWhere Where)
	{
		static const TCHAR* const Words[(int32)EWhere::Count] = { TEXT(""), TEXT("port|left|port side"), TEXT("starboard|right|starboard side"), TEXT("forward|fore|front"), TEXT("aft|rear|stern"), TEXT("upper|top|dorsal"), TEXT("lower|bottom|ventral") };
		return Words[FMath::Clamp((int32)Where, 0, (int32)EWhere::Count - 1)];
	}

	static const TCHAR* Called(EPart Part, bool bOne)
	{
		static const TCHAR* const One[(int32)EPart::Count] = { TEXT("engine"), TEXT("beam bank"), TEXT("torpedo tube"), TEXT("shield grid"), TEXT("weapons") };
		static const TCHAR* const All[(int32)EPart::Count] = { TEXT("engines"), TEXT("beam banks"), TEXT("torpedo tubes"), TEXT("shield grid"), TEXT("weapons") };
		return (bOne ? One : All)[FMath::Clamp((int32)Part, 0, (int32)EPart::Count - 1)];
	}
	FString SayPart(EPart Part, EWhere Where)
	{
		static const TCHAR* const Sides[(int32)EWhere::Count] = { TEXT(""), TEXT("port "), TEXT("starboard "), TEXT("forward "), TEXT("aft "), TEXT("upper "), TEXT("lower ") };
		// (There is one grid for all the shields, wherever it was looked for.)
		return Part == EPart::Shields ? FString(Called(Part, true)) : FString(Sides[FMath::Clamp((int32)Where, 0, (int32)EWhere::Count - 1)]) + Called(Part, Where != EWhere::Anywhere);
	}
	FString SaySector(const FSector& Sector) { return Sector.Id.ToString().ToLower().Replace(TEXT("stbd"), TEXT("starboard")); }

	static bool Is(const FSector& S, EPart Part)
	{
		switch (Part)
		{
			case EPart::Engines: return S.System == ESystem::Drive;
			case EPart::Banks: return S.System == ESystem::Beam;
			case EPart::Tubes: return S.System == ESystem::Launcher;
			case EPart::Shields: return S.System == ESystem::Shields;
			case EPart::Weapons: return S.System == ESystem::Beam || S.System == ESystem::Launcher;
			default: return false;
		}
	}
	/** (By where it is on her, and not by its name: three engines in a row have numbers for names.) */
	static bool IsAt(const FSector& S, EWhere Where)
	{
		const double Off = S.Radius * 0.1;
		switch (Where)
		{
			case EWhere::Port: return S.Aim.Y < -Off;
			case EWhere::Starboard: return S.Aim.Y > Off;
			case EWhere::Fore: return S.Aim.X > Off;
			case EWhere::Aft: return S.Aim.X < -Off;
			case EWhere::Above: return S.Aim.Z > Off;
			case EWhere::Below: return S.Aim.Z < -Off;
			default: return true;
		}
	}

	int32 FindPart(const FLayout& Ship, EPart Part, EWhere Where, const FVector& From, FString* WhyNot)
	{
		if (Part == EPart::Shields) { Where = EWhere::Anywhere; }
		int32 Best = INDEX_NONE, Had = 0; double Least = TNumericLimits<double>::Max(); bool bFed = false;
		for (int32 i = 0; i < Ship.Sites.Num(); ++i)
		{
			const FSector& S = Ship.Sites[i]; if (!Is(S, Part) || !IsAt(S, Where)) { continue; }
			++Had; if (S.LocalPower() <= 0.f) { continue; }
			// (One that has no power left to it is worth no shot while another has.)
			const bool bHas = S.Power() > 0.f; const double Off = FVector::DistSquared(S.Aim, From);
			if (Best == INDEX_NONE || (bHas && !bFed) || (bHas == bFed && Off < Least)) { Best = i; Least = Off; bFed = bHas; }
		}
		if (Best == INDEX_NONE && WhyNot)
		{
			const bool bMany = Where == EWhere::Anywhere && Part != EPart::Shields; const FString Its = SayPart(Part, Where);
			*WhyNot = Had > 0 ? FString::Printf(TEXT("Her %s %s out already, Captain."), *Its, bMany || Part == EPart::Weapons ? TEXT("are") : TEXT("is")) : FString::Printf(TEXT("She has no %s, Captain."), *Its);
		}
		return Best + 1;
	}
}
