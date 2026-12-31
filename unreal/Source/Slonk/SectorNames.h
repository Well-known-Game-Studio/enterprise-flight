// Slonk - the sections of a ship as a captain speaks of them: "her port nacelle", "their weapons". What is meant by it is worked out on
// the ship that it is said of, for no two peoples build alike: one has nacelles, another a ring, and a freighter no tubes at all.
#pragma once

#include "CoreMinimal.h"
#include "ShipSectors.h"

namespace SlonkSectors
{
	/** What is asked for. (Weapons: the banks or the tubes, whichever is easier to get at.) */
	enum class EPart : uint8 { Engines, Banks, Tubes, Shields, Weapons, Count };
	enum class EWhere : uint8 { Anywhere, Port, Starboard, Fore, Aft, Above, Below, Count };

	/** All that it may be called, with a bar between. */
	const TCHAR* PartWords(EPart Part);
	const TCHAR* WhereWords(EWhere Where);
	/** "Port engine", "engines", "forward torpedo tube". */
	SLONK_API FString SayPart(EPart Part, EWhere Where);
	/** "Port drive", "starboard bank": as the scan has it, in whole words. */
	SLONK_API FString SaySector(const FSector& Sector);
	/** Which of her sections that is, counted from one as on the tactical display. Of several, the nearest to us (From: where we are, in her
	 *  own space) that is still working. 0 when there is none to aim at, and why. */
	SLONK_API int32 FindPart(const FLayout& Ship, EPart Part, EWhere Where, const FVector& From, FString* WhyNot = nullptr);
}
