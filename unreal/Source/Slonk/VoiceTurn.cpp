// Slonk - when somebody speaks, and what is to be done with what was heard: see VoiceTurn.h.

#include "VoiceTurn.h"
#include "VoiceEar.h"

namespace SlonkEar
{
	// ---------------------------------------------------------------------------------------------------------------------
	// To the net's rate

	/** So many places between two samples has the hill that they are weighed by. */
	static constexpr int32 HillFine = 128;

	void FToRate::Start(int32 InRate, int32 InChannels)
	{
		From = FMath::Max(InRate, 1000); Channels = FMath::Max(InChannels, 1); At = 0.0;
		// What is above half of the lesser rate would come back as something else, and is taken out: a sinc under a Hann window.
		const double Cut = 0.46 * FMath::Min(From, Rate) / From; Half = FMath::CeilToInt32(8.0 * 0.5 / Cut);
		Hill.SetNum(Half * HillFine + 2);
		for (int32 i = 0; i < Hill.Num(); ++i) { const double X = (double)i / HillFine, P = UE_DOUBLE_TWO_PI * Cut * X, W = X < Half ? 0.5 + 0.5 * FMath::Cos(UE_DOUBLE_PI * X / Half) : 0.0; Hill[i] = (float)(2.0 * Cut * W * (i ? FMath::Sin(P) / P : 1.0)); }
		Had.Reset(); Had.SetNumZeroed(Half); At = Half;
	}

	void FToRate::Add(TConstArrayView<float> Interleaved, TArray<float>& Out)
	{
		if (From == 0) { return; }
		const int32 n = Interleaved.Num() / Channels; Had.Reserve(Had.Num() + n);
		for (int32 i = 0; i < n; ++i) { float Sum = 0.f; for (int32 c = 0; c < Channels; ++c) { Sum += Interleaved[i * Channels + c]; } Had.Add(Sum / Channels); }
		if (From == Rate) { Out.Append(Had.GetData() + Half, Had.Num() - Half); Had.SetNum(Half); return; }
		const double Stride = (double)From / Rate;
		for (; At + Half < Had.Num(); At += Stride)
		{
			const int32 A = FMath::CeilToInt32(At - Half), B = FMath::FloorToInt32(At + Half); float Sum = 0.f;
			for (int32 k = FMath::Max(A, 0); k <= B; ++k) { const float X = (float)(FMath::Abs(At - k) * HillFine); const int32 i = FMath::Min((int32)X, Hill.Num() - 2); Sum += Had[k] * FMath::Lerp(Hill[i], Hill[i + 1], X - i); }
			Out.Add(Sum);
		}
		const int32 Old = FMath::Clamp(FMath::FloorToInt32(At) - Half, 0, Had.Num()); Had.RemoveAt(0, Old, EAllowShrinking::No); At -= Old;
	}

	// ---------------------------------------------------------------------------------------------------------------------
	// What was said at one go

	// Fifty frames a second.
	static constexpr int32 FrameN = Rate / 50;
	static constexpr int32 Before = 20, After = 15, Ends = 35, Late = 12, Most = 15 * 50, Waits = 7 * 50, Fewest = 8;
	/** So long is it quiet between two that speak; between two words of one order it is not. (In those of the trial, 80 ms at the longest: but
	 *  the voices there never stop to think. Whoever was heard to begin before has as long as in any other order.) What goes on for as long as
	 *  Strays after the crew have stopped is not what is left of them in the room. */
	static constexpr int32 Clears = 12, Strays = 10;
	/** How much louder than the room (dB) a voice is when it begins, and while it goes on. */
	static constexpr float Begins = 10.f, GoesOn = 7.f;
	static constexpr float Nothing = 1.0e6f;

	float FTurns::Floor() const
	{
		// (Till the room has been listened to for a while it may be that somebody spoke from the first; and a microphone that gives
		// nothing at all between two words says nothing of how loud the next will be.)
		const float It = FMath::Min(FMath::Min(Least[0], Least[1]), FMath::Min(Least[2], Least[3]));
		return FMath::Clamp(It, -70.f, Since < 50 ? -52.f : -15.f);
	}

	void FTurns::Set(EMode To)
	{
		if (To == Now) { return; }
		const EMode Was = Now; Now = To; Hear();
		if (Was == EMode::Closed && Tail == 0) { Since = Quiet = 0; Recent = 0; bSpeaks = false; Kept.Reset(); Part.Reset(); for (float& L : Least) { L = Nothing; } }
		if (Was == EMode::Held && To != EMode::Once) { Tail = Late; return; }
		if (To == EMode::Held) { Tail = 0; Begun = Since; }
		// (A key that was only touched: what was said since then counts.)
		if (To == EMode::Once) { Tail = Since = Quiet = 0; bSpeaks = false; }
		if (To == EMode::Closed) { bSpeaks = false; Loud = 0.f; Kept.Reset(); }
	}

	void FTurns::Give(int32 Still)
	{
		// (What is quiet at its end is not all wanted.)
		const int32 Off = FMath::Max(Still - After, 0) * FrameN; if (Kept.Num() > Off + FrameN * 5) { Kept.SetNum(Kept.Num() - Off); Done.Add({ MoveTemp(Kept), Now != EMode::Open || Tail > 0, (float)(Since - Begun) * FrameN / Rate }); }
		Forget();
	}

	void FTurns::Deafen()
	{
		if (Now != EMode::Open || Tail > 0) { return; }
		bHalf = bSpeaks || (Recent & 63u) != 0 || (Deaf > 0 && bHalf);
		Forget(); Part.Reset(); Loud = 0.f; Stray = 0; Deaf = bHalf ? Ends : Clears;
	}

	void FTurns::Forget() { Kept.Reset(); bSpeaks = false; Quiet = 0; Recent = 0; }

	static float LoudOf(TConstArrayView<float> One) { double Sum = 1.0e-12; for (const float V : One) { Sum += (double)V * V; } return (float)(10.0 * FMath::LogX(10.0, Sum / FMath::Max(One.Num(), 1))); }

	void FTurns::Frame(TConstArrayView<float> One)
	{
		const float Db = LoudOf(One);
		if (Since % 50 == 0) { for (int32 i = 3; i > 0; --i) { Least[i] = Least[i - 1]; } Least[0] = Nothing; }
		++Since; if (Db > -90.f) { Least[0] = FMath::Min(Least[0], Db); }
		const float Over = Db - Floor(); const float To = FMath::Clamp((Db + 60.f) / 45.f, 0.f, 1.f); Loud = To > Loud ? To : FMath::Lerp(Loud, To, 0.2f);
		Recent = (Recent << 1) | (Over > Begins ? 1u : 0u); Kept.Append(One.GetData(), One.Num());

		if (Now == EMode::Held || Tail > 0)
		{
			bSpeaks = Now == EMode::Held;
			if (Kept.Num() > Most * FrameN) { Kept.RemoveAt(0, FrameN, EAllowShrinking::No); }
			if (Now != EMode::Held && --Tail == 0) { ++Tail; Give(0); Tail = 0; if (Now == EMode::Closed) { Loud = 0.f; } }
			return;
		}
		// (Whoever is in the middle of a word goes on with it. What was quiet is kept: the next one may begin in it.)
		if (Deaf > 0)
		{
			Recent = 0; if (Over <= GoesOn) { --Deaf; return; }
			bHalf |= ++Stray >= Strays; Deaf = bHalf ? Ends : Clears; Kept.Reset(); return;
		}
		if (!bSpeaks)
		{
			if (FMath::CountBits64(Recent & 63u) >= 4) { bSpeaks = true; Quiet = 0; Begun = FMath::Max(Since - 6, 0); }
			else
			{
				if (Kept.Num() > Before * FrameN) { Kept.RemoveAt(0, Kept.Num() - Before * FrameN, EAllowShrinking::No); }
				if (Now == EMode::Once && Since > Waits) { Set(EMode::Closed); }
				return;
			}
		}
		Quiet = Over > GoesOn ? 0 : Quiet + 1;
		if (Quiet < Ends && Kept.Num() < Most * FrameN) { return; }
		// (A room that is loud, or got louder, is no voice: by what is known of it now there was nothing above it, or it does not end. And a
		// door is not either.)
		int32 Above = 0; const TConstArrayView<float> All(Kept); for (int32 i = 0; i + FrameN <= All.Num(); i += FrameN) { Above += LoudOf(All.Slice(i, FrameN)) > Floor() + GoesOn; }
		if (Above < Fewest || Quiet < Ends) { Forget(); return; }
		Give(Quiet); if (Now == EMode::Once) { Set(EMode::Closed); }
	}

	void FTurns::Add(TConstArrayView<float> Sound)
	{
		for (int32 i = 0; i < Sound.Num() && Wants(); )
		{
			const int32 n = FMath::Min(FrameN - Part.Num(), Sound.Num() - i); Part.Append(Sound.GetData() + i, n); i += n;
			if (Part.Num() == FrameN) { const TArray<float> One = MoveTemp(Part); Part.Reset(); Frame(One); }
		}
	}

	bool FTurns::Take(TArray<float>& Out, bool& bCalled, float* Ago)
	{
		if (Done.Num() == 0) { return false; }
		Out = MoveTemp(Done[0].Sound); bCalled = Done[0].bCalled; if (Ago) { *Ago = Done[0].Ago; } Done.RemoveAt(0); return true;
	}

	// ---------------------------------------------------------------------------------------------------------------------
	// What to do with it

	EMade Weigh(float Off, bool bWords, bool bRead, bool bGrave, bool bCalled)
	{
		// (Of the recordings of the trial what was an order was off by 14 at the most and seldom by more than 7, and what was none by 30 at
		// the least; with noise over them, or from across the room, what was heard wrongly was nearly always off by more than 5.)
		const float Sure = bGrave ? 5.f : 7.f, Doubt = 18.f;
		if (!bWords) { return bCalled && Off > Sure ? EMade::Again : EMade::Nothing; }
		if (Off <= Sure) { return bRead || bCalled ? EMade::Give : EMade::Nothing; }
		if (Off <= Doubt && bRead) { return EMade::Ask; }
		return bCalled ? EMade::Again : EMade::Nothing;
	}
}
