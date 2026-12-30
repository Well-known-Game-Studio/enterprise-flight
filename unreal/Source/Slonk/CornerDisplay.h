// Slonk - the corner display: at the bottom right of the flight display, the map or one of the bridge's stations, with a tab for
// each. What stands on it can be clicked and is then ordered (Orders.h). It comes up by itself when a station has something that
// will not wait, and goes back after; what the captain has just picked is left alone.
#pragma once

#include "CoreMinimal.h"
#include "Orders.h"

/** What the corner shows. */
enum class ECornerTab : uint8 { Map, Tactical, Systems, Comms, Science, Mission, Count };

/** Which tab is up, and why. */
struct FCornerTurn
{
	/** The captain picks one: it is up now, whatever else there is, and it is what the display goes back to. */
	void Pick(ECornerTab To) { Home = Shown = To; Hold = HoldSeconds; Asked = Last; Leaving = 0.f; }
	/** Which stations have something that will not wait (a bit for each tab), and whether they may come up for it. */
	SLONK_API void Tick(float Dt, uint32 Needs, bool bByItself);
	ECornerTab Now() const { return Shown; }
	/** Up by itself, and not because it was picked. */
	bool IsCalled() const { return Shown != Home; }
	/** A tab that has something to say and is not up. */
	bool Calls(ECornerTab T) const { return Shown != T && (Last & Bit(T)) != 0; }
	static uint32 Bit(ECornerTab T) { return 1u << (uint32)T; }

	/** For so long what was picked stays; and so long after the need is over the display goes back. */
	static constexpr float HoldSeconds = 30.f, LingerSeconds = 6.f;

private:
	ECornerTab Home = ECornerTab::Map, Shown = ECornerTab::Map;
	/** Asked: the needs that have been put off or answered by a pick, till they are over. Last: those of the last frame. */
	uint32 Asked = 0, Last = 0;
	float Hold = 0.f, Leaving = 0.f;
};

namespace SlonkCorner
{
	SLONK_API const TCHAR* TabName(ECornerTab T);
	/** What a captain may call it, with a bar between. */
	SLONK_API const TCHAR* TabWords(ECornerTab T);
}
