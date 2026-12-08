#include "Lightning.h"

#include "HAL/IConsoleManager.h"
#include "Math/RandomStream.h"

// Lightning close by (ULightningComponent). 0 draws none (the cloud shell's flashes seen from afar are its own).
static TAutoConsoleVariable<int32> CVarWeatherLightning(TEXT("slonk.Weather.Lightning"), 1,
	TEXT("Lightning close by in a storm over the camera: bolts, their light on the land, the cloud's base lit from within (1, the default), or none (0)"));

bool SlonkLightning::Enabled() { return CVarWeatherLightning.GetValueOnGameThread() != 0; }

namespace SlonkLightningDetail
{
	/** A well-mixed 32 bits (the murmur finalizer), and a share 0..1 of one. */
	uint32 BoltMix(uint32 H)
	{
		H ^= H >> 16; H *= 0x85ebca6bu;
		H ^= H >> 13; H *= 0xc2b2ae35u;
		H ^= H >> 16;
		return H;
	}
	double BoltShare(uint32 H) { return (double)H / 4294967296.0; }
	/** The gap before a return stroke (s): some 40 to 90 ms. */
	double StrokeGap(uint32 Seed, int32 K) { return 0.04 + 0.05 * BoltShare(BoltMix(Seed + 0x51ed27u * (uint32)(K + 1))); }
	/** A return stroke's spike, its strength against the first. */
	double StrokeStrength(uint32 Seed, int32 K) { return K == 0 ? 1.0 : 0.5 + 0.35 * BoltShare(BoltMix(Seed ^ (0x9e3779b9u * (uint32)(K + 7)))); }
	/** A jagged line from A to B: halved Levels times, each half's middle pushed aside by up to Rough of its length (mostly
	 *  across, a little along). */
	void Jag(FRandomStream& R, const FVector3f& A, const FVector3f& B, int32 Levels, float Rough, TArray<FVector3f>& Out)
	{
		TArray<FVector3f> P = { A, B };
		for (int32 L = 0; L < Levels; ++L)
		{
			TArray<FVector3f> Q;
			Q.Reserve(P.Num() * 2);
			for (int32 I = 0; I + 1 < P.Num(); ++I)
			{
				const FVector3f D = P[I + 1] - P[I];
				const float Len = D.Size();
				const FVector3f Dir = Len > 1.0e-3f ? D / Len : FVector3f::UpVector;
				FVector3f Side = FVector3f::CrossProduct(Dir, FVector3f::UpVector);
				if (Side.SizeSquared() < 1.0e-6f) { Side = FVector3f::ForwardVector; }
				Side.Normalize();
				const FVector3f Other = FVector3f::CrossProduct(Dir, Side);
				const FVector3f Mid = (P[I] + P[I + 1]) * 0.5f + (Side * R.FRandRange(-1.f, 1.f) + Other * R.FRandRange(-1.f, 1.f) * 0.6f) * (Len * Rough)
					+ Dir * (R.FRandRange(-1.f, 1.f) * Len * 0.08f);
				Q.Add(P[I]);
				Q.Add(Mid);
			}
			Q.Add(P.Last());
			P = MoveTemp(Q);
		}
		Out = MoveTemp(P);
	}
}

float SlonkLightning::PerMinute(const FStormNear& S)
{
	if (S.Kind == EStormKind::None || S.LookRate <= 0.f) { return 0.f; }
	// A storm cell's rate as the cloud shell has it (a second, some 200 km of cloud on an Earth), as flashes a minute within
	// a dozen kilometres of a place at its heart.
	return 12.f * S.LookRate * FMath::SmoothStep(0.25f, 0.85f, FMath::Clamp(S.Storm, 0.f, 1.f));
}

float SlonkLightning::GroundShare(EStormKind K)
{
	switch (K)
	{
	case EStormKind::Thunder: return 0.33f;
	case EStormKind::Ash: return 0.5f;
	case EStormKind::Ion: return 0.15f;
	case EStormKind::Dust: return 0.1f;
	default: return 0.f;
	}
}

bool SlonkLightning::FlashInSlot(const FStormNear& S, int64 Slot, FFlash& Out)
{
	using namespace SlonkLightningDetail;
	const double P = FMath::Min((double)PerMinute(S) / 60.0 * SlotSec, 1.0);
	if (P <= 0.0) { return false; }
	const uint32 H = BoltMix(S.Seed ^ BoltMix((uint32)Slot * 0x27d4eb2du ^ (uint32)((uint64)Slot >> 32) * 0x165667b1u));
	if (BoltShare(H) >= P) { return false; }
	auto Next = [H](uint32 K) { return BoltShare(BoltMix(H + K * 0x9e3779b9u)); };
	Out.StartSec = ((double)Slot + Next(1)) * SlotSec;
	Out.Bearing = (float)(Next(2) * UE_DOUBLE_TWO_PI);
	// As many in each square kilometre out to the reach.
	Out.DistanceM = FMath::Sqrt(FMath::Lerp(FlashNearestM * FlashNearestM, FlashReachM * FlashReachM, (float)Next(3)));
	Out.Kind = Next(4) < GroundShare(S.Kind) ? EFlashKind::ToGround : EFlashKind::InCloud;
	Out.Strokes = Out.Kind == EFlashKind::ToGround ? 1 + FMath::Min((int32)(Next(5) * 4.0), 3) : 1;
	Out.Peak = (float)(0.6 + 0.4 * Next(6));
	Out.Seed = BoltMix(H ^ 0x7f4a7c15u);
	return true;
}

int32 SlonkLightning::FlashesAt(const FStormNear& S, double TimeSec, FFlash* Out, int32 MaxOut)
{
	if (PerMinute(S) <= 0.f || MaxOut <= 0) { return 0; }
	int32 N = 0;
	const int64 First = (int64)FMath::FloorToDouble((TimeSec - FlashLifeSec) / SlotSec);
	const int64 Last = (int64)FMath::FloorToDouble(TimeSec / SlotSec);
	for (int64 Slot = First; Slot <= Last; ++Slot)
	{
		FFlash F;
		if (!FlashInSlot(S, Slot, F) || F.StartSec > TimeSec || TimeSec >= F.StartSec + FlashLifeSec) { continue; }
		if (N < MaxOut) { Out[N++] = F; }
		else
		{
			// Keep the latest.
			for (int32 I = 1; I < N; ++I) { Out[I - 1] = Out[I]; }
			Out[N - 1] = F;
		}
	}
	return N;
}

float SlonkLightning::BrightnessAt(const FFlash& F, double T)
{
	using namespace SlonkLightningDetail;
	if (T < 0.0 || T >= FlashLifeSec) { return 0.f; }
	// Rising within a few milliseconds.
	const double Rise = FMath::Clamp(T / 0.004, 0.0, 1.0);
	if (F.Kind == EFlashKind::InCloud)
	{
		// A spike, and a flicker glowing on for a quarter of a second as the discharge works through the cloud.
		const double Ph = BoltShare(F.Seed) * UE_DOUBLE_TWO_PI;
		const double B = 0.7 * FMath::Exp(-T / 0.06) + 0.35 * FMath::Exp(-T / 0.25) * (0.7 + 0.3 * FMath::Sin(T * 47.0 + Ph));
		return (float)(F.Peak * Rise * FMath::Min(B, 1.2));
	}
	double At = 0.0, B = 0.0;
	for (int32 K = 0; K < F.Strokes; ++K)
	{
		if (K > 0) { At += StrokeGap(F.Seed, K); }
		const double Dt = T - At;
		if (Dt < 0.0) { break; }
		const double A = StrokeStrength(F.Seed, K);
		B += A * (FMath::Exp(-Dt / 0.02) + 0.25 * FMath::Exp(-Dt / 0.12)) * FMath::Clamp(Dt / 0.003, 0.0, 1.0);
	}
	return (float)(F.Peak * Rise * FMath::Min(B, 1.2));
}

float SlonkLightning::ChannelAt(const FFlash& F, double T)
{
	using namespace SlonkLightningDetail;
	if (F.Kind != EFlashKind::ToGround || T < 0.0 || T >= FlashLifeSec) { return 0.f; }
	// The channel lit by each stroke's spike, glowing dimly between them, gone a little after the last.
	double At = 0.0, C = 0.0, LastAt = 0.0;
	for (int32 K = 0; K < F.Strokes; ++K)
	{
		if (K > 0) { At += StrokeGap(F.Seed, K); }
		const double Dt = T - At;
		if (Dt < 0.0) { break; }
		LastAt = At;
		C = FMath::Max(C, StrokeStrength(F.Seed, K) * FMath::Exp(-Dt / 0.03));
	}
	if (T - LastAt < 0.15) { C = FMath::Max(C, 0.15 * (1.0 - (T - LastAt) / 0.15)); }
	return C < 1.0e-3 ? 0.f : (float)FMath::Clamp(C, 0.0, 1.0);
}

void SlonkLightning::BoltPath(uint32 Seed, float HeightM, TArray<FBoltSegment>& Out)
{
	using namespace SlonkLightningDetail;
	Out.Reset();
	FRandomStream R((int32)(Seed & 0x7fffffff));
	const float H = FMath::Max(HeightM, 50.f);
	// The main channel: from the cloud's base, some tenths of its height aside, down to the ground at the origin.
	const FVector3f Top(R.FRandRange(-0.25f, 0.25f) * H, R.FRandRange(-0.25f, 0.25f) * H, H);
	TArray<FVector3f> Main;
	Jag(R, Top, FVector3f::ZeroVector, 7, 0.22f, Main);
	for (int32 I = 0; I + 1 < Main.Num(); ++I) { Out.Add({ Main[I], Main[I + 1], 1.f }); }
	// Its branches: four to seven, off its upper two thirds, down and out, a fifth to a half of its height long, the thinner.
	const int32 Branches = R.RandRange(4, 7);
	for (int32 B = 0; B < Branches; ++B)
	{
		const int32 From = R.RandRange(Main.Num() / 20, (Main.Num() * 2) / 3);
		const float A = R.FRandRange(0.f, UE_TWO_PI);
		const FVector3f Dir = FVector3f(FMath::Cos(A), FMath::Sin(A), -R.FRandRange(0.8f, 1.6f)).GetSafeNormal();
		const float Len = H * R.FRandRange(0.2f, 0.5f);
		TArray<FVector3f> Br;
		Jag(R, Main[From], Main[From] + Dir * Len, 5, 0.25f, Br);
		for (int32 I = 0; I + 1 < Br.Num(); ++I)
		{
			// Thinning toward its end.
			const float W = 0.5f * (1.f - 0.6f * (float)I / (float)Br.Num());
			// None below the ground.
			if (Br[I + 1].Z < 0.f) { break; }
			Out.Add({ Br[I], Br[I + 1], W });
		}
	}
}

SlonkLightning::FFlash SlonkLightning::ForcedFlash(double NowSec, float DistanceM, float Bearing, EFlashKind Kind, uint32 Seed)
{
	FFlash F;
	F.StartSec = NowSec;
	F.Kind = Kind;
	F.Bearing = Bearing;
	F.DistanceM = FMath::Max(DistanceM, FlashNearestM);
	F.Strokes = Kind == EFlashKind::ToGround ? 3 : 1;
	F.Peak = 1.f;
	F.Seed = SlonkLightningDetail::BoltMix(Seed ^ 0x2545f491u);
	return F;
}
