// Slonk - auroras: each world's magnetic field, its star's activity, and the auroral ovals the two make.
//
// A world with a dynamo has a magnetic field: a giant always (Jupiter's fourteen times the Earth's at its cloud tops,
// an ice giant's tilted far from its spin and set off its centre), a rocky world when it is big enough to keep a
// molten core and turns quickly enough to stir it, none on a world whose core does not convect, as a Venus's, or a small dead one like a Mars.
// Its star blows a wind against the field: the Sun's, an M dwarf's close in (its worlds lie a tenth of an AU from it, so
// its wind presses on them a hundred times as hard), a young star's far stronger, an A star's or a white dwarf's barely
// at all. Where the wind's pressure balances the field's (the magnetopause, ten radii out on the Earth), the field lines
// that reach it come down to the ground in an oval round each magnetic pole: sin^2 of the oval's colatitude is one over
// the magnetopause's distance in radii, about 18 degrees from the pole on the Earth. A harder wind or a weaker field
// pushes it toward the equator and widens it; the wind's power lights it. The ovals stand a little further from the pole
// on the night side, where they are widest and brightest, and they brighten every few hours in a substorm that breaks
// out near midnight and spreads.
//
// Their colours come from the air: oxygen's green with its red above, nitrogen's blue-violet and pink at the lower edge,
// on an Earth; a hydrogen giant's faint pink; a lava world's sodium orange; a strange world's charged air its own (the
// colour its ion storms glow). The layer they glow in stands 10 to 47 scale heights up, 90 to 400 km on an Earth.
//
// Everything here is a pure function of a world's and its star's rolls and the game's time, so tests and the scanner read
// the same auroras the materials draw.

#pragma once

#include "CoreMinimal.h"

enum class EPlanetArchetype : uint8;
enum class EStarClass : uint8;
enum class EStellarKind : uint8;

/** A world's magnetic field, as its dynamo makes it. */
struct FMagneticField
{
	/** The field at the magnetic equator on the surface (a giant's at its cloud tops), in the Earth's (about 0.3 gauss);
	 *  0 for none. */
	float Strength = 0.f;
	/** The north magnetic pole's direction from the dipole's centre, planet-local, unit. */
	FVector Axis = FVector::UpVector;
	/** The dipole's centre from the planet's, planet-local, in radii (an ice giant's sits a third to half a radius out). */
	FVector Offset = FVector::ZeroVector;

	bool HasField() const { return Strength > 0.02f; }
	/** The axis's tilt from the spin axis, degrees. */
	float TiltDeg() const { return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp((float)Axis.Z, -1.f, 1.f))); }
};

/** A star's activity: its wind, its cycle and its flares. */
struct FStarActivity
{
	/** The wind's pressure 1 AU from the star, in the Sun's: a world's is this over its distance in AU squared. */
	float Wind = 1.f;
	/** The star's cycle (the Sun's eleven years), years; 0 for none. Its phase, 0..1, at game time 0, and how far the
	 *  wind and the flares swing over it (0.3: a third harder at its maximum than its mean). */
	float CycleYears = 11.f;
	float CyclePhase = 0.f;
	float CycleDepth = 0.3f;
	/** Big flares a day (the Sun's a few a week at its maximum; an M dwarf's several a day). */
	float FlaresPerDay = 0.3f;
	/** What its flares are drawn from (SpaceWeather.h); 0 for a star with none rolled. */
	uint32 Seed = 0;
	/** What kind of activity it is, for the scanner: "a cycle", "a flare star", "quiet". */
	const TCHAR* Kind = TEXT("a cycle");

	/** The cycle now, -1 at its minimum to 1 at its maximum (0 with no cycle). */
	float CycleAt(double TimeS) const;
	/** Whether the cycle is on its way up now (from its minimum toward its maximum). */
	bool CycleRising(double TimeS) const;
	/** The wind's pressure at 1 AU now, swung by the cycle. */
	float WindAt(double TimeS) const { return Wind * (1.f + CycleDepth * CycleAt(TimeS)); }
};

/** A world's auroras: its field, the wind on it, and the ovals and their look. */
struct FAuroraSpec
{
	/** Whether it has any: a field, and a wind or (a giant) a drive of its own. */
	bool bOn = false;
	FMagneticField Field;
	FStarActivity Star;
	/** Its distance from its star, AU (the wind on it falls with the square of it). */
	float OrbitAu = 1.f;
	/** A debug multiplier of the wind on it (aurora wind <x>). */
	float WindScale = 1.f;
	/** The giants' own drive (Jupiter's main oval is lit by its spin and its moons, not the Sun's wind), 0..1.2. */
	float Internal = 0.f;
	/** How bright its ovals glow at the Earth's quiet level: 1, scaled by the wind's power and its own drive. */
	float Brightness = 0.f;
	/** The colours by height: nitrogen's lower edge, the main line, and the top. */
	FLinearColor Low = FLinearColor(0.7f, 0.3f, 1.f);
	FLinearColor Main = FLinearColor(0.3f, 1.f, 0.45f);
	FLinearColor High = FLinearColor(1.f, 0.2f, 0.15f);
	/** Those colours in words, for the scanner ("green, red above"). */
	const TCHAR* Colours = TEXT("green, red above");
	/** The glowing layer's bottom and top above the ground (a giant's deck), km. */
	float BottomKm = 90.f;
	float TopKm = 400.f;
	/** The mean time between substorms, game seconds (three hours on an Earth; sooner under a harder wind). */
	float SubstormEvery = 3.f * 3600.f;
	uint32 Seed = 0;
	/** Debug: a substorm kicked off at this game time and of this strength (aurora storm), over the rolled ones; -1 none. */
	double KickTime = -1.0;
	float KickStrength = 0.f;
};

/** The ovals at a moment: where they lie and how bright, and the substorm. */
struct FAuroraNow
{
	/** The wind's pressure on the world now (in the Sun's at 1 AU) and the magnetopause's distance, in radii. */
	float Pressure = 1.f;
	float Standoff = 10.f;
	/** The ovals' colatitude from each magnetic pole on the day side and the night side, radians, and their width
	 *  (half the band, radians) on each. */
	float ColatDay = 0.f;
	float ColatNight = 0.f;
	float WidthDay = 0.f;
	float WidthNight = 0.f;
	/** How brightly they glow now (FAuroraSpec::Brightness swung by the cycle and the substorm). */
	float Brightness = 0.f;
	/** The substorm: how strong, 0..1, and how far through its spread (0 at its onset, 1 an hour and a half on). */
	float Substorm = 0.f;
	float SubstormAge = 1.f;
	/** How hard a storm from its star blows on it now (SpaceWeather.h), 0 for none .. 1. */
	float Storm = 0.f;
};

namespace SlonkAurora
{
	/** A world's field from what it is: a giant's always; a rocky world's from its size and its day (none under about
	 *  3500 km of radius or with a day longer than about 80 of the Earth's); a locked world's weak; none on a Venus, a
	 *  Mars or a moon. A strange world (Strangeness above 0) may have lost its dynamo. Its own stream of the hash. */
	SLONK_API FMagneticField FieldFor(EPlanetArchetype Type, float RadiusKm, float SpinDegPerSec, bool bLocked, float Strangeness, uint32 Hash);
	/** A star's activity from its class and its kind, from the seed. */
	SLONK_API FStarActivity ActivityFor(EStarClass Class, EStellarKind Kind, uint32 Seed);
	/** The magnetopause's distance in radii: 10 for the Earth's field under the Sun's wind at 1 AU, as the cube root of
	 *  the field over the sixth root of the pressure (Chapman and Ferraro). Never under 1.15: a field the wind crushes to
	 *  its surface holds nothing. */
	SLONK_API float StandoffRadii(float FieldStrength, float Pressure);
	/** The colatitude of the field lines that reach out that far (a dipole's: sin^2 colat = 1 / standoff), radians. */
	SLONK_API float OvalColatitude(float StandoffRadii);
	/** A world's auroras from its field, its star and its distance from it, and its air: the colours from its kind, its
	 *  strangeness and its charged air's colour (IonColor); the layer from its scale height (km; 0 for an Earth's). */
	SLONK_API FAuroraSpec Make(const FMagneticField& Field, const FStarActivity& Star, float OrbitAu, EPlanetArchetype Type, bool bAtmosphere, float Strangeness,
		const FLinearColor& IonColor, float ScaleHeightKm, uint32 Seed);
	/** The ovals at a game time, with a storm from the star blowing so hard on the world (FWorldStorm::At): it presses the field
	 *  in, up to thirty times as hard as the wind had, and peels its outer lines away, so the ovals of an Earth go from 72 degrees
	 *  to about 52 under the greatest there are, 40 at midnight, and are several times as bright. */
	SLONK_API FAuroraNow At(const FAuroraSpec& A, double TimeS, float Storm = 0.f);
	/** One line for the logs: the field, the wind and where the ovals lie. */
	SLONK_API FString Describe(const FAuroraSpec& A, double TimeS, float Storm = 0.f);
	/** The ovals' colatitude in the mean (day and night sides averaged, the cycle's mean wind, no substorm), radians; 0 for
	 *  a world with no field. Where an ion storm's ring lies. */
	SLONK_API float MeanOvalColat(const FAuroraSpec& A);
	/** The magnetic latitude (degrees) of the ovals' middle, day and night sides averaged. */
	SLONK_API float OvalLatitudeDeg(const FAuroraNow& N);
}
