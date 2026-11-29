// Slonk - per-world weather maps. An equirectangular texture over the cloud shell's frame that both the shell
// material and the ray-marched layer sample, so the two read as one sky at the hand-over: R the continent-scale
// masses (drawn into zonal fronts), G the kilometre cells, B the cloud type (0 heaped, 1 sheet), A the storm (of the
// world's kind, EStormKind), which the cloud shell draws. Beside it a flow map: RG the wind at the clouds (east,
// north, at a half), B its speed, A the high cirrus; the shell lays its fine detail along the wind.
#pragma once

#include "CoreMinimal.h"
#include "PlanetTerrain.h"

class UTexture2D;

/** What a world's storms are of (FPlanetWeatherSpec::Storms): the weather map's alpha is where they are, and the cloud
 *  shell draws them by their kind (M_PlanetClouds' storm node, tools/planet_materials/cloud_storms.py). */
enum class EStormKind : uint8
{
	None,
	/** Thunderheads, lit from within by lightning: in the tropics' convergence zone, the tropical cyclones' walls and
	 *  bands, the lows' fronts; on a giant deep in its belts. */
	Thunder,
	/** Dust and sand lifted by the wind over dry ground: regional storms the colour of the land, which hide it from
	 *  orbit, and the lows' fronts swept up in dust; the odd dry flash. */
	Dust,
	/** Charged clouds that glow of themselves and crackle with discharges of their own colour: sheets drifting in the
	 *  storm tracks and over the auroral latitudes. A strange world's. */
	Ion,
	/** Plumes of ash downwind of a lava world's vents, dark, shot through with volcanic lightning. */
	Ash
};

/** What a world's air is worked out from (SlonkWeather::Circulate). */
struct FCirculationInput
{
	double RadiusKm = 6371.0;
	/** Its spin about its +Z, degrees a second (APlanetBody::SpinDegPerSec: 0.0042 is a 24-hour day; negative turns
	 *  the other way). */
	double SpinDegPerSec = 0.0042;
	/** The air's Rayleigh scale height, km (8.5 on an Earth; 0 takes an Earth's). */
	float ScaleHeightKm = 8.5f;
	bool bGiant = false;
	/** An ice giant: its winds run three times a gas giant's, so it has few, broad bands. */
	bool bIceGiant = false;
	/** Held with one face to its star: the air rises under the star, wherever the poles are. */
	bool bLocked = false;
	/** The bearing of its star, planet-local and unit (a locked world's climate axis). */
	FVector StarBearing = FVector::ZeroVector;
	/** Warm seas to feed tropical cyclones: a sea of water or another liquid, not frozen over. */
	bool bWarmSeas = false;
	/** 0..1 how wet the world runs (its terrain's Moisture): more and stormier tropical cyclones on an ocean world. */
	float Moisture = 0.5f;
};

/** How a world's air goes round: the overturning cells between its equator and poles, the jets of a giant, and the
 *  storms they breed. Worked out from the world's spin, size and air by SlonkWeather::Circulate; the weather map lays
 *  its clouds out by it. */
struct FPlanetCirculation
{
	/** Overturning cells from the equator to each pole, odd so the air sinks over the cold pole: 1 on a slow spinner
	 *  (one cell from the equator to the pole, as a Venus or a Titan has), 3 on an Earth (rising at the equator and
	 *  about 60 degrees, sinking about 30 and at the pole), 5 on a fast one. 0 on a giant, whose bands are its jets, on
	 *  a world held to its star, and in a spec that lays out no circulation at all (the noise alone). */
	int32 Cells = 0;
	/** A giant's jets in each hemisphere, from the Rhines scale (0.5 sqrt(a Omega / U)): about one zone and belt
	 *  between each pair. Jupiter's 10-hour day and 100 m/s winds give 5.6; a Neptune about 1.5. 0 on a world with ground. */
	float Jets = 0.f;
	/** How strongly the circulation lays the clouds out against the weather's own noise, 0..1. */
	float Strength = 0.f;
	/** +1 if the world turns the positive way about its +Z, -1 the other way, 0 if it does not turn. A cyclone turns
	 *  the way the world does in the hemisphere its spin points into, the other way in the other. */
	float SpinSense = 0.f;
	/** Extratropical cyclones in each storm track of each hemisphere (Earth's run to about six at a time), and how
	 *  wide each is, radians of arc from its middle (about 9 degrees on an Earth: 1000 km). */
	int32 Cyclones = 0;
	float CycloneRadius = 0.16f;
	/** Tropical cyclones over warm seas, in all, and how wide each is (about 4 degrees on an Earth: 450 km). */
	int32 Hurricanes = 0;
	float HurricaneRadius = 0.07f;
	/** A locked world's climate axis, planet-local and unit (the rising air under its star); zero when it turns. */
	FVector SubStellar = FVector::ZeroVector;

	bool IsLaidOut() const { return Cells > 0 || Jets > 0.f || !SubStellar.IsNearlyZero(); }
};

/** A storm on a weather map (SlonkWeather::Storms): where its middle is (unit, in the map's frame), how far it reaches
 *  (radians of arc), how hard it winds the clouds up (radians at its middle), which way it turns (StormSense), how
 *  much cloud it gathers, and whether it is a tropical cyclone (a clear eye, a dense wall, tight bands). */
struct FWeatherStorm
{
	FVector Centre = FVector::ZAxisVector;
	float Reach = 0.f;
	float Wind = 0.f;
	float Sense = 0.f;
	float Boost = 0.f;
	/** Which way round its arms lie, radians: a low's comma tail, a tropical cyclone's bands. */
	float Phase = 0.f;
	bool bTropical = false;
};

struct FPlanetWeatherSpec
{
	/** Noise offset: the planet's seed, so two worlds with one style never share a front. */
	FVector Seed = FVector::ZeroVector;
	/** Scale of the masses on the unit sphere (the shell's CloudScale: 4 gives a few masses per hemisphere). */
	float Scale = 4.f;
	/** 0..1: how far the masses are pulled into east-west fronts. */
	float Fronts = 0.5f;
	/** Scale of the cell field relative to the masses (60 puts the cells at 100 to 200 km on an Earth). */
	float CellScale = 60.f;
	/** 1 for a giant: zones and belts by latitude with festoons and storm ovals; B is then zone (1) against belt (0). */
	float Zonal = 0.f;
	/** Band frequency for a zonal map (the style's BandScale). */
	float BandScale = 14.f;
	/** How the world's air goes round (SlonkWeather::Circulate); none laid out leaves the masses to the noise alone. */
	FPlanetCirculation Circulation;
	/** What its storms are of, and how stormy it is, 0..1: the share of the places its kind of storm could be that it
	 *  is. The map's alpha is the storm there (0 everywhere with none). */
	EStormKind Storms = EStormKind::None;
	float StormAmount = 0.f;
	/** The world's ground, when it has some (bTerrain): where its land, mountains, seas and warmth are shape its
	 *  weather (a coarse grid of it is read off the terrain as the map is made). */
	bool bTerrain = false;
	FPlanetTerrainParams Terrain;
	/** Whether its ground has a climate to read its warmth from (a temperate, ocean, desert or ice world): a Venus's,
	 *  a Mars's or a lava world's terrain has no snowline, so its warmth reads as frozen everywhere and is left out. */
	bool bClimate = true;
	/** How far the cloud shell's frame (the map's) has turned about the world's axis from its ground as the map is made,
	 *  degrees (APlanetBody's cloud yaw): the ground is read where it lies under each direction of the map. */
	float GroundYawDeg = 0.f;
};

/** What the weather was made from, per texel of its map, for the debug views (SlonkWeather::Generate fills it when
 *  asked): where the circulation's air rises (+1) and sinks (-1), and the ground under it, where the world has some
 *  (land 0 or 1, its height in km, its warmth: 0 at its solvent's freezing point, 1 at its boiling). */
struct FWeatherDebugLayers
{
	TArray<float> Rise;
	TArray<float> Land;
	TArray<float> HeightKm;
	TArray<float> Warm;
	bool bGround = false;
	bool bClimate = false;
};

/** The layers the weather debug view can show over a world (ship weather show <name>). */
enum class EWeatherView : uint8
{
	Off,
	/** The cover the shell draws, white cloud on dark: what the masses and cells make of the sky. */
	Cover,
	Masses,
	Cells,
	/** Heaped (warm orange) against sheet cloud (pale blue). */
	Type,
	/** The storms, in their kind's colour. */
	Storms,
	/** The wind: its direction as a hue round the colour wheel (east red, north yellow-green, west cyan, south violet),
	 *  its speed as brightness, with arrows along it. */
	Wind,
	Cirrus,
	/** The circulation: rising air red, sinking blue. */
	Rise,
	/** The ground: sea blue, land green to brown with height. */
	Land,
	Height,
	/** Warmth: blue through white at freezing to red. */
	Warmth,
	Count
};

/** How a world's storms look, for the cloud shell's material (SlonkWeather::StormLook). */
struct FStormLook
{
	/** What the clouds' colour is multiplied by where the storm is (dust and ash darken and colour them), and how much
	 *  of the ground the storm itself hides where it is full (dust, ash: most of it; thunderheads are cloud already). */
	FLinearColor Tint = FLinearColor::White;
	float Cover = 0.f;
	/** The storm's own glow where it is full, as a share of a sunlit cloud's brightness (an ion storm's; none else). */
	FLinearColor Glow = FLinearColor::Black;
	/** The lightning's colour, how often a storm cell flashes (a second), and how bright a flash is, as a share of a
	 *  sunlit cloud's brightness (a flash seen from orbit at night is as bright as a sunlit cloud and more; by day it is
	 *  lost against one). */
	FLinearColor LightningColor = FLinearColor::White;
	float LightningRate = 0.f;
	float LightningBrightness = 0.f;
};

namespace SlonkWeather
{
	/** How a world's air goes round, from its spin, size and air. The width of the cell next to the equator comes
	 *  from the thermal Rossby number, g H (dT/T) / (Omega a)^2, as 1.91 sqrt(Ro) radians (Held and Hou's scaling, set so
	 *  an Earth's day gives 30 degrees), and the cells share the way to the pole alike. A giant gets jets by the Rhines
	 *  scale instead (winds of 100 m/s, 300 on an ice giant), a locked world its rising air under the star. */
	FPlanetCirculation Circulate(const FCirculationInput& In);
	/** A zonal map's band frequency (FPlanetWeatherSpec::BandScale's meaning: the masses go as sin(latitude x 0.45
	 *  BandScale)) that gives a giant one zone and one belt per jet. */
	float BandScaleForJets(float Jets);
	/** How the circulation lays the clouds out at a latitude (radians, measured from the climate's equator):
	 *  1 where the air rises (the equator's narrow convergence zone, the storm tracks at the edges between the second
	 *  and third cells), -1 where it sinks (the subtropical highs, the pole), in between elsewhere. */
	float RisingAt(const FPlanetCirculation& C, float LatitudeRad);
	/** The way a storm centred at Centre (unit, in the map's frame) turns: +1 the positive way about Centre, -1 the
	 *  other (a cyclone turns with the world in the hemisphere its spin points into). 0 on a world that does not turn. */
	float StormSense(const FPlanetCirculation& C, const FVector& Centre);
	/** Where the clouds now at Dir were before a storm at Centre wound them up: Dir turned back about Centre by the
	 *  storm's winding there, Sense x Wind x (1 - r / Reach)^2 radians at r radians from its middle (none from Reach
	 *  out), so the inner clouds have gone round furthest and the arms trail. */
	FVector Unwind(const FVector& Dir, const FVector& Centre, float Sense, float Wind, float Reach);
	/** A storm's arms at a place, 0..1 (1 on an arm's crest): Arms log spirals about its middle, Azimuth radians round
	 *  it (the positive way about the middle), R its distance out as a share of the storm's reach. Each crest turns back
	 *  against the storm's turn the further out it runs (Tightness radians of it each e-fold), so the arms trail. */
	float SpiralArm(float Azimuth, float R, float Sense, int32 Arms, float Tightness, float Phase);
	/** The wind at the clouds at Dir (unit, in the map's frame), a tangent vector about 1 long at a jet's core: the
	 *  cells' zonal winds (easterly trades, westerlies over the indirect cells, weak polar easterlies; a slow spinner's
	 *  superrotation; a giant's alternating jets; away from a locked world's star), and round each storm its swirl,
	 *  turning its way and spiralling in. Prograde is the way the world turns. */
	FVector WindAt(const FPlanetWeatherSpec& Spec, const TArray<FWeatherStorm>& Storms, const FVector& Dir);
	/** The storms the circulation breeds on this spec's map, placed as Generate places them (the tropical cyclones
	 *  over the sea where the spec has ground). */
	TArray<FWeatherStorm> Storms(const FPlanetWeatherSpec& Spec);
	/** The storms a circulation breeds on a map made from this seed (FPlanetWeatherSpec::Seed), placed as Generate
	 *  places them: the extratropical cyclones along each storm track of each hemisphere, the tropical cyclones between
	 *  9 and 22 degrees. None on a giant, a locked world or a world of one cell. */
	TArray<FWeatherStorm> Storms(const FPlanetCirculation& C, const FVector& Seed);
	/** One line for the logs: the cells or jets, the storms. */
	FString Describe(const FPlanetCirculation& C);
	const TCHAR* StormName(EStormKind K);
	/** The kind of storm by name ("thunder", "dust", "ion", "ash", "none"); false for another word. */
	bool StormNamed(const FString& Name, EStormKind& Out);
	/** How a kind of storm looks: Land is the world's dry ground (a dust storm takes its colour, lightened), Ion the
	 *  colour of a strange world's charged air. */
	FStormLook StormLook(EStormKind K, const FLinearColor& Land, const FLinearColor& Ion);
	/** The map's storm at a direction in its frame, 0..1 (its alpha), read as SampleAt reads the masses. False without
	 *  a map of that size. */
	bool StormAt(const TArray<FColor>& Pixels, int32 W, int32 H, const FVector& Dir, float& OutStorm);

	/** Fills Out (W x H, BGRA) with the weather fields over the sphere, row = latitude. Safe off the game thread. */
	void Generate(const FPlanetWeatherSpec& Spec, int32 W, int32 H, TArray<FColor>& Out, TArray<FColor>* OutFlow = nullptr, FWeatherDebugLayers* OutDebug = nullptr);
	const TCHAR* ViewName(EWeatherView V);
	bool ViewNamed(const FString& Name, EWeatherView& Out);
	/** What a debug view's colours mean, one line for the screen. */
	const TCHAR* ViewLegend(EWeatherView V);
	/** A debug view of a world's weather as an image over its map (W x H, the map's own layout): the layer coloured,
	 *  wind arrows over the wind view, and over every view the coastlines (where the ground is known) and a grid of
	 *  latitude and longitude every 30 degrees, the equator brighter. */
	void DebugImage(EWeatherView V, EStormKind Storms, int32 W, int32 H, const TArray<FColor>& Map, const TArray<FColor>& Flow,
		const FWeatherDebugLayers& Layers, float Coverage, TArray<FColor>& Out);
	/** Writes the map as a PNG (debugging: set SLONK_DUMP_WEATHER in the editor's environment). Any thread. */
	void SavePng(const TArray<FColor>& Pixels, int32 W, int32 H, const FString& Path);
	/** A transient texture with a full mip chain built from the pixels. Game thread. */
	UTexture2D* MakeTexture(const TArray<FColor>& Pixels, int32 W, int32 H, const FName& Name);

	/** The map's masses and cells (0..1 each) at a direction in the frame the map is laid over (the cloud shell's), read
	 *  between its texels and round its seam as the materials' sampler reads it. False without a map of that size. */
	bool SampleAt(const TArray<FColor>& Pixels, int32 W, int32 H, const FVector& Dir, float& OutMasses, float& OutCells);
	/** How much of the sky over a place the cloud layer covers, 0 (clear) to 1 (a deck), from the map's masses and cells
	 *  there, as M_SlonkVolumetricCloud lays its coverage out: the bias it adds to its layout (its Cloud_GlobalCoverage
	 *  as ASlonkGameMode sets it from the style's Coverage and CloudDeck, and what the masses and the cells push it by
	 *  about that Coverage), read as cover from a clear sky at a bias of -0.55 to a deck at 0.25 (the material's
	 *  scattered sky, the engine's default, is -0.2). WeatherIn is how far the map has faded in
	 *  (APlanetBody::GetWeatherStrength): at 0 the style's own even sky. The numbers are the material's node graph's:
	 *  change them together. */
	float CoverOf(float Masses, float Cells, float Coverage, float Deck, float WeatherIn);
	/** Where the sun's light on its way to a place crosses a shell of LayerRadiusCm about the planet's middle (the
	 *  middle of the cloud layer), both from that middle: the place itself if it is at or over the shell or no sun is
	 *  given. OutSunUp is how high the sun stands there, the cosine of its angle from the zenith (1 with no sun given). */
	FVector SunThroughLayer(const FVector& PlaceFromCentre, const FVector& ToSun, double LayerRadiusCm, double& OutSunUp);
	/** How much of the sun's light a sky covered that far keeps from all the ground under it: all of it under a deck
	 *  (cover 0.97 and over), none under anything less than a sky cloud nearly all over (to 0.88). Under a broken sky
	 *  the sun comes and goes between the clouds, and which it is at a place is the layer's own fine noise, which only
	 *  the renderer has: the map knows the share of the sky that is cloud there, not where each cloud's shadow falls;
	 *  and a veil over four fifths of the sky still lets the sun through (seen in game at a cover of 0.83, sharp
	 *  shadows on the ground; every sky of 0.96 and over was a deck with none). */
	float DeckShade(float Cover);
}
