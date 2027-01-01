#pragma once

#include "CoreMinimal.h"

// Waveform similarity overlap-add for mono 24 kHz dialogue. Copy the voiced
// waveform at its original pitch, changing the distance between source windows.
// One instance per utterance, on the game thread. Retain input until the end
// (bounded by the existing 24 s clip limit) so cache and stream use identical cuts.
struct FCrewTempo
{
	void Begin(int32 Percent)
	{
		Speed = FMath::Clamp(Percent, 85, 130);
		Input.Reset();
		Produced = 0;
		Last = 0;
	}

	void Process(TArray<uint8>& Bytes, bool bFinal)
	{
		if (Speed == 100) { return; }
		const int32 Count = Bytes.Num() / 2;
		const int32 Offset = Input.AddUninitialized(Count);
		if (Count) { FMemory::Memcpy(Input.GetData() + Offset, Bytes.GetData(), Count * 2); }
		Bytes.Reset();
		auto Emit = [&](int32 Start, int32 Length)
		{
			const int32 Base = Bytes.AddUninitialized(Length * 2);
			int16* Dest = reinterpret_cast<int16*>(Bytes.GetData() + Base);
			FMemory::Memcpy(Dest, Input.GetData() + Start, Length * 2);
			if (Produced)
			{
				const int32 N = FMath::Min(Overlap, Length);
				for (int32 I = 0; I < N; ++I)
				{
					Dest[I] = int16((int32(Input[Last + I]) * (N - I) + int32(Dest[I]) * I) / N);
				}
			}
			Last = Start + Length;
			Produced += Length;
		};
		while (true)
		{
			const int32 Target = Produced * Speed / 100;
			if (Target + Radius + Hop + Overlap > Input.Num()) { break; }
			Emit(Produced ? Match(Target) : 0, Hop);
		}
		if (bFinal && Input.Num())
		{
			// Anchor the last window to the final consonant, even for a short tail.
			const int32 Remaining = FMath::Clamp(Input.Num() * 100 / Speed - Produced, 1, Input.Num());
			Emit(Input.Num() - Remaining, Remaining);
		}
	}

private:
	static constexpr int32 Hop = 480, Overlap = 240, Radius = 144;
	int32 Speed = 100, Produced = 0, Last = 0;
	TArray<int16> Input;

	int32 Match(int32 Target) const
	{
		// Normalized correlation, biased slightly toward the expected time.
		int32 Best = Target;
		double Score = -2.;
		double Energy = 1.;
		for (int32 I = 0; I < Overlap; I += 3) { Energy += FMath::Square(double(Input[Last + I])); }
		if (Energy < 80000.) { return Best; }
		for (int32 D = -Radius; D <= Radius; D += 2)
		{
			double Dot = 0., Power = 1.;
			for (int32 I = 0; I < Overlap; I += 3)
			{
				const double X = Input[Target + D + I];
				Dot += X * Input[Last + I];
				Power += X * X;
			}
			const double Fit = Dot / FMath::Sqrt(Energy * Power) - .06 * FMath::Abs(D) / Radius;
			if (Fit > Score) { Best = Target + D; Score = Fit; }
		}
		return Best;
	}
};
