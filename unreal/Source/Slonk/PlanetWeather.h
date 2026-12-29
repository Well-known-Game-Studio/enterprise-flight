// Slonk - per-world weather maps. An equirectangular texture over the cloud shell's frame that both the shell
// material and the ray-marched layer sample, so the two read as one sky at the hand-over: R the continent-scale
// masses (drawn into zonal fronts), G the kilometre cells, B the cloud type (0 heaped, 1 sheet), A the storm (of the
// world's kind, EStormKind), which the cloud shell draws. Beside it a flow map: RG the wind at the clouds (east,
// north, at a half), B its speed, A the high cirrus; the shell lays its fine detail along the wind.
//
// The weather is laid out over the world's ground at a time (FPlanetWeatherSpec::Time, the game's clock) and turned
// onto the shell's frame as the map is made: each latitude's clouds drift round with its winds, and the storms are
// born, travel and die out. Between the makings of its map the materials carry the last one on along the same drift
// (a drift map, SlonkWeather::DriftImage), and the shell crossfades from the map before.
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
	/** How fast its winds carry its weather: radians of arc a second at a wind of 1 (WindAt's, about a jet's core), its
	 *  winds' speed over its radius (30 m/s on a world of cells, 60 a one-cell world's (its deck, where it is one, superrotating near 100: DriftAt), 100 a gas
	 *  giant's jets, 300 an ice giant's, 20 a locked world's): 4.7e-6 on an Earth. 0 holds the weather still. */
	float WindRate = 0.f;

	bool IsLaidOut() const { return Cells > 0 || Jets > 0.f || !SubStellar.IsNearlyZero(); }
};

/** A storm on a weather map (SlonkWeather::Storms): where its middle is (unit, in the world's own frame: its ground's),
 *  how far it reaches (radians of arc), how hard it winds the clouds up (radians at its middle), which way it turns
 *  (StormSense), how much cloud it gathers, and whether it is a tropical cyclone (a clear eye, a dense wall, tight
 *  bands). On a world whose weather moves each storm lives a few days: born, carried along its track, gone. */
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
	/** How far through its life it is (0 born, 1 gone), how strong it is now (0..1: it grows, matures and wanes, and a
	 *  tropical cyclone wanes ashore; its wind, its reach and the cloud it gathers go with it), and where it was born. */
	float Age = 0.5f;
	float Strength = 1.f;
	FVector Born = FVector::ZAxisVector;
};

/** The ground under a world's weather, read off its terrain on a coarse grid (about 150 km on an Earth) in the world's
 *  own frame (SlonkWeather::ReadGround): land (1) or sea (0), its height in km, its warmth (0 at its solvent's
 *  freezing point, 1 at its boiling). The ground does not change, so it is read once and kept for the maps after. */
struct FWeatherGround
{
	static constexpr int32 W = 256;
	static constexpr int32 H = 128;
	TArray<float> Land;
	TArray<float> HeightKm;
	TArray<float> Warm;
	bool IsValid() const { return Land.Num() == W * H && HeightKm.Num() == W * H && Warm.Num() == W * H; }
	/** A layer read between its points at a direction (unit, the world's frame), wrapped round the seam, clamped at the
	 *  poles. */
	float At(const TArray<float>& Layer, const FVector& Dir) const;
};

/** A map's pixels with their mip chain (SlonkWeather::MakeImage), made off the game thread and handed to a texture
 *  whole (SlonkWeather::MakeTexture, UpdateTexture). */
struct FWeatherImage
{
	int32 W = 0;
	int32 H = 0;
	TArray<TArray<FColor>> Mips;
	bool IsValid() const { return W >= 2 && H >= 2 && Mips.Num() > 0 && Mips[0].Num() == W * H; }
	const TArray<FColor>& Pixels() const { return Mips[0]; }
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
	/** 1 for a giant: zones and belts by latitude with festoons and storm ovals; B is then zone (1) against belt (0), the
	 *  ovals laid over as zone, and G the ovals' share alone. */
	float Zonal = 0.f;
	/** Band frequency for a zonal map (the style's BandScale). */
	float BandScale = 14.f;
	/** How the world's air goes round (SlonkWeather::Circulate); none laid out leaves the masses to the noise alone. */
	FPlanetCirculation Circulation;
	/** How far its sky is one deck that superrotates where one cell reaches the poles (a Venus's, a hazy slow moon's:
	 *  the style's deck from 0.8 to 1): SlonkWeather::DriftAt carries such a deck at a Venus's cloud-top speed. 0 keeps
	 *  any one-cell world's patterns at half its wind. */
	float Superrotation = 0.f;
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
	 *  degrees (APlanetBody's cloud yaw): the weather, laid out over the ground, is turned onto the map by it. */
	float GroundYawDeg = 0.f;
	/** The weather's time, game seconds since the world began (UGameClockSubsystem::GetSeconds): where its clouds have
	 *  drifted and where its storms are in their lives. Nothing moves on a world whose circulation has no WindRate. */
	double Time = 0.0;
	/** The ground under it, once read (SlonkWeather::ReadGround): Generate reads it itself where the spec has ground and
	 *  none is given. Shared, read-only, by every map made after. */
	TSharedPtr<const FWeatherGround, ESPMode::ThreadSafe> Ground;
	/** Where the world's auroral ovals lie (Aurora.h), for an ion storm's ring about each magnetic pole: the north pole's
	 *  direction from the dipole's centre and that centre (in radii) in the ground's frame, and the ovals' colatitude from
	 *  the pole, radians (0: no field, no ring). The default is a field along the spin axis with its ovals at 69 degrees. */
	FVector MagAxis = FVector::ZAxisVector;
	FVector MagOffset = FVector::ZeroVector;
	float OvalColat = 0.3708f;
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
	/** The rock at each texel (ERock; 255 where the texel is sea), worked out only where asked (bRock: the rock, erosion and
	 *  rivers views). */
	TArray<uint8> Rock;
	/** The land model's change (cm), the water gathered (Flow) and the lakes' depth (cm), where it has been worn. */
	TArray<float> Erosion;
	TArray<float> Flow;
	TArray<float> Lake;
	bool bRock = false;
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
	/** The rock (LandModel.h), in each rock's own colour. */
	Rock,
	/** What erosion did (LandErosion.cpp): cut red, the field's land grey. */
	Erosion,
	/** The water gathered down the worn land, brighter the more, and its lakes. */
	Rivers,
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
	/** The wind at the clouds at Dir (unit, in the world's frame), a tangent vector about 1 long at a jet's core: the
	 *  cells' zonal winds (easterly trades, westerlies over the indirect cells, weak polar easterlies; a slow spinner's
	 *  superrotation; a giant's alternating jets; away from a locked world's star), and round each storm its swirl,
	 *  turning its way and spiralling in, as strong as the storm is. Prograde is the way the world turns. */
	FVector WindAt(const FPlanetWeatherSpec& Spec, const TArray<FWeatherStorm>& Storms, const FVector& Dir);
	/** How fast the clouds' patterns drift round a latitude (radians, measured from the equator): radians of longitude
	 *  for each radian a wind of 1 goes (the circulation's WindRate a second), east positive. The patterns move with the
	 *  wind lower down, about half the cells' zonal wind there, and a parallel near the pole is short, so it laps
	 *  sooner; a one-cell world's deck (Spec.Superrotation) superrotates as a Venus's, near 100 m/s out to 50 degrees,
	 *  lapping a Venus-sized world in some 4.5 days. None on a locked world (its clouds stand under its star) or with no
	 *  circulation laid out. */
	float DriftAt(const FPlanetWeatherSpec& Spec, float LatitudeRad);
	/** Dir carried round its latitude by the drift (DriftAt) for Advect radians of the wind's travel (WindRate x
	 *  seconds); negative goes back to where what is at Dir now was. */
	FVector Drifted(const FPlanetWeatherSpec& Spec, const FVector& Dir, float Advect);
	/** A deck world's deck in layers, as the clouds in depth draw it (WorldClouds.ush's SlonkDeckLayers, which this
	 *  mirrors): the share of the clouds' full density at V, the height over the deck's base in its own depth there (a
	 *  Venus's 22 km; 1 at its top). Its lower cloud the densest, to 0.14 (a Venus's 47.5 to 50.5 km), its middle cloud
	 *  to 0.41 (56.5 km), its upper cloud thinner to its top (70 km here, 72 on Venus), and a haze over it thinning out by
	 *  1.9 (90 km). */
	float DeckLayerShare(float V);
	/** How far any view ray from V (the height over a deck's base in its depth, DepthKm; 0 at the base) runs in the deck
	 *  before it has gathered Depth optical depths of it (DeckLayerShare times SigmaPerShare, a km): Depth over the
	 *  thinnest of the deck between its base and where the column over V has gathered Depth. A ray that climbs out of that
	 *  band has crossed as much deck as straight up, one that stays in it no thinner deck, and one that falls out through
	 *  the base leaves the clouds. Under the base as at it (the clouds' layer starts at the deck's base, so a ray from
	 *  below comes into the deck there, climbing). In its upper cloud, where the column over V is thinner than Depth,
	 *  further: as far as a ray that climbs out of it steeply needs to cross the upper cloud's thinning and the haze's
	 *  first scale depth, so the haze over it is traced too (growing without end toward 0.9 of its depth; 0 from there
	 *  up). */
	float DeckSightKm(float V, float DepthKm, float SigmaPerShare, float Depth, float* OutSigmaMin = nullptr);
	/** Where a deck world's deck tops out and how dense its column is at Z, the sine of the latitude (SlonkDeckFrame):
	 *  its top falling by Drop (of its depth) from 50 degrees to 80 (Venus's sinks from 72 km to 64 toward its poles),
	 *  and its density raised about 75 degrees by Collar (Venus's cold collar: its column twice as deep as at low
	 *  latitudes at Collar 1, the deck there sunk to 0.64 of its depth). OutTop: the deck's top, of its depth at the
	 *  equator; OutK: the density's factor. */
	void DeckLayerFrame(float Z, float Drop, float Collar, float& OutTop, float& OutK);
	/** A deck world's poles as its clouds in depth draw them (APlanetBody::CloudDeckLayers): a Venus's (bVenus), where one
	 *  cell reaches from its equator to its poles, sinks toward them by 8 km of its 22 and is deeper in a collar about 75
	 *  degrees (OutDrop 8/22, OutCollar 1, for DeckLayerFrame); a Venus's in cells, a giant's, a locked world's and any
	 *  other world's stay level (0, 0). */
	void DeckPoles(bool bVenus, const FPlanetWeatherSpec& Spec, float& OutDrop, float& OutCollar);
	/** A deck world's face from orbit (DeckFace.ush's SlonkDeckFace, its twin: change the two together): at the cloud-frame
	 *  direction N, an albedo factor (rgb) and how much of the shell's streaks to keep (A), for its streaks there (Detail,
	 *  0..1, and CiDev, its long streaks' noise less its mean) and the parameters DeckFaceParams gives, the sun SunC in the
	 *  cloud frame. Where its deck is darker or brighter, as Venus's ultraviolet face is. */
	FLinearColor DeckFaceAt(const FVector& N, float Detail, float CiDev, const FVector& Face, const FVector& Wave, const FVector& Mode, const FVector& SunC);
	/** The face's parameters for a world: Face (its strength, Strength, as its sky is a deck; its cells a hemisphere; its
	 *  polar collar, DeckPoles'), Wave (at game time Time: the equatorial Kelvin wave's phase, lapping some 15% faster
	 *  than its superrotating deck, as Venus's 4-day mode; the Rossby wave's about 35 degrees, some 12% slower, its 5-day
	 *  mode; the Kelvin wave's share, the two taking turns over some three weeks), Mode (1 a Venus, +-2 a hazy moon, its
	 *  sign the hemisphere the sun is over (SunC, in the cloud frame): its summer; the deck's sense round the pole). The
	 *  waves only where one cell carries the deck round (DriftAt's superrotation): a Venus in cells is banded. */
	void DeckFaceParams(bool bVenus, const FPlanetWeatherSpec& Spec, float Strength, double Time, const FVector& SunC, FVector& OutFace, FVector& OutWave, FVector& OutMode);

	/** What kind of air over a world's cloud tops colours its terminator (Terminator.ush): an Earth-like world's (an
	 *  Earth's, an ocean world's, a desert's, an ice world's), a lava world's, a Venus's, a Mars's, a hazy moon's; none
	 *  on a giant or an airless world. */
	enum class ETerminatorKind : uint8 { Off, Earthlike, Lava, Venus, Mars, HazyMoon };
	/** The air and haze over a world's cloud tops as Terminator.ush's SlonkTerminatorT takes them: Tau (the gas's optical
	 *  depth over the tops at 550 nm, the haze's (delta-scaled), the haze's Angstrom exponent), H (their scale heights,
	 *  km; how far the floor's shadow is eased: the sun's angular radius and the tops' relief, radians), R (the tops' radius, km; the floor's: the ground's, or a deck's body under
	 *  its top), O3 (an ozone layer's optical depth at 550 nm, its radius km). */
	struct FTerminatorAir
	{
		FVector Tau = FVector::ZeroVector;
		FVector H = FVector(8.5, 5.0, 0.0047);
		FVector R = FVector(6380.0, 6371.0, 0.0);
		FVector O3 = FVector::ZeroVector;
		bool bOn = false;
	};
	/** A world's air over its tops, from its kind, its radius, its clouds' top and depth (km), its air's scale height
	 *  (km), how far its sky is one deck (0..1), its haze's strength (1 its kind's own) and whether it has an Earth's
	 *  ozone; the sun's angular radius (radians). */
	FTerminatorAir TerminatorAir(ETerminatorKind Kind, double RadiusKm, double TopKm, double ThickKm, double ScaleHeightKm, float DeckK, float HazeK, bool bOzone, double SunRadiusRad = 0.0047);
	/** The Chapman function (the air mass along a ray at cosine Mu from the vertical, from radius r, through an exponential
	 *  layer of scale height H; X = r / H), above the horizon and below it (Terminator.ush's SlonkChapman). */
	double Chapman(double X, double Mu);
	/** The sunlight reaching radius RKm under a sun at Mu, as a share of an overhead sun's there, rgb (Terminator.ush's
	 *  SlonkTerminatorT: change the two together). */
	FVector TerminatorT(double RKm, double Mu, const FTerminatorAir& Air);
	/** How long, game seconds, each of the two layers of noise the clouds are drawn from lives before it is born again
	 *  from a fresh seed (so the drift's shear never runs on): about two days on an Earth, two weeks on a Jupiter. 0 on a
	 *  world whose weather does not move. */
	double LayerLife(const FPlanetWeatherSpec& Spec);
	/** Where in the shell's detail volume (0..8 on each axis) the fine detail's phase K (0 or 1) of life number Cycle is
	 *  read from: a fresh place each life, well mixed, so one life's detail is never a copy of the last's. */
	FVector DetailSeed(int64 Cycle, int32 K);
	/** The storms the circulation breeds on this spec's map at its time, placed as Generate places them (the tropical
	 *  cyclones born over the sea where the spec has ground), their middles in the world's own frame. */
	TArray<FWeatherStorm> Storms(const FPlanetWeatherSpec& Spec);
	/** The storms a circulation breeds on a map made from this seed (FPlanetWeatherSpec::Seed) at time 0, placed as
	 *  Generate places them: the extratropical cyclones along each storm track of each hemisphere, the tropical cyclones
	 *  born between 9 and 20 degrees. None on a giant, a locked world or a world of one cell. */
	TArray<FWeatherStorm> Storms(const FPlanetCirculation& C, const FVector& Seed);
	/** The ground under the weather, off its terrain (any thread; about 32 thousand terrain samples). bClimate: whether
	 *  its warmth is read (FPlanetWeatherSpec::bClimate), else it reads as neither warm nor cold. */
	FWeatherGround ReadGround(const FPlanetTerrainParams& Terrain, bool bClimate);
	/** The drift (DriftAt) down the map's rows, for the materials: W x H, row = latitude as the map's are, sixteen bits
	 *  of 0.5 + drift / 8 over R (high) and G (low). */
	void DriftImage(const FPlanetWeatherSpec& Spec, int32 W, int32 H, TArray<FColor>& Out);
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

	/** Fills Out (W x H, BGRA) with the weather fields over the sphere at the spec's time, row = latitude, in the shell's
	 *  frame (the weather laid out over the ground turned by GroundYawDeg). Safe off the game thread.
	 *  OutGround, where given, gets the share of the map the ground holds in place (GroundW x GroundH, the map's layout
	 *  at a quarter or half its size): what its ranges, rain shadows, deserts and cool seas add to the masses (R) and to
	 *  the cloud's type (G), as 0.5 + that. Between makings the materials carry the map on with the wind but not this:
	 *  they take it off the map as it reads where the map was carried from and lay it back where its ground is (SampleAt reads it:
	 *  its masses are the R share, its cells the G). A map with no ground has a layer of 0.5 everywhere. Its B is the share
	 *  of land there and its A how warm the ground is, as 0.2 + 0.8 of it (FWeatherGround::Warm: 0 at the solvent's
	 *  freezing point, 1 at its boiling; held from a quarter of the way under freezing, below which it is clipped), which
	 *  the clouds' organisation reads (CloudOrg.ush); with no ground, 0 and 0.6 (a warmth of 0.5). */
	void Generate(const FPlanetWeatherSpec& Spec, int32 W, int32 H, TArray<FColor>& Out, TArray<FColor>* OutFlow = nullptr, FWeatherDebugLayers* OutDebug = nullptr,
		TArray<FColor>* OutGround = nullptr);
	/** The ground layer's size (Generate's OutGround): a texel about 80 km across on an Earth, finer than the ground grid
	 *  the weather reads (FWeatherGround). */
	constexpr int32 GroundW = 512;
	constexpr int32 GroundH = 256;
	const TCHAR* ViewName(EWeatherView V);
	bool ViewNamed(const FString& Name, EWeatherView& Out);
	/** What a debug view's colours mean, one line for the screen. */
	const TCHAR* ViewLegend(EWeatherView V);
	struct FCoverCascade;
	/** A debug view of a world's weather as an image over its map (W x H, the map's own layout): the layer coloured,
	 *  wind arrows over the wind view, and over every view the coastlines (where the ground is known) and a grid of
	 *  latitude and longitude every 30 degrees, the equator brighter. The cover view shows the cover's cascade's mean
	 *  (CloudCoverOf, the style's Deck) where Cascade is given and on, else the engine layer's old cover. */
	void DebugImage(EWeatherView V, EStormKind Storms, int32 W, int32 H, const TArray<FColor>& Map, const TArray<FColor>& Flow,
		const FWeatherDebugLayers& Layers, float Coverage, TArray<FColor>& Out, float Deck = 0.f, const FCoverCascade* Cascade = nullptr);
	/** Writes the map as a PNG (debugging: set SLONK_DUMP_WEATHER in the editor's environment). Any thread. */
	void SavePng(const TArray<FColor>& Pixels, int32 W, int32 H, const FString& Path);
	/** The pixels with their mip chain, each mip the mean of four of the one before, down to a row. Any thread. */
	TSharedRef<FWeatherImage, ESPMode::ThreadSafe> MakeImage(TArray<FColor>&& Pixels, int32 W, int32 H);
	/** A transient texture with a full mip chain built from the pixels. Game thread. */
	UTexture2D* MakeTexture(const TArray<FColor>& Pixels, int32 W, int32 H, const FName& Name);
	/** A transient texture of an image and its mips (only copies them in). Game thread. */
	UTexture2D* MakeTexture(const FWeatherImage& Image, const FName& Name);
	/** Writes an image into a texture made by MakeTexture of the same size, every mip, on the render thread (the image
	 *  is held till it is done): no texture made, no hitch. False if the sizes differ. Game thread. */
	bool UpdateTexture(UTexture2D* Tex, const TSharedRef<const FWeatherImage, ESPMode::ThreadSafe>& Image);

	/** The map's masses and cells (0..1 each) at a direction in the frame the map is laid over (the cloud shell's), read
	 *  between its texels and round its seam as the materials' sampler reads it. False without a map of that size. */
	bool SampleAt(const TArray<FColor>& Pixels, int32 W, int32 H, const FVector& Dir, float& OutMasses, float& OutCells);
	/** The same for all four of the map's channels, 0..1 each (R the masses, G the cells, B the cloud's type, A the
	 *  storm). */
	bool SampleAll(const TArray<FColor>& Pixels, int32 W, int32 H, const FVector& Dir, FLinearColor& Out);
	/** How much of the sky over a place the cloud layer covers, 0 (clear) to 1 (a deck), from the map's masses and cells
	 *  there, as M_SlonkVolumetricCloud lays its coverage out: the bias it adds to its layout (its Cloud_GlobalCoverage
	 *  as ASlonkGameMode sets it from the style's Coverage and CloudDeck, and what the masses and the cells push it by
	 *  about that Coverage), read as cover from a clear sky at a bias of -0.55 to a deck at 0.25 (the material's
	 *  scattered sky, the engine's default, is -0.2). WeatherIn is how far the map has faded in
	 *  (APlanetBody::GetWeatherStrength): at 0 the style's own even sky. The numbers are the material's node graph's:
	 *  change them together. */
	float CoverOf(float Masses, float Cells, float Coverage, float Deck, float WeatherIn);
	/** The same cover as the cloud shell lays its clouds out (cloud_storms.py's storm node, which a world's clouds in
	 *  depth follow: WorldClouds.ush's SlonkWorldFieldAt), the map at full strength: its field, the masses' and the cells'
	 *  smoothsteps about the Coverage weighted 0.75 and 0.25 with the deck's 0.35 over them (its detail's streaks, about
	 *  0, left out), read as cover over the field's 0.43 to 0.64. Change them together. */
	float ShellCoverOf(float Masses, float Cells, float Coverage, float Deck);
	/** The shell's field itself, which ShellCoverOf reads as cover over 0.43 to 0.64 (and the clouds' organisation as how
	 *  deep in the field a place is). */
	float ShellFieldOf(float Masses, float Cells, float Coverage, float Deck);
	/** The shell's cover as ShellCoverOf has it, but its mean over the shell's detail as measured (its combined octaves
	 *  near a Gaussian of spread 0.073: slonk.Clouds.DetailDebug) and over the detail's crossfade (the old way's 0.45
	 *  centring raised the detail's mean midway through it), not at the detail's middle. */
	float ShellCoverMeanOf(float Masses, float Cells, float Coverage, float Deck);
	/** The cover's cascade (unreal/Shaders/CloudCover.ush; slonk.Clouds.Cover): the sky cloud where the shell's field
	 *  (the masses, cells and deck, as ShellFieldOf), its detail and the columns of the clouds in depth (a spread of their
	 *  own) stand over a bias. */
	struct FCoverCascade
	{
		/** On (never on a giant); how far a thunderstorm counts as a sheet; the shell's fill (its small clouds' share of
		 *  its opacity to the power 1 over it). */
		bool bOn = false;
		float StormSheet = 1.f;
		float Fill = 1.f;
		/** The field is read about Bias (set so a world keeps the shell's own mean cover: CoverBiasFor), the style's
		 *  Coverage laying the masses and cells out as the shell does; Kappa, how much further a deck stands the further
		 *  past filling its columns (1: as the field past the shell's edge raised it). */
		float Bias = 0.535f;
		float Coverage = 0.5f;
		float Kappa = 1.f;
		/** The columns' spread in the field's units (the old shell's edge of cloud some 0.06) and the detail's strength (1
		 *  the shell's own), for heaped cloud and for sheets. */
		float HeapSpread = 0.12f;
		float SheetSpread = 0.05f;
		float HeapDetail = 1.f;
		float SheetDetail = 1.f;
		/** The detail's octaves' means and the combined detail's spread in still air, as measured. */
		float M1 = 0.535f;
		float M2 = 0.451f;
		float DetailSpread = 0.088f;
	};
	/** The standard normal's CDF as CloudCover.ush's SlonkPhi has it (within 1.4e-4). */
	float Phi(float X);
	/** The cover a place has under the cascade, its mean over the shell's detail and the columns (CloudCover.ush's
	 *  SlonkCoverAt, its c averaged over them): Masses, Cells, Type the map's there, Storm the storm there times the
	 *  weather's strength, Deck the style's (its Coverage the cascade's), Wind the wind's speed there (0..1, the flow
	 *  map's: the detail's spread narrows in a strong wind). */
	float CloudCoverOf(float Masses, float Cells, float Type, float Storm, float Deck, const FCoverCascade& C, float Wind = 0.5f);
	/** The field the cascade's cover is held as on the clouds in depth's cloud map (CloudCover.ush's SlonkCoverField),
	 *  averaged over the shell's detail: what the clouds' organisation reads for FOrgPlace::Field. */
	float CloudCoverFieldOf(float Masses, float Cells, float Type, float Storm, float Deck, const FCoverCascade& C, float Wind = 0.5f);
	/** How much of what is under it a cloud hides, seen from space straight down (CloudCover.ush's SlonkCloudHides, which
	 *  this mirrors), 0..1: E how far its field stands over the edge of cloud (0 there, 1 where its columns are filled), Ty
	 *  the map's type, Deck the style's. */
	float CloudHides(float E, float Ty, float Deck);
	/** How high a heap stands, as a share of the most it can (WorldClouds.ush's SlonkHeapRise, which this mirrors): Up how far
	 *  its column is over the edge of cloud (0..1 across the edge), Past how far among the columns that are. */
	float HeapRise(float Up, float Past);
	/** And a sheet, Rise that: level where it is whole, its scraps, with C of the sky cloud, as heaps (SlonkSheetRise). */
	float SheetRise(float Rise, float C);
	/** The most a heap can stand, and a sheet's scrap (WorldClouds.ush's SlonkHeapMost, which this mirrors): Most as the field
	 *  gives it, held to what its width allows with C of the sky cloud; both, and the tile its puffs repeat over, in the
	 *  layer's heights. Org: how far the clouds' organisation, whose clouds are wider by far, takes the puffs' place. */
	float HeapMost(float Most, float C, float Tile, float Org);
	/** How much thinner the clouds in depth are drawn seen from CamKm up (WorldClouds.ush's SlonkHighThin, which this
	 *  mirrors), so that a column of optical depth TauFull hides what CloudHides has it hide: 1 under 20 km, whole from
	 *  200, never over 1; OnDeck how far a deck world's layers are on. */
	float HighThin(float CamKm, float E, float Ty, float OnDeck, float TauFull);
	/** The bias that gives the cascade, over a weather map (BGRA, W x H; a mip will do), the mean cover the shell's own
	 *  way gives it (ShellCoverMeanOf), each texel weighed by the ground it stands for: so turning the cascade on moves a
	 *  world's cover between the scales, not up or down. */
	float CoverBiasFor(const TArray<FColor>& Pixels, int32 W, int32 H, float Coverage, float Deck, const FCoverCascade& C);
	/** What the clouds' organisation reads at a place (CloudOrg.ush's SlonkWorldOrgMapTexel), each as its map has it. */
	struct FOrgPlace
	{
		/** The shell's field (ShellFieldOf), its cirrus (0..1) and the cloud's type (0 heaped, 1 a sheet). */
		float Field = 0.f;
		float Cirrus = 0.f;
		float Type = 0.f;
		/** The storm there (the map's A, as far as the weather is in). */
		float Storm = 0.f;
		/** The wind's speed (the flow map's B times 1.6, to 1), and how far it blows toward the equator (-1..1: the
		 *  wind's share toward the equator, southward in the northern hemisphere and northward in the southern). */
		float WindSpeed = 0.f;
		float TowardEquator = 0.f;
		/** The ground layer's land share and warmth (its B, and its A taken back from 0.2 + 0.8 of it: 0 at the
		 *  solvent's freezing point, 1 at its boiling, from -0.25)
		 *  there and some 160 km upwind (on an Earth: 0.025 of the radius), and its deck share (its G, 0.5 none). */
		float Land = 0.f;
		float Warm = 0.5f;
		float LandUp = 0.f;
		float WarmUp = 0.5f;
		float Sinks = 0.5f;
		/** The latitude (radians) and how high the sun stood two hours ago (the cosine of its angle from the zenith). */
		float LatitudeRad = 0.f;
		float SunUp = 0.f;
		/** Whether the world turns (so has the winds of latitudes: not one turning a face to its star) and whether its
		 *  ground is known (the ground layer drawn from its terrain). */
		bool bLatitudes = true;
		bool bGroundKnown = false;
	};
	/** The clouds' organisation's regimes at a place before the view's fades, 0..1 each: X closed cells, Y open cells,
	 *  Z streets (CloudOrg.ush's numbers: change the two together). The map's detail's streaks and the cirrus's noise are
	 *  the renderer's, so a place's field and cirrus here are their means, as ShellCoverOf's are. */
	FVector OrgRegimes(const FOrgPlace& P);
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
