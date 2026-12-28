# enterprise-flight

<img width="100%" alt="The highlight run: down a river canyon on an Earth-like world at 250 m/s, the shuttlecraft out of the fantail bay and home, a herd bolting from the ship in a cloud of dust and a flock wheeling overhead, a sky-jelly drifting beside the ship on a strange world's coast, the ship side-on past an iron-age town built into the terraces of a cliff, the captain beamed down to the foot of its wall and back, the climb away from the world, warp to the ringed ice giant Caerulea and down to its icy moon, then through a ring's rocks, low over the Sun's granules, to a young star in its disk with jets from its poles, a planetary nebula from outside and from within, a close pair trading gas, and a black hole with a crew member on the hull as the ship holds orbit round it" src="docs/media/highlight.webp" />

Eight minutes of play shown in three and a half, filmed in a few takes (the cruising stretches sped up, the warp most of all): down a river canyon on an Earth-like world, the shuttlecraft out of the fantail bay, up the canyon and home again, the same world's herd grazing among the savanna trees until the ship's pass sends it bolting in a cloud of dust, a flock wheeling overhead, a sky-jelly drifting beside the ship on a strange world's coast, across to an iron-age town built into the terraces of a cliff and along it side-on, the captain beamed down to the foot of its wall and back aboard, the climb away from the world as it falls behind the ship, warp to Caerulea, and down to its icy moon with the ringed giant on the horizon. Then out among the stars: through a ring's rocks, low over the Sun's granules, a young star in its disk with jets from its poles, a planetary nebula from outside and from within its shells, a close pair (an orange star pulled into a teardrop, feeding a white dwarf's disk), and a black hole, the light of its disk bent round it, with a crew member out on the hull as the ship holds orbit.

A flyable, life-size Star Trek solar system in Unreal Engine 5.8. You fly a kinematic Enterprise with impulse and warp drive through a procedurally generated star system at real scale, with its three nearest real neighbours a transwarp leg away: planets with terrain, atmospheres, clouds and rings, an asteroid belt, spinning space stations, patrolling starships that warp between them, a Borg cube, and combat with shields, phasers, torpedoes and a tractor beam. A floating origin keeps AU-scale distances precise, the Star Trek VI bridge set gives a first-person view from the captain's chair, and warp can be watched as the physics says it would look: aberration, Doppler shift and the multiple images of other ships seen through their own light.

The project lives in `unreal/` (open `Slonk.uproject` in UE 5.8, build the `SlonkEditor` target, open the `SpaceTest` map and press Play; the Unreal project and module keep their original working name, Slonk). C++ is in `unreal/Source/Slonk`; materials and the map are generated assets under `unreal/Content/Slonk`. The highlight is an animated WebP in `docs/media`; the clips below are 1080p videos hosted as GitHub attachments, all captured in play.

## Scale

The system is real size. Planets are thousands of kilometres across, orbits are tenths of an AU to tens of AU apart, and the ship is 305 m long, so nothing is faked with a skybox: the planet behind the station below really is 23,000 km away. Full impulse is a quarter of the speed of light, with a throttle curve that still gives km/s precision near a station.

https://github.com/user-attachments/assets/96eae552-1a59-4d7b-ac8a-1a73c8f5f434

https://github.com/user-attachments/assets/c0b3dcb8-a531-453d-9af0-8e594d3b8e7c

Looking aft from beside Starbase 11: a slow drift past the station, then full impulse. The station is gone in a blink and the Earth-like world behind it shrinks to a coin in ten seconds.

## Warp, the relativistic view

Alongside the classic streak-and-flash, the ship has a view of faster-than-light travel rendered as the physics says it would look: aberration crowds the whole sky toward the bow and empties the sky astern, the Doppler shift blues what is ahead and reddens what is behind, and other ships at warp are seen through their own light, which means several of them at once. It is a post-process on the real frame (U switches, or `ship warpvis real` in the console), so planets, stations, the sun and other ships all go through it, and the effects below are not canned animations but what the camera sees of the live scene.

Our own jump to warp 2 beside the Earth-like world, chase camera: the planet is gone in the flash, the star field crowds toward the bow and blue-shifts, and the sun slides in from the edge of the view:

https://github.com/user-attachments/assets/1738271c-bc6a-420f-ac5a-80bc6b9d363a

Warp 1, 1.5, 2 and 2.5 with the sun 70° off the bow, out of the frame to starboard. Aberration carries it into view and toward the bow a step at a time, the shift whitens it, and by warp 2.5 almost the whole sky is in the forward hemisphere:

https://github.com/user-attachments/assets/3bc08613-48fd-4179-9288-74d31f00863b

Dropping out of warp at the ringed ice giant, flown by the autopilot. At warp the giant ahead is a crushed, brightened blue blob among the crowded stars; at the drop the sky relaxes outward and the giant is there with its rings and two moons, forty thousand kilometres off, with the edge of the nebula beyond it filling the left of the view:

https://github.com/user-attachments/assets/22a90b0a-2f92-49e9-901d-b05951614d72

The same jump from the captain's chair, the sun coming onto the viewscreen as the ship works up to warp 2:

https://github.com/user-attachments/assets/d4212a68-c7ba-4f40-9a71-c494fa83895e

Transwarp, above warp 9.9, is a thousand times faster again and the view says so. The aberration clamp rises from warp 9.9's ring of stars to a knot ahead of the bow, and the Doppler shift runs off the ends of the visible band: what is ahead goes violet and then ultraviolet-black, what is behind goes red and then fades to nothing, and the beamed light ahead collapses into a violet halo with a white core. The run-up from warp 5 to 9.99, chase camera:

https://github.com/user-attachments/assets/4c279b67-d5eb-4a97-a27a-04332f1b8c9b

Other ships at warp are drawn where their light is, with the visual light speed scaled down (`ship cscale`) so the sweeps span seconds instead of microseconds. Light from the point of the track nearest you arrives first, and the images then run outward along the track in both directions from that point. Head-on arrival: the ship pops into view at its arrival point first, and an after-image then runs backward up the track, red-shifted and shrinking, until it replaces the old pre-departure image:

https://github.com/user-attachments/assets/090eb0fe-ecf2-4f09-8250-cb81ca560c56

Across the bow: a ship nine kilometres to port warps to a point ahead and the track crosses the view. The ship is seen at the destination before its old image at the departure point has gone, and a red-shifted copy runs back along the track to meet it:

https://github.com/user-attachments/assets/5243ab51-0288-4dac-94b7-830d4300cf68

Departure from alongside: the live ship is gone in a blink, the image of it before departure stays where it was, then runs up the track after it, red-shifted and dimming:

https://github.com/user-attachments/assets/7803ede5-cecd-4408-b4d0-a2e8efa686b4

<img width="49%" alt="Three images of one ship on its warp track: the live ship at the arrival point, the red-shifted after-image running back, and the old image still at the departure point" src="docs/media/still_rel_images.jpg" /> <img width="49%" alt="The sun carried toward the bow at warp 2.5, with the stars crowded forward" src="docs/media/still_rel_sun.jpg" />

## Impulse and warp

Warp speed follows the show's curve (warp 1 is light speed, warp 3 is 39 c), so a hop between orbits takes seconds and crossing the system takes a minute. Two warp looks are built in, switched with U (or `ship warpvis classic` and `ship warpvis real` in the console): the relativistic view above, and the classic streak-and-flash below.

https://github.com/user-attachments/assets/77f7650e-2cd8-475f-9d0e-addd550871f8

In the classic view transwarp has a look of its own too: the streaks take cycling rainbow hues and run longer and faster, the radial blur splits into a prism along every streak, and a prismatic ring sweeps out from the vanishing point. The same run-up from warp 5 to 9.99:

https://github.com/user-attachments/assets/d1a76720-41e4-4bc3-ae41-177799456d21

## Time

Everything in the world runs on one clock, in real time at ×1: the hull's travel, the traffic's warps, repairs, sickbay, the crew's day, the missions and the fleet. The player scales it: 8 and 9 step through ×1, ×10, ×60, ×600 and ×3600 (`ship clock <n>` in the console), and the HUD's TIME line shows the scale in effect, the stardate and the hour. A fight, a warp charge or drop, a landing, the atmosphere, or a body or station the ship is closing on holds it at ×1 and says so; the request comes back when the moment passes. Steering, the camera, the effects and the panels keep real time whatever the scale.

The autopilot drives the clock on a warp leg: it picks a cruise (the drive's setting, raised until the leg fits about a minute of real time, never past 9.9 unless transwarp was already set) and dilates so the remaining distance is about a minute, falling back to ×1 for the last stretch and the drop. Fleet ships' legs and mission deadlines are the distances at warp, so "9 h out" is when she arrives and a deadline is reachable at any pace. The design is in `docs/time-design.md`.

## Star systems

The Sun's three nearest real neighbours are in the sky at their true bearings and distances: Alpha Centauri (a yellow star with an orange companion 23 AU out, 4.37 light-years), Barnard's Star (a red dwarf, 5.96) and Sirius (a white star with a white-dwarf companion 20 AU out, 8.6). Each is a full system generated from a seed at play start: a star of its spectral class, four to seven planets placed by temperature band (lava and Venus-like worlds inside, Earth-like and ocean worlds in the temperate zone, giants and ice worlds beyond), a companion star with a few worlds of its own where there is one, rings and moons where the giants roll them, a belt in two systems out of three, a station with patrol ships at every planet, and a nebula past each ringed giant. Every body of a system hangs from one anchor, so the floating origin moves a system as a unit and a world keeps its exact place after a light-year crossing.

Getting there is a transwarp leg. Below warp 9.9 the drive follows the show's curve; above it the curve climbs toward the warp 10 asymptote, and warp 9.99 crosses a light-year in about fifteen seconds. In the console `ship systems` lists the systems with their distances, `ship nav target Sirius` picks one (or I filters the nav list to stars and L cycles to it) and P hands the leg to the autopilot, and the HUD reads distances in light-years. The neighbouring suns are visible from home as points of their own colour, and on arrival the sunlight, the sky and the horizon hand-overs all belong to the new star.

The leg to Alpha Centauri, flown by the autopilot: the jump beside the Earth-like world and the transwarp streaks, then the drop ten AU out with the two suns ahead:

https://github.com/user-attachments/assets/d3d34352-bdb5-4363-a01e-ef90f61cbeea

On to Alpha Centauri IV, the system's Earth-like world, its twin suns in the sky:

https://github.com/user-attachments/assets/1217dacf-b4f1-4b20-89b8-4c7c6707035b

<img width="100%" alt="The two suns of Alpha Centauri from ten AU out" src="docs/media/still_acen_suns.jpg" />

## Planets

Every world is generated at real scale from a seed. The height field is computed in double precision on the CPU in two stages, the way Outerra layers fractal detail over its elevation data: a structure stage (domain-warped continents, eroded mountain ranges whose finer ridges fade on the steep flanks the coarser ones build, so the crests stay sharp over smooth spurs and open valleys, canyons cut into uplifted tablelands, looping in incised meanders where the river wandered before the land rose, with fluted, stratified walls, side canyons that narrow to amphitheatres, buttes standing on their floors and a river down the inner gorge; the tablelands end in scarps, a sheer cliff of the caprock over a talus apron, with mesas and then buttes standing before them and, on the dry worlds, badlands gullied into the soft beds below; and where no rain has ever worn a world, blunt highlands under craters of every size, with shields, cones and lapped flows on one that lava makes) down to 200 m, and a refinement stage that synthesises what lies below it from the structure's local slope (fractured rock on cliffs, talus and boulders beneath them, hummocky soil on the flats) down to 25 cm. Both are deterministic functions of position, so nothing is stored and every visit is the same place. The surface is drawn through a cube-sphere quadtree of mesh chunks that splits toward the camera from six root chunks in orbit down to those 25 cm cells on the ground, so the same surface serves the view from space and a flight along a canyon floor. The sea is part of the same mesh at the water level: within a few kilometres its vertices ride a swell of four Gerstner waves (real geometry, so the horizon and the ship's shadow move with it), and on top of that it is shaded with baked wind waves at two scales that scroll with time and fade out by twenty kilometres so the sun glint from orbit stays sharp, sand showing through the first metres, foam along the shore and on the crests. Atmospheres are volumetric with real scale heights, and near a planet its clouds are a volumetric layer whose height, thickness, density, continuity and colour come from the world's style (cumulus from 2 to 10 km on an Earth-like world, the sulphuric deck from 48 to 70 km on a Venus, thin ice wisps on a Mars, a continuous haze on a Titan-like moon) and that throws its shadows across the ground; the textured cloud shell, now at the top of that layer, takes over from orbit; planets turn at real day lengths, relief is in real proportion (an Earth-size world's highest ranges stand about 7 km; a smaller world, with its weaker gravity, holds up more for its size, the relief going as the square root of the radius, so a world half an Earth's size keeps seven tenths of its mountains' height rather than half; snow lies above a snowline of about 5 km at the equator falling with latitude to the sea at the poles, and the forest stops at a treeline three quarters of the way up to it; the canyons go by the same root, the Grand Canyon's 1.6 km deep and 16 km rim to rim on an Earth-size world, half a kilometre deep on one a tenth the size), and the gas and ice giants have no ground at all: the banded sphere is their ten-bar deck, under a hydrogen sky with a real scale height and a volumetric cloud layer whose zones, belts and storm ovals come from a zonal weather map, white tops over deeper rust and cream, or a few methane streaks over an ice giant's blue haze. There is nothing to land on; below a few tens of kilometres above the deck the pressure climbs past what the hull takes, the HUD reads it in bar, and the airlock stays shut. The home system has a Jovian giant with showcase moons as well as the ringed ice giant Caerulea. Inhabited worlds have peoples of their own, rolled from the seed with the style: on an Earth-like world the style lit an industrial, modern or starfaring people, on one it left dark often a people before electricity, and deserts (often cliff dwellers), ocean and ice worlds have their own; a world with nobody of its own that the Federation settles gets colonists. A people has an age (stone, iron, industrial, modern, starfaring), a way of building from built to grown, a liking for cliffs, and its own wall colours and night light (firelight, lamps, sodium, warm or cool white, or a living teal or violet), and the science scan names them. Their settlements stand on the nested point fields that light the terrain at night (25 km regions, 6 km clusters, 1.6 km towns on low, level land wet enough for them) as you come within thirty kilometres, laid out as they build: hamlets of huts and longhouses round a fire for the stone age, more fires between them and trodden paths out across the grass; villages round a round keep (or a fire, in a smaller one) for the iron age, adobe on a desert, their houses fronting onto dirt lanes that wander out from the heart and turned every way between them; the early ages' fires burn and flicker day and night, and from orbit their settlements are faint warm smudges where an electric people's are cities of light; brick towns on a grid with halls and chimneyed works for the industrial; blocks, tiered towers and pitched-roof houses on a street grid with avenues every few rows for the modern, towers at the heart of a city and a landing pad with a lit ring; spires and domes for the starfaring; rings of pods round a plaza of bulb towers for a people who grow their buildings, pale stone ring ways curving side by side between the rings and spiral spokes out from the plaza, their edges aglow at night. The builders keep every building off the ways, which the terrain paints from the same numbers. Where a people likes cliffs, a town near a scarp or a canyon wall is built into it: at the foot of each riser, the backs of the houses set into the rock at both corners and their floors carried down to the scree on footings of masonry to the lowest of the ground in front, the early ages' adobe climbing two and three storeys with fires on the ledges, a grown people's pods on the ledges and the faces between, a starfaring people's glass facades set into the rock; `ship terrain goto cliffs <alt> uphill` faces one, and `ship people <age> [organic] [cliff]` changes who lives on the nearest world. Each town keeps to its own ground (its point's cell, so neighbours and two towns on one wall never build on each other) and its buildings to their own lots; a built people's houses on a slope stand on a plinth down to the ground at their low side. Their windows are lit after dark; the grid-builders' streets and lots are paved on the terrain by day and their streets lit at night, roads running between neighbouring settlements from edge to edge in each people's way (straight and paved for the grid-builders, S-curves of pale stone glowing at night for the grown, winding tracks for the iron age and footpaths for the stone age), and with collision of each building's own shape for the shuttle and for the crew on foot, who can walk the streets, round a spire's foot and over a dome, and stand on the roofs; `ship terrain goto city` finds the biggest one within six hundred kilometres, the nearest first. Orbit hold keeps a chosen altitude while you look around; `ship hover <m>` follows the terrain (`ship hover <m> canyon` also steers along the canyon), and `ship terrain goto river 200 along` parks the ship over the river in the deepest canyon of the nearest world, nose along it, and `ship terrain goto mesa` or `badlands` parks it over a scarp and its mesas, or over the badlands below one.

https://github.com/user-attachments/assets/36df6d62-e5e1-4171-9d36-a8f8467c0d71

https://github.com/user-attachments/assets/1dfca947-af25-40f8-b6fa-7b444f17250c

Down the inner gorge of a canyon on the Earth-like world at 250 m/s, 150 m above the floor. The walls are a stack of strata of hashed thickness and hardness: hard layers stand as cliffs, soft ones slump into scree, and each bench wanders along the canyon on its own. Side canyons cut into the walls every few kilometres from a second, denser line field held to the ones that run into the trunk rather than along it; each reaches a varying distance into the plateau and ends in an amphitheatre where its floor climbs back through the strata. The ground is dressed with four tileable texture sets (bedded cliff, talus, desert soil, scrub) baked in Blender from procedural shaders on a 4-D torus so they wrap, packed to colour + height and normal + occlusion + roughness, and chosen per pixel by slope, rock and moisture. They are laid down in 20 m hashed cells of a planet-local lattice, each with its own heading in a frame tied to the ground and projected triplanar within it, so 5 m tiles never line up into a quilt and the beds stay horizontal on the cliffs; the sets modulate the procedural colour rather than replace it. `tools/planet_materials/bake_terrain_textures.py` bakes them and `import_terrain_textures.py` imports them headless.

https://github.com/user-attachments/assets/b5fc52da-83d4-46f8-b1a1-9e7d6caee3a4

https://github.com/user-attachments/assets/9fcfa463-ebdb-42cd-8770-73718401e19d

https://github.com/user-attachments/assets/49ab1990-8066-4a10-9c2d-077e42233f7e

The ground is strewn with rock to match. Boulders, stones and pebbles are placed over each terrain chunk as it is built, from the chunk's own height grid, so every one sits on the triangles that are drawn, a fifth of its height buried and more on a slope. They come in four shapes cut by procedural breaks (fractured talus, blocks jointed off bedded cliffs, slabs a bed thick, water-worn cobbles), each a mesh with three levels of detail and convex collision, sized, tipped and turned per rock. Where they lie follows the fields the ground is painted from: fans of boulders below the cliffs among the ones the refinement raises in the height field, rockfall at the foot of a canyon wall in the colour of the bed it fell from, cobbles along the river in the gorge, ejecta round the craters of the airless moons, pebble pavements on dry flats, few on wet ground, and none under the snow, in the water or on a town's streets. Each size class has a lattice of candidates nested in the quadtree, so a rock a coarse chunk carries is carried again, in the same place, by the finer chunks that replace it on the way down; boulders show from about six hundred metres, stones from a hundred and fifty, pebbles within thirty-five. The ones big enough to matter are solid round the crew on foot: a low rock is stepped up onto, a big one walked round. `ship terrain rocks` counts them; `ship terrain rocks off` and `ship terrain rocks density <x>` switch and thin them, and `ship terrain rocks check` traces the crew's channel down through the solid ones nearest you. The rock material is built by `tools/planet_materials/ground_rock_material.py`, from the terrain's own cliff texture set laid in centimetres of rock, so a pebble and a boulder have the same grain.

On a living world the ground grows as well. Grass, bushes and trees are placed the same way as the rocks, over each terrain chunk from its own grid, on lattices nested in the quadtree so a tree is found again where it stood as the chunks refine under it: trees on chunks up to three hundred metres across (seen to about a kilometre), bushes to seventy-five, grass on the last level, where the crew walk through it. They grow where the world's own fields say: forest in stands with clearings at the kilometre scale, thickest where the ground is wet, broadleaves in the warm lowlands giving way to conifers with the cold of height and latitude, stunted toward a treeline and gone above it; grass on the moist, level ground, thinning under the canopy, browning as it dries; a line of trees along a river on a canyon floor; nothing on steep rock, under snow, in a town or on a world without air or life. The bushes stand on the very dots the terrain material paints as scrub (the same cells, hashed the same way, as wide as the dot), so the dark speckle seen from the air becomes a bush underfoot. How much grows comes from the kind of world: everything on an Earth-like or ocean world, a little scrub on a desert, nothing on the rest. The meshes are built in code, like the rocks: tufts of curved blades, bushes and broadleaf crowns of leaf cards on stems and branches, conifers in tiers of drooping needle cards, each with three levels of detail. `M_Foliage` (`tools/planet_materials/foliage_material.py`) masks the cards into leaves and needles from their UVs, lets the sun through them, tints each plant from the terrain's wet and dry colours where it stands, and sways it from the root in slow gusts with the leaves fluttering, out to three hundred metres. Tree trunks are solid round the crew like the rocks. `ship terrain goto green <alt m>` finds the wettest level lowland of the world below; `ship terrain rocks` counts rocks and plants together.

The clouds are two things that hand over to each other. Near a world the sky overhead is a ray-marched volumetric layer, placed by the world's kind (cumulus from a couple of kilometres up on an Earth-like world, a marine deck on an ocean world, Mars's wisps at ten, Venus's acid deck at fifty) and then lifted by the height of the land under it (not a deck far over the highest peaks, as a Venus's or a hazy moon's), read from the height field, so the base clears the plateaus and the shuttle's landing grounds rather than sitting on them. Where the clouds are comes from a weather map made for each world as you approach it, an equirectangular field over the sphere with the continent-scale masses drawn into east-west fronts, the hundred-kilometre cells that break a deck up, and the cloud type by region, so from orbit the layer is masses and lanes of clear air rather than one pattern tiled to the horizon, and the sky overhead can be overcast or clear by where you land. The layer is drawn out to about nine hundred kilometres up; across the next six hundred it thins as the planet's cloud shell comes in, and the shell reads the same map through the same coverage formula, lit by the sun through that atmosphere so it reddens and dies away across the terminator as the layer does, so the masses you flew under are the ones you see from orbit. Weather drifts over the ground at a jet-stream pace. Climbing out, the sky darkens with the air above you, the stars come through across the middle of the daylight range, and the sky light fades with altitude so the night side is dark from orbit.

<img width="49%" alt="An Earth-like world from three radii out" src="docs/media/still_earthlike.jpg" /> <img width="49%" alt="The Earth-like world along its terminator from two radii out" src="docs/media/still_nightside.jpg" />
<img width="49%" alt="A Venus from 80 km up: the top of the sulphuric cloud deck" src="docs/media/still_venus.jpg" /> <img width="49%" alt="A Mars from 25 km up: dunes, rock and a thin pink sky" src="docs/media/still_mars.jpg" />
<img width="49%" alt="Sunrise over the ocean world from low orbit" src="docs/media/still_ocean.jpg" /> <img width="49%" alt="A lava world glowing through its crust" src="docs/media/still_lava.jpg" />

## Moons

Every ringed giant has an icy moon the size of Europa just outside its rings and a hazy moon the size of Titan further out. The icy moons carry lineae, long double-ridged cracks in the crust stained brown along their floors; the hazy moons keep an orange photochemical haze from 60 km up that turns the sky from below, over hills of pale ice cut by dark valleys, methane seas at the poles and dunes about the equator. `ship terrain goto linea 300 giant` lands on a crack facing the giant. The icy moon has a sea under its ice that vents to space: jets of vapour and ice stand hundreds of kilometres high along four great cracks near one pole, seen from orbit and from the ground at their feet (`ship terrain goto plume 60000 across off 150000`).

Worlds with rain and warm rock have hot springs: basins of blue pools ringed with colour, steam vents, mud pots, and geysers that each play to their own time (`ship terrain goto geyser`).

https://github.com/user-attachments/assets/ca04ed83-7e29-4f07-84c4-5a8dba818034

<img width="49%" alt="The hazy moon from 60 km inside its haze: an orange sky" src="docs/media/still_hazymoon.jpg" /> <img width="49%" alt="The lineae of Caerulea I from 100 km" src="docs/media/still_lineae.jpg" />

## Nebulae

A nebula is a sphere of gas the ship can fly into: the material ray-marches it from the camera to the far side or the first thing in the way, through domain-warped noise that thins toward a ragged edge, scattering the star's light and the gas's own glow, and the transmittance left over veils whatever lies behind. One a light-second across lies beyond each ringed giant; the nav list knows them.

https://github.com/user-attachments/assets/3abcee09-5a24-4f47-a9fd-c78f1c2a2cbb

<img width="49%" alt="The Planet4 Nebula from three radii out" src="docs/media/still_nebula.jpg" /> <img width="49%" alt="A moon of the giant seen from inside the nebula's edge, its night side lit by the glow" src="docs/media/still_nebula_moon.jpg" />

## Ships and stations

A starbase orbits each planet, the deep-space stations (K-7, Regula, Epsilon IX, Vanguard) sit out on their own beyond seven AU, beside the nebulae where there are any, and every one of them has traffic: Constitution, Miranda and Excelsior class ships patrol between stations and warp when they leave. Hulls carry running lights, floodlights and rows of lit windows that show through on the dark side; stations have hub and ring windows, a strobe chase and beacons.

https://github.com/user-attachments/assets/c3715b89-3650-4fff-abd2-6414bca71515

https://github.com/user-attachments/assets/9d4fed35-9918-4979-8f7b-9d059d708661

<img width="49%" alt="Enterprise backlit by the sun, floodlights on the saucer" src="docs/media/still_enterprise.jpg" /> <img width="49%" alt="Starbase 11 on its night side, windows and docking ring lit" src="docs/media/still_station.jpg" />

## Shuttlecraft

C launches a shuttle from the fantail bay (the ship has to be out of warp and under 500 m/s), and you fly it in place of the ship: the same controls, a few kilometres a second flat out, no warp, and it answers the throttle in a few seconds whatever the speed, so a tap shows at once and a full stop from flat out takes a dozen seconds. Near a world every craft rides the world's spin, as if the air carried it: the HUD speed is speed over the ground, zero throttle hovers over one spot, and nobody has to match the half kilometre a second an Earth-size surface does to set down. Page Down sinks the shuttle at a few metres a second close to the ground; ease it on below walking pace and it sets down on the slope and turns with the planet; throttle or Page Up lifts it off again. The ship stays parked where you left it, over the same valley, and is the nav target, so the way home is the marker; within 500 m of the bay, C flies the shuttle back in and puts you on the bridge again.

![The shuttle slides out of the fantail bay](https://github.com/user-attachments/assets/3ca96bce-d4c3-4beb-946a-583ea673f5a5)

## On foot

F stands the captain up out of the chair. The senior officer on the bridge takes the conn ("I have the conn, Captain": Sorek, or the helm, science or operations officer if he is in sickbay) and holds whatever course, speed and orders were set, and the HUD names who has the ship; if she is fired on while the captain is away, the officer of the watch goes to yellow alert, raises the shields and calls the captain to the bridge. On your feet you are a crew member in the maroon jacket: Epic's mannequin moving on the Game Animation Sample's clips, idling with the odd stretch, turning in place when you look round, stepping into a walk or a run and out of it, eight ways round at either pace, jumping, falling and landing, limbs loose adrift; outside the ship the same figure wears the suit, helmet and visor, the boot soles glowing where the magnetic boots hold. The officers at the bridge stations are the same mannequins (Manny and Quinn by turns) seated by hand in the uniform. You walk the Star Trek VI bridge in the helmet view (W A S D, Shift to run, Q E turn, the mouse to look; V for the third-person view of yourself), round the outer deck past the stations, the rail round the helm pit stopping you; F at the chair sits you down again and takes the conn back. F at either turbolift door opens the lift: the bridge on deck A, the airlock's staging area on B (suit lockers, the arms cabinet, the round inner hatch: F at the hatch puts you out on top of the saucer in the suit), the officers' mess on C, the captain's quarters on D, the crew quarters on F, deck G's corridor (sickbay, the transporter room and the rec deck open off it, and you walk through their doorways: the room you are in follows your feet and the room beyond shows through the door), the torpedo bay on M, main engineering on O, the shuttle bay on Q, the cargo bay on S, and every deck of the ship's plan: decks A to U laid out at the ship's real size inside the hull she flies (`docs/interiors-design.md` §7), ring corridors round the saucer's plate decks with radial spokes between them, a lobby ring round the core of the upper decks, a corridor down the neck and a trunk corridor the length of the secondary hull, with the plans' rooms off them by the hundred (the enlisted quarters of deck F, the labs and the brig of G, the hull locks of H, the engineering rooms, the botanical garden and the pool, the antimatter bottles on U), each furnished by kind and named on the HUD as you cross its sill. The turbolift is a car now: F at a lift door brings it, you step in and choose a deck, the doors shut, the decks are called off as it climbs and runs, and the doors open on the deck you asked for; the sets' own lift doors are still a fade. Each room is a set modelled after the films, standing where the master systems display shows it, hull hidden round you: main engineering with the intermix shaft rising through its railed well and the horizontal chamber leaving it aft under a ribbed vault, the chief's console facing the core and screen walls down both sides; sickbay with its hooded ward beds, the diagnostic table under its scanner arch and the doctor's office behind glass; the landing bay with the red approach line down its pale deck, the blue strip along the walls, the control gallery over the forward bulkhead and the Galileo on her skids before the open door; the transporter room with its round pad under a lit ring before the lattice wall, the operator's console behind frosted glass. The walls, consoles and furniture are solid to you, and the parked shuttle leaves the bay with the real one. F at a room's console opens its board (the engineering board in engineering, sickbay's in sickbay), and the board keys (`,` `.` `;` `'`) work from anywhere aboard. F beside the shuttle launches her from the bay: the clamshell doors at the fantail swing open (eight gores of the hull's own door, sliding round the stern to stack beside the opening as the Enterprise-A's do in The Final Frontier), she lifts off the landing box, backs out through the throat and the door, and the doors close behind her; docking is the same the other way, the doors opening as she lines up astern. The launch and the dock are filmed: the camera leaves the shuttle for two fixed shots in the ship's frame, high in the bay's forward corner looking aft through the door and off the port quarter astern of the fantail at the door's height, cutting between them as she crosses the door's axis and widening as she passes close by, and comes back to the chase view once she is clear (V leaves the film early). From outside you watch it all, the lit bay showing through the open arch, and `bay open` / `bay close` at the console works the doors by themselves; the stern view (V round to it, or `camera stern`) orbits round the door with the mouse. When she docks again you step out of her on your feet in the bay, and the officer of the watch keeps the conn until you reach the chair. Boarding from the hull brings you in through the hatch to the staging area the same way. F on the transporter pad beams you down to the ground under the ship when she is within a world's reach and the world has a surface, the crew member appearing on the terrain in the suit; F on the ground beams you back up to the pad while the ship is within forty thousand kilometres. The transporter shimmers: blue sparkle fills the figure itself (a Niagara emitter on the body's own mesh) inside a column of rising streaks, the body dissolves part by part under it while the pad glows, and where you stand next the same shimmer forms you again; seen from outside nothing washes out, only the helmet view goes to blue-white at the cut.

![Up from the chair, the bridge from the lift, the turbolift panel, the engineering board on foot, sickbay, the shuttle bay, the transporter room, beamed down, and the shuttle out of the bay](https://github.com/user-attachments/assets/357bd9e3-e28f-4c4f-bdc2-3bd7e7f2f062)

![The transporter's shimmer: dematerialising on the pad, materialised on the surface, beaming up from the ground](https://github.com/user-attachments/assets/d6fa712a-8cf4-4963-a3cc-5160bea25c99)

Out of the airlock you are on top of the saucer in a suit with magnetic boots and a thruster pack; from a landed shuttle you step out of the port door onto the ground. On a world you walk under that world's own gravity, worked out from its size and the density of its kind: a jump takes off at the same speed everywhere, so it is half a metre on an Earth and six on a small moon, and the HUD reads the gravity and the height of the last jump. The terrain is the same height field the shuttle lands on, down to the quarter-metre cells, so slopes, ledges and canyon walls are real; anything steeper than fifty degrees stops you. On the hull the boots hold wherever they touch: the saucer top, up the bridge module, round the rim and on to its side, down a ledge, and across to a nacelle; Space pushes off, and the pack flies with the ship's thruster keys (W S fore and aft, A D sideways, Page Up and Page Down up and down, Q E roll, the mouse pitching and yawing, X killing the relative motion). Armed boots take the hull again on contact; B switches them off to float free. Near a world you fall when nothing holds you, and the pack's two and a half metres per second squared will out-climb a moon's gravity but not a planet's. Everyone rides the world's actual turn as the craft do, so a parked ship and a person on its hull or beside it stay together through the longest frame. V swaps the chase view for the helmet. F boards again from anywhere on the craft's hull or within ten metres of the hatch; the craft sits where you left it and is the nav target while you are out.

## Science

Every world, star, station, ship, belt and nebula can be scanned into a science log. Pick it as the nav target (or lock it with T), close to sensor range, which the HUD shows, and press Enter: the scan runs for a few seconds while the target stays ahead of the ship, then the readings go on screen and into the log with the points they earned. Planets report their class, size, gravity, day, orbit and zone, atmosphere, oceans, ice, rings, moons and city lights; stars their spectral class and planets; stations and ships their type and condition. Some scans turn up a discovery, dilithium, ruins, life, a protostar, worth extra. Points add up to a Starfleet Science rating, from Field Researcher to Daystrom Fellow, and scanning every star and planet of a system completes its survey for a bonus. Land the shuttle and Enter surveys the ground instead: elevation, slope, a core sample and the air, a record of its own on top of the orbital scan. The log is saved between sessions; `/` opens the catalogue.

![Scanning a planet, a held scan, the science log and a surface survey from the shuttle](https://github.com/user-attachments/assets/3ab08e46-2304-4a96-90c0-8d6876c8adcf)

## Combat

Phasers, photon torpedoes, shields with a visible bubble, hull damage, a tractor beam and a Borg cube that shoots back, its torpedoes bursting against the hull where they land (the engine's radial damage never reached a hull this long: it measured from the ship's centre, so the ships take a burst directly, at the nearest point of the hull). Lock the nearest target and fire; the HUD tracks shields and hull. On the Enterprise-A the phaser banks fire from the emitters painted on the hull, twin beams from each dual bank, and the RCS plumes leave its painted thruster ports; both come from one scan of the hull textures (`tools/rcs_ports/find_ports.py`).

https://github.com/user-attachments/assets/77b4a194-d3a0-4cb2-a4f4-148228e0b8bb

## Command

The ship is a crewed machine. Seven systems carry their own integrity and power share: shields, phasers, torpedo launchers, warp drive, impulse engines, sensors and life support. A hit that gets through the shields breaks one of them, and a broken system shows: shield emitters at half mean a half-size grid that recharges slowly, phaser banks at a quarter fire a quarter of the beam, a warp drive below eighty per cent cannot hold its top factor, dead impulse engines crawl. The senior staff are named and report to the captain: Lt. Cmdr. Rhys Dahl in engineering calls out what broke and when the damage-control team has it back, Lt. Sorek at tactical calls alerts and locks. Rather than sliders the captain gives orders. `,` opens the engineering board with every system's integrity bar and power, a button to divert power to it (that system to 150 %, the rest sharing the remainder) and one to send the damage-control team there (or leave it to the chief, who takes the worst first and patches the hull when nothing else is broken), and the bridge log of everything the crew said. `.` opens tactical: alert state, shields, phasers, tubes, the locked target and the contacts in range with bearing, kind and hull, and the orders to lock, clear and fire. 5, 6 and 7 are condition green, yellow alert and red alert: yellow turns the HUD amber and warms the bridge lighting; red turns both red, pulses the bridge lights, stiffens the shields and gets the crew bracing, so a hit breaks less. Every order has a console form too: `ship order alert red`, `ship order power shields`, `ship order repair warp`, `ship order report`.

The crew are counted too: 502 aboard, 76 of them officers, every one fit, wounded, critical or dead. A hit through the shields wounds people in proportion, a third of them critically, and a hard enough hit kills; at red alert the decks are braced and it hurts less. Sickbay has 24 beds and treats a few people a minute, stabilising the critical into the wounded and returning the wounded to duty, with the triage order choosing which comes first; the critical beyond the beds, or without supplies, slip away. Fewer fit hands means slower repairs and sloppier systems. Life support at half or better keeps the air; below that the decks slowly lose it and people go down with it, until power is diverted or the team gets it back. A heavy hit can put a senior officer in sickbay, when their junior takes the post and the reports, or lose them outright. `;` opens sickbay: the crew by condition, the air, supplies, beds, the staff and who is standing in for whom, and the medical and operations log. Stores run out: torpedoes come from a magazine of 96, repairs use spare parts, treatment uses medical supplies, and with the lockers empty the chief cannibalises and the doctor can only keep people alive. All of it is made good alongside a starbase: within fifty kilometres at all stop, Resupply on the engineering or sickbay board (or `ship order resupply`) takes about forty-five seconds, with the station's repair teams aboard, the wounded going across and replacements coming on.

Hits land somewhere in particular. The ship carries a compartment map in her own frame, laid out from the refit's deck plans and measured against the hull mesh: the bridge, computer core and quarters in the saucer, sickbay and the armoury on G deck, phaser control and the sensor bay beneath, impulse engineering at the saucer's rear, the shield generators and the torpedo bay in the neck, the deflector, environmental control, main engineering, the reactor, the cargo and shuttle bays along the secondary hull, and the two nacelles. A phaser or torpedo hit is traced into the first compartment on its line, and what lives there takes most of the harm: a hit in environmental control hurts life support, one in the nacelles the warp drive, one in the quarters mostly people. The chief names the place in his report, and only an officer whose post was hit can be the one carried to sickbay. The shields are four facings, fore, aft, port and starboard, each with its own strength and recharge; a hit drains the facing it lands on and goes through where that one is down, so coming about to present a fresh shield is a real helm decision. Reinforce one facing from the tactical board or `ship order shields fore`, and it gets half again at the other three's expense. `'` opens the master systems display, two drawings of the hull's own silhouette rasterised from its mesh. The elevation has the deck lines through it and the decks drawn over it, quarters, sickbay, engineering, the bays, each a gauge filled by its system's integrity, or by the state of its bulkheads where no system lives, green, gold and red by the level, pulsing while the team is on it. The plan is the tactical drawing: the shield facings as a ring round the hull, each arc filled by its strength and lit when struck, the nacelles port and starboard where they belong, and the fighting systems, phasers, torpedoes, shield generators and impulse. A hit flashes where it landed in either view, pale where the shield held and warm where it reached the hull. A click on any compartment gives its details and the orders to send the team or the power there; a click on a facing's arc reinforces it, and a second evens the grid again.

![The engineering board clean and under repair, the team on the warp drive, and the status report in the bridge log](https://github.com/user-attachments/assets/39a22321-0c0b-4f47-a523-e08d594336e1)

![Tactical at condition green and at red alert; the bridge lit for red and for yellow alert](https://github.com/user-attachments/assets/1bf5ede7-269c-41d7-8b36-f9a30604fddc)

![Sickbay after a battering, the air failing with life support at 18 %, engineering alongside Starbase 11 resupplying, and sickbay afterwards](https://github.com/user-attachments/assets/7817e2ad-81d4-425d-937a-5730cc1d83a0)

![The master systems display in elevation and in plan: hits flashing where they landed, the starboard nacelle selected, the aft shield reinforced](https://github.com/user-attachments/assets/e3ecf24d-f14a-452c-a71c-606465985377)

## The crew

Everyone aboard is a person: five hundred records with a name, species and home, a rank, department, posting and
watch, skills that grow with use, facets of character, traits, needs, mood and stress, desires and fears, bonds
with others, family and friends elsewhere (on worlds, aboard other ships, at stations: letters come from them,
a ship in range is a channel home, a station alongside an evening ashore), a personal log and a service record. A ship's clock runs (an hour a minute by default), three watches
rotate through postings, quarters, mess and rec deck, and every hour each person lives a little: needs drift,
experience accrues, memories fade, moments happen (friendships, quarrels, letters, breakthroughs, a scare at red
alert, a birthday in the mess). Hits wound and kill people by name from the compartment struck, friends grieve,
heads of department who fall are succeeded by their seconds, and a starbase offers recruits for the vacancies.
Each person reads what happens through who they are: an enemy destroyed or spared, a first contact, a rescue,
civilians lost, a promise kept or broken, the captain's fairness, all land as their own memories and move their
trust in the captain and their dispositions toward peoples and powers; grudges slow friendships and start
incidents the captain is asked to answer, and count against a parley with that people. The crew panel (`=`) lists the roster by department with a personnel file for each, and the captain's hand is the
sidebar: commend, reprimand, promote, leave, a word. `ship crew ...` does the same from the console, with
`check <skill> <difficulty>` for the mission checks. The design is in `docs/crew-design.md`.

## Missions

Missions come three ways. Starfleet's orders arrive over subspace as messages in the inbox every several ship's
hours (surveys, parleys, outbreaks, patrols, supply runs, each with an admiral's name and a deadline in stardates);
a starbase posts its own board when the ship comes alongside (and both ask for charts of new space; see
Exploration); and space brings the rest unasked while under way: a
distress call, a derelict across the course, an Orion freighter with her transponder dark, a reading the sensors
cannot place, now and then a ship of no known design, the ones with a hull spawning one off the bow; and, rarely, a
puzzle that is spent in hours and has several ways out, each with its price: a day that comes round again, a leviathan
that wants one thing of the ship, a world under glass where a century goes by to the ship's hour, one of her own
boats back from an hour in which she was lost, a court that hears her on her own log. Each mission
points at a real place in the galaxy and runs through one to three situations with two or three options; an option
is a check on the crew (the captain's named party or the department's head, second and best hands), read through
their skills, mood and biases toward the people concerned, and either way the crew live the outcome as their own
experience, a failed risky option may wound or kill someone of the party by name, science points pay into the
science log, and Starfleet's regard rises or falls. `-` opens the board (the open missions, the inbox, the log, the
selected mission's options as buttons, Set Course to its target); the HUD shows the mission to steer by; `ship
mission ...` does it all from the console. The design is in `docs/missions-design.md`.

## The fleet

The other Starfleet ships are crewed ships with lives of their own. Each USS gets a record the first time it is
seen: a captain and senior staff from the same name pools as our crew, a home station, morale, condition and a
regard for us; on the ship's clock she takes missions of her own (a survey, a supply run, talks, a patrol, a
distress call) at the worlds and stations of her system, warping there and patrolling about the place, or out of
sight to another star for the long runs. At work she can run into trouble, an engineering failure, a medical
crisis, hostiles, a party pinned down, and sends a request for support over subspace that lands on our board with
a day to answer; when we are in range of a ship at work the board offers a way to lend a hand. Our crew's family
and friends aboard these ships are named people in their records; news of the ship reaches them, a loss aboard
her is a bereavement by name. People transfer either way, one of ours to her with her thanks, one of hers to us
when there is family aboard or her captain thinks well of us. Show: Fleet in the missions panel lists the ships
and their files; `ship fleet ...` does the rest. The design is in `docs/fleet-design.md`.

## Exploration

Beyond the three charted neighbours the sky holds a dozen uncharted stars within thirty light-years, the same in
every game, each a point with a catalogue number (`UFC 2461`) in the nav list and the star chart's sector view
until the ship goes there. Within a light-year its worlds are generated from its seed, with nothing of Starfleet
in them; arriving charts it, mission or not: the science officer reports the star and its worlds, the chart earns
regard and science, and the captain can name it (`ship chart name <name>`). Starfleet's most common order while
unknown stars remain is a chart, carried by the real survey (the star and every world scanned) or a shuttle down,
and filed under the captain's name for the system or the catalogue's own. What the sector holds there comes as
events: a first contact with a people nobody has met, a vessel of no known design off the bow and three situations
from the approach through the exchange to terms, the people named, recorded as friendly, wary or hostile for the
next ship to meet them, and the crew's biases toward them beginning from nothing; a pre-warp civilisation on a lit
world under the Prime Directive, observed, visited in disguise, or contacted at the risk of a breach; and an
ancient beacon whose decoded coordinates point at the next unknown star, one chain into the dark. The HUD's CHART
line reads the system's state and the survey's progress; `ship chart` lists the sector and the peoples met. The
design is in `docs/exploration-design.md`.

## The frontier

What the Federation does with charted space, and what the ship does when a world is in danger. Starfleet's orders
(and a starbase's board, and the captain's own proposal, `ship frontier propose <kind> [<system>]`) found
**outposts** (a small station off a solid world, loaded at a starbase and raised in the system), **colonies**
(eight hundred settlers carried from a starbase to a habitable world that is nobody's, lit from their first night
and growing every ship's day) and **starbases** (a Spacedock with its own patrol ships, three days of works from
the keel to the commissioning, where Starfleet's regard for the ship is high); each order is carried in stages
with a place of its own (the starbase to load at, then the system), the settlements are saved and replayed, and
the chart's CHART line shows them. And **impact**: an asteroid or comet on a course for an inhabited world (a
colony, a pre-warp world, a lit world of the home system), a real rock in the nav list moving under the game clock,
with a day or two to its landing; tracked and the world warned, then diverted at the rock by the crew's checks, or
by the ship herself: the tractor beam held on it pushes it off its course the longer it holds, phasers and
torpedoes break it. A rock that lands dims the world, empties a colony and costs Starfleet's regard. `ship
frontier` and `ship impact` on the console; the design is in `docs/frontier-design.md`.

## Tests

The crew roster, the missions, the fleet, the exploration catalogue, the frontier and the rocks and plants on the ground have headless automation tests (`unreal/Source/Slonk/Tests`, run with
`tools/run_tests.sh`, no window or GPU, about half a minute) that build the three systems off the disk and drive
them through their public API; the rounds are smoke-tested in play with scripts over the editor's MCP plugin. How
and what is in `docs/testing.md`.

## Packaging

Packaged builds for Windows are on the [releases page](https://github.com/Well-known-Game-Studio/enterprise-flight/releases): unpack one and run `Slonk.exe`.

`tools/package/package_windows.sh 0.1.0` cooks, builds and zips the game for Windows into `unreal/Saved/Package`, with the licence and the credits beside it, and refuses if a save, a log or a name got into it. It is a Development build, because only those have the console. Everything in `unreal/Content` is cooked: nearly all of it is loaded by its path, from code, where the cooker cannot see it. Engine content loaded that way is listed by folder in `unreal/Config/DefaultGame.ini`.

A packaged game is not quite the editor's: its actors come out of the level in another order, objects are named by counting down, and the engine mends less for itself. So nothing may be rolled from an object's name or from the order actors are met in, and a mesh made in code has to be whole (`ProcMeshBuild.h`). To find such a difference, run the same `-SlonkScript` in both and compare the logs line by line.

## The bridge and the rooms

The Star Trek VI bridge is built from code in Blender (`blender/bridge-st6`) and imported as one mesh with its Okudagram screens bound to live readouts. From the captain's chair the viewscreen shows the real view ahead; the crew figures are placeholders for now. Main engineering, sickbay, the shuttle bay, the transporter room, the airlock's staging area, deck G's corridor, the rec deck, the officers' mess, the captain's quarters, the crew quarters, the torpedo bay and the cargo bay are built the same way (`blender/rooms/build_rooms.py`, one mesh per room plus the parked Type-4 shuttle), laid out after the sets of the first six films and walked on their own triangles; their slots bind to the Okudagram screens, the lit strips and panels, the glowing core and pad, and a glass material. Rooms off a corridor have open doorways and are shown together with it, so the room beyond shows through the door and its walls are solid from both sides. The rest of the ship's plan (`unreal/Source/Slonk/ShipPlan.cpp`) is generated at her real size from the Strategic Design deck plans inside the hull mesh's measured skin (`tools/plan/measure_hull.py`): the corridor kit is the deck G set's section built from instanced boxes zone by zone as you come near, and the generated rooms are furnished from a dozen kits by kind (`docs/interiors-design.md`).

![Main engineering from the lift and from the well, the sickbay ward, the landing bay from the lift, the transporter room and its pad](https://github.com/user-attachments/assets/61fdb61c-d8b7-4784-ac0b-04d0603995d4)

https://github.com/user-attachments/assets/28b77f79-c31d-487a-ac32-dce1ff09c396

The plan's skeleton beside the ship, every bay, room and lift shaft drawn as lines with the saucer's measured section (`ship plan draw`), then drawn through the hull. The hull mesh's saucer plate is 5 m thick, one deck's worth, where the published plans draw three, so only deck F runs out to the rim; G and H keep to the lower dome.

https://github.com/user-attachments/assets/324cc4f9-d1d0-43f8-a0d6-229c8f22a928

https://github.com/user-attachments/assets/390b75a6-5065-4572-a760-b9a782c1b2c9

Walking it: the turbolift from the bridge down to deck F and out along the core corridor into the arc; the outer ring round its curve; a corridor lift door called, the ride to deck O and the trunk aft; deck O's bypass junction; stepping back into the car's doorway as the doors shut, then the ride to G.

https://github.com/user-attachments/assets/d9b1eea4-6bd3-45a7-8fea-17435e94ad92

https://github.com/user-attachments/assets/d15b2e8b-3ce0-4983-8ca6-124efe9f1e8d

https://github.com/user-attachments/assets/54c2cae3-3afb-49d2-81d5-3d539d1159cc

https://github.com/user-attachments/assets/1e400784-28ef-4c2f-aa62-a075fca010fe

https://github.com/user-attachments/assets/56729b38-52b7-4a1f-b5b3-bfd0ff541275

## LCARS panels

Escape opens the main computer: an Okudagram panel built with the engine's CommonUI plugin, elbows, pills and all, with the ship's status and the way to the other panels. M opens stellar cartography, a full-screen star chart of the system: drag to pan, wheel to zoom about the cursor, right-drag to tilt and turn; click a body or one of the other systems listed at the top right to select it, double-click or Set Course to make it the nav target, Autopilot to go there. The nav filter (I, or the drop-down at the chart's top right) hides kinds from the map and from the click alike, so a world is easy to pick out from under a nebula. The chart has three scopes, on tabs above the map or the 1, 2 and 3 keys: Sector shows the neighbouring suns about the current star with their distances, in their own colours and with stems to the plane; System is the planets, belt and traffic about the star; Local centres one world, the selected planet (or a selected moon's primary, or the one nearest the ship), drawn at true size with its moons on their orbits and whatever else lies within four hundred radii. The grid rings are labelled in km, AU or light-years to suit. The chart marks catalogued bodies with a tick and shows a scanned body's readings when you hover it. `/` opens the science log as a window with every record and its discoveries, H the controls list. Panels take the mouse and pause the ship's controls while they are up; Escape or the gamepad's B closes the one on top. The missions, the crew and the science log are each a list and what is chosen from it: the list draws in to a strip when something is opened, and the text has the room. Any list may be longer than its place; it scrolls, and the column of buttons says how many are out of sight. Settings, from the main computer, picks the typeface (Antonio for headings and figures with Roboto to read, or either throughout), how much the panels move (full, quick or not at all) and the HUD overlays; the first two are kept between sessions. In flight the figures stand in blocks at the left of the view, in the alert's colour at yellow and red alert, and what the bridge says goes up from the bottom left. The design is in [docs/ui-design.md](docs/ui-design.md).

![A mission with a choice made and who goes, a crew file, stellar cartography, and the flight display off a lava world](docs/media/ui_panels.jpg)

## Controls

Mouse or the left stick steers; H opens the controls panel with the full key list.

| | |
|---|---|
| W / S, mouse wheel | throttle; 1 to 4 set quarter to full impulse, X all stop, Z reverse |
| J, [ and ] | warp on/off, warp factor down/up (past 9.9 is transwarp) |
| 8, 9 | the clock slower, faster (×1 to ×3600; held at ×1 in a fight, near a body, in a warp transition) |
| L, K | next nav target, clear it |
| I | nav filter: all, stars, worlds, moons, stations, ships, nebulae and belts (applies to the markers, the map and L; in the chart it is also a drop-down at the top right) |
| P | autopilot to the nav target: a warp leg when it is far, an impulse approach when it is near; P again disengages |
| O | orbit hold round the nav target or the nearest body |
| C | shuttlecraft: launch from the bay; aboard it, dock when within 500 m of the bay |
| F | in the chair: stand up (an officer takes the conn); on foot: use what you stand at (the chair, a turbolift door, a room's console, the shuttle, the transporter pad), board from the hull or the hatch, or beam up; in the shuttle: out of the door (W A S D walk, Shift run, Space jump or push off, B boots, Page Up / Down and X the pack) |
| Enter | scan the locked target, else the nav target; aboard a landed shuttle, survey the ground |
| Escape | main computer: status, star chart, science log, controls, quit |
| M | stellar cartography: the full star chart, course setting and autopilot (1, 2, 3 pick Sector, System or Local) |
| / | science log: every scan on record, points, rating and the system survey |
| , . ; ' | engineering board (power, repairs, stores), tactical board (alert, weapons, facings, contacts), sickbay (crew, air, supplies, triage), master systems display (the cutaway) |
| = - | the crew panel (the roster, a personnel file, the captain's hand); the mission board (offers, the inbox, the log, the options) |
| 5 6 7 | condition green, yellow alert, red alert |
| H | controls panel |
| T, Y | lock / clear a weapons target; left mouse phasers, Space or G torpedo, B tractor beam |
| V, R, right mouse | cycle camera (chase, bridge, cinematic, front, port, starboard, top, bottom), reset, free look |
| N, Tab, U | nav markers, the figures of the flight display, classic / relativistic warp view |
| Page Up / Down, arrows | vertical and RCS thrusters; in a panel, read on, and go from button to button (Enter presses, Tab changes the view; [docs/ui-design.md](docs/ui-design.md)) |

The nav target is the pulsing ring with four ticks (white to blue), the weapons lock the orange corner box.

Everything else is a console command: press the backtick key (`` ` ``) to open the console and type `ship` followed by the command. `ship help` lists them; the ones used in this README are `ship nav target <name>`, `ship nav filter <kind>`, `ship autopilot warp|impulse|off`, `ship warpvis classic|real`, `ship camera <view>`, `ship systems`, `ship hover <m> [canyon]`, `ship terrain goto <feature> <altitude m>`, `ship cscale <0..1>` and `ship shipwarp` (sends the nearest patrol ship to warp).

## Credits

The Enterprise hull flown in the space test is the one paid asset in the project: "U.S.S. Enterprise NCC-1701-A" (https://skfb.ly/6RsXJ) by Major Stress is licensed under Creative Commons Attribution (http://creativecommons.org/licenses/by/4.0/). Everything else is generated by the project's own scripts and code.

The Star Trek VI bridge set in `blender/bridge-st6` was modelled from scratch using Donny Versiga's renders of the 2293 Enterprise-A bridge as reference, view for view (https://www.artstation.com/artwork/YeNkG3). None of his files are used; his work set the layout, proportions and look that the set is measured against. Thank you, Donny.

The LCARS panels' condensed typeface is Antonio by Vernon Adams and the Antonio Project Authors, under the SIL Open Font License 1.1 (`unreal/Content/UI/Fonts/OFL.txt`).
