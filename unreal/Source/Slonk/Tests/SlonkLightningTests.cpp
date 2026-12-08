// Slonk - automation tests for lightning close by (Lightning.h): how often flashes come in each kind of storm, where and
// of what kind, their strokes' light, and a bolt's path. Under "Slonk.Weather.Lightning"; tools/run_tests.sh runs them
// headless.

#include "Misc/AutomationTest.h"
#include "../Lightning.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkLightningTestHelpers
{
	SlonkLightning::FStormNear Storm(EStormKind K, float S, float LookRate, uint32 Seed = 77u)
	{
		SlonkLightning::FStormNear N;
		N.Kind = K;
		N.Storm = S;
		N.LookRate = LookRate;
		N.Seed = Seed;
		return N;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLightningRatesTest, "Slonk.Weather.Lightning.Rates", SLONK_TEST_FLAGS)
bool FSlonkLightningRatesTest::RunTest(const FString& Parameters)
{
	using namespace SlonkLightning;
	using namespace SlonkLightningTestHelpers;
	// The storm looks' rates (SlonkWeather::StormLook): thunder 0.8, dust 0.04, ion 2, ash 1.5 a cell a second.
	const float Thunder = PerMinute(Storm(EStormKind::Thunder, 1.f, 0.8f));
	TestTrue(FString::Printf(TEXT("some ten flashes a minute at a thunderstorm's heart (%.1f)"), Thunder), FMath::IsWithin(Thunder, 6.f, 14.f));
	TestTrue(TEXT("more in an ion storm's crackle"), PerMinute(Storm(EStormKind::Ion, 1.f, 2.f)) > 2.f * Thunder);
	TestTrue(TEXT("a few an hour in a dust storm"), FMath::IsWithin(PerMinute(Storm(EStormKind::Dust, 1.f, 0.04f)), 0.05f, 1.f));
	TestTrue(TEXT("none at a weak storm's edge"), PerMinute(Storm(EStormKind::Thunder, 0.2f, 0.8f)) == 0.f);
	TestTrue(TEXT("none under no storm"), PerMinute(Storm(EStormKind::None, 1.f, 0.8f)) == 0.f);
	TestTrue(TEXT("a third of a thunderstorm's to the ground"), FMath::IsNearlyEqual(GroundShare(EStormKind::Thunder), 0.33f, 0.05f));
	TestTrue(TEXT("half an ash plume's"), FMath::IsNearlyEqual(GroundShare(EStormKind::Ash), 0.5f, 0.05f));
	TestTrue(TEXT("few of an ion storm's"), GroundShare(EStormKind::Ion) < 0.2f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLightningScheduleTest, "Slonk.Weather.Lightning.Schedule", SLONK_TEST_FLAGS)
bool FSlonkLightningScheduleTest::RunTest(const FString& Parameters)
{
	using namespace SlonkLightning;
	using namespace SlonkLightningTestHelpers;
	const FStormNear S = Storm(EStormKind::Thunder, 1.f, 0.8f);
	// An hour of a thunderstorm's heart, slot by slot: about its rate, a third to the ground, as many in each square
	// kilometre out to the reach.
	int32 All = 0, Ground = 0, Near = 0, Bad = 0;
	double Last = -1.0;
	bool bOrdered = true;
	const int64 Slots = (int64)(3600.0 / SlotSec);
	for (int64 Slot = 0; Slot < Slots; ++Slot)
	{
		FFlash F;
		if (!FlashInSlot(S, Slot, F)) { continue; }
		++All;
		Ground += F.Kind == EFlashKind::ToGround ? 1 : 0;
		Near += F.DistanceM < FlashReachM * 0.5f ? 1 : 0;
		Bad += (F.DistanceM < FlashNearestM - 1.f || F.DistanceM > FlashReachM + 1.f || F.StartSec < Slot * SlotSec || F.StartSec >= (Slot + 1) * SlotSec
			|| F.Strokes < 1 || F.Strokes > 4 || (F.Kind == EFlashKind::InCloud && F.Strokes != 1)) ? 1 : 0;
		bOrdered &= F.StartSec > Last;
		Last = F.StartSec;
		// The same slot gives the same flash again.
		FFlash G;
		Bad += FlashInSlot(S, Slot, G) && G.StartSec == F.StartSec && G.Seed == F.Seed && G.DistanceM == F.DistanceM ? 0 : 1;
	}
	const float Expected = PerMinute(S) * 60.f;
	TestTrue(FString::Printf(TEXT("about its rate over an hour (%d, %.0f expected)"), All, Expected), FMath::IsWithin((float)All, Expected * 0.85f, Expected * 1.15f));
	TestTrue(FString::Printf(TEXT("a third to the ground (%.2f)"), (float)Ground / FMath::Max(All, 1)), FMath::IsWithin((float)Ground / FMath::Max(All, 1), 0.26f, 0.40f));
	// Even over the area: a quarter within half the reach.
	TestTrue(FString::Printf(TEXT("as many to each square kilometre (%.2f within half the reach)"), (float)Near / FMath::Max(All, 1)), FMath::IsWithin((float)Near / FMath::Max(All, 1), 0.19f, 0.31f));
	TestTrue(TEXT("each within its slot and reach, of one to four strokes (one within the cloud), the same again"), Bad == 0);
	TestTrue(TEXT("in order of time"), bOrdered);
	// FlashesAt: what lights a time is what the slots before it hold, within a flash's life.
	{
		int32 Wrong = 0;
		for (int32 I = 0; I < 400; ++I)
		{
			const double T = 100.0 + I * 0.37;
			FFlash Got[8];
			const int32 N = FlashesAt(S, T, Got, 8);
			int32 Want = 0;
			for (int64 Slot = (int64)FMath::FloorToDouble((T - FlashLifeSec) / SlotSec); Slot <= (int64)FMath::FloorToDouble(T / SlotSec); ++Slot)
			{
				FFlash F;
				if (FlashInSlot(S, Slot, F) && F.StartSec <= T && T < F.StartSec + FlashLifeSec) { ++Want; }
			}
			Wrong += N == FMath::Min(Want, 8) ? 0 : 1;
			for (int32 K = 0; K < N; ++K) { Wrong += Got[K].StartSec <= T && T < Got[K].StartSec + FlashLifeSec ? 0 : 1; }
		}
		TestTrue(TEXT("the flashes lighting a time are those of the slots before it"), Wrong == 0);
	}
	// None under no storm; another world's seed, other flashes.
	{
		FFlash F;
		int32 Any = 0, Same = 0, Other = 0;
		const FStormNear Calm = Storm(EStormKind::None, 1.f, 0.8f);
		const FStormNear Else = Storm(EStormKind::Thunder, 1.f, 0.8f, 9001u);
		for (int64 Slot = 0; Slot < 2000; ++Slot)
		{
			Any += FlashInSlot(Calm, Slot, F) ? 1 : 0;
			FFlash A, B;
			const bool bA = FlashInSlot(S, Slot, A), bB = FlashInSlot(Else, Slot, B);
			Same += bA && bB ? 1 : 0;
			Other += bA != bB ? 1 : 0;
		}
		TestTrue(TEXT("none under no storm"), Any == 0);
		TestTrue(TEXT("another world's seed has its own flashes"), Other > Same);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLightningStrokesTest, "Slonk.Weather.Lightning.Strokes", SLONK_TEST_FLAGS)
bool FSlonkLightningStrokesTest::RunTest(const FString& Parameters)
{
	using namespace SlonkLightning;
	const FFlash G = ForcedFlash(10.0, 3000.f, 0.5f, EFlashKind::ToGround, 4242u);
	const FFlash C = ForcedFlash(10.0, 3000.f, 0.5f, EFlashKind::InCloud, 4242u);
	TestTrue(TEXT("a forced bolt has three strokes"), G.Strokes == 3);
	TestTrue(TEXT("dark before it starts and once it is over"), BrightnessAt(G, -0.01) == 0.f && BrightnessAt(G, FlashLifeSec + 0.01) == 0.f && BrightnessAt(C, FlashLifeSec + 0.01) == 0.f);
	TestTrue(TEXT("at its peak within milliseconds"), BrightnessAt(G, 0.006) > 0.8f * G.Peak);
	// Its strokes: as many rises in its light as strokes, the channel lit at each.
	int32 Rises = 0;
	float Prev = 0.f;
	bool bFalling = false;
	float ChannelPeaks = 0.f;
	for (int32 I = 0; I <= 1000; ++I)
	{
		const double T = I * 0.001;
		const float B = BrightnessAt(G, T);
		if (B > Prev + 1.0e-4f && bFalling) { ++Rises; bFalling = false; }
		if (B < Prev - 1.0e-4f) { bFalling = true; }
		Prev = B;
		ChannelPeaks = FMath::Max(ChannelPeaks, ChannelAt(G, T));
	}
	TestTrue(FString::Printf(TEXT("a rise of its light for each return stroke after the first (%d)"), Rises), Rises == G.Strokes - 1);
	TestTrue(TEXT("its channel lit at its strokes"), ChannelPeaks > 0.9f);
	TestTrue(TEXT("its channel dark once it is over"), ChannelAt(G, 0.9) == 0.f);
	TestTrue(TEXT("a flash within the cloud shows no channel"), ChannelAt(C, 0.01) == 0.f);
	TestTrue(TEXT("a flash within the cloud flickers on a quarter of a second"), BrightnessAt(C, 0.25) > 0.05f && BrightnessAt(C, 0.25) < BrightnessAt(C, 0.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLightningBoltTest, "Slonk.Weather.Lightning.Bolt", SLONK_TEST_FLAGS)
bool FSlonkLightningBoltTest::RunTest(const FString& Parameters)
{
	using namespace SlonkLightning;
	const float H = 2000.f;
	TArray<FBoltSegment> P;
	BoltPath(1234u, H, P);
	// The main channel: the full-width segments, joined end to end from the cloud's base to the ground.
	TArray<FBoltSegment> Main;
	int32 Thin = 0;
	for (const FBoltSegment& S : P) { if (S.Width >= 1.f) { Main.Add(S); } else { ++Thin; } }
	bool bJoined = Main.Num() > 0;
	for (int32 I = 0; I + 1 < Main.Num(); ++I) { bJoined &= Main[I].B.Equals(Main[I + 1].A, 1.0e-3f); }
	TestTrue(TEXT("the main channel is joined end to end"), bJoined);
	TestTrue(TEXT("from the cloud's base"), Main.Num() > 0 && FMath::IsNearlyEqual(Main[0].A.Z, H, 1.f));
	TestTrue(TEXT("to the ground where it strikes"), Main.Num() > 0 && Main.Last().B.Equals(FVector3f::ZeroVector, 1.0e-3f));
	float Longest = 0.f, Wander = 0.f, Lowest = 1.0e9f;
	for (const FBoltSegment& S : P)
	{
		Longest = FMath::Max(Longest, (S.B - S.A).Size());
		Wander = FMath::Max(Wander, FMath::Sqrt(FMath::Square(S.B.X) + FMath::Square(S.B.Y)));
		Lowest = FMath::Min(Lowest, FMath::Min(S.A.Z, S.B.Z));
	}
	TestTrue(FString::Printf(TEXT("kinked every few tens of metres (%.0f m at most)"), Longest), Longest < 120.f);
	TestTrue(FString::Printf(TEXT("wandering some tenths of its height aside (%.0f m)"), Wander), Wander > 0.05f * H && Wander < 0.9f * H);
	TestTrue(TEXT("nothing below the ground"), Lowest > -1.f);
	TestTrue(TEXT("with branches off it, thinner"), Thin > 20);
	TArray<FBoltSegment> Q, R;
	BoltPath(1234u, H, Q);
	BoltPath(1235u, H, R);
	TestTrue(TEXT("the same seed makes the same bolt"), Q.Num() == P.Num() && Q[Q.Num() / 2].A.Equals(P[P.Num() / 2].A));
	TestTrue(TEXT("another seed another"), R.Num() != P.Num() || !R[R.Num() / 2].A.Equals(P[P.Num() / 2].A, 1.f));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
