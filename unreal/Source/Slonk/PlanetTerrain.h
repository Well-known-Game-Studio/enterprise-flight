// Slonk - the planet height field. One deterministic function of a unit direction, evaluated in doubles on the
// CPU, so the terrain meshes, the ship's altitude and any future feature search all agree to the metre. The
// material only shades; it never moves a vertex.

#pragma once

#include "CoreMinimal.h"

struct FLandModel;
class FLandDetailTiles;

/** How a world's temperature is laid over its globe. */
enum class EClimateModel : uint8
{
	/** The home worlds' climate, as it always was: the snowline falls with the latitude to the sea at the poles. */
	Classic,
	/** A spinning world's, warmed or cooled as a whole by its genome (FPlanetTerrainParams::WarmthN): the snowline still
	 *  falls with the latitude, moved up or down by the warmth. The field reads its temperature as a locked world's
	 *  does: the heat dries the ground where the air runs past half the liquid range (a warm desert's equator), and
	 *  the snow is measured from the sea's surface, so the field's ice runs over the seas wherever even their surface
	 *  lies below freezing. Water worlds draw broken polar ice with open leads. A locked world can freeze solid. */
	Spin,
	/** A world held to its star by the tides: hot under the star, cold on the far side for ever, with a temperate ring
	 *  between, about ClimateAxis instead of the spin's. */
	Locked
};

/** What a strange world's ground is made into in places, over what its archetype gives it: one kind a world. The field
 *  marks where (FPlanetTerrainSample::Geo), the refinement shapes the last two hundred metres there, and the terrain
 *  material and the scatter read the mark. */
enum class EGeology : uint8
{
	None,
	/** Fields of crystal: columns jointed like basalt, shoulder to shoulder at every height, with tall prisms standing
	 *  out of them. */
	Crystals,
	/** Pans cracked into polygons: salt on a dry world's flats, frost-heaved ground on a cold one's. The pan lies level;
	 *  the material draws its cracks. */
	Polygons,
	/** Terraces: a slope stepped into level, rimmed treads one above the next, a hot spring's travertine, each tread a
	 *  pool. */
	Terraces,
	/** Forests of spires: hoodoos and needles of rock tens of metres tall, crowded on the dry ground. */
	Spires,
	/** Plains of glass: ground fused level and smooth, dark, crazed with cracks. */
	Glass,
	Count
};

/** Everything the height function needs, derived from the planet's style once per planet. (Any setting added here must be
 *  added to SlonkLand::Fingerprint too, in LandCache.cpp, or the worn land models kept on the disk are read back for land
 *  they were not made for.) */
struct FPlanetTerrainParams
{
	/** Shifts the whole noise field so two planets with the same style share no coastline. */
	FVector Seed = FVector::ZeroVector;
	double RadiusCm = 6.371e8;
	/** The relief, cm: the scale of the land's heights. The highest peaks of the ranges stand at about seven tenths
	 *  of it (an Earth's 10 km gives about 7 km), the plateaus and lowlands lower. */
	double ReliefCm = 3.8e6;
	/** Depth of the deepest ocean floor below sea level, cm. */
	double OceanDepthCm = 5.0e5;
	/** Fraction of the globe under water (0 = all land, 1 = all ocean). */
	float SeaLevel = 0.5f;
	/** Continent frequency (cycles across the sphere at the lowest octave). */
	float ContinentScale = 3.f;
	/** 0..1: how much of the land is ridged mountain ranges (coverage, not height; below 0.2 they fade out). */
	float Mountains = 0.6f;
	/** 0..1: how tall a range's core stands, as a share of what the relief allows. 1 puts a world's tallest ground
	 *  in its mountains; a moon's ranges stay low beside the craters its relief was tuned for. */
	float MountainHeight = 1.f;
	/** 0..1: river canyons cut into the plateaus (0 none). */
	float Canyons = 0.5f;
	/** Depth of the canyons, cm (floor below the surrounding plateau). */
	double CanyonDepthCm = 1.6e5;
	/** Width of the canyons, cm, from rim to rim. */
	double CanyonWidthCm = 1.8e6;
	/** 0..1: stepped rock strata on steep slopes (mesas, canyon walls). */
	float Strata = 0.6f;
	/** 0..1 impact craters; 1 is lunar. */
	float Craters = 0.f;
	/** Size scale of the crater fields (1 lunar; larger = smaller craters). */
	float CraterScale = 1.f;
	/** 0..1 smooth dark basins between cratered highlands. */
	float Maria = 0.f;
	/** Whether running water (or what runs there in its place) has cut its relief: where it rains, whose ranges stand in ridges,
	 *  spurs and gullies. Where none ever has, or not for ages, the highlands are blunt massifs under what has struck them, and
	 *  the craters are of every size, as deep for their width as they are found (ImpactsAt() in PlanetTerrain.cpp). */
	bool bRained = true;
	/** Not rained on: the smallest crater its air lets through, cm across (0 without air: down to the finest drawn); and
	 *  how deep its craters stand for their width beside rock's, 0..1 (ice creeps back). */
	double CraterMinCm = 0.0;
	float CraterDepth = 1.f;
	/** Not rained on: how much of its ground lava has made, 0..1: shields and cones, and plains of flows one lapped over
	 *  another. */
	float Volcanic = 0.f;
	/** 0..1: how far its low ground, and its rain with it, lie at its poles, as a Titan's do: seas there, more in the north than in the
	 *  south, and an equator high and dry. */
	float PolarSeas = 0.f;
	/** 0..1: how much of its dry low ground about its equator lies under dunes, long ridges of dark sand along the winds. */
	float Dunes = 0.f;
	/** 0..1: how rugged its hills are where its water has shaped them: 0 as on any world, their slopes long and smooth; up to 1 the more
	 *  cut up, by closer and steeper valleys between sharper ribs, and gullies down their sides from 600 m to some 75 m apart. */
	float Rugged = 0.f;
	/** 0..1: how thick rounded stones lie on its level ground, as a river's floods leave them (0: as on any world). */
	float Cobbles = 0.f;
	/** 0..1 lineae: long double-ridged cracks across an icy crust (Europa). */
	float Lineae = 0.f;
	/** 0..1: how strong its plumes are (IcePlumes.h), out of four great cracks about one of its poles, on young ground: 0 none, and
	 *  no cracks. */
	float Plumes = 0.f;
	/** |z| of the unit normal where the polar ice begins; 2 disables caps. */
	float IceCapStart = 0.82f;
	/** 0..1 moisture bias (deserts are dry, ocean worlds wet). */
	float Moisture = 0.5f;
	/** Height of the permanent snowline at the equator, cm (an Earth's is about 5 km). It falls with latitude, as
	 *  cos^1.5, to the sea at the poles (SnowlineCm()); the treeline follows it. 0 for a world with no snow. */
	double SnowlineCm = 5.0e5;
	/** Molten "ocean" worlds: the sea is lava. */
	bool bLava = false;
	/** Airless bodies get no erosion smoothing and no oceans. */
	bool bAirless = false;
	/** How the world's temperature is laid out (EClimateModel). Classic, the home worlds', reads none of the fields below. */
	EClimateModel Climate = EClimateModel::Classic;
	/** The climate's axis, planet-local and unit: on a locked world it points at the star. */
	FVector ClimateAxis = FVector::ZAxisVector;
	/** A spinning world's warmth over its strangeness-0 twin's, as a share of its solvent's liquid range
	 *  (SlonkTerrain::LapseNPerCm): it raises or lowers the snowline everywhere by WarmthN / LapseNPerCm. */
	float WarmthN = 0.f;
	/** A locked world's temperature at sea level, as a share of its solvent's liquid range above freezing: under the star
	 *  (DayN), on the terminator (TermN) and over the far side's cap (NightN, below 0). The night falls from TermN to NightN
	 *  over the first NightWidth of the far hemisphere (in the cosine of the angle from the star) and stays there. */
	float DayN = 0.f;
	float TermN = 0.f;
	float NightN = 0.f;
	float NightWidth = 0.35f;
	/** A strange world's own geology (SlonkGenome::ApplyGeology), and how much of its land it takes, 0..1. None on every
	 *  world near home, which leaves the field exactly as it was. */
	EGeology Geology = EGeology::None;
	float GeoStrength = 0.f;
	/** No ground at all: a smooth sphere of RadiusCm, every chunk built without the field, the scatter, the motes or the
	 *  refinement (a star's surface, AStarBody, whose relief its material raises). ReliefCm is then the most the
	 *  material moves a vertex, which the horizon and the chunks' bounds leave room for. */
	bool bBareSphere = false;
	/** What the world's crust is made of in the main (ECrust, LandModel.h): where its rocks lie. */
	uint8 Crust = 0;
	/** What its rain and rivers are of (ESolvent, WorldGenome.h): how they wear its land (LandModel.h's erosion). */
	uint8 Solvent = 0;
	/** How its air goes round, for its land model's rain (SlonkLand::MakeRain): its overturning cells from the equator to each
	 *  pole and which way it turns (SlonkWeather::Circulate's Cells and SpinSense: 3 and 1 on an Earth); a world held to its
	 *  star (Climate Locked) blows out from under it whatever these say. 0 cells and not locked, airless or dry: no winds
	 *  laid out, and the rain is the field's own, as it always was. */
	int32 WindCells = 0;
	float WindSense = 0.f;
	/** Whether its winds bring its land's rain at all (slonk.Land.Rain, with air and something to fall): a locked world's
	 *  winds are laid out from its star with no cells, so the switch is its own. */
	bool bRainWinds = false;
	/** The world's stored land model (LandModel.h), where it has one: its change, added to the structure, is what its
	 *  water, ice and time have done to the land. None (or one with no change) leaves the field as it was. */
	TSharedPtr<const FLandModel, ESPMode::ThreadSafe> Land;

	/** Whether the land is cut finer than the model's rivers: the land between them into small valleys, and the ranges into
	 *  gullies (where the model holds its water, or the world has no model): always, in the game. Off only for checks of
	 *  how the model's own rivers and lakes meet the land, which these would read as faults of theirs. */
	bool bSmallValleys = true;
	/** The world's land eroded finer than its model's cells (LandDetail.h), in tiles made as they are needed: where it has
	 *  them, the small valleys are theirs. None: the small valleys are the field's own warped ones. */
	TSharedPtr<FLandDetailTiles, ESPMode::ThreadSafe> Detail;
	bool operator==(const FPlanetTerrainParams& O) const
	{
		return Seed == O.Seed && RadiusCm == O.RadiusCm && ReliefCm == O.ReliefCm && OceanDepthCm == O.OceanDepthCm && SeaLevel == O.SeaLevel
			&& ContinentScale == O.ContinentScale && Mountains == O.Mountains && MountainHeight == O.MountainHeight && Canyons == O.Canyons && CanyonDepthCm == O.CanyonDepthCm
			&& CanyonWidthCm == O.CanyonWidthCm && Strata == O.Strata && Craters == O.Craters && CraterScale == O.CraterScale && Maria == O.Maria && Lineae == O.Lineae && Plumes == O.Plumes
			&& bRained == O.bRained && PolarSeas == O.PolarSeas && Dunes == O.Dunes && Rugged == O.Rugged && Cobbles == O.Cobbles && CraterMinCm == O.CraterMinCm && CraterDepth == O.CraterDepth && Volcanic == O.Volcanic
			&& IceCapStart == O.IceCapStart && Moisture == O.Moisture && SnowlineCm == O.SnowlineCm && bLava == O.bLava && bAirless == O.bAirless
			&& Climate == O.Climate && ClimateAxis == O.ClimateAxis && WarmthN == O.WarmthN && DayN == O.DayN && TermN == O.TermN && NightN == O.NightN && NightWidth == O.NightWidth
			&& Geology == O.Geology && GeoStrength == O.GeoStrength && bBareSphere == O.bBareSphere && Crust == O.Crust && Solvent == O.Solvent && WindCells == O.WindCells && WindSense == O.WindSense && bRainWinds == O.bRainWinds && Land == O.Land
			&& bSmallValleys == O.bSmallValleys && Detail == O.Detail;
	}
	bool operator!=(const FPlanetTerrainParams& O) const { return !(*this == O); }
};

/** One sample of the field at a direction. */
struct FPlanetTerrainSample
{
	/** Height above the sea-level sphere, cm (negative under the sea). */
	double HeightCm = 0.0;
	/** Height of the solid ground; equals HeightCm on land, the sea floor under water. */
	double GroundCm = 0.0;
	/** Height of the water surface where bWater: 0 for the sea, the river's own level in a canyon. */
	double WaterCm = 0.0;
	/** 0..1 river in the inner gorge (1 mid-stream). */
	float River = 0.f;
	/** 0..1 how mountainous the ground is here (drives rock vs soil). */
	float Rock = 0.f;
	/** 0..1 moisture (drives vegetation vs desert). */
	float Wet = 0.f;
	/** 0..1 canyon mask (1 on the canyon floor). */
	float Canyon = 0.f;
	/** 0..1 wall: a canyon's walls (peaking halfway down), and the flanks of a scarp and of its mesas and buttes. */
	float Wall = 0.f;
	/** 0..1: how far a delta's sediment buries the field's rock, walls and canyons there (the land model's plain, by how far
	 *  it raised the ground), the refinement's rock too. */
	float Laid = 0.f;
	/** How deep the canyon is cut here below the surrounding plateau, cm. */
	float CutCm = 0.f;
	/** 0..1 uplifted tableland (where canyons are cut). */
	float Table = 0.f;
	/** 0..1 ice. */
	float Ice = 0.f;
	/** 0..1 crater rim/floor term for the shading. */
	float Crater = 0.f;
	/** 0..1 inside a linea (the stained band between its ridges). */
	float Linea = 0.f;
	/** Rise over run of the coarse structure (0 flat, 1 is 45 degrees), set by the refinement stage: on the cliffs of a range's
	 *  crags and ledges theirs (Refine), as steep as they stand on the finest mesh whatever mesh asks. */
	float Slope = 0.f;
	/** Position in the stack of strata on a wall: layer index plus the fraction through it, over 8, by the canyon's
	 *  staircase on its walls and by height on a scarp's and its islands' flanks. 0 off the walls. */
	float Stratum = 0.f;
	/** 0..1 badlands: the soft beds bared below an escarpment, which the refinement cuts into gullies. */
	float Badland = 0.f;
	/** 0..1 the world's own geology here (FPlanetTerrainParams::Geology): 0 everywhere on a world without one. */
	float Geo = 0.f;
	/** On land by a lake or a river of the land model's: the level of the water beside it, cm, which the refinement's fine
	 *  detail thins out toward; 0 elsewhere (the sea's). */
	double ShoreCm = 0.0;
	/** 0..1: how much that water is beside it (FLandWater::ShoreW), easing to 0 out where ShoreCm is no longer had. */
	float ShoreW = 0.f;
	/** How far down the refinement's ledges may take the ground here, cm, by the rivers about it (FLandWater::LowerCm): 100 m,
	 *  further than they ever do, where none is near. */
	float LowerCm = 1.0e4f;
	/** 0..1: how far the land model holds the land here as its water left it: a river's floodplain (out as far as its
	 *  water is beside it, so a narrow one is not missed between the points that read it), a lake. */
	float Held = 0.f;
	/** 0..1: a salt crust (FLandWater::Salt): a closed basin's salt pan, flat at its level, or a salt lake's dry rim.
	 *  Nothing grows on it (its wetness is taken to nothing there). */
	float Salt = 0.f;
	/** What grows by the land model's water (SlonkScatter): 0..1, the band along a river's banks its woods stand in; and
	 *  0..1, where reeds stand: along a gently running river's edge, on the low ground by a fresh lake, over a delta's low
	 *  plain by the sea. 0 on a world without a land model, and in the water. */
	float Bank = 0.f;
	float Marsh = 0.f;
	/** By the land model's coasts: 0..1, how sheltered from the sea's waves the shore is (an estuary's funnel, a delta: no
	 *  beach there, SlonkScatter::BeachShare); and 0..1, how salt the water beside it is (an estuary's, the sea's along a
	 *  delta's front) or the ground (round a closed basin), which makes its reeds salt marsh, keeps the woods back but where
	 *  the mangroves stand in the tropics' marsh, and grows salt scrub. Both in an estuary's and a delta's water too
	 *  (a delta's salt in its wide channels alone). 0 without a model. */
	float Sheltered = 0.f;
	float Brackish = 0.f;
	/** The land model's nearest river channel, where one is near: how far across it, signed, in its half-widths, and its stem
	 *  (FLandWater::RiverS, RiverStem; 1e4 and 0 where none is). The chunks hand them to the material, which draws the river
	 *  from them between the points, so it is had as far off as it is seen, and its banks are not the mesh's steps. */
	float RiverS = 1.0e4f;
	uint16 RiverStem = 0;
	bool bWater = false;
	/** Whether the water here is a land model's river's alone (no sea, lake or the field's own canyon river under it): the
	 *  material draws it from RiverS rather than from the points' own water. */
	bool bModelRiver = false;
	/** Whether the water there is a lake's own; and whether it is a lake alone, and no river's floodplain, that holds the ground there
	 *  (Held), one with water in it: not a salt pan, whose crust is its floor. */
	bool bLakeWater = false, bLakeShore = false;
	/** 0..about 0.7: how much of the land here is a mountain range's (the range's mask by its ridges, as the structure drew
	 *  them; 0 off the ranges). */
	float Mountain = 0.f;
	/** How it lies in the land about it, where that is shaped by its water (LandShape.h): -1 high on a rib or a ridge, 1 low in a
	 *  hollow or a valley, 0 on a plain or an even hillside, and everywhere else. The woods go by it (SlonkScatter::ForestAt). */
	float Lie = 0.f;
	/** Normalized thickness of sheltered alpine ice on the resolved mesh. */
	float Glacier = 0.f;
	float IceFlow = 0.f; // Concentration of delivered snow under glacial ice.
	/** The range's slope across the ground there (cm over cm, uphill; planet-local), as its gullies are steered by: worked
	 *  out with it, where the ranges are worn (FMountainTune); zero elsewhere. */
	FVector3f MountainSlope = FVector3f::ZeroVector;
	// Local formation masks after refinement, sampled by ground scatter.
	float Shelf = 0.f, Scree = 0.f, Runoff = 0.f;
};

/** How the mountains are worn (SlonkTerrain::SampleStructure; the lab tries others): the ranges' ridges drawn no finer
 *  than Floor, and over them an erosion filter's gullies running down their slopes, and down the walls of the valleys the
 *  land model's rivers cut into them. Lengths are over the ranges' first ridges' wavelength (about 50 km on an Earth). */
struct FMountainTune
{
	/** Whether the ranges are worn so (else no gullies over them: their ridges no finer than Floor either way). */
	bool bFilter = true;
	/** The coarsest WideOctaves of the ranges' ridges spaced Widen times wider than the rest of the stack has them (the
	 *  finer left as they are, and the floor and the gullies, which go by the first ridges' wavelength, with them). Wider,
	 *  the basins those ridges ring span more of the land model's cells, so its rivers find their way between them rather
	 *  than cut through them. Found in the lab (Lab.Land.Worlds, eight worlds at 512 cells): 1.6 over three octaves took
	 *  the river cells whose way runs through land 200 m over them from 21% to 14% (through 1 km, 4.0% to 1.5%), lakes
	 *  10 m over their outflow's land and steps out of lakes to under half, and the land over 30 degrees from 4.2% to
	 *  2.7%; over the first octave alone, 21% to 19%; the whole stack so, 14% with that land at 1.3%. With 1024 cells,
	 *  12.6% to 6.3% (through 1 km, 0.43% to 0.06%). The game's, 1.6 over three octaves (1.0 or 0 octaves: the ridges as
	 *  the stack spaces them). */
	double Widen = 1.6;
	int32 WideOctaves = 3;
	double Floor = 0.24;
	/** The first gullies' wavelength, and their depth (over the world's relief, by how much of the land is a range there),
	 *  and how many octaves, each half the last's wavelength. Found in the lab (Lab.Land.Atlas) against the ranges'
	 *  slopes: deeper, and a fifth to a quarter of their ground stood steeper than 45 degrees; first gullies a twentieth of
	 *  the ridges' wavelength, and a region of them looked like corduroy at 150 km. */
	double First = 0.12;
	double Amp = 0.08;
	int32 Octaves = 6;
	/** How hard the land's slope steers the gullies, over the first gullies' own walls' slope; under what share of that
	 *  slope they fade (a summit, a valley's floor). */
	double Steer = 1.0;
	double Fade = 0.3;
	/** Each octave's depth over the last's: at a half, each laid as steep walls as the last, and the slopes under a kilometre
	 *  read as smooth beside the wrinkled ridges they replaced; at 0.65, a sixth of the ground up close stood over 45
	 *  degrees. */
	double Gain = 0.6;
	/** How steep the slope each octave runs down must be, over the octave's own walls' slope, before it is had in full:
	 *  where the coarser octaves' gullies bottom out or crest, that slope passes through nothing and its way turns at once,
	 *  and an octave run down it turned as fast, standing up in knife-edges. */
	double Settle = 0.5;
	/** How much of the coarser octaves' walls' slope the finer run down (with the range's): with all of it, the finer
	 *  branched off down the coarser ones' walls but turned as fast as that slope does where it passes through nothing,
	 *  in knife-edges up to 50 m in 10 m; with two fifths, they still branch, and the land turns hardly sharper than
	 *  without them (with half, the finer octaves at 0.6 stood up to 30 m in 10 m in places). */
	double Branch = 0.4;
	/** The walls of the valleys the land model's rivers cut into the ranges, which the gullies laid before the valleys
	 *  leave as the valleys' planes: gullies down them to the rivers, as deep as WallAmp of the wall's height there (the
	 *  less of its height over the valley's floor and how far under the land it cut), from WallFirst of the ridges'
	 *  wavelength (1 km on an Earth), WallOctaves of them (0, none). Found in the lab: from 1.5 km and a fifth as deep, a
	 *  wall 150 m high (some 430 m across) only rippled, its first gullies wider than itself; deeper than two fifths, the
	 *  spurs stood out over the land above the walls. */
	double WallAmp = 0.3;
	double WallFirst = 0.02;
	int32 WallOctaves = 4;
	/** How much of the way the snow lies by the gullies, the sun and its ragged edge is had (SampleStructure's SnowLieCm):
	 *  1 all of it, 0 the snow by height alone, as before it (the lab's msnow=, to compare). */
	double SnowLie = 1.0;
};

/** The small valleys' erosion filter's settings (the lab tries it; the game keeps it off). */
struct FGullyTune
{
	/** Whether the small valleys are the erosion filter's (the lab's, to try) rather than the warped valleys the game has. */
	bool bFilter = false;
	/** The first octave of gullies' depth, over the hills', and its wavelength, cm; how many octaves. */
	double Amp = 1.0 / 6.0;
	double First = 8.0e4;
	int32 Octaves = 4;
	/** How hard the hills' slope steers the first gullies, over the first gullies' own walls' slope. */
	double Steer = 1.0;
	/** How much the cell's way down leans them, over the hills' usual slope; and the hills' slope (over their usual)
	 *  under which the gullies fade, as on a hilltop or a hollow's floor. */
	double Bias = 0.5;
	double Fade = 0.5;
	/** The hills' depth (1: as before) and how much longer they run the way the water does than across it. */
	double Hills = 1.0;
	double Stretch = 2.0;
};

namespace SlonkTerrain
{
	/** The erosion filter's settings in force (FGullyTune). */
	SLONK_API extern FGullyTune GGullyTune;
	/** The mountains' settings in force (FMountainTune). */
	SLONK_API extern FMountainTune GMountainTune;
	/** The ledges of a range's steep ground (Refine): its rock in beds, the hard ones standing as small cliffs, what falls off
	 *  them heaped on the ledge at their feet. The land shaped by its water stands nowhere steeper than 40 degrees
	 *  (FLandShapeTune::SlopeMax), under where bare rock began, and without them a mountain close to was a smooth dune. */
	struct FLedgeTune
	{
		/** How much of them there is, 0 none. */
		double Amount = 1.0;
		/** How thick a bed is on the mean, cm: of the crags, on the steepest ribs alone; of the ledges; and of the finer set on both. */
		double CragCm = 4500.0;
		double BedCm = 1500.0;
		double FineCm = 260.0;
		/** How much of the way up a bed its cliff takes, and how much of its height the ledge under it does. */
		double Riser = 0.15;
		double Ledge = 0.2;
		/** How much of a bed's own shape stands out on the mean, over hard ones and soft (Refine): what puts the ground back. */
		double Stands = 0.57;
		/** Strength of fractured bedrock at walking distances. */
		double SurfaceRelief = 1.;
		/** Strength of regional benches, local shelves and associated erosion. */
		double Formations = 1.;
	};
	SLONK_API extern FLedgeTune GLedgeTune;
	/** While one stands, the samples on this thread read these ledges in place of GLedgeTune's (as FMountainTuneHere, for the
	 *  checks that compare the ground with them and without). */
	struct SLONK_API FLedgeTuneHere
	{
		explicit FLedgeTuneHere(const FLedgeTune& Tune);
		~FLedgeTuneHere();
		FLedgeTuneHere(const FLedgeTuneHere&) = delete;
		FLedgeTuneHere& operator=(const FLedgeTuneHere&) = delete;
	private:
		const FLedgeTune* Was;
		FLedgeTune Mine;
	};
	/** How far a chunk's skirt must hang where its border crosses such ground, cm, by a refined sample there: a mesh of one
	 *  level cuts across a cliff that the next one's follows, and the two stand metres apart there. */
	SLONK_API double LedgeReliefCm(const FPlanetTerrainParams& P, const FPlanetTerrainSample& S);
	/** While one stands, the samples on this thread read these mountains' settings in place of GMountainTune's: a check
	 *  comparing the land with them and without them, which must not change the land other threads draw meanwhile (the
	 *  labs' worlds, and their checks aside, run together). */
	struct SLONK_API FMountainTuneHere
	{
		explicit FMountainTuneHere(const FMountainTune& Tune);
		~FMountainTuneHere();
		FMountainTuneHere(const FMountainTuneHere&) = delete;
		FMountainTuneHere& operator=(const FMountainTuneHere&) = delete;
	private:
		const FMountainTune* Was;
		FMountainTune Mine;
	};

	/**
	 * The field has two stages, the way Outerra layers fractal detail over its elevation model. The structure is
	 * everything from continents down to RefineStartCm (ranges, canyons and their strata, craters, hills). The
	 * refinement synthesises what lies below that from the structure's local slope: fractured rock on cliffs,
	 * talus and boulders on the slopes beneath them, hummocky soil on the flats, down to the mesh cell. Both are
	 * deterministic functions of the direction, so nothing has to be stored for a place to look the same twice,
	 * and a measured elevation model could stand in for the structure later without touching the refinement.
	 */
	constexpr double RefineStartCm = 2.0e4;
	/** The distance the structure's slope is measured over for the refinement, whatever the detail level: the
	 *  chunks take it from a lattice this far apart, the point sample from two structure samples this far away. */
	constexpr double SlopeStepCm = 2.0e3;

	/**
	 * Height and biome at a unit direction (planet local frame), both stages. MinWavelengthCm bounds the finest
	 * octave that is evaluated: features smaller than a mesh cell only alias, so each LOD level passes its cell
	 * size and the coarser levels stay cheap. 0 evaluates everything down to the centimetre. The slope the
	 * refinement needs comes from two extra structure samples a metre away, so prefer SampleStructure plus Refine
	 * when sampling a grid.
	 */
	SLONK_API FPlanetTerrainSample Sample(const FPlanetTerrainParams& P, const FVector& Dir, double MinWavelengthCm = 0.0);
	/** The hillside a sample stands on, before the refinement: its height, cm, and its slope, cm over cm, the way it rises across the
	 *  ground (none under water, or where the sample is too coarse for the refinement). */
	struct FHillside { double HeightCm = 0.0; FVector Slope = FVector::ZeroVector; };
	/** The same sample, and the hillside it read on the way. */
	SLONK_API FPlanetTerrainSample Sample(const FPlanetTerrainParams& P, const FVector& Dir, double MinWavelengthCm, FHillside& OutHill);

	/** The structure stage alone: nothing finer than RefineStartCm. */
	SLONK_API FPlanetTerrainSample SampleStructure(const FPlanetTerrainParams& P, const FVector& Dir, double MinWavelengthCm = 0.0);
	/** SampleStructure's HeightCm alone, the same to the bit, the work on what lies over the ground (its water's level, what
	 *  grows, the snow, the rock) left out: for the many that read the height alone. */
	SLONK_API double SampleStructureHeightCm(const FPlanetTerrainParams& P, const FVector& Dir, double MinWavelengthCm = 0.0);
	/** SampleStructure's ground and its water alone, the same to the bit (its height, its bed and its water's level, how far it is
	 *  held and the level beside it, how much of it is a range's): what grows there, its snow and its rock left out. */
	SLONK_API FPlanetTerrainSample SampleStructureGround(const FPlanetTerrainParams& P, const FVector& Dir, double MinWavelengthCm = 0.0);
	/** Whether a structure sample stands in anything sharper than the structure's own detail (RefineStartCm): the water, a
	 *  model river's channel and banks (within six of its half-widths), where held ground gives way to a valley's side (the
	 *  floodplain's edge), the field's river, a salt crust, a delta's sediment, a
	 *  canyon's walls (a tableland's scarps, mesas and buttes among them), badlands, lineae, a strange world's geology. Not the
	 *  water's reach over a valley (the ground it holds, its shore's level, the woods' and reeds' bands) nor a canyon's floor
	 *  or a crater's bowl: regions, smooth where their edges are not. Between samples where none is (and whose shores' levels
	 *  and rivers agree), the structure is smooth enough to be laid between them (BuildChunk's lattice on the deep levels). */
	SLONK_API bool IsSharpSample(const FPlanetTerrainSample& S, bool bSand = false);
	/** A weighted sum of samples, field by field (the weights summing to 1): the heights as summed, the other fields kept within the
	 *  samples' own; how far across the nearest river summed where all have the same one on one side of it. Its flags and
	 *  indices the heaviest's. */
	SLONK_API FPlanetTerrainSample BlendSamples(const FPlanetTerrainSample* const* Samples, const double* Weights, int32 Num);

	/** The refinement stage: adds detail from RefineStartCm down to MinWavelengthCm to a structure sample, given the
	 *  structure's slope there as rise over run. Gradient is the uphill tangent in planet coordinates, scaled
	 *  by that slope, used to orient channels. Does nothing under water or when MinWavelengthCm is coarser. */
	SLONK_API void Refine(const FPlanetTerrainParams& P, const FVector& Dir, double SlopeRiseOverRun, double MinWavelengthCm, FPlanetTerrainSample& S, const FVector& Gradient = FVector::ZeroVector);

	/** What a height comes to for what stands or flies there, cm: the sea's level where the ground lies under it. A world without
	 *  air has no sea, and its ground may lie as far under 0 as its craters and canyons go. */
	inline double OverSeaCm(const FPlanetTerrainParams& P, double HeightCm) { return P.bAirless ? HeightCm : FMath::Max(HeightCm, 0.0); }
	/** How far under its radius a world's ground may lie, cm, and a good part more: 0 where a sea stands at it. What is solid of a world
	 *  whatever ground is drawn on it lies under this. */
	SLONK_API double DeepestCm(const FPlanetTerrainParams& P);
	/** What its horizon is lowered by, cm, so nothing that shows over it is left out: that, or its relief and half as much again. */
	SLONK_API double LowestCm(const FPlanetTerrainParams& P);
	/** How much of its rain falls at a place, 0..1 of where the most does: 1 everywhere, but on a world whose liquid gathers at its
	 *  poles, where little falls about the equator. */
	SLONK_API double RainShareAt(const FPlanetTerrainParams& P, const FVector& Dir);
	/** How far its bare rock shows the beds it was laid in, 0..1: water and wind lay them. None on a moon, faint ones on a world of
	 *  lava, and as ever where it rains. */
	SLONK_API double BedsOf(const FPlanetTerrainParams& P);
	/** Just the surface height (cm above the sea-level sphere; the sea itself is 0, a lake or a river its water's level) at
	 *  full detail. */
	SLONK_API double SurfaceHeightCm(const FPlanetTerrainParams& P, const FVector& Dir);
	/** How far a strange world's own geology can stand over or under the ground a coarser sample gives, cm, where its
	 *  mark is Geo (FPlanetTerrainSample::Geo): a crystal field's prisms on their columns, a spire with a needle on its
	 *  shoulder, a terrace's riser and rim; nothing for a pan or a plain of glass, on unmarked ground, or on a world
	 *  without a geology. What a chunk's skirt has to cover against a neighbour at another level, and what a flier has
	 *  to clear over the ground it reads. */
	SLONK_API double GeologyReliefCm(const FPlanetTerrainParams& P, float Geo);
	/** The field's own version: raised with any change to SampleStructure, Refine, TemperatureN or the snowline that moves a
	 *  world's land, so the worn land models kept on the disk (LandCache.cpp) for the field as it was are made again. */
	constexpr uint32 FieldVersion = 10;
	/** How much of a world's maria lies at a direction, 0..P.Maria: the dark lowland plains its structure sinks. */
	SLONK_API double MariaAt(const FPlanetTerrainParams& P, const FVector& Dir);
	/** How hard the bed a canyon's wall shows at a stratum is (FPlanetTerrainSample::Stratum), 0.35..1: a hard bed stands
	 *  as a bench and a cliff, a soft one (shale) wears to an even slope. */
	SLONK_API double StratumHardness(const FPlanetTerrainParams& P, float Stratum);

	/** The permanent snowline at a direction, cm above the sea: P.SnowlineCm at the equator falling as cos(latitude)^1.5
	 *  (an Earth's 5 km gives 3 km at 45 degrees, 1.8 km at 60, 1 km at 70), 0 at the poles. It is the freezing
	 *  isotherm: on a world with a climate of its own (P.Climate not Classic) it is where the air's temperature falls to
	 *  the solvent's freezing point, and below the sea (negative) where even the sea's surface freezes. */
	SLONK_API double SnowlineCm(const FPlanetTerrainParams& P, const FVector& Dir);
	/** The same with the equator's line given instead of P.SnowlineCm (a world with no snow read as if it had some), without
	 *  copying the params. */
	SLONK_API double SnowlineCm(const FPlanetTerrainParams& P, const FVector& Dir, double EquatorCm);

	/**
	 * How fast the air cools with height, as a share of the solvent's liquid range per cm: Earth's 6.5 K a kilometre
	 * over water's 100 K is 6.5e-7, as is Titan's 1.3 K a kilometre over methane's 21. Temperatures in the climate are
	 * kept in that share (TempN: 0 freezing, 1 boiling), so a world's habitats read the same whatever its seas are of;
	 * kelvin are only a readout (SlonkGenome::FreezeK, RangeK). At an Earth's 5 km equatorial snowline the sea there
	 * stands at 0.33 of the range, about 30 C.
	 */
	constexpr double LapseNPerCm = 6.5e-7;
	/** The temperature at sea level at a direction, as a share of the solvent's liquid range (0 freezing, 1 boiling). */
	SLONK_API double SeaTempN(const FPlanetTerrainParams& P, const FVector& Dir);
	/** The temperature of the ground at a direction and height (cm above the sea; the sea's surface below it), as a
	 *  share of the liquid range: the sea's, cooled by LapseNPerCm with the height. 0 at the snowline. */
	SLONK_API double TemperatureN(const FPlanetTerrainParams& P, const FVector& Dir, double HeightCm);
	/** How far a direction lies toward the climate's cold, 0..1, for the searches that look for temperate ground: the
	 *  latitude (|z| of the unit direction) on a spinning world, the distance from the terminator (|cos| of the angle
	 *  from the star) on a locked one. */
	SLONK_API double ClimateColdness(const FPlanetTerrainParams& P, const FVector& Dir);

	/** How far round a snowline LineCm high its snow thins out: patchy cover from this far below it, deep from twice
	 *  this above it. A few hundred metres at an Earth's equator, never under 20 m. */
	SLONK_API double SnowBandCm(double LineCm);

	/** A world's relief (FPlanetTerrainParams::ReliefCm), cm, from the fraction of the radius it would be on an Earth-size world.
	 *  Weaker gravity holds up taller mountains, so smaller worlds get more relief for their size: it goes as the
	 *  square root of the radius from the Earth-size figure (Earth 0.16% keeps 10 km; a world a tenth the size gets
	 *  3 km, not 1; at Mars's size and 0.6%, 28 km, near Mars's own 29). */
	SLONK_API double ReliefForRadius(double FractionAtEarthSize, double RadiusCm);

	/** A length of the landscape given at an Earth's size (a canyon's depth or width), on a world of this radius: by
	 *  the same square root as the relief (ReliefForRadius), so a world's canyons keep their proportion to its
	 *  mountains and plateaus (the Grand Canyon's 1.6 km on an Earth is 506 m on a world a tenth the size, not 150). */
	SLONK_API double ScaleWithWorld(double AtEarthSizeCm, double RadiusCm);

	/** Gradient noise in doubles on an integer lattice: stable at any frequency the sphere can carry. */
	SLONK_API double Noise3(const FVector& P);
	SLONK_API double Fbm(const FVector& P, int32 Octaves, double Lacunarity = 2.0, double Gain = 0.5);

	/** The cube-sphere the terrain's quadtree lies on: the unit direction at (U, V) in -1..1 on a face, tangent-warped
	 *  so equal steps are near-equal angles (chunks are the same size at a face's middle and its corners). */
	SLONK_API FVector CubeDir(int32 Face, double U, double V);
	/** The inverse of CubeDir: which face a direction falls on and its (U, V) there; false if the round trip fails. */
	SLONK_API bool FaceUV(const FVector& Dir, int32& OutFace, double& OutU, double& OutV);
	/**
	 * What a small step on a face's grid is across the ground, at a place on it by its tangents S and T there (CubeDir's: tan of an
	 * eighth of a turn times U, and V), in steps at the face's middle. The grid is even in angle, not on the ground: by the middle of
	 * an edge a step along it is 0.71 of one across it, at a corner both are 0.94 and lie 60 degrees apart, so of two squares' corners
	 * as far apart in steps, one is 0.67 as far as at the middle and the other 1.15. A distance or a slope counted in steps is another
	 * on either side of an edge, and in one part of a face and another: ask it here. (With D = (1, S, T) / L: a step is (1 + S^2) B /
	 * L^2 along U and (1 + T^2) A / L^2 along V, A^2 = 1 + S^2, B^2 = 1 + T^2, the cosine between them -S T / (A B).)
	 */
	struct FFaceStep
	{
		double S, T, A2, B2, L2;
		FFaceStep(double InS, double InT) : S(InS), T(InT), A2(1.0 + InS * InS), B2(1.0 + InT * InT), L2(A2 + InT * InT) {}
		/** How far so many steps along U and along V are. */
		double Length(double Du, double Dv) const { return FMath::Sqrt(FMath::Max(A2 * B2 * (A2 * Du * Du + B2 * Dv * Dv - 2.0 * S * T * Du * Dv), 0.0)) / L2; }
		/** The furthest, in steps along U (or V), that anything within a distance lies. */
		double ReachU(double Far) const { return Far * FMath::Sqrt(L2 / A2); }
		double ReachV(double Far) const { return Far * FMath::Sqrt(L2 / B2); }
		/** The slope of what rises by Hu a step along U and Hv along V: its two parts, square to one another. */
		void Slope(double Hu, double Hv, double& OutX, double& OutY) const
		{
			const double B = FMath::Sqrt(B2);
			OutX = Hu * L2 / (A2 * B);
			OutY = (Hv + Hu * S * T / A2) * FMath::Sqrt(L2) / B;
		}
	};
}
