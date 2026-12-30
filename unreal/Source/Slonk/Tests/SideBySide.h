// Slonk - what the slow tests run side by side.
#pragma once

#include "Async/Async.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformMisc.h"
#include "Logging/LogMacros.h"
#include <atomic>

namespace SlonkTests
{
	/** Do(i) for each of Num, several at once, each on a thread of its own (not the pool's: these wait for tiles of land that
	 *  others are making, and make them with the pool), back when all are done. What Do adds to anything shared is its to lock;
	 *  a test's own AddInfo and Test... may be called from any of them. */
	inline void SideBySide(int32 Num, TFunctionRef<void(int32)> Do, int32 AtOnce = 0)
	{
		const int32 Threads = FMath::Min(Num, AtOnce > 0 ? AtOnce : FMath::Clamp(FPlatformMisc::NumberOfCores() / 2, 2, 12));
		std::atomic<int32> Next{ 0 };
		TArray<TFuture<void>> On;
		for (int32 t = 0; t < Threads; ++t)
		{
			On.Add(AsyncThread([&Next, &Do, Num]() { for (int32 i = Next++; i < Num; i = Next++) { Do(i); } }, 16 * 1024 * 1024, TPri_BelowNormal));
		}
		for (TFuture<void>& T : On) { T.Wait(); }
	}

	/** The first Want of Num that count, as a loop over them one after another finds them: each made by Make(i), several at once,
	 *  then each given to Take in their order, which says whether it counted. None is made that such a loop would not come to. */
	template <typename FMade, typename FMake, typename FTake>
	void FirstOf(int32 Num, int32 Want, FMake&& Make, FTake&& Take)
	{
		for (int32 From = 0, Had = 0; From < Num && Had < Want;)
		{
			TArray<FMade> Made;
			Made.SetNum(FMath::Min(Want - Had, Num - From));
			SideBySide(Made.Num(), [&](int32 i) { Made[i] = Make(From + i); });
			for (int32 i = 0; i < Made.Num(); ++i) { Had += Take(From + i, Made[i]) ? 1 : 0; }
			From += Made.Num();
		}
	}

	/** Checks that only read what they share, run side by side: each on a thread of its own from when it is given, all done by
	 *  Wait (or by the end of this). The log has how long each took, by its place among them: the longest is what the test takes. */
	class FAsides
	{
	public:
		~FAsides() { Wait(); }
		void operator()(TFunction<void()> Check)
		{
			On.Add(AsyncThread([Check = MoveTemp(Check), Place = On.Num()]()
			{
				const double T0 = FPlatformTime::Seconds();
				Check();
				UE_LOG(LogTemp, Log, TEXT("the test's check %d, aside: %.1f s"), Place, FPlatformTime::Seconds() - T0);
			}, 16 * 1024 * 1024, TPri_BelowNormal));
		}
		void Wait() { for (TFuture<void>& T : On) { T.Wait(); } On.Reset(); }
	private:
		TArray<TFuture<void>> On;
	};
}
