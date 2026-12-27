# Why our land doesn't look real, and what would fix it

A review of the land as the game draws it, 2026-12-22, on `main` at 2b5171f (after #176). No game code was changed for it.

## The short answer

The land is noise with rivers laid on it. Water never shaped the ground between the rivers, so its valleys don't lead anywhere, and the eye notices at once. The river work of the last few weeks made the rivers right, but it could not fix this.

The fix is to let water shape all the land, not only the great rivers' beds. A prototype on squares of our own worlds shows it works. It is a rebuild of the ranges and hills on every watery world, in stages.

![the game today: smooth domes of mountains, a plain of even dimples, lakes with comb-tooth shores](terrain-realism/game_today.jpg)

## What is wrong, worst first

**1. Valleys that don't drain.** Seven squares of 64 km from the lab's world 0, sampled every 100 m, were filled with water and drained. This is how much of the valleys' length (streams draining 1 km² and more) lies in closed hollows, 3 m and more under the lip the water would have to climb to:

| Square | Valleys' length in hollows | Land in hollows |
|---|---|---|
| mountains A | 37% | 13% |
| mountains B | 64% | 24% |
| mountains C | 55% | 20% |
| hills A | 37% | 13% |
| hills B | 33% | 11% |
| plain | 11% | 4% |
| plateau | 62% | 10% |

A river's bed also gets gentler as the river grows: its fall goes as the area it drains to a power of roughly -0.35 to -0.6. Ours goes as -0.03 to -0.25.

**2. Almost no rivers between the great ones.** Three of the four mountain and hill squares checked (mountains A, hills A and hills B) hold a river or floodplain over 0.08% of their land or less. The model draws only its larger rivers.

**3. Mountains with no crests.** The ranges are ridged noise with grooves raked down their sides (`ErodedRidged`, then `GullyFilter`). They come out as rounded domes with parallel or star-shaped grooves. In a published study of how real terrain looks to people (Rajasekaran and others, 2022), ridged noise scored lowest of everything tested, 0.02 on a scale to 1. Real terrain scored 0.61 to 0.78.

**4. Plains like an egg-box.** The small valleys are one size and one depth everywhere, so a plain is the same dimple to the horizon.

**5. Colour that ignores the land.** Ground colour comes from wetness, steepness and kilometre-wide random patches (`terrain_material.py`, "Patches of darker, wetter ground"). Nothing ties it to valley floors, crests, height or which way a slope faces. From the air it reads as camouflage.

**6. Lakes with comb-tooth shores.** The grooves of fault 3 stand up through the lakes' levels as rows of teeth.

**7. No rock up close.** Steep ground is smooth. There are no cliffs, ledges or scree outside the canyons.

## The prototype

`tools/land_bench` works a square out as the water would leave it: every place drains downhill to a river, the sea or the edge; slopes ease as streams grow; no hillside stands steeper than about 35 to 39 degrees; and the height matches the land we have now over a few kilometres. It has its own simple renderer, so its pictures have no textures, plants or weather.

![from above: today, the prototype, and the prototype on a shared skeleton](terrain-realism/maps.jpg)

![from low over the land: today on the left, the prototype on the right](terrain-realism/views.jpg)

Valleys in hollows fall to between 0.1% and 4.5% of their length. That comparison flatters the prototype, because it is built with the same draining routine that measures it. Today's figures above stand on their own.

## The main risk: tiles that disagree

The game makes land in tiles, each worked out alone. Two overlapping windows were compared 12 km inside each one's edge (mountains and hills; relief there 700 m to 4.8 km):

| How the tiles are made | Apart, middle place | Apart, 90th of 100 |
|---|---|---|
| each finds its own valleys | 25 to 173 m | 88 to 430 m |
| main valleys laid first, heights matched over 1.5 km | 0.3 to 10 m | 8 to 48 m |
| main valleys laid first, heights wanted over 5 km | 15 to 34 m | 87 to 268 m |

(The first row has no figure for mountains A.)

(Superseded: see the next section.) The middle row blends well but looks worse: matching that closely brings the old noise's round bowls back. The last row looks right but does not agree well enough yet. Having both at once is the first thing to solve. The likely way is to take the wanted heights from the world's model, not from the noise.

## How the seams were solved (same day)

Tiles solved whole never agreed, whatever their margin: what differed at a tile's edge spread through it and grew with every pass. So the game does not solve tiles. It solves each main valley's ground on its own, from the valley's floor to its divides and 1.4 km past them, reading nothing of its neighbours. The land is the lowest of those surfaces, so two valleys' sides meet in a ridge where they cross. A valley then comes out the same whichever tile asks for it. Two windows of the same land agree to 0.00 cm (`Slonk.Land.Shape`).

- `LandValleys.h`: a valley through every cell of the land model, graded as rivers grade their beds.
- `LandShape.h`: each valley's ground.
- `LandDetail.h`: the tiles, on cells of 100 m, 400 m and 1.6 km, the coarser ones for land seen from far off.
- `slonk.Land.Shaped 0` puts the old land back, for comparing.

Tried and dropped: one shared height along each divide (it left valleys standing on dams), and letting neighbours settle together (it left sunken plates).

Found on the way, each now checked by `Slonk.Land.Shape`:

- **Craters.** The new land was switched off inside craters, so on a cratered ice world the old land showed through in rings, up to 760 m off. Craters are now struck into the new land.
- **Swinging valleys.** Led through a low point in every cell, each valley swung from side to side once a cell. They now follow the smoothed way their water runs.
- **Lake shores.** Hillsides came down to lakes in a step (20 of 105 edges were steeper than 45 degrees and than before; now none).
- **Near and far.** On coarse cells a valley's floor was a whole cell wide, so far land lay up to 200 m low and would have risen on the way down. The three grids now agree to within 18 m on the mean over 96 km. Single hills still differ, by some 70 to 200 m at the middle place in ranges.

- **Towns.** Their sites were judged on the old land and built on the new: 8 of 36 in hills stood on ground too steep for them. They are now judged on the land they are built on.
- **Valley mouths.** Where a valley's point fell in a lake or the sea, the valley came out on the shore up to 440 m over the water, as a cliff or a dam (89 of 3,220 looked at; now 2 of 3,122). A valley now ends at the water it meets, at its level.
- **Chunks side by side.** Each read the land smoothed by its own cell size, which differs across a cube face, so neighbours stood up to 26 m apart on the widest chunks (11 m on the old land). They now read it by their level's.

How it measures in the game's own test (`Slonk.Land.Shape`, six places on a small Earth): in hills and ranges 4 to 12% of the streams' length runs through hollows, against 21 to 50% before. The flat place is worse, 7% against 2%.

Still so:

- Where chunks of two sizes meet and read different grids (from some 60 km off, and again from some 250 km), the land steps between them, by 70 to 200 m at the middle place in ranges. The step is filled, so it shows as a wall and not a hole.
- There is one main valley for each cell of the model, so valleys in a wide range are rather evenly spaced.
- Worlds without a land model's water (deserts such as seed 3, airless moons) keep the old land.

## Lakes with drowned valleys (stage 4, 2026-12-23)

The land model knows a lake as a level and a smooth outline, so every lake was an oval with hills ending round it. A real lake drowns the lower ends of its valleys, and the ribs between them stand out as headlands. So the land is now shaped on under a lake, some 2 km in from its shore (`LandShape.h`, `LakeBand`), and the water stands wherever that lies under its level. It never stands past the old outline, so no lake can run out into the next valley: headlands grow into the lake, and coves reach back to where its edge was.

![lakes before and after, and rivers from orbit](../media/lakes_before_after.jpg)

What it took, each found by drawing the lakes as maps:

- **Shores that lengthened but looked wrong.** The first try passed its check (shores twice as long, nothing leaking) and was a shelf of land all round each lake with a frilled edge. Streams climbed over the bed as fast as they do on land, so all of it rose out of the water. The greater streams now lie on the bed.
- **A trough along every shore.** Low ground beside a lake counted as held by its water, as a floodplain is, so the hills came down to it on both sides. Only a river's floodplain counts now.
- **Combs.** With the bed the same all round, every headland ran out as far as the next. How far in the bed is shaped wanders by a slow noise, from half to twice as far.

Our review then built the land outside the engine and found what the check on big lakes could not see, all fixed and now in `Slonk.Land.Lakes`:

- **Salt pans** were shaped into hills, for a pan has a lake's outline and no water. They keep their crust again (554 of 557 km² on 12 pans).
- **Rivers cut off.** A headland could close round a river's mouth, or a lake's outlet: 17 of 75 on a full-size Earth. A drowned valley now runs on from each cell under a lake to the next, down to the lake's way out (0 of 48 newly cut off).
- **Small lakes** lost up to two thirds of their water. The bed falls faster now, and the shaping goes in by a lake's width: lakes of every size keep 81 to 87% of theirs on the mean, and none under three quarters.
- **Land shut in.** With the drowned valleys wider and the beds deeper, some ground by the lakes had no way out to the water left to it, and stood as ridges and slabs up to 725 m too high. Any of a lake's floors is a way out now, for whichever ground comes to it (9 cells of 3 million, from 15,000).

The lakes cost little on arrival: seven jumps take 27.5 s, against 27.0 before.

Plains needed nothing more: shaped by their own valleys since stage 2, they no longer read as an egg-box.

From orbit, small rivers were rows of dots, and lakes and coasts had pale rims. The mesh's points lie kilometres apart there, and what is narrower than that (a river, its floodplain, its reeds) showed only at the points that fell on it. Each is now drawn by its share of the ground.

## The ranges' colours (stage 5, 2026-12-23)

Every range was one pale beige from foot to crest, like dunes, with a paler stripe every 220 m that drew each smooth hill's contour lines on it. In the ground's material (`terrain_material.py`), with the boulders and the tufts on slopes coloured to match:

- **Faces and debris.** From about 18 degrees of slope the rock shows its face, wholly by 30. Under that the ground is what has come down off it, paler and browner. Both are as dark as rock is, a quarter to a third of the light sent back; a world whose rock is that dark already, or is ice, keeps its own.
- **Beds** of 150 to 500 m, each of its own tone, dipping and waving over kilometres, on the faces alone.
- **Turf** on the gentler of that ground where it rains enough and anything grows, short and brown; none on the ribs and crests, which are bare: the mesh says how the ground lies (UV3.x). The grass is duller on any slope.
- **Thin snow** lies in patches of a kilometre and more with broken edges, as much of the ground on the mean. Laid as an even film, it left the high ranges the colour of sand.

![the ranges before and after, from 300 m to 60 km](../media/range_colours_before_after.jpg)

## Rock up close (stage 6, 2026-12-24)

The land shaped by its water stands nowhere steeper than 40 degrees, and bare rock used to begin just above that. So the new mountains had no rock faces at all, and from a few hundred metres they were smooth domes.

Steep rock now stands in beds of three sizes (`FLedgeTune`): crags some 45 m thick on the steepest ribs, ledges of 15 m, and steps of 2.6 m on what stands out of those. The beds tilt and wave, some are hard and some soft, and each comes and goes along its length. Boulders lie along the foot of the cliffs. Canyons, badlands and ground that is sheer already keep what they had. Ocean, ice, lava and Venus-like worlds have about a third as much of them as an Earth, and a moon has none, for its rock was never laid in beds. `slonk.Terrain.Ledges 0`, set before arriving, leaves them all out (the boulders stay as they are now).

![steep ground before and after, from 160 m to 900 m](../media/rock_close_before_after.jpg)

Measured on the ground itself, by heights a metre apart, 10% of the steep hillsides on an Earth-like world now stand over 45 degrees (3% without), and 5% over 60 (none without). The ground keeps its height to 4 cm on the mean on the test's world. On eight others it rises by 0.9 to 1.6 m: the one number that sets it (`FLedgeTune::Stands`) was fitted to the test's world alone, and is left so, for nobody can see it. The ground at a new place takes about as long to come as it did (seven jumps in 27.8 s, against 27.5), and so do its cities (2.5 to 8.5 s at five places, against 2.6 to 7.5).

What it took:

- **A toothed wall along the hillside.** Each bed was moved by a mean of its own, so where two met the ground jumped, by up to 17 m. It looked like a gap between two pieces of the mesh, and the first fix was for that and did nothing. A new command, `terrain seams`, measures how far apart neighbouring pieces stand, and showed it was no gap. Part of what had looked like good sharp crags was this fault.
- **Ground that moved as a piece split.** A coarse mesh needs a wider cliff. Widened from its top down, the cliff slid by metres from one level to the next; it now widens about its middle. The finest levels agree to a few centimetres, and each coarser one moves by less than half a cell at 95 places in 100.
- **Boulders cut in half**, an older fault: the edge of a boulder field went straight through some of them. They grow out of the ground there now. A few at a cliff's foot still have a sheer side (6 in 155 km of lines over steep rock).

Our review then found what the first tests could not see, all fixed:

- **Dry ground under a lake's level.** The ledges reach tens of metres down, and beside a lake with steep shores they left dry hollows up to 32 m under its water (626 of 120,000 places by the shores). They now go down by no more than half the ground's height over the water beside it (none, within 400 m of the shore).
- **Holes between pieces of the mesh.** A coarse piece cuts across a cliff that the fine one beside it follows, and the skirt that hides the gap was too short at 38 edges of 360. It hangs further now where there are cliffs: 30 m (none of 1,120 edges).
- **Walls inside walls.** The small beds lay on the crags' own cliffs, and their cliffs there were eight times as steep again. They follow the hillside now.
- **A test that could not fail.** The first check of the cliffs read a number the ledges write themselves. It now measures the ground, and was seen to fail with the fixes taken out.

Two more reviewers, working apart, found more before it was merged. Fixed too:

- **Straight walls where two of the cube's faces meet.** A chunk's rows and columns are evenly spaced on the cube, not on the ground: by a face's edges its cells are up to 1.41 times longer one way than the other, and up to 30 degrees off square. The slope was read as if they were square. That was an old fault worth a metre or two between two chunks on either side of such an edge. With ledges, which the slope turns on and off, it was a dead straight wall of up to 28 m. The slope now goes by the ground's own distances. On land shaped by its water the step is 9 cm at the most at 170 such edges. On land that is not, such as a dry world's, it is some centimetres at most of them, over 3 m at 2 of 400, and 5.3 m at the most. And two chunks of one level now show detail equally fine, so within a face they meet exactly.
- **The ground other code reads was not the ground drawn**, from the same cause: at the finest cells up to 6 m apart on steep rock, now 37 cm at the most of 17,000 points. (Of a larger sample on more worlds 99 in 100 are within 50 cm, and a rare one is up to 4 m off.) Buildings, animals and the ship's clearance go by it.
- **Dry ground under a river in a gorge.** The ledges were held off a river only as far out as twice its floodplain, which in a gorge is tens of metres. Past that the foot of the wall lay up to 18 m under the river, in 5 of 120 squares by steep rock. Each river now has its say some hundreds of metres further (none, within the 240 m looked at).
- **Buildings with a corner in the air.** They were placed by the slope at their middle. On rock they now read the ground under their corners and sides, go down to the lowest of it, and are not built across a cliff or half buried by one (217 of 40,000 on steep rock hung by a metre or more; now none). Read in full under every building on rock, that made a city by the ranges take twelve times as long to lay out, and at one place it stood there only 50 s after the ship came. Four quick heights at the corners now show where the ground is too gentle for ledges, and only the rest is read, at a quarter of the work; and a country's towns are laid out side by side.

`Slonk.Terrain.Ledges`, `Slonk.Land.Lakes`, `Slonk.Land.LedgesByWater` and `Slonk.Cities.OnLedges` hold all of this but the time the cities take, and each was seen to fail with its fix taken out.

The review also found an older fault, fixed since: a straight wall of 30 to 60 m with a hole in it, where two of the cube's faces meet beside a lake. A lake holds back what is cut into the land near it, by how near its shore is, and each face counted that in steps of its own grid. The two grids meet at up to 60 degrees, so each side held another share. It goes by the ground's own distances now. On two Earth-like worlds 489 of 205,000 places along the edges stepped by over a metre on the land seen from afar, by up to 159 m; none does now. `Slonk.Land.FaceEdges` holds it, on two smaller worlds. A lake's hold also reaches a little further than it did, by about a twelfth on the mean, for a grid's step is shorter than its widest nearly everywhere. And two smaller kinds of gully, in a river valley's walls and in the hills, are held by it now as the ranges' are. The gullies cut dry ground to more than 5 m under a lake's level at 481 of 1.8 million places looked at by the shores, and at none now. That is the land seen from afar, or where it has no fine tiles, or on a small world, whose fine tiles are of another kind.

![the wall beside a lake, before and now](../media/lake_wall_before_after.jpg)

That fault had cousins, and they are gone too. The ground shaped by its water is worked out from cell to cell as if every step were as long as at a face's middle; by its edges a step is 0.67 to 1.15 of that. So the ranges stood too steep there: 3 to 4% of their hillsides over 45 degrees by a corner, for 0.1% at a face's middle, and now 0.2 to 0.3%. Every range changed a little by it, not those by the edges alone, for a ridge lies where its valleys leave it: on one world the ground in the ranges moved by 12 m on the median in the middle of a face and by 69 m near its edges, and near the edges about one town in fourteen went and as many came, for people settle by how the ground slopes. Where three faces meet, a lake's shore or a drained lake's bed read otherwise from each. And a ledge could lie 20 m under a lake some way in from its shore, for the ledges were held off it only some tens of metres out; they are held as far as the gullies now. One piece of code says how long a step is anywhere on a face (`SlonkTerrain::FFaceStep`), and `Slonk.Land.FaceStep` holds it. (On a small world, under some 1,170 km in radius, each square tile of valleys took one length for all its steps at first, so by the cube's corners two tiles disagreed on some 6% of the ground they share, blended over 2 km. Each place goes by its own now, and they disagree on 0.06%.) Three things stay as they are. The model's own cells are smaller by the edges, so its valleys lie closer there and its hillsides are a tenth to a fifth steeper on the mean. The land's smoothings and its creep still go by cells, and so does how much land each is taken to drain, which makes no edge one could see. And the wear that finds the rivers' ways counts in steps: to change that would make every saved world's rivers again, for nothing one could see.

![mountains by a corner of the cube, before and now](../media/face_corner_before_after.jpg)

Not done: fans of scree that spread out below a gully (the heaps follow the cliffs, and nothing gathers them into cones); and from half a kilometre to two, a cliff's lip has a tooth for each of the mesh's cells, plainest where snow meets rock.

## Ground no rain has worn (stage 7, 2026-12-25)

Moons, Mars, Venus and lava worlds had an Earth's mountains: the same ridges, spurs and gullies, only without rivers in them. Those are shapes that running water cuts, and nothing ran there. One number shows it. Take a hillside, and compare how rough it is across the way it falls with how rough it is down it. Rain cuts furrows down a slope, so ground it has worn is rougher across. The highlands of both kinds of moon, of a Mars and of a Venus were 2.6 to 4.7 times rougher across, at the sizes gullies come in. Now they are 0.76 to 1.01 times, at every size from 5 m to 1.3 km.

![four worlds, before and now](../media/wear_before_after.jpg)

What each has instead (`FPlanetTerrainParams::bRained` and the numbers under it, set in `APlanetBody::MakeTerrainParams`):

| World | Its highlands | What has struck it | What lava has made |
|---|---|---|---|
| Rocky moon | blunt massifs, crests rounded off | craters of every size, from half the moon's radius down to 2 m | nothing but its dark plains, which are younger and have few great craters |
| Icy moon | the same, lower | fewer, and less than half as deep: ice creeps back | nothing |
| Lava moon | the same | none left: buried as fast as they come | shields, cones and flows all over |
| Mars | the same; its dry canyons and mesas as they were | many, none under 30 m, which its thin air burns up | some |
| Venus | the same, and no canyons: no river cut any | very few, none under 3 km: its air stops the rest | much |
| Lava world | the same as on Venus | few | all over |

- **Craters** come as they are counted on old ground: half as wide, four times as many. A small one is a bowl a fifth as deep as it is wide. Past a width set by the world's gravity (15 km on our Moon) the walls slump into terraces, the floor is flat and a peak stands in the middle; the greatest have a ring of peaks. Old ones are shallow with round rims, and a few young ones are bright.
- **Volcanoes:** shields a hundred kilometres and more across and a few degrees steep, with a sunk crater at the top, 22 km tall at the most on a Mars and less on a greater world (some 12 to 19 km on a Venus and a lava world), and smaller, steeper cones in fields. The plains between are flows, lapped one over another, each with a front of 9 to 60 m.
- **No water's ice at the poles** of a rocky, lava or hazy moon, a Venus or a lava world. A quarter of all worlds rolled polar caps whatever they were.
- **Rubble** covers the highlands, which are bare rock on their steep walls alone. Loose stones are broken, not rounded; a fifth as many are cobbles.

A moon with air and haze, a Titan, has rain, of methane, and so it has valleys and rivers. Its land is its own: see the next section.

**What went wrong on the way**
- **Cliffs nothing had made.** Several shapes began at a thousandth of their height rather than at nothing, to save time. An Earth's rough ground hides that; on a smooth moon it was a cliff of up to 10 m all round the highlands, and on Mars 5 m round the canyon country. Cones at the edge of their field were cut through, up to 580 m sheer. A sweep along 18,000 km of each world finds none now but the canyons' own cliffs.
- **A Mars with faint old valleys.** A fifth of an Earth's gullies was tried, for the rain it had long ago. They ran side by side in combs over whole ranges, and looked like nothing on Mars. It keeps its great dry channels, which were there already.
- **Flows that looked like worms.** Their fronts were a bank in one place and nothing in the next. They are as steep all along now, and their square corners, which came of the noise's own grid, are rounded.
- **Slower landings.** With craters of thirteen sizes to look through at every point, five landings on a moon took 15.2 s, against 12.4 before. Each thread now keeps the craters about the last point it looked at, for the next is nearly always beside it. They take 9.1 s there now, and on a Mars 20.2, for 20.4 before.
- **Ground under zero.** The great craters' floors lie as much as 13 km under the height a sea would have, a tenth of a moon's ground or so. Much of the game took ground to end there. In such a crater the ground stayed coarse and bare of stones, the autopilot stopped kilometres up, the walls had bold stripes, and on a very small moon the land went missing. And every world had something solid at zero, unseen, which no ship flown by hand could pass: the shuttle, launched in such a crater, was thrown out of it. A world without air has no sea, so its ground is now as low as it is, and it is solid from under its deepest crater. (The independent review found this, in two rounds.)
- **Volcanoes twice as tall as any.** The highest ground on a lava world stood 41 km up; it is 22 now.
- **Rock in beds on a moon.** The ground's rock showed the pale and dark layers that water and wind lay down. A moon's shows none now, and a lava world's hardly any. (Its boulders wear the one rock face all boulders do, which has some.)
- **A test that measured the wrong thing.** The first one asked that a fifth of a moon's ground lie in hollows with no way out. That was a guess. The craters were as many as they should be, and gullied ground scored higher at one size.

Worlds with rain are as they were, to the last bit, but for the small worlds' tiles above, and no saved land is made again: the review compared over 60 of them, and `Slonk.Terrain.ClimateNeutral` holds an Earth, a desert, an ocean and an ice world to it. `Slonk.Terrain.Wear` holds the rest on worlds made as the game makes them: no furrows, craters by size and depth, volcanoes' height and flanks, no stray cliffs, ground under zero and what is solid under it, and who has rain, canyons, ice and beds. It does not look at colours or stones, nor fly a ship. `ship spawnplanet moon kind <rocky|icy|lava>` makes a moon of each kind to look at.

## A Titan (stage 8, 2026-12-25)

A moon with air had an Earth's land in brown, with no sea and no weather of its own. It is now the one world here whose water is not water. Everything below comes from settings, so other worlds can have a share of it. (None has yet, and only a Titan's own strengths have been looked at.)

![coming down on a Titan, its dunes, a lake and a shower](../media/titan.jpg)

| Setting | What it does | On a Titan |
|---|---|---|
| `PolarSeas` | low ground at the poles, high and dry about the equator; rain by latitude; pits the rain has eaten in the polar plains | 1 |
| `Dunes` | long ridges of dark sand along the winds, on level ground about the equator | 1 |
| `Rugged` | valleys closer together, sharper ribs, steeper hills, and gullies down their sides to some 75 m apart | 0.6 |
| `Cobbles` | rounded stones lying thick on level ground | 0.8 |
| `DarkWash`, `StainColor` | dark dust washed off the heights onto valley floors and plains | 0.9, near black |
| `FreshColor`, `CrustColor` | what rivers and lakes look like, and what a dried lake leaves | black methane, pale crust |
| `SlonkGenome::SeasOf` | the look of a sea by what it is made of | methane |

- **Seas** cover some 4% of it, nearly all of them past 50 degrees, and twice as much in the north as in the south.
- **Lakes** stand in pits near the poles, 5 to 60 km across and 50 to 200 m deep. About one pit in ten holds one. None stands within 30 degrees of the equator: the air there takes all that runs in, and leaves a pale crust.
- **Dunes** cover some 18%. They run east to west, 2.7 km apart and about 110 m high.
- **Rain** falls in showers, most of them near the poles. About the equator it is seldom, and as hard when it comes. Its drops are large and slow. It comes from clouds 6 to 25 km up, far under the haze.
- **Ground:** water ice, as hard as rock in that cold, with hardly any beds in it. The highest stands about 4 km. Methane freezes at about that height, so there is next to no snow: under 0.05% of the ground, on the highest tops.

**Held against the real one.** The Huygens probe came down on Titan in 2005, and NASA has [a movie made from what it saw](https://science.nasa.gov/resource/a-view-from-huygens/), with the height on every frame. We flew the same descent at the same heights. The movie's contrast looks raised, so what was compared is shapes, and which parts are dark and which light. (Its frames are the University of Arizona's, and are not kept here.)

- The hills were cut by close, branching valleys, as they should be, but were far too smooth: 0.9% of their ground was steeper than 30 degrees, where [the maps made from the probe's pictures](https://pubs.usgs.gov/publication/70031552) have such slopes often. It is 12% now, and the land rises some 280 m within a kilometre, where it rose 180. (Every world rounds its hillsides by one rule. `Rugged` turns that down and cuts finer gullies.)
- The ground was hidden down to 30 km, where the probe began to see it at some 60. The haze now starts at 60.
- The tones were the wrong way round, with pale valleys between dark slopes. The hills are now pale ice and the valley floors dark.
- The stones on the ground were few, dark and broken. They are now pale, round and many.
- From space its rim is still orange, where the real one's is a thin blue. That is left for the pass on how worlds look from space.

**What went wrong on the way**
- **Dunes with no colour.** Where rivers have shaped the land, the vertex says how the ground lies in its valley in the place where a dune's sand was, and the sand was dropped. It has a place of its own now.
- **Flights over old land.** The land kept on disk is told apart by a world's settings, and not by the code that reads them. Three flights in a row showed land from before a change. A Titan's land now has a number of its own to raise.
- **A drizzle that hid everything.** With an Earth's rain it rained nearly everywhere, all the time. A share under 1 now means fewer showers, not weaker ones.
- **Surf on methane.** Foam lay along every shore, as on an ocean, and on a flat lake bed that was a bright band hundreds of metres wide. A sea that hardly swells has none now.
- **Dark teeth along the streams.** The dark dust went by the mesh's slope, which flips from point to point along a narrow stream. In the valleys it goes by how the ground lies alone.
- **Bushes on dead worlds.** The ground's colour has dark dots for scrub, and they were drawn on worlds where nothing lives, on ice worlds most of all. They are gone from every lifeless world, so an ice world's gentle ground is some 5% brighter.
- **Found by the review:** the scanner called a Titan's air breathable, snow fell from the top of its haze 120 km up, its dunes made the ground close to several times slower to build, their belt ended in a straight step on one Titan in thirty, and red boulders lay under its pale canyon walls.
- **Knife-edges.** The first rugged hills ran their gullies down the slope from one cell to the next. On a sharp rib that slope turns right round within a few metres, and the gullies stood up there in blades metres high; a third of the steepness we had measured was those. They follow the hillside over 800 m now, and the hills themselves are steeper.
- **One outline for all.** Pits of one size all had the same edge, and so had volcanoes, on Mars and the lava worlds too. Each has its own now.

`Slonk.Terrain.Titan` holds where its seas, lakes, sand and rain lie, how far apart and how high its dunes are, that no step stands in them, and how steep its hills are. `ship spawnplanet moon 2575 hazy` makes one, and `ship terrain goto dune` finds its dunes.

## What the water carries (stage 9, 2026-12-26)

Every lake and river on a world was one colour. Each now has the colour of what is in it, and that comes from the land above it.

![six lakes on one Earth, before and now](../media/water_colours_before_after.jpg)

**How it works** (`LandLiquids.h`)
- **The rain picks things up.** Mud off steep bare ground and soft rock; rock flour from under ice that lies on rock; the brown of peat off wet, flat, wooded land; lime off limestone; sulphur and iron off hot ground.
- **It runs down the land model's own rivers.** Where two meet they mix, by how much water each brings.
- **Lakes change it.** Mud settles out. Rock flour, which sinks a few metres a year, mostly stays. The sun slowly bleaches the peat. A lake with no way out keeps its salt.
- **The colour is worked out** from what the water scatters and what it takes, about the world's own water colour. So the same rules serve methane, ammonia and acid.
- **How clear it is** comes with it. A lake's bed shows through clear shallows, and the sea off a river's mouth is stained as far as the river is great.

| On an Earth of 12,300 lakes | How many |
|---|---|
| Clear | 8,020 |
| Green with algae | 1,030 |
| Deep, blue and pure | 990 |
| Milky with rock flour | 870 |
| Dark with peat | 420 |
| Over lime | 400 |
| Sulphur or iron | 390 |
| Brine, 16 of them pink | 100 |
| Muddy | 40 |

With nothing alive on the same land there is no peat, no algae and nothing pink, and the rivers run brown, as nothing holds the soil. A Titan's lakes are nearly all black.

**What it costs.** 0.2 to 0.7 s a world, once, off the game thread; 8 ms on it to make the texture; 24 MB on the card and as much beside it. Flights run as they did: the mean frame is within 2% in every phase of the benchmark.

**What went wrong on the way**
- **Hardly any mud.** The first rivers were all green. Mud colours water at far smaller amounts than was allowed for.
- **Pink seas.** On a dry world whole inland seas were pink. Only some of the strongest and shallowest lakes are now.
- **Every river stained the sea.** A small river coloured the whole 10 km cell it ran into. It takes only its own share now.
- **A stain that stopped short of the beach.** The cells along the coast count as land, and had none of it.
- **Found by the review:** rivers in the field's own canyons, which the land model does not hold, would have been drawn as dry sand; rain on a lake counted as if it had run through peat, which browned the big lakes; and a Titan's methane dissolved salt.
- **One of those fixes brought a fault of its own.** A lake near the sea's level was told from the sea by adding its depth to its bed's height, both read between the mesh's points. From high up those points lie far apart, and by the reckoning a strip of sea under a high coast would have counted as a lake. Then each point in a lake was marked, in the channel that says how sheltered a shore is, and blended with that, the mark came in so slowly that a low lake would have kept a ring of sea just inside its shore. (No lake's bed lies under the sea's level in the land model; drawn from far off, with 20 km and more between the points, the beds of some thirty by the coast do, on one Earth of 12,000 lakes.) Now the sea's points are marked instead, in a place of their own: still water with none of them about it is a lake's.
- **A faint line on the land about lakes and along the coasts,** a pixel wide, and there before this. The water's edge was drawn over half a pixel either side of the shore, and the outer half came up again one triangle inland, on low ground the most. The edge is softened inside the water now. That was half of it: a pixel only partly water was also drawn as partly the sea's, with its sand and surf, so every lake had a pale rim and small rivers from the air were pale all over. A lake's or a river's water is its own now, however little of the pixel it fills, and a river keeps its own right down to the sea. (Where its bed lay under the sea's level, for tens of km on low land, it had been turquoise and white with surf.) Up a wide estuary it turns to the sea's as it grows salt, so there is no line across the mouth. But that false surf was also what showed small rivers from orbit: water as dark as the ground does not. A river narrower than a pixel or two now has the dry sand of its bars in with its water, and shows as a faint tan line.
- **Lakes that lost their water.** Where a lake is under a metre deep between two deeper parts, its shallows were taken for a river: the water ran out of the lake and back into it, and what went that way went no further. With the same rain on every cell, an Earth lost 2% of its water so and a dry world a quarter, and that one's lakes further down came out too clear. A lake's shallows are its own now, and no water is lost on any world looked at.
- **A step in the sea's stain at the cube's edges.** Each face of the map was read alone, so a river that comes out by an edge would have stained the sea up to a straight line. Each face now has a row of its neighbours' water about it.

`Slonk.Land.Liquids` holds that rock flour is only found below ice, that a lake is one colour and a river keeps its colour where nothing joins it, that the sea is stained only off a river's mouth and by no lake beside it, that all the water is handed on, to the sea or a lake with no way out, that a Titan has no brine, that the mesh marks the sea's water and never a lake's, and that the map is read as it is laid out and runs on over the cube's edges. (It reads it by a copy of the material's code, and fails if that code changes and the copy doesn't.) `Lab.Liquids` draws whole worlds of it in seconds, to `Saved/LandLab/liquids`. In the game, `ship terrain goto lake:pink 14000 across lit` goes to the nearest lake of a kind (a word of what the scanner calls it), and `meeting` to where two unlike rivers join. `slonk.Land.Liquids 0` has them all alike, as before.

**Not done.** Within one lake the colour is the same all over, so a muddy river does not show where it runs into a clear one. Lakes do not freeze, but on a world that keeps one side to its sun.

## Hot springs, geysers and ice plumes (stage 10, 2026-12-27)

**Where the springs are** (`HotGround.h`). On worlds where it rains water over rock, in the fields of hot ground the lakes already took their sulphur from: about 8% of the land. Springs lie there in basins from a few hundred metres to over a kilometre across, one every 5 to 10 km, each about the lowest dry, level ground of nine places tried near its site, with no river or lake within it. A basin has some dozens of vents. Where the ground is wet and low they are mostly clear pools, with geysers among them; where it is dry or high only the steam gets up, and there are steam vents, mud pots and ground bleached and yellowed by acid. All of it follows from the world and the place, and so does when each geyser plays: small ones every few minutes, the highest (some 50 m) about once an hour.

![A basin in the forest, a geyser playing, a hot pool, and steam vents on a desert world](../media/hot_springs.jpg)

**How they are drawn** (`UPlanetSpringsComponent`). Each pool, pot and vent is a decal on the ground, water and mud lying level (`M_HotSpring`), stained ground as the land lies (`M_HotGround`): a pool is clear and blue where it is hottest, and where something lives it turns green, yellow, orange and rust as it cools toward its rim. The steam, and a geyser's water, are walked through in a box over each vent (`M_Steam`, from `Shaders/Plume.ush`), forty at the most. No tree or rock stands on them, and there are none where a people have built.

**The plumes** (`IcePlumes.h`, `UPlanetPlumesComponent`). Two in five icy moons without air, and the icy moon that every ringed giant has, have a sea that comes up through the ice, as Enceladus has: four great cracks side by side about one pole, cut into young ground with no craters, and some forty jets along them. How high they go follows from the moon's pull, up to eight tenths of its radius. They are lit by the sun, brightest looking toward it, and dark where the moon's shadow falls on them.

![Jets from the ground, from 60 km up, along the cracks, and from orbit](../media/ice_plumes.jpg)

**What it costs.** On the card, in a frame of 4 to 7 ms: 1.0 ms with steam filling the view, 0.3 ms beside a geyser, 0.6 ms at the foot of a jet and 2.0 ms with all of a moon's jets in view from 60 km.

**What went wrong on the way**
- **A line across a pool.** The noise was hashed in fractions, and the graphics card rounds them differently for the cells either side of a corner: now and then one side had 0 and the other 1. It is hashed in whole numbers now.
- **Brown tornadoes.** The first steam was thin, smooth and lit by a clear sky under a cloudy one. And a geyser's water did not show at all: the steps through the box were wider than the jet. Steam and water are each walked close about their own column now.
- **A spring in a city.** Basins knew nothing of who lived there.
- **A seam down a geyser.** Water and steam were each walked through alone, and whichever stood nearer was laid over the other: seen across the wind, that turned over along a straight line down the column. The water is now laid in the steam at its own depth.
- **Steam cut off overhead.** Close by, a ray that passed the narrow foot of a column stopped before its wide top. The ray is now walked through the whole of the widening cone.
- **Sparks in the jets.** Looking up or down along a jet, nearly every sample fell by its vent, and a few pixels each frame were ten times too bright. Samples are now shared between the ray's nearest place to the jet and the jet's whole length.

**Not done.** Animals and people walk over the pools as if they were ground. Nothing falls as snow about the plumes, and they are not seen through a wormhole's mouth. An icy world with air, or a Titan, has no geysers of its own liquid.

`Slonk.Vents` holds which worlds have springs and plumes, that the same basins are found whichever place asks, that none has a river or a lake under what is drawn of it, that no vent lies in another or on a slope, that a geyser rests longer than it plays, that the cracks are cut where the jets stand, and that a moon without plumes is as it was. `Lab.Hot` draws maps of the springs to `Saved/LandLab/hot`. In the game, `ship terrain goto geyser` (or `spring`, `steam`, `mud`, `plume`) goes to one, `ship terrain watch geyser 45` puts a camera on the ground 45 m from it, and `slonk.Springs.Play 1` has every geyser play at once.

## Beaches, and what puddles mirror (2026-12-27)

Two odd things in the pictures turned out to be four faults.

- **A saw along every beach.** Each point of the mesh by the sea carries how deep the water is there, or how high the ground stands over it, and the edge is drawn where that passes nothing. It was taken as a metre at the least, so on a gentle beach, whose points stand a few centimetres up or down, the edge ran half way between every two of them. It is taken to a tenth of a millimetre now.
- **A cliff under the sea along most coasts.** The wear of the land was laid on the sea's bed all at once at the shore: where a low coast's cells are worn down by tens or hundreds of metres, the bed lay that deep a step from the beach. There were no shallows to see the sand through, and no surf. Now the bed leaves the shore as the land came to it, and is never more than three times as deep as it would be unworn.
- **Plankton in boxes.** The blooms were noise on a square lattice some 400 m apart, and looked it. The lattice is bent now, and with the surf back the glow runs along the beach.
- **Blue puddles under a white sky.** Puddles mirrored a clear sky, dimmed by how much of the sun the clouds let through, so under a bright white sky they were blue. They mirror the sky as it stands now, clouds and all.

![A coast from the air, plankton at night, and puddles under a white sky, before and now](../media/beaches_before_after.jpg)

**What else it moves.** Every world's saved land is made again once, as the sea's bed has changed. A river builds a delta more readily into a shallow sea, so the tests' Earth has more deltas than it had (2,580 for 2,439) and fewer estuaries (617 for 671), each about as large as before; on a grid a quarter as fine, which only tests use, the estuaries fall further (302 for 424). From 25 km up the strip of sand is a pixel or two wide, and still a little uneven from one of the mesh's cells to the next.

`Slonk.Terrain.WaterEdge` holds that the edge is drawn where the ground goes under, on gentle beaches along 24 coasts. With the metre back, it is half way between the points at every one of 894 places. And that the bed falls away from the shore: with the wear laid on all at once again, it lies too deep at 114 of 144 places off those coasts.

## Proposed stages

1. **Main valleys everywhere** (built). The model lays a valley through every one of its cells (some 10 km), so all tiles share them.
2. **Ranges and hills shaped by water** (built), in place of the ridged noise and its grooves. Near ground first.
3. **The same from far off** (built, out to the 156 km chunks), with coarser tiles, so a range doesn't change shape as you come down to it.
4. **Plains and lake shores** by the same method, in place of the egg-box and the comb teeth (built: see below).
5. **Colour from the land:** green valley floors, bare crests, belts by height, scree under steep ground. (Built: woods in the valleys and hollows and thin on the ribs, soil over a range's slopes as far as it rains, and the ranges' own colours, below.)
6. **Rock up close** (built, but for fans of scree: see above): cliffs and ledges on steep ground.
7. **Each world worn by what it has** (built: see above): craters and lava, and no water's shapes, where no rain falls.
8. **A Titan** (built: see above): methane for water, seas and lakes at the poles, dunes about the equator.
9. **What the water carries** (built: see above): each lake and river its own colour, from the land above it.
10. **Hot springs, geysers and ice plumes** (built: see above).

Each stage is its own pull request, judged by the hollows measure, by pictures, and by the existing river tests.

**What it costs**
- Every watery world's mountains and hills change shape. Towns, landing places and herds are placed on the new ground, so some stand elsewhere or are gone.
- Saved land is not made again: the land model is as it was, and the ground is shaped from it as it is needed.
- The prototype would take about 0.9 s for a tile of today's size, before any tuning. Today's tiles take 0.4 s.
- Dry and airless worlds need their own answer. Water should not shape a moon. (They have it now, above.)

**What this review did not do**
- It did not compare with real elevation data. That would need a download, and it is the yardstick I would like next.
- It looked at one Earth-like world in the lab and one in the game, not at deserts, ice worlds or moons. (An ice world has been looked at since.)
- A count of landforms (ridges, valleys, slopes) was tried as a measure and dropped: our land and the prototype score almost alike, though they look nothing alike.

## Source

Rajasekaran, S. D., and others, "PTRM: Perceived Terrain Realism Metric", ACM Transactions on Applied Perception 19(2), 2022. Scores from its Table 6 and section 6.1. [Preprint](https://arxiv.org/abs/1909.04610).
