// Slonk - the weather where you stand, its first part: what falls from the clouds over the player. Rain, drizzle,
// sleet and snow, of the world's own solvent (water, or methane, ammonia or sulphuric acid on a strange world), and ash
// under a lava world's plumes, worked out from the sky over the place (the world's weather map, PlanetWeather.h: how
// much of the sky is cloud there, sheet or heaped, and its storm), the air's temperature there (the terrain's climate)
// and the world itself (its solvent, its gravity). NS_Precip draws it about the camera (UPlanetPrecipComponent keeps
// it). What falls is worked out here from those alone, so it is tested without the asset.
//
// The asset's contract (built in the editor by tools/fx/precip.py, not by code): /Game/Slonk/FX/NS_Precip, two GPU
// emitters simulating in world space, Rain (drops drawn as streaks along their way past the camera) and Flakes (snow,
// sleet's pellets or ash, tumbling and wandering), each born at random through a ball about the component's origin
// (Lead ahead of it), which the game keeps at the camera with its z up from the ground: as many at each distance from
// it, from Inner out to Radius, so they crowd about the camera and thin out away from it, as many to each pixel near as
// far; each living a fixed while, fading in and out. Its user parameters, set each frame by the game:
//     User.RainRate    float        drops a second born in the ball (0: none; those out fall on as they would)
//     User.RainLife    float        s: how long a drop lives
//     User.RainFall    float        cm/s: how fast a drop falls, down the component's -z
//     User.RainSize    float        cm: a drop's streak's width
//     User.RainColor   LinearColor  its tint, as a share of the sky's light on it; its alpha the opacity
//     User.FlakeRate, User.FlakeLife, User.FlakeFall, User.FlakeSize (a flake's size), User.FlakeColor: the same for
//                                   the flakes
//     User.Radius      float        cm: the ball's radius about the origin
//     User.Inner       float        cm: how near the camera the nearest are born
//     User.Wind        Vector       world cm/s: the air's motion near the ground, which drops and flakes drift with
//     User.Carry       Vector       world cm/s: the ground's own velocity through the world from the planet's spin (as
//                                   NS_HerdDust's: zero while the spin is held), given to each in full at its birth
//     User.Lead        Vector       world cm: how far ahead of the origin the ball is (the camera's way over the ground
//                                   in half a drop's life), so a moving camera flies into falling rain, not out of it
//     User.CamVel      Vector       world cm/s: the camera's own velocity, which a drop's streak is drawn against
//     User.Streak      float        s: how long a drop's streak is drawn for, along its velocity less the camera's
//     User.Swirl       float        cm/s: how much a flake wanders about its fall
// Without the asset nothing falls and one line in the log says so; nothing else changes.

#pragma once

#include "CoreMinimal.h"
#include "PlanetWeather.h"
#include "WorldGenome.h"

namespace SlonkPrecip
{
	/** The system's path and package; whether anything falls at all (slonk.Weather.Precip); how many drops and flakes are
	 *  drawn for a rate (slonk.Weather.PrecipDensity, 1 as tuned). */
	inline const TCHAR* PrecipPath = TEXT("/Game/Slonk/FX/NS_Precip.NS_Precip");
	inline const TCHAR* PrecipPackage = TEXT("/Game/Slonk/FX/NS_Precip");
	SLONK_API bool Enabled();
	SLONK_API float DensityScale();

	/** The sky over a place, as the world's weather map has it there (APlanetBody::SkyOver): how much of it is cloud (0
	 *  clear to 1 a deck: SlonkWeather::CoverOf), the map's masses (how deep in a mass of cloud: the thicker the cloud)
	 *  and cells, whether the cloud there is heaped (0) or sheet (1), and its storm (0..1, of the world's kind). */
	struct FSkyOver
	{
		float Cover = 0.f;
		float Masses = 0.5f;
		float Cells = 0.5f;
		float Sheet = 0.f;
		float Storm = 0.f;
		EStormKind Kind = EStormKind::None;
		/** How much the ground there adds to the cloud's type (the map's ground layer, less its half): over a cool sea
		 *  under sinking air, its low deck of sheet cloud (up to about 0.3); under it a sea fog may lie (Fog.h). */
		float GroundDeck = 0.f;
	};

	/** What falls at a place is worked out from. */
	struct FPrecipInput
	{
		FSkyOver Sky;
		/** What the world's rain is of, and whether its air has a climate to read the temperature in (SlonkGenome::
		 *  HasClimate: a Venus's, a Mars's and a lava world's have none, and no rain reaches their ground). */
		ESolvent Solvent = ESolvent::Water;
		bool bClimate = true;
		/** How often what the sky would give falls there, 0..1: under 1 only the hearts of its showers rain (SlonkTerrain::RainShareAt),
		 *  and its thunderstorms. */
		float Often = 1.f;
		/** The air's temperature at the place, as a share of the solvent's liquid range (SlonkTerrain::TemperatureN: 0
		 *  freezing, 1 boiling). */
		double TempN = 0.3;
		double GravityCmS2 = 981.0;
		/** Where the place is (unit, in the frame the weather is laid out in: the ground's), the world's radius, the game's
		 *  time (seconds) and the world's seed: where the showers' cells are, which drift with the wind at the clouds. */
		FVector Dir = FVector::ZAxisVector;
		double RadiusCm = 6.371e8;
		double TimeSec = 0.0;
		uint32 Seed = 0;
		/** The wind at the clouds over the place, cm/s, in the same frame as Dir (SlonkWeather::WindAt x the circulation's
		 *  WindRate x the radius): the showers drift with it, and the air near the ground moves at a share of it. */
		FVector CloudWindCmS = FVector::ZeroVector;
	};

	/** The four ways rain falls, for the readout and the drops' size: drizzle from a thin deck, a steady rain from a
	 *  thick one, showers from heaped cloud, a thunderstorm's downpour. */
	enum class ERegime : uint8 { None, Drizzle, Steady, Showers, Downpour };

	/** What falls at a place. */
	struct FPrecip
	{
		/** How hard it falls, mm of liquid an hour: drizzle under half a mm, a steady rain 1 to 4, a shower to 10, a
		 *  thunderstorm's downpour 20 and more. Rain that dries before it reaches the ground (Virga) is not counted. */
		float MmPerHour = 0.f;
		/** The share of it that falls frozen: 0 rain, 1 snow, sleet between. */
		float Frozen = 0.f;
		/** How thick an ash fall is, 0..1 (an ash storm's), falling with or without rain. */
		float Ash = 0.f;
		ERegime Regime = ERegime::None;
		/** Rain from the clouds over the place that dries in the hot air before it reaches the ground, 0..1. */
		float Virga = 0.f;
		/** A drop's diameter (mm) and how fast it falls (m/s), and a flake's size and fall: by the world's gravity and how
		 *  dense its liquid is. */
		float DropMm = 0.f;
		float DropFallMS = 0.f;
		float FlakeMm = 0.f;
		float FlakeFallMS = 0.f;
		/** Their tint (a share of the light on them) and opacity. */
		FLinearColor DropColor = FLinearColor::White;
		FLinearColor FlakeColor = FLinearColor::White;
		/** The air's motion near the ground, cm/s, in the frame the input's wind was given in: a fifth of the wind at
		 *  the clouds, twice that in a storm's gusts. */
		FVector WindCmS = FVector::ZeroVector;
		bool Falls() const { return MmPerHour > 0.f || Ash > 0.f; }
	};

	/** What falls at a place: drizzle under a thin deck of sheet cloud and a steady rain under a thick one, showers under
	 *  heaped cloud where the sky is nearly all cloud and, in a deep moist mass (its masses from some 0.65), from a broken
	 *  sky too, from half cover, fewer and lighter and their cells over less of the ground the less cloud there is (in
	 *  cells some kilometres across that drift with the wind and come and go within the hour: ShowerAt), a downpour in a
	 *  thunderstorm's cells; frozen where the air there is at its
	 *  solvent's freezing point or under it, sleet a little over it; none of the solvent on a world without one that
	 *  rains (no seas, or molten rock) or without a climate, and drying away where the air is near boiling; ash under an
	 *  ash storm. */
	SLONK_API FPrecip PrecipFor(const FPrecipInput& In);

	/** How much of what falls at a place is drawn from a camera AltKm up, with the clouds' base BaseKm up and their tops TopKm. Under
	 *  a whole sheet, and in a storm, all of it up to the tops' last kilometre, where it thins out, for the cloud is all about the
	 *  camera there; under a broken sky it falls out of the heaps' bases, and between the heaps over them the air is clear. */
	SLONK_API double FallsAt(double AltKm, double BaseKm, double TopKm, const FSkyOver& Sky);

	/** What falls among a giant's decks (GiantDecks.ush lays them out) at S of their depth (0 the water clouds' bases at 7
	 *  bar, 1 the storms' anvils at 0.3), in a column whose top deck stands Top high (0..1; APlanetBody::GiantColumnAt), a
	 *  zone's (bZone) or a belt's, with a thunderstorm Storm (0..1): snow from the top deck, within it and some way under
	 *  it (a zone's of ammonia, white; a belt's the deeper decks', tan); under a zone's top deck the belts' deck at its own
	 *  depth, its snow under it; water rain under the water clouds' tops; in a thunderstorm a downpour up to its freezing
	 *  level and hail over it. Its drops and flakes by the world's gravity; the air's motion a tenth of the wind at the
	 *  clouds (CloudWindCmS: the ship rides the jet), more in a storm's gusts. */
	SLONK_API FPrecip GiantPrecipFor(float S, float Top, bool bZone, float Storm, double GravityCmS2, const FVector& CloudWindCmS);

	/** How long a shower's cell lives, s, and how wide the cells are, cm: Earth's air-mass showers, a few kilometres each,
	 *  last half an hour to an hour. */
	constexpr double ShowerLifeSec = 2700.0;
	constexpr double ShowerCellCm = 8.0e5;
	/** The showers' cells over a place at a time, 0 (none) to 1 (in the heart of one), of which a share of the ground
	 *  (0..1, the more the higher) is under one at a time. Each cell is born, drifts with the wind at the clouds and dies
	 *  within ShowerLifeSec; two generations of them overlap, half a life apart, so the field never jumps. */
	SLONK_API float ShowerAt(const FVector& Dir, double RadiusCm, const FVector& CloudWindCmS, double TimeSec, uint32 Seed, float Share);

	/** How fast a drop of a diameter (mm) of the solvent falls through the air, m/s: an Earth's raindrops (0.3 mm drizzle
	 *  1.2 m/s, a 2 mm drop 6.5 m/s: Atlas, Srivastava and Sekhon), scaled by the square root of the world's gravity and
	 *  of its liquid's density against water's. */
	SLONK_API float DropFallMS(float DiameterMm, double GravityCmS2, ESolvent S);
	/** A liquid's density against water's (methane 0.45, ammonia 0.68, sulphuric acid 1.83). */
	SLONK_API float LiquidDensity(ESolvent S);

	/** What NS_Precip is given each frame (its user parameters: see the contract above). */
	struct FPrecipFx
	{
		float RainRate = 0.f, RainLife = 1.f, RainFall = 0.f, RainSize = 0.f;
		FLinearColor RainColor = FLinearColor::Transparent;
		float FlakeRate = 0.f, FlakeLife = 1.f, FlakeFall = 0.f, FlakeSize = 0.f;
		FLinearColor FlakeColor = FLinearColor::Transparent;
		float Radius = 0.f, Inner = 0.f;
		FVector Wind = FVector::ZeroVector;
		FVector Carry = FVector::ZeroVector;
		FVector Lead = FVector::ZeroVector;
		FVector CamVel = FVector::ZeroVector;
		float Streak = 0.f, Swirl = 0.f;
		bool Falls() const { return RainRate > 0.f || FlakeRate > 0.f; }
	};
	/** The ball the drops and flakes are drawn in about the camera, cm (none nearer than Inner: a drop that close is a
	 *  bar across the view), how long each lives, s, and how many are out at most: MaxDrops in a downpour of
	 *  FullDropsMmH and more, MaxFlakes in a snowfall of FullFlakesMmH, fewer as the square root of a lighter rate. */
	constexpr float FxRadiusCm = 2500.f;
	constexpr float FxInnerCm = 250.f;
	constexpr float DropLifeSec = 1.5f;
	constexpr float FlakeLifeSec = 4.f;
	constexpr int32 MaxDrops = 48000;
	constexpr int32 MaxFlakes = 32000;
	constexpr float FullDropsMmH = 25.f;
	constexpr float FullFlakesMmH = 1.5f;
	/** The view it is drawn for: the wind near the ground, the ground's velocity and the camera's (world cm/s), how deep
	 *  in the night it is (0 day, 1 night: nothing is drawn, nothing lights it), how much of the sun's light the clouds
	 *  keep from it (APlanetBody::CloudShadeAt: it lights itself, so it is dimmed by hand), and how many are drawn for a
	 *  rate (DensityScale). */
	struct FPrecipView
	{
		FVector WindWorldCmS = FVector::ZeroVector;
		FVector CarryWorldCmS = FVector::ZeroVector;
		FVector CamVelWorldCmS = FVector::ZeroVector;
		double Night = 0.0;
		double Shade = 0.0;
		double Density = 1.0;
	};
	/** What falls, drawn: drops for its liquid share, flakes for its frozen share and its ash, as many out at a time as
	 *  the square root of the rate gives (Density scales them; at most MaxDrops and MaxFlakes), born as fast as they die;
	 *  dimmer under cloud, to two fifths under a deck, and less seen as the light goes. */
	SLONK_API FPrecipFx FxFor(const FPrecip& P, const FPrecipView& V);

	/** How wet the ground is (0 dry, 1 soaked: dark, glossy, puddled on the flat), stepped over DtSec of the game's clock
	 *  under what falls (P): soaked by its first half millimetre or so of rain (a downpour in a minute or two, a steady
	 *  rain in half an hour, a drizzle in hours); dried once it stops over an hour and a half, the quicker the hotter its air (TempN), the
	 *  slower under a deck (Shade) and much slower frozen; snow and sleet's frozen share do not wet it (snow lies). */
	SLONK_API float StepWetness(float Wet, const FPrecip& P, double TempN, double Shade, double DtSec);
	/** Where the ground stands under what falls now, as found on arriving somewhere new: soaked under rain, else dry. */
	SLONK_API float WetnessFor(const FPrecip& P);

	/** One line for the readout: what falls and how hard ("steady rain 2.1 mm/h, sleet 30%", "none"). */
	SLONK_API FString Describe(const FPrecip& P);
	SLONK_API const TCHAR* RegimeName(ERegime R);
}
