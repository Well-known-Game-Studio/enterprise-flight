// Slonk - who comes by: ships of other peoples that turn up in the system the Enterprise is in, are about there for a while and
// go on, by whose space it is; and what one says that has met us before. (They are ASpaceTraffic's to bring and to take away.)
#pragma once

#include "CoreMinimal.h"
#include "ShipMind.h"
#include "Standing.h"

namespace SlonkVisits
{
	/** What a ship that comes by would be, at a place so far from home (light-years from Sol): out of nobody's space a trader, a neighbour
	 *  or an Orion, and in an empire's its own patrols. */
	SLONK_API EStarshipClass Caller(const FVector& Ly, FRandomStream& Rng);
	/** What she says first, by what passed between us: At is "at Sirius", or "the last time we met". Empty with nothing to say of it. */
	SLONK_API FString Recollection(SlonkMind::EVoice Voice, EShipDeed Deed, const FString& At);
	/** A ship that has something to say to us about the last time, and would come to say it: the one with the most cause, null with none.
	 *  bHurt: we are still as the last fight left us, and whoever won it has nothing to add. */
	SLONK_API const FShipMemory* WhoComesBack(const TArray<FShipMemory>& Ships, double Stardate, const FString& Here, bool bHurt, FRandomStream& Rng);
	/** Days before one that has met us comes to speak of it. */
	constexpr double DaysToThink = 0.5;
}
