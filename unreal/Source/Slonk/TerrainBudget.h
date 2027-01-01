#pragma once

#include "CoreMinimal.h"

namespace SlonkTerrainBudget
{
	// Runtime limits affect scheduling only. Never change the grid, quadtree split
	// criterion, surface samples or terrain cache identity under load.
	struct FState
	{
		double LastDistanceCm = 0;
		double LastUpdate = 0;
		double LastMemoryCheck = -1;
		double PressureUntil = 0;
		double DescentUntil = 0;
		double BusyUntil = 0;
		double UploadCostMs = 0;

		void Observe(double Now, double DistanceCm, bool bMemoryPressure, double PreviousWorkMs)
		{
			const double Dt = Now - LastUpdate;
			if (LastUpdate > 0 && Dt > 0 && Dt < 2 && LastDistanceCm - DistanceCm > 15000.0 * Dt)
			{
				DescentUntil = Now + 2;
			}
			if (bMemoryPressure) { PressureUntil = Now + 4; }
			if (PreviousWorkMs > 4.0) { BusyUntil = Now + 0.5; }
			LastDistanceCm = DistanceCm;
			LastUpdate = Now;
		}

		void ObserveUploads(double Ms, int32 Count)
		{
			if (Count > 0)
			{
				const double Cost = Ms / Count;
				UploadCostMs = UploadCostMs > 0 ? FMath::Lerp(UploadCostMs, Cost, 0.25) : Cost;
			}
		}
	};

	struct FLimits
	{
		int32 Builds;
		int32 Uploads;
		int32 Parked;
		int32 TilePrefetch;
		double UploadMs;
		bool bTrim;
	};

	inline FLimits Limits(const FState& State, int32 Slots, int32 Uploads, int32 Parked, double BudgetMs, bool bAdaptive)
	{
		FLimits Out{ Slots, Uploads, Parked, 4, 0, false };
		if (!bAdaptive) { return Out; }
		const bool bPressure = State.LastUpdate < State.PressureUntil;
		const bool bDescending = State.LastUpdate < State.DescentUntil;
		const bool bBusy = State.LastUpdate < State.BusyUntil;
		Out.bTrim = bPressure || bDescending;
		if (Out.bTrim)
		{
			Out.Parked = FMath::Min(Parked, bPressure ? 48 : 80);
			Out.TilePrefetch = bPressure ? 1 : 2;
		}
		// Give up speculative work first. Keep enough workers for siblings
		// to finish, even when the previous update ran long.
		if (bBusy || bPressure) { Out.Builds = FMath::Min(Slots, FMath::Max(3, (Slots + 1) / 2)); }
		else if (bDescending) { Out.Builds = FMath::Min(Slots, FMath::Max(4, (3 * Slots + 3) / 4)); }
		Out.UploadMs = FMath::Max(BudgetMs, 0.1) * (bBusy ? 0.6 : 1.0);
		if (State.UploadCostMs > 0.001 && Uploads > 0)
		{
			Out.Uploads = FMath::Clamp(FMath::FloorToInt(Out.UploadMs / State.UploadCostMs), 1, Uploads);
		}
		return Out;
	}
}
