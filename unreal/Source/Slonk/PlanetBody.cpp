#include "PlanetBody.h"
#include "Fog.h"
#include "Misc/PackageName.h"
#include "Components/PostProcessComponent.h"
#include "PlanetTerrainComponent.h"
#include "PlanetFaunaComponent.h"
#include "PlumesComponent.h"
#include "PrecipComponent.h"
#include "SpringsComponent.h"
#include "FogComponent.h"
#include "LightningComponent.h"
#include "FaunaProfile.h"
#include "StarshipMovementComponent.h"
#include "GameClock.h"
#include "PlanetWeather.h"
#include "Aurora.h"
#include "LandModel.h"
#include "LandDetail.h"
#include "StarSystem.h"
#include "StarBody.h"
#include "PlanetCities.h"
#include "BuildingMeshes.h"
#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "SlonkTiming.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "PlanetInstancesComponent.h"
#include "Engine/Texture2D.h"
#include "RockMeshes.h"
#include "TerrainScatter.h"
#include "TownInstancesComponent.h"
#include "SlonkPerf.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "GameFramework/PlayerController.h"
#include "GeometryScript/MeshNormalsFunctions.h"
#include "GeometryScript/MeshPrimitiveFunctions.h"
#include "UDynamicMesh.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/Material.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInterface.h"
#include "SlonkMaterials.h"
#include "UObject/ConstructorHelpers.h"
#include "HAL/IConsoleManager.h"

// Holding a world's spin near its surface (APlanetBody::bSpinHeld): off by default since the rocks and plants turn with
// it on the GPU (UPlanetInstancesComponent), at a few milliseconds a frame for everything on it; 1 holds it still there.
static TAutoConsoleVariable<int32> CVarHoldSpin(TEXT("slonk.Planet.HoldSpin"), 0,
	TEXT("Hold a world's spin while the player is near its surface, so nothing on it moves each frame (1), or let it turn (0, the default)"));
// The height under which it holds: the clock's own hold in an atmosphere (AStarshipPawn::TickClock) is 200 km.
static TAutoConsoleVariable<float> CVarHoldSpinAltitudeKm(TEXT("slonk.Planet.HoldSpinAltitudeKm"), 200.f,
	TEXT("A world holds its spin while the camera or the player's pawn is this many km or less above its sea level"));
// The weather laid out by each world's circulation (SlonkWeather::Circulate): 0 makes the maps of the noise alone and
// leaves a giant the band count it rolled, as before the circulation was worked out, to compare. Read when a world's
// look is resolved and its map made: set it before spawning or coming within 40 radii.
static TAutoConsoleVariable<int32> CVarWeatherCirculation(TEXT("slonk.Weather.Circulation"), 1,
	TEXT("Lay each world's clouds out by its circulation, from its spin, size and air (1, the default), or by the noise alone (0)"));
// The auroras (Aurora.h): drawn on the worlds that have them, as bright as this share of a sunlit cloud top's radiance
// is for a vertical look through the whole layer at the Earth's quiet level (more at the limb, and in a substorm).
static TAutoConsoleVariable<int32> CVarAuroras(TEXT("slonk.Aurora.On"), 1,
	TEXT("Draw the auroral ovals of the worlds that have them (1, the default) or not (0)"));
// A city's lights are a few to a pixel from the ground's height and one pixel in many from orbit, where the eye, with nothing
// else there to look at, opens to them: their glow on the ground strengthens as the camera climbs from 30 km, as the 0.55 power of the height.
static TAutoConsoleVariable<float> CVarOrbitLights(TEXT("slonk.Planet.OrbitLights"), 16.f,
	TEXT("How many times as bright as from under 30 km the night side's city lights may grow as the camera climbs (16, from 4600 km up; 1 for no change)"));
// Each world's land worn by its water and ice (LandModel.h, LandErosion.cpp): made once, on a pool thread, when the player
// comes within 60 radii of a world with ground that anything wears, and kept on the disk (LandCache.cpp, about 5 MB a
// world) to be read back on every visit after, before its first chunks are built where it can be. Its chunks and towns
// are built again over it when it is done and the view is off the ground, and it is let go of past 120 radii.
static TAutoConsoleVariable<int32> CVarLandErosion(TEXT("slonk.Land.Erosion"), 1,
	TEXT("Wear each world's land with its water and ice when the player comes near it (1, the default), or leave the land as the field alone makes it (0)"));
// The crags and ledges of a range's steep ground (for comparing: read as a world's terrain is set up, so set it before the world
// is there; set over one that is, its next chunks have them and the ones beside them not).
static TAutoConsoleVariable<float> CVarTerrainLedges(TEXT("slonk.Terrain.Ledges"), 1.f,
	TEXT("How much a range's steep ground stands in ledges and small cliffs close to (SlonkTerrain::FLedgeTune), 0 none. Set it before arriving"));
// Whether the land between the main valleys is shaped by its water (LandShape.h), or as it was: the ranges' ridges and
// gullies and the plains' small valleys (for comparing; a world's terrain is made again where it changes).
static TAutoConsoleVariable<int32> CVarLandShaped(TEXT("slonk.Land.Shaped"), 1,
	TEXT("The land between a world's main valleys shaped by its water (1, the default), or its ranges' ridges and gullies and its small valleys as before (0)"));
static TAutoConsoleVariable<int32> CVarLandDetail(TEXT("slonk.Land.Detail"), 1,
	TEXT("Cut the land between a worn world's rivers by the water finer than its model's cells, in tiles of 24 km made as the ground near the view needs them (1, the default), or with the field's own small valleys (0)"));
static TAutoConsoleVariable<int32> CVarLandLiquids(TEXT("slonk.Land.Liquids"), 1,
	TEXT("Colour each lake and river by what its water carries: mud, rock flour, peat, lime, salt, sulphur, algae (1, the default), or all of a world's alike (0)"));
static TAutoConsoleVariable<int32> CVarLandRain(TEXT("slonk.Land.Rain"), 1,
	TEXT("Bring each world's land its rain by its winds (1, the default: windward coasts and slopes and the rising air's bands wetter, the lee of ranges, the subtropics and the far inland drier), or leave its rain the field's own (0). Read when a world's model is made"));
static TAutoConsoleVariable<int32> CVarLandCells(TEXT("slonk.Land.Cells"), SlonkLand::GameCells,
	TEXT("Cells on each edge of a face of a world's land model, 64 to 1024 (1024, the default: about 10 km on an Earth, about 120 MB in memory and 20 MB on the disk, worn in about 50 s; 512: about 20 km, 35 MB and 7 MB, worn about three times as fast). Read when a world's model is made"));
static TAutoConsoleVariable<int32> CVarLandSync(TEXT("slonk.Land.Sync"), 0,
	TEXT("Make a world's land model on the game thread, the frame it is asked for (1: for captures, whose fixed clock outruns a pool thread), or off it (0, the default)"));
static TAutoConsoleVariable<int32> CVarLandCacheMB(TEXT("slonk.Land.CacheMB"), 512,
	TEXT("How much of the worlds' worn land to keep on the disk, MB (Saved/LandCache, about 20 MB a world at 1024 cells, so about 25 worlds, 7 MB at 512; the longest unvisited let go of past it), or none (0: every model made again on each visit)"));
static TAutoConsoleVariable<float> CVarAuroraGain(TEXT("slonk.Aurora.Gain"), 0.12f,
	TEXT("How bright the auroras glow, as a share of a sunlit cloud top's radiance (a look straight down through an Earth's quiet arc gives about a fifth of it, the limb more)"));
// A giant's own face (M_GiantFace, Giant.ush) in place of the painted deck, and its look's settings for comparing.
static TAutoConsoleVariable<int32> CVarGiantFace(TEXT("slonk.Giant.Face"), 1,
	TEXT("Draw a gas or ice giant's deck with its own face (1, the default: its zones, belts, jets' turbulence and storms, from the weather map with detail of its own) or the painted deck it had before (0)"));
static TAutoConsoleVariable<float> CVarGiantStretch(TEXT("slonk.Giant.Stretch"), 4.f,
	TEXT("How long a giant's turbulence is drawn out along its parallels by the jets (the face's polar axis drawn that many times finer)"));
static TAutoConsoleVariable<float> CVarGiantWarp(TEXT("slonk.Giant.Warp"), 2.5f,
	TEXT("How hard a giant's turbulence is warped into eddies"));
static TAutoConsoleVariable<float> CVarGiantContrast(TEXT("slonk.Giant.Contrast"), 1.f,
	TEXT("How dark a giant's belts are drawn beside its zones (1 as its palette has them)"));
static TAutoConsoleVariable<float> CVarGiantFilaments(TEXT("slonk.Giant.Filaments"), 1.f,
	TEXT("How much of a giant's filaments along its jets show (0 none)"));
static TAutoConsoleVariable<float> CVarGiantRelief(TEXT("slonk.Giant.Relief"), 40.f,
	TEXT("How deep a giant's decks are drawn, km from the deck's datum to its highest tops (the belts' cloud lowest, the zones' higher, the storms' towers highest): their slopes lit by the sun, their shadows where it is low (0 flat)"));
static TAutoConsoleVariable<int32> CVarGiantDebug(TEXT("slonk.Giant.Debug"), 0,
	TEXT("A debug view of a giant's face in place of its colours: 1 its decks' height, 2 the shadow (red) over the height, 3 the normal's tilt; 0 none"));
static TAutoConsoleVariable<float> CVarGiantAlbedo(TEXT("slonk.Giant.Albedo"), 0.3f,
	TEXT("How much of the light a giant's face gives back, at its brightest (the exposure the game is filmed at leaves a real giant's half in the tone curve's shoulder)"));
static TAutoConsoleVariable<int32> CVarGiantDecks(TEXT("slonk.Giant.Decks"), 1,
	TEXT("Draw a giant's decks inside with our own density on the volumetric cloud layer (1, the default: three decks by depth laid out as the face is, its storms' towers and lightning among them) or the engine's cloud material (0)"));
static TAutoConsoleVariable<float> CVarGiantDeckDensity(TEXT("slonk.Giant.DeckDensity"), 1.f,
	TEXT("How thick a giant's decks are inside, times their extinction (1: about three kilometres' sight in the top deck, some five optical depths through it, as a Jupiter's ammonia deck has)"));
static TAutoConsoleVariable<float> CVarGiantDeckAlbedo(TEXT("slonk.Giant.DeckAlbedo"), 0.3f,
	TEXT("How much of the light a giant's decks scatter, times the face's colours (the face's own albedo, slonk.Giant.Albedo, is what they give back seen from above)"));
static TAutoConsoleVariable<float> CVarGiantDeckLight(TEXT("slonk.Giant.DeckLight"), 1.f,
	TEXT("How bright a giant's lightning glows inside its decks, times the face's"));
static TAutoConsoleVariable<float> CVarGiantDeckColour(TEXT("slonk.Giant.DeckColour"), 1.f,
	TEXT("How much of the face's colour a giant's decks keep (1 all of it; 0 grey): scattered over and over through a deck, a tint deepens"));
static TAutoConsoleVariable<float> CVarGiantDeckPuffs(TEXT("slonk.Giant.DeckPuffs"), 1.f,
	TEXT("How strongly the cloud volume's puffs eat into a giant's decks (0 smooth)"));
static TAutoConsoleVariable<float> CVarGiantDeckAnvils(TEXT("slonk.Giant.DeckAnvils"), 1.f,
	TEXT("How wide a giant's thunderstorms spread their anvils over their tops (0 plain towers)"));
static TAutoConsoleVariable<float> CVarGiantDeckCells(TEXT("slonk.Giant.DeckCells"), 1.f,
	TEXT("How strongly a giant's decks heap into convection cells (0 none)"));
static TAutoConsoleVariable<float> CVarGiantDeckShear(TEXT("slonk.Giant.DeckShear"), 1.f,
	TEXT("How far a giant's decks' puffs are drawn out along the jets (1 as tuned)"));
static TAutoConsoleVariable<int32> CVarGiantDeckTrace(TEXT("slonk.Giant.DeckTrace"), 1,
	TEXT("March a view ray over a giant's decks out to where they thin out to the face (1, the default) or 400 km inside the layer wherever the camera is (0, as before: the decks ended along a line some 500 km off from 120 km up)"));
static TAutoConsoleVariable<int32> CVarGiantDeckMapEvery(TEXT("slonk.Giant.DeckMapEvery"), 2,
	TEXT("Draw a giant's deck map round the camera every this many frames (1 each frame; the detail drifts slowly, and the decks read it in the frame it was drawn in)"));
static TAutoConsoleVariable<int32> CVarGiantDeckMap(TEXT("slonk.Giant.DeckMap"), 1024,
	TEXT("The deck map's size, texels a side: the face's detail round the camera that a giant's decks are drawn from"));
// A world's clouds in depth with our own density (WorldClouds.ush), laid out as its cloud shell lays them out.
static TAutoConsoleVariable<int32> CVarCloudsOurs(TEXT("slonk.Clouds.Ours"), 1,
	TEXT("Draw a world's clouds in depth with our own density on the volumetric cloud layer, laid out as its cloud shell lays them out (1, the default: heaps, decks, storms' towers and cirrus by the weather map's type, taking over from the shell high up) or the engine's cloud material (0)"));
static TAutoConsoleVariable<float> CVarCloudsDensity(TEXT("slonk.Clouds.Density"), 1.f,
	TEXT("How thick a world's clouds are in depth, times their extinction (1: some four optical depths a kilometre through a heap or a deck)"));
// Inside a deck world's deck the cloud renderer's 57 samples a ray (96 times the game's 0.6) were spread over 300 km
// going up, steps of km each many optical depths deep, and down to the base in a whole number that changed every 260 m
// of the ray's length: a band of sky some ten times too bright where the view turned upward, and rings of 1% about the
// nadir (APlanetBody::DeckSightKm, ASlonkGameMode's use of it).
// The clouds' shadows on the ground from high up (APlanetBody::GetCloudShadowLF, ASlonkGameMode): the renderer's cloud
// shadow map fades out between 50 and 250 km up, where its 400 km and some 0.8 km a texel no longer cover what is seen.
static TAutoConsoleVariable<int32> CVarCloudsGroundShadow(TEXT("slonk.Clouds.GroundShadow"), 1,
	TEXT("From high over a world's clouds in depth, their shadows on the ground by the sun's light function, as the cloud shadow map fades out (1), or none there (0)"));
static TAutoConsoleVariable<float> CVarCloudsGroundShadowFloor(TEXT("slonk.Clouds.GroundShadowFloor"), 0.3f,
	TEXT("The least of the sun's light the clouds' shadows from high up leave on the ground: the clear sky's share of a place's light and the sunlit clouds' about it, which the sky light, faded out from orbit, no longer gives"));
static TAutoConsoleVariable<int32> CVarCloudsGroundShadowSamples(TEXT("slonk.Clouds.GroundShadowSamples"), 4,
	TEXT("How many samples of the clouds in depth the sun's light function takes along each lit point's ray toward the sun (1 to 8)"));
static TAutoConsoleVariable<float> CVarCloudsAmong(TEXT("slonk.Clouds.Among"), 0.5f,
	TEXT("How far a view ray is marched through a world's clouds from in among them, in shares of the way to the horizon of the layer's bottom as let down (80 km at an Earth's cloud base at 0.5; 300 km from under and over them); 0 for 300 km from there too, and the layer's own bottom"));
static TAutoConsoleVariable<int32> CVarCloudsDeckSight(TEXT("slonk.Clouds.DeckSight"), 1,
	TEXT("Inside a deck world's deck, trace the clouds only as far as can be seen through it and give every ray the renderer's whole count of samples (1), or as everywhere else (0)"));
static TAutoConsoleVariable<float> CVarCloudsDeckSightDepth(TEXT("slonk.Clouds.DeckSightDepth"), 8.f,
	TEXT("How many optical depths of deck a ray is traced through inside it before nothing beyond shows (8: a third of a thousandth of what lies past)"));
static TAutoConsoleVariable<float> CVarCloudsAlbedo(TEXT("slonk.Clouds.Albedo"), 0.7f,
	TEXT("How much of the light a world's clouds scatter in depth, times the style's cloud colour (the shell's)"));
static TAutoConsoleVariable<float> CVarCloudsColour(TEXT("slonk.Clouds.Colour"), 1.f,
	TEXT("How much of the style's cloud colour a world's clouds keep in depth (1 all of it; 0 grey)"));
static TAutoConsoleVariable<float> CVarCloudsPuffs(TEXT("slonk.Clouds.Puffs"), 1.f,
	TEXT("How strongly the cloud volume's puffs eat into a world's clouds (0 smooth)"));
static TAutoConsoleVariable<float> CVarCloudsStorms(TEXT("slonk.Clouds.Storms"), 1.f,
	TEXT("How strongly a world's thunderstorms tower to the layer's top with their anvils (0 none: the weather map's heaps and decks only)"));
static TAutoConsoleVariable<float> CVarCloudsCirrus(TEXT("slonk.Clouds.Cirrus"), 1.f,
	TEXT("How much cirrus a world's clouds carry high over all, where the shell draws it (0 none)"));
static TAutoConsoleVariable<float> CVarCloudsNear(TEXT("slonk.Clouds.Near"), 1.f,
	TEXT("How strongly a finer erosion sharpens a world's clouds close to the camera (0 none)"));
static TAutoConsoleVariable<int32> CVarCloudsFlashPP(TEXT("slonk.Clouds.FlashPP"), 1,
	TEXT("Draw the storms' lightning in a world's clouds in depth and a giant's decks after the cloud renderer has rebuilt them (M_PP_CloudFlash: WorldClouds.ush's SlonkWorldFlashPP; M_PP_GiantFlash: GiantDecks.ush's SlonkGiantFlashPP), smooth at every pixel and every frame, at the shell's radiance (a giant's as its decks gather their own light), the layer's own flashes dark: the renderer traces a quarter of the pixels and rebuilds the rest from the frames before, and a flash showed its tracing pattern as a grid. 0 the layer's own, as before"));
static TAutoConsoleVariable<float> CVarCloudsLight(TEXT("slonk.Clouds.Light"), 1.f,
	TEXT("How bright the storms' lightning glows in a world's clouds in depth, times the shell's flashes"));
static TAutoConsoleVariable<float> CVarCloudsPhaseG(TEXT("slonk.Clouds.PhaseG"), 0.7f,
	TEXT("A world's clouds in depth: their phase function's forward lobe (Henyey-Greenstein g)"));
static TAutoConsoleVariable<float> CVarCloudsPhaseG2(TEXT("slonk.Clouds.PhaseG2"), -0.25f,
	TEXT("A world's clouds in depth: their phase function's back lobe (g)"));
static TAutoConsoleVariable<float> CVarCloudsPhaseBlend(TEXT("slonk.Clouds.PhaseBlend"), 0.3f,
	TEXT("A world's clouds in depth: how much of the back lobe their phase function has (0..1)"));
static TAutoConsoleVariable<float> CVarCloudsMSContribution(TEXT("slonk.Clouds.MSContribution"), 0.85f,
	TEXT("A world's clouds in depth: each octave of the multiple scattering's share of the one before (0..1)"));
static TAutoConsoleVariable<float> CVarCloudsMSOcclusion(TEXT("slonk.Clouds.MSOcclusion"), 0.25f,
	TEXT("A world's clouds in depth: how much less each octave of the multiple scattering is shadowed (0..1)"));
static TAutoConsoleVariable<float> CVarCloudsMSEccentricity(TEXT("slonk.Clouds.MSEccentricity"), 0.6f,
	TEXT("A world's clouds in depth: how much less forward each octave of the multiple scattering scatters (0..1)"));
static TAutoConsoleVariable<float> CVarCloudsNoiseKm(TEXT("slonk.Clouds.NoiseKm"), 20.f,
	TEXT("The cloud volume's tile over a world's clouds in depth, km (its puffs a few km across at 20)"));
static TAutoConsoleVariable<int32> CVarCloudsOrganise(TEXT("slonk.Clouds.Organise"), 1,
	TEXT("A world's clouds in depth organised by regime (CloudOrg.ush): closed cells over cool seas, open cells in cold air over warmer seas, streets in the wind off cold coasts and over sunlit land (0 off)"));
static TAutoConsoleVariable<float> CVarCloudsOrgTopKm(TEXT("slonk.Clouds.OrgTopKm"), 2500.f,
	TEXT("The clouds' organisation from this high down, km (coming in over its last 40%)"));
static TAutoConsoleVariable<float> CVarCloudsOrgCellKm(TEXT("slonk.Clouds.OrgCellKm"), 0.f,
	TEXT("A marine deck's closed cells' lattice, km, the cells some 0.74 of it across (0: 16 times the style's cloud base and 0.3 km, 20 to 60: on an Earth cells some 21 to 33 km across, some 27 times its marine boundary layer's depth (the lattice some 37), near the 30 to 40 satellites find)"));
static TAutoConsoleVariable<float> CVarCloudsOrgOpenKm(TEXT("slonk.Clouds.OrgOpenKm"), 0.f,
	TEXT("Open cells' lattice, km (0: 1.7 times the closed cells', a cold outbreak's layer deeper)"));
static TAutoConsoleVariable<float> CVarCloudsOrgStreetKm(TEXT("slonk.Clouds.OrgStreetKm"), 0.f,
	TEXT("How far apart cloud streets lie, km (0: 2.5 times the style's cloud base and 0.3 km, 3 to 10: some 6 on an Earth)"));
static TAutoConsoleVariable<int32> CVarCloudsTerminator(TEXT("slonk.Clouds.Terminator"), 1,
	TEXT("Colour a world's clouds toward its terminator by the air and haze over their tops at the sun's slant (Terminator.ush: the gas reddening hard, the haze more gently, an Earth's ozone; the tops lit past the ground's terminator till the ground or a deck's body shades them), the shell and the clouds in depth alike; 0 the old fixed sunset tint"));
static TAutoConsoleVariable<float> CVarCloudsTermHaze(TEXT("slonk.Clouds.TermHaze"), 1.f,
	TEXT("How much of its kind's haze over its cloud tops a world's terminator is coloured through (1 its own: an Earth's thin upper haze, a Venus's droplets over its deck, a Mars's dust, a hazy moon's tholin)"));
static TAutoConsoleVariable<float> CVarCloudsDeckFace(TEXT("slonk.Clouds.DeckFace"), 1.f,
	TEXT("How strongly a deck world's deck shows its face from orbit (DeckFace.ush): Venus's ultraviolet markings in the deck's own colours (the low latitudes darker, the mid-latitudes and the collar's ring brighter, the dark sideways Y riding the deck, lace under the sun, streaks spiralling poleward; a Venus in cells banded; a hazy moon's summer hemisphere brighter and a hood over its winter pole). 0 the truthful visible-light deck, near featureless"));
static TAutoConsoleVariable<float> CVarDeckAirTau(TEXT("slonk.Deck.AirTau"), 0.1f,
	TEXT("How thick a deck world's deep air under its deck is drawn, as a share of a Venus's (some 15 optical depths at 550 nm from its ground up, 8 in red and 33 in blue, as its 92 bars of carbon dioxide scatter; a hazy moon's 2): lit by the deck's diffuse light, it glows under the deck. At 0.1 the ground shows as a darker limb from under the deck and comes out of the haze some 10 km up; at 1, Venus's own, it is hidden till the last km or so; 0 none, the ground seen to the horizon"));
static TAutoConsoleVariable<float> CVarCloudsDeckLayers(TEXT("slonk.Clouds.DeckLayers"), 1.f,
	TEXT("How far a deck world's clouds in depth (a Venus's) are its deck in layers (WorldClouds.ush's SlonkDeckLayers: its lower cloud the densest, its middle and upper thinner, a haze over it, its top sinking toward the poles of a one-cell Venus and its column deeper in a polar collar, a hazy moon's level) in place of the heaps and the deck an Earth's have (0)"));
static TAutoConsoleVariable<float> CVarCloudsOrgThin(TEXT("slonk.Clouds.OrgThin"), 0.6f,
	TEXT("A closed cell's deck's height, of a deck's elsewhere (as much denser: as opaque)"));
static TAutoConsoleVariable<float> CVarCloudsOrgRim(TEXT("slonk.Clouds.OrgRim"), 0.9f,
	TEXT("How much a closed cell's rims are thinned, their extinction with them (its middle thickened to keep the mean)"));
static TAutoConsoleVariable<float> CVarCloudsOrgRimWidth(TEXT("slonk.Clouds.OrgRimWidth"), 0.25f,
	TEXT("How wide a closed cell's rims are, as the rank they reach to (the rank some 5 times the distance from the rim in the cells' lattice: 0.25 some a 20th of it either side)"));
static TAutoConsoleVariable<int32> CVarCloudsOrgDebug(TEXT("slonk.Clouds.OrgDebug"), 0,
	TEXT("The clouds' organisation's debug views: 1 closed cells' share red and the pattern's hold green, 2 the pattern's rank, 3 the map holds the raw column puff (for slonk.Clouds.OrgDump), 4 the ground as it reads it (land, warmth, cool sea), 5 6 7 closed cells, open cells or streets everywhere; 8 to 16 have the map hold, for slonk.Clouds.OrgDump, where there is cloud any regime could organise (a cover from 0.1): 8 the closed cells' deck type (anything short of heaps), cover, cool sea's deck or quiet cool sheet; 9 the calm, the sea, the cool water; 10 the regimes' weights (closed, open, streets); 11 the same before the view's fades; 12 the heap, the latitude, the cold air; 13 the wind, the cold air fresh over the sea, the heat over land; 14 the cover, the type, the wind's speed; 15 the field (a third), the cirrus, the storm; 16 the wind from the pole, the land upwind, the water warmer than upwind; 17 closed cells everywhere, the layer showing their share red, the rim green and the pattern's rank blue; 18 the map holds the detail map as read (with slonk.Clouds.DetailDebug: the shell's detail as it is, for OrgDump)"));
static TAutoConsoleVariable<int32> CVarCloudsCover(TEXT("slonk.Clouds.Cover"), 1,
	TEXT("A world's clouds as one cover cascade (CloudCover.ush): the shell and the clouds in depth agree on each place's cover, a gap the weather leaves clear in both, the small clouds the shell cannot draw shown on it as their share (0 the shell's own field, as before; never on a giant)"));
static TAutoConsoleVariable<float> CVarCloudsCoverBias(TEXT("slonk.Clouds.CoverBias"), -1.f,
	TEXT("The cover's cascade: the bias the shell's field is read about (under 0: set for each world so it keeps the shell's own mean cover)"));
static TAutoConsoleVariable<float> CVarCloudsCoverKappa(TEXT("slonk.Clouds.CoverKappa"), 1.f,
	TEXT("The cover's cascade: how much higher and thicker a deck stands the further its field is past filling its columns (1: as before)"));
static TAutoConsoleVariable<float> CVarCloudsCoverFill(TEXT("slonk.Clouds.CoverFill"), 1.f,
	TEXT("The cover's cascade: the shell's small clouds (those it cannot draw) shown at their share to the power 1 over this (1: their share, under 1 fainter)"));
static TAutoConsoleVariable<float> CVarCloudsCoverHeapSpread(TEXT("slonk.Clouds.CoverHeapSpread"), 0.12f,
	TEXT("The cover's cascade: heaped cloud's columns' spread, in the shell's field's units (larger: more of its cover partial, in small clouds; the old edge some 0.06)"));
static TAutoConsoleVariable<float> CVarCloudsCoverSheetSpread(TEXT("slonk.Clouds.CoverSheetSpread"), 0.05f,
	TEXT("The cover's cascade: a sheet's columns' spread, in the shell's field's units"));
static TAutoConsoleVariable<float> CVarCloudsCoverHeapDetail(TEXT("slonk.Clouds.CoverHeapDetail"), 1.f,
	TEXT("The cover's cascade: the shell's detail's strength in heaped cloud (1 the shell's own)"));
static TAutoConsoleVariable<float> CVarCloudsCoverSheetDetail(TEXT("slonk.Clouds.CoverSheetDetail"), 1.f,
	TEXT("The cover's cascade: the shell's detail's strength in a sheet (1 the shell's own)"));
static TAutoConsoleVariable<float> CVarCloudsCoverStormSheet(TEXT("slonk.Clouds.CoverStormSheet"), 1.f,
	TEXT("The cover's cascade: how far a thunderstorm counts as a sheet (its cover in its large levels; a dust, ash or ion storm never does)"));
static TAutoConsoleVariable<int32> CVarCloudsDetailDebug(TEXT("slonk.Clouds.DetailDebug"), 0,
	TEXT("A world's clouds in depth: 1 has the detail map hold one phase of the shell's detail as it is, before its stretch (its two octaves, red and green) and the wind's speed (blue), for slonk.Clouds.OrgDebug 18 and OrgDump to measure (the clouds drawn from it are wrong meanwhile)"));
static TAutoConsoleVariable<float> CVarCloudsFlashKm(TEXT("slonk.Clouds.FlashKm"), 60.f,
	TEXT("How far about it a flash of lightning lights a world's clouds in depth, km (never under a texel and a half of the flash map there)"));
static TAutoConsoleVariable<float> CVarGiantDeckFlashKm(TEXT("slonk.Giant.DeckFlashKm"), 150.f,
	TEXT("How far about it a flash of lightning lights a giant's decks, km (never under a texel and a half of the flash map there)"));
static TAutoConsoleVariable<int32> CVarCloudsMapEvery(TEXT("slonk.Clouds.MapEvery"), 2,
	TEXT("Draw a world's cloud map round the camera every this many frames (1 each frame)"));
static TAutoConsoleVariable<int32> CVarCloudsDetailMap(TEXT("slonk.Clouds.DetailMap"), 512,
	TEXT("The detail map's size, texels a side: the shell's detail round the camera (its streaks, the costly part of its field), coarser than the cloud map"));
static TAutoConsoleVariable<int32> CVarCloudsMap(TEXT("slonk.Clouds.Map"), 1024,
	TEXT("The cloud map's size, texels a side: the shell's clouds round the camera that a world's clouds in depth are drawn from"));
// From the ground the arcs are thin curtains carrying the same power (Aurora.ush), much brighter where one is seen edge-on.
static TAutoConsoleVariable<float> CVarAuroraSkyGain(TEXT("slonk.Aurora.SkyGain"), 1.f,
	TEXT("How bright the auroras glow seen from inside the top of their layer (from the ground under them), times slonk.Aurora.Gain's"));

const FName APlanetBody::StarTag(TEXT("Star"));
TWeakObjectPtr<const AActor> APlanetBody::AwaitedView;

bool APlanetBody::AwaitedViewFor(FVector& OutLoc) const
{
	const AActor* At = AwaitedView.Get();
	if (!bBeyondHorizon || !At || At->GetWorld() != GetWorld()) { return false; }
	OutLoc = At->GetActorLocation();
	return FVector::Dist(OutLoc, GetActorLocation()) < AwaitedRadii * FMath::Max((double)GetRadiusCm(), 1.0);
}

namespace
{
	/** Giant.ush's SlonkGiantHash, bit for bit: a band's draw from its index and the face's seed, as floats (the GPU's),
	 *  hashed by their bits. */
	uint32 GiantPcg(uint32 V)
	{
		const uint32 State = V * 747796405u + 2891336453u;
		const uint32 Word = ((State >> ((State >> 28u) + 4u)) ^ State) * 277803737u;
		return (Word >> 22u) ^ Word;
	}
	float GiantBandHash(float X, float S)
	{
		uint32 Xb = 0, Sb = 0;
		FMemory::Memcpy(&Xb, &X, sizeof(float));
		FMemory::Memcpy(&Sb, &S, sizeof(float));
		return (float)(GiantPcg(Xb ^ GiantPcg(Sb)) >> 8) / 16777216.f;
	}

	UStaticMeshComponent* MakeShell(AActor* Owner, const TCHAR* Name, USceneComponent* Parent, UStaticMesh* Mesh)
	{
		UStaticMeshComponent* C = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Parent);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->CastShadow = false;
		C->bCastDynamicShadow = false;
		C->SetMobility(EComponentMobility::Movable);
		if (Mesh)
		{
			C->SetStaticMesh(Mesh);
		}
		return C;
	}
}

APlanetBody::APlanetBody()
{
	PrimaryActorTick.bCanEverTick = true;

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	SetRootComponent(Body);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionObjectType(ECC_WorldStatic);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->SetupAttachment(Body);
	CollisionSphere->SetUsingAbsoluteScale(true);
	CollisionSphere->SetMobility(EComponentMobility::Movable);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CollisionSphere->SetCollisionObjectType(ECC_WorldStatic);
	CollisionSphere->SetCollisionResponseToAllChannels(ECR_Block);
	CollisionSphere->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Ignore);
	CollisionSphere->SetGenerateOverlapEvents(false);
	CollisionSphere->SetHiddenInGame(true);
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetGenerateOverlapEvents(false);
	// A spinning 1000 km movable sphere is a terrible shadow caster (it churns the virtual shadow maps every frame).
	Body->CastShadow = false;
	Body->bCastDynamicShadow = false;
	Body->bAffectDistanceFieldLighting = false;

	// Higher-poly unit sphere (radius 1 cm) so the silhouette stays round at 1000 km.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/ArtTools/RenderToTexture/Meshes/S_1_Unit_Sphere_HI.S_1_Unit_Sphere_HI"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> FallbackSphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* Mesh = nullptr;
	if (SphereFinder.Succeeded())
	{
		Mesh = SphereFinder.Object;
		MeshUnitRadius = 1.f;
	}
	else if (FallbackSphereFinder.Succeeded())
	{
		Mesh = FallbackSphereFinder.Object;
		MeshUnitRadius = 50.f;
	}
	if (Mesh)
	{
		Body->SetStaticMesh(Mesh);
	}

	DetailBody = CreateDefaultSubobject<UDynamicMeshComponent>(TEXT("DetailBody"));
	DetailBody->SetupAttachment(Body);
	DetailBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DetailBody->SetGenerateOverlapEvents(false);
	DetailBody->SetMobility(EComponentMobility::Movable);
	DetailBody->SetVisibility(false);
	DetailBody->CastShadow = false;
	DetailBody->bCastDynamicShadow = false;
	DetailBody->bAffectDistanceFieldLighting = false;

	Clouds = MakeShell(this, TEXT("Clouds"), Body, Mesh);
	Atmosphere = MakeShell(this, TEXT("Atmosphere"), Body, Mesh);
	Atmosphere->SetTranslucentSortPriority(1);

	auto MakeDyn = [this](const TCHAR* Name, USceneComponent* Parent)
	{
		UDynamicMeshComponent* C = CreateDefaultSubobject<UDynamicMeshComponent>(Name);
		C->SetupAttachment(Parent);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetMobility(EComponentMobility::Movable);
		C->SetVisibility(false);
		C->CastShadow = false;
		C->bCastDynamicShadow = false;
		C->bAffectDistanceFieldLighting = false;
		return C;
	};
	FarBody = MakeDyn(TEXT("FarBody"), Body);
	// Under the cloud shell so it inherits the shell's height scale and yaw.
	CloudsMesh = MakeDyn(TEXT("CloudsMesh"), Clouds);
	// The auroras' shell turns with the ground (their poles are the ground's); drawn over the clouds, which lie far below.
	AuroraMesh = MakeDyn(TEXT("AuroraMesh"), Body);
	AuroraMesh->SetTranslucentSortPriority(1);

	Rings = CreateDefaultSubobject<UDynamicMeshComponent>(TEXT("Rings"));
	Rings->SetupAttachment(Body);
	Rings->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Rings->SetGenerateOverlapEvents(false);
	Rings->SetMobility(EComponentMobility::Movable);
	Rings->SetVisibility(false);
	Rings->CastShadow = false;
	Rings->bCastDynamicShadow = false;
	Rings->bAffectDistanceFieldLighting = false;
	Rings->SetTranslucentSortPriority(2);

	SurfaceMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_PlanetSurface.M_PlanetSurface")));
	CloudMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_PlanetClouds.M_PlanetClouds")));
	BuildingMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_Building.M_Building")));
	AtmosphereMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_PlanetAtmosphere.M_PlanetAtmosphere")));
	RingMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_PlanetRings.M_PlanetRings")));
	AuroraMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_PlanetAurora.M_PlanetAurora")));
	AuroraSkyMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_PlanetAuroraSky.M_PlanetAuroraSky")));
	GiantFaceMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_GiantFace.M_GiantFace")));
	GiantDecksMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_GiantDecks.M_GiantDecks")));
	GiantDeckMapMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_GiantDeckMap.M_GiantDeckMap")));
	GiantFlashMapMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_GiantFlashMap.M_GiantFlashMap")));
	WorldCloudsMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_WorldClouds.M_WorldClouds")));
	WorldCloudMapMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_WorldCloudMap.M_WorldCloudMap")));
	WorldFlashMapMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_WorldFlashMap.M_WorldFlashMap")));
	WorldOrgMapMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_WorldOrgMap.M_WorldOrgMap")));
	TerrainMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_PlanetTerrain.M_PlanetTerrain")));
	RingRockMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SlonkMaterials::AsteroidPath));
}

namespace
{
	float SmoothStepAny(float Lo, float Hi, float V)
	{
		const float Den = Hi - Lo;
		if (FMath::IsNearlyZero(Den)) { return V >= Hi ? 1.f : 0.f; }
		const float T = FMath::Clamp((V - Lo) / Den, 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}
	float Fbm1(float X, int32 Octaves)
	{
		float Sum = 0.f, Amp = 0.5f, Freq = 1.f;
		for (int32 i = 0; i < Octaves; ++i)
		{
			Sum += Amp * FMath::PerlinNoise1D(X * Freq);
			Amp *= 0.5f;
			Freq *= 2.1f;
		}
		return 0.5f + 0.5f * Sum;
	}
}

void APlanetBody::BuildRingProfile()
{
	// A radial density table shared by the ring material, the ring-shadow terms and the particle field, so all
	// three agree exactly on where the ringlets and gaps are.
	if (RingProfile.Num() == 512 && FMath::IsNearlyEqual(RingProfileSeed, Style.RingSeed) && FMath::IsNearlyEqual(RingProfileDetail, Style.RingDetail))
	{
		return;
	}
	const int32 N = 512;
	RingProfile.SetNum(N);
	RingTint.SetNum(N);
	const float Seed = Style.RingSeed;
	const float Inner = Style.RingInner, Outer = FMath::Max(Style.RingOuter, Inner + 0.05f);
	for (int32 i = 0; i < N; ++i)
	{
		const float X = (i + 0.5f) / N;
		const float R = Inner + X * (Outer - Inner);
		const float N1 = Fbm1(R * 9.f + Seed, 5);
		const float N2 = Fbm1(R * 60.f * Style.RingDetail + Seed * 1.3f, 3);
		float D = FMath::Clamp((0.65f * N1 + 0.35f * N2 - 0.30f) * 2.4f, 0.f, 1.f);
		D *= 1.f - 0.93f * SmoothStepAny(0.03f, 0.f, FMath::Abs(X - 0.63f));
		D *= 1.f - 0.7f * SmoothStepAny(0.014f, 0.f, FMath::Abs(X - 0.81f));
		D *= 1.f - 0.5f * SmoothStepAny(0.010f, 0.f, FMath::Abs(X - 0.36f));
		D *= SmoothStepAny(0.f, 0.05f, X) * SmoothStepAny(1.f, 0.92f, X) * (1.f - 0.45f * X);
		RingProfile[i] = D;
		RingTint[i] = Fbm1(R * 4.f + Seed * 0.7f, 3);
	}
	RingProfileSeed = Style.RingSeed;
	RingProfileDetail = Style.RingDetail;

	if (!RingProfileTexture)
	{
		RingProfileTexture = UTexture2D::CreateTransient(N, 1, PF_B8G8R8A8);
		RingProfileTexture->SRGB = false;
		RingProfileTexture->Filter = TF_Bilinear;
		RingProfileTexture->AddressX = TA_Clamp;
		RingProfileTexture->AddressY = TA_Clamp;
		RingProfileTexture->CompressionSettings = TC_VectorDisplacementmap;
#if WITH_EDITORONLY_DATA
		RingProfileTexture->MipGenSettings = TMGS_NoMipmaps;
#endif
	}
	FTexture2DMipMap& Mip = RingProfileTexture->GetPlatformData()->Mips[0];
	uint8* Data = static_cast<uint8*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	for (int32 i = 0; i < N; ++i)
	{
		Data[i * 4 + 0] = 0;                                              // B
		Data[i * 4 + 1] = (uint8)FMath::RoundToInt(RingTint[i] * 255.f);   // G
		Data[i * 4 + 2] = (uint8)FMath::RoundToInt(RingProfile[i] * 255.f); // R
		Data[i * 4 + 3] = 255;
	}
	Mip.BulkData.Unlock();
	RingProfileTexture->UpdateResource();
}

float APlanetBody::RingDensityAt(float X) const
{
	if (RingProfile.Num() == 0 || X < 0.f || X > 1.f)
	{
		return 0.f;
	}
	const float F = X * (RingProfile.Num() - 1);
	const int32 I0 = FMath::Clamp((int32)F, 0, RingProfile.Num() - 1);
	const int32 I1 = FMath::Min(I0 + 1, RingProfile.Num() - 1);
	return FMath::Lerp(RingProfile[I0], RingProfile[I1], F - I0);
}

FString APlanetBody::GetDisplayName() const
{
	return PlanetName.IsEmpty() ? GetActorNameOrLabel() : PlanetName;
}

float APlanetBody::GetMeanDensityGcc() const
{
	switch (ResolvedArchetype)
	{
	case EPlanetArchetype::GasGiant: return 1.3f;
	case EPlanetArchetype::IceGiant: return 1.6f;
	case EPlanetArchetype::Ice: return 3.0f;
	case EPlanetArchetype::Mars: return 3.9f;
	case EPlanetArchetype::Desert: return 4.5f;
	case EPlanetArchetype::Ocean: return 5.0f;
	case EPlanetArchetype::Lava: return 5.0f;
	case EPlanetArchetype::Venus: return 5.2f;
	case EPlanetArchetype::Moon:
		switch (ResolvedMoonKind)
		{
		case EMoonKind::Icy: return 1.9f;
		case EMoonKind::Lava: return 3.5f;
		default: return 3.3f;
		}
	default: return 5.5f;
	}
}

double APlanetBody::GetSurfaceGravityCmS2() const
{
	// g = (4/3) pi G rho R for a uniform sphere, in SI, then to cm/s^2.
	const double G = 6.674e-11, Rho = GetMeanDensityGcc() * 1000.0, R = GetRadiusCm() / 100.0;
	return (4.0 / 3.0) * PI * G * Rho * R * 100.0;
}

void APlanetBody::GetScatteringAirKm(float& OutScaleKm, float& OutDepthKm) const
{
	OutScaleKm = Style.AtmosphereScaleHeightKm > 0.f ? Style.AtmosphereScaleHeightKm : FMath::Clamp(Style.AtmosphereDepth * RadiusKm * 0.3f, 8.f, 120.f) * (8.f / 60.f);
	OutDepthKm = Style.AtmosphereHeightKm > 0.f ? Style.AtmosphereHeightKm : OutScaleKm * 7.5f;
}

double APlanetBody::GetRadiusCm() const
{
	return FMath::Max(RadiusKm, 1.f) * 100000.0;
}

void APlanetBody::PCGPostSpawn()
{
	ApplyAppearance();
}

EPlanetArchetype APlanetBody::PickArchetype(FRandomStream& Rng) const
{
	const float T = ArchetypeSelector >= 0.f ? ArchetypeSelector : Rng.FRand();
	// Weighted: plenty of rocky worlds, a few gas giants, the odd lava world.
	// Selector values >= 0.92 stay "Moon" so the PCG moon spawner keeps working.
	if (T < 0.16f) return EPlanetArchetype::Terrestrial;
	if (T < 0.28f) return EPlanetArchetype::Ocean;
	if (T < 0.40f) return EPlanetArchetype::Desert;
	if (T < 0.50f) return EPlanetArchetype::Ice;
	if (T < 0.57f) return EPlanetArchetype::Lava;
	if (T < 0.68f) return EPlanetArchetype::GasGiant;
	if (T < 0.80f) return EPlanetArchetype::Venus;
	if (T < 0.92f) return EPlanetArchetype::Mars;
	return EPlanetArchetype::Moon;
}

FVector APlanetBody::GetSeedLocation()
{
	if (!bSeedLocationSet)
	{
		SeedLocation = GetActorLocation();
		bSeedLocationSet = true;
	}
	return SeedLocation;
}

uint32 APlanetBody::StyleHash()
{
	const FVector L = GetSeedLocation();
	return HashCombine(HashCombine(GetTypeHash(FMath::RoundToInt64(L.X / 1000.0)), GetTypeHash(FMath::RoundToInt64(L.Y / 1000.0))), GetTypeHash(FMath::RoundToInt64(L.Z / 1000.0)));
}

void APlanetBody::ResolveStyleFromArchetype()
{
	const uint32 Hash = StyleHash();
	FRandomStream Rng(static_cast<int32>(Hash));
	// Draws added later use their own stream so the rolls below (rings, spin, ice caps) stay as they were.
	FRandomStream Extra(static_cast<int32>(Hash) * 31 + 7);

	EPlanetArchetype Type = Archetype == EPlanetArchetype::Auto ? PickArchetype(Rng) : Archetype;
	ResolvedArchetype = Type;
	FPlanetStyle S; // defaults = temperate terrestrial
	auto Jitter = [&Rng](const FLinearColor& C, float Amount) { return C * Rng.FRandRange(1.f - Amount, 1.f + Amount); };

	switch (Type)
	{
	case EPlanetArchetype::Terrestrial:
		S.SeaLevel = Rng.FRandRange(0.45f, 0.6f);
		S.LandColor = Jitter(FLinearColor(0.36f, 0.46f, 0.20f), 0.25f);
		S.CraterStrength = 0.1f;
		S.LandColor2 = Jitter(FLinearColor(0.48f, 0.47f, 0.26f), 0.25f);
		S.CloudCoverage = Rng.FRandRange(0.35f, 0.55f);
		S.AtmosphereColor = Jitter(FLinearColor(0.35f, 0.6f, 1.0f), 0.15f);
		S.IceCapStart = Rng.FRandRange(0.72f, 0.8f);
		S.NightLightIntensity = Rng.FRand() < 0.6f ? 6.f : 0.f;
		S.ReliefFraction = 0.006f;
		break;
	case EPlanetArchetype::Ocean:
		S.SeaLevel = Rng.FRandRange(0.7f, 0.85f);
		S.OceanColor = Jitter(FLinearColor(0.05f, 0.30f, 0.60f), 0.3f);
		S.LandColor = FLinearColor(0.44f, 0.48f, 0.30f);
		S.CloudCoverage = Rng.FRandRange(0.5f, 0.7f);
		S.AtmosphereColor = Jitter(FLinearColor(0.3f, 0.65f, 1.0f), 0.15f);
		S.AtmosphereDepth = 0.07f;
		S.OceanRoughness = 0.25f;
		break;
	case EPlanetArchetype::Desert:
		S.SeaLevel = Rng.FRandRange(-0.05f, 0.1f);
		S.OceanColor = FLinearColor(0.28f, 0.20f, 0.12f); // dry basins
		S.OceanRoughness = 0.85f;                          // ...so no water-like mirror reflections
		S.LandColor = Jitter(FLinearColor(0.50f, 0.31f, 0.15f), 0.25f);
		S.CraterStrength = 0.45f;
		S.MariaStrength = 0.2f;
		S.CraterScale = 1.3f;
		S.LandColor2 = Jitter(FLinearColor(0.68f, 0.53f, 0.32f), 0.2f);
		S.MountainColor = FLinearColor(0.38f, 0.26f, 0.2f);
		S.NoiseScale = 2.2f;
		S.IceCapStart = Rng.FRand() < 0.5f ? 0.92f : 2.f;
		S.CloudCoverage = Rng.FRandRange(0.05f, 0.2f);
		S.AtmosphereColor = Jitter(FLinearColor(0.95f, 0.65f, 0.4f), 0.2f);
		S.SunsetColor = FLinearColor(1.0f, 0.35f, 0.1f);
		S.AtmosphereDepth = 0.04f;
		S.Intensity = 1.4f;
		S.ReliefFraction = 0.008f;
		break;
	case EPlanetArchetype::Ice:
		S.SeaLevel = Rng.FRandRange(0.3f, 0.5f);
		S.OceanColor = FLinearColor(0.55f, 0.65f, 0.75f);
		S.CraterStrength = 0.35f;
		S.LandColor = FLinearColor(0.8f, 0.85f, 0.9f);
		S.LandColor2 = FLinearColor(0.65f, 0.7f, 0.78f);
		S.MountainColor = FLinearColor(0.72f, 0.74f, 0.8f);
		S.IceCapStart = 0.5f;
		S.OceanRoughness = 0.15f;
		S.CloudCoverage = Rng.FRandRange(0.2f, 0.4f);
		S.AtmosphereColor = FLinearColor(0.6f, 0.75f, 1.0f);
		S.AtmosphereDepth = 0.05f;
		S.Intensity = 1.5f;
		break;
	case EPlanetArchetype::Lava:
		S.SeaLevel = Rng.FRandRange(0.2f, 0.35f);
		S.OceanColor = FLinearColor(1.0f, 0.25f, 0.03f); // molten
		S.ShallowColor = FLinearColor(1.0f, 0.6f, 0.1f);
		S.LavaEmissive = 160.f;
		S.LandColor = FLinearColor(0.10f, 0.08f, 0.07f);
		S.CraterStrength = 0.25f;
		S.LandColor2 = FLinearColor(0.2f, 0.12f, 0.08f);
		S.MountainColor = FLinearColor(0.25f, 0.2f, 0.18f);
		S.IceCapStart = 2.f;
		S.OceanRoughness = 0.6f;
		S.bClouds = Rng.FRand() < 0.5f;
		S.CloudCoverage = 0.25f;
		S.CloudColor = FLinearColor(0.35f, 0.3f, 0.28f);
		S.AtmosphereColor = FLinearColor(1.0f, 0.4f, 0.1f);
		S.SunsetColor = FLinearColor(1.0f, 0.2f, 0.05f);
		S.AtmosphereDepth = 0.05f;
		S.NightFactor = 0.25f;
		S.ReliefFraction = 0.010f;
		break;
	case EPlanetArchetype::GasGiant:
	case EPlanetArchetype::IceGiant:
	{
		// Banded: ocean = band colour A, land = band colour B, very high noise scale squashed later by spin.
		const FLinearColor A = Jitter(FLinearColor(0.78f, 0.62f, 0.42f), 0.3f);
		const FLinearColor B = Jitter(FLinearColor(0.55f, 0.42f, 0.3f), 0.3f);
		S.SeaLevel = 0.5f;
		S.OceanColor = A;
		S.LandColor = B;
		S.LandColor2 = A * 0.9f;
		S.MountainColor = A;
		S.IceCapStart = 2.f;
		S.NoiseScale = Rng.FRandRange(0.8f, 1.4f);
		S.BandStrength = 0.92f;
		S.BandScale = Rng.FRandRange(10.f, 18.f);
		S.BandWarp = Rng.FRandRange(0.3f, 0.9f);
		S.NormalStrength = 0.05f;
		S.ShallowColor = A * 0.9f;
		S.OceanRoughness = 0.7f;
		S.LandRoughness = 0.7f;
		S.bClouds = true;
		S.CloudCoverage = 0.3f;
		S.CloudScale = 2.0f;
		S.CloudColor = A * 1.05f;
		S.CloudSpinDegPerSec = 0.0006f;
		S.AtmosphereColor = A;
		S.SunsetColor = B;
		S.AtmosphereDepth = 0.1f;
		S.Intensity = 2.6f;
		S.Haze = 0.2f;
		// A gas giant has no terrain: relief would put bumps on its limb.
		S.ReliefFraction = 0.f;
		// Palette families (drawn from the extra stream so the rolls above stay put): the band noise stands in
		// for height, so "ocean" is the belt colour, "shallow" its warm edge, "land"/"land2" the darker belts
		// and "mountain" the bright zones. Finer bands and a lighter cloud deck add the layering.
		{
			const bool bIce = Type == EPlanetArchetype::IceGiant;
			const float Family = PaletteFamily >= 0.f ? PaletteFamily : (bIce ? 0.95f : Extra.FRand());
			FLinearColor Belt, Edge, Dark, Dark2, Zone, Cloud, Atmo, Sunset;
			if (Family < 0.45f)      // Jovian: cream, rust and orange belts, white zones
			{
				Belt = FLinearColor(0.88f, 0.76f, 0.52f); Edge = FLinearColor(0.96f, 0.90f, 0.74f);
				Dark = FLinearColor(0.58f, 0.32f, 0.18f); Dark2 = FLinearColor(0.84f, 0.50f, 0.26f);
				Zone = FLinearColor(0.96f, 0.94f, 0.88f); Cloud = FLinearColor(0.98f, 0.95f, 0.88f);
				Atmo = FLinearColor(0.95f, 0.75f, 0.50f); Sunset = FLinearColor(1.0f, 0.5f, 0.2f);
			}
			else if (Family < 0.8f)  // Saturnian: pale gold and tan, soft zones
			{
				Belt = FLinearColor(0.90f, 0.80f, 0.52f); Edge = FLinearColor(0.97f, 0.92f, 0.74f);
				Dark = FLinearColor(0.58f, 0.38f, 0.24f); Dark2 = FLinearColor(0.84f, 0.60f, 0.34f);
				Zone = FLinearColor(0.98f, 0.95f, 0.86f); Cloud = FLinearColor(0.97f, 0.93f, 0.82f);
				Atmo = FLinearColor(0.95f, 0.82f, 0.55f); Sunset = FLinearColor(1.0f, 0.6f, 0.25f);
			}
			else                     // Neptunian: azure and violet belts, white streaks
			{
				Belt = FLinearColor(0.16f, 0.38f, 0.98f); Edge = FLinearColor(0.38f, 0.58f, 1.0f);
				Dark = FLinearColor(0.08f, 0.12f, 0.58f); Dark2 = FLinearColor(0.40f, 0.24f, 0.88f);
				Zone = FLinearColor(0.86f, 0.90f, 1.0f); Cloud = FLinearColor(0.94f, 0.96f, 1.0f);
				Atmo = FLinearColor(0.35f, 0.55f, 1.0f); Sunset = FLinearColor(0.70f, 0.55f, 1.0f);
			}
			auto J = [&](const FLinearColor& C) { return FLinearColor(C.R * Extra.FRandRange(0.92f, 1.08f), C.G * Extra.FRandRange(0.92f, 1.08f), C.B * Extra.FRandRange(0.92f, 1.08f), 1.f); };
			S.OceanColor = J(Belt); S.ShallowColor = J(Edge); S.LandColor = J(Dark); S.LandColor2 = J(Dark2);
			S.MountainColor = J(Zone); S.CloudColor = J(Cloud); S.AtmosphereColor = J(Atmo); S.SunsetColor = Sunset;
			S.SeaLevel = Extra.FRandRange(0.42f, 0.56f);
			S.BandScale *= Extra.FRandRange(1.2f, 1.8f);
			// The zones carry the high white deck, the belts show the deeper, darker cloud: a little over half covered.
			S.CloudCoverage = Extra.FRandRange(0.5f, 0.6f);
			S.CloudScale = 4.0f;
			if (bIce)
			{
				// Colder and crisper than a gas giant: little white haze, a deep blue limb, a darker base.
				S.Haze = 0.04f;
				S.Intensity = 2.2f;
				S.CloudCoverage = 0.12f;
				S.OceanRoughness = 0.85f;
				S.LandRoughness = 0.85f;
			}
		}
		break;
	}
	case EPlanetArchetype::Venus:
		// A yellow-white cloud deck hides everything; the surface only matters for the odd gap.
		S.SeaLevel = -0.3f;
		S.LandColor = FLinearColor(0.55f, 0.42f, 0.22f);
		S.LandColor2 = FLinearColor(0.7f, 0.55f, 0.3f);
		S.MountainColor = FLinearColor(0.45f, 0.35f, 0.22f);
		S.IceCapStart = 2.f;
		S.CraterStrength = 0.2f;
		S.bClouds = true;
		S.CloudCoverage = Rng.FRandRange(0.9f, 1.0f);
		S.CloudScale = 3.f;
		S.CloudColor = Jitter(FLinearColor(1.0f, 0.88f, 0.55f), 0.1f);
		S.CloudSpinDegPerSec = 0.0012f;		// (Rolled again below for every world. Moving, a Venus's deck superrotates where its day gives it one cell, some 4.5 days a lap: SlonkWeather::DriftAt; in cells it drifts at their half wind.)
		S.CloudDrift = 0.08f;
		S.CloudHeightFraction = 0.012f;
		S.AtmosphereColor = Jitter(FLinearColor(1.0f, 0.8f, 0.45f), 0.1f);
		S.SunsetColor = FLinearColor(1.0f, 0.5f, 0.2f);
		S.AtmosphereDepth = 0.11f;
		S.Haze = 0.25f;
		S.Intensity = 2.6f;
		S.ReliefFraction = 0.004f;
		break;
	case EPlanetArchetype::Mars:
		S.SeaLevel = Rng.FRandRange(-0.05f, 0.12f);
		S.OceanColor = FLinearColor(0.08f, 0.16f, 0.28f);
		S.ShallowColor = FLinearColor(0.2f, 0.25f, 0.3f);
		S.LandColor = Jitter(FLinearColor(0.50f, 0.24f, 0.11f), 0.2f);
		S.LandColor2 = Jitter(FLinearColor(0.64f, 0.36f, 0.18f), 0.2f);
		S.MountainColor = FLinearColor(0.42f, 0.24f, 0.16f);
		S.IceCapStart = Rng.FRandRange(0.8f, 0.88f);
		S.IceColor = FLinearColor(0.95f, 0.95f, 0.95f);
		S.NoiseScale = 2.6f;
		S.CraterStrength = 0.55f;
		S.MariaStrength = 0.25f;
		S.CraterScale = 1.4f;
		S.CloudCoverage = Rng.FRandRange(0.12f, 0.3f);
		S.CloudColor = FLinearColor(1.0f, 0.98f, 0.95f);
		S.AtmosphereColor = Jitter(FLinearColor(0.95f, 0.62f, 0.42f), 0.15f);
		S.SunsetColor = FLinearColor(0.6f, 0.7f, 1.0f); // Martian sunsets go blue
		S.AtmosphereDepth = 0.035f;
		S.Haze = 0.08f;
		S.Intensity = 1.2f;
		S.ReliefFraction = 0.012f;
		break;
	case EPlanetArchetype::Moon:
	default:
	{
		S.SeaLevel = -0.3f; // no "ocean" pits: everything is land (fBm can dip a little below 0)
		S.IceCapStart = 2.f;
		// Fewer, broader hills than before: the old scale 5 read as a uniform stipple from orbit.
		S.NoiseScale = 3.2f;
		S.bClouds = false;
		S.bAtmosphere = false;
		const float K = Rng.FRand();
		ResolvedMoonKind = bForceMoonKind ? ForcedMoonKind : (K < 0.55f ? EMoonKind::Rocky : (K < 0.85f ? EMoonKind::Icy : EMoonKind::Lava));
		switch (ResolvedMoonKind)
		{
		case EMoonKind::Icy:
			// Bright, smooth ice with sparse craters and a faint blue cast.
			S.LandColor = Jitter(FLinearColor(0.62f, 0.70f, 0.78f), 0.1f);
			S.LandColor2 = Jitter(FLinearColor(0.62f, 0.70f, 0.80f), 0.1f);
			S.MountainColor = FLinearColor(0.78f, 0.82f, 0.88f);
			S.CraterStrength = 0.4f;
			S.MariaStrength = 0.6f;
			S.CraterScale = 0.85f;
			S.LandRoughness = 0.55f;
			S.NormalStrength = 0.12f;
			S.DetailNormalScale = 3.f;
			S.ReliefFraction = 0.005f;
			// Lineae on most icy moons: the long stained cracks of a Europa.
			S.Lineae = bForceMoonKind ? 0.9f : (Rng.FRand() < 0.7f ? Rng.FRandRange(0.5f, 1.f) : 0.f);
			break;
		case EMoonKind::Lava:
			// Dark basalt with molten basins glowing through.
			S.SeaLevel = Rng.FRandRange(0.18f, 0.3f);
			S.OceanColor = FLinearColor(0.9f, 0.18f, 0.02f);
			S.ShallowColor = FLinearColor(1.0f, 0.55f, 0.1f);
			S.LavaEmissive = 110.f;
			S.OceanRoughness = 0.7f;
			S.LandColor = FLinearColor(0.12f, 0.10f, 0.09f);
			S.LandColor2 = FLinearColor(0.22f, 0.15f, 0.11f);
			S.MountainColor = FLinearColor(0.3f, 0.24f, 0.2f);
			S.CraterStrength = 0.4f;
			S.MariaStrength = 0.f;
			S.CraterScale = 1.2f;
			S.LandRoughness = 0.9f;
			S.NormalStrength = 0.22f;
			S.DetailNormalScale = 4.f;
			S.ReliefFraction = 0.012f;
			break;
		default:
			S.LandColor = Jitter(FLinearColor(0.20f, 0.20f, 0.19f), 0.2f);
			S.CraterStrength = 1.f;
			S.MariaStrength = 0.8f;
			S.CraterScale = 1.f;
			S.LandColor2 = Jitter(FLinearColor(0.13f, 0.13f, 0.13f), 0.2f);
			S.MountainColor = FLinearColor(0.30f, 0.30f, 0.29f);
			S.LandRoughness = 0.95f;
			S.NormalStrength = 0.2f;
			S.DetailNormalScale = 3.5f;
			S.ReliefFraction = 0.010f;
			break;
		}
		// A big moon now and then keeps a deep orange haze (Titan): overcast top to bottom, thick layer.
		if (bForceHazy || (RadiusKm > 1800.f && ResolvedMoonKind != EMoonKind::Lava && Extra.FRand() < 0.3f))
		{
			bHazyMoon = true;
			S.bAtmosphere = true;
			S.AtmosphereColor = Jitter(FLinearColor(1.0f, 0.46f, 0.12f), 0.1f);
			S.HazeColor = FLinearColor(1.0f, 0.56f, 0.20f);
			S.SunsetColor = FLinearColor(1.0f, 0.45f, 0.15f);
			S.AtmosphereDepth = 0.1f;
			S.Haze = 0.6f;
			S.Intensity = 2.2f;
			S.bClouds = true;
			S.CloudCoverage = 1.0f;
			S.CloudColor = Jitter(FLinearColor(0.88f, 0.56f, 0.24f), 0.08f);
			// (Pale ice where it stands bare, and dark what falls out of its haze, which the rain washes off the heights: as Huygens saw it,
			// coming down in 2005, bright hills cut by dark channels over a dark plain.)
			S.LandColor = FLinearColor(0.36f, 0.27f, 0.18f);
			S.LandColor2 = FLinearColor(0.60f, 0.45f, 0.30f);
			S.MountainColor = FLinearColor(0.84f, 0.68f, 0.50f);
			S.DarkWash = 0.9f;
			// (Its rain and its seas are of methane, near black and hardly a wave on them; it is all but flat; and its air and its rain
			// have left few craters.)
			S.SeaLevel = 0.32f;
			SlonkGenome::SeasOf(ESolvent::Methane, S);
			S.ReliefFraction = 0.0027f;
			// (Its dunes' sand is dark, grains of what falls from its haze; what its lakes leave as they dry is pale.)
			S.StainColor = FLinearColor(0.30f, 0.23f, 0.17f);
			S.CrustColor = FLinearColor(0.62f, 0.50f, 0.36f);
			S.CraterStrength = 0.05f;
			S.MariaStrength = 0.f;
			S.Lineae = 0.f;
		}
		// A sea under the ice of an icy moon without air may come up through it (IcePlumes.h), on two in five; one asked for, as every ringed giant's is,
		// has it. (A stream of its own, so nothing else a moon rolls moves.)
		if (ResolvedMoonKind == EMoonKind::Icy && !bHazyMoon)
		{
			FRandomStream Deep(static_cast<int32>(Hash * 2246822519u + 0x1ceu));
			const float Has = Deep.FRand(), Much = Deep.FRandRange(0.55f, 1.f);
			S.Plumes = bForceMoonKind ? 1.f : (Has < 0.4f ? Much : 0.f);
			// (Their snow has buried the other cracks of most such moons, and the ice bared in their own is blue.)
			if (S.Plumes > 0.f && !bForceMoonKind) { S.Lineae = 0.f; S.StainColor = FLinearColor(0.55f, 0.80f, 0.90f); }
		}
		break;
	}
	}

	// Volumetric layer per world: a Rayleigh scale height as a fraction of the radius by archetype, jittered, with
	// the layer top five scale heights up. Stylised thick (Earth's is 0.13% of its radius) so the limb reads from a
	// few radii out; the clouds and relief sit inside the dense part instead of on top of it.
	if (S.bAtmosphere)
	{
		// Real scale heights in km (Earth 8.5, Venus 16, Mars 11, Titan 40, Jupiter 27): the sky has to read right
		// from a canyon floor, and from orbit a real atmosphere is the thin blue rim it is in photographs.
		float ScaleKm = 8.5f;
		switch (Type)
		{
		case EPlanetArchetype::Ocean: ScaleKm = 9.f; break;
		case EPlanetArchetype::Desert: ScaleKm = 7.f; break;
		case EPlanetArchetype::Ice: ScaleKm = 6.5f; break;
		case EPlanetArchetype::Lava: ScaleKm = 11.f; break;
		case EPlanetArchetype::Venus: ScaleKm = 16.f; break;
		case EPlanetArchetype::Mars: ScaleKm = 11.f; break;
		case EPlanetArchetype::GasGiant: ScaleKm = 27.f; break;      // Jupiter's hydrogen, 27 km
		case EPlanetArchetype::IceGiant: ScaleKm = 20.f; break;
		case EPlanetArchetype::Moon: ScaleKm = 40.f; break;       // Titan-like haze
		default: break;
		}
		ScaleKm *= Extra.FRandRange(0.85f, 1.2f);
		S.AtmosphereScaleHeightKm = ScaleKm;
		S.AtmosphereHeightKm = FMath::Min(S.AtmosphereScaleHeightKm * 12.f, RadiusKm * 0.15f);
		// A giant's plain shell is a tenth of its radius deep, many times its air: its glow falls off as much the faster, to
		// a rim about as wide as the air's, so little shows when the one takes over from the other. (By eye: 6 to 8 for the
		// level's small ice giant, 9000 km, whose shell is some 4 times its air; 14 for a gas giant of 69000 km, at 20 times.
		// 14 is the most, and what most giants get.)
		if (Type == EPlanetArchetype::GasGiant || Type == EPlanetArchetype::IceGiant)
		{
			S.Falloff = FMath::Clamp(1.7f * S.AtmosphereDepth * RadiusKm / FMath::Max(S.AtmosphereHeightKm, 1.f), S.Falloff, 14.f);
		}
	}
	// The volumetric cloud layer per world, km above the surface, and the cloud shell's height with it.
	{
		switch (Type)
		{
		case EPlanetArchetype::Terrestrial: S.CloudBaseKm = Rng.FRandRange(1.5f, 2.5f); S.CloudThicknessKm = 6.f; S.CloudDensity = 1.f; S.CloudDeck = 0.f; break;
		case EPlanetArchetype::Ocean: S.CloudBaseKm = Rng.FRandRange(1.5f, 2.5f); S.CloudThicknessKm = 6.f; S.CloudDensity = 1.f; S.CloudDeck = 0.3f; break;
		case EPlanetArchetype::Desert: S.CloudBaseKm = Rng.FRandRange(3.f, 5.f); S.CloudThicknessKm = 4.f; S.CloudDensity = 0.6f; S.CloudDeck = 0.f; break;
		case EPlanetArchetype::Ice: S.CloudBaseKm = Rng.FRandRange(1.2f, 2.f); S.CloudThicknessKm = 5.f; S.CloudDensity = 0.8f; S.CloudDeck = 0.4f; break;
		case EPlanetArchetype::Lava: S.CloudBaseKm = 2.f; S.CloudThicknessKm = 6.f; S.CloudDensity = 1.2f; S.CloudDeck = 0.5f; break;
		// Venus: the sulphuric acid deck from 48 to 70 km, continuous and opaque.
		case EPlanetArchetype::Venus: S.CloudBaseKm = 48.f; S.CloudThicknessKm = 22.f; S.CloudDensity = 2.f; S.CloudDeck = 1.f; break;
		// Mars: thin water-ice clouds 10 to 20 km up, wisps.
		case EPlanetArchetype::Mars: S.CloudBaseKm = 10.f; S.CloudThicknessKm = 10.f; S.CloudDensity = 0.6f; S.CloudDeck = 0.f; break;
		// The giants: a deep layer over the painted deck (the 10 bar level), zones and belts from the weather map;
		// an ice giant only a few white streaks over its blue haze.
		case EPlanetArchetype::GasGiant: S.CloudBaseKm = 8.f; S.CloudThicknessKm = 50.f; S.CloudDensity = 1.2f; S.CloudDeck = 0.f; break;
		case EPlanetArchetype::IceGiant: S.CloudBaseKm = 5.f; S.CloudThicknessKm = 25.f; S.CloudDensity = 0.6f; S.CloudDeck = 0.f; break;
		default:
			// A hazy moon (Titan): a photochemical haze from 60 km up, thin and continuous. (Huygens, coming down, began to see the ground at
			// some 60 km; under a deck from 30 ours was hidden to there.)
			if (S.bClouds) { S.CloudBaseKm = 60.f; S.CloudThicknessKm = 60.f; S.CloudDensity = 0.15f; S.CloudDeck = 1.f; }
			else { S.CloudThicknessKm = 0.f; }
			break;
		}
		// The shell sits at the top of the layer (Earth 10 km, not the 38 km of the old 0.6%).
		if (S.CloudThicknessKm > 0.f) { S.CloudHeightFraction = (S.CloudBaseKm + S.CloudThicknessKm) / FMath::Max(RadiusKm, 1.f); }
	}

	if (Rng.FRand() < 0.25f)
	{
		// (Of water's ice, on a world that has it to lay there: not on a rocky or a lava moon, nor a hazy one, nor under a Venus's
		// air or by a lava world's heat. Drawn for them all the same, so what is drawn next stays as it was.)
		const float Caps = Rng.FRandRange(0.7f, 0.9f);
		const bool bNone = Type == EPlanetArchetype::Venus || Type == EPlanetArchetype::Lava || (Type == EPlanetArchetype::Moon && (ResolvedMoonKind != EMoonKind::Icy || bHazyMoon));
		if (!bNone) { S.IceCapStart = FMath::Min(S.IceCapStart, Caps); }
	}
	Style = S;
	// The alien layer is rolled here, from a stream of its own so no draw below moves, for the terrain's parameters
	// to see its climate from the first (the cloud lift below reads them); it is applied to the style last. At
	// strangeness 0 (home, the charted neighbours) it is the archetype's own and changes nothing.
	Genome = SlonkGenome::Roll(Type, SlonkGenome::AppliesTo(Type, Style.bAtmosphere) ? Strangeness : 0.f, Hash, TidalPull);
	SlonkGenome::SettleLock(Genome, Type, StarBearing, bForceTidalLock);
	// (A moon with air has rain, of what is liquid in its cold.)
	if (bHazyMoon) { Genome.Solvent = ESolvent::Methane; }
	// A geology asked for by name (ForcedGeology) in place of the one rolled, at no less than four fifths of its strength.
	if (ForcedGeology != 0 && Genome.Strangeness > 0.f)
	{
		Genome.Geology = ForcedGeology;
		Genome.GeologyStrength = FMath::Max(Genome.GeologyStrength, 0.8f);
	}
	// Its animals, rolled from the genome on a stream of their own (nothing above or below moves): the Earth's at
	// strangeness 0. Given to the animals about if there are any (a world resolved again keeps its terrain).
	FaunaProfile = SlonkFauna::Roll(Genome, Type, Hash);
	if (Fauna && bTerrainActive) { ConfigureFauna(); }
	// What grows on it, rolled from the genome and its star's light on streams of its own likewise: the Earth's at
	// strangeness 0, whatever the star. The terrain is given it with its scatter's settings (EnsureTerrain).
	FloraProfile = SlonkFlora::Roll(Genome, Type, Hash, StarLight);
	// The layer was placed from sea level, but on a world with relief most land stands a kilometre or more above
	// it, so over the plateaus people fly across and land on the cloud base sat on the ground. Lift the layer by
	// the typical land height, read once from the height field at a coarse wavelength (a hundred-odd samples).
	CloudBaseLiftKm = 0.f;
	if (Style.CloudThicknessKm > 0.f && Style.ReliefFraction > 0.f && Style.BandStrength < 0.5f
		&& Type != EPlanetArchetype::GasGiant && Type != EPlanetArchetype::IceGiant)
	{
		const FPlanetTerrainParams P = MakeTerrainParams();
		TArray<double> Land;
		const int32 N = 128;
		for (int32 i = 0; i < N; ++i)
		{
			const double Z = 1.0 - 2.0 * (i + 0.5) / N;
			const double Rxy = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
			const double Phi = i * 2.399963229728653; // Fibonacci sphere
			const FPlanetTerrainSample Sm = SlonkTerrain::Sample(P, FVector(Rxy * FMath::Cos(Phi), Rxy * FMath::Sin(Phi), Z), 2.0e6);
			if (!Sm.bWater && Sm.HeightCm > 0.0) { Land.Add(Sm.HeightCm); }
		}
		if (Land.Num() >= 8)
		{
			// The upper-middle of the land heights (not the median): the uplands are where the mountains, and the
			// shuttle landings, are, and a base that clears two thirds of the land reads as a sky, not a ceiling.
			Land.Sort();
			// (Not a deck far over the highest peaks, which a chemistry's level sets and not the ground's: a Venus's at 48 km
			// over peaks of 8, a hazy moon's: none from three times their height.)
			const float PeaksKm = (float)(Land.Last() / 1.0e5);
			const float Over = 1.f - FMath::SmoothStep(1.5f, 3.f, Style.CloudBaseKm / FMath::Max(PeaksKm, 0.5f));
			const float LandKm = (float)FMath::Clamp(Land[(Land.Num() * 2) / 3] / 1.0e5, 0.0, 6.0) * Over;
			Style.CloudBaseKm += LandKm;
			CloudBaseLiftKm = LandKm;
			Style.CloudHeightFraction = (Style.CloudBaseKm + Style.CloudThicknessKm) / FMath::Max(RadiusKm, 1.f);
			UE_LOG(LogTemp, Log, TEXT("%s: cloud base lifted %.1f km over the land (median %.1f km, peaks %.1f km) to %.1f km"), *GetDisplayName(), LandKm, Land[Land.Num() / 2] / 1.0e5, Land.Last() / 1.0e5, Style.CloudBaseKm);
		}
	}
	// Real day lengths (9 to 70 hours): the ground under a ship flying the terrain must not race past at km/s.
	SpinDegPerSec = Rng.FRandRange(0.1f, 0.8f) * (Rng.FRand() < 0.2f ? -1.f : 1.f) * 0.014f;
	// A Venus too (a day and a night to fly through, not Venus's 117 of Earth's): its deep air (a scale height of some 16
	// km) runs in one cell from its equator to each pole when its day is longer than about a day of Earth's (a
	// Venus-sized world's), and its deck superrotates over it (SlonkWeather::DriftAt); faster, in three or five cells a
	// hemisphere under the deck, as an Earth's.
	if (Type == EPlanetArchetype::GasGiant || Type == EPlanetArchetype::IceGiant)
	{
		SpinDegPerSec *= 2.f;
	}
	// A day asked for (debug) in place of the roll, which is still taken so nothing after it moves.
	if (FMath::Abs(ForcedDayHours) > 0.01f) { SpinDegPerSec = 360.f / (ForcedDayHours * 3600.f); }
	// Weather drifts over the ground at a jet-stream pace (30 to 70 m/s on an Earth): the ray-marched layer is
	// anchored to the shell's frame, so anything faster races across the sky from the ground.
	Style.CloudSpinDegPerSec = (Rng.FRand() < 0.5f ? -1.f : 1.f) * Rng.FRandRange(0.3f, 0.7f) * 0.001f * (6371.f / FMath::Max(RadiusKm, 300.f));
	Style.CloudDrift = Rng.FRandRange(0.02f, 0.05f);
	if (Type == EPlanetArchetype::GasGiant || Type == EPlanetArchetype::IceGiant)
	{
		Style.CloudSpinDegPerSec *= 1.5f;
	}

	// Rings: most gas giants, some ice worlds, the odd rocky planet. Rolled last so the draws above are stable.
	float RingChance = 0.f;
	switch (Type)
	{
	case EPlanetArchetype::GasGiant: RingChance = 0.7f; break;
	case EPlanetArchetype::IceGiant: RingChance = 1.f; break;
	case EPlanetArchetype::Ice: RingChance = 0.35f; break;
	case EPlanetArchetype::Ocean: case EPlanetArchetype::Terrestrial: case EPlanetArchetype::Desert: RingChance = 0.1f; break;
	default: break;
	}
	if (Rng.FRand() < RingChance)
	{
		Style.bRings = true;
		Style.RingInner = Rng.FRandRange(1.25f, 1.7f);
		Style.RingOuter = Style.RingInner + Rng.FRandRange(0.5f, 1.5f);
		Style.RingSeed = Rng.FRandRange(0.f, 100.f);
		Style.RingDetail = Rng.FRandRange(0.7f, 1.4f);
		Style.RingOpacity = Rng.FRandRange(0.6f, 1.f);
		Style.RingColor = Type == EPlanetArchetype::GasGiant ? Jitter(FLinearColor(0.82f, 0.76f, 0.64f), 0.15f) : Jitter(FLinearColor(0.78f, 0.82f, 0.9f), 0.1f);
		if (Type == EPlanetArchetype::IceGiant)
		{
			// A light, narrow ring of comet ice: a thin bright band, translucent and clumpy.
			Style.RingInner = Rng.FRandRange(1.85f, 2.0f);
			Style.RingOuter = Style.RingInner + Rng.FRandRange(0.28f, 0.42f);
			Style.RingOpacity = Rng.FRandRange(0.25f, 0.35f);
			Style.RingDetail = 1.8f;
			Style.RingColor = Jitter(FLinearColor(0.90f, 0.95f, 1.0f), 0.04f);
		}
	}

	// Who lives here, from a stream of their own (Civilization.cpp) so nothing rolled above moves: an Earth-like world
	// the style lit keeps an electric people, one it left dark may have a people before electricity, and the deserts,
	// oceans and ice worlds have their own. Their age sets the ground's glow and its colour.
	Civ = SlonkCivs::Natives(Type, Hash, Style.NightLightIntensity > 0.f);
	// Or nobody, and somebody once: a gone people's ruins, never where the world is lit.
	if (Style.NightLightIntensity <= 0.f) { SlonkCivs::Perish(Civ, Type, Genome.Strangeness, Hash); }
	// And as strange as their world is: how they build, and how big they are.
	SlonkCivs::Alienate(Civ, Genome.Strangeness, Hash);
	if (Civ.bInhabited) { Style.NightLightIntensity = Civ.GroundLights; Style.NightLightColor = Civ.LightColor; }

	// The alien layer, last: at strangeness 0 (home, the charted neighbours) it leaves the style exactly as the
	// archetype made it.
	SlonkGenome::Apply(Genome, Type, Style);
	// And over it the pigment of what grows there: the living ground's colour goes toward the one its vegetation takes
	// under its star, as far as its flora is its own. None of the way at strangeness 0, which leaves the land colours
	// exactly as the archetype made them. They are kept as they stood before it, for a flora rolled again to start from.
	LandBeforeFlora = Style.LandColor;
	Land2BeforeFlora = Style.LandColor2;
	bLandBeforeFloraSet = true;
	SlonkFlora::ApplyPigment(FloraProfile, GroundLifeOf(Type, Style.bAtmosphere), Style);
	// The landmarks that stand on it (Landmarks.h), from the genome on a stream of their own: none to strangeness 0.15;
	// what its life builds only where something lives, and the reefs only in a sea that is liquid.
	LandmarkProfile = SlonkLandmarks::Roll(Genome, Type, Hash, GroundLifeOf(Type, Style.bAtmosphere),
		Genome.Solvent != ESolvent::Magma && Genome.Solvent != ESolvent::None && Style.LavaEmissive <= 0.f, ForcedLandmarks);
	if (LandmarkProfile.Any())
	{
		// As its ground can carry them, read once from the height field as the cloud base above is (only on a world
		// that rolled any): a world all sea has nowhere to stand one, one with no sea no shallows for a reef, and one
		// with no ground near the sea's level none of what the giant shells lie on.
		const FPlanetTerrainParams P = MakeTerrainParams();
		const int32 N = 256;
		int32 Dry = 0, Low = 0;
		for (int32 i = 0; i < N; ++i)
		{
			const double Z = 1.0 - 2.0 * (i + 0.5) / N;
			const double Rxy = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
			const double Phi = i * 2.399963229728653; // Fibonacci sphere
			const FPlanetTerrainSample Sm = SlonkTerrain::Sample(P, FVector(Rxy * FMath::Cos(Phi), Rxy * FMath::Sin(Phi), Z), 2.0e6);
			Dry += Sm.bWater ? 0 : 1;
			Low += !Sm.bWater && Sm.HeightCm < 20000.0 ? 1 : 0;
		}
		SlonkLandmarks::FitToGround(LandmarkProfile, (float)Dry / N, (float)Low / N);
	}
	// A world the tides hold does not turn, keeps no rings (the tides that stopped it would have pulled them down) and
	// has no polar caps: its cap is the far side's, which the terrain's climate makes. The draws for the spin and the
	// rings above are still taken, so nothing after them moves.
	if (Genome.bTidallyLocked)
	{
		SpinDegPerSec = 0.f;
		Style.bRings = false;
		Style.IceCapStart = 2.f;
		// Its weather is laid about the star (the rising air under it), so its clouds' frame holds still with the ground.
		Style.CloudSpinDegPerSec = 0.f;
	}
	// The day it rolled, which its magnetic field is stirred by (ResolveAurora): kept apart from the spin itself, which a
	// debug command may stop (planetspin) without the world's dynamo stopping with it.
	RolledSpinDegPerSec = SpinDegPerSec;
	bSpinRolled = true;
	RollStorms(Type, Hash);
	// A giant's bands are its jets, as many as its spin and size fit between the equator and a pole (the Rhines scale):
	// the painted deck and the weather map's zones and belts both take their number from them. No draw is taken, so
	// nothing after moves.
	if ((Type == EPlanetArchetype::GasGiant || Type == EPlanetArchetype::IceGiant) && CVarWeatherCirculation.GetValueOnGameThread() != 0)
	{
		Style.BandScale = SlonkWeather::BandScaleForJets(GetCirculation().Jets);
	}
	if (Genome.Strangeness > 0.f) { UE_LOG(LogTemp, Log, TEXT("%s: %s"), *GetDisplayName(), *SlonkGenome::Describe(Genome)); }
	if (!FloraProfile.IsEarth()) { UE_LOG(LogTemp, Log, TEXT("%s: %s"), *GetDisplayName(), *SlonkFlora::Describe(FloraProfile)); }
	if (LandmarkProfile.Any()) { UE_LOG(LogTemp, Log, TEXT("%s: %s"), *GetDisplayName(), *SlonkLandmarks::Describe(LandmarkProfile)); }
}

FFloraProfile APlanetBody::FloraRolledAt(const FWorldGenome& Own, EPlanetArchetype Kind, uint32 Hash, float AtStrangeness, EStarLight Light)
{
	const float S = FMath::Clamp(AtStrangeness, 0.f, 1.f);
	const FWorldGenome G = FMath::IsNearlyEqual(S, Own.Strangeness) ? Own : SlonkGenome::Roll(Kind, S, Hash);
	return SlonkFlora::Roll(G, Kind, Hash, Light);
}

void APlanetBody::WearFloraPigment(const FFloraProfile& Flora, EPlanetArchetype Kind, const FLinearColor& BareLand, const FLinearColor& BareLand2, FPlanetStyle& S)
{
	S.LandColor = BareLand;
	S.LandColor2 = BareLand2;
	SlonkFlora::ApplyPigment(Flora, GroundLifeOf(Kind, S.bAtmosphere), S);
}

void APlanetBody::SetFloraForDebug(float AtStrangeness, EStarLight Light)
{
	// The style as the archetype resolves it first, if it has yet to be, and kept from here on (as a change of the
	// world's people keeps it): resolved again it would roll the world's own flora back over this one.
	if (bStyleFromArchetype) { ResolveStyleFromArchetype(); bStyleFromArchetype = false; }
	uint32 Hash = FloraProfile.Hash;
	if (!bLandBeforeFloraSet)
	{
		// A world whose style was set by hand never resolved one: its land colours as they stand are what a pigment
		// goes over, and its flora is rolled from its place's own hash, as a resolved world's is.
		LandBeforeFlora = Style.LandColor;
		Land2BeforeFlora = Style.LandColor2;
		bLandBeforeFloraSet = true;
		const FVector L = GetSeedLocation();
		Hash = HashCombine(HashCombine(GetTypeHash(FMath::RoundToInt64(L.X / 1000.0)), GetTypeHash(FMath::RoundToInt64(L.Y / 1000.0))), GetTypeHash(FMath::RoundToInt64(L.Z / 1000.0)));
	}
	StarLight = Light;
	FloraProfile = FloraRolledAt(Genome, ResolvedArchetype, Hash, AtStrangeness, Light);
	WearFloraPigment(FloraProfile, ResolvedArchetype, LandBeforeFlora, Land2BeforeFlora, Style);
	// The ground far and near in the new colours (the plants' palette with it), then the species, then the animals,
	// whose pigments follow the living ground's.
	for (UMaterialInstanceDynamic* M : SurfaceMIDs())
	{
		if (!M) { continue; }
		M->SetVectorParameterValue(TEXT("LandColor"), Style.LandColor);
		M->SetVectorParameterValue(TEXT("LandColor2"), Style.LandColor2);
	}
	ApplyTerrainMaterialParams();
	if (Terrain) { Terrain->SetFlora(FloraProfile); }
	ConfigureFauna();
	UE_LOG(LogTemp, Log, TEXT("%s: %s"), *GetDisplayName(), *SlonkFlora::Describe(FloraProfile));
}

TArray<UMaterialInstanceDynamic*> APlanetBody::SurfaceMIDs() const
{
	TArray<UMaterialInstanceDynamic*> Out;
	if (SurfaceMID) { Out.Add(SurfaceMID); }
	if (DetailSurfaceMID) { Out.Add(DetailSurfaceMID); }
	for (UMaterialInstanceDynamic* Mid : PatchMIDs)
	{
		if (Mid) { Out.Add(Mid); }
	}
	return Out;
}

// The cloud shell's opacity where its cover is whole: a world's own lets some of the ground show through from orbit
// (0.85), a deck world's (its style's deck from 0.8 to 1: a Venus's, a hazy moon's) none, a giant's zones the painted
// belts (0.6), and a giant with its own face only its lightning (0).
static float ShellOpacityOf(bool bGiantFace, bool bGiant, float CloudDeck)
{
	return bGiantFace ? 0.f : bGiant ? 0.6f : FMath::Lerp(0.85f, 1.f, FMath::SmoothStep(0.8f, 1.f, CloudDeck));
}

void APlanetBody::ApplyMaterials()
{
	auto EnsureMID = [this](TObjectPtr<UMaterialInstanceDynamic>& Slot, const TSoftObjectPtr<UMaterialInterface>& Source, UStaticMeshComponent* Comp, const TCHAR* DebugName, bool bLitFallback)
	{
		if (!Slot)
		{
			if (UMaterialInterface* Mat = SlonkMaterials::LoadOrFallback(Source, DebugName, bLitFallback))
			{
				Slot = UMaterialInstanceDynamic::Create(Mat, this);
			}
		}
		if (Slot && Comp->GetMaterial(0) != Slot)
		{
			Comp->SetMaterial(0, Slot);
		}
	};
	EnsureMID(SurfaceMID, SurfaceMaterial, Body, TEXT("PlanetSurface"), true);
	if (!DetailSurfaceMID)
	{
		if (UMaterialInterface* Mat = SlonkMaterials::LoadOrFallback(SurfaceMaterial, TEXT("PlanetSurfaceDetail"), true))
		{
			DetailSurfaceMID = UMaterialInstanceDynamic::Create(Mat, this);
		}
	}
	// A giant's own face, made once for a giant whose material is there (worn while slonk.Giant.Face is on: DeckMID).
	if (IsGiant() && !GiantFaceMID && !bGiantFaceMissing)
	{
		if (UMaterialInterface* Mat = GiantFaceMaterial.LoadSynchronous())
		{
			GiantFaceMID = UMaterialInstanceDynamic::Create(Mat, this);
			GiantFaceDetailMID = UMaterialInstanceDynamic::Create(Mat, this);
			// (It reads no map till one is made.)
			SetWeatherTextures();
		}
		else
		{
			bGiantFaceMissing = true;
			UE_LOG(LogTemp, Warning, TEXT("%s: no giant's face material (%s): its painted deck drawn"), *GetDisplayName(), *GiantFaceMaterial.ToString());
		}
	}
	// And its decks inside, for a giant with a face (drawn while slonk.Giant.Decks is on and the layer is: UsesGiantDecks).
	if (GiantFaceMID && !GiantDecksMID)
	{
		UMaterialInterface* Decks = GiantDecksMaterial.LoadSynchronous();
		UMaterialInterface* Map = GiantDeckMapMaterial.LoadSynchronous();
		UMaterialInterface* Flash = GiantFlashMapMaterial.LoadSynchronous();
		if (Decks && Map && Flash)
		{
			// (Its shaders made now if they are not yet, so the cloud layer never draws a fallback for it: the renderer's
			// cloud passes assert on a material that is not a volume one.)
			Decks->EnsureIsComplete();
			GiantDecksMID = UMaterialInstanceDynamic::Create(Decks, this);
			GiantDeckMapMID = UMaterialInstanceDynamic::Create(Map, this);
			GiantFlashMapMID = UMaterialInstanceDynamic::Create(Flash, this);
		}
		else { UE_LOG(LogTemp, Warning, TEXT("%s: no giant's decks materials (%s): the engine's cloud layer drawn inside"), *GetDisplayName(), *GiantDecksMaterial.ToString()); }
	}
	// Any other world with clouds: its clouds in depth, laid out as its shell lays them out (drawn while slonk.Clouds.Ours
	// is on and the layer is, once its weather's flow map is in: UsesWorldClouds).
	if (!IsGiant() && Style.bClouds && !WorldCloudsMID && !bWorldCloudsMissing)
	{
		UMaterialInterface* Layer = WorldCloudsMaterial.LoadSynchronous();
		UMaterialInterface* Map = WorldCloudMapMaterial.LoadSynchronous();
		UMaterialInterface* Flash = WorldFlashMapMaterial.LoadSynchronous();
		// (Only a volume material used with the cloud layer: else the renderer falls back to the default surface material,
		// and asserts on it. Found otherwise, none of it is made, its maps not drawn for nothing.)
		const UMaterial* LayerBase = Layer ? Layer->GetMaterial() : nullptr;
		if (Layer && (!LayerBase || LayerBase->MaterialDomain != MD_Volume || !LayerBase->GetUsageByFlag(MATUSAGE_VolumetricCloud)))
		{
			UE_LOG(LogTemp, Warning, TEXT("%s: the world clouds material is not a volume material used with the cloud layer: the engine's cloud material drawn"), *GetDisplayName());
			Layer = nullptr;
		}
		if (Layer && Map && Flash)
		{
			// (As a giant's decks: its shaders made now, so the cloud layer never draws a fallback for it.)
			Layer->EnsureIsComplete();
			WorldCloudsMID = UMaterialInstanceDynamic::Create(Layer, this);
			WorldCloudMapMID = UMaterialInstanceDynamic::Create(Map, this);
			// (The same material drawn a second time for the detail map, Pass 1, from an instance of its own.)
			WorldDetailMapMID = UMaterialInstanceDynamic::Create(Map, this);
			WorldDetailMapMID->SetScalarParameterValue(TEXT("CloudMapPass"), 1.f);
			WorldFlashMapMID = UMaterialInstanceDynamic::Create(Flash, this);
			// (The clouds' organisation's map, if its material is there: the layer is drawn without it otherwise.)
			if (UMaterialInterface* Org = WorldOrgMapMaterial.LoadSynchronous()) { WorldOrgMapMID = UMaterialInstanceDynamic::Create(Org, this); }
			else { UE_LOG(LogTemp, Warning, TEXT("%s: no world clouds organisation material (%s): the clouds in depth drawn without it"), *GetDisplayName(), *WorldOrgMapMaterial.ToString()); }
		}
		else
		{
			bWorldCloudsMissing = true;
			UE_LOG(LogTemp, Warning, TEXT("%s: no world clouds materials (%s): the engine's cloud layer drawn"), *GetDisplayName(), *WorldCloudsMaterial.ToString());
		}
	}
	if (bGiantFaceShown != UsesGiantFace())
	{
		bGiantFaceShown = UsesGiantFace();
		UpdateShellVisibility();
	}
	if (UMaterialInstanceDynamic* Deck = DeckMID(true); Deck && bDetailBuilt && DetailBody->GetMaterial(0) != Deck)
	{
		DetailBody->SetMaterial(0, Deck);
	}
	EnsureMID(CloudMID, CloudMaterial, Clouds, TEXT("PlanetClouds"), true);
	if (CloudMID && bFarBuilt && CloudsMesh->GetMaterial(0) != CloudMID)
	{
		CloudsMesh->SetMaterial(0, CloudMID);
	}
	if (UMaterialInstanceDynamic* Deck = DeckMID(false); Deck && bFarBuilt && FarBody->GetMaterial(0) != Deck)
	{
		FarBody->SetMaterial(0, Deck);
	}
	EnsureMID(AtmosphereMID, AtmosphereMaterial, Atmosphere, TEXT("PlanetAtmosphere"), false);

	const FPlanetStyle& S = Style;
	// A per-planet offset so two planets with the same style never share a coastline.
	const FVector L = GetSeedLocation();
	const FLinearColor Seed(FMath::Frac(L.X / 7.3e9) * 100.f, FMath::Frac(L.Y / 5.1e9) * 100.f, FMath::Frac(L.Z / 3.7e9) * 100.f, 0.f);

	if (!RingMID && Rings)
	{
		if (UMaterialInterface* Mat = SlonkMaterials::LoadOrFallback(RingMaterial, TEXT("PlanetRings"), false))
		{
			RingMID = UMaterialInstanceDynamic::Create(Mat, this);
		}
	}
	float SunLux = 30.f;
	if (UWorld* World = GetWorld())
	{
		TActorIterator<ADirectionalLight> LightIt(World);
		if (LightIt)
		{
			if (const UDirectionalLightComponent* LightComp = Cast<UDirectionalLightComponent>(LightIt->GetLightComponent()))
			{
				SunLux = LightComp->Intensity;
			}
		}
	}
	const float RingInner = S.bRings ? S.RingInner : 0.f;
	const float RingOuter = S.bRings ? S.RingOuter : 0.f;
	if (S.bRings)
	{
		BuildRingProfile();
	}

	for (UMaterialInstanceDynamic* Mid : SurfaceMIDs())
	{
		// Relief only on the dense meshes: on the 5k-triangle far sphere it just shows the facets.
		const bool bDetail = Mid != SurfaceMID;
		Mid->SetScalarParameterValue(TEXT("CraterScale"), S.CraterScale);
		Mid->SetScalarParameterValue(TEXT("RingInner"), RingInner);
		Mid->SetScalarParameterValue(TEXT("RingOuter"), RingOuter);
		Mid->SetScalarParameterValue(TEXT("RingSeed"), S.RingSeed);
		Mid->SetScalarParameterValue(TEXT("RingDetail"), S.RingDetail);
		Mid->SetScalarParameterValue(TEXT("RingOpacity"), S.RingOpacity);
		if (RingProfileTexture) { Mid->SetTextureParameterValue(TEXT("RingProfile"), RingProfileTexture); }
		Mid->SetScalarParameterValue(TEXT("PlanetRadiusCm"), GetRadiusCm());
		Mid->SetScalarParameterValue(TEXT("CloudScale"), S.CloudScale);
		Mid->SetScalarParameterValue(TEXT("Coverage"), S.bClouds ? S.CloudCoverage : 0.f);
		// Worlds with a ray-marched layer get the shell broken into kilometre cells near the planet, so the two
		// match at the hand-over; the giants' decks stay whole.
		Mid->SetScalarParameterValue(TEXT("CellStrength"), S.CloudThicknessKm > 0.f ? 0.85f : 0.f);
		// While the Sky Atmosphere is parked here the shell is lit by the sun through that atmosphere (the same
		// reddening toward the terminator the ray-marched layer gets); elsewhere by its own analytic sun.
		Mid->SetScalarParameterValue(TEXT("SkyLit"), bUsingSkyAtmosphere ? 1.f : 0.f);
		Mid->SetVectorParameterValue(TEXT("CloudSeedOffset"), Seed * 0.37f);
		Mid->SetScalarParameterValue(TEXT("CloudYaw"), FMath::DegreesToRadians(ShadowYawDeg));
		Mid->SetVectorParameterValue(TEXT("OceanColor"), S.OceanColor);
		Mid->SetVectorParameterValue(TEXT("LandColor"), S.LandColor);
		Mid->SetVectorParameterValue(TEXT("LandColor2"), S.LandColor2);
		Mid->SetVectorParameterValue(TEXT("MountainColor"), S.MountainColor);
		Mid->SetVectorParameterValue(TEXT("IceColor"), S.IceColor);
		Mid->SetVectorParameterValue(TEXT("SeedOffset"), Seed);
		Mid->SetScalarParameterValue(TEXT("SeaLevel"), S.SeaLevel);
		Mid->SetScalarParameterValue(TEXT("IceCapStart"), S.IceCapStart);
		Mid->SetScalarParameterValue(TEXT("NoiseScale"), S.NoiseScale);
		Mid->SetScalarParameterValue(TEXT("OceanRoughness"), S.OceanRoughness);
		Mid->SetScalarParameterValue(TEXT("LandRoughness"), S.LandRoughness);
		Mid->SetVectorParameterValue(TEXT("ShallowColor"), S.ShallowColor);
		Mid->SetScalarParameterValue(TEXT("NormalStrength"), S.NormalStrength);
		Mid->SetScalarParameterValue(TEXT("CraterStrength"), S.CraterStrength);
		Mid->SetScalarParameterValue(TEXT("MariaStrength"), S.MariaStrength);
		Mid->SetScalarParameterValue(TEXT("DetailNormalScale"), S.DetailNormalScale);
		Mid->SetScalarParameterValue(TEXT("NightLightIntensity"), GroundGlow());
		Mid->SetVectorParameterValue(TEXT("NightLightColor"), S.NightLightColor);
		Mid->SetScalarParameterValue(TEXT("LavaEmissive"), S.LavaEmissive);
		Mid->SetScalarParameterValue(TEXT("BandStrength"), S.BandStrength);
		Mid->SetScalarParameterValue(TEXT("BandScale"), S.BandScale);
		Mid->SetScalarParameterValue(TEXT("BandWarp"), S.BandWarp);
		Mid->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(CachedStarDirection.X, CachedStarDirection.Y, CachedStarDirection.Z, 0.f));
		// HeightScale is the displacement (cm) of the tallest peak: the material normalises land height to 0..1.
		Mid->SetScalarParameterValue(TEXT("HeightScale"), bDetail ? S.ReliefFraction * GetRadiusCm() : 0.f);
	}
	// A giant's face: its palette (the style's band colours: the belt, its warm edge, the dark belts, the zones, the high
	// cloud), its size, its own seed, and the rings it lies under.
	for (UMaterialInstanceDynamic* Face : GiantMIDs())
	{
		if (!Face) { continue; }
		Face->SetVectorParameterValue(TEXT("GiantBelt"), S.OceanColor);
		Face->SetVectorParameterValue(TEXT("GiantEdge"), S.ShallowColor);
		Face->SetVectorParameterValue(TEXT("GiantDark"), S.LandColor);
		Face->SetVectorParameterValue(TEXT("GiantDark2"), S.LandColor2);
		Face->SetVectorParameterValue(TEXT("GiantZone"), S.MountainColor);
		Face->SetVectorParameterValue(TEXT("GiantCloud"), S.CloudColor);
		Face->SetScalarParameterValue(TEXT("GiantRadiusKm"), RadiusKm);
		Face->SetScalarParameterValue(TEXT("GiantSeed"), GiantFaceSeed());
		Face->SetScalarParameterValue(TEXT("RingInner"), RingInner);
		Face->SetScalarParameterValue(TEXT("RingOuter"), RingOuter);
		Face->SetScalarParameterValue(TEXT("RingOpacity"), S.RingOpacity);
		if (RingProfileTexture) { Face->SetTextureParameterValue(TEXT("RingProfile"), RingProfileTexture); }
	}
	// A world's clouds in depth lie under its rings' shadow as its shell does.
	if (WorldCloudsMID)
	{
		WorldCloudsMID->SetScalarParameterValue(TEXT("RingInner"), RingInner);
		WorldCloudsMID->SetScalarParameterValue(TEXT("RingOuter"), RingOuter);
		WorldCloudsMID->SetScalarParameterValue(TEXT("RingOpacity"), S.RingOpacity);
		if (RingProfileTexture) { WorldCloudsMID->SetTextureParameterValue(TEXT("RingProfile"), RingProfileTexture); }
	}
	if (CloudMID)
	{
		// A giant's shell zones let the painted belts show through: the deck is the look, the shell its white tops. With
		// its own face, which draws its clouds and storms, the shell shows only its lightning (a flash brings its own
		// opacity).
		CloudMID->SetScalarParameterValue(TEXT("CloudOpacity"), ShellOpacityOf(bGiantFaceShown, IsGiant(), Style.CloudDeck) * CloudShellFade);
		CloudMID->SetScalarParameterValue(TEXT("ShellFullOpacity"), ShellOpacityOf(bGiantFaceShown, IsGiant(), Style.CloudDeck));
		CloudMID->SetScalarParameterValue(TEXT("ShellFade"), CloudShellFade);
		// Unlit clouds: match the radiance a white lit surface would have under the scene's sunlight (E / pi).
		CloudMID->SetScalarParameterValue(TEXT("RingInner"), RingInner);
		CloudMID->SetScalarParameterValue(TEXT("RingOuter"), RingOuter);
		CloudMID->SetScalarParameterValue(TEXT("RingSeed"), S.RingSeed);
		CloudMID->SetScalarParameterValue(TEXT("RingDetail"), S.RingDetail);
		CloudMID->SetScalarParameterValue(TEXT("RingOpacity"), S.RingOpacity);
		if (RingProfileTexture) { CloudMID->SetTextureParameterValue(TEXT("RingProfile"), RingProfileTexture); }
		// Cloud albedo ~0.75: brightness is the radiance of a white cloud top under the sun.
		CloudMID->SetScalarParameterValue(TEXT("CloudBrightness"), SunLux / PI * 0.75f);
		CloudMID->SetScalarParameterValue(TEXT("CloudNightLevel"), SunLux / PI * 0.002f);
		CloudMID->SetVectorParameterValue(TEXT("CloudDrift"), FLinearColor(S.CloudDrift, S.CloudDrift * 0.35f, 0.f, 0.f));
		CloudMID->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(CachedStarDirection.X, CachedStarDirection.Y, CachedStarDirection.Z, 0.f));
		CloudMID->SetScalarParameterValue(TEXT("Coverage"), S.CloudCoverage);
		CloudMID->SetScalarParameterValue(TEXT("CloudScale"), S.CloudScale);
		CloudMID->SetVectorParameterValue(TEXT("CloudColor"), S.CloudColor);
		CloudMID->SetVectorParameterValue(TEXT("SeedOffset"), Seed * 0.37f);
		SetWeatherTextures();
		CloudMID->SetScalarParameterValue(TEXT("WeatherStrength"), WeatherStrength);
		CloudMID->SetScalarParameterValue(TEXT("CloudDeck"), S.CloudDeck);
		// Its storms (the map's alpha), as their kind looks: the clouds tinted and the ground hidden where they are, an
		// ion storm's own glow, and lightning in storm cells about 200 km apart on an Earth (on a giant a thousand and
		// more), each flash lighting the cloud some 60 km about it as the clouds in depth's do (slonk.Clouds.FlashKm), at
		// its own times, on the night side alone (StormSun, set as the world turns: UpdateWeatherMotion).
		const FStormLook Look = GetStormLook();
		const float Sunlit = SunLux / PI * 0.75f;
		CloudMID->SetVectorParameterValue(TEXT("StormTint"), Look.Tint);
		// (Under a giant's own face, which draws its storms, the shell's only their lightning.)
		CloudMID->SetScalarParameterValue(TEXT("StormCover"), bGiantFaceShown ? 0.f : Look.Cover);
		CloudMID->SetVectorParameterValue(TEXT("StormGlow"), Look.Glow * Sunlit);
		CloudMID->SetVectorParameterValue(TEXT("LightningColor"), Look.LightningColor);
		CloudMID->SetScalarParameterValue(TEXT("LightningRate"), Look.LightningRate);
		// (The share a Venus's flashes send out through its deck to be seen from over it: the shell's alone; the clouds
		// in depth take it back out, UpdateWorldClouds.)
		CloudMID->SetScalarParameterValue(TEXT("LightningBrightness"), bGiantFaceShown ? 0.f : Look.LightningBrightness * Sunlit * ShellLightningShare());
		CloudMID->SetScalarParameterValue(TEXT("LightningScale"), FMath::Clamp(RadiusKm / 200.f, 20.f, 60.f));
		CloudMID->SetScalarParameterValue(TEXT("LightningSize"), FMath::Max(CVarCloudsFlashKm.GetValueOnGameThread(), 1.f) / FMath::Max(RadiusKm, 1.f));
		// (A giant's face draws the same flashes, on its night side, while it is worn: the shell's then dark.)
		for (UMaterialInstanceDynamic* Face : GiantMIDs())
		{
			if (!Face) { continue; }
			Face->SetVectorParameterValue(TEXT("LightningColor"), Look.LightningColor);
			Face->SetScalarParameterValue(TEXT("LightningRate"), Look.LightningRate);
			Face->SetScalarParameterValue(TEXT("LightningBrightness"), Look.LightningBrightness * Sunlit);
			Face->SetScalarParameterValue(TEXT("LightningScale"), FMath::Clamp(RadiusKm / 200.f, 20.f, 60.f));
		}
		// The shell's clouds laid along the wind (once the flow map is in): their detail about 125 km across on an Earth,
		// finer in proportion on a smaller world, and the cirrus over them (none on a giant, whose bands are its own).
		CloudMID->SetScalarParameterValue(TEXT("DetailScale"), FMath::Clamp(RadiusKm / 250.f, 8.f, 80.f));
		CloudMID->SetScalarParameterValue(TEXT("CirrusOn"), IsGiant() || bHazyMoon ? 0.f : 1.f);
	}
	if (AtmosphereMID)
	{
		// The shell has no haze colour of its own: a tinted haze is blended into its sky colour, as the near sky's
		// haze tints it, and a turned sky glows from afar as brightly as the near sky scatters, so the limb from
		// orbit and the sky inside agree.
		AtmosphereMID->SetVectorParameterValue(TEXT("AtmosphereColor"), SlonkGenome::ShellSkyColor(S));
		AtmosphereMID->SetVectorParameterValue(TEXT("SunsetColor"), S.SunsetColor);
		AtmosphereMID->SetScalarParameterValue(TEXT("AtmosphereDepth"), S.AtmosphereDepth);
		AtmosphereMID->SetScalarParameterValue(TEXT("Falloff"), S.Falloff);
		AtmosphereMID->SetScalarParameterValue(TEXT("HazePower"), S.HazePower);
		AtmosphereMID->SetScalarParameterValue(TEXT("Intensity"), S.Intensity);
		AtmosphereMID->SetScalarParameterValue(TEXT("Opacity"), S.Opacity);
		AtmosphereMID->SetScalarParameterValue(TEXT("Haze"), S.Haze);
		AtmosphereMID->SetScalarParameterValue(TEXT("SunsetStrength"), S.SunsetStrength);
		AtmosphereMID->SetScalarParameterValue(TEXT("NightFactor"), S.NightFactor);
		AtmosphereMID->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(CachedStarDirection.X, CachedStarDirection.Y, CachedStarDirection.Z, 0.f));
	}
	for (UMaterialInstanceDynamic* Mid : { CloudMID.Get(), AtmosphereMID.Get(), RingMID.Get() })
	{
		if (Mid) { Mid->SetScalarParameterValue(TEXT("SkyBehind"), SkyBehind); }
	}
	for (UMaterialInstanceDynamic* Mid : SurfaceMIDs()) { Mid->SetScalarParameterValue(TEXT("SkyBehind"), SkyBehind); }
	// (The giant's face too: from a moon with air near it, without it the giant drew as a dark cut-out in that sky.)
	for (UMaterialInstanceDynamic* Mid : { GiantFaceMID.Get(), GiantFaceDetailMID.Get() }) { if (Mid) { Mid->SetScalarParameterValue(TEXT("SkyBehind"), SkyBehind); } }
	if (RingMID)
	{
		RingMID->SetScalarParameterValue(TEXT("RingInner"), S.RingInner);
		RingMID->SetScalarParameterValue(TEXT("RingOuter"), S.RingOuter);
		RingMID->SetScalarParameterValue(TEXT("RingSeed"), S.RingSeed);
		RingMID->SetScalarParameterValue(TEXT("RingDetail"), S.RingDetail);
		RingMID->SetScalarParameterValue(TEXT("RingOpacity"), S.RingOpacity);
		RingMID->SetVectorParameterValue(TEXT("RingColor"), S.RingColor);
		if (RingProfileTexture) { RingMID->SetTextureParameterValue(TEXT("RingProfile"), RingProfileTexture); }
		// Ice particles ~0.8 albedo under the scene sun; the material does its own lighting.
		RingMID->SetScalarParameterValue(TEXT("RingBrightness"), SunLux / PI * 0.8f);
	}
	// The auroras' glow (game only, on a world that has them): its colours by height and the layer; the rest moves with
	// the clock (UpdateAurora). Its brightness is a sunlit cloud's radiance scaled, as the lightning's is: an exposure
	// set by the sunlit world would lose anything as faint as a real aurora.
	AuroraSunlit = SunLux / PI * 0.75f;
	if (Aurora.bOn && AuroraMesh && bFarBuilt)
	{
		if (!AuroraMID)
		{
			if (UMaterialInterface* Mat = AuroraMaterial.LoadSynchronous()) { AuroraMID = UMaterialInstanceDynamic::Create(Mat, this); }
			else { UE_LOG(LogTemp, Warning, TEXT("%s: no aurora material (%s): no auroras drawn"), *GetDisplayName(), *AuroraMaterial.ToString()); }
		}
		// The view from inside (from the ground under them): without its material, none from there.
		if (!AuroraSkyMID)
		{
			if (UMaterialInterface* Mat = AuroraSkyMaterial.LoadSynchronous()) { AuroraSkyMID = UMaterialInstanceDynamic::Create(Mat, this); }
			else { UE_LOG(LogTemp, Warning, TEXT("%s: no aurora material for the view from inside (%s): none seen from the ground"), *GetDisplayName(), *AuroraSkyMaterial.ToString()); }
		}
		if (AuroraMID)
		{
			UMaterialInstanceDynamic* Shown = bAuroraFromInside && AuroraSkyMID ? AuroraSkyMID.Get() : AuroraMID.Get();
			if (AuroraMesh->GetMaterial(0) != Shown) { AuroraMesh->SetMaterial(0, Shown); }
			const double R = GetRadiusCm();
			for (UMaterialInstanceDynamic* MID : { AuroraMID.Get(), AuroraSkyMID.Get() })
			{
				if (!MID) { continue; }
				MID->SetScalarParameterValue(TEXT("AuroraRadius"), (float)R);
				MID->SetScalarParameterValue(TEXT("AuroraBottom"), (float)(R + Aurora.BottomKm * 1.0e5));
				MID->SetScalarParameterValue(TEXT("AuroraTop"), (float)(R + Aurora.TopKm * 1.0e5));
				MID->SetVectorParameterValue(TEXT("AuroraLow"), Aurora.Low);
				MID->SetVectorParameterValue(TEXT("AuroraMain"), Aurora.Main);
				MID->SetVectorParameterValue(TEXT("AuroraHigh"), Aurora.High);
			}
		}
	}
	UpdateSunDirectionParams();
}

void APlanetBody::RollStorms(EPlanetArchetype Type, uint32 Hash)
{
	FRandomStream Rng(static_cast<int32>(Hash * 2654435761u + 0x5707u));
	// The natural storms of each kind of world, at strangeness 0: thunder on the temperate and ocean worlds and the
	// giants (an ice giant's few, a Venus's faint, under its deck), dust on the dry ones, ash on a lava world under its
	// clouds; none on an ice world, whose cold air holds little to build thunderheads, or under a hazy moon's smog.
	EStormKind K = EStormKind::None;
	float Amount = 0.f;
	switch (Type)
	{
	case EPlanetArchetype::Terrestrial: K = EStormKind::Thunder; Amount = Rng.FRandRange(0.45f, 0.75f); break;
	case EPlanetArchetype::Ocean: K = EStormKind::Thunder; Amount = Rng.FRandRange(0.6f, 0.9f); break;
	case EPlanetArchetype::GasGiant: K = EStormKind::Thunder; Amount = Rng.FRandRange(0.5f, 0.8f); break;
	case EPlanetArchetype::IceGiant: K = EStormKind::Thunder; Amount = Rng.FRandRange(0.15f, 0.35f); break;
	case EPlanetArchetype::Venus: K = EStormKind::Thunder; Amount = Rng.FRandRange(0.1f, 0.25f); break;
	case EPlanetArchetype::Desert: K = EStormKind::Dust; Amount = Rng.FRandRange(0.35f, 0.7f); break;
	case EPlanetArchetype::Mars: K = EStormKind::Dust; Amount = Rng.FRandRange(0.4f, 0.8f); break;
	case EPlanetArchetype::Lava: K = EStormKind::Ash; Amount = Rng.FRandRange(0.5f, 0.9f); break;
	default: Rng.FRand(); break;
	}
	// A strange world with air may have charged air instead: ion storms, more often the stranger it is (none below a
	// quarter strange), in a colour of their own.
	const float IonRoll = Rng.FRand();
	const float IonHue = Rng.FRand();
	if (Genome.Strangeness > 0.25f && Style.bAtmosphere && Style.bClouds && Type != EPlanetArchetype::GasGiant && Type != EPlanetArchetype::IceGiant
		&& IonRoll < 0.6f * Genome.Strangeness)
	{
		K = EStormKind::Ion;
		Amount = FMath::Lerp(0.4f, 0.85f, Rng.FRand());
	}
	// Violet, a cold green, rose or a hot cyan.
	static const FLinearColor IonColors[4] = { FLinearColor(0.55f, 0.32f, 1.f), FLinearColor(0.3f, 1.f, 0.6f), FLinearColor(1.f, 0.3f, 0.7f), FLinearColor(0.25f, 0.85f, 1.f) };
	IonColor = IonColors[FMath::Min((int32)(IonHue * 4.f), 3)];
	// Only a world with clouds and a weather map has anywhere to draw them.
	if (!Style.bClouds || Style.CloudThicknessKm <= 0.f) { K = EStormKind::None; Amount = 0.f; }
	if (ForcedStorms > 0)
	{
		K = (EStormKind)FMath::Min<uint8>(ForcedStorms - 1, (uint8)EStormKind::Ash);
		Amount = K == EStormKind::None ? 0.f : FMath::Max(Amount, 0.6f);
		// Storms asked for on a world without clouds (a lava world rolls them half the time) get a thin layer to be
		// drawn on, and its weather map.
		if (K != EStormKind::None && Style.bAtmosphere && (!Style.bClouds || Style.CloudThicknessKm <= 0.f))
		{
			Style.bClouds = true;
			Style.CloudCoverage = FMath::Max(Style.CloudCoverage, 0.15f);
			if (Style.CloudThicknessKm <= 0.f) { Style.CloudBaseKm = 2.f; Style.CloudThicknessKm = 6.f; }
			Style.CloudHeightFraction = (Style.CloudBaseKm + Style.CloudThicknessKm) / FMath::Max(RadiusKm, 1.f);
		}
	}
	StormKind = K;
	StormAmount = Amount;
}

float APlanetBody::ShellLightningShare() const
{
	return StormKind == EStormKind::Thunder && ResolvedArchetype == EPlanetArchetype::Venus ? 0.15f : 1.f;
}

FStormLook APlanetBody::GetStormLook() const
{
	FStormLook L = SlonkWeather::StormLook(StormKind, Style.LandColor2, IonColor);
	// A Venus's thunder, if it has any, seldom: Venus Express and Akatsuki saw few flashes or none. (Faint only from over
	// its deck, ShellLightningShare: from under or in it, a flash close by is as bright as anywhere.)
	if (StormKind == EStormKind::Thunder && ResolvedArchetype == EPlanetArchetype::Venus) { L.LightningRate *= 0.01f; }
	return L;
}

void APlanetBody::ResolveAurora()
{
	// Its star's activity (its system's star, or the companion where that is the nearer), and how far it lies from it, AU:
	// the wind on it falls with the square of it. The nearest system's star whatever its distance (a world with no system
	// at all has the Sun's), and a world with no star at all is taken to lie at 1 AU.
	double OrbitAu = 1.0;
	StarActivity = FStarActivity();
	if (UWorld* World = GetWorld())
	{
		const AActor* StarActor = Star.Get();
		if (const AStarSystem* Sys = AStarSystem::Nearest(World, GetActorLocation()))
		{
			// (A close pair's worlds go round both, the donor's: its white dwarf a hundredth of an AU off it is nearer half
			// of them for a few hours at a time, and would have given them a white dwarf's quiet.)
			const bool bPrimary = !Sys->Companion || !Sys->Star || AStarSystem::StellarKindFor(Sys->Spec) == EStellarKind::ClosePair
				|| FVector::DistSquared(Sys->Star->GetActorLocation(), GetActorLocation()) <= FVector::DistSquared(Sys->Companion->GetActorLocation(), GetActorLocation());
			StarActivity = Sys->StarActivityOf(bPrimary);
			if (!StarActor) { StarActor = bPrimary ? static_cast<const AActor*>(Sys->Star.Get()) : static_cast<const AActor*>(Sys->Companion.Get()); }
		}
		if (!StarActor)
		{
			double Best = TNumericLimits<double>::Max();
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (!It->ActorHasTag(StarTag)) { continue; }
				const double D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
				if (D < Best) { Best = D; StarActor = *It; }
			}
		}
		if (StarActor) { OrbitAu = FVector::Dist(StarActor->GetActorLocation(), GetActorLocation()) / AStarSystem::AuCm; }
	}
	if (AuroraOrbitOverride > 0.f) { OrbitAu = AuroraOrbitOverride; }
	const FMagneticField Field = SlonkAurora::FieldFor(ResolvedArchetype, RadiusKm, bSpinRolled ? RolledSpinDegPerSec : SpinDegPerSec, IsTidallyLocked(), Genome.Strangeness, StyleHash());
	Aurora = SlonkAurora::Make(Field, bAuroraStarOverride ? AuroraStarOverride : StarActivity, (float)OrbitAu, ResolvedArchetype, Style.bAtmosphere, Genome.Strangeness,
		IonColor, Style.AtmosphereScaleHeightKm, StyleHash() ^ 0xA0C5u);
	Aurora.WindScale = AuroraWindScale;
	Aurora.KickTime = AuroraKickTime;
	Aurora.KickStrength = AuroraKickStrength;
	// The layer inside the far atmosphere shell, and over the clouds.
	const float ShellKm = Style.AtmosphereDepth * RadiusKm;
	if (ShellKm > 1.f) { Aurora.TopKm = FMath::Min(Aurora.TopKm, 0.9f * ShellKm); }
	// (Never above the top, whatever a hand-made style's clouds.)
	Aurora.BottomKm = FMath::Min(FMath::Max(Aurora.BottomKm, Style.CloudHeightFraction * RadiusKm * 1.5f), 0.4f * Aurora.TopKm);
	if (AuroraMesh) { AuroraMesh->SetRelativeScale3D(FVector(MeshUnitRadius * (1.0 + Aurora.TopKm / FMath::Max(RadiusKm, 1.f)))); }
	if (!Aurora.bOn && AuroraMesh && AuroraMesh->IsVisible()) { AuroraMesh->SetVisibility(false); }
	const FString Line = SlonkAurora::Describe(Aurora, WeatherNow());
	if (GetWorld() && GetWorld()->IsGameWorld() && Line != AuroraLogLine)
	{
		AuroraLogLine = Line;
		UE_LOG(LogTemp, Log, TEXT("%s: auroras: %s"), *GetDisplayName(), *Line);
	}
}

FAuroraNow APlanetBody::GetAuroraNow() const
{
	return SlonkAurora::At(Aurora, WeatherNow(), GetStarStorm());
}

void APlanetBody::GetStorms(TArray<FWorldStorm>& Out) const
{
	const double Now = SlonkSpaceWeather::Now(this);
	SlonkSpaceWeather::StormsFor(Aurora.Star, -CachedStarDirection, Aurora.OrbitAu, Now, Out);
	if (SentStorm.Strength > 0.f && SentStorm.ArrivesS + SentStorm.LastsS > Now)
	{
		Out.RemoveAll([this](const FWorldStorm& S) { return FMath::Abs(S.ArrivesS - SentStorm.ArrivesS) < 60.0; });
		Out.Add(SentStorm);
		Out.Sort([](const FWorldStorm& A, const FWorldStorm& B) { return A.ArrivesS < B.ArrivesS; });
	}
}

float APlanetBody::GetStarStorm() const
{
	TArray<FWorldStorm> Storms;
	GetStorms(Storms);
	return SlonkSpaceWeather::StrengthNow(Storms, SlonkSpaceWeather::Now(this));
}

FVector APlanetBody::GetMagneticAxisWorld() const
{
	return GetActorTransform().TransformVectorNoScale(Aurora.Field.Axis).GetSafeNormal();
}

FVector APlanetBody::GetMagneticCentreWorld() const
{
	return GetActorLocation() + GetActorTransform().TransformVectorNoScale(Aurora.Field.Offset) * GetRadiusCm();
}

void APlanetBody::SetAuroraWindScale(float Scale)
{
	AuroraWindScale = FMath::Max(Scale, 0.f);
	Aurora.WindScale = AuroraWindScale;
	UE_LOG(LogTemp, Log, TEXT("%s: auroras: %s"), *GetDisplayName(), *SlonkAurora::Describe(Aurora, WeatherNow()));
	// An ion storm's ring lies on the ovals as the weather map was made: made again, it follows them.
	if (StormKind == EStormKind::Ion && bWeatherRequested) { RemakeWeather(); }
}

void APlanetBody::SetAuroraStarForDebug(const FStarActivity& StarAct, float OrbitAu)
{
	bAuroraStarOverride = true;
	AuroraStarOverride = StarAct;
	AuroraOrbitOverride = OrbitAu;
	AuroraLogLine.Reset();
	ResolveAurora();
	ApplyMaterials();
	if (StormKind == EStormKind::Ion && bWeatherRequested) { RemakeWeather(); }
}

void APlanetBody::KickSubstormForDebug(float Strength)
{
	AuroraKickTime = WeatherNow();
	AuroraKickStrength = FMath::Clamp(Strength, 0.f, 1.f);
	Aurora.KickTime = AuroraKickTime;
	Aurora.KickStrength = AuroraKickStrength;
}

void APlanetBody::UpdateAurora(float DeltaTime)
{
	if (!AuroraMesh) { return; }
	const bool bShow = ShowsAurora() && !bBeyondHorizon;
	if (AuroraMesh->IsVisible() != bShow) { AuroraMesh->SetVisibility(bShow); }
	// (Kept moving out of sight too while a view from close by is awaited: a wormhole's far stage draws it from there.)
	FVector Awaited = FVector::ZeroVector;
	if (!bShow && !(ShowsAurora() && AwaitedViewFor(Awaited))) { return; }
	// Seen from inside the top of their layer (from the ground under them), with the material that draws them from there,
	// changed over at the sphere itself: each draws nothing from the other's side (M_PlanetAuroraSky from outside it, the
	// one-sided M_PlanetAurora from under its faces, which lie up to a km or so inside it). (From the awaited view's place
	// while it is awaited.)
	FVector ViewLoc = Awaited; FRotator ViewRot;
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (PC && bShow) { PC->GetPlayerViewPoint(ViewLoc, ViewRot); }
	if (PC || !bShow)
	{
		const double TopCm = GetRadiusCm() + Aurora.TopKm * 1.0e5;
		const double FromCentre = FVector::Dist(ViewLoc, GetActorLocation());
		bAuroraFromInside = FromCentre < TopCm;
	}
	UMaterialInstanceDynamic* Shown = bAuroraFromInside && AuroraSkyMID ? AuroraSkyMID.Get() : AuroraMID.Get();
	if (AuroraMesh->GetMaterial(0) != Shown) { AuroraMesh->SetMaterial(0, Shown); }
	const FAuroraNow N = GetAuroraNow();
	// The folds and the rays move with the clock, but at no more than 30 times real time: at the clock's fastest they
	// would turn to flicker (the ovals and the substorms keep the clock's own time).
	const float Dt = FMath::Min(UGameClockSubsystem::Sim(this, DeltaTime), DeltaTime * 30.f);
	static const double Rates[7] = { 2.0 * PI / 1500.0, -2.0 * PI / 2300.0, 2.0 * PI / 700.0, 2.0 * PI / 900.0, -2.0 * PI / 1300.0, 2.0 * PI / 240.0, 2.0 * PI / 90.0 };
	for (int32 i = 0; i < 7; ++i) { AuroraPhase[i] = FMath::Fmod(AuroraPhase[i] + Rates[i] * Dt, 2.0 * PI); }
	const FVector Axis = GetMagneticAxisWorld();
	const FVector Off = GetActorTransform().TransformVectorNoScale(Aurora.Field.Offset) * GetRadiusCm();
	const float Bright = N.Brightness * AuroraSunlit * CVarAuroraGain.GetValueOnGameThread();
	for (UMaterialInstanceDynamic* MID : { AuroraMID.Get(), AuroraSkyMID.Get() })
	{
		if (!MID) { continue; }
		MID->SetVectorParameterValue(TEXT("AuroraAxis"), FLinearColor(Axis.X, Axis.Y, Axis.Z, 0.f));
		MID->SetVectorParameterValue(TEXT("AuroraOffset"), FLinearColor(Off.X, Off.Y, Off.Z, 0.f));
		MID->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(CachedStarDirection.X, CachedStarDirection.Y, CachedStarDirection.Z, 0.f));
		MID->SetVectorParameterValue(TEXT("AuroraOvalA"), FLinearColor(N.ColatDay, N.ColatNight, N.WidthDay, 0.f));
		// (From the ground, as bright as slonk.Aurora.SkyGain has it beside the view from orbit; from there a storm's arcs, drawn
		// some 50 km wide, would burn out to white bands, and are held back.)
		MID->SetVectorParameterValue(TEXT("AuroraOvalB"), FLinearColor(N.WidthNight, Bright * (MID == AuroraSkyMID ? CVarAuroraSkyGain.GetValueOnGameThread() : 1.f - 0.55f * N.Storm), N.Substorm, 0.f));
		MID->SetScalarParameterValue(TEXT("AuroraSubstormAge"), N.SubstormAge);
		MID->SetScalarParameterValue(TEXT("AuroraStorm"), N.Storm);
		// (A storm's particles are many and most of them slow, and stop high in the air: the top's colour, on an Earth the red
		// over the green, seldom seen else, outshines the main line, and nitrogen's blue up there turns it to rose.)
		// (From orbit, looking down through both, less of it: there it is the band toward the equator that is red.)
		const bool bUnder = MID == AuroraSkyMID;
		const FLinearColor Rose(Aurora.High.R, 0.7f * Aurora.High.G, FMath::Max(Aurora.High.B, (bUnder ? 0.35f : 0.18f) * Aurora.High.R));
		MID->SetVectorParameterValue(TEXT("AuroraHigh"), FMath::Lerp(Aurora.High, Rose, N.Storm) * (1.f + (bUnder ? 2.6f : 1.2f) * N.Storm));
		MID->SetVectorParameterValue(TEXT("AuroraPhaseA"), FLinearColor((float)AuroraPhase[0], (float)AuroraPhase[1], (float)AuroraPhase[2], 0.f));
		MID->SetVectorParameterValue(TEXT("AuroraPhaseB"), FLinearColor((float)AuroraPhase[3], (float)AuroraPhase[4], (float)AuroraPhase[5], 0.f));
		MID->SetScalarParameterValue(TEXT("AuroraPhaseC"), (float)AuroraPhase[6]);
	}
}

FVector APlanetBody::FieldSeedAt(const FVector& L) { return FVector(FMath::Frac(L.X / 7.3e9) * 100.0, FMath::Frac(L.Y / 5.1e9) * 100.0, FMath::Frac(L.Z / 3.7e9) * 100.0); }

void APlanetBody::UpdatePlumes()
{
	if (Style.Plumes <= 0.f)
	{
		if (Plumes) { Plumes->Suspend(); }
		return;
	}
	const UWorld* World = GetWorld();
	const APlayerController* PC = World && World->IsGameWorld() ? World->GetFirstPlayerController() : nullptr;
	if (!PC || bBeyondHorizon || !Body) { return; }
	if (!Plumes)
	{
		Plumes = NewObject<UPlanetPlumesComponent>(this, TEXT("Plumes"));
		Plumes->RegisterComponent();
	}
	if (!Plumes->IsFor(FieldSeedAt(GetSeedLocation()), GetRadiusCm(), Style.Plumes)) { Plumes->SetMoon(MakeTerrainParams(), GetSurfaceGravityCmS2(), GetDisplayName()); }
	FVector ViewLoc; FRotator ViewRot;
	PC->GetPlayerViewPoint(ViewLoc, ViewRot);
	Plumes->UpdateView(ViewLoc, GetStarDirection(), AuroraSunlit, PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : 90.0);
}

FPlanetCirculation APlanetBody::GetCirculation() const
{
	FCirculationInput In;
	In.RadiusKm = RadiusKm;
	In.SpinDegPerSec = SpinDegPerSec;
	In.ScaleHeightKm = Style.AtmosphereScaleHeightKm;
	In.bGiant = IsGiant();
	In.bIceGiant = ResolvedArchetype == EPlanetArchetype::IceGiant;
	In.bLocked = IsTidallyLocked();
	In.StarBearing = StarBearing;
	// Tropical cyclones over the temperate worlds' and the ocean worlds' seas (whatever they are of), unless the genome
	// runs the world cold; an ice world's are frozen over.
	const bool bSeas = Genome.Solvent != ESolvent::Magma && Genome.Solvent != ESolvent::None && Style.SeaLevel > 0.3f;
	In.bWarmSeas = bSeas && (ResolvedArchetype == EPlanetArchetype::Terrestrial || ResolvedArchetype == EPlanetArchetype::Ocean) && Genome.WarmthN > -0.06f;
	In.Moisture = ResolvedArchetype == EPlanetArchetype::Ocean ? 0.8f : 0.5f;
	return SlonkWeather::Circulate(In);
}

bool APlanetBody::SetWeatherView(EWeatherView View)
{
	WeatherView = View;
	// (A giant's shell, hidden under its face, shown again for the view.)
	if (bGiantFaceShown) { UpdateShellVisibility(); }
	if (View == EWeatherView::Off)
	{
		if (CloudMID) { CloudMID->SetScalarParameterValue(TEXT("DebugView"), 0.f); }
		return true;
	}
	if (!bWeatherRequested) { return false; }
	// (One task at a time: a view asked for while one is drawn is drawn when it is done.)
	if (WeatherDebugFuture.IsValid()) { return true; }
	// The map shown now made again from its spec (the same spec makes the same map, at the same time) with what it was
	// made from, and the view drawn from them, on a pool thread; the shell carries it on with the map.
	FPlanetWeatherSpec Spec = WeatherSpec;
	WeatherDebugTaskView = View;
	WeatherDebugTaskGeneration = WeatherMapGeneration;
	const int32 W = WeatherW, H = WeatherH;
	const float Coverage = Style.CloudCoverage, Deck = Style.CloudDeck;
	const SlonkWeather::FCoverCascade Cascade = CoverCascade();
	WeatherDebugPixels = MakeShared<TArray<FColor>, ESPMode::ThreadSafe>();
	TSharedPtr<TArray<FColor>, ESPMode::ThreadSafe> Px = WeatherDebugPixels;
	WeatherDebugFuture = Async(EAsyncExecution::ThreadPool, [Spec, W, H, Coverage, Deck, Cascade, View, Px]()
	{
		TArray<FColor> Map, Flow;
		FWeatherDebugLayers Layers;
		Layers.bRock = View == EWeatherView::Rock || View == EWeatherView::Erosion || View == EWeatherView::Rivers;
		SlonkWeather::Generate(Spec, W, H, Map, &Flow, &Layers);
		SlonkWeather::DebugImage(View, Spec.Storms, W, H, Map, Flow, Layers, Coverage, *Px, Deck, &Cascade);
	});
	return true;
}

TArray<FWeatherStorm> APlanetBody::GetWeatherStorms() const
{
	if (!bWeatherRequested) { return TArray<FWeatherStorm>(); }
	// As the map shown now placed them (its tropical cyclones born over its sea), carried on since by the drift as the
	// materials carry the map.
	TArray<FWeatherStorm> Out = SlonkWeather::Storms(WeatherSpec);
	const float Advect = GetWeatherAdvect();
	for (FWeatherStorm& S : Out) { S.Centre = SlonkWeather::Drifted(WeatherSpec, S.Centre, Advect); }
	return Out;
}

FTransform APlanetBody::GetWeatherFrame() const
{
	return FTransform(FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(-WeatherSpec.GroundYawDeg))) * GetCloudFrame();
}

double APlanetBody::WeatherNow() const
{
	if (UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this)) { return Clock->GetSeconds(); }
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

bool APlanetBody::IsWeatherMoving() const
{
	return bWeatherRequested && WeatherSpec.Circulation.WindRate > 0.f;
}

float APlanetBody::GetWeatherAdvect() const
{
	return WeatherMap && IsWeatherMoving() ? (float)(WeatherSpec.Circulation.WindRate * FMath::Max(WeatherNow() - WeatherMapTime, 0.0)) : 0.f;
}

UTexture2D* APlanetBody::GetNoWeatherMap()
{
	// A texel of no storms, no ovals and no drift, read in place of a map while there is none (a giant wears its face
	// before its map is made, and after it is dropped), so no instance keeps a dropped map from being freed.
	if (!WeatherNoMap)
	{
		WeatherNoMap = UTexture2D::CreateTransient(1, 1, PF_B8G8R8A8);
		if (WeatherNoMap)
		{
			// (R and G carry the drift's 16 bits, 0.5 none; B and A no type, no ovals.)
			const FColor Texel(128, 128, 0, 0);
			FTexture2DMipMap& Mip = WeatherNoMap->GetPlatformData()->Mips[0];
			FMemory::Memcpy(Mip.BulkData.Lock(LOCK_READ_WRITE), &Texel, sizeof(FColor));
			Mip.BulkData.Unlock();
			WeatherNoMap->SRGB = false;
			WeatherNoMap->UpdateResource();
		}
	}
	return WeatherNoMap;
}

void APlanetBody::SetWeatherTextures()
{
	// A giant's face reads the map as the shell does; with none, the texel of no weather.
	UTexture2D* NoMap = GiantMIDs().Num() > 0 ? GetNoWeatherMap() : nullptr;
	for (UMaterialInstanceDynamic* Face : GiantMIDs())
	{
		if (!Face) { continue; }
		UTexture* Map = WeatherMap ? static_cast<UTexture*>(WeatherMap.Get()) : static_cast<UTexture*>(NoMap);
		UTexture* Prev = WeatherMap ? static_cast<UTexture*>(WeatherMapPrev ? WeatherMapPrev.Get() : WeatherMap.Get()) : Map;
		UTexture* Drift = WeatherMap && WeatherDriftMap ? static_cast<UTexture*>(WeatherDriftMap.Get()) : static_cast<UTexture*>(NoMap);
		Face->SetTextureParameterValue(TEXT("WeatherMap"), Map);
		Face->SetTextureParameterValue(TEXT("WeatherMapPrev"), Prev);
		Face->SetTextureParameterValue(TEXT("WeatherDrift"), Drift);
	}
	if (!CloudMID) { return; }
	CloudMID->SetTextureParameterValue(TEXT("WeatherMap"), WeatherMap);
	CloudMID->SetTextureParameterValue(TEXT("WeatherFlow"), WeatherFlowMap);
	CloudMID->SetTextureParameterValue(TEXT("WeatherMapPrev"), WeatherMapPrev ? WeatherMapPrev.Get() : WeatherMap.Get());
	CloudMID->SetTextureParameterValue(TEXT("WeatherFlowPrev"), WeatherFlowPrev ? WeatherFlowPrev.Get() : WeatherFlowMap.Get());
	CloudMID->SetTextureParameterValue(TEXT("WeatherDrift"), WeatherDriftMap);
	// What the ground holds in place, laid back over its ground as the map is carried on (none before the first map).
	CloudMID->SetTextureParameterValue(TEXT("WeatherGround"), WeatherGround);
	CloudMID->SetTextureParameterValue(TEXT("WeatherGroundPrev"), WeatherGroundPrev ? WeatherGroundPrev.Get() : WeatherGround.Get());
	// (Off with no ground layer, or with weather that does not move, where it would lay back nothing: the materials skip it.)
	CloudMID->SetScalarParameterValue(TEXT("WeatherGroundOn"), WeatherGround && IsWeatherMoving() ? 1.f : 0.f);
}

float APlanetBody::WindSpeedAt(const FVector& WasDir) const
{
	// The flow map's speed (its B times 1.6, to 1) where the map was carried from, as the shell reads it; a middling wind
	// with no flow map.
	FLinearColor Fw(0.5f, 0.5f, 0.3125f, 0.f);
	if (WeatherFlowImage.IsValid() && WeatherFlowImage->IsValid())
	{
		SlonkWeather::SampleAll(WeatherFlowImage->Pixels(), WeatherFlowImage->W, WeatherFlowImage->H, WasDir, Fw);
	}
	return FMath::Clamp(Fw.B * 1.6f, 0.f, 1.f);
}

SlonkWeather::FCoverCascade APlanetBody::CoverCascade() const
{
	SlonkWeather::FCoverCascade C;
	C.bOn = !IsGiant() && CVarCloudsCover.GetValueOnGameThread() != 0;
	// (A thunderstorm's cover is a sheet's, its anvils and shield large; a dust, ash or ion storm in the map's alpha is
	// not cloud of its kind.)
	C.StormSheet = StormKind == EStormKind::Thunder ? FMath::Clamp(CVarCloudsCoverStormSheet.GetValueOnGameThread(), 0.f, 1.f) : 0.f;
	C.Fill = FMath::Clamp(CVarCloudsCoverFill.GetValueOnGameThread(), 0.05f, 1.f);
	C.Coverage = Style.CloudCoverage;
	C.Kappa = FMath::Max(CVarCloudsCoverKappa.GetValueOnGameThread(), 0.f);
	C.HeapSpread = FMath::Max(CVarCloudsCoverHeapSpread.GetValueOnGameThread(), 0.005f);
	C.SheetSpread = FMath::Max(CVarCloudsCoverSheetSpread.GetValueOnGameThread(), 0.005f);
	C.HeapDetail = FMath::Max(CVarCloudsCoverHeapDetail.GetValueOnGameThread(), 0.f);
	C.SheetDetail = FMath::Max(CVarCloudsCoverSheetDetail.GetValueOnGameThread(), 0.f);
	// The bias: as set, or so the world keeps the shell's own mean cover over its weather map (worked out again when what
	// it depends on changes: the map's coarse mip is steady from one making to the next).
	const float Set = CVarCloudsCoverBias.GetValueOnGameThread();
	if (Set >= 0.f) { C.Bias = Set; return C; }
	const TArray<float, TInlineAllocator<8>> Key = { Style.CloudCoverage, Style.CloudDeck, C.HeapSpread, C.SheetSpread, C.HeapDetail, C.SheetDetail, C.StormSheet };
	if (C.bOn && WeatherImage.IsValid() && WeatherImage->IsValid() && (!bCoverBiasKnown || Key != CoverBiasKey))
	{
		const int32 Lv = FMath::Min(2, WeatherImage->Mips.Num() - 1);
		CoverBiasNow = SlonkWeather::CoverBiasFor(WeatherImage->Mips[Lv], FMath::Max(WeatherImage->W >> Lv, 1), FMath::Max(WeatherImage->H >> Lv, 1),
			Style.CloudCoverage, Style.CloudDeck, C);
		CoverBiasKey = Key;
		bCoverBiasKnown = true;
		UE_LOG(LogTemp, Log, TEXT("%s: the cover's cascade reads the shell's field about %.3f (the shell's own mean cover kept)"), *GetDisplayName(), CoverBiasNow);
	}
	C.Bias = CoverBiasNow;
	return C;
}

void APlanetBody::UpdateWeatherMotion()
{
	if (!CloudMID) { return; }
	const bool bMoving = WeatherMap && IsWeatherMoving();
	const double Rate = WeatherSpec.Circulation.WindRate;
	const double Now = WeatherNow();
	CloudMID->SetScalarParameterValue(TEXT("WeatherAdvect"), bMoving ? (float)(Rate * FMath::Max(Now - WeatherMapTime, 0.0)) : 0.f);
	CloudMID->SetScalarParameterValue(TEXT("WeatherAdvectPrev"), bMoving ? (float)(Rate * FMath::Max(Now - WeatherPrevTime, 0.0)) : 0.f);
	CloudMID->SetScalarParameterValue(TEXT("WeatherBlend"), WeatherBlend);
	// The sun in the shell's own frame as the world turns, which its lightning is gated by: the night side's alone.
	const FVector SunInShell = GetCloudFrame().InverseTransformVectorNoScale(GetStarDirection());
	CloudMID->SetVectorParameterValue(TEXT("StormSun"), FLinearColor(SunInShell.X, SunInShell.Y, SunInShell.Z, 0.f));
	// Its terminator's colour (Terminator.ush): the air and haze over its tops at the sun's slant, the shell's fixed sunset
	// tint set to its own colour while it is on (so the tint does nothing), the shell's and the clouds in depth's alike.
	{
		const SlonkWeather::FTerminatorAir Air = GetTerminatorAir();
		const auto V = [](const FVector& A) { return FLinearColor((float)A.X, (float)A.Y, (float)A.Z, 0.f); };
		CloudMID->SetScalarParameterValue(TEXT("TermOn"), Air.bOn ? 1.f : 0.f);
		CloudMID->SetVectorParameterValue(TEXT("TermTau"), V(Air.Tau));
		CloudMID->SetVectorParameterValue(TEXT("TermH"), V(Air.H));
		CloudMID->SetVectorParameterValue(TEXT("TermR"), V(Air.R));
		CloudMID->SetVectorParameterValue(TEXT("TermO3"), V(Air.O3));
		CloudMID->SetVectorParameterValue(TEXT("CloudSunsetColor"), Air.bOn ? Style.CloudColor : FLinearColor(1.f, 0.6f, 0.35f, 1.f));
	}
	// A deck world's face from orbit (DeckFace.ush; SlonkWeather::DeckFaceParams), its waves riding its deck: the shell's,
	// and the clouds in depth's (copied to theirs with the weather's parameters).
	{
		const float Strength = Style.bClouds && !IsGiant() ? FMath::SmoothStep(0.8f, 1.f, Style.CloudDeck) * FMath::Max(CVarCloudsDeckFace.GetValueOnGameThread(), 0.f) : 0.f;
		FVector Face, Wave, Mode;
		SlonkWeather::DeckFaceParams(ResolvedArchetype == EPlanetArchetype::Venus, WeatherSpec, Strength, Now, SunInShell, Face, Wave, Mode);
		const auto V = [](const FVector& A) { return FLinearColor((float)A.X, (float)A.Y, (float)A.Z, 0.f); };
		CloudMID->SetVectorParameterValue(TEXT("DeckFace"), V(Face));
		CloudMID->SetVectorParameterValue(TEXT("DeckWave"), V(Wave));
		CloudMID->SetVectorParameterValue(TEXT("DeckMode"), V(Mode));
	}
	// The fine detail the shell draws over the map's clouds drifts with them, in two phases crossfaded as the layers
	// of the map's noise are, but each living only a few hours on an Earth (it is fine, so its shear and how far it goes
	// before it fades must stay small); each phase born again at a fresh place in the detail's volume.
	// (Phases of a life Life, the seeds of the k-th pair from SeedBase.)
	auto Phases = [Rate, Now](double Life, int32 SeedBase, FLinearColor& OutAdv, FLinearColor& OutSeed0, FLinearColor& OutSeed1)
	{
		FLinearColor* Seeds[2] = { &OutSeed0, &OutSeed1 };
		float A[2] = { 0.f, 0.f }, Wt[2] = { 1.f, 0.f };
		for (int32 k = 0; k < 2; ++k)
		{
			const double Clock = Now / Life + 0.5 * k;
			const double Cycle = FMath::FloorToDouble(Clock);
			const double F = Clock - Cycle;
			A[k] = (float)(Rate * F * Life);
			Wt[k] = (float)(1.0 - FMath::Abs(2.0 * F - 1.0));
			const FVector S = SlonkWeather::DetailSeed((int64)Cycle, SeedBase + k);
			*Seeds[k] = FLinearColor((float)S.X, (float)S.Y, (float)S.Z, 0.f);
		}
		OutAdv = FLinearColor(A[0], A[1], Wt[1], 0.f);
	};
	FLinearColor Adv(0.f, 0.f, 0.f, 0.f), Seed0(0.f, 0.f, 0.f, 0.f), Seed1(0.f, 0.f, 0.f, 0.f);
	if (bMoving && Rate > 0.0) { Phases(0.04 / Rate, 0, Adv, Seed0, Seed1); }
	CloudMID->SetVectorParameterValue(TEXT("DetailAdvect"), Adv);
	CloudMID->SetVectorParameterValue(TEXT("DetailSeed0"), Seed0);
	CloudMID->SetVectorParameterValue(TEXT("DetailSeed1"), Seed1);
	// The cover's cascade, as the shell and the clouds in depth's cloud map read it (CloudCover.ush).
	const SlonkWeather::FCoverCascade Cc = CoverCascade();
	CloudMID->SetVectorParameterValue(TEXT("CoverA"), FLinearColor(Cc.bOn ? 1.f : 0.f, Cc.StormSheet, Cc.Fill, 0.f));
	CloudMID->SetVectorParameterValue(TEXT("CoverBias"), FLinearColor(Cc.Bias, Cc.Coverage, Cc.Kappa, 0.f));
	CloudMID->SetVectorParameterValue(TEXT("CoverShareH"), FLinearColor(Cc.HeapSpread, Cc.HeapDetail, 0.f, 0.f));
	CloudMID->SetVectorParameterValue(TEXT("CoverShareS"), FLinearColor(Cc.SheetSpread, Cc.SheetDetail, 0.f, 0.f));
	CloudMID->SetVectorParameterValue(TEXT("CoverDetail"), FLinearColor(Cc.M1, Cc.M2, Cc.DetailSpread, 0.f));
	// And a giant's face, carried on alike: its phases running before its first map too (from the circulation laid out
	// for it), so its detail does not jump as the map comes in; its low warp (what scallops the bands' edges) in phases
	// of its own ten times as long-lived (crossfaded as often as the fine detail, the edges melted and formed again every
	// few seconds of a time-lapse).
	const bool bFaceMoving = WeatherMap ? bMoving : Rate > 0.0;
	FLinearColor FaceAdv = Adv, FaceSeed0 = Seed0, FaceSeed1 = Seed1, WarpAdv(0.f, 0.f, 0.f, 0.f), WarpSeed0(0.f, 0.f, 0.f, 0.f), WarpSeed1(0.f, 0.f, 0.f, 0.f);
	if (bFaceMoving && Rate > 0.0)
	{
		Phases(0.04 / Rate, 0, FaceAdv, FaceSeed0, FaceSeed1);
		Phases(0.4 / Rate, 2, WarpAdv, WarpSeed0, WarpSeed1);
	}
	for (UMaterialInstanceDynamic* Face : GiantMIDs())
	{
		if (!Face) { continue; }
		Face->SetScalarParameterValue(TEXT("WeatherAdvect"), bMoving ? (float)(Rate * FMath::Max(Now - WeatherMapTime, 0.0)) : 0.f);
		Face->SetScalarParameterValue(TEXT("WeatherAdvectPrev"), bMoving ? (float)(Rate * FMath::Max(Now - WeatherPrevTime, 0.0)) : 0.f);
		Face->SetScalarParameterValue(TEXT("WeatherBlend"), WeatherBlend);
		Face->SetVectorParameterValue(TEXT("DetailAdvect"), FaceAdv);
		Face->SetVectorParameterValue(TEXT("DetailSeed0"), FaceSeed0);
		Face->SetVectorParameterValue(TEXT("DetailSeed1"), FaceSeed1);
		Face->SetVectorParameterValue(TEXT("WarpAdvect"), WarpAdv);
		Face->SetVectorParameterValue(TEXT("WarpSeed0"), WarpSeed0);
		Face->SetVectorParameterValue(TEXT("WarpSeed1"), WarpSeed1);
	}
}

TArray<UMaterialInstanceDynamic*> APlanetBody::GiantMIDs() const
{
	TArray<UMaterialInstanceDynamic*> Out;
	for (UMaterialInstanceDynamic* M : { GiantFaceMID.Get(), GiantFaceDetailMID.Get(), GiantDecksMID.Get(), GiantDeckMapMID.Get(), GiantFlashMapMID.Get() })
	{
		if (M) { Out.Add(M); }
	}
	return Out;
}

bool APlanetBody::UsesGiantDecks() const
{
	// (With its map: the face is worn before it, but the decks are drawn only near, long after it is made.)
	return UsesGiantFace() && WeatherMap && GiantDecksMID && GiantDeckMapMID && GiantFlashMapMID && CVarGiantDecks.GetValueOnGameThread() != 0;
}

UMaterialInterface* APlanetBody::GetGiantDecksMaterial() const
{
	if (!UsesGiantDecks()) { return nullptr; }
	// Only a volume material used with the cloud layer (else the renderer falls back to the default surface material,
	// and asserts on it); its shaders made when its instance was (UMaterialInterface::EnsureIsComplete).
	const UMaterial* Base = GiantDecksMID->GetMaterial();
	if (!Base || Base->MaterialDomain != MD_Volume || !Base->GetUsageByFlag(MATUSAGE_VolumetricCloud))
	{
		static bool bWarned = false;
		if (!bWarned)
		{
			bWarned = true;
			UE_LOG(LogTemp, Warning, TEXT("%s: the giant's decks material is not a volume material used with the cloud layer: the engine's cloud material drawn"), *GetDisplayName());
		}
		return nullptr;
	}
	return GiantDecksMID.Get();
}

float APlanetBody::GiantFaceSeed() const
{
	// (The planet's material seed, ApplyMaterials': its first two parts; where it was first placed, GetSeedLocation's.)
	const FVector L = bSeedLocationSet ? SeedLocation : GetActorLocation();
	return FMath::Frac(L.X / 7.3e9) * 100.f + 0.37f * FMath::Frac(L.Y / 5.1e9) * 100.f;
}

void APlanetBody::GiantColumnAt(const FVector& WorldPos, bool& bOutZone, float& OutInner, float& OutTop) const
{
	// The face's band coordinate (Giant.ush's SlonkGiantDeckHeight) at the place, in the cloud shell's frame: the latitude
	// at the map's band scale, its widths varied by the same slow wave, without the warp and the turbulence.
	const FVector Here = GetCloudFrame().InverseTransformVectorNoScale((WorldPos - GetActorLocation()).GetSafeNormal());
	const double Lat = FMath::Asin(FMath::Clamp(Here.Z, -1.0, 1.0));
	const double NB = FMath::Max((double)Style.BandScale * 0.45, 4.0);
	const double Seed = GiantFaceSeed();
	const double Y0 = Lat * NB / UE_DOUBLE_PI;
	const double Y = Y0 + 0.3 * FMath::Sin(Y0 * 1.047 + Seed * 3.1) + 0.12 * FMath::Sin(Y0 * 2.36 + Seed * 5.7);
	const double Bi = FMath::FloorToDouble(Y), F = Y - Bi;
	bOutZone = FMath::Frac(Bi * 0.5) < 0.25;
	OutInner = (float)FMath::Min(F, 1.0 - F);
	// (SlonkGiantHash, as the GPU has it: of the band's index and the seed as floats.)
	const float Hash = GiantBandHash((float)Bi + 0.37f, GiantFaceSeed() * 1.7f);
	float Top = bOutZone ? 0.62f : 0.08f + 0.32f * FMath::Clamp(0.45f - 0.7f * Hash, 0.f, 1.f);
	// The map's ovals (its G in a giant's map) domes in the belts, its thunderstorms towers over all.
	const SlonkPrecip::FSkyOver Sky = SkyOver(WorldPos);
	if (!bOutZone) { Top = FMath::Max(Top, FMath::Lerp(Top, 0.7f, FMath::SmoothStep(0.3f, 1.f, Sky.Cells) * FMath::SmoothStep(0.08f, 0.2f, OutInner))); }
	const float St = FMath::SmoothStep(0.05f, 0.95f, Sky.Storm);
	// (SlonkGiantStormHeight with the turbulence at its mean.)
	Top = FMath::Max(Top, St * FMath::SmoothStep(-0.05f, 0.35f, 0.6f * (St - 0.5f)) * 0.875f);
	OutTop = Top;
}

float APlanetBody::GiantSunShadowAt(const FVector& WorldPos, double AltitudeKm) const
{
	// The column's top as the decks draw it, as near as the CPU can have it without the detail only the GPU has.
	const FVector Here = GetCloudFrame().InverseTransformVectorNoScale((WorldPos - GetActorLocation()).GetSafeNormal());
	const double Lat = FMath::Asin(FMath::Clamp(Here.Z, -1.0, 1.0));
	const double NB = FMath::Max((double)Style.BandScale * 0.45, 4.0);
	const double Seed = GiantFaceSeed();
	const double Y0 = Lat * NB / UE_DOUBLE_PI;
	const double Y = Y0 + 0.3 * FMath::Sin(Y0 * 1.047 + Seed * 3.1) + 0.12 * FMath::Sin(Y0 * 2.36 + Seed * 5.7);
	const double Bi = FMath::FloorToDouble(Y), F = Y - Bi;
	const float Inner = (float)FMath::Min(F, 1.0 - F);
	// Its band's top and its neighbour's across the nearer edge, blended as SlonkGiantDeckHeight blends them (so it does
	// not step at the CPU's edge, which strays from the drawn one by a third of a band at most), and how far over that top
	// the decks may still stand: a zone's at its mean (0.62, the cells' domes a little over it) with the domes and the
	// turbulence reaching some 0.07 higher as deep as its cells are (slonk.Giant.DeckCells); a belt's at its own depth (its
	// draw, GiantBandHash, as the GPU's), 0.04 over it.
	const float SeedF = GiantFaceSeed();
	const float CellsDepth = FMath::Max(CVarGiantDeckCells.GetValueOnGameThread(), 0.f);
	const auto Band = [SeedF, CellsDepth](double B, float& OutTop, float& OutWidth)
	{
		const bool bZone = FMath::Frac(B * 0.5) < 0.25;
		const float B1 = GiantBandHash((float)B + 0.37f, SeedF * 1.7f);
		OutTop = bZone ? 0.62f + 0.015f * CellsDepth : 0.08f + 0.32f * FMath::Clamp(0.45f - 0.7f * B1, 0.f, 1.f);
		OutWidth = bZone ? 0.04f + 0.07f * CellsDepth : 0.04f;
	};
	float TopOwn = 0.f, WidthOwn = 0.f, TopOther = 0.f, WidthOther = 0.f;
	Band(Bi, TopOwn, WidthOwn);
	Band(Bi + (F < 0.5 ? -1.0 : 1.0), TopOther, WidthOther);
	const float EdgeW = 0.5f + 0.5f * FMath::SmoothStep(0.f, 0.14f, Inner);
	float Top = FMath::Lerp(TopOther, TopOwn, EdgeW);
	const float Width = FMath::Lerp(WidthOther, WidthOwn, EdgeW);
	// The map's ovals (its G) domes in the belts and its storms (its A) towers over all, as the decks read the map: as it
	// is, not faded in with WeatherStrength (the decks are drawn only once it is in, and take it whole).
	FLinearColor M(0.5f, 0.f, 0.f, 0.f);
	const bool bMap = WeatherMap && WeatherImage.IsValid() && WeatherImage->IsValid();
	const FVector Was = SlonkWeather::Drifted(WeatherSpec, Here, -GetWeatherAdvect());
	if (bMap) { SlonkWeather::SampleAll(WeatherImage->Pixels(), WeatherImage->W, WeatherImage->H, Was, M); }
	if (FMath::Frac(Bi * 0.5) >= 0.25) { Top = FMath::Max(Top, FMath::Lerp(Top, 0.7f, FMath::SmoothStep(0.3f, 1.f, M.G) * FMath::SmoothStep(0.08f, 0.2f, Inner))); }
	const bool bStorms = WeatherSpec.Storms != EStormKind::None;
	const float St = bStorms ? FMath::SmoothStep(0.05f, 0.95f, M.A) : 0.f;
	Top = FMath::Max(Top, St * FMath::SmoothStep(-0.05f, 0.35f, 0.6f * (St - 0.5f)) * 0.875f);
	float BottomKm = 0.f, TopKm = 0.f;
	GiantDeckSpanKm(BottomKm, TopKm);
	const float Depth = (float)((AltitudeKm - BottomKm) / FMath::Max(TopKm - BottomKm, 1.f));
	// Over the column's top nothing shadows the ship (and the face stands for the decks' tops); under it, the map's.
	float Shade = 1.f - FMath::SmoothStep(Top + 0.01f, Top + Width, Depth);
	// And an anvil's: where the storms over the map's mip 3 about the place (as GiantDecks.ush reads them, frayed as a
	// shadow ray's sample frays them) spread one over it, to its top and not far under its base (under it the map's one
	// slab a texel darkens too much: the decks below count in its mean).
	if (bMap && bStorms && WeatherImage->Mips.Num() > 3)
	{
		FLinearColor M3;
		if (SlonkWeather::SampleAll(WeatherImage->Mips[3], FMath::Max(WeatherImage->W >> 3, 1), FMath::Max(WeatherImage->H >> 3, 1), Was, M3))
		{
			float Sw = FMath::SmoothStep(0.15f, 0.65f, M3.A);
			Sw *= FMath::SmoothStep(0.05f, 0.6f, Sw + 0.025f);
			const float Anvil = FMath::SmoothStep(0.02f, 0.2f, Sw * FMath::Max(CVarGiantDeckAnvils.GetValueOnGameThread(), 0.f));
			const float AnvilTop = 0.86f + 0.07f * Sw;
			Shade = FMath::Max(Shade, Anvil * (1.f - FMath::SmoothStep(AnvilTop, AnvilTop + 0.04f, Depth)) * (1.f - FMath::SmoothStep(0.05f, 0.25f, AnvilTop - 0.08f - Depth)));
		}
	}
	return Shade;
}

void APlanetBody::GiantDeckSpanKm(float& OutBottomKm, float& OutTopKm) const
{
	// (PressureBarAt: 10 bar at the datum, falling e-fold each scale height.)
	const float ScaleKm = Style.AtmosphereScaleHeightKm > 0.f ? Style.AtmosphereScaleHeightKm : 20.f;
	OutBottomKm = ScaleKm * FMath::Loge(10.f / 7.f);
	OutTopKm = ScaleKm * FMath::Loge(10.f / 0.3f);
}

float APlanetBody::GiantDeckInside(double AltitudeKm) const
{
	float BottomKm = 0.f, TopKm = 0.f;
	GiantDeckSpanKm(BottomKm, TopKm);
	const float Depth = (float)((AltitudeKm - BottomKm) / FMath::Max(TopKm - BottomKm, 1.f));
	return 1.f - FMath::SmoothStep(0.9f, 1.3f, Depth);
}

float APlanetBody::GiantDeckReachKm(double AltitudeKm) const
{
	// Most of the way to the horizon (the decks fade out from two fifths of the way to four fifths, GiantDecks.ush, so
	// they end well before the limb, where the cloud renderer's quarter resolution showed steps against the sky), out to
	// where the layer's rays may start (26000 km over a giant's decks, ASlonkGameMode); 600 km at the least.
	const double H = FMath::Max(AltitudeKm, 0.0);
	const double Horizon = FMath::Sqrt(H * (2.0 * (double)RadiusKm + H));
	// (From among the decks, all the way: GiantDeckInside.)
	return FMath::Clamp((float)(FMath::Lerp(0.85, 1.0, (double)GiantDeckInside(AltitudeKm)) * Horizon + 300.0), 600.f, 25000.f);
}

namespace
{
	/** A map round the camera that a cloud layer's material reads (a giant's deck map, a world's cloud map): N texels a
	 *  side, clamped at its edges, no mips. */
	UTextureRenderTarget2D* MakeCloudMapTarget(UObject* Outer, int32 N, ETextureRenderTargetFormat Format, const FLinearColor& Clear)
	{
		UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(Outer);
		RT->RenderTargetFormat = Format;
		RT->ClearColor = Clear;
		RT->bAutoGenerateMips = false;
		RT->AddressX = TA_Clamp;
		RT->AddressY = TA_Clamp;
		RT->InitAutoFormat(N, N);
		RT->UpdateResourceImmediate(true);
		return RT;
	}
}

float APlanetBody::GiantDeckTraceKm(double AltitudeKm) const
{
	// (The renderer spreads the same samples over a long ray however long it is: out to the reach from over the decks,
	// where a view ray runs through hundreds of km of the high haze before it reaches a deck's top, at no more cost but
	// coarser steps; among them, where the decks close by fill the view, 400 km.)
	if (CVarGiantDeckTrace.GetValueOnGameThread() == 0) { return 400.f; }
	return FMath::Lerp(FMath::Clamp(GiantDeckReachKm(AltitudeKm), 400.f, 6000.f), 400.f, GiantDeckInside(AltitudeKm));
}

void APlanetBody::EaseNearGlow(float DeltaSeconds, FVector& OutRel, FLinearColor& OutGlow, float& OutReachM)
{
	// A flash close by (UPlanetLightningComponent's glow) as the clouds in depth are lit by it: eased in and out over some
	// 50 ms. The cloud renderer traces a quarter of its pixels a frame and keeps the rest from the frames before, so a
	// glow over the cloud about the camera that flickers frame by frame showed its tracing pattern as a grid of dots.
	FVector At = GetActorLocation(); FLinearColor Glow = FLinearColor::Black; float ReachM = 0.f;
	if (Lightning && Lightning->GetGlow(At, Glow, ReachM))
	{
		NearGlowRel = At - GetActorLocation();
		NearGlowReachM = ReachM;
	}
	const float K = 1.f - FMath::Exp(-FMath::Max(DeltaSeconds, 0.f) / 0.05f);
	NearGlowEased += (Glow - NearGlowEased) * K;
	if (NearGlowEased.R + NearGlowEased.G + NearGlowEased.B < 1.0e-4f * (Glow.R + Glow.G + Glow.B + 1.f)) { NearGlowEased = FLinearColor::Black; }
	OutRel = NearGlowRel;
	OutGlow = NearGlowEased;
	OutReachM = NearGlowReachM;
}

void APlanetBody::UpdateGiantDecks()
{
	// Only while the layer is drawn over this world (the game mode's hand-over: the shell's fade under 1).
	if (!UsesGiantDecks() || CloudShellFade >= 0.999f)
	{
		if (GiantFlashPP) { GiantFlashPP->bEnabled = false; }
		return;
	}
	UWorld* World = GetWorld();
	APlayerController* PC = World && World->IsGameWorld() ? World->GetFirstPlayerController() : nullptr;
	if (!PC) { return; }
	FVector ViewLoc; FRotator ViewRot;
	PC->GetPlayerViewPoint(ViewLoc, ViewRot);
	// The maps, made once (again if slonk.Giant.DeckMap is changed): the detail's three channels at half floats; the
	// flashes in one, coarser (a flash lights a few hundred km).
	const int32 Size = FMath::Clamp(CVarGiantDeckMap.GetValueOnGameThread(), 128, 4096);
	auto MakeMap = [this](int32 N, ETextureRenderTargetFormat Format, const FLinearColor& Clear) { return MakeCloudMapTarget(this, N, Format, Clear); };
	bool bNewMap = false;
	if (!GiantDeckMap || GiantDeckMap->SizeX != Size)
	{
		GiantDeckMap = MakeMap(Size, RTF_RGBA16f, FLinearColor(0.5f, 0.5f, 0.f, 0.f));
		GiantDecksMID->SetTextureParameterValue(TEXT("DeckMap"), GiantDeckMap);
		bNewMap = true;
	}
	if (!GiantFlashMap)
	{
		GiantFlashMap = MakeMap(256, RTF_R16f, FLinearColor::Black);
		GiantDecksMID->SetTextureParameterValue(TEXT("FlashMap"), GiantFlashMap);
		bNewMap = true;
	}
	// Drawn every few frames (the frame it lies in set on the decks with it, so they read it where it was drawn), the
	// decks' own parameters each frame.
	const uint64 Every = (uint64)FMath::Max(CVarGiantDeckMapEvery.GetValueOnGameThread(), 1);
	bool bDraw = bNewMap || GFrameCounter >= GiantDeckMapFrame + Every || GFrameCounter < GiantDeckMapFrame;
	// The map's frame: the plane tangent to the deck under the camera, its east and north, in the cloud frame (where the
	// weather map and the face's detail lie); out to the reach the layer's rays may run to.
	const FTransform Frame = GetCloudFrame();
	const FVector Centre = GetActorLocation();
	const double AltKm = (FVector::Dist(ViewLoc, Centre) - GetRadiusCm()) / 1.0e5;
	const FVector N0 = Frame.InverseTransformVectorNoScale((ViewLoc - Centre).GetSafeNormal());
	FVector E1 = FVector::CrossProduct(FVector::ZAxisVector, N0);
	E1 = E1.SizeSquared() > 1.0e-10 ? E1.GetSafeNormal() : FVector::XAxisVector;
	const FVector E2 = FVector::CrossProduct(N0, E1);
	const float W = GiantDeckReachKm(AltKm) / FMath::Max(RadiusKm, 1.f);
	// (At once, wherever the camera has gone a twentieth of the map's reach since it was drawn: after a jump, the decks
	// about the camera lay outside the map drawn about its last place, and were missing for a frame.)
	// (Or its reach has changed by a twentieth, as after a jump straight up or down.)
	if (FVector::DotProduct(N0, GiantDeckN0Drawn) < FMath::Cos(0.05 * (double)W) || FMath::Abs(W - GiantDeckWDrawn) > 0.05f * GiantDeckWDrawn) { bDraw = true; }
	if (bDraw) { GiantDeckN0Drawn = N0; GiantDeckWDrawn = W; }
	for (UMaterialInstanceDynamic* M : { GiantDecksMID.Get(), GiantDeckMapMID.Get(), GiantFlashMapMID.Get() })
	{
		if (!bDraw) { break; }
		M->SetVectorParameterValue(TEXT("DeckN0"), FLinearColor(N0.X, N0.Y, N0.Z, 0.f));
		M->SetVectorParameterValue(TEXT("DeckE1"), FLinearColor(E1.X, E1.Y, E1.Z, 0.f));
		M->SetVectorParameterValue(TEXT("DeckE2"), FLinearColor(E2.X, E2.Y, E2.Z, 0.f));
		M->SetScalarParameterValue(TEXT("DeckW"), W);
	}
	// The decks' own: where they lie, the planet's centre (the samples are placed from it), how thick and how pale, and
	// how far the layer has come in over the face (the hand-over).
	float BottomKm = 0.f, TopKm = 0.f;
	GiantDeckSpanKm(BottomKm, TopKm);
	GiantDecksMID->SetScalarParameterValue(TEXT("DeckBottomCm"), BottomKm * 1.0e5f);
	GiantDecksMID->SetScalarParameterValue(TEXT("DeckTopCm"), TopKm * 1.0e5f);
	GiantDecksMID->SetVectorParameterValue(TEXT("PlanetCenter"), FLinearColor((float)Centre.X, (float)Centre.Y, (float)Centre.Z, 0.f));
	GiantDecksMID->SetScalarParameterValue(TEXT("DeckDensity"), FMath::Max(CVarGiantDeckDensity.GetValueOnGameThread(), 0.f));
	GiantDecksMID->SetScalarParameterValue(TEXT("DeckAlbedo"), FMath::Clamp(CVarGiantDeckAlbedo.GetValueOnGameThread(), 0.f, 1.f));
	GiantDecksMID->SetScalarParameterValue(TEXT("DeckLight"), FMath::Max(CVarGiantDeckLight.GetValueOnGameThread(), 0.f));
	// (The face's flash brightness is a radiance, a sunlit cloud's share: the decks give it out a 4000th a metre, so the
	// few km of cloud a view crosses in a flash's light glow about as brightly as the face's flash does.)
	GiantDecksMID->SetScalarParameterValue(TEXT("DeckLightGain"), 2.5e-4f);
	GiantDecksMID->SetScalarParameterValue(TEXT("DeckFade"), 1.f - CloudShellFade);
	// (How far the layer marches a view ray inside it, ASlonkGameMode's: the decks thin out short of it.)
	GiantDecksMID->SetScalarParameterValue(TEXT("DeckTraceKm"), GiantDeckTraceKm(AltKm));
	// The look's settings (colour kept; puffs), the shapes' (anvils, cells, shear), and the camera (from the centre), which
	// the decks' finest detail is drawn about.
	// (How far among the decks the camera is: from a little over their tops down, their deck map reaching the horizon.)
	GiantDecksMID->SetVectorParameterValue(TEXT("DeckTune"), FLinearColor(FMath::Clamp(CVarGiantDeckColour.GetValueOnGameThread(), 0.f, 1.f),
		FMath::Max(CVarGiantDeckPuffs.GetValueOnGameThread(), 0.f), GiantDeckInside(AltKm), 0.f));
	GiantDecksMID->SetVectorParameterValue(TEXT("DeckShape"), FLinearColor(FMath::Max(CVarGiantDeckAnvils.GetValueOnGameThread(), 0.f),
		FMath::Max(CVarGiantDeckCells.GetValueOnGameThread(), 0.f), FMath::Max(CVarGiantDeckShear.GetValueOnGameThread(), 0.f), 0.f));
	const FVector CamRel = ViewLoc - Centre;
	GiantDecksMID->SetVectorParameterValue(TEXT("DeckCamera"), FLinearColor((float)CamRel.X, (float)CamRel.Y, (float)CamRel.Z, 0.f));
	// A flash close by lights the cloud about it (UPlanetLightningComponent's glow, from the planet's centre), eased over
	// a few frames (EaseNearGlow); the storms' flashes from the flash map, each lighting slonk.Giant.DeckFlashKm about it.
	FVector GlowRel; FLinearColor Glow; float GlowReachM = 0.f;
	EaseNearGlow(World->GetDeltaSeconds(), GlowRel, Glow, GlowReachM);
	GiantDecksMID->SetVectorParameterValue(TEXT("NearFlashPos"), FLinearColor((float)GlowRel.X, (float)GlowRel.Y, (float)GlowRel.Z, 0.f));
	GiantDecksMID->SetVectorParameterValue(TEXT("NearFlashLight"), Glow);
	// (Over some 10 km: a flash lights the cloud about the camera from within the storm.)
	GiantDecksMID->SetScalarParameterValue(TEXT("NearFlashKm"), FMath::Max(GlowReachM / 1000.f, 2.5f) * 4.f);
	if (bDraw) { GiantFlashMapMID->SetScalarParameterValue(TEXT("FlashSize"), FMath::Max(CVarGiantDeckFlashKm.GetValueOnGameThread(), 1.f) / FMath::Max(RadiusKm, 1.f)); }
	// The storms' lightning as the face has it (ApplyMaterials sets it on the decks with the face: put back each frame,
	// as the flash pass darkens the decks' own).
	float LRate = 0.f, LBright = 0.f;
	if (GiantFaceMID)
	{
		GiantFaceMID->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("LightningRate")), LRate);
		GiantFaceMID->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("LightningBrightness")), LBright);
	}
	GiantDecksMID->SetScalarParameterValue(TEXT("LightningBrightness"), LBright);
	const bool bLit = LRate > 0.f && LBright > 0.f;
	const bool bFlashPP = CVarCloudsFlashPP.GetValueOnGameThread() != 0 && EnsureGiantFlashPP();
	// Drawn now, for this frame's march: the flash map every frame while there is lightning for the flash pass to draw
	// (a flash rises within a few: every second frame stepped it), else with the deck map.
	if (bDraw)
	{
		GiantDeckMapFrame = GFrameCounter;
		UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, GiantDeckMap, GiantDeckMapMID);
	}
	if (bDraw || (bFlashPP && bLit))
	{
		UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, GiantFlashMap, GiantFlashMapMID);
	}
	// The flashes drawn after the decks are rebuilt (SlonkGiantFlashPP), fed the layer's own parameters now they are all
	// set for the frame, while a flash may be lit; the layer's own flashes dark while the pass is there.
	if (!bFlashPP && GiantFlashPP) { GiantFlashPP->bEnabled = false; }
	if (bFlashPP)
	{
		const bool bFlashPPOn = bLit || Glow.R > 0.f || Glow.G > 0.f || Glow.B > 0.f;
		if (bFlashPPOn) { GiantFlashPPMID->CopyParameterOverrides(GiantDecksMID); }
		GiantFlashPP->bEnabled = bFlashPPOn;
		GiantFlashPPFrame = GFrameCounter;
		GiantDecksMID->SetScalarParameterValue(TEXT("LightningBrightness"), 0.f);
		GiantDecksMID->SetVectorParameterValue(TEXT("NearFlashLight"), FLinearColor::Black);
	}
}

bool APlanetBody::DumpCloudOrgQuantiles()
{
	// The organisation map read back (slonk.Clouds.OrgDebug 3 has it hold the raw column puff at the layer's base, one
	// phase), each texel weighed by the ground it covers (the map is finer under the camera: SlonkDeckUV's warp), and the
	// puff's quantiles at CloudOrg.ush's SLONK_PUFF_U (k/16, finer toward the ends, which stand for 0.05% and 99.95%)
	// logged as its SLONK_PUFF_Q: only from a map drawn in debug 3 (the debug mode reaches the map at its next drawing,
	// with the cloud map's, some 17 frames at the most).
	if (!WorldOrgMap || !bWorldOrgDrawn) { return false; }
	// (A texel at m from the map's middle stands for the ground under its stretch of the tangent plane, rho = W (a m +
	// (1 - a) m^2) out (SlonkDeckDir's gnomonic warp, a = 0.08): per its own area, m dm dphi, the plane's rho drho dphi,
	// and the sphere's that over (1 + rho^2)^1.5.)
	const double Wd = (double)WorldCloudWDrawn;
	const auto GroundOf = [Wd](double M)
	{
		const double Rho = Wd * (0.08 * M + 0.92 * M * M);
		return Wd * Wd * (0.08 + 1.84 * M) * (0.08 + 0.92 * M) / FMath::Pow(1.0 + Rho * Rho, 1.5);
	};
	FTextureRenderTargetResource* Res = WorldOrgMap->GameThread_GetRenderTargetResource();
	if (!Res) { return false; }
	TArray<FFloat16Color> Px;
	Res->ReadFloat16Pixels(Px);
	const int32 N = WorldOrgMap->SizeX;
	if (Px.Num() != N * N) { return false; }
	TArray<TPair<float, float>> V;
	V.Reserve(Px.Num());
	double WSum = 0.0;
	for (int32 Y = 0; Y < N; ++Y)
	{
		for (int32 X = 0; X < N; ++X)
		{
			const double U = (X + 0.5) / N - 0.5, Vv = (Y + 0.5) / N - 0.5;
			const double M = 2.0 * FMath::Sqrt(U * U + Vv * Vv);
			if (M > 0.98 || M < 1.0e-3) { continue; }
			const double Wt = GroundOf(M);
			V.Add(TPair<float, float>(Px[Y * N + X].R.GetFloat(), (float)Wt));
			WSum += Wt;
		}
	}
	if (WorldOrgDrawnDebug == 3)
	{
		V.Sort([](const TPair<float, float>& A, const TPair<float, float>& B) { return A.Key < B.Key; });
		// (CloudOrg.ush's SLONK_PUFF_U: change the two together.)
		static const double Ranks[] = { 0.0005, 0.005, 0.0125, 0.025, 1.0 / 16, 2.0 / 16, 3.0 / 16, 4.0 / 16, 5.0 / 16, 6.0 / 16,
			7.0 / 16, 8.0 / 16, 9.0 / 16, 10.0 / 16, 11.0 / 16, 12.0 / 16, 13.0 / 16, 14.0 / 16, 15.0 / 16, 0.975, 0.9875, 0.995, 0.9995 };
		TArray<FString> Q;
		double Acc = 0.0;
		int32 I = 0;
		for (const double R : Ranks)
		{
			const double Want = R * WSum;
			while (I < V.Num() - 1 && Acc + V[I].Value < Want) { Acc += V[I].Value; ++I; }
			Q.Add(FString::Printf(TEXT("%.4f"), V.IsValidIndex(I) ? V[I].Key : 0.f));
		}
		UE_LOG(LogTemp, Log, TEXT("%s: the column puff's quantiles over %d texels: static const float SLONK_PUFF_Q[SLONK_PUFF_N] = { %s };"), *GetDisplayName(), V.Num(), *FString::Join(Q, TEXT(", ")));
	}
	else if (WorldOrgDrawnDebug == 18 && bWorldOrgCopiedDetailDebug && WorldDetailMap)
	{
		// The shell's detail as it is (slonk.Clouds.DetailDebug: one phase's two octaves before their stretch, R and G, and
		// the wind's speed, B), by the detail map's footprint there (its texel on the ground: SlonkDeckTexel) and by the
		// wind: each bin's share of the ground, the octaves' means and spreads and their correlation, and the combined
		// detail's (0.6 and 0.4 of them) mean, spread and deciles, for the cover's cascade (its detail level).
		const double Rkm = GetRadiusCm() / 1.0e5, DetN = (double)WorldDetailMap->SizeX;
		struct FS { double W = 0, A = 0, B = 0, AA = 0, BB = 0, AB = 0; TArray<TPair<float, float>> C; };
		TArray<FS> ByF, ByW;
		ByF.SetNum(6); ByW.SetNum(3);
		double FMin = 1.0e9, FMax = 0.0;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (int32 J = 0; J < Px.Num(); ++J)
			{
				const int32 X = J % N, Y = J / N;
				const double U = (X + 0.5) / N - 0.5, Vv = (Y + 0.5) / N - 0.5;
				const double M = 2.0 * FMath::Sqrt(U * U + Vv * Vv);
				if (M > 0.98 || M < 1.0e-3) { continue; }
				const double F = Wd * (0.08 + 1.84 * M) * 2.0 / DetN * Rkm;
				if (Pass == 0) { FMin = FMath::Min(FMin, F); FMax = FMath::Max(FMax, F); continue; }
				const double A = Px[J].R.GetFloat(), B = Px[J].G.GetFloat(), Sp = Px[J].B.GetFloat(), Wt = GroundOf(M);
				const int32 Fb = FMath::Clamp((int32)(6.0 * FMath::Loge(F / FMin) / FMath::Max(FMath::Loge(FMax / FMin), 1.0e-6)), 0, 5);
				const int32 Wb = Sp < 0.3 ? 0 : Sp < 0.6 ? 1 : 2;
				for (FS* S : { &ByF[Fb], &ByW[Wb] })
				{
					S->W += Wt; S->A += Wt * A; S->B += Wt * B; S->AA += Wt * A * A; S->BB += Wt * B * B; S->AB += Wt * A * B;
					S->C.Add(TPair<float, float>((float)(0.6 * A + 0.4 * B), (float)Wt));
				}
			}
		}
		double WAll = 0.0;
		for (const FS& S : ByF) { WAll += S.W; }
		const auto LogBin = [&](const TCHAR* What, FS& S)
		{
			if (S.W <= 0.0) { return; }
			const double MA = S.A / S.W, MB = S.B / S.W, SA = FMath::Sqrt(FMath::Max(S.AA / S.W - MA * MA, 0.0)), SB = FMath::Sqrt(FMath::Max(S.BB / S.W - MB * MB, 0.0));
			const double R = (S.AB / S.W - MA * MB) / FMath::Max(SA * SB, 1.0e-9);
			S.C.Sort([](const TPair<float, float>& X, const TPair<float, float>& Y) { return X.Key < Y.Key; });
			double CM = 0.0, CC = 0.0;
			for (const TPair<float, float>& E : S.C) { CM += E.Value * E.Key; CC += E.Value * E.Key * E.Key; }
			CM /= S.W;
			const double CS = FMath::Sqrt(FMath::Max(CC / S.W - CM * CM, 0.0));
			FString Dec;
			double Acc = 0.0; int32 K = 1;
			for (const TPair<float, float>& E : S.C)
			{
				Acc += E.Value;
				while (K <= 9 && Acc >= K * 0.1 * S.W) { Dec += FString::Printf(TEXT(" %.3f"), E.Key); ++K; }
			}
			UE_LOG(LogTemp, Log, TEXT("%s: the detail %s: %.1f%% of the ground; octave 1 mean %.4f sd %.4f, octave 2 mean %.4f sd %.4f, correlation %.3f; combined mean %.4f sd %.4f, deciles%s"),
				*GetDisplayName(), What, 100.0 * S.W / FMath::Max(WAll, 1.0e-9), MA, SA, MB, SB, R, CM, CS, *Dec);
		};
		for (int32 B = 0; B < 6; ++B)
		{
			const double F0 = FMin * FMath::Pow(FMax / FMin, B / 6.0), F1 = FMin * FMath::Pow(FMax / FMin, (B + 1) / 6.0);
			LogBin(*FString::Printf(TEXT("where its texel is %.1f to %.1f km"), F0, F1), ByF[B]);
		}
		LogBin(TEXT("in a wind under 0.3"), ByW[0]);
		LogBin(TEXT("in a wind of 0.3 to 0.6"), ByW[1]);
		LogBin(TEXT("in a wind over 0.6"), ByW[2]);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("%s: the organisation map was drawn in slonk.Clouds.OrgDebug %d: set 3 for SLONK_PUFF_Q, or 18 with slonk.Clouds.DetailDebug 1 for the detail's spread, and wait for its next drawing (some 17 frames)"), *GetDisplayName(), WorldOrgDrawnDebug);
	}
	// (And each channel's spread, for the other debug views: 4 the ground as the organisation reads it, 8 to 16 the
	// regimes' conditions and weights, which hold 0 where there is no cloud to organise in the view: the spread over every
	// texel, and over those above 0.01 with their share of the ground, each weighed by its ground.)
	for (int32 Ch = 0; Ch < 3; ++Ch)
	{
		TArray<TPair<float, float>> C;
		C.Reserve(Px.Num());
		double CSum = 0.0, LiveSum = 0.0;
		for (int32 J = 0; J < Px.Num(); ++J)
		{
			const int32 X = J % N, Y = J / N;
			const double U = (X + 0.5) / N - 0.5, Vv = (Y + 0.5) / N - 0.5;
			const double M = 2.0 * FMath::Sqrt(U * U + Vv * Vv);
			if (M > 0.98 || M < 1.0e-3) { continue; }
			const float Val = Ch == 0 ? Px[J].R.GetFloat() : Ch == 1 ? Px[J].G.GetFloat() : Px[J].B.GetFloat();
			const double Wt = GroundOf(M);
			C.Add(TPair<float, float>(Val, (float)Wt));
			CSum += Wt;
			LiveSum += Val > 0.01f ? Wt : 0.0;
		}
		if (C.Num() == 0 || CSum <= 0.0) { continue; }
		C.Sort([](const TPair<float, float>& A, const TPair<float, float>& B) { return A.Key < B.Key; });
		auto At = [&C](double From, double Total, double F)
		{
			double Acc = 0.0;
			for (const TPair<float, float>& E : C)
			{
				if (E.Key < From) { continue; }
				Acc += E.Value;
				if (Acc >= F * Total) { return E.Key; }
			}
			return C.Last().Key;
		};
		UE_LOG(LogTemp, Log, TEXT("%s: the organisation map's channel %d over %d texels: 5%% %.3f, 25%% %.3f, 50%% %.3f, 75%% %.3f, 95%% %.3f; above 0.01 over %.1f%% of the ground: 5%% %.3f, 25%% %.3f, 50%% %.3f, 75%% %.3f, 95%% %.3f"),
			*GetDisplayName(), Ch, C.Num(), At(-1.0, CSum, 0.05), At(-1.0, CSum, 0.25), At(-1.0, CSum, 0.5), At(-1.0, CSum, 0.75), At(-1.0, CSum, 0.95),
			100.0 * LiveSum / CSum, At(0.0101, LiveSum, 0.05), At(0.0101, LiveSum, 0.25), At(0.0101, LiveSum, 0.5), At(0.0101, LiveSum, 0.75), At(0.0101, LiveSum, 0.95));
	}
	return true;
}

FLinearColor APlanetBody::CloudDeckLayers() const
{
	// A deck world's deck in layers as far as its sky is one deck (its style's CloudDeck from 0.8 to 1: a Venus's, a hazy
	// moon's). A Venus's, where one cell reaches from its equator to its poles (its deck superrotating over it:
	// SlonkWeather::DriftAt), sinks toward the poles, 8 km of its 22, its column deeper in a cold collar about 75 degrees
	// (Venus's own, as Venus Express found them: a hazy moon's poles are another matter, and keep its deck level).
	const float On = Style.bClouds ? FMath::Clamp(CVarCloudsDeckLayers.GetValueOnGameThread(), 0.f, 1.f) * FMath::SmoothStep(0.8f, 1.f, Style.CloudDeck) : 0.f;
	float Drop = 0.f, Collar = 0.f;
	SlonkWeather::DeckPoles(ResolvedArchetype == EPlanetArchetype::Venus, WeatherSpec, Drop, Collar);
	return FLinearColor(On, Drop, Collar, 0.f);
}

SlonkWeather::FTerminatorAir APlanetBody::GetTerminatorAir() const
{
	using SlonkWeather::ETerminatorKind;
	ETerminatorKind Kind = ETerminatorKind::Off;
	if (Style.bAtmosphere && Style.bClouds && !IsGiant() && CVarCloudsTerminator.GetValueOnGameThread() != 0)
	{
		switch (ResolvedArchetype)
		{
		case EPlanetArchetype::Terrestrial: case EPlanetArchetype::Ocean: case EPlanetArchetype::Desert: case EPlanetArchetype::Ice: Kind = ETerminatorKind::Earthlike; break;
		case EPlanetArchetype::Lava: Kind = ETerminatorKind::Lava; break;
		case EPlanetArchetype::Venus: Kind = ETerminatorKind::Venus; break;
		case EPlanetArchetype::Mars: Kind = ETerminatorKind::Mars; break;
		case EPlanetArchetype::Moon: Kind = ETerminatorKind::HazyMoon; break;
		default: break;
		}
	}
	return SlonkWeather::TerminatorAir(Kind, RadiusKm, Style.CloudBaseKm + Style.CloudThicknessKm, Style.CloudThicknessKm, Style.AtmosphereScaleHeightKm,
		FMath::SmoothStep(0.8f, 1.f, Style.CloudDeck), FMath::Max(CVarCloudsTermHaze.GetValueOnGameThread(), 0.f), Genome.Solvent == ESolvent::Water);
}

void APlanetBody::GetDeckAir(SlonkFog::FDeckAir& Out) const
{
	// (Its share of a deck world as the deck in layers is: the style's deck from 0.8 to 1.)
	Out = SlonkFog::FDeckAir();
	const float On = Style.bClouds && Style.bAtmosphere ? FMath::SmoothStep(0.8f, 1.f, Style.CloudDeck) * FMath::Max(CVarDeckAirTau.GetValueOnGameThread(), 0.f) : 0.f;
	if (On <= 0.f || IsGiant()) { return; }
	// (Rayleigh's colour, as the fourth power of the wavelength: 650, 550 and 450 nm.)
	const float Green = (ResolvedArchetype == EPlanetArchetype::Venus ? 15.f : 2.f) * On;
	Out.Tau = FLinearColor(0.53f * Green, Green, 2.2f * Green, 1.f);
	Out.ScaleHeightM = FMath::Max(Style.AtmosphereScaleHeightKm, 1.f) * 1000.f;
	Out.BaseM = FMath::Max(Style.CloudBaseKm, 0.f) * 1000.f;
}

float APlanetBody::DeckOpticalDepthAbove(const FVector& WorldPos) const
{
	// A deck world's clouds in depth over a place as its layers draw them (SlonkWeather::DeckLayerShare, the shader's
	// twin, at its streaks' mean), from there up through its deck and its haze; 0 where its deck is not in layers. Their
	// share of the columns there the cover (the shader draws the layers in that share of them and the haze at it): none
	// in a gap.
	const FLinearColor L = CloudDeckLayers();
	if (L.R <= 0.f || !UsesWorldClouds()) { return 0.f; }
	const float Cover = SkyOver(WorldPos).Cover;
	if (Cover <= 0.f) { return 0.f; }
	const FVector Rel = WorldPos - GetActorLocation();
	const double AltKm = Rel.Size() / 1.0e5 - (double)RadiusKm;
	float Top = 1.f, K = 1.f;
	SlonkWeather::DeckLayerFrame((float)FVector::DotProduct(Rel.GetSafeNormal(), GetCloudFrame().GetUnitAxis(EAxis::Z)), L.G, L.B, Top, K);
	const float DepthKm = FMath::Max(Style.CloudThicknessKm, 0.5f) * Top;
	const float From = FMath::Max((float)AltKm - Style.CloudBaseKm, 0.f) / DepthKm;
	if (From >= 2.f) { return 0.f; }
	const int32 N = 48;
	const float Dv = (2.f - From) / N;
	float Sum = 0.f;
	for (int32 I = 0; I < N; ++I) { Sum += SlonkWeather::DeckLayerShare(From + (I + 0.5f) * Dv); }
	return Sum * Dv * DepthKm * 4.f * FMath::Max(CVarCloudsDensity.GetValueOnGameThread(), 0.f) * FMath::Max(Style.CloudDensity, 0.f) * K * L.R * FMath::Min(Cover, 1.f);
}

float APlanetBody::DeckOpticalDepthBelow(const FVector& WorldPos) const
{
	// (As DeckOpticalDepthAbove, from the base up to WorldPos.)
	const FLinearColor L = CloudDeckLayers();
	if (L.R <= 0.f || !UsesWorldClouds()) { return -1.f; }
	const float Cover = SkyOver(WorldPos).Cover;
	const FVector Rel = WorldPos - GetActorLocation();
	const double AltKm = Rel.Size() / 1.0e5 - (double)RadiusKm;
	float Top = 1.f, K = 1.f;
	SlonkWeather::DeckLayerFrame((float)FVector::DotProduct(Rel.GetSafeNormal(), GetCloudFrame().GetUnitAxis(EAxis::Z)), L.G, L.B, Top, K);
	const float DepthKm = FMath::Max(Style.CloudThicknessKm, 0.5f) * Top;
	const float To = ((float)AltKm - Style.CloudBaseKm) / DepthKm;
	// (Over its top, or where it has a gap, none to see the deep air through: over a gap the ground would have taken the
	// haze from any height.)
	if (Cover <= 0.f || To >= 1.f) { return -1.f; }
	if (To <= 0.f) { return 0.f; }
	const int32 N = 48;
	const float Dv = To / N;
	float Sum = 0.f;
	for (int32 I = 0; I < N; ++I) { Sum += SlonkWeather::DeckLayerShare((I + 0.5f) * Dv); }
	return Sum * Dv * DepthKm * 4.f * FMath::Max(CVarCloudsDensity.GetValueOnGameThread(), 0.f) * FMath::Max(Style.CloudDensity, 0.f) * K * L.R * FMath::Min(Cover, 1.f);
}

float APlanetBody::DeckSightKm(const FVector& WorldPos, float* OutInside, float* OutSamples) const
{
	if (OutSamples) { *OutSamples = 0.f; }
	// (As DeckOpticalDepthAbove reads the deck: its layers, its top and density at this latitude, the style's density.)
	if (OutInside) { *OutInside = 0.f; }
	const FLinearColor L = CloudDeckLayers();
	if (L.R <= 0.f || !UsesWorldClouds() || CVarCloudsDeckSight.GetValueOnGameThread() == 0) { return 0.f; }
	// Only under a whole deck (through a gap a ray would see on past it): eased in as the cover closes, from 0.95 to whole,
	// so a cover wavering about whole does not switch the trace's limits in a frame.
	const float Cover = SkyOver(WorldPos).Cover;
	if (Cover < 0.95f) { return 0.f; }
	const FVector Rel = WorldPos - GetActorLocation();
	const double AltKm = Rel.Size() / 1.0e5 - (double)RadiusKm;
	float Top = 1.f, K = 1.f;
	SlonkWeather::DeckLayerFrame((float)FVector::DotProduct(Rel.GetSafeNormal(), GetCloudFrame().GetUnitAxis(EAxis::Z)), L.G, L.B, Top, K);
	const float DepthKm = FMath::Max(Style.CloudThicknessKm, 0.5f) * Top;
	const float V = ((float)AltKm - Style.CloudBaseKm) / DepthKm;
	const float Sigma = 4.f * FMath::Max(CVarCloudsDensity.GetValueOnGameThread(), 0.f) * FMath::Max(Style.CloudDensity, 0.f) * K * L.R;
	float SigmaMin = 0.f;
	const float Km = SlonkWeather::DeckSightKm(V, DepthKm, Sigma, FMath::Max(CVarCloudsDeckSightDepth.GetValueOnGameThread(), 0.5f), &SigmaMin);
	if (OutSamples) { *OutSamples = Km * SigmaMin / 0.8f; }
	// (Eased out from 45 to 60 km of sight, toward the deck's top, where the rays climb out of it soon and its haze
	// reaches far: a cap there would cut the haze short.)
	if (OutInside && Km > 0.f) { *OutInside = (1.f - FMath::SmoothStep(45.f, 60.f, Km)) * FMath::SmoothStep(0.95f, 0.999f, Cover); }
	return Km;
}

FString APlanetBody::DescribeCloudColumn()
{
	// The clouds in depth over the middle of their maps (where the camera was when they were drawn) as the layer's
	// material has them: its own parameters read back, the cloud map's and the detail map's texels there, and the deck's
	// and the heaps' tops and density up the column (WorldClouds.ush's, the puffs at their middle and the column at the
	// middle of the ranks: its share of the cover, so a clear sky's column is clear and a broken one's half).
	if (!UsesWorldClouds() || !WorldCloudMap || !WorldDetailMap) { return TEXT("no clouds in depth here"); }
	UMaterialInstanceDynamic* L = WorldCloudsMID.Get();
	const auto Sc = [L](const TCHAR* N) { float V = -1.f; L->GetScalarParameterValue(FHashedMaterialParameterInfo(N), V); return V; };
	const auto Vc = [L](const TCHAR* N) { FLinearColor V(-1.f, -1.f, -1.f); L->GetVectorParameterValue(FHashedMaterialParameterInfo(N), V); return V; };
	const auto Centre = [](UTextureRenderTarget2D* T, FLinearColor& Out)
	{
		FTextureRenderTargetResource* Res = T ? T->GameThread_GetRenderTargetResource() : nullptr;
		if (!Res) { return false; }
		TArray<FFloat16Color> Px;
		Res->ReadFloat16Pixels(Px);
		const int32 N = T->SizeX;
		if (Px.Num() != N * N || N < 4) { return false; }
		// (The four texels about the middle, averaged.)
		Out = FLinearColor(0.f, 0.f, 0.f, 0.f);
		for (int32 Y = N / 2 - 1; Y <= N / 2; ++Y) { for (int32 X = N / 2 - 1; X <= N / 2; ++X) { Out += FLinearColor(Px[Y * N + X]) * 0.25f; } }
		return true;
	};
	FLinearColor Cm, Dm;
	if (!Centre(WorldCloudMap, Cm) || !Centre(WorldDetailMap, Dm)) { return TEXT("the cloud maps could not be read"); }
	const float Zb = Sc(TEXT("LayerBottomCm")), Zt = Sc(TEXT("LayerTopCm")), Zc = Sc(TEXT("CloudsTopCm")), Rkm = Sc(TEXT("PlanetRadiusKm"));
	const FLinearColor Cam = Vc(TEXT("DeckCamera")), Org = Vc(TEXT("CloudsOrg")), Tune = Vc(TEXT("CloudsTune")), Shape = Vc(TEXT("CloudsShape"));
	const double CamKm = FVector(Cam.R, Cam.G, Cam.B).Size() / 1.0e5 - Rkm;
	const float Span = FMath::Max(Zt - Zb, 1.f), SCam = (float)((CamKm * 1.0e5 - Zb) / Span);
	const auto Sat = [](float X) { return FMath::Clamp(X, 0.f, 1.f); };
	const float E = (Cm.R - 0.43f) / 0.21f, C = FMath::SmoothStep(0.f, 1.f, E), ScF = FMath::Clamp(Zc / Span, 0.f, 1.f), Ty = FMath::Clamp(Cm.B, 0.f, 1.f), Dx = FMath::Clamp(Dm.R, 0.f, 1.f);
	// (How far the organisation takes the puffs' place there, wE: its map's, by the gate it is let in by.)
	FLinearColor Om(0.5f, 0.f, 0.5f, 0.f);
	const bool bOm = Org.R > 0.f && WorldOrgMap && bWorldOrgDrawn && Centre(WorldOrgMap, Om);
	const float Tile = Sc(TEXT("CloudsNoiseCm")) / Span, OrgW = bOm ? FMath::Clamp(Om.G * Org.G, 0.f, 1.f) : 0.f;
	const float HeapTop = SlonkWeather::HeapMost(ScF * (0.18f + 0.82f * FMath::Clamp(0.25f + 0.6f * E, 0.f, 1.f)), C, Tile, OrgW);
	// (The middle column of the ranks: its share of the cover, Kd, the shader's kd at uCol 0.5; its heap's top and lump,
	// hCu and lump there, by k; and its sheet's top, hSh.)
	const float Kt = Sat((0.5f - (1.f - C)) / FMath::Max(C, 0.15f));
	const float We = FMath::Max(FMath::Min(0.3f, 2.f * FMath::Min(C, 1.f - C)), 1.0e-3f);
	const float Kd = Sat((0.5f - (1.f - C)) / We + 0.5f);
	// (Its clefts at the finer puffs' middle too, as far as those are read there: SlonkWorldCloudsAt's cleft.)
	const float Cleft = 0.26f * (1.f - FMath::SmoothStep(150.f, 400.f, (float)CamKm)) * FMath::Clamp(Tune.G, 0.f, 1.f);
	const float CleftS = Cleft * (1.f - Ty), KdB = Kd * (1.f - 0.7f * Cleft * (1.f - Kd));
	const float Rise = SlonkWeather::HeapRise(Kd, Kt), HCu = HeapTop * Rise * (1.f - 0.35f * Cleft);
	const float HSh = SlonkWeather::HeapMost(ScF * (0.3f + 0.5f * FMath::Clamp(E - 0.6f, 0.f, 1.f)), C, Tile, OrgW) * (1.f + 0.45f * 0.7f * (Dx - 0.5f)) * SlonkWeather::SheetRise(Rise, C) * (1.f - 0.35f * CleftS);
	const float Lump = 0.375f + 0.25f * Kt - 0.3f * Cleft;
	// (The deck's shape, its puffs at 0.5: SlonkDeckShape with k 0.5; the heap's, SlonkHeapShape with k 0.5 and its lump.)
	const auto Deck = [&](float S) { const float U = S / FMath::Max(HSh, 1.0e-3f); const float Hump = Sat(U / 0.3f) * Sat((1.f - U) / 0.4f); return Sat((Hump - 0.5f * (0.275f + 0.3f * CleftS)) / 0.5f); };
	const auto Heap = [&](float S)
	{
		const float U = S / FMath::Max(HCu, 1.0e-3f);
		const float Hump = Sat(U / 0.05f) * Sat(1.f - FMath::Square(Sat((U - 0.35f) / 0.65f))) * (U <= 1.f ? 1.f : 0.f);
		const float Ku = 0.5f * (0.5f + 0.5f * Sat(U));
		return Sat((Hump - Ku * (1.f - Lump)) / FMath::Max(1.f - Ku, 0.05f));
	};
	// (A deck world's layers in their place as far as they are on, at the camera's latitude in the cloud frame, their
	// churn at its middle: SlonkDeckLayers.)
	const FLinearColor DeckL = Vc(TEXT("CloudsDeck"));
	const FVector CloudUp = FVector(Vc(TEXT("CloudZ")).R, Vc(TEXT("CloudZ")).G, Vc(TEXT("CloudZ")).B);
	float LayTop = 1.f, LayK = 1.f;
	SlonkWeather::DeckLayerFrame((float)FVector::DotProduct(FVector(Cam.R, Cam.G, Cam.B).GetSafeNormal(), CloudUp.GetSafeNormal()), DeckL.G, DeckL.B, LayTop, LayK);
	// (And how much thinner it is drawn from the camera's height: SlonkHighThin.)
	const float Weak = FMath::Lerp(0.25f, 1.f, FMath::SmoothStep(0.3f, 1.f, E + 0.3f * (Dx - 0.5f)));
	const float TauFull = 4.0e-5f * Sc(TEXT("CloudsDensity")) * 0.75f * FMath::Lerp(HCu, HSh * Weak, Ty) * Span;
	const float Thin = SlonkWeather::HighThin((float)CamKm, E, Ty, FMath::Clamp(DeckL.R, 0.f, 1.f), TauFull);
	FString Prof;
	for (int32 K = 0; K <= 20; ++K)
	{
		const float S = 0.05f * K;
		// (None where the field leaves the sky clear, nor at the layer's floor and roof; the layers in the column's share
		// of the cover, their haze at the cover itself; their churn by the streaks as the detail map has them, unclipped.)
		const float Earth = Thin * KdB * FMath::Lerp(Heap(S), Deck(S) * Weak, Ty);
		const bool bHaze = DeckL.R >= 1.f && S > 1.04f * LayTop * ScF;
		const float Lay = (bHaze ? C : Kd) * LayK * SlonkWeather::DeckLayerShare(S / FMath::Max(LayTop * ScF, 1.0e-3f)) * FMath::Lerp(0.6f, 1.4f, Sat(Dm.R - 0.18f));
		const float DLow = E > 0.f && S > 0.f && S < 1.f ? FMath::Lerp(Earth, Lay, FMath::Clamp(DeckL.R, 0.f, 1.f)) : 0.f;
		Prof += FString::Printf(TEXT(" %.1f km %.3f/km;"), (Zb + S * Span) / 1.0e5, Sc(TEXT("CloudsDensity")) * 4.f * DLow);
	}
	// (A deck world's layers: how far they are on, their top and their haze's at the camera's latitude, the collar's factor.)
	const FString LayersText = DeckL.R > 0.f ? FString::Printf(TEXT("; the deck in layers %.2f (its top's fall %.2f, its collar %.2f): its top %.1f km, its haze's %.1f km, its column's density x%.2f"),
		DeckL.R, DeckL.G, DeckL.B, (Zb + LayTop * ScF * Span) / 1.0e5, (Zb + FMath::Min(2.f * LayTop * ScF, 1.f) * Span) / 1.0e5, LayK) : FString();
	return FString::Printf(TEXT("the layer %.1f to %.1f km, the style's clouds %.1f km of it, radius %.1f km; the camera %.2f km up (%.3f of the layer); density %.2f, fade %.2f, trace %.0f km (the deck's sight %.1f km, as far as the renderer traces it in the deck); org (%.2f, %.2f, %.2f), tune (%.2f, %.2f, %.2f), shape (%.2f, %.2f, %.2f); the cloud map (%.3f, %.3f, %.3f): field %.2f, cover %.2f, type %.2f; the detail map (%.3f, %.3f, %.3f); an Earth's heaps' top %.3f (the middle column's, %.2f of it cloud), its deck's %.3f of the layer%s; drawn from here %.3f as thick, a whole column hiding %.2f of what is under it; extinction up the column:%s"),
		Zb / 1.0e5, Zt / 1.0e5, Zc / 1.0e5, Rkm, CamKm, SCam, Sc(TEXT("CloudsDensity")), Sc(TEXT("CloudsFade")), Sc(TEXT("CloudsTraceKm")),
		DeckSightKm(GetActorLocation() + FVector(Cam.R, Cam.G, Cam.B)),
		Org.R, Org.G, Org.B, Tune.R, Tune.G, Tune.B, Shape.R, Shape.G, Shape.B, Cm.R, Cm.G, Cm.B, E, C, Ty, Dm.R, Dm.G, Dm.B, HCu, KdB, HSh, *LayersText,
		Thin, E > 0.f ? 1.f - FMath::Exp(-TauFull * Thin) : 0.f, *Prof);
}

static FAutoConsoleCommandWithWorld GCloudsOrgDump(TEXT("slonk.Clouds.OrgDump"),
	TEXT("Logs from the organisation map: the clouds' column puff's quantiles as CloudOrg.ush's SLONK_PUFF_Q (drawn in slonk.Clouds.OrgDebug 3), or the shell's detail's spread by footprint and wind (drawn in 18 with slonk.Clouds.DetailDebug 1), and each of the map's channels' spread"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		bool bAny = false;
		for (TActorIterator<APlanetBody> It(World); It; ++It) { bAny |= It->DumpCloudOrgQuantiles(); }
		if (!bAny) { UE_LOG(LogTemp, Log, TEXT("slonk.Clouds.OrgDump: no world has an organisation map drawn to read (slonk.Clouds.Organise, a world's clouds in depth)")); }
	}));

bool APlanetBody::UsesWorldClouds() const
{
	// (Once the flow map is in: the shell lays its clouds out along the wind from then, and the layer follows it.)
	return !IsGiant() && Style.bClouds && Style.CloudThicknessKm > 0.f && WeatherMap && WeatherFlowMap && CloudMID
		&& WorldCloudsMID && WorldCloudMapMID && WorldDetailMapMID && WorldFlashMapMID && CVarCloudsOurs.GetValueOnGameThread() != 0;
}

bool APlanetBody::HasWorldClouds() const
{
	return UsesWorldClouds();
}

float APlanetBody::WorldCloudsIn() const
{
	// (Over the second half of the weather map's fade-in, as UpdateWorldClouds brings them in: CloudsFade.)
	return UsesWorldClouds() ? FMath::Clamp(2.f * WeatherStrength - 1.f, 0.f, 1.f) : 0.f;
}

UMaterialInterface* APlanetBody::GetWorldCloudsMaterial() const
{
	// (Drawn from halfway through the weather map's fade-in: the engine's layer thins out over its first half, ours comes
	// in over its second, so the layer's material changes where there is none of either. Its material was checked when its
	// instance was made: a volume material used with the cloud layer.)
	return UsesWorldClouds() && WeatherStrength >= 0.5f ? WorldCloudsMID.Get() : nullptr;
}

void APlanetBody::WorldCloudSpanKm(float& OutBottomKm, float& OutTopKm) const
{
	// The style's clouds from their base (the heaps and the decks fill its thickness), and over them as much again for
	// the storms' towers and anvils and the cirrus (4 km at the least: an Earth's 6 km of cloud from 2 km up tops out at
	// 14, its tropopause's height).
	OutBottomKm = FMath::Max(Style.CloudBaseKm, 0.f);
	OutTopKm = OutBottomKm + FMath::Max(Style.CloudThicknessKm * 2.f, Style.CloudThicknessKm + 4.f);
}

float APlanetBody::CloudShadeOnAir(double AltitudeKm) const
{
	if (!Style.bClouds) { return 1.f; }
	const float BottomKm = FMath::Max(Style.CloudBaseKm, 0.f), Deep = FMath::Max(Style.CloudThicknessKm, 0.5f);
	return 1.f - FMath::SmoothStep(BottomKm + 0.25f * Deep, BottomKm + Deep, (float)AltitudeKm);
}

float APlanetBody::WorldCloudInside(double AltitudeKm) const
{
	float BottomKm = 0.f, TopKm = 0.f;
	WorldCloudSpanKm(BottomKm, TopKm);
	return 1.f - FMath::SmoothStep(1.f, 3.f, (float)(AltitudeKm / FMath::Max(TopKm, 1.f)));
}

float APlanetBody::WorldCloudReachKm(double AltitudeKm) const
{
	// Out to where the layer's top meets the horizon, by the angle round the planet the map's projection is laid out in
	// (SlonkDeckUV: a place's distance from the middle of the map is the tangent of that angle, in radii): the camera's
	// horizon and the top's beyond it. From high up, most of the way (the clouds thin out from two fifths of it to four
	// fifths, WorldClouds.ush, and the shell is drawn beyond, so the layer never meets the sky at the limb); from among
	// them, all of it.
	float BottomKm = 0.f, TopKm = 0.f;
	WorldCloudSpanKm(BottomKm, TopKm);
	const double R = FMath::Max((double)RadiusKm, 1.0);
	const double Cam = FMath::Acos(R / (R + FMath::Max(AltitudeKm, 0.0)));
	const double Top = FMath::Acos(R / (R + (double)TopKm));
	const double Angle = FMath::Min(FMath::Lerp(0.85, 1.0, (double)WorldCloudInside(AltitudeKm)) * (Cam + Top), 1.4);
	return FMath::Clamp((float)(R * FMath::Tan(Angle)), 100.f, 25000.f);
}

float APlanetBody::WorldCloudTraceKm(double AltitudeKm) const
{
	// (The renderer spreads the same samples over any ray longer than some 15 km: further costs no more but steps more
	// coarsely. Among and under the clouds 300 km, which reaches the clouds over the horizon from the ground, some 260 km
	// of an Earth's layer along a view of it, its clouds close by still finely stepped.)
	// (In among them, the ray that just touches the layer's bottom ends there, and the one a hair over it ran on for the 300:
	// its steps longer and the cloud before it brighter, with a line between the two along the horizon. At the clouds' own base
	// that is 80 km off from half a km over it, and nearer the lower. So from there the layer is let down, to the sea
	// under an Earth's (WorldCloudsDropKm), whose horizon is 160 km off at an Earth's cloud base, and no ray is marched further than a share of
	// the way to that: well short of all of it, for the length falls off under it as a square root does, to 0.7 of it a pixel
	// down. From under the shell nothing is drawn further off, for it is not seen from inside: from
	// under an Earth's clouds' tops, where it stands. A Mars's stands lower, among its clouds or under them, a hazy moon's far
	// under its haze.)
	const float Far = FMath::Lerp(FMath::Clamp(WorldCloudReachKm(AltitudeKm), 300.f, 6000.f), 300.f, WorldCloudInside(AltitudeKm));
	const float Share = CVarCloudsAmong.GetValueOnGameThread();
	const float In = WorldCloudsAmong(AltitudeKm, 2.f);
	if (Share <= 0.f || In <= 0.f) { return Far; }
	// (The horizon of the layer's bottom as let down: the sea's, or that far under a base that stands higher over it.)
	float BaseKm = 0.f, TopKm = 0.f;
	WorldCloudSpanKm(BaseKm, TopKm);
	const double Floor = FMath::Max((double)(BaseKm - WorldCloudsLetDownKm()), 0.0), Up = FMath::Max(AltitudeKm - Floor, 0.0);
	const float ToFloor = (float)FMath::Sqrt(Up * (2.0 * (FMath::Max((double)RadiusKm, 1.0) + Floor) + Up));
	return FMath::Lerp(Far, FMath::Clamp(FMath::Min(Share, 1.f) * ToFloor, 5.f, Far), In);
}

float APlanetBody::WorldCloudsAmong(double AltitudeKm, float OverKm) const
{
	if (!SeenThroughWorldClouds()) { return 0.f; }
	float BaseKm = 0.f, TopKm = 0.f;
	WorldCloudSpanKm(BaseKm, TopKm);
	// (Over the heaps' lower half, or all the way up the layer and OverKm over it.)
	const float Deep = FMath::Max(Style.CloudThicknessKm, 0.5f);
	const float Out = OverKm > 0.f ? FMath::SmoothStep(TopKm, TopKm + OverKm, (float)AltitudeKm) : FMath::SmoothStep(BaseKm + 0.5f * Deep, BaseKm + Deep, (float)AltitudeKm);
	return FMath::SmoothStep(BaseKm - 1.f, BaseKm, (float)AltitudeKm) * (1.f - Out);
}

float APlanetBody::WorldCloudsLetDownKm() const
{
	// (No more than 5 km, which has the line gone already. A gap between the clouds is kept in the renderer's shadow map as cloud
	// met at the layer's bottom, and blurred with those beside it: 16 km down on a Mars, a ship under a cloud's edge was lit by 14
	// to 22 levels of 255 more than with the layer up. A hazy moon's haze has no gaps, and is looked into further than that shows.)
	const float BaseKm = FMath::Max(Style.CloudBaseKm, 0.f);
	return bHazyMoon ? BaseKm : FMath::Min(BaseKm, 5.f);
}

bool APlanetBody::SeenThroughWorldClouds() const
{
	// (Not a Venus's deck, seen a few km through, DeckSightKm, whose rays end there; a hazy moon's haze is a deck too, but thin.)
	return Style.bClouds && (bHazyMoon || Style.CloudDeck < 0.9f);
}

float APlanetBody::WorldCloudsDropKm(double AltitudeKm, bool bDropped) const
{
	// (From their base up, where a ray starts at the camera either way: from under it one starts where it comes into the layer,
	// as the clouds' own thinning has it, SlonkLayerRunKm. The clouds are where they were: their material works them out by the
	// style's own base.)
	float BaseKm = 0.f, TopKm = 0.f;
	WorldCloudSpanKm(BaseKm, TopKm);
	const bool bIn = AltitudeKm >= BaseKm + (bDropped ? 0.0 : 0.03) && AltitudeKm < TopKm + (bDropped ? 2.03 : 2.0);
	return bIn && CVarCloudsAmong.GetValueOnGameThread() > 0.f && SeenThroughWorldClouds() ? WorldCloudsLetDownKm() : 0.f;
}

void APlanetBody::WorldCloudShellBandKm(double AltitudeKm, float& OutFromKm, float& OutToKm) const
{
	// Where the clouds thin out toward the edge of their map (WorldClouds.ush: from lerp(0.65, 0.93, inside) of its warped
	// radius to lerp(0.97, 1, inside), SlonkDeckUV), as distances from the camera to the middle of the layer there, as the
	// shell measures its own (from the camera to the point on it).
	float BottomKm = 0.f, TopKm = 0.f;
	WorldCloudSpanKm(BottomKm, TopKm);
	const double R = FMath::Max((double)RadiusKm, 1.0);
	const double Inside = (double)WorldCloudInside(AltitudeKm);
	const double A = 0.08;
	const double W = (double)WorldCloudReachKm(AltitudeKm) / R;
	const double Rc = R + FMath::Max(AltitudeKm, 0.0), Rl = R + 0.5 * (BottomKm + TopKm);
	const auto DistAt = [&](double M)
	{
		const double Theta = FMath::Atan(W * (A * M + (1.0 - A) * M * M));
		return FMath::Sqrt(FMath::Max(Rc * Rc + Rl * Rl - 2.0 * Rc * Rl * FMath::Cos(Theta), 0.0));
	};
	double From = DistAt(FMath::Lerp(0.65, 0.93, Inside)), To = DistAt(FMath::Lerp(0.97, 1.0, Inside));
	// (Or where the march thins them, if that is nearer: from 0.6 of it in the layer to 0.97, past where a level view comes
	// into the layer.)
	const double Entry = AltitudeKm > TopKm ? FMath::Sqrt(FMath::Max((Rc - (R + TopKm)) * (Rc + (R + TopKm)), 0.0))
		: AltitudeKm < BottomKm ? FMath::Sqrt(FMath::Max(((R + BottomKm) - Rc) * ((R + BottomKm) + Rc), 0.0)) : 0.0;
	const double Trace = (double)WorldCloudTraceKm(AltitudeKm);
	if (Entry + 0.97 * Trace < To) { From = FMath::Min(From, Entry + 0.6 * Trace); To = Entry + 0.97 * Trace; }
	OutFromKm = (float)From;
	OutToKm = (float)FMath::Max(To, From + 1.0);
}

void APlanetBody::UpdateWorldClouds()
{
	// Only while the layer is drawn over this world (the game mode's hand-over: the shell's fade under 1).
	if (!UsesWorldClouds() || CloudShellFade >= 0.999f)
	{
		if (WorldFlashPP) { WorldFlashPP->bEnabled = false; }
		return;
	}
	UWorld* World = GetWorld();
	APlayerController* PC = World && World->IsGameWorld() ? World->GetFirstPlayerController() : nullptr;
	if (!PC) { return; }
	FVector ViewLoc; FRotator ViewRot;
	PC->GetPlayerViewPoint(ViewLoc, ViewRot);
	// The maps, made once (again if slonk.Clouds.Map is changed): the field, the cirrus and the type; the shell's
	// lightning in one, coarser (a flash lights some 200 km on an Earth).
	const int32 Size = FMath::Clamp(CVarCloudsMap.GetValueOnGameThread(), 128, 4096);
	bool bMade = false;
	if (!WorldCloudMap || WorldCloudMap->SizeX != Size)
	{
		WorldCloudMap = MakeCloudMapTarget(this, Size, RTF_RGBA16f, FLinearColor::Black);
		WorldCloudsMID->SetTextureParameterValue(TEXT("CloudMap"), WorldCloudMap);
		bMade = true;
	}
	// (The shell's detail, its streaks 5 to 100 km across on an Earth, coarser: the costly part of the field, some forty
	// reads of the cloud volume a texel; with the cirrus's noise and the storm. Read by the cloud map's pass and the layer.)
	const int32 DetailSize = FMath::Clamp(CVarCloudsDetailMap.GetValueOnGameThread(), 64, 4096);
	if (!WorldDetailMap || WorldDetailMap->SizeX != DetailSize)
	{
		WorldDetailMap = MakeCloudMapTarget(this, DetailSize, RTF_RGBA16f, FLinearColor(0.5f, 0.45f, 0.f));
		WorldCloudsMID->SetTextureParameterValue(TEXT("CloudDetailMap"), WorldDetailMap);
		WorldCloudMapMID->SetTextureParameterValue(TEXT("CloudDetailMap"), WorldDetailMap);
		bMade = true;
	}
	// The clouds' organisation (CloudOrg.ush): drawn with the cloud map, in its layout and size, from under
	// slonk.Clouds.OrgTopKm (fading in over its last 40%: from higher its cells are under a pixel, and the hand-over to the
	// shell keeps the layer as it was).
	const float OrgGate = CVarCloudsOrganise.GetValueOnGameThread() != 0 && WorldOrgMapMID
		? 1.f - FMath::SmoothStep(0.6f * FMath::Max(CVarCloudsOrgTopKm.GetValueOnGameThread(), 1.f), FMath::Max(CVarCloudsOrgTopKm.GetValueOnGameThread(), 1.f),
			(float)((FVector::Dist(ViewLoc, GetActorLocation()) - GetRadiusCm()) / 1.0e5)) : 0.f;
	const bool bOrg = OrgGate > 0.f;
	if (bOrg && (!WorldOrgMap || WorldOrgMap->SizeX != Size))
	{
		WorldOrgMap = MakeCloudMapTarget(this, Size, RTF_RGBA16f, FLinearColor(0.5f, 0.f, 0.5f));
		WorldCloudsMID->SetTextureParameterValue(TEXT("CloudOrgMap"), WorldOrgMap);
		WorldOrgMapMID->SetTextureParameterValue(TEXT("CloudMap"), WorldCloudMap);
		WorldOrgMapMID->SetTextureParameterValue(TEXT("CloudDetailMap"), WorldDetailMap);
		bWorldOrgDrawn = false;
	}
	// (Bound again whenever the maps are remade or the organisation's map is to be drawn afresh: the maps may have been
	// remade while it was gated off.)
	if (bOrg && (bMade || !bWorldOrgDrawn))
	{
		WorldOrgMapMID->SetTextureParameterValue(TEXT("CloudMap"), WorldCloudMap);
		WorldOrgMapMID->SetTextureParameterValue(TEXT("CloudDetailMap"), WorldDetailMap);
	}
	// (Drawn with the cloud map only: one not yet drawn has both drawn now.)
	if (bOrg && !bWorldOrgDrawn) { bMade = true; }
	if (!bOrg) { bWorldOrgDrawn = false; }
	if (!WorldFlashMap)
	{
		// (512 a side: a flash far off at 256 was a few blocky texels. Drawn every slonk.Clouds.MapEvery frames on any world
		// whose storms carry lightning, the style's, whether a storm is in view or not.)
		WorldFlashMap = MakeCloudMapTarget(this, 512, RTF_R16f, FLinearColor::Black);
		WorldCloudsMID->SetTextureParameterValue(TEXT("CloudFlashMap"), WorldFlashMap);
		bWorldFlashLit = false;
	}
	// The map's frame, as a giant's deck map's: the plane tangent to the ground under the camera, out to the reach.
	const FTransform Frame = GetCloudFrame();
	const FVector Centre = GetActorLocation();
	const double AltKm = (FVector::Dist(ViewLoc, Centre) - GetRadiusCm()) / 1.0e5;
	const FVector N0 = Frame.InverseTransformVectorNoScale((ViewLoc - Centre).GetSafeNormal());
	FVector E1 = FVector::CrossProduct(FVector::ZAxisVector, N0);
	E1 = E1.SizeSquared() > 1.0e-10 ? E1.GetSafeNormal() : FVector::XAxisVector;
	const FVector E2 = FVector::CrossProduct(N0, E1);
	const float W = WorldCloudReachKm(AltKm) / FMath::Max(RadiusKm, 1.f);
	// When the maps are drawn: at once wherever the camera has gone a twentieth of the map's reach since they were, or the
	// reach has changed by a twentieth (after a jump straight up the map drawn for the ground would cover a disc far short
	// of the shell's); every slonk.Clouds.MapEvery frames while a weather map fades in (over the one before, or the first
	// coming in from none: the detail map holds its storm by the map's strength); and as the field changes otherwise than
	// the layer carries it on between drawings (MapCarry, SlonkWorldCarried: the map and the detail's two phases all go
	// round at the wind's rate), as when a phase is born anew elsewhere, once that is half the cloud map's finest texel
	// (in radians of the wind's travel times the most a latitude drifts, 4); else every 16 frames (the phases' crossfade,
	// over hours of the game's clock), and never more often than every slonk.Clouds.MapEvery frames. (Drawn as the field
	// moved, at the game's usual clock, 60 times, some 0.1 km a frame on an Earth, the maps were drawn every 2 to 4 frames
	// from a few hundred km up.)
	float AdvNow = 0.f, BlendNow = 1.f;
	FLinearColor DAdvNow(0.f, 0.f, 0.f, 0.f);
	CloudMID->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("WeatherAdvect")), AdvNow);
	CloudMID->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("WeatherBlend")), BlendNow);
	CloudMID->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("DetailAdvect")), DAdvNow);
	const double Ang = FMath::Atan(W);
	const double Facing = FVector::DotProduct(N0, WorldCloudN0Drawn);
	// (Also at once where the field has been carried back, a new map come in with its carrying begun again, or carried a
	// twentieth of the map's reach since the cloud map was drawn: the layer would read the maps from far off.)
	const double MapGone = (double)AdvNow - (double)WorldCloudMapAdv;
	const bool bJumped = bMade || Facing < FMath::Cos(0.05 * Ang) || FMath::Abs(W - WorldCloudWDrawn) > 0.05f * WorldCloudWDrawn
		|| MapGone < 0.0 || MapGone * 4.0 > 0.05 * Ang;
	const uint64 Every = (uint64)FMath::Max(CVarCloudsMapEvery.GetValueOnGameThread(), 1);
	const uint64 Since = GFrameCounter >= WorldCloudMapFrame ? GFrameCounter - WorldCloudMapFrame : Every;
	const double DetailGone = (double)AdvNow - (double)WorldCloudAdvDrawn.X;
	const double StrayKm = FMath::Max(FMath::Abs(DAdvNow.R - WorldCloudAdvDrawn.Y - DetailGone), FMath::Abs(DAdvNow.G - WorldCloudAdvDrawn.Z - DetailGone))
		* 4.0 * (double)RadiusKm;
	const double HalfTexelKm = 0.5 * 0.08 * (double)W * (double)RadiusKm * 2.0 / (double)Size;
	const bool bFading = BlendNow < 1.f || (WeatherMap && WeatherStrength < 1.f);
	const bool bDue = Since >= Every && (bFading || StrayKm > HalfTexelKm || Since >= FMath::Max<uint64>(Every, 16));
	// (Due with the camera gone at all since, both maps now about where it is: the map's edge, where the layer thins out
	// to the shell, then stays centred on the camera as the shell's band is, never more than a few frames' travel off.
	// Due by time alone over a still camera, the detail map this frame and the cloud map, which reads it, the next, so no
	// frame carries both.)
	const bool bDrifted = Facing < FMath::Cos(0.002 * Ang) || FMath::Abs(W - WorldCloudWDrawn) > 0.002f * WorldCloudWDrawn;
	const bool bMoved = bJumped || (bDue && bDrifted);
	const bool bDrawDetail = bMoved || (bDue && !bWorldCloudMapPending);
	const bool bDrawCloud = bMoved || bWorldCloudMapPending;
	bWorldCloudMapPending = !bMoved && bDrawDetail;
	if (bMoved)
	{
		WorldCloudN0Drawn = N0;
		WorldCloudWDrawn = W;
	}
	// The lightning's map, every slonk.Clouds.MapEvery frames while there is lightning (and once more as it ends, black).
	float LRate = 0.f, LBright = 0.f;
	CloudMID->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("LightningRate")), LRate);
	CloudMID->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("LightningBrightness")), LBright);
	const bool bLit = LRate > 0.f && LBright > 0.f;
	// (Drawn after the clouds are rebuilt, every frame: a flash rises within a few, and every second frame stepped it.)
	const bool bFlashPP = CVarCloudsFlashPP.GetValueOnGameThread() != 0 && EnsureWorldFlashPP();
	const bool bDrawFlash = (bLit || bWorldFlashLit) && (bMoved || GFrameCounter >= WorldFlashFrame + (bFlashPP ? 1 : Every) || GFrameCounter < WorldFlashFrame);
	UMaterialInstanceDynamic* L = WorldCloudsMID.Get();
	// The maps' frame on every instance as the maps are drawn in it.
	if (bMoved)
	{
		for (UMaterialInstanceDynamic* M : { L, WorldCloudMapMID.Get(), WorldDetailMapMID.Get(), WorldFlashMapMID.Get(), WorldOrgMapMID.Get() })
		{
			if (!M) { continue; }
			M->SetVectorParameterValue(TEXT("DeckN0"), FLinearColor(N0.X, N0.Y, N0.Z, 0.f));
			M->SetVectorParameterValue(TEXT("DeckE1"), FLinearColor(E1.X, E1.Y, E1.Z, 0.f));
			M->SetVectorParameterValue(TEXT("DeckE2"), FLinearColor(E2.X, E2.Y, E2.Z, 0.f));
			M->SetScalarParameterValue(TEXT("DeckW"), W);
		}
	}
	// The shell's own weather, as it has it now (its maps, how far they are carried and faded, the detail's phases, the
	// style's cover and colour, its storms' look and lightning), so the two lay their clouds out alike: on the layer each
	// frame, on a map's instance as it is drawn (each change queues its instance's work on the render thread).
	static const FName Scalars[] = { TEXT("WeatherAdvect"), TEXT("WeatherAdvectPrev"), TEXT("WeatherBlend"), TEXT("WeatherGroundOn"),
		TEXT("WeatherStrength"), TEXT("Coverage"), TEXT("CloudDeck"), TEXT("DetailScale"), TEXT("StormCover"), TEXT("LightningBrightness"),
		TEXT("LightningRate"), TEXT("LightningScale"), TEXT("TermOn") };
	static const FName Vectors[] = { TEXT("DetailAdvect"), TEXT("DetailSeed0"), TEXT("DetailSeed1"), TEXT("CloudColor"), TEXT("StormTint"),
		TEXT("StormGlow"), TEXT("LightningColor"), TEXT("CoverA"), TEXT("CoverBias"), TEXT("CoverShareH"), TEXT("CoverShareS"),
		TEXT("CoverDetail"), TEXT("DeckFace"), TEXT("DeckWave"), TEXT("DeckMode"), TEXT("TermTau"), TEXT("TermH"), TEXT("TermR"), TEXT("TermO3") };
	static const FName Textures[] = { TEXT("WeatherMap"), TEXT("WeatherMapPrev"), TEXT("WeatherFlow"), TEXT("WeatherFlowPrev"),
		TEXT("WeatherDrift"), TEXT("WeatherGround"), TEXT("WeatherGroundPrev") };
	TArray<UMaterialInstanceDynamic*, TInlineAllocator<4>> Copy;
	Copy.Add(L);
	if (bDrawDetail) { Copy.Add(WorldDetailMapMID.Get()); }
	if (bDrawCloud) { Copy.Add(WorldCloudMapMID.Get()); }
	if (bDrawFlash) { Copy.Add(WorldFlashMapMID.Get()); }
	if (bDrawCloud && bOrg) { Copy.Add(WorldOrgMapMID.Get()); }
	for (const FName& N : Scalars)
	{
		float V = 0.f;
		if (!CloudMID->GetScalarParameterValue(FHashedMaterialParameterInfo(N), V)) { continue; }
		for (UMaterialInstanceDynamic* M : Copy) { M->SetScalarParameterValue(N, V); }
	}
	// (The flashes whole in the clouds in depth, and so in their flash pass, which takes the layer's: the shell's share of a
	// Venus's, seen from over its deck, taken back out.)
	if (const float Share = ShellLightningShare(); Share < 1.f && LBright > 0.f) { L->SetScalarParameterValue(TEXT("LightningBrightness"), LBright / Share); }
	for (const FName& N : Vectors)
	{
		FLinearColor V;
		if (!CloudMID->GetVectorParameterValue(FHashedMaterialParameterInfo(N), V)) { continue; }
		for (UMaterialInstanceDynamic* M : Copy) { M->SetVectorParameterValue(N, V); }
	}
	for (const FName& N : Textures)
	{
		UTexture* V = nullptr;
		if (!CloudMID->GetTextureParameterValue(FHashedMaterialParameterInfo(N), V)) { continue; }
		for (UMaterialInstanceDynamic* M : Copy)
		{
			// (Only when it changed: the maps are made again only every so often.)
			UTexture* Had = nullptr;
			if (!M->GetTextureParameterValue(FHashedMaterialParameterInfo(N), Had, true) || Had != V) { M->SetTextureParameterValue(N, V); }
		}
	}
	// The layer's own: where it lies (from the planet's centre; its axes the cloud frame's), how thick and how pale, how
	// far it has come in over the shell (the hand-over), its look's settings and the camera.
	float BottomKm = 0.f, TopKm = 0.f;
	WorldCloudSpanKm(BottomKm, TopKm);
	const FVector X = Frame.TransformVectorNoScale(FVector::XAxisVector), Y = Frame.TransformVectorNoScale(FVector::YAxisVector), Z = Frame.TransformVectorNoScale(FVector::ZAxisVector);
	L->SetVectorParameterValue(TEXT("CloudX"), FLinearColor(X.X, X.Y, X.Z, 0.f));
	L->SetVectorParameterValue(TEXT("CloudY"), FLinearColor(Y.X, Y.Y, Y.Z, 0.f));
	L->SetVectorParameterValue(TEXT("CloudZ"), FLinearColor(Z.X, Z.Y, Z.Z, 0.f));
	L->SetVectorParameterValue(TEXT("PlanetCenter"), FLinearColor((float)Centre.X, (float)Centre.Y, (float)Centre.Z, 0.f));
	L->SetScalarParameterValue(TEXT("PlanetRadiusKm"), (float)(GetRadiusCm() / 1.0e5));
	L->SetScalarParameterValue(TEXT("LayerBottomCm"), BottomKm * 1.0e5f);
	L->SetScalarParameterValue(TEXT("LayerTopCm"), TopKm * 1.0e5f);
	L->SetScalarParameterValue(TEXT("CloudsTopCm"), FMath::Max(Style.CloudThicknessKm, 0.5f) * 1.0e5f);
	L->SetScalarParameterValue(TEXT("CloudsDensity"), FMath::Max(CVarCloudsDensity.GetValueOnGameThread(), 0.f) * FMath::Max(Style.CloudDensity, 0.f));
	L->SetScalarParameterValue(TEXT("CloudsAlbedo"), FMath::Clamp(CVarCloudsAlbedo.GetValueOnGameThread(), 0.f, 1.f));
	L->SetScalarParameterValue(TEXT("CloudsFade"), (1.f - CloudShellFade) * FMath::Clamp(2.f * WeatherStrength - 1.f, 0.f, 1.f));
	// (How far the layer marches a view ray inside it, ASlonkGameMode's: the clouds thin out short of it. 0 where no ray can
	// run far enough inside the layer for that to act, its longest chord short of where they start to thin: the fade
	// skipped.)
	const double Rb = (double)RadiusKm + BottomKm, Rt = (double)RadiusKm + TopKm;
	const float TraceKm = WorldCloudTraceKm(AltKm);
	L->SetScalarParameterValue(TEXT("CloudsTraceKm"), 0.6 * TraceKm >= 2.0 * FMath::Sqrt(FMath::Max(Rt * Rt - Rb * Rb, 0.0)) ? 0.f : TraceKm);
	L->SetScalarParameterValue(TEXT("CloudsNoiseCm"), FMath::Max(CVarCloudsNoiseKm.GetValueOnGameThread(), 0.5f) * 1.0e5f);
	L->SetScalarParameterValue(TEXT("CloudsLightGain"), FMath::Max(CVarCloudsLight.GetValueOnGameThread(), 0.f));
	// Where the shell takes its light (its sphere's radius, ApplyMaterials': the clouds' top, kept inside the sky), which
	// the layer is lit as if at; the sun; the body's axis (the rings' plane); the phase and the multiple scattering, tuned
	// live.
	L->SetScalarParameterValue(TEXT("CloudsRefKm"), FMath::Min(Style.CloudBaseKm + Style.CloudThicknessKm, Style.AtmosphereDepth * 0.1125f * RadiusKm));
	L->SetVectorParameterValue(TEXT("CloudsSunDir"), FLinearColor(CachedStarDirection.X, CachedStarDirection.Y, CachedStarDirection.Z, 0.f));
	const FVector Up = GetActorUpVector();
	L->SetVectorParameterValue(TEXT("BodyUp"), FLinearColor(Up.X, Up.Y, Up.Z, 0.f));
	L->SetVectorParameterValue(TEXT("CloudsPhase"), FLinearColor(CVarCloudsPhaseG.GetValueOnGameThread(), CVarCloudsPhaseG2.GetValueOnGameThread(),
		FMath::Clamp(CVarCloudsPhaseBlend.GetValueOnGameThread(), 0.f, 1.f), 0.f));
	L->SetVectorParameterValue(TEXT("CloudsScatter"), FLinearColor(FMath::Clamp(CVarCloudsMSContribution.GetValueOnGameThread(), 0.f, 1.f),
		FMath::Clamp(CVarCloudsMSOcclusion.GetValueOnGameThread(), 0.f, 1.f), FMath::Clamp(CVarCloudsMSEccentricity.GetValueOnGameThread(), 0.f, 1.f), 0.f));
	L->SetVectorParameterValue(TEXT("CloudsTune"), FLinearColor(FMath::Clamp(CVarCloudsColour.GetValueOnGameThread(), 0.f, 1.f),
		FMath::Max(CVarCloudsPuffs.GetValueOnGameThread(), 0.f), WorldCloudInside(AltKm), 0.f));
	// (Towers only where the storms are thunderheads, or charged air: dust and ash are the shell's to draw. None through a
	// deck world's deck, whose storms are in it: from orbit they stood out of a Venus's smooth tops as speckled patches.)
	const bool bTowers = StormKind == EStormKind::Thunder || StormKind == EStormKind::Ion;
	const float Towers = bTowers ? FMath::Max(CVarCloudsStorms.GetValueOnGameThread(), 0.f) * (1.f - FMath::SmoothStep(0.8f, 1.f, Style.CloudDeck)) : 0.f;
	L->SetVectorParameterValue(TEXT("CloudsShape"), FLinearColor(Towers,
		bHazyMoon ? 0.f : FMath::Max(CVarCloudsCirrus.GetValueOnGameThread(), 0.f), FMath::Max(CVarCloudsNear.GetValueOnGameThread(), 0.f), 0.f));
	const FVector CamRel = ViewLoc - Centre;
	L->SetVectorParameterValue(TEXT("DeckCamera"), FLinearColor((float)CamRel.X, (float)CamRel.Y, (float)CamRel.Z, 0.f));
	// A flash close by lights the cloud about it (UPlanetLightningComponent's glow, from the planet's centre), eased over
	// a few frames (EaseNearGlow); the storms' flashes from the flash map, each lighting slonk.Clouds.FlashKm about it.
	FVector GlowRel; FLinearColor Glow; float GlowReachM = 0.f;
	EaseNearGlow(World->GetDeltaSeconds(), GlowRel, Glow, GlowReachM);
	L->SetVectorParameterValue(TEXT("NearFlashPos"), FLinearColor((float)GlowRel.X, (float)GlowRel.Y, (float)GlowRel.Z, 0.f));
	L->SetVectorParameterValue(TEXT("NearFlashLight"), Glow);
	L->SetScalarParameterValue(TEXT("NearFlashKm"), FMath::Max(GlowReachM / 1000.f, 1.f) * 3.f);
	// The flashes drawn after the clouds are rebuilt (SlonkWorldFlashPP), fed the layer's own frame, maps and lightning; the
	// layer's own then dark. On only while there is lightning to draw.
	// (Fed at the end, once the layer's parameters are all set for this frame.)
	const bool bFlashPPOn = bFlashPP && (bLit || Glow.R > 0.f || Glow.G > 0.f || Glow.B > 0.f);
	if (!bFlashPP && WorldFlashPP) { WorldFlashPP->bEnabled = false; }
	if (bDrawFlash) { WorldFlashMapMID->SetScalarParameterValue(TEXT("FlashSize"), FMath::Max(CVarCloudsFlashKm.GetValueOnGameThread(), 1.f) / FMath::Max(RadiusKm, 1.f)); }
	// Drawn now, for this frame's march: the detail before the cloud map, which reads it.
	if (bDrawDetail)
	{
		WorldCloudMapFrame = GFrameCounter;
		WorldCloudAdvDrawn = FVector(AdvNow, DAdvNow.R, DAdvNow.G);
		WorldDetailMapMID->SetScalarParameterValue(TEXT("CloudMapPass"), CVarCloudsDetailDebug.GetValueOnGameThread() != 0 ? 2.f : 1.f);
		UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, WorldDetailMap, WorldDetailMapMID);
		bWorldDetailDrawnDebug = CVarCloudsDetailDebug.GetValueOnGameThread() != 0;
	}
	if (bDrawCloud)
	{
		WorldCloudMapAdv = AdvNow;
		UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, WorldCloudMap, WorldCloudMapMID);
		// The clouds' organisation, from the cloud map just drawn (so it shares its carrying): the sun two hours ago (heaps
		// follow the ground's heating, which lags it), the cells' and the streets' sizes from the style's cloud base (the
		// boundary layer's depth, which sets them: a closed cell some 12 times as wide as the layer is deep, an open one some
		// 20, rows some 2.5 apart; the cells' lattice is 1 / 0.74 of the cells it cuts on the sphere), how finely the view
		// resolves them, the spin's sense (none for a world turning one face to its star), and whether the ground layer holds
		// the land.
		if (bOrg)
		{
			UMaterialInstanceDynamic* O = WorldOrgMapMID.Get();
			const double Lag = FMath::Clamp((double)SpinDegPerSec * 7200.0, -45.0, 45.0);
			const FVector SunNow = Frame.InverseTransformVectorNoScale(CachedStarDirection);
			const FVector SunThen = (bWeatherRequested && !IsTidallyLocked()) ? SunNow.RotateAngleAxis(Lag, FVector::ZAxisVector) : SunNow;
			O->SetVectorParameterValue(TEXT("OrgSun"), FLinearColor((float)SunThen.X, (float)SunThen.Y, (float)SunThen.Z, 0.f));
			// (From the cloud base the style rolled, at sea level: the lift over the land, which raises the whole layer,
			// would size a marine deck's cells by the uplands' height.)
			const float BaseKm = FMath::Max(Style.CloudBaseKm - CloudBaseLiftKm, 0.f) + 0.3f;
			// (The style's cloud base as rolled, before its lift over the land, is the layer's bottom at sea level, some twice
			// a marine boundary layer's depth on an Earth: so a closed cell's lattice of 16 times it and 0.3 km cuts cells some 21 to 33 km across there, some 27
			// times the boundary layer's depth (the lattice some 37), near the 30 to 40 satellites find; open cells stand
			// in deeper layers, a cold outbreak's, 1.7 times.)
			const float CellKm = CVarCloudsOrgCellKm.GetValueOnGameThread() > 0.f ? CVarCloudsOrgCellKm.GetValueOnGameThread() : FMath::Clamp(16.f * BaseKm, 20.f, 60.f);
			const float OpenKm = CVarCloudsOrgOpenKm.GetValueOnGameThread() > 0.f ? CVarCloudsOrgOpenKm.GetValueOnGameThread() : 1.7f * CellKm;
			const float StreetKm = CVarCloudsOrgStreetKm.GetValueOnGameThread() > 0.f ? CVarCloudsOrgStreetKm.GetValueOnGameThread() : FMath::Clamp(2.5f * BaseKm, 3.f, 10.f);
			O->SetVectorParameterValue(TEXT("OrgKm"), FLinearColor(CellKm, OpenKm, StreetKm, 0.f));
			float FovDeg = 90.f;
			if (PC->PlayerCameraManager) { FovDeg = PC->PlayerCameraManager->GetFOVAngle(); }
			FVector2D Vp(1600.f, 900.f);
			if (GEngine && GEngine->GameViewport) { GEngine->GameViewport->GetViewportSize(Vp); }
			const float PixRad = 2.f * 2.f * FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(FovDeg, 5.f, 170.f)) * 0.5f) / FMath::Max(Vp.X, 64.f);
			O->SetVectorParameterValue(TEXT("OrgView"), FLinearColor((float)AltKm, PixRad, WorldCloudInside(AltKm), 0.f));
			const int32 Dbg = CVarCloudsOrgDebug.GetValueOnGameThread();
			O->SetVectorParameterValue(TEXT("OrgMisc"), FLinearColor(1.f, Dbg >= 3 ? (float)Dbg : 0.f, IsTidallyLocked() ? 0.f : (SpinDegPerSec >= 0.f ? 1.f : -1.f), 0.f));
			O->SetScalarParameterValue(TEXT("OrgGroundKnown"), WeatherGround && WeatherSpec.bTerrain ? 1.f : 0.f);
			O->SetScalarParameterValue(TEXT("PlanetRadiusKm"), (float)(GetRadiusCm() / 1.0e5));
			O->SetScalarParameterValue(TEXT("CloudsNoiseCm"), FMath::Max(CVarCloudsNoiseKm.GetValueOnGameThread(), 0.5f) * 1.0e5f);
			O->SetScalarParameterValue(TEXT("LayerBottomCm"), FMath::Max(Style.CloudBaseKm, 0.f) * 1.0e5f);
			UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, WorldOrgMap, O);
			bWorldOrgDrawn = true;
			WorldOrgDrawnDebug = Dbg;
			bWorldOrgCopiedDetailDebug = bWorldDetailDrawnDebug;
		}
	}
	// (The organisation as the layer reads it: on once its map is drawn, how far in by height, a closed cell's deck
	// thinned to slonk.Clouds.OrgThin of its height; its rims' thinning and width, and the debug views.)
	L->SetVectorParameterValue(TEXT("CloudsOrg"), FLinearColor(bOrg && bWorldOrgDrawn ? 1.f : 0.f, OrgGate,
		FMath::Clamp(CVarCloudsOrgThin.GetValueOnGameThread(), 0.2f, 1.f), 0.f));
	L->SetVectorParameterValue(TEXT("CloudsOrgShape"), FLinearColor(FMath::Clamp(CVarCloudsOrgRim.GetValueOnGameThread(), 0.f, 0.98f),
		FMath::Clamp(CVarCloudsOrgRimWidth.GetValueOnGameThread(), 0.02f, 0.8f),
		(float)CVarCloudsOrgDebug.GetValueOnGameThread(), 0.f));
	L->SetVectorParameterValue(TEXT("CloudsDeck"), CloudDeckLayers());
	// (How far the field has been carried since the cloud map was drawn: the layer reads the maps where they had it.)
	L->SetScalarParameterValue(TEXT("MapCarry"), FMath::Max(AdvNow - WorldCloudMapAdv, 0.f));
	// (And since the detail map was: on a redraw by time alone it is drawn the frame before the cloud map, and read with the
	// cloud map's carry it stood a whole redraw's travel downwind for that frame.)
	L->SetScalarParameterValue(TEXT("DetailCarry"), FMath::Max(AdvNow - (float)WorldCloudAdvDrawn.X, 0.f));
	if (bDrawFlash)
	{
		WorldFlashFrame = GFrameCounter;
		bWorldFlashLit = bLit;
		UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, WorldFlashMap, WorldFlashMapMID);
	}
	// The layer's parameters as they now are for this frame, whole, to the passes that read the clouds' density themselves
	// (each copy clears its instance's and re-makes its resources, so only while each is in use): the flash pass, before
	// the layer's own flashes are put out, and the sun's light function, asked for by the game mode earlier this frame
	// (GetCloudShadowLF), its own two parameters set again after.
	if (bFlashPP)
	{
		if (bFlashPPOn) { WorldFlashPPMID->CopyParameterOverrides(L); }
		WorldFlashPP->bEnabled = bFlashPPOn;
		WorldFlashPPFrame = GFrameCounter;
		L->SetScalarParameterValue(TEXT("LightningBrightness"), 0.f);
		L->SetVectorParameterValue(TEXT("NearFlashLight"), FLinearColor::Black);
	}
	if (CloudShadowLFMID && CloudShadowLFFrame + 1 >= GFrameCounter)
	{
		CloudShadowLFMID->CopyParameterOverrides(L);
		CloudShadowLFMID->SetVectorParameterValue(TEXT("CloudShadowLF"), CloudShadowLFParams);
		CloudShadowLFMID->SetScalarParameterValue(TEXT("CloudShadowLFFloor"), CloudShadowLFFloor);
	}
}

UMaterialInterface* APlanetBody::GetCloudShadowLF(float Strength, float OpticalDepthScale)
{
	UMaterialInstanceDynamic* L = WorldCloudsMID.Get();
	if (!L || Strength <= 0.f || !UsesWorldClouds() || CVarCloudsGroundShadow.GetValueOnGameThread() == 0) { return nullptr; }
	if (!CloudShadowLFMID)
	{
		if (bCloudShadowLFMissing) { return nullptr; }
		static const TCHAR* Package = TEXT("/Game/Slonk/Materials/M_LF_CloudShadow");
		UMaterialInterface* Mat = FPackageName::DoesPackageExist(Package) ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Slonk/Materials/M_LF_CloudShadow.M_LF_CloudShadow")) : nullptr;
		if (!Mat)
		{
			bCloudShadowLFMissing = true;
			UE_LOG(LogTemp, Log, TEXT("%s: M_LF_CloudShadow not usable: no cloud shadows on the ground from high up"), *GetDisplayName());
			return nullptr;
		}
		CloudShadowLFMID = UMaterialInstanceDynamic::Create(Mat, this);
	}
	// (The layer's parameters are copied to it at the end of UpdateWorldClouds, later this frame, once they are all set:
	// the light function reads the clouds' density as the layer's shadow rays do, so the two shadow alike. Its own two set
	// here and again after each copy, which clears them.)
	CloudShadowLFFrame = GFrameCounter;
	CloudShadowLFParams = FLinearColor(FMath::Clamp(Strength, 0.f, 1.f), (float)FMath::Clamp(CVarCloudsGroundShadowSamples.GetValueOnGameThread(), 1, 8),
		FMath::Max(OpticalDepthScale, 0.f), 0.f);
	CloudShadowLFFloor = FMath::Clamp(CVarCloudsGroundShadowFloor.GetValueOnGameThread(), 0.f, 1.f);
	CloudShadowLFMID->SetVectorParameterValue(TEXT("CloudShadowLF"), CloudShadowLFParams);
	CloudShadowLFMID->SetScalarParameterValue(TEXT("CloudShadowLFFloor"), CloudShadowLFFloor);
	return CloudShadowLFMID;
}

// A flash pass's instance of the material Name (in /Game/Slonk/Materials) and its own post-process, unbound: over the whole
// view while this world's clouds are drawn, off until it is fed. False (and Missing set, so it is not looked for again)
// if the material is not there: the clouds then draw their own flashes.
static bool MakeFlashPP(APlanetBody* Owner, const TCHAR* Name, const TCHAR* Whose, TObjectPtr<UMaterialInstanceDynamic>& MID,
	TObjectPtr<UPostProcessComponent>& PP, bool& bMissing)
{
	if (MID && PP) { return true; }
	if (bMissing) { return false; }
	const FString Package = FString::Printf(TEXT("/Game/Slonk/Materials/%s"), Name);
	UMaterialInterface* Mat = FPackageName::DoesPackageExist(Package) ? LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s.%s"), *Package, Name)) : nullptr;
	if (!Mat)
	{
		bMissing = true;
		UE_LOG(LogTemp, Log, TEXT("%s: %s not usable: %s draw their own flashes"), *Owner->GetDisplayName(), Name, Whose);
		return false;
	}
	// An unbound flash pass can be visible as soon as the planet loads, even
	// inside the ship. Prepare it before registration to avoid a frame of the
	// default post-process material on the first lightning update.
	Mat->EnsureIsComplete();
	MID = UMaterialInstanceDynamic::Create(Mat, Owner);
	PP = NewObject<UPostProcessComponent>(Owner, NAME_None, RF_Transient);
	PP->bUnbound = true;
	PP->BlendWeight = 1.f;
	PP->Priority = 0.f;
	PP->bEnabled = false;
	PP->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, MID));
	PP->RegisterComponent();
	return true;
}

bool APlanetBody::EnsureWorldFlashPP()
{
	return MakeFlashPP(this, TEXT("M_PP_CloudFlash"), TEXT("the clouds in depth"), WorldFlashPPMID, WorldFlashPP, bWorldFlashPPMissing);
}

bool APlanetBody::EnsureGiantFlashPP()
{
	return MakeFlashPP(this, TEXT("M_PP_GiantFlash"), TEXT("the giant's decks"), GiantFlashPPMID, GiantFlashPP, bGiantFlashPPMissing);
}

bool APlanetBody::UsesGiantFace() const
{
	// (Worn before its map is made, and after it is dropped: its bands are its own, its storms and ovals the map's, faded
	// in with it over its first two seconds, WeatherStrength. Swapped for it as the map came, the giant changed its look
	// in one frame.)
	return IsGiant() && GiantFaceMID && CVarGiantFace.GetValueOnGameThread() != 0;
}

UMaterialInstanceDynamic* APlanetBody::DeckMID(bool bDetail) const
{
	if (UsesGiantFace()) { return bDetail ? GiantFaceDetailMID.Get() : GiantFaceMID.Get(); }
	return bDetail ? DetailSurfaceMID.Get() : SurfaceMID.Get();
}

void APlanetBody::UpdateGiantFace()
{
	if (!GiantFaceMID) { return; }
	// On the deck or off it (its map made or dropped, slonk.Giant.Face changed), and the shell with it.
	// (ApplyMaterials puts the deck's instance on and sets the shell to match: its clouds, storms and lightning left to
	// the face while it is worn.)
	if (UsesGiantFace() != bGiantFaceShown) { ApplyMaterials(); }
	if (!bGiantFaceShown) { return; }
	// The map's frame (the cloud shell's) in the world's axes, as the world turns; the rings' plane; the bands the map is
	// laid in (PlanetWeather.cpp: a sine of latitude this many times round); the look's settings.
	const FTransform Frame = GetCloudFrame();
	const FVector X = Frame.TransformVectorNoScale(FVector::XAxisVector), Y = Frame.TransformVectorNoScale(FVector::YAxisVector), Z = Frame.TransformVectorNoScale(FVector::ZAxisVector);
	const FVector Up = GetActorUpVector();
	// (The style's band scale, which the map is laid out at: the same before the map as after.)
	const float Bands = FMath::Max(Style.BandScale * 0.45f, 4.f);
	const FLinearColor Tune(CVarGiantStretch.GetValueOnGameThread(), CVarGiantWarp.GetValueOnGameThread(), CVarGiantContrast.GetValueOnGameThread(), 0.f);
	for (UMaterialInstanceDynamic* Face : GiantMIDs())
	{
		Face->SetVectorParameterValue(TEXT("CloudX"), FLinearColor(X.X, X.Y, X.Z, 0.f));
		Face->SetVectorParameterValue(TEXT("CloudY"), FLinearColor(Y.X, Y.Y, Y.Z, 0.f));
		Face->SetVectorParameterValue(TEXT("CloudZ"), FLinearColor(Z.X, Z.Y, Z.Z, 0.f));
		Face->SetVectorParameterValue(TEXT("BodyUp"), FLinearColor(Up.X, Up.Y, Up.Z, 0.f));
		Face->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(CachedStarDirection.X, CachedStarDirection.Y, CachedStarDirection.Z, 0.f));
		Face->SetScalarParameterValue(TEXT("GiantBands"), Bands);
		Face->SetVectorParameterValue(TEXT("GiantTune"), Tune);
		// (Its flashes as big as the decks' own, slonk.Giant.DeckFlashKm, in the planet's radii.)
		Face->SetScalarParameterValue(TEXT("LightningSize"), FMath::Max(CVarGiantDeckFlashKm.GetValueOnGameThread(), 1.f) / FMath::Max(RadiusKm, 1.f));
		Face->SetScalarParameterValue(TEXT("GiantFilaments"), CVarGiantFilaments.GetValueOnGameThread());
		Face->SetScalarParameterValue(TEXT("GiantAlbedo"), CVarGiantAlbedo.GetValueOnGameThread());
		Face->SetScalarParameterValue(TEXT("GiantRelief"), FMath::Max(CVarGiantRelief.GetValueOnGameThread(), 0.f));
		Face->SetScalarParameterValue(TEXT("GiantDebug"), (float)CVarGiantDebug.GetValueOnGameThread());
		// (As bright as sunlit cloud, by day or night.)
		Face->SetScalarParameterValue(TEXT("GiantDebugBright"), AuroraSunlit * 0.3f);
		Face->SetScalarParameterValue(TEXT("WeatherStrength"), WeatherMap ? WeatherStrength : 0.f);
	}
}

void APlanetBody::DropWeatherMaps()
{
	bWeatherRequested = false;
	WeatherMap = nullptr;
	WeatherFlowMap = nullptr;
	WeatherMapPrev = nullptr;
	WeatherFlowPrev = nullptr;
	WeatherDriftMap = nullptr;
	WeatherGround = nullptr;
	WeatherGroundPrev = nullptr;
	WeatherGroundImage.Reset();
	WeatherSpare.Reset();
	WeatherImage.Reset();
	WeatherFlowImage.Reset();
	bCoverBiasKnown = false;
	WeatherJob.Reset();
	WeatherSpec.Ground.Reset();
	WeatherStrength = 0.f;
	WeatherBlend = 1.f;
	// The shell's instance and the clouds in depth hold the maps too (setting none keeps what an instance holds): the texel
	// of no weather on them in their place, so the maps are freed. And the maps drawn from them, made again when next
	// drawn (a giant's deck map and a world's cloud map are 8 MB each).
	UTexture2D* NoMap = CloudMID || WorldCloudsMID || GiantDecksMID ? GetNoWeatherMap() : nullptr;
	for (UMaterialInstanceDynamic* M : { CloudMID.Get(), WorldCloudsMID.Get(), WorldCloudMapMID.Get(), WorldDetailMapMID.Get(), WorldFlashMapMID.Get(), WorldOrgMapMID.Get() })
	{
		if (!M || !NoMap) { continue; }
		for (const TCHAR* N : { TEXT("WeatherMap"), TEXT("WeatherMapPrev"), TEXT("WeatherFlow"), TEXT("WeatherFlowPrev"), TEXT("WeatherDrift"),
			TEXT("WeatherGround"), TEXT("WeatherGroundPrev") })
		{
			M->SetTextureParameterValue(N, NoMap);
		}
	}
	if (NoMap && WorldCloudsMID)
	{
		for (const TCHAR* N : { TEXT("CloudMap"), TEXT("CloudDetailMap"), TEXT("CloudFlashMap"), TEXT("CloudOrgMap") }) { WorldCloudsMID->SetTextureParameterValue(N, NoMap); }
		if (WorldCloudMapMID) { WorldCloudMapMID->SetTextureParameterValue(TEXT("CloudDetailMap"), NoMap); }
		if (WorldOrgMapMID) { for (const TCHAR* N : { TEXT("CloudMap"), TEXT("CloudDetailMap") }) { WorldOrgMapMID->SetTextureParameterValue(N, NoMap); } }
	}
	if (NoMap && GiantDecksMID)
	{
		GiantDecksMID->SetTextureParameterValue(TEXT("DeckMap"), NoMap);
		GiantDecksMID->SetTextureParameterValue(TEXT("FlashMap"), NoMap);
	}
	WorldCloudMap = nullptr;
	WorldDetailMap = nullptr;
	WorldFlashMap = nullptr;
	WorldOrgMap = nullptr;
	bWorldOrgDrawn = false;
	GiantDeckMap = nullptr;
	GiantFlashMap = nullptr;
	if (CloudMID)
	{
		CloudMID->SetScalarParameterValue(TEXT("WeatherStrength"), 0.f);
		CloudMID->SetScalarParameterValue(TEXT("FlowStrength"), 0.f);
		SetWeatherTextures();
		UpdateWeatherMotion();
	}
}

void APlanetBody::SetStormsForDebug(uint8 Forced)
{
	ForcedStorms = Forced;
	// A look still resolved from the archetype is resolved again (the same rolls come out); one held (a world lit by
	// the frontier, its people or flora set) has only its storms rolled again.
	if (bStyleFromArchetype) { ApplyAppearance(); }
	else { RollStorms(ResolvedArchetype, StyleHash()); ApplyMaterials(); }
	RemakeWeather();
}

void APlanetBody::RemakeWeather()
{
	if (WeatherFuture.IsValid()) { WeatherFuture.Wait(); WeatherFuture = TFuture<void>(); }
	DropWeatherMaps();
	LODTimer = 0.f;
	// A giant's painted bands take their number from its jets when its look is resolved: resolve it again (the same
	// rolls come out), so its deck and its map agree with the setting now.
	if (IsGiant() && bStyleFromArchetype) { ApplyAppearance(); }
}

void APlanetBody::RequestWeatherMap(const FLinearColor& Seed)
{
	bWeatherRequested = true;
	FPlanetWeatherSpec Spec;
	Spec.Seed = FVector(Seed.R, Seed.G, Seed.B) * 0.37f;
	Spec.Scale = Style.CloudScale;
	// Ocean worlds run to long fronts; cold and thin-aired worlds to scattered masses. (The archetype as resolved: the
	// one asked for is Auto on every world rolled from its place, which gave every ocean world the scattered masses.)
	Spec.Fronts = ResolvedArchetype == EPlanetArchetype::Ocean ? 0.7f : (ResolvedArchetype == EPlanetArchetype::Terrestrial ? 0.5f : 0.3f);
	// Giants: zones and belts by latitude, festooned, with a few storm ovals; the type channel is zone against belt.
	Spec.Zonal = IsGiant() ? 1.f : 0.f;
	Spec.BandScale = Style.BandScale;
	// How the air goes round: the cells and their storms, a giant's jets, a locked world's rising air under its star.
	if (CVarWeatherCirculation.GetValueOnGameThread() != 0) { Spec.Circulation = GetCirculation(); }
	// (A one-cell world's deck superrotates as far as its sky is one deck: SlonkWeather::DriftAt.)
	Spec.Superrotation = Style.bClouds ? FMath::SmoothStep(0.8f, 1.f, Style.CloudDeck) : 0.f;
	// Its storms, of its kind, in the map's alpha.
	Spec.Storms = StormKind;
	Spec.StormAmount = StormAmount;
	// An ion storm's ring lies on its auroral ovals, about its magnetic poles (none on a world with no field).
	Spec.MagAxis = Aurora.Field.Axis;
	Spec.MagOffset = Aurora.Field.Offset;
	Spec.OvalColat = SlonkAurora::MeanOvalColat(Aurora);
	// Its ground, where it has relief (not a giant's deck): its land, mountains, seas and warmth shape its weather,
	// read once on the first map's thread and kept; its warmth only where it has a climate.
	if (!IsGiant() && Style.ReliefFraction > 0.f)
	{
		Spec.bTerrain = true;
		Spec.Terrain = MakeTerrainParams();
		Spec.bClimate = SlonkGenome::HasClimate(ResolvedArchetype);
	}
	// The weather is laid out over the ground and turned onto the shell as it lies now (it has drifted round since
	// play began); while the weather moves, the shell holds still and the weather does the moving.
	Spec.GroundYawDeg = CloudYawDeg;
	Spec.Time = WeatherNow();
	UE_LOG(LogTemp, Log, TEXT("%s: circulation: %s; storms: %s %.2f%s; weather %s"), *GetDisplayName(), *SlonkWeather::Describe(Spec.Circulation), SlonkWeather::StormName(StormKind), StormAmount,
		Spec.bTerrain ? TEXT("; shaped by its ground") : TEXT(""), Spec.Circulation.WindRate > 0.f ? *FString::Printf(TEXT("moving, %.0f m/s jets"), Spec.Circulation.WindRate * RadiusKm * 1000.f) : TEXT("still"));
	WeatherSpec = Spec;
	// 20 km texels on an Earth, 40 on a small world: the cells are a few texels, the fronts hundreds.
	WeatherW = RadiusKm > 4000.f ? 2048 : 1024;
	WeatherH = WeatherW / 2;
	// The drift the materials carry the map on by between its makings, by latitude.
	TArray<FColor> Drift;
	SlonkWeather::DriftImage(Spec, 4, 256, Drift);
	WeatherDriftMap = SlonkWeather::MakeTexture(Drift, 4, 256, *FString::Printf(TEXT("WeatherDrift_%s"), *GetName()));
	SetWeatherTextures();
	StartWeatherJob();
}

void APlanetBody::StartWeatherJob()
{
	TSharedPtr<FWeatherJob, ESPMode::ThreadSafe> Job = MakeShared<FWeatherJob, ESPMode::ThreadSafe>();
	Job->Spec = WeatherSpec;
	Job->Spec.Time = WeatherNow();
	WeatherJob = Job;
	const int32 W = WeatherW, H = WeatherH;
	const FString Dump = FPlatformMisc::GetEnvironmentVariable(TEXT("SLONK_DUMP_WEATHER")).IsEmpty() ? FString() : FPaths::ProjectSavedDir() / TEXT("Weather") / GetName() + TEXT(".png");
	WeatherFuture = Async(EAsyncExecution::ThreadPool, [Job, W, H, Dump]()
	{
		FPlanetWeatherSpec& Spec = Job->Spec;
		// The ground does not change: read on the first map and kept for those after.
		if (Spec.bTerrain && !Spec.Ground.IsValid()) { Spec.Ground = MakeShared<FWeatherGround, ESPMode::ThreadSafe>(SlonkWeather::ReadGround(Spec.Terrain, Spec.bClimate)); }
		// (A ground layer only where there is ground: on a giant's deck it would hold nothing.)
		TArray<FColor> Map, Flow, GroundLayer;
		SlonkWeather::Generate(Spec, W, H, Map, &Flow, nullptr, Spec.bTerrain ? &GroundLayer : nullptr);
		if (!Dump.IsEmpty()) { SlonkWeather::SavePng(Map, W, H, Dump); }
		// The mips made here too, so the game thread only hands them over.
		Job->Map = SlonkWeather::MakeImage(MoveTemp(Map), W, H);
		Job->Flow = SlonkWeather::MakeImage(MoveTemp(Flow), W, H);
		if (Spec.bTerrain) { Job->Ground = SlonkWeather::MakeImage(MoveTemp(GroundLayer), SlonkWeather::GroundW, SlonkWeather::GroundH); }
	});
}

void APlanetBody::AdoptWeatherMap(FWeatherJob& Job)
{
	// Into textures no map shows now where there are some (written on the render thread, no texture made), else new.
	auto Place = [this](const TSharedPtr<FWeatherImage, ESPMode::ThreadSafe>& Img, const TCHAR* Name) -> UTexture2D*
	{
		if (!Img.IsValid() || !Img->IsValid()) { return nullptr; }
		const TSharedRef<const FWeatherImage, ESPMode::ThreadSafe> Ref = Img.ToSharedRef();
		while (WeatherSpare.Num() > 0)
		{
			UTexture2D* Tex = WeatherSpare.Pop();
			if (SlonkWeather::UpdateTexture(Tex, Ref)) { return Tex; }
		}
		return SlonkWeather::MakeTexture(*Img, *FString::Printf(TEXT("%s_%s"), Name, *GetName()));
	};
	UTexture2D* Map = Place(Job.Map, TEXT("Weather"));
	UTexture2D* Flow = Place(Job.Flow, TEXT("WeatherFlow"));
	// (A map that could not be placed is tried again a while later, not every frame.)
	if (!Map) { WeatherSinceMap = 0.f; return; }
	const bool bFirst = WeatherMap == nullptr;
	if (bFirst)
	{
		WeatherMapPrev = Map; WeatherFlowPrev = Flow;
		WeatherPrevTime = Job.Spec.Time;
		WeatherBlend = 1.f;
		UE_LOG(LogTemp, Log, TEXT("%s: weather map %dx%d ready"), *GetName(), WeatherW, WeatherH);
	}
	else
	{
		// The map before last is let go of (its textures kept for the next), and the shell fades from the one shown
		// till now to the new one, both carried on to the time now.
		auto Spare = [this](UTexture2D* T) { if (T && T != WeatherMap && T != WeatherFlowMap) { WeatherSpare.Add(T); } };
		Spare(WeatherMapPrev); Spare(WeatherFlowPrev);
		WeatherMapPrev = WeatherMap; WeatherFlowPrev = WeatherFlowMap;
		WeatherPrevTime = WeatherMapTime;
		WeatherBlend = 0.f;
	}
	// The ground layer, in two textures turn about: the new one written into the one the shell has finished fading from
	// (none to fade from on the first map: it is both), the one shown till now kept to fade from.
	UTexture2D* GroundTex = nullptr;
	if (Job.Ground.IsValid() && Job.Ground->IsValid())
	{
		UTexture2D* Free = bFirst ? nullptr : WeatherGroundPrev.Get();
		if (Free && Free != WeatherGround && SlonkWeather::UpdateTexture(Free, Job.Ground.ToSharedRef())) { GroundTex = Free; }
		else { GroundTex = SlonkWeather::MakeTexture(*Job.Ground, *FString::Printf(TEXT("WeatherGround_%s_%d"), *GetName(), WeatherMapGeneration)); }
	}
	WeatherGroundPrev = bFirst ? GroundTex : WeatherGround.Get();
	WeatherGround = GroundTex;
	WeatherGroundImage = Job.Ground;
	WeatherMap = Map;
	WeatherFlowMap = Flow;
	WeatherMapTime = Job.Spec.Time;
	WeatherImage = Job.Map;
	// (The CPU reads the wind only for the clouds' organisation's regimes, `weather goto closed|open|streets`: a copy of
	// the flow map's mip 2 kept, half a MiB on a 2048 map, not the map and its mips, which a queued texture update may
	// still be reading.)
	WeatherFlowImage.Reset();
	if (Job.Flow.IsValid() && Job.Flow->IsValid())
	{
		const int32 Lv = Job.Flow->Mips.Num() > 2 && (Job.Flow->W >> 2) >= 2 && (Job.Flow->H >> 2) >= 2 ? 2 : 0;
		TSharedRef<FWeatherImage, ESPMode::ThreadSafe> Small = MakeShared<FWeatherImage, ESPMode::ThreadSafe>();
		Small->W = Job.Flow->W >> Lv; Small->H = Job.Flow->H >> Lv;
		Small->Mips.Add(Job.Flow->Mips[Lv]);
		if (Small->IsValid()) { WeatherFlowImage = Small; }
	}
	WeatherSpec.Time = Job.Spec.Time;
	// (The ground it read kept for the maps after: unless the land was worn since, and is to be read again.)
	if (Job.Spec.Ground.IsValid() && Job.Spec.Terrain.Land == WeatherSpec.Terrain.Land) { WeatherSpec.Ground = Job.Spec.Ground; }
	WeatherSinceMap = 0.f;
	++WeatherMapGeneration;
	SetWeatherTextures();
	UpdateWeatherMotion();
	// A debug view on is drawn again for the new map.
	if (WeatherView != EWeatherView::Off) { SetWeatherView(WeatherView); }
}

void APlanetBody::PollWeatherMap(float DeltaTime)
{
	WeatherSinceMap += DeltaTime;
	if (WeatherFuture.IsValid() && WeatherFuture.IsReady())
	{
		WeatherFuture = TFuture<void>();
		TSharedPtr<FWeatherJob, ESPMode::ThreadSafe> Job = MoveTemp(WeatherJob);
		if (Job.IsValid() && bWeatherRequested) { AdoptWeatherMap(*Job); }
	}
	else if (!WeatherFuture.IsValid() && WeatherMap && IsWeatherMoving() && WeatherSinceMap >= 1.5f && GetWeatherAdvect() >= 4.f * PI / FMath::Max(WeatherW, 256))
	{
		// The weather has gone on far enough since its map was made for the map carried on to stray from it by about a
		// texel (the patterns go about half the wind's way: 4 pi over the map's width of the wind, 40 km of it on an
		// Earth): made again for the time now, one at a time and a second and a half apart at most. What the ground
		// holds in place (a mountain's cloud, a cool sea's deck, a desert's clear sky) is laid back over its ground till
		// then (the ground layer), all but its detail finer than the layer's texels. About every 20 s at the usual 60
		// times, every second and a half at 3600 times.
		StartWeatherJob();
	}
	if (WeatherMap && WeatherStrength < 1.f)
	{
		// Fade the map in over the shell's own noise rather than swapping the sky in one frame.
		WeatherStrength = FMath::Min(1.f, WeatherStrength + DeltaTime * 0.5f);
		if (CloudMID) { CloudMID->SetScalarParameterValue(TEXT("WeatherStrength"), WeatherStrength); }
	}
	// From each map to the next over a second (done before the next can come).
	if (WeatherBlend < 1.f) { WeatherBlend = FMath::Min(1.f, WeatherBlend + DeltaTime / 1.f); }
	UpdateWeatherMotion();
	// A debug view, once drawn: shown in place of the clouds, as bright as sunlit cloud (and as bright by night).
	if (WeatherDebugFuture.IsValid() && WeatherDebugFuture.IsReady())
	{
		WeatherDebugFuture = TFuture<void>();
		const bool bStale = WeatherDebugTaskView != WeatherView || WeatherDebugTaskGeneration != WeatherMapGeneration;
		if (WeatherView != EWeatherView::Off && bStale)
		{
			// Another view was asked for meanwhile, or the map was made again: draw that instead.
			WeatherDebugPixels.Reset();
			SetWeatherView(WeatherView);
		}
		else if (WeatherDebugPixels.IsValid() && WeatherView != EWeatherView::Off)
		{
			WeatherDebugMap = SlonkWeather::MakeTexture(*WeatherDebugPixels, WeatherW, WeatherH, *FString::Printf(TEXT("WeatherDebug_%s"), *GetName()));
			if (CloudMID && WeatherDebugMap)
			{
				CloudMID->SetTextureParameterValue(TEXT("WeatherDebug"), WeatherDebugMap);
				CloudMID->SetScalarParameterValue(TEXT("DebugView"), 1.f);
				float SunLux = 30.f;
				for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It) { if (const ULightComponent* L = It->GetLightComponent()) { SunLux = L->Intensity; break; } }
				CloudMID->SetScalarParameterValue(TEXT("DebugBrightness"), SunLux / PI * 0.75f);
			}
			UE_LOG(LogTemp, Log, TEXT("%s: weather view %s"), *GetDisplayName(), SlonkWeather::ViewLegend(WeatherView));
		}
		WeatherDebugPixels.Reset();
	}
	// The shell draws its clouds along the wind once the flow map is in, as the map fades in.
	if (CloudMID)
	{
		const float FlowIn = WeatherFlowMap ? WeatherStrength : 0.f;
		CloudMID->SetScalarParameterValue(TEXT("FlowStrength"), FlowIn);
		// The hand-built shell's puffs shade its own noise's clouds, not these: off as these come in (0.45 its own).
		CloudMID->SetScalarParameterValue(TEXT("PuffStrength"), 0.45f * (1.f - FlowIn));
	}
}

void APlanetBody::SetNightLights(float Intensity)
{
	// The style is resolved once more from the seed (the same values) and then kept, so a later appearance pass
	// does not roll the lights away again.
	if (bStyleFromArchetype) { ResolveStyleFromArchetype(); bStyleFromArchetype = false; }
	// Who lived here and whether there were towns, to rebuild them only if that changes (not for a dimming).
	const bool bHadCities = HasCities();
	const FCivilization Was = GetPeople();
	Style.NightLightIntensity = Intensity;
	// A people whose lights go out is gone; one that never had electric light is not put out by this.
	if (Intensity <= 0.f && Civ.bInhabited && Civ.GroundLights > 0.f) { Civ.bInhabited = false; }
	// With no people of its own, whoever lights it is the Federation's: their lights, not a gone people's colour.
	if (!Civ.bInhabited) { Style.NightLightColor = SlonkCivs::Colonists().LightColor; }
	for (UMaterialInstanceDynamic* M : SurfaceMIDs())
	{
		if (!M) { continue; }
		M->SetScalarParameterValue(TEXT("NightLightIntensity"), GroundGlow());
		M->SetVectorParameterValue(TEXT("NightLightColor"), Style.NightLightColor);
	}
	if (Terrain)
	{
		ApplyTerrainMaterialParams();
		// A colony founded (or a world gone dark) brings its towns or takes them away; the rocks follow.
		Terrain->SetScatterOptions(Terrain->GetScatterSettings().bEnabled, Terrain->GetScatterSettings().Density, HasCities(), GroundLife(), GetPeople());
		// What grows there as the style resolved again rolled it (the same, unless its strangeness or its star changed),
		// and what stands there.
		Terrain->SetFlora(FloraProfile);
		Terrain->SetLandmarks(LandmarkProfile);
		ConfigureFauna();
	}
	const FCivilization& Now = GetPeople();
	if (HasCities() != bHadCities || Now.bInhabited != Was.bInhabited || Now.bGlassed != Was.bGlassed || Now.bColonists != Was.bColonists || Now.Age != Was.Age || Now.Organic != Was.Organic
		|| Now.Massing != Was.Massing || Now.Figure != Was.Figure || Now.BodyScale != Was.BodyScale)
	{
		ApplyBuildingParams();
		ClearCities();
	}
}

void APlanetBody::SetLightsLeft(float Share)
{
	Share = FMath::Clamp(Share, 0.f, 1.f);
	if (FMath::IsNearlyEqual(Share, LightsLeft, 0.001f)) { return; }
	LightsLeft = Share;
	// (Only the lights: who lives there, and what they have built, is as it was.)
	ShowLights();
	ApplyBuildingParams();
}

void APlanetBody::ShowLights()
{
	for (UMaterialInstanceDynamic* M : SurfaceMIDs()) { if (M) { M->SetScalarParameterValue(TEXT("NightLightIntensity"), GroundGlow()); } }
	if (Terrain) { Terrain->SetScalarParameter(TEXT("NightLightIntensity"), GroundGlow()); Terrain->SetScalarParameter(TEXT("LampsLit"), LampsLit()); }
}

void APlanetBody::UpdateLights()
{
	// Electric light alone: nobody sees a hearth from orbit.
	const float Most = GetPeople().GroundLights > 2.f ? FMath::Max(CVarOrbitLights.GetValueOnGameThread(), 1.f) : 1.f;
	float Far = 1.f;
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (Most > 1.f && Style.NightLightIntensity > 0.f && PC)
	{
		FVector ViewLoc; FRotator ViewRot;
		PC->GetPlayerViewPoint(ViewLoc, ViewRot);
		const double Km = FMath::Max((FVector::Dist(ViewLoc, GetActorLocation()) - GetRadiusCm()) / 1.0e5, 1.0);
		Far = FMath::Clamp((float)FMath::Pow(Km / 30.0, 0.55), 1.f, Most);
	}
	if (FMath::Abs(Far - LightsFar) <= 0.02f * LightsFar && !(Far == 1.f && LightsFar != 1.f)) { return; }
	LightsFar = Far;
	ShowLights();
}

bool APlanetBody::IsNamedWorldInhabited(UWorld* World, const FString& Name)
{
	if (!World) { return false; }
	for (TActorIterator<APlanetBody> B(World); B; ++B) { if (B->GetDisplayName() == Name) { return B->IsInhabited(); } }
	return false;
}

const FCivilization& APlanetBody::GetPeople() const
{
	static const FCivilization Settlers = SlonkCivs::Colonists();
	static const FCivilization Nobody;
	// (A gone people's world somebody lights is the settlers' now; what was there is under what they build.)
	return Civ.bInhabited ? Civ : (Style.NightLightIntensity > 0.f ? Settlers : (Civ.bGlassed ? Civ : Nobody));
}

void APlanetBody::SetPeople(const FCivilization& People)
{
	if (bStyleFromArchetype) { ResolveStyleFromArchetype(); bStyleFromArchetype = false; }
	Civ = People;
	Style.NightLightIntensity = People.bInhabited ? People.GroundLights : 0.f;
	Style.NightLightColor = People.LightColor;
	for (UMaterialInstanceDynamic* M : SurfaceMIDs())
	{
		if (!M) { continue; }
		M->SetScalarParameterValue(TEXT("NightLightIntensity"), GroundGlow());
		M->SetVectorParameterValue(TEXT("NightLightColor"), Style.NightLightColor);
	}
	ApplyTerrainMaterialParams();
	if (Terrain)
	{
		Terrain->SetScatterOptions(Terrain->GetScatterSettings().bEnabled, Terrain->GetScatterSettings().Density, HasCities(), GroundLife(), GetPeople());
		// And what grows there, as the style resolved again rolled it, and what stands there.
		Terrain->SetFlora(FloraProfile);
		Terrain->SetLandmarks(LandmarkProfile);
	}
	ConfigureFauna();
	ApplyBuildingParams();
	ClearCities();
}

void APlanetBody::ApplyBuildingParams()
{
	if (!BuildingMID) { return; }
	const FCivilization& P = GetPeople();
	BuildingMID->SetVectorParameterValue(TEXT("ToneA"), P.ToneA);
	BuildingMID->SetVectorParameterValue(TEXT("ToneB"), P.ToneB);
	BuildingMID->SetVectorParameterValue(TEXT("LightColor"), P.LightColor);
	BuildingMID->SetScalarParameterValue(TEXT("WindowLit"), P.WindowLit);
	BuildingMID->SetScalarParameterValue(TEXT("WindowGlow"), P.WindowGlow * LightsLeft);
	BuildingMID->SetScalarParameterValue(TEXT("LampsLit"), LampsLit());
	BuildingMID->SetScalarParameterValue(TEXT("Organic"), P.Organic);
	BuildingMID->SetScalarParameterValue(TEXT("Age"), (float)(uint8)P.Age);
	BuildingMID->SetScalarParameterValue(TEXT("BodyScale"), P.BodyScale);
	BuildingMID->SetScalarParameterValue(TEXT("Ruin"), P.bGlassed ? 1.f : 0.f);
	// Their trees, and the gardens on their roofs, are of the world's own green.
	BuildingMID->SetVectorParameterValue(TEXT("LeafColor"), FMath::Lerp(Style.LandColor, Style.LandColor2, 0.08f));
}

bool APlanetBody::HasCities() const
{
	return (Civ.HasTowns() || Style.NightLightIntensity > 0.f) && !IsGiant() && Style.ReliefFraction > 0.f && CityReachKm > 0.f;
}

float APlanetBody::GroundLife() const
{
	return GroundLifeOf(ResolvedArchetype, Style.bAtmosphere);
}

float APlanetBody::GroundLifeOf(EPlanetArchetype Kind, bool bAtmosphere)
{
	// Nothing grows without air, whatever the kind: a hand-tuned style can take a world's atmosphere away.
	if (!bAtmosphere) { return 0.f; }
	switch (Kind)
	{
	case EPlanetArchetype::Terrestrial:
	case EPlanetArchetype::Ocean: return 1.f;
	case EPlanetArchetype::Desert: return 0.25f;
	default: return 0.f;
	}
}

void APlanetBody::UpdateNearCollision(const FVector& ViewLocal, bool bForce)
{
	if (BuildingsNear.Num() == 0) { return; }
	const FVector View = ViewLocal;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const bool bPinned = Now < CityPinUntil;
	if (!bForce && FVector::Dist(View, CityNearCentre) < 15000.0 && bPinned == bCityPinApplied) { return; }
	CityNearCentre = View;
	bCityPinApplied = bPinned;
	const double NearStart = FPlatformTime::Seconds();
	const double ReachSq = FMath::Square(50000.0);		// 500 m
	for (int32 K = 0; K < BuildingsNear.Num(); ++K)
	{
		UHierarchicalInstancedStaticMeshComponent* H = BuildingsNear[K];
		if (!H) { continue; }
		TArray<FTransform> Near;
		for (const FTransform& Tm : CityInstances[K])
		{
			// Round the view, and round a pinned spot (a transporter's destination) while its pin lasts.
			if (FVector::DistSquared(Tm.GetLocation(), View) < ReachSq || (bPinned && FVector::DistSquared(Tm.GetLocation(), CityPinLocal) < ReachSq)) { Near.Add(ToCityFrame(Tm)); }
		}
		if (H->GetInstanceCount() > 0) { H->ClearInstances(); }
		PlaceAtCityOrigin(H);
		if (Near.Num() > 0) { H->AddInstances(Near, false, false); }
	}
	if (SlonkPerf::IsRecording()) { SlonkPerf::Sample(TEXT("Cities.Near.ms"), (FPlatformTime::Seconds() - NearStart) * 1000.0); }
}

void APlanetBody::PlaceAtCityOrigin(USceneComponent* C) const
{
	if (!C) { return; }
	UTownInstancesComponent::PlaceAt(*C, CityOriginLocal, Body ? Body->GetComponentScale() : FVector::OneVector);
}

void APlanetBody::PrepareGroundCollisionAt(const FVector& WorldPos, float Seconds)
{
	// Pinned for a while: the refresh round the camera (every 0.7 s, once it has moved 150 m) would otherwise
	// drop the destination's buildings again before a transport's arrival trace runs.
	CityPinLocal = Body ? Body->GetComponentTransform().InverseTransformPosition(WorldPos) * Body->GetComponentScale() : WorldPos - GetActorLocation();
	CityPinUntil = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0) + Seconds;
	UpdateNearCollision(CityNearCentre.X < 1.0e29 ? CityNearCentre : CityPinLocal, true);
	// And the rocks there, which are otherwise solid only round someone already on the ground.
	if (Terrain) { Terrain->PinSolidRocks(WorldPos, Seconds); }
}

void APlanetBody::ClearCities()
{
	for (UHierarchicalInstancedStaticMeshComponent* H : BuildingSets) { if (H && H->GetInstanceCount() > 0) { H->ClearInstances(); } }
	for (UHierarchicalInstancedStaticMeshComponent* H : BuildingsNear) { if (H && H->GetInstanceCount() > 0) { H->ClearInstances(); } }
	for (TArray<FTownBuilding>& K : CityInstances) { K.Reset(); }
	CityNearCentre = FVector(1.0e30, 0.0, 0.0);
	CityActiveTowns.Reset();
	CityTreedTowns.Reset();
	TownsMap = nullptr;
	if (Terrain) { Terrain->SetTowns(nullptr, 0.f); }
	CityCentreLocal = FVector(1.0e30, 0.0, 0.0);
	++CityGeneration;
}

void APlanetBody::ShowTowns(TConstArrayView<TPair<uint32, float>> Paved)
{
	TArray<FColor> Px;
	SlonkCities::PackTowns(Paved, Px);
	TownsMap = SlonkWeather::MakeTexture(Px, SlonkCities::TownMapSide, SlonkCities::TownMapSide, TEXT("TownMap"));
	if (Terrain) { Terrain->SetTowns(TownsMap, TownsNearCm()); }
}

void APlanetBody::UpdateCities(const FVector& ViewLoc, float DeltaTime)
{
	// A finished build lands first.
	if (CityFuture.IsValid() && CityFuture.IsReady())
	{
		CityFuture = TFuture<void>();
		if (CityPending.IsValid() && CityPending->Generation == CityGeneration)
		{
			if (BuildingSets.Num() == 0)
			{
				if (UMaterialInterface* Mat = SlonkMaterials::LoadOrFallback(BuildingMaterial, TEXT("Building"), false))
				{
					BuildingMID = UMaterialInstanceDynamic::Create(Mat, this);
					ApplyBuildingParams();
				}
				for (int32 K = 0; K < (int32)EBuildingKind::Count; ++K)
				{
					UHierarchicalInstancedStaticMeshComponent* H = NewObject<UTownInstancesComponent>(this, *FString::Printf(TEXT("Buildings%d"), K));
					H->SetupAttachment(GetRootComponent());
					H->SetUsingAbsoluteScale(true);		// the root carries the sphere's scale; instances are planet-local cm
					H->SetMobility(EComponentMobility::Movable);
					H->SetStaticMesh(SlonkBuildings::GetMesh((EBuildingKind)K));
					H->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					H->SetGenerateOverlapEvents(false);
					H->CastShadow = true;
					H->bReceivesDecals = false;
					H->bAffectDistanceFieldLighting = false;
					H->SetCullDistances(0, (EBuildingKind)K == EBuildingKind::Tree ? 600000 : (int32)(CityReachKm * 100000.f));
					H->NumCustomDataFloats = 6;		// as M_Building reads them (building_material.py)
					if (BuildingMID) { H->SetMaterial(0, BuildingMID); }
					H->RegisterComponent();
					BuildingSets.Add(H);
				}
				for (int32 K = 0; K < (int32)EBuildingKind::Count; ++K)
				{
					// Each shape's own hulls; a fire is walked round, not stood on.
					if ((EBuildingKind)K == EBuildingKind::Fire) { BuildingsNear.Add(nullptr); continue; }
					UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("BuildingsNear%d"), K));
					C->SetupAttachment(GetRootComponent());
					C->SetUsingAbsoluteScale(true);
					C->SetMobility(EComponentMobility::Movable);
					C->SetStaticMesh(SlonkBuildings::GetMesh((EBuildingKind)K));
					C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
					C->SetCollisionProfileName(TEXT("BlockAll"));
					C->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);		// the crew's boots
					C->SetGenerateOverlapEvents(false);
					C->SetVisibility(false);		// collision only: the visual copy is in Buildings
					C->SetHiddenInGame(true);
					C->CastShadow = false;
					C->RegisterComponent();
					BuildingsNear.Add(C);
				}
			}
			// (Or the same towns, nearer now and with their trees; or the first to be looked for, of which there may be none: the
			// ground is told that too, or it paves by the land alone.)
			if (CityPending->Towns.Difference(CityActiveTowns).Num() > 0 || CityActiveTowns.Difference(CityPending->Towns).Num() > 0 || CityPending->Treed.Difference(CityTreedTowns).Num() > 0 || !TownsMap)
			{
				const double ShowStart = FPlatformTime::Seconds();
				for (TArray<FTownBuilding>& Ks : CityInstances) { Ks.Reset(); }
				// The components move to the ground the towns were built round; their instances go in relative to it.
				CityOriginLocal = CityPending->Origin;
				TArray<FTransform> Local;
				for (int32 K = 0; K < BuildingSets.Num(); ++K)
				{
					UHierarchicalInstancedStaticMeshComponent* H = BuildingSets[K];
					const TArray<FTownBuilding>& Inst = CityPending->Instances[K];
					H->ClearInstances();
					PlaceAtCityOrigin(H);
					if (Inst.Num() > 0)
					{
						Local.Reset(Inst.Num());
						for (const FTransform& T : Inst) { Local.Add(ToCityFrame(T)); }
						H->AddInstances(Local, false, false);
						for (int32 i = 0; i < Inst.Num(); ++i)
						{
							// Its size in metres, its kind (a fire burns, a footing has no windows), how deep it stands, and its number.
							const FVector Sc = Inst[i].GetScale3D();
							const float Data[6] = { (float)Sc.X, (float)Sc.Y, (float)Sc.Z, (float)K, Inst[i].SinkM, Inst[i].Seed };
							H->SetCustomData(i, Data, false);
						}
						H->MarkRenderStateDirty();
					}
					CityInstances[K] = Inst;
				}
				CityActiveTowns = CityPending->Towns;
				CityTreedTowns = CityPending->Treed;
				ShowTowns(CityPending->Paved);
				UpdateNearCollision(Body ? Body->GetComponentTransform().InverseTransformPosition(ViewLoc) * Body->GetComponentScale() : ViewLoc - GetActorLocation(), true);
				if (SlonkPerf::IsRecording()) { SlonkPerf::Sample(TEXT("Cities.Show.ms"), (FPlatformTime::Seconds() - ShowStart) * 1000.0); }
				int32 Built = 0;
				for (const TArray<FTownBuilding>& Ks : CityInstances) { Built += Ks.Num(); }
				const int32 Trees = CityInstances[(int32)EBuildingKind::Tree].Num();
				UE_LOG(LogTemp, Log, TEXT("%s: %d towns, %d buildings within %.0f km (and %d trees in their streets and gardens)"), *GetDisplayName(), CityPending->TownCount, Built - Trees, CityReachKm, Trees);
			}
		}
		CityPending.Reset();
	}
	if (BuildingMID)
	{
		// The material compares the sun with each instance's up in world space.
		BuildingMID->SetVectorParameterValue(TEXT("SunDirectionLocal"), FLinearColor(CachedStarDirection.X, CachedStarDirection.Y, CachedStarDirection.Z, 0.f));
	}
	CityTimer -= DeltaTime;
	if (CityTimer > 0.f || CityFuture.IsValid()) { return; }
	CityTimer = 0.7f;
	if (!HasCities()) { return; }
	// The root carries the sphere's scale: back to planet-local centimetres.
	const FVector Local = Body ? Body->GetComponentTransform().InverseTransformPosition(ViewLoc) * Body->GetComponentScale() : ViewLoc - GetActorLocation();
	UpdateNearCollision(Local, false);
	const double AltitudeCm = Local.Size() - GetRadiusCm();
	if (AltitudeCm > CityReachKm * 100000.0 * 4.0)
	{
		if (CityActiveTowns.Num() > 0) { ClearCities(); }
		return;
	}
	// Only re-enumerate once the view has moved a sixth of the reach.
	const FVector Centre = Local.GetSafeNormal() * GetRadiusCm();
	if (FVector::Dist(Centre, CityCentreLocal) < CityReachKm * 100000.0 / 6.0) { return; }
	CityCentreLocal = Centre;
	const FPlanetTerrainParams P = TerrainParams;
	const FCivilization Who = GetPeople();
	const double Reach = CityReachKm * 100000.0;
	// (Trees in the towns near enough to show them wherever the view goes before the next are laid out, and where anything grows.)
	const int32 MostTrees = GroundLife() > 0.2f ? 12000 : 0;
	const double TreesWithin = Reach / 6.0 + 600000.0;
	CityPending = MakeShared<FCityBuild, ESPMode::ThreadSafe>();
	CityPending->Generation = CityGeneration;
	CityPending->Origin = Centre;
	TSharedPtr<FCityBuild, ESPMode::ThreadSafe> Res = CityPending;
	CityFuture = Async(EAsyncExecution::ThreadPool, [P, Who, Centre, Reach, Res, MostTrees, TreesWithin]()
	{
		TArray<FTownSite> Towns;
		SlonkCities::EnumerateTowns(P, Who, Centre, Reach, Towns);
		Res->TownCount = Towns.Num();
		// (The nearest first: where there are more than may be built, those farthest off go without. They come cities first, and
		// where the cities alone were that many a town beside the view had no buildings.)
		Towns.Sort([&Centre](const FTownSite& A, const FTownSite& B) { return FVector::DistSquared(A.LocalCm, Centre) < FVector::DistSquared(B.LocalCm, Centre); });
		// (Laid out side by side, some at a time, and taken in their order up to the most there may be: one after another a
		// country of cities was some seconds coming. A quarter of the task workers: the terrain's builds have half of them
		// (UPlanetTerrainComponent::BuildSlots), and the rest are the frame's.)
		const int32 AtOnce = FMath::Clamp(FTaskGraphInterface::Get().GetNumWorkerThreads() / 4, 1, 8);
		// (And of trees, beside them.)
		constexpr int32 MostPlanted = 40000;
		int32 Built = 0, Planted = 0;
		for (int32 i0 = 0; i0 < Towns.Num() && Built <= 100000; i0 += AtOnce)
		{
			const int32 Num = FMath::Min(AtOnce, Towns.Num() - i0);
			TArray<TArray<TArray<FTownBuilding>>> Laid;
			Laid.SetNum(Num);
			ParallelFor(TEXT("Towns"), Num, 1, [&](int32 i)
			{
				Laid[i].SetNum((int32)EBuildingKind::Count);
				const double Off = FVector::Dist(Towns[i0 + i].LocalCm, Centre) - Towns[i0 + i].RadiusCm;
				SlonkCities::BuildTown(P, Who, Towns[i0 + i], Laid[i].GetData(), SlonkCities::MostInTown, Off < TreesWithin && Planted <= MostPlanted ? MostTrees : 0);
			}, EParallelForFlags::BackgroundPriority | EParallelForFlags::Unbalanced);
			for (int32 i = 0; i < Num; ++i)
			{
				if (Built > 100000) { break; }
				Res->Towns.Add(Towns[i0 + i].Seed);
				if (!Towns[i0 + i].bCliff) { Res->Paved.Add({ Towns[i0 + i].Seed, Towns[i0 + i].Strength }); }
				for (int32 K = 0; K < Laid[i].Num(); ++K)
				{
					const int32 N = Laid[i][K].Num();
					if ((EBuildingKind)K != EBuildingKind::Tree) { Built += N; }
					else if (N == 0 || Planted > MostPlanted) { continue; }
					else { Planted += N; Res->Treed.Add(Towns[i0 + i].Seed); }
					Res->Instances[K].Append(MoveTemp(Laid[i][K]));
				}
			}
		}
	});
}

float APlanetBody::PressureBarAt(double AltitudeCm) const
{
	const float ScaleKm = Style.AtmosphereScaleHeightKm > 0.f ? Style.AtmosphereScaleHeightKm : 20.f;
	return 10.f * FMath::Exp(-(float)(AltitudeCm / 100000.0) / ScaleKm);
}

void APlanetBody::SetLayerReachKm(float ReachKm, float FadeKm)
{
	if (FMath::IsNearlyEqual(LayerReachKm, ReachKm, 1.f) && FMath::IsNearlyEqual(LayerFadeKm, FadeKm, 1.f)) { return; }
	const bool bWasOn = LayerReachKm < 1.0e8f;
	LayerReachKm = ReachKm;
	LayerFadeKm = FadeKm;
	if (CloudMID)
	{
		CloudMID->SetScalarParameterValue(TEXT("LayerReachKm"), ReachKm);
		CloudMID->SetScalarParameterValue(TEXT("LayerFadeKm"), FadeKm);
	}
	if (bWasOn != (ReachKm < 1.0e8f)) { UpdateShellVisibility(); }
}

FTransform APlanetBody::GetCloudFrame() const
{
	const USceneComponent* Frame = CloudsMesh ? static_cast<const USceneComponent*>(CloudsMesh) : static_cast<const USceneComponent*>(Clouds);
	return Frame ? Frame->GetComponentTransform() : GetActorTransform();
}

float APlanetBody::CloudShadeAt(const FVector& WorldPos, const FVector& ToSunWorld, float* OutCover) const
{
	if (OutCover) { *OutCover = 0.f; }
	if (!Style.bClouds || Style.CloudThicknessKm <= 0.f || Style.CloudCoverage <= 0.f) { return 0.f; }
	// Where the sun's light crosses the middle of the layer on its way down to the place, and how high the sun stands.
	double SunUp = 1.0;
	const double LayerCm = GetRadiusCm() + ((double)Style.CloudBaseKm + 0.5 * (double)Style.CloudThicknessKm) * 1.0e5;
	const FVector Through = SlonkWeather::SunThroughLayer(WorldPos - GetActorLocation(), ToSunWorld, LayerCm, SunUp);
	// The map shown there once one is made, in the cloud shell's frame, carried on since it was made as the layer
	// carries it; the style's even sky till then, as the layer itself is drawn.
	FLinearColor Map(0.5f, 0.5f, 0.f, 0.f);
	const FVector Here = GetCloudFrame().InverseTransformVectorNoScale(Through);
	const FVector Was = SlonkWeather::Drifted(WeatherSpec, Here, -GetWeatherAdvect());
	const bool bMap = WeatherMap != nullptr && WeatherImage.IsValid() && WeatherImage->IsValid()
		&& SlonkWeather::SampleAll(WeatherImage->Pixels(), WeatherImage->W, WeatherImage->H, Was, Map);
	float Masses = Map.R, Cells = Map.G, Type = Map.B;
	// What the ground holds there laid back over its ground, as the materials lay it: its share taken off where the map
	// was carried from, and put back here (its masses, and its type, which the cover's cascade reads).
	float GHere = 0.5f, GWas = 0.5f, THere = 0.5f, TWas = 0.5f;
	if (bMap && WeatherGroundImage.IsValid() && WeatherGroundImage->IsValid()
		&& SlonkWeather::SampleAt(WeatherGroundImage->Pixels(), WeatherGroundImage->W, WeatherGroundImage->H, Here, GHere, THere)
		&& SlonkWeather::SampleAt(WeatherGroundImage->Pixels(), WeatherGroundImage->W, WeatherGroundImage->H, Was, GWas, TWas))
	{
		Masses = FMath::Clamp(Masses + GHere - GWas, 0.f, 1.f);
		Type = FMath::Clamp(Type + THere - TWas, 0.f, 1.f);
	}
	// (Where a world's own clouds in depth are drawn, the shell's cover, which they follow, as they come in: the cover's
	// cascade's mean where it is on.)
	const float Ours = bMap ? WorldCloudsIn() : 0.f;
	const SlonkWeather::FCoverCascade Cc = CoverCascade();
	const float Shell = Cc.bOn ? SlonkWeather::CloudCoverOf(Masses, Cells, Type, FMath::Clamp(Map.A, 0.f, 1.f) * WeatherStrength, Style.CloudDeck, Cc, WindSpeedAt(Was))
		: SlonkWeather::ShellCoverOf(Masses, Cells, Style.CloudCoverage, Style.CloudDeck);
	const float Cover = FMath::Lerp(SlonkWeather::CoverOf(Masses, Cells, Style.CloudCoverage, Style.CloudDeck, bMap ? WeatherStrength : 0.f),
		Shell, Ours);
	if (OutCover) { *OutCover = Cover; }
	float Shade = SlonkWeather::DeckShade(Cover);
	// And their storms' veil (dust, ash, a charged sheet, a thunderstorm's murk) low in the layer, as they draw it
	// (WorldClouds.ush: 1.2e-3 a metre at its densest, some 0.65 of that on average through the lowest 0.4 of the
	// layer, where the storm is over 0.05 to 0.5): the sun's light through it on its slant down.
	const float StormCover = GetStormLook().Cover;
	if (Ours > 0.f && StormCover > 0.f && WeatherSpec.Storms != EStormKind::None)
	{
		float BottomKm = 0.f, TopKm = 0.f;
		WorldCloudSpanKm(BottomKm, TopKm);
		const double Storm = FMath::SmoothStep(0.05, 0.5, (double)Map.A * WeatherStrength);
		const double Density = FMath::Max(CVarCloudsDensity.GetValueOnAnyThread(), 0.f) * FMath::Max(Style.CloudDensity, 0.f);
		const double Depth = 1.2e-3 * Density * StormCover * Storm * 0.65 * 0.4 * (TopKm - BottomKm) * 1.0e3 / FMath::Max(SunUp, 0.15);
		Shade = FMath::Max(Shade, (float)(1.0 - FMath::Exp(-Depth * Ours)));
	}
	return Shade;
}

FVector APlanetBody::OrgRegimesAt(const FVector& DirWorld) const
{
	if (!UsesWorldClouds() || !WeatherMap || !WeatherImage.IsValid() || !WeatherImage->IsValid()) { return FVector::ZeroVector; }
	// The place in the cloud shell's frame, and where the map shown there was carried from, as the cloud map reads it
	// (WorldClouds.ush's SlonkWorldFieldAt; the map before it, while the shell fades from it, left out).
	const FVector Here = GetCloudFrame().InverseTransformVectorNoScale(DirWorld).GetSafeNormal();
	const FVector Was = SlonkWeather::Drifted(WeatherSpec, Here, -GetWeatherAdvect());
	FLinearColor M;
	if (!SlonkWeather::SampleAll(WeatherImage->Pixels(), WeatherImage->W, WeatherImage->H, Was, M)) { return FVector::ZeroVector; }
	// What the ground holds laid back over its ground (its masses and its type: taken off where the map was carried from
	// and put back here), and its land, warmth and deck share here and upwind, as the organisation reads them.
	const bool bGroundImg = WeatherGroundImage.IsValid() && WeatherGroundImage->IsValid();
	const auto GroundAt = [this, bGroundImg](const FVector& D, FLinearColor& Out)
	{
		return bGroundImg && SlonkWeather::SampleAll(WeatherGroundImage->Pixels(), WeatherGroundImage->W, WeatherGroundImage->H, D, Out);
	};
	float Masses = M.R, Type = M.B;
	FLinearColor GHere(0.5f, 0.5f, 0.f, 0.6f), GWas = GHere;
	const bool bHere = GroundAt(Here, GHere);
	if (bHere && GroundAt(Was, GWas))
	{
		Masses = FMath::Clamp(Masses + GHere.R - GWas.R, 0.f, 1.f);
		Type = FMath::Clamp(Type + GHere.G - GWas.G, 0.f, 1.f);
	}
	SlonkWeather::FOrgPlace P;
	const SlonkWeather::FCoverCascade Cc = CoverCascade();
	P.Field = Cc.bOn ? SlonkWeather::CloudCoverFieldOf(Masses, M.G, Type, FMath::Clamp(M.A, 0.f, 1.f) * WeatherStrength, Style.CloudDeck, Cc, WindSpeedAt(Was))
		: SlonkWeather::ShellFieldOf(Masses, M.G, Style.CloudCoverage, Style.CloudDeck);
	P.Type = Type;
	P.Storm = FMath::Clamp(M.A, 0.f, 1.f) * WeatherStrength;
	// The wind there (the flow map carried as the map is), its speed and how far toward the equator it blows. (The
	// cirrus left at 0: the shell's comes and goes with its own noise, whose mean keeps it under where the organisation
	// minds it.)
	FVector Tw = FVector::CrossProduct(FVector::ZAxisVector, Here);
	Tw = Tw.SizeSquared() > 1.0e-8 ? Tw.GetSafeNormal() : FVector::YAxisVector;
	const FVector Ew = Tw, Nw = FVector::CrossProduct(Here, Ew);
	FLinearColor Fw(0.5f, 0.5f, 0.f, 0.f);
	if (WeatherFlowImage.IsValid() && WeatherFlowImage->IsValid()
		&& SlonkWeather::SampleAll(WeatherFlowImage->Pixels(), WeatherFlowImage->W, WeatherFlowImage->H, Was, Fw))
	{
		const FVector Wt = Ew * (2.0 * Fw.R - 1.0) + Nw * (2.0 * Fw.G - 1.0);
		if (Wt.SizeSquared() > 1.0e-6) { Tw = Wt.GetSafeNormal(); }
	}
	P.WindSpeed = FMath::Clamp(Fw.B * 1.6f, 0.f, 1.f);
	P.TowardEquator = (float)(-FMath::Sign(Here.Z) * FVector::DotProduct(Tw, Nw));
	FLinearColor GUp(0.5f, 0.5f, 0.f, 0.6f);
	GroundAt((Here - Tw * 0.025).GetSafeNormal(), GUp);
	// (The layer's warmth as it holds it: 0.2 + 0.8 of it, so as far as a quarter of the way under freezing.)
	P.Land = GHere.B;
	P.Warm = (GHere.A - 0.2f) / 0.8f;
	P.Sinks = GHere.G;
	P.LandUp = GUp.B;
	P.WarmUp = (GUp.A - 0.2f) / 0.8f;
	P.bGroundKnown = bHere && WeatherGround && WeatherSpec.bTerrain;
	// The latitude, and the sun two hours ago (the ground's heating lags it), as the organisation's map has them.
	P.LatitudeRad = (float)FMath::Asin(FMath::Clamp(Here.Z, -1.0, 1.0));
	P.bLatitudes = !IsTidallyLocked();
	const FVector SunNow = GetCloudFrame().InverseTransformVectorNoScale(CachedStarDirection);
	const double Lag = FMath::Clamp((double)SpinDegPerSec * 7200.0, -45.0, 45.0);
	const FVector SunThen = (bWeatherRequested && !IsTidallyLocked()) ? SunNow.RotateAngleAxis(Lag, FVector::ZAxisVector) : SunNow;
	P.SunUp = (float)FVector::DotProduct(Here, SunThen.GetSafeNormal());
	return SlonkWeather::OrgRegimes(P);
}

SlonkPrecip::FSkyOver APlanetBody::SkyOver(const FVector& WorldPos) const
{
	SlonkPrecip::FSkyOver Sky;
	if (!Style.bClouds || Style.CloudThicknessKm <= 0.f || Style.CloudCoverage <= 0.f) { return Sky; }
	// Straight up from the place, in the cloud shell's frame, and where the map shown there was carried from (as
	// CloudShadeAt reads it, there along the sun's way).
	const FVector Here = GetCloudFrame().InverseTransformVectorNoScale((WorldPos - GetActorLocation()).GetSafeNormal());
	const FVector Was = SlonkWeather::Drifted(WeatherSpec, Here, -GetWeatherAdvect());
	FLinearColor Map(0.5f, 0.5f, 0.f, 0.f);
	const bool bMap = WeatherMap != nullptr && WeatherImage.IsValid() && WeatherImage->IsValid()
		&& SlonkWeather::SampleAll(WeatherImage->Pixels(), WeatherImage->W, WeatherImage->H, Was, Map);
	// What the ground holds there (its share of the masses, R, and of the cloud's type, G), laid back over its ground.
	float GHere = 0.5f, GWas = 0.5f, THere = 0.5f, TWas = 0.5f;
	if (bMap && WeatherGroundImage.IsValid() && WeatherGroundImage->IsValid()
		&& SlonkWeather::SampleAt(WeatherGroundImage->Pixels(), WeatherGroundImage->W, WeatherGroundImage->H, Here, GHere, THere)
		&& SlonkWeather::SampleAt(WeatherGroundImage->Pixels(), WeatherGroundImage->W, WeatherGroundImage->H, Was, GWas, TWas))
	{
		Map.R = FMath::Clamp(Map.R + GHere - GWas, 0.f, 1.f);
		Map.B = FMath::Clamp(Map.B + THere - TWas, 0.f, 1.f);
	}
	const float In = bMap ? WeatherStrength : 0.f;
	// (Where a world's own clouds in depth are drawn, the shell's cover, which they follow, as they come in.)
	const SlonkWeather::FCoverCascade Cc = CoverCascade();
	const float Shell = Cc.bOn ? SlonkWeather::CloudCoverOf(Map.R, Map.G, Map.B, FMath::Clamp(Map.A, 0.f, 1.f) * WeatherStrength, Style.CloudDeck, Cc, WindSpeedAt(Was))
		: SlonkWeather::ShellCoverOf(Map.R, Map.G, Style.CloudCoverage, Style.CloudDeck);
	Sky.Cover = FMath::Lerp(SlonkWeather::CoverOf(Map.R, Map.G, Style.CloudCoverage, Style.CloudDeck, In), Shell, bMap ? WorldCloudsIn() : 0.f);
	Sky.Masses = FMath::Lerp(0.5f, Map.R, In);
	Sky.Cells = FMath::Lerp(0.5f, Map.G, In);
	// Before the map, the style's own sky: sheet where it is a deck.
	Sky.Sheet = FMath::Lerp(FMath::Clamp(Style.CloudDeck, 0.f, 1.f), Map.B, In);
	Sky.Kind = WeatherSpec.Storms;
	Sky.Storm = Sky.Kind != EStormKind::None ? Map.A * In : 0.f;
	// What the ground adds to the cloud's type where the place is (a cool sea's low deck), for the fog under it.
	Sky.GroundDeck = (THere - 0.5f) * In;
	return Sky;
}

FVector APlanetBody::CloudWindAt(const FVector& WorldPos, FVector* OutWorldCmS) const
{
	if (OutWorldCmS) { *OutWorldCmS = FVector::ZeroVector; }
	if (!bWeatherRequested || WeatherSpec.Circulation.WindRate <= 0.f) { return FVector::ZeroVector; }
	const FTransform Frame = GetWeatherFrame();
	const FVector Dir = Frame.InverseTransformVectorNoScale((WorldPos - GetActorLocation()).GetSafeNormal());
	const FVector Wind = SlonkWeather::WindAt(WeatherSpec, GetWeatherStorms(), Dir) * ((double)WeatherSpec.Circulation.WindRate * GetRadiusCm());
	if (OutWorldCmS) { *OutWorldCmS = Frame.TransformVectorNoScale(Wind); }
	return Wind;
}

void APlanetBody::UpdateSunDirectionParams()
{
	const FLinearColor SunDir(CachedStarDirection.X, CachedStarDirection.Y, CachedStarDirection.Z, 0.f);
	// The ring plane is the body's local XY, so shadows need the star bearing in each component's own frame
	// (the cloud shell is yawed relative to the body).
	auto LocalDir = [this](const USceneComponent* C)
	{
		const FVector L = C ? C->GetComponentTransform().InverseTransformVectorNoScale(CachedStarDirection).GetSafeNormal() : CachedStarDirection;
		return FLinearColor(L.X, L.Y, L.Z, 0.f);
	};
	const FLinearColor BodyLocal = LocalDir(Body);
	if (AtmosphereMID) { AtmosphereMID->SetVectorParameterValue(TEXT("SunDirection"), SunDir); }
	if (CloudMID)
	{
		CloudMID->SetVectorParameterValue(TEXT("SunDirection"), SunDir);
		CloudMID->SetVectorParameterValue(TEXT("SunDirectionLocal"), LocalDir(Clouds));
	}
	for (UMaterialInstanceDynamic* Mid : SurfaceMIDs())
	{
		Mid->SetVectorParameterValue(TEXT("SunDirection"), SunDir);
		Mid->SetVectorParameterValue(TEXT("SunDirectionLocal"), BodyLocal);
	}
	if (Terrain && bTerrainActive)
	{
		Terrain->SetVectorParameter(TEXT("SunDirection"), SunDir);
		Terrain->SetVectorParameter(TEXT("SunDirectionLocal"), BodyLocal);
	}
	if (RingMID)
	{
		RingMID->SetVectorParameterValue(TEXT("SunDirection"), SunDir);
		RingMID->SetVectorParameterValue(TEXT("SunDirectionLocal"), BodyLocal);
	}
}

void APlanetBody::ApplyAppearance()
{
	FSlonkScopeTimer SlonkTimer_(TEXT("ApplyAppearance PlanetBody"));
	if (bStyleFromArchetype)
	{
		ResolveStyleFromArchetype();
	}

	// Body is the root: set its world scale so the planet is exactly RadiusKm whatever the spawner did to the actor scale.
	const double RadiusCm = GetRadiusCm();
	Body->SetWorldScale3D(FVector(RadiusCm / MeshUnitRadius));
	// (Solid from under its deepest ground: at its radius, it was a floor nothing flown could pass over every crater that goes below that.)
	if (CollisionSphere) { CollisionSphere->SetSphereRadius((float)SolidRadiusCm(MakeTerrainParams()), false); }

	// Keep the cloud deck well inside the scattering layer (the volumetric atmosphere is ~AtmosphereDepth/4 deep).
	const float MaxCloudHeight = Style.bAtmosphere ? Style.AtmosphereDepth * 0.25f * 0.45f : Style.CloudHeightFraction;
	Clouds->SetRelativeScale3D(FVector(1.0 + FMath::Min(Style.CloudHeightFraction, MaxCloudHeight)));
	Atmosphere->SetRelativeScale3D(FVector(1.0 + Style.AtmosphereDepth));

	UpdateStarDirection();
	// A locked world's climate is laid about the star it was spawned round; its light comes from the nearest. In a
	// binary system the two could differ, and the terminator would not be where the climate put it: say so, once.
	if (Genome.bTidallyLocked && !bLockBearingChecked && GetWorld() && GetWorld()->IsGameWorld())
	{
		bLockBearingChecked = true;
		const FVector Lit = GetActorTransform().InverseTransformVectorNoScale(CachedStarDirection).GetSafeNormal();
		if (FVector::Dist(Lit, StarBearing.GetSafeNormal()) > 1.0e-3)
		{
			UE_LOG(LogTemp, Warning, TEXT("%s: tidally locked about a star bearing %.4f rad from the star that lights it"), *GetDisplayName(),
				FMath::Acos(FMath::Clamp(FVector::DotProduct(Lit, StarBearing.GetSafeNormal()), -1.0, 1.0)));
		}
	}
	BuildFarMeshes();
	ResolveAurora();
	ApplyMaterials();
	EnsureTerrain();
	BuildRings();
	UpdateShellVisibility();
}

FPlanetTerrainParams APlanetBody::MakeTerrainParams() const
{
	FPlanetTerrainParams P;
	const FPlanetStyle& S = Style;
	const double R = GetRadiusCm();
	const FVector L = const_cast<APlanetBody*>(this)->GetSeedLocation();
	P.Seed = FieldSeedAt(L);
	P.RadiusCm = R;
	// Real proportions: Earth's tallest peak is 0.14% of its radius, Mars's 0.6%. The style's ReliefFraction was
	// tuned for relief visible from orbit on the old displaced sphere, four times too tall for flying through. The caps
	// are fractions at an Earth's size (ReliefForRadius below): Mars's 0.6% gives 28 km at Mars's size, near its 29.
	double ReliefFraction = S.ReliefFraction;
	switch (ResolvedArchetype)
	{
	case EPlanetArchetype::Mars: ReliefFraction = FMath::Min(ReliefFraction, 0.006f); break;
	case EPlanetArchetype::Moon: break;
	case EPlanetArchetype::Desert: case EPlanetArchetype::Venus: ReliefFraction = FMath::Min(ReliefFraction, 0.002f); break;
	default: ReliefFraction = FMath::Min(ReliefFraction, 0.0016f); break;
	}
	// The fraction is what it would be on an Earth-size world: a smaller world, with its weaker gravity, holds up
	// more relief for its size (SlonkTerrain::ReliefForRadius; a world half an Earth's size keeps seven tenths of its
	// relief, not half). A moon keeps its style's fraction, tuned for its craters.
	P.ReliefCm = ResolvedArchetype == EPlanetArchetype::Moon ? FMath::Max(ReliefFraction * R, 1.0) : SlonkTerrain::ReliefForRadius(ReliefFraction, R);
	P.OceanDepthCm = SlonkTerrain::ReliefForRadius(0.0008, R);
	{
		// (Written only as it changes: chunks are built on other threads meanwhile.)
		const double Ledges = FMath::Clamp((double)CVarTerrainLedges.GetValueOnGameThread(), 0.0, 1.0);
		if (SlonkTerrain::GLedgeTune.Amount != Ledges) { SlonkTerrain::GLedgeTune.Amount = Ledges; }
	}
	P.SeaLevel = S.SeaLevel;
	P.ContinentScale = S.NoiseScale;
	P.Craters = S.CraterStrength;
	P.CraterScale = S.CraterScale;
	P.Maria = S.MariaStrength;
	P.Lineae = S.Lineae;
	P.Plumes = S.Plumes;
	P.IceCapStart = S.IceCapStart;
	P.bLava = S.LavaEmissive > 0.f;
	// Canyons scale with the body as its relief does (the figures are an Earth's; SlonkTerrain::ScaleWithWorld), so a
	// world's canyons keep their proportion to its plateaus: an Earth gets a Grand Canyon, 1.6 km deep and 16 km from
	// rim to rim, Mars a Valles Marineris (8.3 km deep and 270 km wide at an Earth's size are 6 and 200 at Mars's).
	const auto AtSize = [R](double AtEarthSizeCm) { return SlonkTerrain::ScaleWithWorld(AtEarthSizeCm, R); };
	switch (ResolvedArchetype)
	{
	case EPlanetArchetype::Ocean:   P.Mountains = 0.4f; P.Canyons = 0.3f; P.Strata = 0.3f; P.Moisture = 0.8f; P.CanyonDepthCm = AtSize(1.2e5); P.CanyonWidthCm = AtSize(1.2e6); break;
	case EPlanetArchetype::Desert:  P.Mountains = 0.5f; P.Canyons = 0.9f; P.Strata = 0.9f; P.Moisture = 0.05f; P.CanyonDepthCm = AtSize(2.0e5); P.CanyonWidthCm = AtSize(1.8e6); break;
	case EPlanetArchetype::Ice:     P.Mountains = 0.35f; P.Canyons = 0.2f; P.Strata = 0.3f; P.Moisture = 0.5f; P.CanyonDepthCm = AtSize(1.0e5); P.CanyonWidthCm = AtSize(1.2e6); break;
	case EPlanetArchetype::Lava:    P.Mountains = 0.5f; P.Canyons = 0.3f; P.Strata = 0.3f; P.Moisture = 0.f; P.CanyonDepthCm = AtSize(1.5e5); P.CanyonWidthCm = AtSize(1.4e6); break;
	case EPlanetArchetype::Mars:    P.Mountains = 0.7f; P.Canyons = 1.0f; P.Strata = 0.8f; P.Moisture = 0.f; P.bAirless = true; P.CanyonDepthCm = AtSize(8.3e5); P.CanyonWidthCm = AtSize(2.7e7); break;
	case EPlanetArchetype::Venus:   P.Mountains = 0.5f; P.Canyons = 0.3f; P.Strata = 0.3f; P.Moisture = 0.f; P.bAirless = true; P.CanyonDepthCm = AtSize(1.5e5); P.CanyonWidthCm = AtSize(1.6e6); break;
	// A moon's ranges stay a third of its relief, as they stood before Mountains became coverage alone: the relief
	// was tuned for its craters.
	case EPlanetArchetype::Moon:    P.Mountains = 0.3f; P.MountainHeight = 0.3f; P.Canyons = 0.f; P.Strata = 0.2f; P.Moisture = 0.f; P.bAirless = true; break;
	default:                        P.Mountains = 0.6f; P.Canyons = 0.5f; P.Strata = 0.6f; P.Moisture = 0.55f; P.CanyonDepthCm = AtSize(1.6e5); P.CanyonWidthCm = AtSize(1.6e6); break;
	}
	// What has worn it, where no rain does. Nothing ever ran on a moon: what strikes it is all that shapes it, and its highlands are
	// blunt; an icy one's craters have sunk back, as ice creeps, and a lava one's are buried as fast as they come. A Mars had rain once,
	// some three and a half billion years ago, and all it has to show for it is its great dry channels (they are its canyons'); its
	// thin air burns up what would leave a crater under some 30 m. A Venus's thick air lets nothing through that would leave one under 3 km, and there and on a lava world the ground
	// is young, shields and flows, with few on it, and no river has cut a canyon in it. (A moon with air, a Titan, has rain,
	// of methane.)
	switch (ResolvedArchetype)
	{
	case EPlanetArchetype::Moon:
		if (bHazyMoon)
		{
			// A Titan: seas of methane at its poles, most of them in the north, rivers that cut its ice, plains, and about its high, dry
			// equator seas of dunes. Its ranges stand some 3 km, its seas are a few hundred metres deep, and plateaus near them are cut
			// up by canyons half a kilometre deep.
			P.bAirless = false; P.Moisture = 0.55f; P.PolarSeas = 1.f; P.Dunes = 1.f; P.Cobbles = 0.8f; P.Rugged = 0.6f;
			P.MountainHeight = 0.6f; P.Canyons = 0.35f; P.Strata = 0.3f;
			P.CanyonDepthCm = 5.0e4; P.CanyonWidthCm = 6.0e5; P.OceanDepthCm = 3.0e4;
			break;
		}
		P.bRained = false;
		if (ResolvedMoonKind == EMoonKind::Icy) { P.CraterDepth = 0.45f; }
		if (ResolvedMoonKind == EMoonKind::Lava) { P.Craters = 0.f; P.Volcanic = 1.f; }
		break;
	case EPlanetArchetype::Mars:  P.bRained = false; P.MountainHeight = 0.55f; P.CraterMinCm = 3.0e3; P.CraterDepth = 0.7f; P.Volcanic = 0.25f; break;
	case EPlanetArchetype::Venus: P.bRained = false; P.Canyons = 0.f; P.Craters = 0.03f; P.CraterMinCm = 3.0e5; P.Volcanic = 0.8f; break;
	case EPlanetArchetype::Lava:  P.bRained = false; P.Canyons = 0.f; P.Craters = 0.05f; P.CraterMinCm = 5.0e4; P.Volcanic = 1.f; break;
	default: break;
	}
	// (A world without air has no sea: its ground under 0 is ground, and its heights are measured by one scale. The material and the
	// scatter read the ground under 0 by the sea's depth, and drew a deep crater's beds eight times too thin.)
	if (P.bAirless) { P.OceanDepthCm = P.ReliefCm; }
	// The equator's snowline, which falls with latitude to the sea at the poles; the treeline follows it. An Earth's is
	// about 5 km; a maritime world's a little lower, a desert's higher, an ice world's low; none where nothing falls.
	switch (ResolvedArchetype)
	{
	case EPlanetArchetype::Ocean:  P.SnowlineCm = 4.6e5; break;
	case EPlanetArchetype::Desert: P.SnowlineCm = 6.5e5; break;
	case EPlanetArchetype::Ice:    P.SnowlineCm = 1.0e5; break;
	case EPlanetArchetype::Lava: case EPlanetArchetype::Mars: case EPlanetArchetype::Venus: P.SnowlineCm = 0.0; break;
	// (Under a Titan's air methane freezes some 4 km up at its equator, over its highest ground, and hardly lower at its poles.)
	case EPlanetArchetype::Moon:   P.SnowlineCm = bHazyMoon ? 4.0e5 : 0.0; break;
	default:                       P.SnowlineCm = 5.0e5; break;
	}
	// What its crust is made of in the main (LandModel.h): where its rocks lie.
	P.Crust = (uint8)SlonkLand::CrustFor(ResolvedArchetype, bHazyMoon ? EMoonKind::Icy : ResolvedMoonKind);
	// And what its rain and rivers are of.
	P.Solvent = (uint8)Genome.Solvent;
	// Its land as its water and ice have worn it, once that is worked out (UpdateLandModel).
	if (CVarLandErosion.GetValueOnGameThread() != 0) { P.Land = LandModel; }
	// The genome's climate: a strange world warmer or colder than its archetype, or one held to its star. The star's
	// bearing is planet-local as it stands, since a world spawns unrotated and a locked one never turns.
	SlonkGenome::ApplyClimate(Genome, ResolvedArchetype, StarBearing, P);
	// And its geology, where it has one of its own.
	SlonkGenome::ApplyGeology(Genome, P);
	// How its air goes round, for the rain its winds bring its land (SlonkLand::MakeRain): none where none falls, nor with
	// slonk.Land.Rain off.
	if (!P.bAirless && P.Moisture > 0.f && CVarLandRain.GetValueOnGameThread() != 0)
	{
		const FPlanetCirculation C = GetCirculation();
		P.WindCells = C.Cells;
		P.WindSense = C.SpinSense;
		P.bRainWinds = true;
	}
	// Its land eroded finer than the model's cells, in tiles made as the ground near the view needs them (LandDetail.h),
	// while its model is had: one set for the land it is made over.
	if (P.Land.IsValid() && CVarLandDetail.GetValueOnGameThread() != 0)
	{
		const bool bShaped = CVarLandShaped.GetValueOnGameThread() != 0 && FLandDetailTiles::CanShape(P);
		if (!LandDetail.IsValid() || !LandDetail->IsFor(P) || LandDetail->IsShaped() != bShaped)
		{
			LandDetail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(P, Terrain ? FMath::Clamp(Terrain->GridSteps, 8, 128) : 64, bShaped ? FLandDetailTiles::EKind::Shaped : FLandDetailTiles::EKind::Detail);
		}
		P.Detail = LandDetail;
	}
	return P;
}

double APlanetBody::SolidRadiusCm(const FPlanetTerrainParams& P) { return P.RadiusCm - SlonkTerrain::DeepestCm(P); }

FPlanetTerrainParams APlanetBody::ParamsForCheck(EPlanetArchetype Kind, double InRadiusKm, int32 Seed, int32 MoonKind, bool bHazy)
{
	APlanetBody* P = NewObject<APlanetBody>(GetTransientPackage());
	P->Archetype = Kind; P->RadiusKm = (float)InRadiusKm;
	if (MoonKind != INDEX_NONE) { P->bForceMoonKind = true; P->ForcedMoonKind = (EMoonKind)MoonKind; }
	P->bForceHazy = bHazy;
	P->SeedLocation = FVector(Seed * 1.0e9 + 3.1e8, 5.7e8, 1.9e8); P->bSeedLocationSet = true;
	P->ResolveStyleFromArchetype();
	return P->MakeTerrainParams();
}

void APlanetBody::UpdateLandModel()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World && World->IsGameWorld() ? World->GetFirstPlayerController() : nullptr;
	FVector ViewLoc = FVector::ZeroVector;
	if (PC) { FRotator ViewRot; PC->GetPlayerViewPoint(ViewLoc, ViewRot); }
	// (Out of sight but about to be seen from close by, through a wormhole: made for that view.)
	FVector Awaited;
	const bool bAwaited = PC && AwaitedViewFor(Awaited);
	if (bAwaited) { ViewLoc = Awaited; }
	const double Radii = PC ? FVector::Dist(ViewLoc, GetActorLocation()) / FMath::Max((double)GetRadiusCm(), 1.0) : 1.0e9;
	const bool bSync = CVarLandSync.GetValueOnGameThread() != 0;
	// A model made: the land is worn from now on, everything that reads it reading it worn (the chunks and the towns
	// built again, the weather's ground read again for its next map). Held while the view is on the ground or near it,
	// so the land does not move under the ship or the crew standing on it: taken up once they rise (made on the spot,
	// for a capture, it is taken up at once).
	if (LandFuture.IsValid() && LandFuture.IsReady())
	{
		bool bHold = false;
		// (Not for an awaited view: nothing stands on a world out of sight, and its model should be taken up before arrival.)
		if (!bSync && PC && !bAwaited && Radii < 2.0)
		{
			const FVector Local = Body ? Body->GetComponentTransform().InverseTransformPosition(ViewLoc) * Body->GetComponentScale() : ViewLoc - GetActorLocation();
			const double AboveCm = Local.Size() - GetRadiusCm() - SlonkTerrain::SurfaceHeightCm(TerrainParams, Local.GetSafeNormal());
			bHold = AboveCm < 5.0e5;
		}
		if (!bHold)
		{
			LandFuture = TFuture<void>();
			if (LandPending.IsValid() && LandPending->IsValid() && LandPending->bAnyDelta)
			{
				LandModel = LandPending;
				const FLandTook& T = LandTook.IsValid() ? *LandTook : FLandTook();
				if (T.bFromDisk)
				{
					UE_LOG(LogTemp, Log, TEXT("%s: its worn land (6 x %d x %d cells) read from the disk in %.2f s"), *GetDisplayName(), LandModel->N, LandModel->N, T.Seconds);
				}
				else
				{
					UE_LOG(LogTemp, Log, TEXT("%s: its land worn (6 x %d x %d cells, %.1f s): cut %.0f m deep at most, %.0f m on the mean over its land; %.1f%% of its land under lakes%s"),
						*GetDisplayName(), LandModel->N, LandModel->N, T.Seconds, T.DeepestCm / 100.0, T.MeanCutCm / 100.0, T.LakeShare * 100.0, T.bKept ? TEXT("; kept on the disk") : TEXT(""));
				}
				if (bTerrainActive) { EnsureTerrain(); }
				ClearCities();
				if (WeatherSpec.bTerrain) { WeatherSpec.Terrain = MakeTerrainParams(); WeatherSpec.Ground.Reset(); }
			}
			LandPending.Reset();
		}
		else if (!bLandHeldLogged)
		{
			bLandHeldLogged = true;
			UE_LOG(LogTemp, Log, TEXT("%s: its worn land held until the view rises from the ground"), *GetDisplayName());
		}
	}
	// Turned on or off (slonk.Land.Erosion): the terrain made again with it or without, and the towns on it.
	const bool bOn = CVarLandErosion.GetValueOnGameThread() != 0;
	if (bTerrainActive && (bOn && LandModel.IsValid()) != TerrainParams.Land.IsValid()) { EnsureTerrain(); ClearCities(); }
	// And its fine tiles (slonk.Land.Detail), where its model is had: the terrain made again with them or without (and its towns,
	// which stand on it), and those made let go when they are turned off.
	const bool bDetailOn = CVarLandDetail.GetValueOnGameThread() != 0;
	if (!bDetailOn) { LandDetail.Reset(); }
	if (bTerrainActive && TerrainParams.Land.IsValid() && (bDetailOn != TerrainParams.Detail.IsValid() || (bDetailOn && TerrainParams.Detail->IsShaped() != (CVarLandShaped.GetValueOnGameThread() != 0 && FLandDetailTiles::CanShape(TerrainParams))))) { EnsureTerrain(); ClearCities(); }
	// Let go of far off, as the weather maps are (a model is tens of MB): made again on the next approach.
	if (Radii > 120.0 && LandModel.IsValid() && !LandFuture.IsValid())
	{
		DropLandModel();
		if (bTerrainActive) { EnsureTerrain(); }
		return;
	}
	if (bLandRequested || LandFuture.IsValid() || !bTerrainActive || !bOn || !PC || Radii > 60.0) { return; }
	bLandRequested = true;
	FPlanetTerrainParams P = MakeTerrainParams();
	P.Land.Reset();
	P.Detail.Reset();
	LandFor = P;
	// (A world nothing wears, airless, dry or with seas of molten rock, has no model: its land is as the field makes it.)
	if (!SlonkLand::Wears(P)) { return; }
	const int32 N = FMath::Clamp(CVarLandCells.GetValueOnGameThread(), 64, 1024);
	TSharedPtr<FLandModel, ESPMode::ThreadSafe> Job = MakeShared<FLandModel, ESPMode::ThreadSafe>();
	LandPending = Job;
	TSharedPtr<FLandTook, ESPMode::ThreadSafe> Took = MakeShared<FLandTook, ESPMode::ThreadSafe>();
	LandTook = Took;
	bLandHeldLogged = false;
	const int64 KeepBytes = (int64)FMath::Max(CVarLandCacheMB.GetValueOnGameThread(), 0) * 1048576;
	auto Make = [Job, Took, P, N, KeepBytes]()
	{
		const double T0 = FPlatformTime::Seconds();
		// Kept on the disk from a visit before: read back, the same model as made.
		const uint64 Fp = SlonkLand::Fingerprint(P, N);
		if (KeepBytes > 0 && SlonkLand::LoadCached(Fp, *Job))
		{
			Took->bFromDisk = true;
			Took->Seconds = FPlatformTime::Seconds() - T0;
			return;
		}
		*Job = MoveTemp(SlonkLand::Build(P, N).Get());
		SlonkLand::Erode(*Job, P);
		Took->Seconds = FPlatformTime::Seconds() - T0;
		// What it did, for the log; then what only the wear needed let go of.
		int32 Land = 0, Lakes = 0;
		for (int32 C = 0; C < Job->Delta.Num(); ++C)
		{
			if (Job->Ground0[C] < 0.f) { continue; }
			++Land;
			Took->MeanCutCm += -FMath::Min(Job->Delta[C], 0.f);
			Took->DeepestCm = FMath::Max(Took->DeepestCm, (double)-Job->Delta[C]);
			Lakes += Job->Lake.IsValidIndex(C) && Job->Lake[C] > 100.f ? 1 : 0;
		}
		Took->MeanCutCm /= FMath::Max(Land, 1);
		Took->LakeShare = (double)Lakes / FMath::Max(Land, 1);
		// Kept for the visits after.
		if (KeepBytes > 0 && Job->bAnyDelta) { Took->bKept = SlonkLand::SaveCached(*Job, Fp, KeepBytes); }
		Job->Ground0.Empty();
		Job->Wet.Empty();
	};
	if (bSync)
	{
		// (Made here and now, and taken up at once: a capture's fixed clock runs ahead of a pool thread.)
		Make();
		LandFuture = MakeFulfilledPromise<void>().GetFuture();
		UpdateLandModel();
		return;
	}
	LandFuture = Async(EAsyncExecution::ThreadPool, MoveTemp(Make));
}

void APlanetBody::ReadLandFromDisk()
{
	if (bLandRequested || LandFuture.IsValid() || CVarLandErosion.GetValueOnGameThread() == 0 || CVarLandCacheMB.GetValueOnGameThread() <= 0) { return; }
	UWorld* World = GetWorld();
	APlayerController* PC = World && World->IsGameWorld() ? World->GetFirstPlayerController() : nullptr;
	if (!PC) { return; }
	FVector ViewLoc; FRotator ViewRot;
	PC->GetPlayerViewPoint(ViewLoc, ViewRot);
	if (FVector::Dist(ViewLoc, GetActorLocation()) > 60.0 * GetRadiusCm()) { return; }
	FPlanetTerrainParams P = MakeTerrainParams();
	P.Land.Reset();
	if (!SlonkLand::Wears(P)) { return; }
	const int32 N = FMath::Clamp(CVarLandCells.GetValueOnGameThread(), 64, 1024);
	const double T0 = FPlatformTime::Seconds();
	TSharedRef<FLandModel, ESPMode::ThreadSafe> L = MakeShared<FLandModel, ESPMode::ThreadSafe>();
	if (!SlonkLand::LoadCached(SlonkLand::Fingerprint(P, N), *L) || !L->bAnyDelta) { return; }
	LandModel = L;
	P.Detail.Reset();
	LandFor = P;
	bLandRequested = true;
	UE_LOG(LogTemp, Log, TEXT("%s: its worn land (6 x %d x %d cells) read from the disk in %.2f s, before its first chunks"), *GetDisplayName(), N, N, FPlatformTime::Seconds() - T0);
}

void APlanetBody::UpdateLiquids()
{
	const bool bWant = CVarLandLiquids.GetValueOnGameThread() != 0 && LandModel.IsValid() && LandModel->HasWater() && bTerrainActive && Terrain && TerrainParams.Land == LandModel;
	if (LiquidsFuture.IsValid() && LiquidsFuture.IsReady())
	{
		Liquids = LiquidsFuture.Get();
		LiquidsFuture = TFuture<TSharedPtr<const FLandLiquids, ESPMode::ThreadSafe>>();
		// (For land since let go of or made again: no texture of it.)
		if (!bWant || !LiquidsOf.HasSameObject(LandModel.Get())) { Liquids.Reset(); }
		const double T0 = FPlatformTime::Seconds();
		LiquidsMap = Liquids.IsValid() && LiquidsImage.IsValid() && LiquidsImage->IsValid() ? SlonkWeather::MakeTexture(*LiquidsImage, TEXT("LiquidMap")) : nullptr;
		LiquidsImage.Reset();
		if (Liquids.IsValid()) { UE_LOG(LogTemp, Log, TEXT("%s: what its waters carry worked out in %.2f s (%d lakes), its texture made in %.1f ms"), *GetDisplayName(), Liquids->Seconds, Liquids->Lakes.Num(), 1000.0 * (FPlatformTime::Seconds() - T0)); }
		if (Terrain) { Terrain->SetLiquids(Liquids, LiquidsMap); }
	}
	if (LiquidsFuture.IsValid()) { return; }
	if (!bWant)
	{
		if (Liquids.IsValid() || LiquidsMap)
		{
			Liquids.Reset();
			LiquidsMap = nullptr;
			if (Terrain) { Terrain->SetLiquids(nullptr, nullptr); }
		}
		LiquidsOf.Reset();
		return;
	}
	FLiquidWorld World;
	World.Fresh = Style.FreshColor; World.Ground = Style.LandColor2; World.Life = GroundLife(); World.DarkWash = Style.DarkWash;
	if (LiquidsOf.HasSameObject(LandModel.Get()) && LiquidsFor == World) { return; }
	LiquidsOf = LandModel;
	LiquidsFor = World;
	FPlanetTerrainParams P = TerrainParams;
	P.Land.Reset();
	P.Detail.Reset();
	TSharedPtr<FWeatherImage, ESPMode::ThreadSafe> Image = MakeShared<FWeatherImage, ESPMode::ThreadSafe>();
	LiquidsImage = Image;
	auto Make = [Model = LandModel, P, World, Image]() -> TSharedPtr<const FLandLiquids, ESPMode::ThreadSafe>
	{
		const TSharedRef<FLandLiquids, ESPMode::ThreadSafe> L = SlonkLand::MakeLiquids(*Model, P, World);
		if (!L->IsValid()) { return nullptr; }
		// (No smaller mips: the faces lie side by side in it, and would run into one another.)
		Image->W = 3 * L->Side(); Image->H = 2 * L->Side();
		L->ToTexture(*Model, Image->Mips.AddDefaulted_GetRef());
		L->Map.Empty();
		L->LakeOf.Empty();
		return L;
	};
	if (CVarLandSync.GetValueOnGameThread() != 0)
	{
		LiquidsFuture = MakeFulfilledPromise<TSharedPtr<const FLandLiquids, ESPMode::ThreadSafe>>(Make()).GetFuture();
		UpdateLiquids();
		return;
	}
	LiquidsFuture = Async(EAsyncExecution::ThreadPool, MoveTemp(Make));
}

void APlanetBody::DropLandModel()
{
	LandModel.Reset();
	LandPending.Reset();
	LandDetail.Reset();
	bLandRequested = false;
	// (The weather's ground keeps none: it is read again from the land as it is when its maps are next made.)
	WeatherSpec.Terrain.Land.Reset();
	WeatherSpec.Terrain.Detail.Reset();
}

void APlanetBody::EnsureTerrain()
{
	UWorld* World = GetWorld();
	const bool bWant = bUseTerrainChunks && World && World->IsGameWorld() && Style.ReliefFraction > 0.f && Style.BandStrength < 0.5f;
	if (!bWant)
	{
		if (Terrain) { Terrain->SetTerrainVisible(false); }
		if (Fauna) { Fauna->Suspend(); }
		bTerrainActive = false;
		return;
	}
	if (!Terrain)
	{
		Terrain = NewObject<UPlanetTerrainComponent>(this, TEXT("Terrain"));
		Terrain->SetupAttachment(Body);
		Terrain->RegisterComponent();
		Terrain->SetRelativeLocation(FVector::ZeroVector);
		Terrain->SetWorldScale3D(FVector::OneVector);
	}
	if (!Fauna)
	{
		// On the terrain's frame, the planet's, unscaled: its groups' places are planet-local centimetres.
		Fauna = NewObject<UPlanetFaunaComponent>(this, TEXT("Fauna"));
		Fauna->SetupAttachment(Terrain);
		Fauna->RegisterComponent();
	}
	if (!Precip)
	{
		Precip = NewObject<UPlanetPrecipComponent>(this, TEXT("Precip"));
		Precip->RegisterComponent();
	}
	if (!Fog)
	{
		Fog = NewObject<UPlanetFogComponent>(this, TEXT("Fog"));
		Fog->RegisterComponent();
	}
	if (!Lightning)
	{
		Lightning = NewObject<UPlanetLightningComponent>(this, TEXT("Lightning"));
		Lightning->RegisterComponent();
	}
	if (!Springs)
	{
		Springs = NewObject<UPlanetSpringsComponent>(this, TEXT("Springs"));
		Springs->RegisterComponent();
	}
	// A world near the player whose worn land is kept on the disk has it read now, before its first chunks are built, so
	// they are built worn: nothing to swap a moment later, and nothing held while the view stands on its ground.
	if (!bTerrainActive) { ReadLandFromDisk(); }
	FPlanetTerrainParams P = MakeTerrainParams();
	// A land model made for the land as it was is let go of once the world's land is not that (its kind or genome changed
	// for a debug view): made again on the next approach.
	if (bLandRequested)
	{
		FPlanetTerrainParams Bare = P;
		Bare.Land.Reset();
		Bare.Detail.Reset();
		if (Bare != LandFor) { DropLandModel(); P.Land.Reset(); P.Detail.Reset(); }
	}
	// The rocks keep off the streets of a world with towns; set before the chunks are built.
	Terrain->SetScatterOptions(Terrain->GetScatterSettings().bEnabled, Terrain->GetScatterSettings().Density, HasCities(), GroundLife(), GetPeople());
	// And what grows there, its species by slot, before them too: the Earth's on the worlds near home. A strange
	// world's landmarks with it.
	Terrain->SetFlora(FloraProfile);
	Terrain->SetLandmarks(LandmarkProfile);
	if (!bTerrainActive || P != TerrainParams)
	{
		TerrainParams = P;
		UMaterialInterface* Mat = SlonkMaterials::LoadOrFallback(TerrainMaterial, TEXT("PlanetTerrain"), true);
		Terrain->Configure(P, Mat);
	}
	bTerrainActive = true;
	Terrain->SetTerrainVisible(true);
	ApplyTerrainMaterialParams();
	ConfigureFauna();
}

void APlanetBody::ConfigureFauna()
{
	if (!Fauna || !Terrain || !bTerrainActive) { return; }
	// The living ground's colours as the terrain's material was last given them (the plants' palette).
	// And whether it has towns, and whose: the herds keep their loops out of them.
	Fauna->Configure(Terrain, TerrainParams, FaunaProfile, GroundLife(), Terrain->GetScatterSettings().Palette, HasCities(), GetPeople());
}

void APlanetBody::ApplyTerrainMaterialParams()
{
	if (!Terrain || !bTerrainActive) { return; }
	const FPlanetStyle& S = Style;
	Terrain->SetScalarParameter(TEXT("SkyBehind"), SkyBehind);
	Terrain->SetVectorParameter(TEXT("OceanColor"), S.OceanColor);
	Terrain->SetVectorParameter(TEXT("ShallowColor"), S.ShallowColor);
	Terrain->SetVectorParameter(TEXT("FreshColor"), S.FreshColor);
	Terrain->SetLiquids(Liquids, LiquidsMap);
	Terrain->SetVectorParameter(TEXT("StainColor"), S.StainColor);
	Terrain->SetVectorParameter(TEXT("CrustColor"), S.CrustColor);
	Terrain->SetScalarParameter(TEXT("DarkWash"), S.DarkWash);
	Terrain->SetVectorParameter(TEXT("LandColor"), S.LandColor);
	Terrain->SetVectorParameter(TEXT("LandColor2"), S.LandColor2);
	Terrain->SetVectorParameter(TEXT("MountainColor"), S.MountainColor);
	Terrain->SetVectorParameter(TEXT("IceColor"), S.IceColor);
	Terrain->SetVectorParameter(TEXT("NightLightColor"), S.NightLightColor);
	Terrain->SetScalarParameter(TEXT("OceanRoughness"), S.OceanRoughness);
	Terrain->SetScalarParameter(TEXT("LandRoughness"), S.LandRoughness);
	Terrain->SetScalarParameter(TEXT("NightLightIntensity"), GroundGlow());
	Terrain->SetScalarParameter(TEXT("LampsLit"), LampsLit());
	// The people's streets (a grid paved and lit, or none) and the driest ground they settle, as the town builder
	// reads them.
	Terrain->SetScalarParameter(TEXT("StreetGrid"), GetPeople().StreetGrid);
	Terrain->SetScalarParameter(TEXT("StreetAge"), (float)(uint8)GetPeople().Age);
	Terrain->SetScalarParameter(TEXT("TownFigure"), (float)(uint8)GetPeople().Figure);
	Terrain->SetScalarParameter(TEXT("TownLawns"), GetPeople().Massing == EMassing::Buried ? 1.f : 0.f);
	Terrain->SetScalarParameter(TEXT("TownScale"), (float)SlonkCities::PlanScale(GetPeople()));
	Terrain->SetScalarParameter(TEXT("Glassed"), GetPeople().bGlassed ? 1.f : 0.f);
	Terrain->SetTowns(TownsMap, TownsNearCm());
	Terrain->SetScalarParameter(TEXT("SettleWet"), FMath::Max(GetPeople().WetMin, -1.f));
	// And the share of the settlement points they live at, so the ground is paved and lit only under their towns.
	Terrain->SetScalarParameter(TEXT("SettleDensity"), GetPeople().Density);
	// How their ways run, and which of their points they would sooner build into a cliff (the material lays no ways
	// for those: it cannot tell whether they found one).
	Terrain->SetScalarParameter(TEXT("WayStyle"), GetPeople().HasTowns() ? (float)GetPeople().Ways() : 0.f);
	Terrain->SetScalarParameter(TEXT("CliffAffinity"), GetPeople().HasTowns() ? GetPeople().CliffAffinity : 0.f);
	Terrain->SetScalarParameter(TEXT("LavaEmissive"), S.LavaEmissive);
	Terrain->SetScalarParameter(TEXT("SwellCm"), S.SwellCm);
	Terrain->SetScalarParameter(TEXT("CloudScale"), S.CloudScale);
	Terrain->SetScalarParameter(TEXT("Coverage"), S.bClouds ? S.CloudCoverage : 0.f);
	Terrain->SetVectorParameter(TEXT("SunDirection"), FLinearColor(CachedStarDirection.X, CachedStarDirection.Y, CachedStarDirection.Z, 0.f));
	// A strange world's own geology: which kind the ground's mark means (none on a world without one: the mark is
	// then its lineae's, as the material's default has it), and its two colours.
	Terrain->SetScalarParameter(TEXT("GeoKind"), (float)(uint8)TerrainParams.Geology);
	if (TerrainParams.Geology != EGeology::None)
	{
		FLinearColor GeoA, GeoB;
		SlonkGenome::GeologyColors(Genome, S, GeoA, GeoB);
		Terrain->SetVectorParameter(TEXT("GeoColor"), GeoA);
		Terrain->SetVectorParameter(TEXT("GeoColor2"), GeoB);
	}
	// What the seas carry: plankton that glow where the sea is stirred at night, shoals under it by day, on a living
	// world whose seas are liquid. A dead, airless or molten world's seas get none, which leaves them as they were.
	// None at all with slonk.Fauna.Enable 0: the seas as they were before they carried any.
	bFaunaOnApplied = SlonkFauna::IsEnabled();
	const SlonkFauna::FSeaLife Sea = bFaunaOnApplied ? SlonkFauna::SeaLifeOf(S.LavaEmissive > 0.f ? 0.f : GroundLife(), Genome) : SlonkFauna::FSeaLife();
	bLivingSea = Sea.PlanktonGlow > 0.f;
	Terrain->SetScalarParameter(TEXT("PlanktonGlow"), Sea.PlanktonGlow);
	Terrain->SetScalarParameter(TEXT("ShoalDensity"), Sea.ShoalDensity);
	Terrain->SetVectorParameter(TEXT("PlanktonColor"), Sea.PlanktonColor);
	// And the fish that leap out of those shoals, through that swell, in that sea's colours (none where it paints none).
	if (Fauna)
	{
		SlonkFauna::FFaunaSea FaunaSea;
		FaunaSea.ShoalDensity = Sea.ShoalDensity;
		FaunaSea.SwellCm = S.SwellCm;
		FaunaSea.Shallow = S.ShallowColor;
		FaunaSea.Ocean = S.OceanColor;
		Fauna->SetSea(FaunaSea);
	}
	// The ship's stir as last given, to a material made anew; none over a sea with nothing in it to stir.
	if (!bLivingSea) { ShipStirApplied = 0.f; }
	Terrain->SetScalarParameter(TEXT("ShipStir"), ShipStirApplied);
	// And the weather on the ground about the camera (its wetness, the rain on its water), given again on the rain's next look.
	if (Precip) { Precip->TerrainRemade(); }
}

float APlanetBody::ShipStirOf(const FVector& FromCentreCm, double SeaRadiusCm, bool bLanded)
{
	// Within a couple of hundred metres of the water: the downwash of a ship that low reaches it.
	constexpr double ShipStirAltitudeCm = 20000.0;
	const double OverSeaCm = FromCentreCm.Size() - SeaRadiusCm;
	if (bLanded || OverSeaCm < 0.0 || OverSeaCm >= ShipStirAltitudeCm) { return 0.f; }
	return (float)FMath::Square(1.0 - OverSeaCm / ShipStirAltitudeCm);
}

void APlanetBody::UpdateShipWake(const APawn* Pawn)
{
	if (!Terrain) { return; }
	float Stir = 0.f;
	FVector Ground = FVector::ZeroVector;
	if (Pawn && GetWorld()) { ShipWakeAt = GetWorld()->GetTimeSeconds(); }
	if (bLivingSea && Pawn)
	{
		const UStarshipMovementComponent* M = Pawn->FindComponentByClass<UStarshipMovementComponent>();
		if (M && M->GroundBody == this)
		{
			// Over the sea's level (GetRadiusCm, where the sea is drawn), not over the beach or the cliff top under the
			// craft; none from a craft set down.
			const FVector FromCentre = Pawn->GetActorLocation() - GetActorLocation();
			Stir = ShipStirOf(FromCentre, GetRadiusCm(), M->bLanded);
			// The point on the sea under the ship, in the world, which the material measures the wake from.
			Ground = GetActorLocation() + FromCentre.GetSafeNormal() * GetRadiusCm();
		}
	}
	if (Stir > 0.f) { Terrain->SetVectorParameter(TEXT("ShipGroundPos"), FLinearColor((float)Ground.X, (float)Ground.Y, (float)Ground.Z, 0.f)); }
	if (Stir != ShipStirApplied)
	{
		ShipStirApplied = Stir;
		Terrain->SetScalarParameter(TEXT("ShipStir"), Stir);
	}
}

double APlanetBody::GetSurfaceRadiusCm(const FVector& WorldPos) const
{
	const double R = GetRadiusCm();
	return bTerrainActive && Terrain ? R + Terrain->SurfaceHeightAtWorld(WorldPos) : R;
}

// Every normal of a unit sphere built from a box (AppendSphereBox) its vertex's own direction. The box keeps each face's
// normals apart along its twelve edges, and normals recomputed from the triangles there lean half a cell into their own
// face (some 1.3 degrees at 40 steps): the cloud shell's terminator, lit by them, drew a line round the world at every
// edge, turning with the ground.
void SlonkSetSphereNormals(UDynamicMesh* Mesh)
{
	Mesh->EditMesh([](FDynamicMesh3& M)
	{
		if (!M.HasAttributes() || !M.Attributes()->PrimaryNormals()) { return; }
		UE::Geometry::FDynamicMeshNormalOverlay* N = M.Attributes()->PrimaryNormals();
		for (const int32 E : N->ElementIndicesItr())
		{
			N->SetElement(E, FVector3f(UE::Geometry::Normalized(M.GetVertex(N->GetParentVertex(E)))));
		}
	}, EDynamicMeshChangeType::AttributeEdit, EDynamicMeshAttributeChangeFlags::NormalsTangents);
}

void APlanetBody::BuildFarMeshes()
{
	UWorld* World = GetWorld();
	if (bFarBuilt || !World || !World->IsGameWorld() || !FarBody || !CloudsMesh)
	{
		return;
	}
	for (UDynamicMeshComponent* C : { FarBody.Get(), CloudsMesh.Get(), AuroraMesh.Get() })
	{
		if (!C) { continue; }
		UDynamicMesh* Mesh = C->GetDynamicMesh();
		if (!Mesh) { return; }
		Mesh->Reset();
		FGeometryScriptPrimitiveOptions Options;
		const int32 Steps = C == FarBody ? 48 : 40;
		UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendSphereBox(Mesh, Options, FTransform::Identity, 1.f, Steps, Steps, Steps);
		SlonkSetSphereNormals(Mesh);
		C->NotifyMeshUpdated();
		C->SetRelativeScale3D(FVector(MeshUnitRadius));
	}
	CloudsMesh->SetTranslucentSortPriority(Clouds->TranslucencySortPriority);
	bFarBuilt = true;
}

void APlanetBody::UpdateShellVisibility()
{
	const bool bShow = !bBeyondHorizon;
	if (bFarBuilt)
	{
		// Game: generated spheres draw, the static placeholders only keep collision / editor display.
		Body->SetVisibility(false);
		Clouds->SetVisibility(false);
		FarBody->SetVisibility(bShow && !bDetailActive && !bTerrainActive);
		// With the ray-marched layer on, the shell stays drawn for the per-pixel distance fade beyond the layer's reach.
		// Under a giant's own face, which draws its clouds, storms and lightning, none but a debug view (ship weather show).
		CloudsMesh->SetVisibility(bShow && Style.bClouds && (CloudShellFade > 0.001f || LayerReachKm < 1.0e8f) && (!bGiantFaceShown || WeatherView != EWeatherView::Off));
	}
	else
	{
		Body->SetVisibility(bShow && !bDetailActive && !bTerrainActive);
		Clouds->SetVisibility(bShow && Style.bClouds);
	}
	if (DetailBody) { DetailBody->SetVisibility(bShow && bDetailActive); }
	if (Atmosphere) { Atmosphere->SetVisibility(bShow && Style.bAtmosphere && !bUsingSkyAtmosphere); }
}

void APlanetBody::BuildRings()
{
	if (!Rings)
	{
		return;
	}
	UWorld* World = GetWorld();
	// Game worlds only: a PCG-spawned actor saved with the level should not carry the mesh.
	if (!Style.bRings || !World || !World->IsGameWorld())
	{
		Rings->SetVisibility(false);
		return;
	}
	if (!bRingsBuilt || !FMath::IsNearlyEqual(RingsBuiltInner, Style.RingInner) || !FMath::IsNearlyEqual(RingsBuiltOuter, Style.RingOuter))
	{
		UDynamicMesh* Mesh = Rings->GetDynamicMesh();
		if (!Mesh)
		{
			return;
		}
		Mesh->Reset();
		FGeometryScriptPrimitiveOptions Options;
		// Unit space: radii in planet radii, like the sphere meshes. Flat, so the material reads the radius per pixel.
		UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendDisc(Mesh, Options, FTransform::Identity, Style.RingOuter, 256, 6, 0.f, 360.f, Style.RingInner);
		FGeometryScriptCalculateNormalsOptions NormalOptions;
		UGeometryScriptLibrary_MeshNormalsFunctions::RecomputeNormals(Mesh, NormalOptions);
		Rings->NotifyMeshUpdated();
		Rings->SetRelativeScale3D(FVector(MeshUnitRadius));
		bRingsBuilt = true;
		RingsBuiltInner = Style.RingInner;
		RingsBuiltOuter = Style.RingOuter;
	}
	if (RingMID && Rings->GetMaterial(0) != RingMID)
	{
		Rings->SetMaterial(0, RingMID);
	}
	Rings->SetVisibility(!bBeyondHorizon);
}

FVector APlanetBody::GetStarDirection() const
{
	return CachedStarDirection;
}

void APlanetBody::UpdateStarDirection()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FVector Here = GetActorLocation();

	AActor* StarActor = Star;
	if (!StarActor)
	{
		double BestDist = TNumericLimits<double>::Max();
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->ActorHasTag(StarTag))
			{
				const double D = FVector::DistSquared(It->GetActorLocation(), Here);
				if (D < BestDist)
				{
					BestDist = D;
					StarActor = *It;
				}
			}
		}
	}
	if (StarActor)
	{
		CachedStarDirection = (StarActor->GetActorLocation() - Here).GetSafeNormal();
		return;
	}
	TActorIterator<ADirectionalLight> LightIt(World);
	if (LightIt)
	{
		// Light travels along the light's forward vector, so the star is the other way.
		CachedStarDirection = -LightIt->GetActorForwardVector();
	}
}

void APlanetBody::SetBeyondHorizon(bool bBeyond)
{
	bBeyondHorizon = bBeyond;
	SetActorHiddenInGame(bBeyond);
#if WITH_EDITOR
	if (GetWorld() && !GetWorld()->IsGameWorld())
	{
		SetIsTemporarilyHiddenInEditor(bBeyond);
	}
#endif
	if (Body && Clouds && DetailBody && Atmosphere) { UpdateShellVisibility(); }
	if (Rings) { Rings->SetVisibility(Style.bRings && bRingsBuilt && !bBeyond); }
	for (UPlanetInstancesComponent* P : RingRocks)
	{
		if (P) { P->SetVisibility(bRingParticlesActive && !bBeyond); }
	}
	if (RingCarrier) { RingCarrier->SetVisibility(bRingParticlesActive && !bBeyond); }
	for (UDynamicMeshComponent* P : Patches)
	{
		if (P) { P->SetVisibility(bPatchesActive && !bBeyond); }
	}
	if (Terrain) { Terrain->SetTerrainVisible(bTerrainActive && !bBeyond); }
	// Back within the horizon (the world shifted round it): its auroras shown at once, not on its next tick.
	if (!bBeyond) { UpdateAurora(0.f); }
}

bool APlanetBody::ShowsAurora() const
{
	return bFarBuilt && Aurora.bOn && AuroraMID && CVarAuroras.GetValueOnGameThread() != 0;
}

void APlanetBody::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// Not while the map is cooked: there is nothing to draw it with, and it is made again as play begins.
	if (!IsRunningCookCommandlet()) { ApplyAppearance(); }
}

void APlanetBody::PreRegisterAllComponents()
{
	Super::PreRegisterAllComponents();
	// Hide before any scene proxy can exist (see IFarBody).
	SetBeyondHorizon(IsLocationBeyondHorizon(PreRegistrationLocation(this)));
}

void APlanetBody::BeginPlay()
{
	Super::BeginPlay();
	// Planets saved or spawned with the old stylised spin (0.3 deg/s) get a real day: the ground under a ship
	// flying the terrain must not move at 30 km/s.
	if (FMath::Abs(SpinDegPerSec) > 0.05f)
	{
		SpinDegPerSec = 0.0042f * (SpinDegPerSec / 0.3f);
	}
	ApplyAppearance();
	// The view's own tick, after the camera's (see FPlanetViewTickFunction), in game worlds.
	if (GetWorld() && GetWorld()->IsGameWorld() && !ViewTick.IsTickFunctionRegistered())
	{
		ViewTick.Target = this;
		ViewTick.bCanEverTick = true;
		ViewTick.TickGroup = TG_PostUpdateWork;
		ViewTick.RegisterTickFunction(GetLevel());
		ViewTick.SetTickFunctionEnable(true);
	}
}

void FPlanetViewTickFunction::ExecuteTick(float DeltaTime, ELevelTick TickType, ENamedThreads::Type CurrentThread, const FGraphEventRef& MyCompletionGraphEvent)
{
	if (Target && IsValid(Target) && TickType != LEVELTICK_ViewportsOnly) { Target->TickView(DeltaTime); }
}

void APlanetBody::TickView(float DeltaTime)
{
	FSlonkScopeTimer SlonkTimer_(TEXT("TickView PlanetBody"));
	// Terrain LOD every frame: the traversal is cheap and finished chunks should land the frame they are ready.
	if (bTerrainActive && Terrain && !bBeyondHorizon)
	{
		UWorld* World = GetWorld();
		APlayerController* PC = World && World->IsGameWorld() ? World->GetFirstPlayerController() : nullptr;
		if (PC)
		{
			FVector ViewLoc; FRotator ViewRot;
			PC->GetPlayerViewPoint(ViewLoc, ViewRot);
			const APawn* Pawn = PC->GetPawn();
			// The motes' settings before the chunks are chosen: a change builds again the chunks carrying them, and the
			// choosing then keeps their parents on screen this same frame, so the ground never opens.
			if (Fauna) { Fauna->RefreshWorld(); }
			Terrain->UpdateView(ViewLoc, Pawn ? Pawn->GetActorLocation() : ViewLoc, ViewRot.Vector());
			if (PlayerViewFrame + 1 < GFrameCounter) { PlayerViewSince = GFrameCounter; }
			PlayerViewFrame = GFrameCounter;
			// The animals after the chunks: their groups move along their paths, written with the planet instances.
			if (Fauna) { Fauna->UpdateView(PC, ViewLoc, GetStarDirection()); }
			// What falls from the clouds over the camera.
			if (Precip) { Precip->UpdateView(PC, ViewLoc); }
			// Lightning close by in the storm over it (after the rain, whose sky it reads; before the fog, which draws its glow).
			if (Lightning) { Lightning->UpdateView(PC, ViewLoc); }
			// The hot springs about it.
			if (Springs) { Springs->UpdateView(PC, ViewLoc); }
			// What hangs in the air about it (after the rain, whose sky it reads).
			if (Fog) { Fog->UpdateView(PC, ViewLoc); }
			// The seas' plankton and shoals as slonk.Fauna.Enable has it now.
			if (bFaunaOnApplied != SlonkFauna::IsEnabled()) { ApplyTerrainMaterialParams(); }
			// The player's craft keeps its wake up from its own tick (UpdateShipWake); one it stopped keeping is cleared.
			if (ShipStirApplied > 0.f && World->GetTimeSeconds() - ShipWakeAt > 0.5) { UpdateShipWake(nullptr); }
			UpdateCities(ViewLoc, DeltaTime);
		}
		else
		{
			if (Fauna) { Fauna->Suspend(); }
			if (Precip && !IsGiant()) { Precip->Suspend(); }
			if (Fog) { Fog->Suspend(); }
			if (Springs) { Springs->Suspend(); }
			if (Lightning && !IsGiant()) { Lightning->Suspend(); }
		}
	}
	// Out of sight, but about to be seen from close by through a wormhole: its ground made for that view, hidden (the whole
	// world is hidden beyond the horizon), there to be shown the moment the world shifts round it.
	else if (FVector Awaited; bTerrainActive && Terrain && AwaitedViewFor(Awaited))
	{
		Terrain->UpdateView(Awaited, Awaited);
		if (Fauna) { Fauna->Suspend(); }
		if (Precip && !IsGiant()) { Precip->Suspend(); }
		if (Fog) { Fog->Suspend(); }
		if (Springs) { Springs->Suspend(); }
		if (Lightning && !IsGiant()) { Lightning->Suspend(); }
	}
	// A world not being updated keeps no animals: nothing would move them, or write them as it turns. Nor rain.
	else
	{
		if (Fauna) { Fauna->Suspend(); }
		if (Precip && !IsGiant()) { Precip->Suspend(); }
		if (Fog) { Fog->Suspend(); }
		if (Springs) { Springs->Suspend(); }
		if (Lightning && !IsGiant()) { Lightning->Suspend(); }
	}
	// A giant's decks round the camera, while the layer is drawn over it, and what falls among them (made for a giant
	// the first time it is looked at from among its decks; the view within the layer's hand-over band).
	if (IsGiant())
	{
		UWorld* World = GetWorld();
		APlayerController* PC = World && World->IsGameWorld() ? World->GetFirstPlayerController() : nullptr;
		if (PC && !bBeyondHorizon && CloudShellFade < 0.999f && UsesGiantDecks())
		{
			if (!Precip)
			{
				Precip = NewObject<UPlanetPrecipComponent>(this, TEXT("Precip"));
				Precip->RegisterComponent();
			}
			if (!Lightning)
			{
				Lightning = NewObject<UPlanetLightningComponent>(this, TEXT("Lightning"));
				Lightning->RegisterComponent();
			}
			FVector ViewLoc; FRotator ViewRot;
			PC->GetPlayerViewPoint(ViewLoc, ViewRot);
			Precip->UpdateView(PC, ViewLoc);
			// (After what falls, whose sky it reads; before the decks, which glow with its light.)
			Lightning->UpdateView(PC, ViewLoc);
		}
		else
		{
			if (Precip) { Precip->Suspend(); }
			if (Lightning) { Lightning->Suspend(); }
		}
		UpdateGiantDecks();
	}
	// Any other world's clouds in depth round the camera, while the layer is drawn over it (after the lightning, whose
	// glow they take).
	else if (!bBeyondHorizon)
	{
		UpdateWorldClouds();
	}
}

void APlanetBody::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ViewTick.IsTickFunctionRegistered()) { ViewTick.UnRegisterTickFunction(); }
	Super::EndPlay(EndPlayReason);
}

bool APlanetBody::ShouldHoldSpin() const
{
	// Only a world with ground drawn near the view carries anything worth holding still, and only one that turns: a
	// world the tides hold has nothing to hold.
	if (FMath::IsNearlyZero(SpinDegPerSec) || CVarHoldSpin.GetValueOnGameThread() == 0 || !bTerrainActive || bBeyondHorizon) { return false; }
	const UWorld* World = GetWorld();
	const APlayerController* PC = World && World->IsGameWorld() ? World->GetFirstPlayerController() : nullptr;
	if (!PC) { return false; }
	// The camera or the pawn, whichever is nearer: a chase camera may be a ship's length above it.
	FVector ViewLoc; FRotator ViewRot;
	PC->GetPlayerViewPoint(ViewLoc, ViewRot);
	const FVector Centre = GetActorLocation();
	double Dist = FVector::Dist(ViewLoc, Centre);
	if (const APawn* Pawn = PC->GetPawn()) { Dist = FMath::Min(Dist, FVector::Dist(Pawn->GetActorLocation(), Centre)); }
	// Once held, let go a twentieth higher, so a view hovering at the height (a chase camera a ship's length off the
	// pawn) does not turn the world and hold it on alternate frames.
	const double LimitCm = (double)CVarHoldSpinAltitudeKm.GetValueOnGameThread() * 1.0e5 * (bSpinHeld ? 1.05 : 1.0);
	return Dist - GetRadiusCm() < LimitCm;
}

void APlanetBody::Tick(float DeltaTime)
{
	FSlonkScopeTimer SlonkTimer_(TEXT("Tick PlanetBody"));
	Super::Tick(DeltaTime);
	// (The flashes' post-processes off as soon as their layer is not updated: far off, beyond the horizon, the other kind.)
	if (WorldFlashPP && WorldFlashPP->bEnabled && WorldFlashPPFrame + 2 < GFrameCounter) { WorldFlashPP->bEnabled = false; }
	if (GiantFlashPP && GiantFlashPP->bEnabled && GiantFlashPPFrame + 2 < GFrameCounter) { GiantFlashPP->bEnabled = false; }
	if (SettleTicks > 0)
	{
		--SettleTicks;
		ApplyAppearance();
	}
	// Near the surface the world holds still (bSpinHeld): turning it would move everything on it.
	const bool bHold = ShouldHoldSpin();
	if (bHold != bSpinHeld)
	{
		bSpinHeld = bHold;
		UE_LOG(LogTemp, Log, TEXT("%s: spin %s"), *GetDisplayName(), bHold ? TEXT("held, the player is near the surface") : TEXT("resumed"));
	}
	if (!FMath::IsNearlyZero(SpinDegPerSec) && !bSpinHeld)
	{
		const float SpinDt = UGameClockSubsystem::Sim(this, DeltaTime);
		AddActorLocalRotation(FRotator(0.f, SpinDegPerSec * SpinDt, 0.f));
		SpinAccumDeg = FMath::Fmod(SpinAccumDeg + SpinDegPerSec * SpinDt, 360.f);
		if (RingFrame)
		{
			RingFrame->SetRelativeRotation(FRotator(0.f, -SpinAccumDeg * (1.f - RingOrbitRateScale), 0.f));
		}
	}
	PollWeatherMap(DeltaTime);
	UpdateGiantFace();
	UpdateAurora(DeltaTime);
	UpdateLights();
	UpdatePlumes();
	// The shell drifts round as a whole by the game's clock (its winds, roughly), except while its weather map moves:
	// then the map's own weather does the moving, each latitude its own way, and the shell holds still under it.
	// The ground's cloud shadows (the surface's own noise, turned by its CloudYaw, not drawn from the map) keep going round
	// at the shell's pace meanwhile: held still, they would lie fixed under clouds moving over them.
	if (Clouds && Style.bClouds && !FMath::IsNearlyZero(Style.CloudSpinDegPerSec))
	{
		const float Turn = Style.CloudSpinDegPerSec * UGameClockSubsystem::Sim(this, DeltaTime);
		if (IsWeatherMoving()) { ShadowYawDeg = FMath::Fmod(ShadowYawDeg + Turn, 360.f); }
		else
		{
			CloudYawDeg = FMath::Fmod(CloudYawDeg + Turn, 360.f);
			Clouds->SetRelativeRotation(FRotator(0.f, CloudYawDeg, 0.f));
			ShadowYawDeg = CloudYawDeg;
		}
		const float Yaw = FMath::DegreesToRadians(ShadowYawDeg);
		for (UMaterialInstanceDynamic* Mid : SurfaceMIDs())
		{
			Mid->SetScalarParameterValue(TEXT("CloudYaw"), Yaw);
		}
		if (Terrain && bTerrainActive) { Terrain->SetScalarParameter(TEXT("CloudYaw"), Yaw); }
	}

	LODTimer -= DeltaTime;
	if (LODTimer <= 0.f)
	{
		LODTimer = 0.2f;
		// The floating origin keeps the player near the world origin, so distance from the origin is what the GPU sees.
		SetBeyondHorizon(IsLocationBeyondHorizon(GetActorLocation()));
		UpdateLOD();
		// Worlds with a ray-marched layer get a weather map, laid over the shell and the layer alike: built when the
		// player comes within 40 radii (a 2k map is 10 MB, and a few dozen worlds have clouds), dropped past 80.
		if (Style.bClouds && Style.CloudThicknessKm > 0.f)
		{
			UWorld* World = GetWorld();
			APlayerController* PC = World && World->IsGameWorld() ? World->GetFirstPlayerController() : nullptr;
			if (PC)
			{
				FVector ViewLoc; FRotator ViewRot;
				PC->GetPlayerViewPoint(ViewLoc, ViewRot);
				FVector Awaited;
				if (AwaitedViewFor(Awaited)) { ViewLoc = Awaited; }
				const double Radii = FVector::Dist(ViewLoc, GetActorLocation()) / FMath::Max((double)GetRadiusCm(), 1.0);
				if (Radii < 40.0 && !bWeatherRequested)
				{
					const FVector L = GetSeedLocation();
					RequestWeatherMap(FLinearColor(FMath::Frac(L.X / 7.3e9) * 100.f, FMath::Frac(L.Y / 5.1e9) * 100.f, FMath::Frac(L.Z / 3.7e9) * 100.f, 0.f));
				}
				else if (Radii > 80.0 && bWeatherRequested && !WeatherFuture.IsValid())
				{
					DropWeatherMaps();
				}
			}
		}
		UpdateLandModel();
		UpdateLiquids();
	}

	// The ring rocks' instances written for this frame (their sets turn with the ring frame; the GPU moves them).
	if (bRingParticlesActive && RingCarrier && !bBeyondHorizon) { RingCarrier->QueueWriteAll(); }

	// (The ground, the animals and the towns are chosen for the view in TickView, once the camera has moved.)

	// The star direction only changes as bodies move; refresh a few times a second.
	StarSearchTimer -= DeltaTime;
	if (StarSearchTimer <= 0.f)
	{
		StarSearchTimer = 0.1f;
		UpdateStarDirection();
		// Also refreshes the body-local bearing, which the planet's spin changes every frame.
		UpdateSunDirectionParams();
	}
}

#if WITH_EDITOR
void APlanetBody::PostEditMove(bool bFinished)
{
	Super::PostEditMove(bFinished);
	// Editor tools may set the actor transform after construction; keep the body sized by its radius.
	ApplyAppearance();
}
#endif

void APlanetBody::SetUsingSkyAtmosphere(bool bEnabled)
{
	if (bUsingSkyAtmosphere != bEnabled)
	{
		bUsingSkyAtmosphere = bEnabled;
		if (CloudMID) { CloudMID->SetScalarParameterValue(TEXT("SkyLit"), bEnabled ? 1.f : 0.f); }
		UpdateShellVisibility();
	}
}

void APlanetBody::SetSkyBehind(float K)
{
	if (FMath::IsNearlyEqual(SkyBehind, K, 1e-3f)) { return; }
	SkyBehind = K;
	for (UMaterialInstanceDynamic* Mid : { CloudMID.Get(), AtmosphereMID.Get(), RingMID.Get() })
	{
		if (Mid) { Mid->SetScalarParameterValue(TEXT("SkyBehind"), K); }
	}
	for (UMaterialInstanceDynamic* Mid : SurfaceMIDs()) { Mid->SetScalarParameterValue(TEXT("SkyBehind"), K); }
	for (UMaterialInstanceDynamic* Mid : { GiantFaceMID.Get(), GiantFaceDetailMID.Get() }) { if (Mid) { Mid->SetScalarParameterValue(TEXT("SkyBehind"), K); } }
	// Relief worlds are drawn by their terrain quadtree from any distance, so the term lives in that material too.
	if (Terrain) { Terrain->SetScalarParameter(TEXT("SkyBehind"), K); }
}

void APlanetBody::SetCloudShellFade(float Fade)
{
	Fade = FMath::Clamp(Fade, 0.f, 1.f);
	// (Its clouds as opaque as a world's own clouds in depth where it is at its fullest, as they take over: the shell
	// lets some of the ground show through a deck from orbit, they do not. As far as they have come in: only while they
	// are drawn, over the second half of the weather map's fade-in, UpdateWorldClouds' CloudsFade.)
	const float In = GetWorldCloudsMaterial() ? (1.f - Fade) * FMath::Clamp(2.f * WeatherStrength - 1.f, 0.f, 1.f) : 0.f;
	const float OpScale = FMath::Lerp(1.f, 1.f / ShellOpacityOf(false, false, Style.CloudDeck), In);
	// (Small steps skipped, but never one onto either end, nor one across where the layer is updated or the shell shown:
	// a fade left a step short of 1 kept the layer's maps drawn.)
	const bool bEdge = (Fade != CloudShellFade && (Fade == 0.f || Fade == 1.f)) || ((Fade >= 0.999f) != (CloudShellFade >= 0.999f))
		|| ((Fade > 0.001f) != (CloudShellFade > 0.001f));
	if (!bEdge && FMath::IsNearlyEqual(CloudShellFade, Fade, 1e-3f) && FMath::IsNearlyEqual(CloudShellOpScale, OpScale, 1e-3f)) { return; }
	const bool bWasShown = CloudShellFade > 0.001f;
	CloudShellFade = Fade;
	CloudShellOpScale = OpScale;
	if (CloudMID)
	{
		CloudMID->SetScalarParameterValue(TEXT("ShellOpacityScale"), OpScale);
		// (A giant's shell is thinner, its zones letting the painted belts show through, as ApplyMaterials sets it.)
		CloudMID->SetScalarParameterValue(TEXT("CloudOpacity"), ShellOpacityOf(bGiantFaceShown, IsGiant(), Style.CloudDeck) * CloudShellFade);
		CloudMID->SetScalarParameterValue(TEXT("ShellFullOpacity"), ShellOpacityOf(bGiantFaceShown, IsGiant(), Style.CloudDeck));
		CloudMID->SetScalarParameterValue(TEXT("ShellFade"), CloudShellFade);
	}
	if (bWasShown != (Fade > 0.001f)) { UpdateShellVisibility(); }
}

void APlanetBody::BuildDetailMesh()
{
	if (bDetailBuilt || !DetailBody)
	{
		return;
	}
	UDynamicMesh* Mesh = DetailBody->GetDynamicMesh();
	if (!Mesh)
	{
		return;
	}
	Mesh->Reset();
	FGeometryScriptPrimitiveOptions Options;
	const int32 Steps = FMath::Clamp(DetailSphereSteps, 8, 200);
	// Unit sphere (radius 1 cm) so the same world scale as the far sphere applies.
	UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendSphereBox(Mesh, Options, FTransform::Identity, 1.f, Steps, Steps, Steps);
	SlonkSetSphereNormals(Mesh);
	DetailBody->NotifyMeshUpdated();
	bDetailBuilt = true;
	// The material slot only exists once the mesh does.
	if (UMaterialInstanceDynamic* Deck = DeckMID(true))
	{
		DetailBody->SetMaterial(0, Deck);
	}
}

void APlanetBody::UpdateLOD()
{
	FSlonkScopeTimer SlonkTimer_(TEXT("UpdateLOD PlanetBody"));
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC)
	{
		return;
	}
	FVector ViewLoc;
	FRotator ViewRot;
	PC->GetPlayerViewPoint(ViewLoc, ViewRot);
	const double RadiusCm = GetRadiusCm();
	const double Dist = FVector::Dist(ViewLoc, GetActorLocation()) / RadiusCm;

	if (bTerrainActive && Terrain)
	{
		// The quadtree covers every distance; the displaced spheres and patches stay off.
		if (bDetailActive) { bDetailActive = false; UpdateShellVisibility(); }
		SetPatchesActive(false);
		// The quadtree itself is updated every tick (Tick) so chunks land as fast as they cook.
		UpdateRingParticles(ViewLoc);
		return;
	}

	// Hysteresis so the swap never flickers at the boundary.
	const bool bWantDetail = bDetailActive ? Dist < DetailMeshRadii * 1.15 : Dist < DetailMeshRadii;
	if (bWantDetail != bDetailActive)
	{
		bDetailActive = bWantDetail;
		if (bDetailActive)
		{
			BuildDetailMesh();
			// Unit sphere scales with the body; the far mesh used MeshUnitRadius units.
			DetailBody->SetRelativeScale3D(FVector(MeshUnitRadius));
		}
		UpdateShellVisibility();
	}
	UpdatePatches(ViewLoc);
	UpdateRingParticles(ViewLoc);
}

void APlanetBody::ClearRingParticles()
{
	for (UPlanetInstancesComponent* P : RingRocks)
	{
		if (P && P->GetInstanceCount() > 0) { P->ClearPieces(); }
	}
	bRingParticlesActive = false;
	for (int32 T = 0; T < RingTiers; ++T) { RingTierCell[T] = FIntVector(TNumericLimits<int32>::Max()); RingTierRocks[T] = 0; }
	bRingLastLocal = false;
}

void APlanetBody::UpdateRingParticles(const FVector& ViewLoc)
{
	if (!Style.bRings || !Body || RingParticlesPerCell <= 0)
	{
		if (bRingParticlesActive) { ClearRingParticles(); }
		return;
	}
	const double R = GetRadiusCm();
	// Camera in the body's rotated frame, in cm (the ring plane is local XY).
	if (!RingFrame)
	{
		RingFrame = NewObject<USceneComponent>(this, TEXT("RingFrame"));
		RingFrame->SetupAttachment(Body);
		RingFrame->SetUsingAbsoluteScale(true);
		RingFrame->SetMobility(EComponentMobility::Movable);
		RingFrame->RegisterComponent();
		RingFrame->SetRelativeRotation(FRotator(0.f, -SpinAccumDeg * (1.f - RingOrbitRateScale), 0.f));
	}
	// Three tiers of rocks, each a field of cells round the camera: pebbles to boulders close by, the rocks of a hundred
	// metres to a few kilometres out to a thousand kilometres (the middle tier, the settings' own cells), and the
	// largest, a few kilometres across, out to ten thousand, specks that carry the ring's grain far across it.
	struct FTier { double Cell; int32 PerCell; float MinR, MaxR; };
	const FTier Tiers[RingTiers] = {
		{ RingParticleCellCm * 0.1, (RingParticlesPerCell * 3) / 2, RingParticleMinRadiusCm * 0.02f, RingParticleMinRadiusCm },
		{ RingParticleCellCm, RingParticlesPerCell * 2, RingParticleMinRadiusCm, RingParticleMaxRadiusCm },
		{ RingParticleCellCm * 10.0, RingParticlesPerCell * 2, RingParticleMaxRadiusCm * 0.4f, RingParticleMaxRadiusCm * 2.f } };
	const int32 Range = FMath::Clamp(RingParticleCellRange, 1, 8);
	// Camera in the (non-spinning) ring frame, in cm; the ring plane is its XY.
	const FVector Local = RingFrame->GetComponentTransform().InverseTransformPosition(ViewLoc);
	const double Radial = FMath::Sqrt(Local.X * Local.X + Local.Y * Local.Y) / R;
	auto TierNear = [&](const FTier& T)
	{
		const double Reach = T.Cell * (Range + 1);
		return FMath::Abs(Local.Z) < FMath::Min(RingParticleMaxPlaneDistanceRadii * R, Reach)
			&& Radial > Style.RingInner - Reach / R && Radial < Style.RingOuter + Reach / R;
	};
	bool bAny = false;
	for (const FTier& T : Tiers) { bAny |= TierNear(T); }
	if (!bAny)
	{
		if (bRingParticlesActive) { ClearRingParticles(); }
		return;
	}
	BuildRingProfile();
	if (RingRocks.Num() == 0)
	{
		UMaterialInterface* Mat = SlonkMaterials::LoadOrFallback(RingRockMaterial, TEXT("RingRock"), true);
		if (Mat && ResolvedArchetype == EPlanetArchetype::IceGiant)
		{
			// Comet ice rather than rock.
			UMaterialInstanceDynamic* Ice = UMaterialInstanceDynamic::Create(Mat, this);
			Ice->SetVectorParameterValue(TEXT("RockColorA"), FLinearColor(0.66f, 0.76f, 0.88f));
			Ice->SetVectorParameterValue(TEXT("RockColorB"), FLinearColor(0.80f, 0.87f, 0.95f));
			Ice->SetVectorParameterValue(TEXT("RockColorC"), FLinearColor(0.92f, 0.95f, 1.0f));
			Mat = Ice;
		}
		// The primitive the frame's write of every planet instance in the scene goes through: one instance, scaled to
		// nothing, drawn in no pass (as the terrain's, PlanetTerrainComponent::EnsureWriterAnchor). Every set in a scene
		// carries the terrain's count of custom floats (the write is the scene's, once a frame, at the first carrier's).
		RingCarrier = NewObject<UPlanetInstancesComponent>(this, TEXT("RingCarrier"), RF_Transient);
		RingCarrier->bCarriesWrites = true;
		RingCarrier->SetStaticMesh(SlonkRocks::GetRockMesh(0));
		RingCarrier->SetNumCustomDataFloats(SlonkScatter::NumCustomFloats);
		RingCarrier->CastShadow = false;
		RingCarrier->bRenderInMainPass = false;
		RingCarrier->bRenderInDepthPass = false;
		RingCarrier->SetPieces({ FTransform(FQuat::Identity, FVector::ZeroVector, FVector(1e-3)) }, {});
		RingCarrier->SetupAttachment(RingFrame);
		RingCarrier->RegisterComponent();
		for (int32 T = 0; T < RingTiers; ++T)
		{
			for (int32 V = 0; V < SlonkRocks::NumVariants; ++V)
			{
				UPlanetInstancesComponent* P = NewObject<UPlanetInstancesComponent>(this, *FString::Printf(TEXT("RingRocks%d_%d"), T, V), RF_Transient);
				P->SetNumCustomDataFloats(SlonkScatter::NumCustomFloats);
				P->SetupAttachment(RingFrame);
				P->CastShadow = false;
				P->bCastDynamicShadow = false;
				P->SetStaticMesh(SlonkRocks::GetRockMesh(V));
				if (Mat) { P->SetMaterial(0, Mat); }
				P->RegisterComponent();
				RingRocks.Add(P);
			}
		}
		for (int32 T = 0; T < RingTiers; ++T) { RingTierCell[T] = FIntVector(TNumericLimits<int32>::Max()); }
	}
	const float Thick = RingThicknessFraction * (float)R;
	const int32 SeedBase = (int32)(Style.RingSeed * 1000.f);
	bool bRebuilt = false;
	for (int32 TI = 0; TI < RingTiers; ++TI)
	{
		const FTier& Tier = Tiers[TI];
		const TObjectPtr<UPlanetInstancesComponent>* Sets = &RingRocks[TI * SlonkRocks::NumVariants];
		// (A tier whose cells the camera crosses faster than it could see its rocks, four of them since the last update, is
		// let go until it slows: at impulse the pebbles would be built again every update for nothing.)
		const bool bTooFast = bRingLastLocal && FVector::Dist2D(Local, RingLastLocal) > 4.0 * Tier.Cell;
		if (!TierNear(Tier) || Tier.PerCell <= 0 || bTooFast)
		{
			if (RingTierRocks[TI] > 0) { for (int32 V = 0; V < SlonkRocks::NumVariants; ++V) { Sets[V]->ClearPieces(); } RingTierRocks[TI] = 0; }
			RingTierCell[TI] = FIntVector(TNumericLimits<int32>::Max());
			continue;
		}
		// Columns over the ring plane: the sheet is only a few km thick, so rocks are placed in z by a gaussian rather
		// than wasted uniformly through a 3D cell.
		const FIntVector Cell(FMath::FloorToInt(Local.X / Tier.Cell), FMath::FloorToInt(Local.Y / Tier.Cell), 0);
		if (RingTierCell[TI].X != TNumericLimits<int32>::Max())
		{
			// The planet's spin drags the field past a resting ship; only rebuild once it has drifted well off centre.
			const FVector Centre = (FVector(RingTierCell[TI]) + FVector(0.5, 0.5, 0.0)) * Tier.Cell;
			if (FVector::Dist2D(Local, Centre) / Tier.Cell < 2.0) { continue; }
		}
		// Instances are relative to the centre cell's origin (the ring frame is unscaled, so this is in cm): within the
		// field's reach, which keeps them in a float's centimetres.
		const FVector OriginCm = FVector(Cell) * Tier.Cell;
		TArray<FTransform> PerSet[SlonkRocks::NumVariants];
		// (Each tier's cells hash apart: the same cell index in two tiers is not the same rocks.)
		const uint32 TierSalt = HashCombine(GetTypeHash(SeedBase), GetTypeHash(TI * 7919));
		for (int32 Y = -Range; Y <= Range; ++Y)
		{
			for (int32 X = -Range; X <= Range; ++X)
			{
				const FIntVector Key = Cell + FIntVector(X, Y, 0);
				const FVector CellMin = FVector(Key) * Tier.Cell;
				const uint32 Hash = HashCombine(HashCombine(GetTypeHash(Key.X), GetTypeHash(Key.Y)), TI == 1 ? GetTypeHash(SeedBase) : TierSalt);
				FRandomStream Rng(static_cast<int32>(Hash));
				for (int32 i = 0; i < Tier.PerCell; ++i)
				{
					const float Gz = (Rng.FRand() + Rng.FRand() + Rng.FRand() - 1.5f) * 1.2f; // ~gaussian, sigma ~0.6
					const FVector P = CellMin + FVector(Rng.FRand() * Tier.Cell, Rng.FRand() * Tier.Cell, Gz * Thick);
					const float Rad = (float)(FMath::Sqrt(P.X * P.X + P.Y * P.Y) / R);
					const float Xf = (Rad - Style.RingInner) / FMath::Max(Style.RingOuter - Style.RingInner, 0.05f);
					if (Rng.FRand() > RingDensityAt(Xf))
					{
						continue;
					}
					const float T = FMath::Pow(Rng.FRand(), 2.5f);
					const float RockR = Tier.MinR * FMath::Pow(FMath::Max(Tier.MaxR / Tier.MinR, 1.f), T);
					const FRotator Rot(Rng.FRandRange(0.f, 360.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(0.f, 360.f));
					PerSet[Rng.RandRange(0, SlonkRocks::NumVariants - 1)].Add(FTransform(Rot, P - OriginCm, FVector(RockR / SlonkRocks::UnitRadius)));
				}
			}
		}
		int32 N = 0;
		for (int32 V = 0; V < SlonkRocks::NumVariants; ++V)
		{
			Sets[V]->SetRelativeLocation(OriginCm);
			if (PerSet[V].Num() > 0) { Sets[V]->SetPieces(PerSet[V], {}); } else { Sets[V]->ClearPieces(); }
			N += PerSet[V].Num();
		}
		RingTierCell[TI] = Cell;
		RingTierRocks[TI] = N;
		bRebuilt = true;
	}
	RingLastLocal = Local;
	bRingLastLocal = true;
	for (UPlanetInstancesComponent* P : RingRocks) { P->SetVisibility(!bBeyondHorizon); }
	if (RingCarrier) { RingCarrier->SetVisibility(!bBeyondHorizon); }
	if (bRebuilt)
	{
		UE_LOG(LogTemp, Log, TEXT("PlanetBody %s: ring particles rebuilt, %d + %d + %d rocks (near, mid, far)"), *GetName(), RingTierRocks[0], RingTierRocks[1], RingTierRocks[2]);
	}
	bRingParticlesActive = true;
}

void APlanetBody::EnsurePatchComponents()
{
	const int32 Levels = FMath::Clamp(PatchLevels, 0, 4);
	bool bNewMIDs = false;
	while (Patches.Num() < Levels)
	{
		const int32 L = Patches.Num();
		UDynamicMeshComponent* P = NewObject<UDynamicMeshComponent>(this, *FString::Printf(TEXT("TerrainPatch%d"), L));
		P->SetupAttachment(Body);
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->SetGenerateOverlapEvents(false);
		P->SetMobility(EComponentMobility::Movable);
		P->CastShadow = false;
		P->bCastDynamicShadow = false;
		P->bAffectDistanceFieldLighting = false;
		P->SetVisibility(false);
		// The displacement pushes vertices past the un-displaced bounds.
		P->BoundsScale = 1.15f;
		P->RegisterComponent();
		P->SetRelativeScale3D(FVector(MeshUnitRadius));
		Patches.Add(P);
		UMaterialInstanceDynamic* Mid = nullptr;
		if (UMaterialInterface* Mat = SlonkMaterials::LoadOrFallback(SurfaceMaterial, TEXT("PlanetSurfacePatch"), true))
		{
			Mid = UMaterialInstanceDynamic::Create(Mat, this);
		}
		PatchMIDs.Add(Mid);
		bNewMIDs = true;
	}
	PatchHalfExtents.SetNumZeroed(Patches.Num());
	if (bNewMIDs)
	{
		// New instances start with the material defaults; give them the planet's style straight away.
		ApplyMaterials();
	}
}

void APlanetBody::BuildPatchLevel(int32 Level, double H)
{
	using namespace UE::Geometry;
	UDynamicMeshComponent* Comp = Patches.IsValidIndex(Level) ? Patches[Level].Get() : nullptr;
	if (!Comp || !Comp->GetDynamicMesh())
	{
		return;
	}
	const int32 N = FMath::Clamp(PatchGridSteps, 16, 400);
	const int32 W = N + 1;
	// Skirt depth and the lowering of the coarser surface underneath must match (see ApplyPatchRegions).
	const double Skirt = FMath::Max(Style.ReliefFraction * 4.0, 0.002);

	FDynamicMesh3 M;
	M.EnableAttributes();
	M.Attributes()->SetNumUVLayers(3);
	FDynamicMeshNormalOverlay* NO = M.Attributes()->PrimaryNormals();
	FDynamicMeshUVOverlay* UV0 = M.Attributes()->GetUVLayer(0);
	FDynamicMeshUVOverlay* UV1 = M.Attributes()->GetUVLayer(1);
	FDynamicMeshUVOverlay* UV2 = M.Attributes()->GetUVLayer(2);
	// Border vertices that fall between two vertices of the next coarser level (four times the spacing) carry
	// those two parents' gnomonic coordinates in UV1/UV2; the material displaces them by the mean of the parents'
	// heights, so the two levels meet exactly. Every other vertex is its own parent.
	auto AddVert = [&](const FVector& Pos, const FVector& Normal, const FVector2f& Own, const FVector2f& PA, const FVector2f& PB)
	{
		const int32 Vid = M.AppendVertex(Pos);
		NO->AppendElement(FVector3f(Normal));
		UV0->AppendElement(Own);
		UV1->AppendElement(PA);
		UV2->AppendElement(PB);
		return Vid;
	};
	TArray<int32> GridTris, SkirtTris;
	auto AddTri = [&](int32 A, int32 B, int32 C, TArray<int32>& Group)
	{
		const int32 Tid = M.AppendTriangle(FIndex3i(A, B, C));
		if (Tid >= 0)
		{
			NO->SetTriangle(Tid, FIndex3i(A, B, C));
			UV0->SetTriangle(Tid, FIndex3i(A, B, C));
			UV1->SetTriangle(Tid, FIndex3i(A, B, C));
			UV2->SetTriangle(Tid, FIndex3i(A, B, C));
			Group.Add(Tid);
		}
	};
	auto UVAt = [&](int32 i, int32 j)
	{
		return FVector2f((float)((2.0 * i / N - 1.0) * H), (float)((2.0 * j / N - 1.0) * H));
	};
	auto DirAt = [&](int32 i, int32 j)
	{
		const double U = (2.0 * i / N - 1.0) * H;
		const double V = (2.0 * j / N - 1.0) * H;
		return (PatchCenter + PatchEast * U + PatchNorth * V).GetSafeNormal();
	};
	const bool bHasParent = Level + 1 < Patches.Num() && PatchHalfExtents.IsValidIndex(Level + 1) && PatchHalfExtents[Level + 1] > H;
	for (int32 j = 0; j < W; ++j)
	{
		for (int32 i = 0; i < W; ++i)
		{
			const FVector Dir = DirAt(i, j);
			const FVector2f Own = UVAt(i, j);
			const bool bBorder = (i == 0 || i == N || j == 0 || j == N);
			FVector Pos = Dir;
			FVector2f PA = Own, PB = Own;
			if (bHasParent && bBorder)
			{
				// Parent spacing is 4 of our cells along the border; snap to the enclosing parent vertices.
				const bool bAlongI = (j == 0 || j == N);
				const int32 k = bAlongI ? i : j;
				const int32 k0 = (k / 4) * 4;
				if (k0 != k)
				{
					const int32 k1 = FMath::Min(k0 + 4, N);
					const int32 ia = bAlongI ? k0 : i, ja = bAlongI ? j : k0;
					const int32 ib = bAlongI ? k1 : i, jb = bAlongI ? j : k1;
					PA = UVAt(ia, ja);
					PB = UVAt(ib, jb);
					// Sit on the parent's chord so the un-displaced surfaces coincide too.
					const double T = (double)(k - k0) / (k1 - k0);
					Pos = FMath::Lerp(DirAt(ia, ja), DirAt(ib, jb), T);
				}
			}
			AddVert(Pos, Dir, Own, PA, PB);
		}
	}
	for (int32 j = 0; j < N; ++j)
	{
		for (int32 i = 0; i < N; ++i)
		{
			const int32 A = j * W + i, B = A + 1, C = A + W, D = C + 1;
			AddTri(A, C, B, GridTris);
			AddTri(B, C, D, GridTris);
		}
	}
	// Skirt: the boundary loop counter-clockwise (opposite to the grid's edge traversal) hung down by Skirt.
	TArray<int32> Loop;
	for (int32 i = 0; i <= N; ++i) { Loop.Add(i); }
	for (int32 j = 1; j <= N; ++j) { Loop.Add(j * W + N); }
	for (int32 i = N - 1; i >= 0; --i) { Loop.Add(N * W + i); }
	for (int32 j = N - 1; j >= 1; --j) { Loop.Add(j * W); }
	TArray<int32> Lower;
	for (int32 Vid : Loop)
	{
		const FVector Pos = M.GetVertex(Vid);
		const FVector Dir = Pos.GetSafeNormal();
		const FVector2f Own = UV0->GetElement(Vid), PA = UV1->GetElement(Vid), PB = UV2->GetElement(Vid);
		Lower.Add(AddVert(Pos - Dir * Skirt, Dir, Own, PA, PB));
	}
	for (int32 k = 0; k < Loop.Num(); ++k)
	{
		const int32 P = Loop[k], Q = Loop[(k + 1) % Loop.Num()];
		const int32 Pd = Lower[k], Qd = Lower[(k + 1) % Loop.Num()];
		AddTri(P, Q, Pd, SkirtTris);
		AddTri(Q, Qd, Pd, SkirtTris);
	}
	if (SkirtTris.Num() < 2 * Loop.Num())
	{
		UE_LOG(LogTemp, Warning, TEXT("PlanetBody %s: patch skirt incomplete (%d of %d triangles)"), *GetName(), SkirtTris.Num(), 2 * Loop.Num());
	}
	// Front faces outward.
	if (GridTris.Num() > 0)
	{
		const FIndex3i T0 = M.GetTriangle(GridTris[0]);
		const FVector Centroid = (M.GetVertex(T0.A) + M.GetVertex(T0.B) + M.GetVertex(T0.C)) / 3.0;
		if (FVector::DotProduct(M.GetTriNormal(GridTris[0]), Centroid) < 0.0)
		{
			M.ReverseOrientation(false);
		}
	}
	Comp->GetDynamicMesh()->SetMesh(MoveTemp(M));
	if (PatchMIDs.IsValidIndex(Level) && PatchMIDs[Level] && Comp->GetMaterial(0) != PatchMIDs[Level])
	{
		Comp->SetMaterial(0, PatchMIDs[Level]);
	}
}

void APlanetBody::SetPatchesActive(bool bActive)
{
	if (bPatchesActive == bActive && !bActive)
	{
		return;
	}
	bPatchesActive = bActive;
	for (int32 L = 0; L < Patches.Num(); ++L)
	{
		if (Patches[L])
		{
			// Levels whose extent collapsed onto the previous one are not drawn.
			const bool bUsed = PatchHalfExtents.IsValidIndex(L) && PatchHalfExtents[L] > 0.0;
			Patches[L]->SetVisibility(bActive && bUsed && !bBeyondHorizon);
		}
	}
	ApplyPatchRegions();
}

void APlanetBody::ApplyPatchRegions()
{
	// Each surface lowers itself under the patch level drawn on top of it; the patch's skirt hides the step.
	const double R = GetRadiusCm();
	const float DepthCm = (float)(FMath::Max(Style.ReliefFraction * 4.0, 0.002) * R);
	const FLinearColor C(PatchCenter.X, PatchCenter.Y, PatchCenter.Z, 0.f);
	const FLinearColor E(PatchEast.X, PatchEast.Y, PatchEast.Z, 0.f);
	const FLinearColor Nn(PatchNorth.X, PatchNorth.Y, PatchNorth.Z, 0.f);
	auto Set = [&](UMaterialInstanceDynamic* Mid, double InnerExtent)
	{
		if (!Mid) { return; }
		Mid->SetVectorParameterValue(TEXT("InnerCenter"), C);
		Mid->SetVectorParameterValue(TEXT("InnerEast"), E);
		Mid->SetVectorParameterValue(TEXT("InnerNorth"), Nn);
		Mid->SetScalarParameterValue(TEXT("InnerHalfExtent"), bPatchesActive ? (float)InnerExtent : 0.f);
		Mid->SetScalarParameterValue(TEXT("InnerDepthCm"), DepthCm);
	};
	for (UMaterialInstanceDynamic* Mid : PatchMIDs)
	{
		if (Mid) { Mid->SetScalarParameterValue(TEXT("ParentBlend"), 1.f); }
	}
	double Top = 0.0;
	for (int32 L = 0; L < PatchMIDs.Num(); ++L)
	{
		const double Inner = L > 0 && PatchHalfExtents.IsValidIndex(L - 1) ? PatchHalfExtents[L - 1] : 0.0;
		Set(PatchMIDs[L], Inner);
		if (PatchHalfExtents.IsValidIndex(L) && PatchHalfExtents[L] > 0.0)
		{
			Top = PatchHalfExtents[L];
		}
	}
	Set(DetailSurfaceMID, Top);
	Set(SurfaceMID, 0.0);
}

void APlanetBody::UpdatePatches(const FVector& ViewLoc)
{
	const int32 Levels = FMath::Clamp(PatchLevels, 0, 4);
	// (None under a giant's own face: they carry a rocky world's relief, and the face is drawn from the direction alone.)
	if (Levels == 0 || !bDetailActive || !Body || bGiantFaceShown)
	{
		SetPatchesActive(false);
		return;
	}
	// Camera in the body's unit space (the body is scaled by its radius).
	const FVector Cam = Body->GetComponentTransform().InverseTransformPosition(ViewLoc);
	const double Dist = Cam.Size();
	const double Alt = Dist - 1.0;
	if (Dist < 1e-3 || Alt > PatchMaxAltitudeRadii)
	{
		SetPatchesActive(false);
		return;
	}
	EnsurePatchComponents();
	const FVector C = Cam / Dist;
	const double H0 = FMath::Max((double)PatchExtentPerAltitude * FMath::Max(Alt, 0.0), (double)PatchMinHalfExtent);
	const bool bRebuild = !bPatchesActive
		|| (C - PatchCenter).Size() > 0.3 * PatchHalfExtent0
		|| H0 > PatchHalfExtent0 * 1.3 || H0 < PatchHalfExtent0 / 1.3;
	if (bRebuild)
	{
		PatchCenter = C;
		FVector E = FVector::CrossProduct(FVector::ZAxisVector, C);
		if (E.SizeSquared() < 1e-6)
		{
			E = FVector::CrossProduct(FVector::XAxisVector, C);
		}
		PatchEast = E.GetSafeNormal();
		PatchNorth = FVector::CrossProduct(C, PatchEast).GetSafeNormal();
		PatchHalfExtent0 = H0;
		const double MaxExtent = 1.3; // ~52 degrees of arc in gnomonic units; wider is pointless on a sphere
		double Prev = 0.0;
		for (int32 L = 0; L < Patches.Num(); ++L)
		{
			const double H = FMath::Min(H0 * FMath::Pow(4.0, L), MaxExtent);
			PatchHalfExtents[L] = Prev >= MaxExtent ? 0.0 : H;
			Prev = H;
		}
		for (int32 L = 0; L < Patches.Num(); ++L)
		{
			if (PatchHalfExtents[L] > 0.0)
			{
				BuildPatchLevel(L, PatchHalfExtents[L]);
			}
		}
	}
	SetPatchesActive(true);
}
