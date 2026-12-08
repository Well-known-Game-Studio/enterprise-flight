// Slonk - the weather where you stand, its third part: lightning close by. In a storm over the place (a thunderstorm's,
// an ash plume's, an ion storm's crackle, now and then a dust storm's dry flash), flashes come within some kilometres of
// it: most within the cloud, lighting its base from inside, some to the ground, a bolt from the cloud's base down in a few
// return strokes that light the land about. Their times and places are worked out here from the world's clock alone (so
// every frame rate and every camera sees the same ones), and each bolt's path from its seed, tested without anything
// drawn. ULightningComponent draws them: the bolt, the light it throws on the land, the cloud base's glow (through the
// fog's material).

#pragma once

#include "CoreMinimal.h"
#include "PlanetWeather.h"

namespace SlonkLightning
{
	/** Whether lightning is drawn close by (slonk.Weather.Lightning). */
	SLONK_API bool Enabled();

	enum class EFlashKind : uint8 { InCloud, ToGround };

	/** A flash near a place: when it starts (the world's seconds), its kind, where (bearing from the place's north,
	 *  radians, and how far, m, along the ground), how many return strokes, how bright (0..1 of the storm's), its shape's
	 *  seed. */
	struct FFlash
	{
		double StartSec = 0.0;
		EFlashKind Kind = EFlashKind::InCloud;
		float Bearing = 0.f;
		float DistanceM = 3000.f;
		int32 Strokes = 1;
		float Peak = 1.f;
		uint32 Seed = 0;
	};

	/** The flashes about a place: a storm's kind and strength there, the world's seed. */
	struct FStormNear
	{
		EStormKind Kind = EStormKind::None;
		float Storm = 0.f;
		/** The storm look's flashes: how often a storm cell flashes, a second (FStormLook::LightningRate). */
		float LookRate = 0.f;
		uint32 Seed = 0;
	};

	/** How many flashes a minute within FlashReachM of a place: some ten at a thunderstorm's heart, two dozen in an ion
	 *  storm's crackle, a few an hour in a dust storm; none under no storm or a weak one. */
	SLONK_API float PerMinute(const FStormNear& S);
	/** The share of them that strike the ground: a thunderstorm's third, an ash plume's half, few of the others'. */
	SLONK_API float GroundShare(EStormKind K);

	/** How far about the place flashes are found, m, and the nearest: a flash closer than a few hundred metres would be on
	 *  the camera. The flashes come in slots of SlotSec, a flash in a slot by chance. */
	constexpr float FlashReachM = 12000.f;
	constexpr float FlashNearestM = 600.f;
	constexpr double SlotSec = 0.25;
	/** How long a flash lights at most, s (its last stroke's glow gone). */
	constexpr double FlashLifeSec = 1.0;

	/** The flash born in a time slot about a place, if one is (the slot's index, the world's seconds over SlotSec). */
	SLONK_API bool FlashInSlot(const FStormNear& S, int64 Slot, FFlash& Out);
	/** The flashes lighting a place at a time (started within FlashLifeSec), at most MaxOut, the latest last. */
	SLONK_API int32 FlashesAt(const FStormNear& S, double TimeSec, FFlash* Out, int32 MaxOut);

	/** How bright a flash is T seconds after it starts, 0..its peak: each return stroke a sharp spike decaying within tens
	 *  of milliseconds with a dimmer glow lingering after it (the continuing current), the strokes some 40 to 90 ms apart;
	 *  a flash within the cloud one longer flicker. 0 before it starts and once it is over. */
	SLONK_API float BrightnessAt(const FFlash& F, double T);
	/** Whether the bolt's channel shows at T: a stroke's channel is lit while its spike lasts, and dimly between. */
	SLONK_API float ChannelAt(const FFlash& F, double T);

	/** A bolt's path, from its top (the cloud's base, Height m over the ground under it) to the ground, in metres about the
	 *  point on the ground it strikes (z up): the main channel jagged as a lightning bolt is, kinked every few tens of
	 *  metres and wandering some tenths of its height aside, and a few branches off its upper part forking down and out
	 *  and dying in the air. As segments (A, B) with a width share each (the main channel 1). */
	struct FBoltSegment { FVector3f A; FVector3f B; float Width = 1.f; };
	SLONK_API void BoltPath(uint32 Seed, float HeightM, TArray<FBoltSegment>& Out);

	/** For filming and checking: a flash forced now (ship weather flash), at a distance and bearing, of a kind. */
	SLONK_API FFlash ForcedFlash(double NowSec, float DistanceM, float Bearing, EFlashKind Kind, uint32 Seed);
}
