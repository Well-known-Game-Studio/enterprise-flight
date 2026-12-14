// Slonk - the weather where you stand, its second part: what hangs in the air about the player. Fog lying in the low ground
// on a clear, calm night and burning off in the morning; a sea fog rolling in off a cool sea, where the ground holds its
// low deck of cloud; and the veil that what falls draws over the distance (rain greys it, snow hides it within a few
// hundred metres), a dust storm's or an ash fall's brown and grey murk, an ion storm's faint glow of its own. Worked out
// here from the sky over the place (Precipitation.h's FSkyOver and FPrecip), the time of day, the wind near the ground,
// the lie of the land about the place and the world itself, so it is tested without the material.
//
// The material's contract (built in the editor by tools/planet_materials/fog_material.py over unreal/Shaders/Fog.ush, not by code):
// /Game/Slonk/Materials/M_PP_Fog, a post-process material drawn over the scene before depth of field (the scene's own
// translucency in it; the rain drawn after motion blur is not), on an unbound post-process component the planet keeps.
// Each pixel's ray from the camera to the scene (or out of the air the fog lies in, round the curve of the world) is
// passed through two layers over the sea-level sphere, each of an extinction (per metre) even up to near its top and
// thinning to nothing across it (an inversion's lid, no tail): the fog, and the veil. What they take of the scene behind
// is put back as their own light: the sun on them at the camera (the sky atmosphere's, at the camera), a share of it on a
// forward glow about the sun, the less of it in a thick fog the lower the sun, and the clear sky's own light about the
// camera (its sky view); under a deck the deck's diffuse light instead; their glow. Its parameters, set each frame by
// the game (lengths in metres):
//     Up            vector  the camera's up from the world's middle (world axes, unit)
//     Alt, Radius   scalar  the camera's height over the sea, the world's radius
//     Start, Fade   scalar  how far from the camera the layers begin (the bridge's, a ship's interior), and how much of
//                           them is drawn (0..1: they fade out climbing away from the world)
//     FogExt, FogTop, FogSoft      scalar  the fog: its extinction under its top, its top over the sea, the half-width
//                                           of the lid it thins across
//     VeilExt, VeilTop, VeilSoft   scalar  the veil's
//     VeilReach     scalar  how far the veil reaches along the ground about the camera (a shower's cell; far for a deck)
//     FogColor, VeilColor          vector  their albedo (white: water's fog; dust's own colour)
//     Shade         scalar  how much of the sun the clouds keep off there: lit by the sun and the clear sky under none, by
//                           the deck's diffuse light under a full deck
//     DeckTint      vector  the clouds' colour (its brightest channel 1), the deck's light's
//     Glint         scalar  the share of the sun's light thrown forward, about the sun (0 under a deck: no sun to glint)
//     Glow          vector  their own light (an ion storm's, the night's), radiance in the scene's units, at full coverage
//     CamLocal      vector  the camera in the world's own frame (m), less how far the wind near the ground has carried the
//                           fog: its top rises and falls over swells some hundreds of metres across, fixed on the world
//     LocalX, LocalY, LocalZ  vector  that frame's axes, in the world's
// Without the material there is no fog and one line in the log says so; nothing else changes.

#pragma once

#include "CoreMinimal.h"
#include "Precipitation.h"

namespace SlonkFog
{
	/** The material's path and package; whether fog is drawn at all (slonk.Weather.Fog); how thick it is drawn for its
	 *  weather (slonk.Weather.FogDensity, 1 as worked out). */
	inline const TCHAR* FogMaterialPath = TEXT("/Game/Slonk/Materials/M_PP_Fog.M_PP_Fog");
	inline const TCHAR* FogMaterialPackage = TEXT("/Game/Slonk/Materials/M_PP_Fog");
	SLONK_API bool Enabled();
	SLONK_API float DensityScale();

	/** The fog's kind, for the readout: none, lying in the low ground after a clear night (radiation fog), rolled in off a
	 *  cool sea (advection fog). */
	enum class EFogKind : uint8 { None, Valley, Sea };
	/** The veil's: none, rain, snow (sleet between: by the share frozen), a dust storm's, an ash fall's, an ion storm's
	 *  glowing air. */
	enum class EVeilKind : uint8 { None, Rain, Snow, Dust, Ash, Ion };

	/** The time of day at a place, for the fog's round: the sun's hour angle (radians from the place's noon, rising with
	 *  time: negative in the morning), its declination and the place's latitude (radians, about the world's spin axis), and
	 *  whether the world has a day at all (one held to its star, or not turning, has none: the sun keeps its place). */
	struct FDayAt
	{
		bool bTurns = true;
		double HourAngle = 0.0;
		double Declination = 0.0;
		double Latitude = 0.0;
		/** The sine of the sun's elevation there now. */
		double SunUp = 1.0;
	};
	/** The time of day at a place (Up) with the sun along Sun, on a world turning about Axis (unit) at SpinRad radians a
	 *  second of its clock (the sense of its turning: positive turns it as SlonkFauna::GroundCarryCmS has it); held to its
	 *  star, no day. */
	SLONK_API FDayAt DayAt(const FVector& Up, const FVector& Sun, const FVector& Axis, double SpinRad, bool bLocked);
	/** How far the night's fog has come at a place, 0..1, by its time of day alone: none by day; settling in from two hours
	 *  after sunset, full four hours on; burning off over the two and a half hours after sunrise (longer where the sun
	 *  stays low at noon, but never past noon). All night through a polar night, none through a polar day; on a world with
	 *  no day, where the sun is down. A day's length is the world's own: the hours are twenty-fourths of it. */
	SLONK_API float NightFog(const FDayAt& Day);

	/** What the air about a place is worked out from. */
	struct FFogInput
	{
		/** The sky over the place and what falls from it (SlonkPrecip: SkyOver, PrecipFor). */
		SlonkPrecip::FSkyOver Sky;
		SlonkPrecip::FPrecip Precip;
		/** What the world's seas are of, whether its air has a climate (SlonkGenome::HasClimate), and how wet the world
		 *  runs (its terrain's Moisture, 0 a desert world to 1 an ocean world). */
		ESolvent Solvent = ESolvent::Water;
		bool bClimate = true;
		float Moisture = 0.5f;
		/** The air's temperature at the ground there, as a share of the solvent's liquid range (SlonkTerrain::
		 *  TemperatureN: 0 freezing, 1 boiling). */
		double TempN = 0.3;
		/** The lie of the land about the place, over some tens of kilometres: its low ground's height over the sea (m:
		 *  where the night's fog gathers; 0 for the sea), and how much of it is land (0 all sea, 1 all land). */
		double LowM = 0.0;
		float LandShare = 1.f;
		/** How far the clouds' layer begins over the sea, m: the veil of what falls reaches up to it. */
		double CloudBaseM = 2000.0;
		/** The time of day (DayAt) and the wind near the ground (m/s). */
		FDayAt Day;
		double WindMS = 0.0;
		/** Where the place is (unit, in the frame the weather is laid out in), the world's radius, the game's time
		 *  (seconds), how long its day is (seconds of the clock; 0 none) and the world's seed: which nights bring fog and
		 *  which places it lies in. */
		FVector Dir = FVector::ZAxisVector;
		double RadiusCm = 6.371e8;
		double TimeSec = 0.0;
		double DaySec = 86400.0;
		uint32 Seed = 0;
		/** A dust storm's colour (its storm look's) and an ion storm's glow, as a share of a sunlit cloud's light (its
		 *  storm look's). */
		FLinearColor DustColor = FLinearColor(0.7f, 0.55f, 0.4f);
		FLinearColor IonGlow = FLinearColor::Black;
		/** For filming and checking a kind of fog at a place: 1 the night's fog at its thickest, 2 a sea fog's, whatever
		 *  the place's weather and time (its world's liquid kept); 0 as they are. */
		uint8 Force = 0;
	};

	/** What hangs in the air about a place: the fog and the veil, each an extinction (per metre) even up to Soft (metres)
	 *  under its top (metres over the sea), thinning straight to nothing Soft over it; their albedo; the air's own glow (as
	 *  a share of a sunlit cloud's light). */
	struct FFog
	{
		EFogKind Kind = EFogKind::None;
		float FogExt = 0.f;
		float FogTopM = 0.f;
		float FogSoftM = 10.f;
		FLinearColor FogColor = FLinearColor::White;
		EVeilKind Veil = EVeilKind::None;
		float VeilExt = 0.f;
		float VeilTopM = 0.f;
		float VeilSoftM = 200.f;
		/** How far the veil reaches along the ground about the place, m: a shower's cell, or all about. */
		float VeilReachM = 6.0e4f;
		FLinearColor VeilColor = FLinearColor::White;
		FLinearColor Glow = FLinearColor::Black;
		/** How strong the night's fog and the sea fog were found, 0..1 each, for the readout. */
		float ValleyShare = 0.f;
		float SeaShare = 0.f;
		bool Hangs() const { return FogExt > 0.f || VeilExt > 0.f; }
		/** How far one sees along the ground there, m (2% contrast, Koschmieder: 3.912 over the extinction), under both
		 *  layers' tops. */
		double VisibilityM() const;
	};

	/** What hangs in the air about a place: fog in the low ground after a clear, calm night where the world runs wet
	 *  and its air is neither hot nor deep frozen (on some nights, in some places); a sea fog over and along a cool sea,
	 *  where the ground holds a deck of low cloud there, thickest at night, lifted by a gale; under them the veil of
	 *  what falls, up to the clouds (rain's thin, snow's thick, sleet between; a world's drops of another liquid by their
	 *  size and fall), a dust storm's, an ash fall's, an ion storm's faintly glowing air. None on a world without a
	 *  climate but its storms' veils. */
	SLONK_API FFog FogFor(const FFogInput& In);

	/** What falling rain and snow take of the light, per metre: rain by its rate (mm an hour), its drops' size (mm) and
	 *  how fast they fall (m/s), as drops of one size would (3 R / D v: an Earth's 1 mm an hour 0.25 a km, 25 mm an hour
	 *  two kilometres to see, a drizzle's many small slow drops more for their rate, a world's drops of another liquid by
	 *  their own); snow far more (a millimetre of melt an hour leaves about a kilometre). */
	SLONK_API float RainExt(float MmPerHour, float DropMm, float FallMS);
	SLONK_API float SnowExt(float MmPerHour);

	/** Which nights and places bring fog, 0..1: a field over the world some hundreds of kilometres across that changes
	 *  over a day or two, smooth in place and time; Salt keeps the night's fog and the sea's apart. */
	SLONK_API float ChanceAt(const FVector& Dir, double RadiusCm, double TimeSec, double DaySec, uint32 Seed, uint32 Salt);

	/** A deck world's deep air under its deck (APlanetBody::DeckAir): its optical depth from its sea up, rgb (a Venus's
	 *  some 8, 15 and 33 in red, green and blue, as its 92 bars' Rayleigh scattering is: an Earth's is 0.1), its scale
	 *  height and its deck's base, m over the sea. None (Tau black) on any other world. */
	struct FDeckAir
	{
		FLinearColor Tau = FLinearColor::Black;
		float ScaleHeightM = 16000.f;
		float BaseM = 48000.f;
		bool IsOn() const { return Tau.G > 0.f; }
	};

	/** The deck's diffuse light in its deep air at a height (m over the sea) as a share of the light just under its base,
	 *  rgb, and 1 at the base and over it: two-stream through the air, which scatters and does not absorb, over ground
	 *  of albedo 0.1, (1 / 0.9 + 3/4 tau under the height) / (the same at the base). On a Venus's ground some 0.16, 0.09
	 *  and 0.04 of it, the orange dim of Venera's pictures. (Fog.ush's SlonkDeckAirLight: change the two together.) */
	SLONK_API FLinearColor DeckAirLight(const FDeckAir& Air, double HeightM);

	/** How brightly a deck's base is lit under the sun at Mu0 (the cosine of its angle from the zenith), as a share of an
	 *  overhead sun's: its diffuse transmission's shape over the sun's height, Mu0 (2/3 + Mu0) over 5/3 (0.80 at 30 degrees
	 *  from the zenith, 0.35 at 60, 0.14 at 75); a little more after sunset, the deck's top some 20 km up still lit till
	 *  the sun is some 9 degrees down. */
	SLONK_API float DeckSunShare(double Mu0);

	/** One line for the readout: what lies in the air and how far one sees. */
	SLONK_API FString Describe(const FFog& F);
	SLONK_API const TCHAR* KindName(EFogKind K);
	SLONK_API const TCHAR* VeilName(EVeilKind K);
}
