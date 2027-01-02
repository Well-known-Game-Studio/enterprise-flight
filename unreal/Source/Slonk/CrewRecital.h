// Slonk - something long that one of the crew reads to the captain: a mission, a message, what might be done about it. It is read
// a piece at a time, so that a report can come between two of them, an alarm or the captain can end it, and it can be taken up again
// where it was left. Only the order of it is here; the voice is in CrewSpeech. Design in docs/voice-design.md.
#pragma once

#include "CoreMinimal.h"

/** The captain has spoken into it. What is said next may be of that ("enough", "go on"), for as long as somebody takes to say it. */
struct FCalledOver
{
	double At = -1000.0;
	bool bIs = false;

	/** Each time the captain begins to speak: a second word within that time is still of the same. */
	void Calls(bool bReciting, double Now) { bIs = bReciting || Was(Now); if (bIs) { At = Now; } }
	bool Was(double Now) const { return bIs && Now - At < 6.0; }
};

struct SLONK_API FCrewRecital
{
	TArray<FString> Lines;
	/** The next to be handed to the voice. */
	int32 At = 0;
	/** The one that was handed to it and is not heard yet; and the one that was heard last. */
	uint64 Turn = 0, Last = 0;
	int32 Tries = 0;
	bool bRuns = false;

	void Begin(const TArray<FString>& InLines) { Lines = InLines; At = 0; Turn = Last = 0; Tries = 0; bRuns = Lines.Num() > 0; }
	/** Whether the next one is wanted now. Heard: whose turn it is to be heard, or was last. bWaits: ours still waits for its own. */
	bool Wants(uint64 Heard, bool bWaits)
	{
		if (!bRuns) { return false; }
		if (Turn != 0)
		{
			if (Heard == Turn) { Last = Turn; Turn = 0; Tries = 0; ++At; }
			else if (bWaits) { return false; }
			// (Something took its place, or it could not be made. It is tried again, and then done without.)
			else { Turn = 0; if (++Tries > 2) { Tries = 0; ++At; } }
		}
		if (At >= Lines.Num()) { bRuns = false; return false; }
		return true;
	}
	/** It was handed over, as this turn; 0: it was not taken. */
	void Gave(uint64 As) { Turn = As; if (As == 0 && ++Tries > 2) { Tries = 0; ++At; } }
	/** Enough. (Now: the turn that is being heard, or 0. One that is cut short is read from its beginning when it goes on.) */
	void Stop(uint64 Now) { if (Last != 0 && Now == Last && At > 0) { --At; } bRuns = false; Turn = Last = 0; Tries = 0; }
	/** Whether there is anything left to go on with. */
	bool IsLeft() const { return !bRuns && Lines.IsValidIndex(At); }
	bool GoOn() { if (!IsLeft()) { return false; } bRuns = true; return true; }

	/** A text in pieces that can each be said in one breath or two: whole sentences where there is room for them, and otherwise parts of
	 *  one, from one pause in it to the next. */
	static TArray<FString> Pieces(const FString& Text, int32 Most = 165);
};
