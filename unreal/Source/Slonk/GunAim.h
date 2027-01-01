// Slonk - where somebody who fires at a ship thinks that she is. Her course, her speed and her turns are on his plot, and by those he hits
// her every time. What her thrusters do to her he sees a moment late: one that is thrown this way and that he misses, by about as much as
// she has been moved while he was finding it out. Nothing is drawn by lot here: a beam goes where he points it. (docs/orders-design.md, 4.)
#pragma once

#include "CoreMinimal.h"

namespace SlonkAim
{
	struct FTrack
	{
		/** How far off her middle he points, in the world (cm); what he takes her way for; and how he thinks that it is changing. */
		FVector Off = FVector::ZeroVector, Way = FVector::ZeroVector, Turn = FVector::ZeroVector;
		bool bOn = false;

		/** One that leaps is picked up afresh: he is never further out than this about her way (cm/s), or about her (cm). */
		static constexpr double MostWay = 1.5e5, MostOff = 3.0e5;

		/** So much time has gone by, and her thrusters carry her at Velocity. Quick: how soon he has it right (1/s). */
		void Follow(float Dt, const FVector& Velocity, double Quick)
		{
			if (!bOn) { bOn = true; Way = Velocity; Off = Turn = FVector::ZeroVector; return; }
			for (double Left = Dt; Left > 0.0; Left -= Step)
			{
				const double T = FMath::Min(Left, Step);
				Way = Velocity + (Way - Velocity).GetClampedToMaxSize(MostWay);
				const FVector Was = Off;
				Off = (Off + ((Way - Velocity) - Was * (3.0 * Quick)) * T).GetClampedToMaxSize(MostOff);
				Way += (Turn - Was * (3.0 * Quick * Quick)) * T;
				Turn = (Turn - Was * (Quick * Quick * Quick * T)).GetClampedToMaxSize(MostWay * Quick);
			}
		}
		void Forget() { *this = FTrack(); }
	private:
		static constexpr double Step = 1.0 / 30.0;
	};
}
