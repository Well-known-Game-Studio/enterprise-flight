// Slonk - a recorder of how long things take, for the scripted benchmark flights (tools/perf/terrain_bench.sh).
// `perf begin <phase>` ... `perf end` marks a stretch of a run. While a phase is open, each frame's times and the samples
// the game posts (the terrain's builds, its queue, its uploads) are kept; at its end each key's spread is logged, and
// `perf report <file>` writes every closed phase as JSON for tools/perf/summarize.py. A phase is also an Unreal Insights
// region and a CSV profiler region, so a trace or a CSV capture of the same run can be cut by it.

#pragma once

#include "CoreMinimal.h"

namespace SlonkPerf
{
	/** One key's spread over a phase. */
	struct FSummary
	{
		int32 Count = 0;
		double Sum = 0.0;
		double Median = 0.0;
		double P95 = 0.0;
		double Max = 0.0;
	};

	/** Whether a phase is open: samples are kept only then (posting one costs nothing otherwise). */
	SLONK_API bool IsRecording();
	/** Opens a phase, closing any open one first. Each frame's wall time, game, render, RHI and GPU times are kept as
	 *  Frame.*.ms from the frame after, and the process's physical memory in use as Process.UsedMB. */
	SLONK_API void BeginPhase(const FString& Name);
	/** Closes the open phase, if one is: logs a line per key and keeps the phase for the report. */
	SLONK_API void EndPhase();
	/** One value of a key in the open phase. Game thread only. */
	SLONK_API void Sample(const FString& Key, double Value);
	/** Writes every closed phase to Path as JSON: per phase its wall seconds, frames and each key's count, sum, median,
	 *  95th centile and max. False if it could not be written. */
	SLONK_API bool WriteReport(const FString& Path);
	/** Forgets every phase, open or closed. */
	SLONK_API void Reset();
	/** A key's spread in the last closed phase of that name: false if there is none. */
	SLONK_API bool Find(const FString& Phase, const FString& Key, FSummary& Out);
	/** The spread of a set of values, as the phases report it (the median and the 95th centile are the nearest
	 *  ranks). */
	SLONK_API FSummary Summarize(TArray<double> Values);
}
