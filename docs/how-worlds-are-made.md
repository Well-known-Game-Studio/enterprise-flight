# How worlds are made

[Back to the README](../README.md) · [All the docs](README.md)

A world is a seed and a set of rules. The same seed makes the same world, to the pebble, on any visit, and the same surface serves the view from space and a walk across a canyon floor. This page goes through it from the ground up. What you find there as a player is in [worlds](worlds.md).

## The height of the ground

Height is computed in double precision on the CPU, as a function of where you are. There are two stages:

- **Structure**, down to 200 m: continents, ranges, tablelands, canyons, craters. What there is depends on the kind of world. Where no rain has ever worn a world there are blunt highlands under craters of every size, with shields, cones and lapped flows on one that lava makes.
- **Refinement** uses the slope of the larger landforms to place fractured rock on cliffs, talus and boulders beneath them and hummocky soil on the flats.

Relief is in proportion. An Earth-size world's highest ranges stand about 7 km. A smaller world, with its weaker gravity, holds up more for its size: relief goes as the square root of the radius, so one half an Earth's size keeps seven tenths of its mountains' height. Canyons go by the same root, 1.6 km deep and 16 km rim to rim on an Earth-size world.

## The land worn by its water

Noise alone makes hills that lead nowhere. So each world with rain also has a model of its whole surface, made once on the first visit and kept on the disk, in which water does its work:

1. Winds carry rain from the seas, and leave less of it behind the ranges.
2. Rain runs down the land into rivers, which cut their valleys as fast as their flow and the rock allow.
3. Hollows fill to a lip and become lakes, or dry out to salt where the air takes more than the rivers bring.
4. Rivers bend, join, fall over scarps, and build deltas where they reach the sea.

Near the ship the same thing is done again at a finer grain, so that ranges drain, small valleys lead to larger ones, and hills stand between them. What wears a world fits the world. Moons keep their craters. Titan-like moons are worn by methane, slowly.

The measurements this was judged by, against maps of real land, are in [research/terrain-realism.md](research/terrain-realism.md).

## Drawing it

The surface is a cube made round, and each face is a quadtree of mesh chunks that split toward the camera, starting with six faces in orbit. Near the ground the default split threshold is 12.5 cm per cell. Actual spacing depends on the planet radius, the face location and the depth limit. Chunks are built on worker threads, those in view and nearest first. How fast, and what was done about it, is in [perf/terrain-speed.md](perf/terrain-speed.md).

The sea is part of the same mesh. Within a few kilometres its vertices ride a swell of four Gerstner waves, so the horizon and the ship's shadow move with it. On top of that it is shaded with wind waves at two scales, sand shows through the first metres, and there is foam along the shore and on the crests.

## Rock close up

https://github.com/user-attachments/assets/1dfca947-af25-40f8-b6fa-7b444f17250c

Down the inner gorge of a canyon on the Earth-like world at 250 m/s, 150 m above the floor. The canyon has eight beds. Each has a seeded thickness and hardness. Where the rock is layered, adjacent beds share their boundaries. A bench can widen as the next one narrows without opening a gap. A hard bed keeps a steep lip until a fracture wears it back. Softer layers grade into the slope below. Side canyons cut across the beds and end in amphitheatres where the floor climbs back toward the plateau.

The ground is dressed with four tileable texture sets (bedded cliff, talus, desert soil, scrub) baked in Blender from procedural shaders on a 4-D torus so they wrap, packed to colour + height and normal + occlusion + roughness, and chosen per pixel by slope, rock and moisture. They are laid down in 20 m hashed cells of a planet-local lattice, each with its own heading in a frame tied to the ground and projected triplanar within it, so 5 m tiles never line up into a quilt and the beds stay horizontal on the cliffs; the sets modulate the procedural colour rather than replace it. `tools/planet_materials/bake_terrain_textures.py` bakes them and `import_terrain_textures.py` imports them headless.

https://github.com/user-attachments/assets/b5fc52da-83d4-46f8-b1a1-9e7d6caee3a4

https://github.com/user-attachments/assets/9fcfa463-ebdb-42cd-8770-73718401e19d

https://github.com/user-attachments/assets/49ab1990-8066-4a10-9c2d-077e42233f7e

The surface generator samples the rock beneath a location from the planet’s land model. Where no stored model exists, it uses the same crust and mineral provinces that build that model. [SurfaceGeology.h](../unreal/Source/Slonk/SurfaceGeology.h) combines the result with hardness, solubility, slope, local river and bank coverage, and the effect of the world’s solvent. The land model’s height change distinguishes places that erosion has cut down from places where sediment has accumulated.

| Ground | What to look for |
| --- | --- |
| Lunar impact fields | Angular ejecta, splinters and pale dust, with darker fragments in basalt basins |
| Fresh lava flows | Porous clinker and jointed blocks with a darker rind |
| Sedimentary plateaus | Shelves, standing fins and flakes along the bedding |
| Ice crust | Pale shards where ice forms the bedrock, with exposed stone in some ranges |
| Floodplains and channels | More rounded cobbles and flat shingle where liquid has carried material |

The [terrain material](../tools/planet_materials/terrain_material.py) blends neighbouring mineral colours across each boundary. It filters narrow joints as they shrink on screen. The [loose rock material](../tools/planet_materials/ground_rock_material.py) uses the same mineral palette for fallen blocks and blends toward the local tint at their bases. On sheltered slopes, fine soil softens the transition between exposed rock and scree.

A mesa’s hard cap and softer lower beds form broad benches. The dry profile fades out as planetary moisture rises from 0.12 to 0.42. Wetter worlds keep their existing slopes, which also determine where wildlife can settle. Intersecting planes give isolated towers broad faces and angled corners. Each tower comes from a three-dimensional cell sliced by the planet surface. The cell determines which end of a weak cap erodes first and how much stone remains on its lower shoulder. Fractures follow rays from the centre of that slice to the lip, so a tilted joint can open at the edge without drilling a pit through the centre. The walls blend into the original apron of fallen rock at the base.

Mineral layers dip across neighbouring formations and change thickness along a face. Broad pale bands follow the rock layers. The fine grain interrupts individual fractures without bending them into loops. Where a smoothed normal points over the lip of a steep cliff, the terrain material uses the triangle’s orientation to correct the texture projection.

Where the plateau ends, erosion cuts back the crest while the base projects into the valley in broad ribs. Narrow recesses break up the middle of a cliff. On canyon walls, neighbouring beds shift together while the floor and rim stay fixed. On dry worlds, a side canyon that runs nearly parallel to the main canyon fades into a series of ribs and recesses. This keeps the angle between the channels from carving a straight ramp along the valley. Resistant beds can fade along a face, so a bench can end halfway across a cliff. On exposed slopes, smaller shelves follow gently dipping layers across terrain chunks. Where rain has worn the rock, downhill channels and smaller tributaries interrupt those shelves. These local cuts use the slope and moisture of the terrain. They do not change the drainage network that supplies rivers and lakes.

The terrain passes the positions of shelf edges, rubble aprons and channels to the rock generator. Embedded slabs follow the contour of the lip. At a cliff’s foot, local heaps of fallen blocks raise the ground by up to 3.9 m. The same field controls how much loose rock collects on those heaps. Chips spread farther downslope and runoff clears some of the loose material. Outside settlement clearings, gravel returns before boulders. At a cliff settlement, loose rocks follow the strip of ledges where houses can stand. The strip extends 300 m each way across the wall and has a further 52 m buffer for building corners, footings and rock size. Exposed ground and sheltered pockets shift the edge of the clearing by up to 90 m. Gravel and blocks return gradually over the next 180 m. Ordinary towns keep their circular clearings.

On dry, rain-eroded tablelands, low sandstone shelves stretch between isolated towers. Cross-cutting washes break these shelves into shorter runs. The broad folds reach into the valley beyond the belt of loose sediment and remain visible beyond the range of the fine terrain mesh. Sediment softens small gullies and covers exposed rock on the wash floors. Fine channels cut deeper along the divides. The valley shapes use the same planet coordinates at every level of detail. They fade out near water and leave river routing to the drainage model. Lunar, icy and fresh volcanic crusts retain their own surface treatments.

The surface mesh rises into shallow, fractured ribs at walking distances. The ribs and debris sample the same planet coordinates across chunk boundaries. Bands of exposed rock break up into pockets of rubble and grit. Salt pans, marshes, dunes and snow suppress loose rock. On steep slopes, the local rock’s angle of repose limits how much debris stays put. The rock field represents the results of erosion. Individual stones stay in place during play.

Each chunk places stones directly on its rendered triangles. Eleven profiles each have three independently seeded meshes. All three levels of detail share the same fracture planes for a given mesh, with 5,120, 1,280 and 80 triangles respectively. Collision uses a convex approximation built from the coarsest mesh. The smallest chips start at 2.3 cm before abrasion and exposed beds can span 9.4 m.

Each size class has its own nested lattice. When the terrain refines, most large rocks stay in place while finer fragments appear. Nearby stones at least 45 cm across can block the crew on foot. Use `ship terrain rocks` for counts, `ship terrain rocks off` or `ship terrain rocks density <x>` to control coverage, and `ship terrain rocks check` to trace collision near the player.

To compare the same slopes after a change, run [the mesa](../tools/perf/planet_mesa_shelves.txt), [the cliff base](../tools/perf/planet_cliff_debris.txt) and [the wetter hillside](../tools/perf/planet_rock_channels.txt) with [the Mac flight runner](../tools/perf/mac_planet_flight.py). The last three mesa views look down onto the rim, across the valley and over the saddle. The [rockfall route](../tools/perf/planet_rockfall.txt) looks back toward the cliff from six positions on the valley floor. The views at 635, 720 and 790 m share a heading so the transition into the rockfall field is easier to inspect. These inspection routes use a synchronous 64×64 land model per face for repeatable captures. The game keeps its usual settings. Camera heights are relative to the generated ground. For a moving view, fly the [canyon descent](../tools/perf/planet_canyon_descent.txt) with the usual land settings.

The [rock material](../tools/planet_materials/ground_rock_material.py) adds bands to bedded stone, dark cavities to clinker and smoother highlights to water-worn stones and ice. The [terrain material](../tools/planet_materials/terrain_material.py) receives impact dust, volcanic and ice weights through the GroundRegime vector. The [Mars](../tools/perf/planet_mars_rocks.txt) and [moon](../tools/perf/planet_moon_rocks.txt) flight scripts each capture four views, including one near eye height. The [lava](../tools/perf/planet_lava_rocks.txt), [ice](../tools/perf/planet_ice_rocks.txt) and [hazy moon](../tools/perf/planet_titan_rocks.txt) routes start from seed 15 and use the same two low views as the rocky moon. The hazy moon command tries consecutive seeds until the moon has an atmosphere. Run any of them with `tools/perf/mac_planet_flight.py` and its `--script` option against a staged Development build. The surface and wildlife watch cameras use the on-foot shadow range even when you control a ship.

## Plants

On a living world the ground grows as well. Grass, bushes and trees are placed the same way as the rocks, over each terrain chunk from its own grid, on lattices nested in the quadtree so a tree is found again where it stood as the chunks refine under it: every tree near by, and fewer the further off, out to five kilometres or so and to the horizon at the highest setting of the ground's detail; bushes to seventy-five, grass on the last level, where the crew walk through it.

They grow where the world's own fields say: forest in stands with clearings at the kilometre scale, thickest where the ground is wet, broadleaves in the warm lowlands giving way to conifers with the cold of height and latitude, stunted toward a treeline and gone above it; grass on the moist, level ground, thinning under the canopy, browning as it dries; a line of trees along a river on a canyon floor; nothing on steep rock, under snow, in a town or on a world without air or life. The bushes stand on the very dots the terrain material paints as scrub (the same cells, hashed the same way, as wide as the dot), so the dark speckle seen from the air becomes a bush underfoot.

How much grows comes from the kind of world: everything on an Earth-like or ocean world, a little scrub on a desert, nothing on the rest.

The meshes are built in code, like the rocks: tufts of curved blades, bushes and broadleaf crowns of leaf cards on stems and branches, conifers in tiers of drooping needle cards, each with three levels of detail. `M_Foliage` (`tools/planet_materials/foliage_material.py`) masks the cards into leaves and needles from their UVs, lets the sun through them, tints each plant from the terrain's wet and dry colours where it stands, and sways it from the root in slow gusts with the leaves fluttering, out to three hundred metres. Tree trunks are solid round the crew like the rocks. `ship terrain goto green <alt m>` finds the wettest level lowland of the world below; `ship terrain rocks` counts rocks and plants together.

## Clouds and weather

The clouds are two things that hand over to each other. Near a world the sky overhead is a ray-marched volumetric layer, placed by the world's kind (cumulus from a couple of kilometres up on an Earth-like world, a marine deck on an ocean world, Mars's wisps at ten, Venus's acid deck at fifty) and then lifted by the height of the land under it (not a deck far over the highest peaks, as a Venus's or a hazy moon's), read from the height field, so the base clears the plateaus and the shuttle's landing grounds rather than sitting on them.

Where the clouds are comes from a weather map made for each world as you approach it, an equirectangular field over the sphere with the continent-scale masses drawn into east-west fronts, the hundred-kilometre cells that break a deck up, and the cloud type by region, so from orbit the layer is masses and lanes of clear air rather than one pattern tiled to the horizon, and the sky overhead can be overcast or clear by where you land.

The layer is drawn out to about nine hundred kilometres up; across the next six hundred it thins as the planet's cloud shell comes in, and the shell reads the same map through the same coverage formula, lit by the sun through that atmosphere so it reddens and dies away across the terminator as the layer does, so the masses you flew under are the ones you see from orbit. Weather drifts over the ground at a jet-stream pace. Climbing out, the sky darkens with the air above you, the stars come through across the middle of the daylight range, and the sky light fades with altitude so the night side is dark from orbit.

The research behind the clouds, on Earth and elsewhere, is in [research/planetary-clouds.md](research/planetary-clouds.md).

## Air

Atmospheres are volumetric, with real scale heights. The gas and ice giants have no ground: the banded sphere is their ten-bar deck, under a hydrogen sky.

## Peoples and their towns

Who lives on a world is rolled from its seed with everything else: an age, a way of building from built to grown, a liking for cliffs, a size, wall colours and a light for the night. The science scan names them.

Settlements stand on three nested sets of points: regions of 25 km, clusters of 6 km, towns of 1.6 km, on low, level land that is wet enough. The lights seen from orbit are the same points, so a city is where its glow was. As you come within thirty kilometres it is laid out as its people build: footpaths between huts, lanes that wander from a keep, a street grid with avenues, or rings of pale stone round a plaza. Each town keeps to its own ground and each building to its own lot, on a plinth where the ground slopes. Roads run between neighbours, edge to edge.

Where a people likes cliffs, a town by a scarp is built into it, the backs of the houses set into the rock and their floors carried down on footings.

Every building is solid, for the shuttle and for people on foot, who can walk the streets and stand on the roofs.
