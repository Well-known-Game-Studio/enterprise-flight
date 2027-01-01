#pragma once

#include "CoreMinimal.h"

// Budget only speculative speech. Sample frames, not ticker callbacks (30 ms minimum).
// Wall time includes render stalls, even under time dilation or a clamped game delta.
struct FCrewSpeechBudget
{
	bool bBusy = false;

	void Sample(double Now, uint64 Frame)
	{
		if (Start < 0. || Frame < FirstFrame || Now < Start)
		{
			Start = Now;
			FirstFrame = Frame;
			Consecutive = 0;
			return;
		}
		const double Elapsed = Now - Start;
		if (Elapsed < .5) { return; }
		const double FPS = double(Frame - FirstFrame) / Elapsed;
		// Don't oscillate around the threshold or react to one loading hitch.
		const bool bChange = bBusy ? FPS >= 26. : FPS < 22.;
		Consecutive = bChange ? Consecutive + 1 : 0;
		if (Consecutive >= 2)
		{
			bBusy = !bBusy;
			Consecutive = 0;
		}
		Start = Now;
		FirstFrame = Frame;
	}

private:
	double Start = -1.;
	uint64 FirstFrame = 0;
	int32 Consecutive = 0;
};
