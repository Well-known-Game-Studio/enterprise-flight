// Slonk - what the bridge's consoles show: the corner display's drawings (CornerPictures.cpp) and some of their own, laid out on a
// console's glass with its name over them and the latest that its station has reported under them. Everything on them is a figure of
// the ship's. ConsoleScreens.h has them drawn onto the consoles themselves.
#pragma once

#include "CoreMinimal.h"
#include "CornerDisplay.h"

class AStarshipPawn;

/** A console's subject. */
enum class EConsole : uint8
{
	// The stations round the bridge, from the starboard bow aft and then from the port bow.
	Weapons, Tactical, Science, Engineering, Environment, Navigation, Sensors, Comms,
	// The broad ones behind the captain.
	ScienceAft, Operations, TacticalAft, Situation, EngineeringAft,
	// Before the captain, and on the helm and navigation desk.
	Plot, Helm, Course,
	Count
};

/** A console's glass, in its own units, and the drawings on it: each has units of its own, so large, from a corner of its own. */
struct FConsoleSheet
{
	struct FPart { FVector2f At = FVector2f::ZeroVector; float Scale = 1.f; TFunction<void(FOkudaInk&)> Draw; };
	FVector2f Size = FVector2f(344.f, 344.f);
	TArray<FPart> Parts;
};

namespace SlonkConsole
{
	SLONK_API const TCHAR* Name(EConsole Which);
	/** How large the glass is, in its units: those of the corner display on a station as broad as it is. */
	SLONK_API FVector2f SizeOf(EConsole Which);
	/** What is on it now. (Places: who stands in which row of it, kept from one time to the next.) The ship has to be there when it is drawn. */
	SLONK_API void Compose(AStarshipPawn& Us, EConsole Which, FCornerPlaces& Places, FConsoleSheet& Out);
}
