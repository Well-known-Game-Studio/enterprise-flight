#pragma once

#include "CoreMinimal.h"

namespace SlonkAlpine
{
	// Potential delivered snow, in units of one fully supplied cell.
	// Route a finite pulse over the unglaciated bed. The stencil stops
	// inside the detail tiles' 20-cell overlap. No adjacent tile requests.
	constexpr int32 FlowSteps = 12;
	inline void RouteSnow(int32 Size, const TArray<float>& Height, const TArray<uint8>& Land,
		TArray<float> Pulse, TArray<uint8>& Supply)
	{
		const int32 Count = Size * Size;
		check(Height.Num() == Count && Land.Num() == Count && Pulse.Num() == Count);
		struct FRoute { int32 First, Second; float Fraction; };
		TArray<FRoute> Routes;
		Routes.SetNumZeroed(Count);
		for (int32 Y = 1; Y < Size - 1; ++Y)
		{
			for (int32 X = 1; X < Size - 1; ++X)
			{
				const int32 I = Y * Size + X;
				if (!Land[I] || Height[I] <= 40000.f) { continue; }
				FRoute& R = Routes[I];
				float A = 0.f, B = 0.f;
				for (int32 Dy = -1; Dy <= 1; ++Dy)
				{
					for (int32 Dx = -1; Dx <= 1; ++Dx)
					{
						const int32 J = I + Dy * Size + Dx;
						const float Drop = (Height[I] - Height[J]) * (Dx && Dy ? 0.70710678f : 1.f);
						if (!Land[J] || Drop <= B) { continue; }
						if (Drop > A)
						{
							B = A; R.Second = R.First;
							A = Drop; R.First = J;
						}
						else { B = Drop; R.Second = J; }
					}
				}
				if (A > 0.f) { R.Fraction = A / (A + B); }
			}
		}
		TArray<float> Next, Total;
		Total.SetNumZeroed(Count);
		for (int32 Step = 0; Step < FlowSteps; ++Step)
		{
			Next.Reset();
			Next.SetNumZeroed(Count);
			for (int32 I = 0; I < Count; ++I)
			{
				const FRoute& R = Routes[I];
				if (Pulse[I] <= 0.f || R.Fraction == 0.f) { continue; }
				const float Moving = 0.90f * Pulse[I];
				Next[R.First] += Moving * R.Fraction;
				if (R.Fraction < 1.f) { Next[R.Second] += Moving * (1.f - R.Fraction); }
			}
			for (int32 I = 0; I < Count; ++I) { Total[I] += Next[I]; }
			Swap(Next, Pulse);
		}
		// A soft shoulder beside the fast trunk, with no crossing of
		// rock spurs. Store a bounded signal, not a second height map.
		Supply.SetNumZeroed(Count);
		for (int32 I = Size; I < Count - Size; ++I)
		{
			if (!Land[I] || I % Size == 0 || I % Size == Size - 1) { continue; }
			float Load = 0.6f * Total[I];
			for (const int32 J : { I - Size, I + Size, I - 1, I + 1 })
			{
				Load += 0.1f * Total[J] * (1.f - FMath::SmoothStep(500.f, 3200.f, FMath::Abs(Height[J] - Height[I])));
			}
			Supply[I] = static_cast<uint8>(FMath::RoundToInt32(255.f * Load / (Load + 4.f)));
		}
	}
}
