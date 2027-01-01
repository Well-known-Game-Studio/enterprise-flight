// Slonk - the displays on the bridge that the captain chooses the panel of: the one before the chair, and the two halves of the main
// viewer, which is the view ahead wherever nothing is put on it. What is on them is drawn as the consoles are (ConsolePictures.h,
// ConsoleScreens.h); it is chosen by a click on them (AStarshipPlayerController::PickGlass) or by an order (Orders.cpp: "tactical on my
// display", "the map on the main viewer"). Design in docs/orders-design.md.
#pragma once

#include "CoreMinimal.h"
#include "CornerDisplay.h"

/** What can be put on one of them: the corner display's six, in its order, and what else the consoles have. */
enum class EBridgePanel : uint8 { Map, Tactical, Systems, Comms, Science, Mission, Scope, Weapons, Power, Decks, Sensors, Ship, Helm, Course, Count };

/** To which of them the captain leans, to read it. */
enum class EBridgeLean : uint8 { Back, Mine, Viewer };

/** Which panel is on which. */
struct FBridgeDisplays
{
	EBridgePanel Mine = EBridgePanel::Scope;
	/** The main viewer's halves, to port (0) and to starboard (1). */
	TOptional<EBridgePanel> Viewer[2];

	/** With no half said (INDEX_NONE) it takes the place of the one that was put up last, so that the rest stays clear; the first goes to starboard. */
	SLONK_API void PutOnViewer(EBridgePanel P, int32 Half = INDEX_NONE);
	/** One half, or all of it. */
	SLONK_API void ClearViewer(int32 Half = INDEX_NONE);
	bool IsViewerUp() const { return Viewer[0].IsSet() || Viewer[1].IsSet(); }
	/** The half of the main viewer that has this on it: 0 to port, 1 to starboard, INDEX_NONE if neither. */
	int32 HalfWith(EBridgePanel P) const { return Viewer[1] == P ? 1 : Viewer[0] == P ? 0 : INDEX_NONE; }
	/** The half where there is room for another, starboard first; INDEX_NONE if both are taken. */
	int32 FreeHalf() const { return !Viewer[1] ? 1 : !Viewer[0] ? 0 : INDEX_NONE; }

private:
	int32 Last = 1;
};

namespace SlonkPanels
{
	SLONK_API const TCHAR* Name(EBridgePanel P);
	/** What a captain may call it, with a bar between. */
	SLONK_API const TCHAR* Words(EBridgePanel P);
	SLONK_API FLinearColor Color(EBridgePanel P);
	/** The corner display's tab that has it, or the most of it. */
	SLONK_API ECornerTab TabOf(EBridgePanel P);
	/** One that an order has as a number. */
	inline EBridgePanel Of(double A) { return (EBridgePanel)FMath::Clamp((int32)A, 0, (int32)EBridgePanel::Count - 1); }
}
