// Slonk - the corner display.
#include "CornerDisplay.h"

namespace SlonkCorner
{
	const TCHAR* TabName(ECornerTab T)
	{
		static const TCHAR* const Names[] = { TEXT("Map"), TEXT("Tactical"), TEXT("Systems"), TEXT("Comms"), TEXT("Science"), TEXT("Mission") };
		return Names[FMath::Clamp((int32)T, 0, (int32)ECornerTab::Count - 1)];
	}
	const TCHAR* TabWords(ECornerTab T)
	{
		static const TCHAR* const Words[] = { TEXT("map|system map"), TEXT("tactical|weapons|shields|contacts"), TEXT("systems|damage|power|ships systems"), TEXT("comms|communications|channel"), TEXT("science|sensors|scanner"), TEXT("mission|objective|orders") };
		return Words[FMath::Clamp((int32)T, 0, (int32)ECornerTab::Count - 1)];
	}
}

void FCornerTurn::Tick(float Dt, uint32 Needs, bool bByItself)
{
	const uint32 New = Needs & ~Last; Last = Needs;
	Hold = FMath::Max(Hold - Dt, 0.f);
	// (What came up while the captain was busy with something picked is left to its light on the tab: it does not come up late.)
	Asked &= Needs; if (Hold > 0.f) { Asked |= New; }
	const uint32 Open = bByItself ? Needs & ~Asked : 0;
	// The newest of them; and when what is up is over, whichever is still open, or home again after a little.
	for (int32 t = 0; t < (int32)ECornerTab::Count; ++t) { if (Open & New & (1u << t)) { Shown = (ECornerTab)t; Leaving = 0.f; } }
	if (!IsCalled()) { if (Hold <= 0.f && Open && !(Open & Bit(Home))) { Shown = (ECornerTab)FMath::CountTrailingZeros(Open); Leaving = 0.f; } return; }
	if (Open & Bit(Shown)) { Leaving = 0.f; return; }
	Leaving += Dt;
	if (Leaving < LingerSeconds) { return; }
	Leaving = 0.f; Shown = Open ? (ECornerTab)FMath::CountTrailingZeros(Open) : Home;
}
