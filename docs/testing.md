# Testing the ship's systems

How the systems are kept working as they grow. Three tiers, from cheapest to fullest.

## 1. Headless automation tests (`unreal/Source/Slonk/Tests/`)

The crew roster, the missions, the fleet, the exploration catalogue and the frontier are game-instance subsystems whose logic does not need a world: the
clock, the checks, the experiences, the mission stages, the fleet's hours, transfers. They get a test-only
constructor path (`InitForTest`) that wires them to each other directly, skips the save slots and never writes
them, so the tests touch no save on disk and run in a second editor process with no window and no GPU.

Tests are plain engine automation tests (`IMPLEMENT_SIMPLE_AUTOMATION_TEST`, under `WITH_DEV_AUTOMATION_TESTS`),
named `Slonk.<System>.<Case>`. Build the editor, then:

```
python tools/run_tests.py --quick         # the tests that take a second or so each
python tools/run_tests.py Slonk.Fleet     # the tests whose names begin so (several names are fine)
python tools/run_tests.py                 # every test
```

(On a Mac it is `python3`, or `tools/run_tests.sh`, which passes everything on.)

| What is run | Tests | On a 24-core PC with 64 GB |
|---|---|---|
| `--quick` | about 260 | under a minute |
| everything | 352 | about 15 minutes (50 in one editor, before) |

Run the quick ones as you work, the whole of the system you changed when you think it is done, and everything before a
merge. Nearly all of the full run's time goes on making land and looking at it.

The script runs `UnrealEditor-Cmd` with `-nullrhi`, several at a time: as many as the machine has processors and
memory for (`--jobs` to say how many). It deals the tests out in lots by how long each took before
(`tools/test_times.json`), the longest first, and starts an editor on the next lot when one ends. It prints what
failed and why. These count as failures too: a test that no editor reported on, an editor that went down or sat in one
test for an hour, and a saved game that changed. It will not start if the editor was built before the source was last
changed.

`--info "some words"` prints what the tests say of themselves that matches, `--list` says which editor would run what,
and `--save-times` keeps the new times, for when you have added a slow test or made one faster. The labs (`Lab.`),
which write pictures and tables, are run only when you name them. The logs are `unreal/Saved/Logs/Tests_0.log` and on.
The tests also appear in the editor's Session Frontend (Window > Test Automation). There the land ones are slower: the
script has the game keep eight times as much of what its land is made from (`slonk.Land.Keep`), as those tests look at
many places at once.

If you write a slow test:

- Run its independent parts side by side with `Tests/SideBySide.h`. The log says how long each part took.
- Other editors are running other tests at the same time. Keep files in a folder of the test's own, not in the engine's
  automation folder, which every editor empties when it starts.
- When you check how long something takes, leave a wide margin, or take the best or the middle of several rounds, on the
  test's own thread, while nothing else in the test is running.

`Slonk.Watch` runs the officer on watch with no world round it: what is known of a ship from each distance and with hurt
sensors, that her name is never said before it is known, one word for five strangers, a cube told of once at each thing
it does and the shields up before it fires, hits from where nobody can be seen, a shield called as it runs low and as it
goes, the captain's own orders left to stand, a ship that cloaks in plain sight; and with a ship, that the shields stop
nothing at condition green, a part on their way up, and gain no charge by being lowered and raised, and that a real
Klingon is a contact, a D7 and a name in turn, and her hit goes to the hull once and to the shields after. `ship meet
<who> [km] [degrees]` calls up a cube, or a ship of any class, to see it all by.

`Slonk.Mind` plays whole fights with no world round them: what each temper does with a warning, a blow, a plea and a hail,
that a duel lasts long enough to be one and ends, and that a helm never flies through the other ship. `Slonk.Conduct` does
the same with real ships: shields and hull, a Klingon talked out of a fight, a patrol that comes to help, two others at it
without us, a station fired on, a fight lost (crippled, plundered once, mended only so far) and one given up, what is
remembered, and who comes by. `ship visitors now <who>` brings one out of warp, and `ship visitors back` one that has met us.
`Slonk.Conduct.Deeds` checks what is written down of a meeting, and that a torpedo in flight is stood down once it is over.

`Slonk.Aid` holds the rules for a Starfleet ship that is asked for help: who comes, how soon, and whom she will not fire on.
`Slonk.Company` does it with ships: one called from the far side of the star, her place beside us kept at 10,000 km/s, each
order carried out or refused, a friend who joins in unasked, that our own weapons pass her by, that she meets us at a
quarter of the speed of light, that a peace or a surrender holds for her too, and that hurt or sent away she stays away.
`ship company` calls one.
`Slonk.Snare` is about those who lie in wait. Without a world: that over thousands of ambushes nobody strikes before there
has been a sign for long enough, how often a poor, a fair and a sharp crew are caught with the shields down, who thinks
better of it, what a ship that calls for help says when she is asked, and how often anybody turns up over two hundred hours.
With one: raiders who are never seen while the world is between us, seen for some seconds on their way round it, and found by
a probe; a cloaked ship that keeps astern, and what her first blows cost by how quick the watch is; and a freighter helped,
lost, or freed, by what became of each of those who held her. `Slonk.Snare.UnderWay` does it at speed, up to 60,000 km/s:
whoever comes out of our wake or round a world stays beside us as we go, and nobody follows us to warp. The engine hurts no pawn in a world without a game mode, so the stage (`SlonkMeeting.h`, and the one in the
test) counts what was fired at us and lands it itself. `ship snare <shadow|lurk|call>` sets one.
`Slonk.Torpedo` sends torpedoes after ships that lie still, come on fast, cross and run, at 24 and at 90 frames a second,
and at us; each has to find its ship without ever turning its back on her, and one that could not is not to be fired.

What is covered now: the complement (502 named people, every department with a head, deterministic by seed), a
check that cannot fail and one that cannot pass, an experience moving trust, a transfer out and a join back (the
friend's tie, the posting, the new id), a tie matched by name and ship (a namesake lost elsewhere is not mourned; two ties to one name go together, mourned once), the game clock's presets, ramp and the stock warp law (warp 9 is 1516 c, four light-years at warp 7 is 53 h), a fleet leg from the distance (an hour near, a day far without a world, the way home the same leg), an event mission acted through to its end and one failed by its deadline,
a fleet ship's trouble becoming a support mission answered in range (her trouble over, her regard up, no stale
ids), the crew's ties aboard a ship bound to named people once each and never twice, a call abandoned (she is told, fights on alone, her day runs its course), an offer to lend a hand made once
and lapsing with her work (no stale id, no standing lost) and the board wiped clean of her record, a transfer each
way with the complements kept, a request refused for an officer, a ship lost with all hands, the ship's clock
started over under a running fleet, the sector catalogue (a dozen stars, apart, in the band, the same every game),
a system charted by arrival (once, with its regard and its first contact), named (never an unknown star, never a
taken name) and surveyed, a people recorded once, an Explore order carried from arrival through the survey
requirement to the chart filed under the catalogue's name, a first contact played through the hard start to its
record, and a beacon decoded to the nearest unknown star (and, with every star charted, closed complete with its
science kept); the frontier's rules (an outpost off the habitable world, the colony after it, the starbase when
Starfleet's regard allows, the works run down by the clock and commissioned, the settlements following a rename, a
small colony lost entire to a strike), an outpost order carried alongside a starbase then in the system and a
starbase's keel laid and its commissioning refused until the works are done, a rock raised for a colony world and
diverted at the rock or left to land (the regard lost, the colony gone) or abandoned and landing all the same (the
loss taken once), a colony order founding the colony at the landing and refusing a second order for the system,
a system with two lit worlds keeping both (the outpost off the dead one, no colony), and the rock's track maths
(the miss, the time, a push a day out clearing a world); the interior's room table (every room named and decked,
the lift stopping at deck G's corridor for the three rooms off it, the console's words, every compartment the crew
are placed in a room), and a ship's day of the crew's places (meals in the officers' mess or on the rec deck,
sleep in quarters, the off-watch hours on the rec deck, every place named a room of the interior); and the rocks on
the ground, built as a chunk build builds them (`SlonkTerrainTests.cpp`): a chunk and its four children placing the
same boulders in the same place, every rock seated in the drawn ground and none in the water, pebbles on the
finest chunks, the same chunk carrying the same rocks every time, and none inside a town; and the plants: grass,
bushes and trees on moist lowland and nothing with no life or no air, every tree found again on the finer chunks and
standing in the drawn ground, and every bush on the centre of a scrub dot the terrain material paints, as wide as
the dot, with about as many found on the coarsest chunk grid the terrain allows as on the default one, and every
bush found again on the finer chunks where a wrap plane of the material's noise period runs between them.
And the mountains: the relief law at three sizes and a range's peaks reaching toward the relief on a small world
and an Earth-size one, bare rock at the top; the coarse levels of detail of the ranges standing where the fine ones
average; snow above the snowline for the latitude and none below it, and on high ground the trees climbing toward
the treeline under it and stopping there. And the canyons: depth and width by the same root as the relief, cut
that deep and as wide as they say rim to rim; the plateaus ending in cliffs with islands of the caprock before them;
and badlands gullied metres deep below the scarps of a dry world, none without air.
`Slonk.Vents.*` (Tests/SlonkVentTests.cpp) covers what comes up out of the ground: which worlds have hot springs, the same
basins found whichever place asks, none with a river or a lake under its stain or with hardly a spring in it, no vent in
another, in water or on a slope, a geyser resting longer than it plays; and
which moons have plumes, their cracks cut where the jets stand, and a moon without them as it was.
`Slonk.Cities.*` (Tests/SlonkCitiesTests.cpp) covers the peoples and their settlements: where the settlements' weights
come from (the nearest point wherever its cell lies, the terrain material weighing every city and town that matters as
the builders do, no light or weight ending in a line, as much forest cleared from far off as near by); who lives on each kind of world
(a lit Earth-like world an electric people, a dark one a people before electricity half the time, two deserts in
five, mostly cliff dwellers, the dead worlds nobody; only the modern and later grow their buildings, and no grid
under a grown or an early people's towns, an early people's ground lit only dimly by their fires; the colonists
never in the cliffs); every building shape in its unit box, a closed solid wound outward with collision of its own
shape (a fire none); each age's own kinds of building, no corner of any hanging over the ground (sampled at the
corners from the transforms, which the builder reads only on rock) unless it stands on its footing, nor on a range's
steep rock over the foot of a ledge, with none across a cliff there or half buried by one, and no two buildings in each other in a town or across
neighbouring towns; and the towns built into cliffs, their houses on the ledges at
the foot of the risers with both rear corners in the rock and nothing hanging over the drop, and the towns along a
stretch of cliffs never building on each other; and each people's ways as the terrain paints them (a hamlet's paths,
a village's lanes, a grown town's ring ways and spokes, the roads between towns, through SlonkCities::PaintedWayCm,
which mirrors the material's choice of settlement point by point), no part of any building on one (every footprint
sampled all over, with no shortcut), ways in most towns and roads leaving most of them, and a village's houses
fronting onto their lanes by the painted ways' own slope. A road is drawn only where the ground will take one
(`SlonkCities::RoadShows`, held to the material's own line): not on a steep slope, and not down in a canyon, where it ran
across the floor from wall to wall, from nowhere to nowhere. To see what the ground is made of along a line, the ship over
one end of it: `terrain ahead [m] [step m]` logs its height, river, canyon, wetness and salt as the material is handed them.
`Slonk.Flora.*` (Tests/SlonkFloraTests.cpp, Tests/SlonkFloraWorldTests.cpp) covers what grows as a life form
(FloraTypes.h): the Earth's grass, bush, broadleaf and conifer held to the bit at every level of detail, and the static
meshes made of them, as they were before a plant became a descriptor (where each stands is held by
Slonk.Terrain.ClimateNeutral's chunks); every world to strangeness 0.15 growing the Earth's four under any star, its
pigment changing no style; a world grown stranger keeping every strange species it had, its roles always filled, a
role's two species never of one plan, no giant under the strangeness they begin at; the pigment by the star's light
(dark under a red dwarf, orange and red under a blue-white star) and how far the living ground takes it; the four
strange plans as meshes for every size class at the ends of their proportions (the unit height, their width, their
class's triangles at each level, solid parts wound outward, the glow's UV, a far crown and a capsule for a tree and a
giant); a second species of a role sharing its plants by stands and keeping each tree's species on the finer chunks,
a species' own height scaling its trees and moving none; the giants on their own lattice (their heights, upright, in
the drawn ground, the same on the finer chunks and thinned on the far level, none on a world without one, a dead world
or the sea); the meshes kept while a world holds their forms and let go after; and the terrain drawing a strange
species in a material of its own carrying its look, every parameter of which the foliage material has.
`Slonk.Geology.*` (Tests/SlonkGeologyTests.cpp) covers a strange world's own geology (EGeology, PlanetTerrain.h): none
rolled to strangeness 0.15 and on about three strange worlds in four at 1, each of a kind its archetype's ground can
make, the same on every roll and kept as the world grows stranger, reaching the terrain of every world that rolled one
unless its crust is lineae; the field marking it on a share of the land in provinces, never in the water, on a world
without rain too, and moving nothing of the world's structure; what the refinement makes of the marked ground (a pan and
a plain of glass smoother than the soil, crystal columns and prisms and spires standing tens of metres out of it,
terraces stepping a slope into level treads); the coarser levels of detail still carrying a spire forest and a crystal
field, lower, down to nothing where the refinement begins, a chunk's skirt hanging as far as they stand, and the ground a
flier reads clearing every one; no tree on it, nor the forest's painted cover, no herd grazing or crossing it, and the
chunk's vertices carrying its mark to the material; and the terrain material having its three parameters.
`Slonk.Weather.*` (Tests/SlonkWeatherTests.cpp) covers the cloud layer's cover over a place as the CPU reckons it
(PlanetWeather.h): clear between the weather map's masses and a deck inside a mass's cells, never less with more of the
masses, the cells, the style's coverage or its deck, the style's own even sky before the map is in, and a mean over a
whole map that rises with the coverage; the map read at a direction as the materials' sampler reads it, at a texel's
middle, half way to the next and round the seam; where the sun's light crosses the layer on its way down to a place; a
deck shading all the ground under it and a broken sky none of it as a whole; and the herds' dust and the leapers'
spray, which light themselves, dimmed by the sun's share of their light under a deck and exactly as they were under a
clear sky.
`Slonk.Weather.Precip.*` (Tests/SlonkPrecipTests.cpp) covers what falls from the clouds over the player
(Precipitation.h): nothing from a clear sky, nor from a sky seven tenths cloud of sheets or of heaps in drier air; from
seven tenths heaps in a deep moist mass, showers now and then, less often and with some a fifth of the rain of a sky
nearly all cloud (under the cover's cascade a heaped sky is often partly cloudy: showers from half cover there, their
cells over less of the ground); drizzle of fine, slow drops from a thin deck and a steady rain
from a thick one; showers from heaped cloud in cells that come and go over a place within hours and change by under
three hundredths in a second; a thunderstorm's downpour in its cells, rain under its anvil between them and its gusts;
snow under the solvent's freezing point, sleet just over it and rain over that, as much of each; methane's big, slow
drops under a light world's gravity, acid's yellow ones, none of molten rock or without seas or a climate, rain drying
aloft near boiling, ash under an ash storm and none in a dust storm; and what NS_Precip is given: drops for rain and
flakes for snow (`Slonk.Weather.Precip.Height`: how high it is drawn), as many as the square root of the rate (at most the most), the ball ahead of a moving camera, and none
by night or at a density of 0. `Slonk.Weather.Precip.Wetness`: the ground soaked by a downpour in a few minutes, by a
steady rain in half an hour, more slowly by a drizzle, not at all by snow; half dry an hour after the rain in mild sun,
sooner in hot air, slower under a deck and much slower frozen, dry after a day; the same in one step as in many; found
soaked on arriving under rain.
`Slonk.Weather.Fog.*` (Tests/SlonkFogTests.cpp) covers what hangs in the air about the player (Fog.h): the time of
day's round (the hour angle rising with the clock; the night's fog none by day or in the evening, full by midnight and
at dawn, thinning an hour after sunrise and gone three hours on; lingering where a winter's noon sun is low but gone by
noon; all through a polar night, never through a polar day; smooth minute by minute at five latitudes and three
seasons; on a world held to its star, on its night side alone); fog in the low ground after a clear, calm night (about
200 m to see at its thickest, 180 m deep over the low ground, its top a lid some metres across; on some dawns and in some
places, not all; none under a deck, in a wind, on dry ground, in hot or deep-frozen air, at noon, out at sea, without a
climate or of molten rock; tinted by the world's liquid); sea fog where the ground holds a cool sea's deck (about 350 m
to see, up to 400 m over the sea; on most mornings there; none without the deck, far inland, in a gale or over a frozen
sea; thinner at noon than at midnight); the veil of what falls (a light rain's 16 km to see, a downpour's two, a
drizzle's small slow drops more for their rate, a moderate snow's kilometre, sleet between rain's and snow's, a world's
big slow drops more than an Earth's; up to the clouds), a dust storm's murk of its dust's colour (a few hundred metres to
see, on a world without a climate too), an ash fall's grey, an ion storm's thin glowing air; and which nights and places
bring fog changing smoothly over a kilometre and a minute.
`Slonk.Weather.Lightning.*` (Tests/SlonkLightningTests.cpp) covers lightning close by (Lightning.h): some ten flashes a
minute at a thunderstorm's heart, more in an ion storm's crackle, a few an hour in a dust storm, none at a weak storm's
edge or under none; a third of a thunderstorm's to the ground, half an ash plume's, few of an ion storm's; over an hour
slot by slot, about the rate, a third to the ground, as many to each square kilometre out to the reach, each within its
slot and reach, the same again, in order of time; the flashes lighting a time those of the slots before it; a world's
own seed its own flashes; a stroke's light at its peak within milliseconds, a rise for each return stroke after the
first, the channel lit at its strokes and dark after, none for a flash within the cloud, whose flicker lasts a quarter
of a second; a bolt's path joined end to end from the cloud's base to the ground where it strikes, kinked every few tens
of metres, wandering some tenths of its height aside, branched, nothing below the ground, the same by its seed.
`Slonk.Readings.*` (Tests/SlonkReadingsTests.cpp) are about what is on no chart. What there is, over 400 stars: always something, the
same whenever it is asked, what stays there next season and what goes, and whose the spy probes are in whose space. Every line that is
said of them. Then a ship by a world with one thing of each kind: how long until it is noticed, that the list does not give away what it
is, that it is made out by a scan, by a probe and by going near, and each of the things that can be done about it, with why not when it
can not. The spy probes are looked at quietly and openly, and do what their makers built them to do. That before they are made out nothing tells
one kind from another; that a dead ship that is fired on stays dead, with a live one beside her that would not have; what is kept when we
come back; how near the ship goes to one. Last, the orders as they are said, and with two of them and a ship about, what "it" and "her" are.

`Slonk.Orders.*` (Tests/SlonkOrdersTests.cpp) cover the named orders: numbers and sentences as they are said, what can be
ordered of a ship and of a world, and turns flown to a heading by the ship's own movement. `Slonk.Pointer.*`
(Tests/SlonkPointerTests.cpp) cover what is under the pointer, clicks and drags, the list of orders, and the corner display's
tabs at three window sizes and in three typefaces, with every button looked for where the mouse would be. `Slonk.Pointer.Drawn` holds the drawn
tabs to the ones in words: the same orders, no word cut or over another, each thing met where it is drawn. `Slonk.Lcars.Ink` measures the pen: as much ink as there
is shape, at every scale of the screen.

`Slonk.Voice.*` (Tests/SlonkVoiceTests.cpp) cover orders by voice: the sound against numbers from the net's makers, the search,
sentences of every kind heard and read, turns cut out of quiet and loud rooms, what is done, asked or left with each answer, when
the microphone is open (a stand-in: no test opens a real one), and the strip in windows of five shapes. With `SLONK_VOICE_TRIAL=<folder>[;<folder>]` set, `Slonk.Voice.Net`
hears every recording named in the folder's `trial.txt` and writes `heard.txt` beside them, and `Slonk.Voice.Bridge` gives one of
them to the bridge ([orders by voice](voice-design.md#5-trying-it)).

`Slonk.UI.*` (Tests/SlonkUITests.cpp) cover the panels and the flight display. A panel is made in a window that is
nowhere, with stand-ins for the subsystems that keep the player's saves, and laid out and painted as a real one is.
`Panels` opens every one of them in two window sizes, with what it has and with forty more of everything
(`slonk.UI.Crowd`), and goes the whole way through every scrolling part: each button has to come into sight and stand
inside the frame. `List`: five hundred rows with only those in sight made, the last of them reached and pressed; a file
that stays open when whoever's it is leaves the list. `Keys`: the same panels with no mouse: every button come to by the
arrows and in sight when they are on it, a key held down, the stick in a list, a dialog answered, nothing pressed or
carried out that was held or chosen on another page (the keys are given to the panel itself: that they reach it, and
that the gamepad's do, is for a hand to try). `Motion`: with each setting, buttons for the pointer to find from the
first frame, and no blank in a list while the wheel turns it or when another takes its place. `Talk`: all of a long
answer read on the hint line, and what is said in one breath kept together, each thing for its time. `Missions`: every
kind opened, each choice taken in its turn, with the button that carries it out in sight. `CarryOut`: a mission taken
on, a party named and the act carried out by pressing what a captain would. `Odds`: what the board says of a check is
what the dice do. `Prose`: text taken apart and marked. `Flight`: the display on an ordinary day and on a bad one
(everything hurt, fourteen rocks coming, thirty things said, a list of sixty lines), in three windows and three
typefaces: nothing leaves the window or lies over anything else, what matters most is whole, the last thing said is
there, a line that comes is drawn in the frame it comes in, and a figure that changes makes nothing again. What they
cannot see is whether it looks right: `exec shot showui` takes the picture (a plain `shot` leaves the widgets out).

`Slonk.Missions.TimeLoop*` (Tests/SlonkSystemTests.cpp) cover a loop in time. `TimeLoop`: held, not running out, not
abandoned; its hours untouched by the clock; brought round by the run for clear space (an order, with no check), by
the ship going to warp (once, not every tick of it), and by its hours being spent; an attempt's hours taken from the
watch and from the stars' time, carried or not; what nobody aboard knows to try not offered or carried, and what the
watch has not the hours for refused; what a pass learns kept and the option that taught it off the board; what a pass
makes ready undone at its end; Starfleet's orders held while it lasts; the twelfth pass the last; one offered turned
down, or begun at the accepting. `TimeLoopLock`: in sixty folds one answer of three is right, has every field the
board shows as the wrong ones have, and is the one the two clues leave; both wrong answers refused with no check,
each the pass over, the next an hour shorter down to three, the answer closed; the right one the best regard and all
the science; orders reaching the ship again; the next fold known at sight. `TimeLoopExits`: the cold core (the flag
and its twelve hours), the hard point broken with nothing known but the fold (least regard, no science for it, the
next stone harder), the closing ridden (five to eleven whole days on, closed where she came out). Not covered by a
test, and seen in the game instead: the drive let go while held or cold, and the blows to the ship (they are the
ship's own, and the tests have no ship); nor the one-in-sixteen roll and its ten days, nor the save.

`Slonk.Missions.Leviathan*` cover a leviathan alongside. `Leviathan`: alongside at once with its seven hours; not to
be abandoned from the board; its hours untouched by thirty hours of the clock; an act's hours taken carried or not,
of the work left and of the stars' time, and the board saying how near that brings it; a finding kept, off the board
and its science earned the once; what the hours left will not cover refused with nothing spent; a gift it does not
want done as ordered with no check; at no hours alongside still a day on, nothing that takes hours to be had, and
standing fast (an order) ending it for small regard and the science of seeing what it did; its station (`StationCm`)
at seven hours, at none and with the road's hours given back; one offered turned down, or alongside from the
accepting, with the helm's rote let go the once. `LeviathanWant`: in ninety-six meetings one gift of four is wanted,
nothing shown of a gift varies from one meeting to the next, the three findings strike out three different wants and
never the wanted one, and each of the four is wanted somewhere; a wrong gift's hours and one more, its mark, its
line on the board, and twelve off the regard of the right one after it; the next of its kind with its call on file;
a full investigation leaving the hours for the wanted gift and not for the cold core, and the tending's watch lived.
`LeviathanExits`: the first shot the once and the driving off (no regard, the pieces' science, the next with five
hours); left astern at warp (the captain's leaving, nothing counted, the same want and what was learned back with two
hours fewer, the third leaving the last), by going down into air, and not by a drive found engaged at the first
look; a shot and a refused gift carried across a leaving, and a shot at the second meeting no first shot again; the
hours never under three, and less patience promised only where there is less; twelve off the regard for a shot,
six for a leaving, and its floor of five; the cold core cold whether wanted or not, a cold ship not leaving at
warp, and the refusal saying so; the lee's day and where it closes; one that wants quiet taking the core when stood
fast for; the road's beats (three hours for one, the once), the broken lock's hour, a giving unsaid by a burning
and a burning by a giving. `LeviathanRoll` lives a hundred and twenty days three times, hour by hour: out of open
space no leviathan comes; in it the same events fall, the same, up to the first leviathan; strangers keep ten days
apart; and one left astern is the next of its kind to come, the same creature, two days on or a little more. A
check that must carry inside the hours is tried under one crew after another. Not covered by a test, and seen in
the game instead: its body (station at rest and under way, turning, the ripples, the lash, its going), the ship's
guns and beam on it, the blows, the lockers and the hull, the autopilot let go, and what the panel and the HUD say
of it; nor the rate of the roll (one in sixteen), the save, what the crew carry of it (`Beast.*`), the scanner's
refusal, or the clock's hold. That the events without a leviathan are the events there were before is read from the
roll (its draw is a stream of its own), not tested.
`Slonk.Landmarks.*` (Tests/SlonkLandmarkTests.cpp) covers a strange world's landmarks (Landmarks.h): none rolled to
strangeness 0.15 or on a world with no ground, the same on every roll and kept as the world grows stranger, arches, a
vanished people's stones (monoliths or great rings, never both), reef towers, mound cities and giant shells at their
shares of the strange worlds, rock hanging in the air over none under strangeness 0.4, nothing its life would have built on a dead world and no reef where the sea is not liquid, and a kind
asked for by name (`ship spawnplanet ... landmarks <kind|all>`) standing whatever the roll, though none on a world that
is all sea and no reef on one with no sea; each kind's mesh at each
level of detail a closed solid wound outward, a hundred of its own centimetres in its kind's measure, its collision
convex parts that leave the way under an arch and through a ring open; the stands the field gives
(SlonkScatter::LandmarksNear, what `ship terrain goto <arch|monolith|greatring|reef|mound|landmark>` flies to) being the
pieces the chunks carry, of their kind's size, upright, their feet in the drawn ground or on the floor of a sea's
shallows (a floating rock as far over the field's ground as its stand says, its root clear of it), the same on the
chunks twenty kilometres across as on the nearest, and none on a world without them; nothing
else the scatter places standing in one's foot; and the nearest found first, the same every time.

`Slonk.Missions.Glass*` cover a world under glass. `GlassRules` takes the centuries' rules by themselves: the fewest
centuries in which each temper can be brought to open the shell from each start, against what a model written apart from
the code gave; how often a captain who knows the temper and plays it as well as can be sees it opened, with checks that
carry nine times in ten (0.79 at the worst); that the best one order of eight sendings opens ten of the sixteen
worlds and no more; wars, burnings, the opening by one house, a copy sent twice; and that every account belongs to one
people only. `GlassWorld`: active with its eight hours, all stop the once; the clock takes nothing from the lamp, with
the ship by it for thirty hours or out of hail for twenty; an act takes an hour and a century, carried or not; what each way out costs on the board before any is taken;
nothing on the board or in the choices different between the four tempers; not to be abandoned from the list; what
earlier missions left. `GlassWays`: every way of parting with its regard, its record and what is remembered, what is
known afterwards of a world that was left, the guns' first shot and last, the lamp fed and the cold core, how many come
away by what they take the ship for, and the officer's twenty months. `GlassRoll`: a hundred and fifty days lived twice,
hour by hour: near a world none comes; with nothing about, the events before the first are the events there are without
it in the same code, and they keep ten days apart. Not covered by a test, and seen in the game instead: its body and its
shader, the all stop, the guns on it, and what the panel and the HUD say; nor what wants the body: being left by
distance, a drive engaged within its reach, its wall to the helm and the autopilot, which way it faces, the one word
that the ship is out of hail, and what is said of a world left behind when the ship has stayed by it; nor the clock
going back, the rate of the roll, the save, or the scanner's refusal. That the events with no such world about are the
events there were before it is read from the code: its draw is its own.

`Slonk.Missions.Boat*` and `LostBoat` cover one of the ship's own boats come back. `BoatRules` takes two thousand hours by
themselves: two ways of thirty-two through each, never the way she stands; six losses to nine; the boat to be kept in
three of four; no one set of orders good for more than one in eight; how often a captain comes through who asks and
reads, who only reads, and who guesses among what is not known to lose her; what a question finds; and that every loss there can be has words of its own.
`LostBoat`: active with its five hours, the autopilot off the once; whose boat it is; the page that was lived on the board
and none of the losses nobody has found; what each way out costs before any is taken; orders given and taken back with no
hour gone and no line in the log; a page refused for orders known to lose her, read for others, and no more than two; the
questions carried and not; the hours spent, and orders still to be given. `BoatWays`: every way of parting with its
regard and what is remembered, the old one in the crew's book or not, the core out when it was ordered out (lost or not),
the freighter astern by the orders she was left, the officer whose boat it is killed or ashore while it waits, and what earlier
missions left, with the old one of the last hour aboard and gone. `BoatRoll`: a hundred and fifty days lived twice, in
open space and out of it. Not covered by a test, and seen in the game instead: the seam, the wave and the boat, the blow
when it comes, the hull scorched, the one who is burned, the ship brought round bow or stern to it, and what the panel and the HUD
say (`slonk.Boat.Hour` picks the hour and puts the ways through it in the log). Covered by neither: the stick touched
while she comes about, a game
saved and loaded in the middle of it, the ship's clock put back, the officer transferred away, and a party named by hand.

`Slonk.Missions.Assize*` cover the old road's court. `AssizeRules`: the sixty benches and what the court's own deed comes
to on them; what a closed mission is by the five measures, done well, done badly, with people lost on the way, never
tried and turned down, and by each way out of the four puzzles; that a world or a seam left astern is judged by what became
of it, and not before; and over records good, middling and poor, that the deeds called are the record's own and that a
captain who listens before resting the case comes away with more. `Assize`: no court without a record; the deeds and
every price on the board; two deeds of one name told apart; no way out by abandoning, at warp, down in air or by waiting; a
deed heard, lit and spent; the stone read, and by how many crews in sixty; the last sitting judged by whatever is put;
nothing heard twice, at that court or the next. `AssizeTruth`: missions of the game's own making gone through act by act,
carried and failed and let go, and what the court then says of them. `AssizeWays`: each way it rises with its regard, its
cost (the hours of a cold core lived through, and the longer of two colds) and what is remembered. `AssizeRoll`: six hundred days
lived three times, in open space, out of it, and after a court has closed itself. Not covered by a test, and seen in the game instead: the stones and their lamps,
the all stop, the drive let go, the blow, and what the panel and the HUD say. Covered by neither: a game saved and loaded in
the middle of one, the ship's clock put back, a judge hurt while waiting to go, and that none comes to a ship whose core is
cold.

Writing one: make an `FSystems` (a roster seed gives the same people every time), drive the subsystems through
their public API, assert with `TestEqual`/`TestTrue`. For anything that depends on the world (targets picked from
star systems, hulls spawned, the nearby list), feed the subsystem a hand-made `FMissionShipState` through
`AdvanceSeconds` instead; the fleet's `RegisterShip` makes a ship without an actor.

## 2. Play-in-editor scripts (the MCP harness)

The rounds so far were verified with Python scripts that drive a PIE session over the editor's MCP plugin: they
send `ship ...` console commands through the pawn's debug property, read the editor log for the `Crew:`,
`Missions:` and `Fleet:` lines the systems print, take screenshots of panels with `exec shot showui`, and stop the
session. They cover what the headless tests cannot: the actors (hulls warping, the nearby list, bay doors, the
shuttle), the panels, the HUD. They are the smoke suite for a round: `crewtest.py`, `missiontest2.py`,
`fleettest2.py` and their predecessors. The next step is to bring them into the repository under `tools/pie/` with
the small MCP helper they share, and a runner that starts the editor, waits for the MCP port, runs each script and
greps the log for the expected lines, so a round can be smoke-tested with one command.

## 3. Performance: the terrain benchmark (`tools/perf/`)

`tools/perf/terrain_bench.sh <tag> [fixed|real] [runs]` flies `tools/perf/terrain_flight.txt` in the game (the editor's
`-game`, offscreen at 1920×1080) on one world, seed 5. The flight has six phases:
- **Arrive:** the first 15 s at 400 km;
- **Orbit:** a camera swing;
- **Descent:** a 60 s glide to 2 km;
- **LowFlight:** 60 s at 500 m and about 250 m/s, looking back halfway;
- **FastFlight:** 30 s at 2 km and about 2 km/s;
- **Ground:** a crew member beamed down, turning a full circle.

Each run starts with no save slots: a new game every time. The player's slots are kept aside and put back and checked at
the end, and a run that cannot put them back fails. One benchmark runs at a time. The world's land model is made on its
first flight after a change to the land, then read from the disk: on a new build, warm it with one unrecorded run
(`terrain_bench.sh warm fixed 1`) or read the median of three.

The script marks each phase with `perf begin <phase>`, and `perf report` writes them all out (`SlonkPerf.h`). While a
phase is open the game keeps:
- each frame's wall, game, render, RHI and GPU times;
- each chunk build's time on its worker, by depth and by stage;
- its wait from the first ask to its result being applied (`ApplyResult`), split into the wait for a launch slot, for a
  worker and for an upload. Not to its showing: a chunk applied is shown only when its three siblings are ready too
  (`Select` swaps a parent for all four children at once), and that wait for the siblings is not in it;
- the game thread's time in the terrain's update and in applying each chunk;
- each update's chunk counts, uploads, flips and detail debt (chunks drawn coarser than wanted because their
  children are still building).

The same phases are regions in an Unreal Insights trace and in a CSV capture. The script exports the trace's timers
headlessly, phase by phase, for every thread, for the game thread and for the GPU. `tools/perf/summarize.py` turns
all of it into `Saved/PerfBench/<tag>/summary.md`: the median of the runs, set against another tag's with
`BASELINE=`.
- **`fixed`** (the default) runs with `-benchmark -fps=60`: every run flies the same frames, for comparing cost.
- **`real`** runs on the game's own clock: for how long the ground takes to catch up, as a player sees it.
- **`EXEC="cvar value;..."`** runs console commands first, for an A/B.

The script copies the save slots aside and puts them back afterwards. It also refuses to start while a Slonk editor
is up.

The terrain's own switches, for such an A/B (each change of the speed pass of 2026-12-06 can be turned off alone;
`docs/perf/terrain-speed.md` has what each was worth):
- `slonk.Terrain.Builds` (0: each terrain's own `MaxConcurrentBuilds`, itself 0 by default: half the task workers, 4 to 16) and
  `slonk.Terrain.BuildPriority` (1: background tasks);
- `slonk.Terrain.BuildOrder` (1: the ground with nothing drawn yet first, then by distance in the chunk's own edges, what
  is out of view later; 0: the nearest first);
- `slonk.Terrain.AllLevels` (1: every level of the ground about the view asked for at once, so what is underfoot is not the last; 0:
  a level only once the one over it has landed; nothing under `BuildOrder` 0), `slonk.Terrain.Fours` (1: a chunk's four children built
  by the most urgent of them, as they are drawn only together) and `slonk.Terrain.WaitSlots` (4: so many more builds in flight, one
  for each that only waits for a tile of the land).
- `slonk.Terrain.LookAhead` (1: the ground where the ship will be in the next seconds built before it gets there);
- `slonk.Terrain.CoarseSlope` (8: the coarsest refining chunks take their slope over their own cell);
- `slonk.Terrain.StaticDraw` (0: the chunks on the engine's dynamic draw path; 1: the static one) and
  `slonk.Terrain.RayTraceKm` (0: every chunk in the ray-traced scene). Neither of the others drew faster when measured;
- `slonk.Terrain.StructureSpacing` (5, the most: on the deep levels the structure is taken on a lattice no more than 5 m apart and laid
  between the vertices where it is smooth; 0: at every vertex, as the golden chunks were first taken);
- `slonk.Land.TileLevels` (1: the land's fine tiles read in full by one level and those finer, none by the next coarser: on an Earth the 20 km chunks and the 39 km ones;
  0: some by those by a face's edges too) and `slonk.Land.MaxDetailTiles` (320 kept);
- `slonk.Terrain.FreshOcclusion` (1: a chunk shown again is a new primitive to the renderer, its first frame never culled
  by the occlusion it had where it was last drawn; 0: it keeps that, and the sky shows through holes in fast flight);
- `slonk.Scatter.FadeInSec` (0.5: the rocks and plants a chunk brings that the ground drawn before had not fade in over
  that long as it is first drawn; 0: they appear at once; 60 at most).

**Rain and snow.** What falls about the camera (NS_Precip, built by `tools/fx/precip.py`) is switched by
`slonk.Weather.Precip` (1; 0 none), thinned or thickened by `slonk.Weather.PrecipDensity` (1), and for filming one kind
at a place `slonk.Weather.PrecipForce` takes the sky over the camera as a thin deck (1, drizzle), a thick one (2, steady
rain), heaped cloud in dense cells (3, showers), a thunderstorm (4) or an ash plume (5), the place's temperature and world
kept. `ship weather here` prints the sky over the camera, its temperature, what falls and what is drawn (the drops and
flakes held, the camera's speed). `ship weather goto rain|snow|storm [m up] [heading]` sets the ship that high over the
land where the most of that kind falls on the day side, under the clouds' base. Under a whole sheet and in a storm it falls
about the camera up to the clouds' tops; under a broken sky from a km under the heaps' base up it thins, and between the
heaps over that, in clear air, there is none (`SlonkPrecip::FallsAt`: it rained and snowed out of a blue sky there). A thunderstorm's downpour (48,000
drops) cost 0.4 ms of the GPU at 1600x900 and a snowfall (32,000 flakes) 0.34 ms, each at the same place on and off
twice (`perf begin`/`perf end`). Under rain the ground about the camera is wetted and dries after it (the terrain
material's Wetness: darker and glossier within some 15 km, puddled on the flat within some 2 km, its puddles mirroring the sky as it stands,
clouds and all, from the sky light's capture); `slonk.Weather.WetForce`
(-1: as the rain has it) takes it as that wet (0 dry to 1 soaked) for comparing.

**Fog.** What hangs in the air about the camera (M_PP_Fog, a post-process over the scene built by
`tools/planet_materials/fog_material.py` over `unreal/Shaders/Fog.ush`) is switched by `slonk.Weather.Fog` (1; 0 none),
thinned or thickened by `slonk.Weather.FogDensity` (1), and for filming one kind at a place `slonk.Weather.FogForce` takes
the fog there as the night's at its thickest in the low ground about (1) or a sea fog (2), whatever the place's weather
and time. `ship weather here` prints it after what falls: the fog and the veil, how far one sees, the time of day's
round, the land about (its low ground, how much is land, how wet). `ship weather goto fog|seafog [m] [heading]` finds
the thickest of that kind on the world now, as its weather and time have it (the night's fog where the sun has just
risen and hills stand out of it, a sea fog along a coast), and sets the ship m over its top (60; less to be in it).
The fog and a snowfall's veil together cost 0.08 ms of the GPU at 1600x900 (the same place on and off twice).

**What is see-through in the sky** (other worlds' clouds, air and rings, auroras, nebulae, the stars' glow, disks and thrown-off gas) is
drawn before the fog and the clouds' flashes are laid over the scene (their materials' TranslucencyPass, Before DOF:
`tools/planet_materials/sky_pass.py`), so a moon or a ring behind an overcast is as hidden as the sky about it. Drawn after,
as the engine does unless told, its clouds showed as a pale pattern through fog and rain. A new material for such a thing
needs the same.

**The sky at warp.** The warp view (M_PP_Warp, `tools/ship_materials/warp_materials.py pp`) bends the screen's own picture, and
aberration draws the sky ahead together, so before long that picture fills only a small rectangle about the bow and all about
it is sky the screen never held. There the star field is worked out by bearing, and the stars' discs and glows, the nebulae
and the worlds come from a list of them (`UDistantStarsComponent::PackLooks`, six texels a thing in a small float texture, the
furthest first and each laid over what is behind it; `BrightSky.ush`, which a wormhole's sides read as well), with the same
halo and rays the glow planes have (`StarGlow.ush`), and close to a star its own disc's light and the middling of its corona,
so nothing shows where the one takes over from the other. Test: `Slonk.Sky.List`. Check: `warpvis real`, `nav target` a star,
`autopilot warp 60000 9`, with `SHOT 48 0.1 0.15`: no straight edge in the star's glow, the last frames by the star too, and
worlds and nebulae there from the first, not coming up when they cross into the rectangle.
The streaks toward the edge are the picture read back along each pixel's way, a tap for every two pixels of it (8 to 64, set
off by a little noise): at eight whatever its length a star came out as a string of beads. Check: the same flight in
`warpvis classic`, which shows them all the way (the relativistic view only as she jumps in and out): every star an unbroken line.
The pass costs, in ms of the GPU on a fast card (warp 8, and 9.99): 0.2 and 0.4 classic, 0.6 and 0.6 relativistic at 1600x900;
1.2 and 2.7, 2.9 and 3.0 at 3840x2160, of a frame of 4 to 6 there. Time it with `exec ProfileGPU` a few seconds into a warp.

**Flying into a Spacedock.** `ship spacedock 2 1.1` puts the ship before the second of the nearest one's three entrances, 1.1 of its
diameters from its middle and facing in (the log says how each entrance lies to the star and the nearest world), and
`ship spacedock in 17 0.255` flies her in, to 0.255 of a diameter from the middle, in 17 s. The doors open for her as for any
ship that comes near. The station's turning is held from the first of these on.

**Beginning in the dock.** A game begins moored in the nearest Spacedock, and the log says "Beginning in bay 3 of Starbase 11".
It does not when it is run by a script (`-SlonkScript=`) or shows a seed (`-SlonkProbeSeed=`, `-SlonkAlienProbeSeed=`,
`-SlonkYard=`), for these put things before the ship where the level has her; nor in a level played from the editor's camera.
`-SlonkStart=dock` and `-SlonkStart=open` say it outright. `Slonk.Vessel.DockPilot.*` fly her in and out of every bay of a
small and a large Spacedock, against the walls themselves, from twelve places about it, and through eighteen meetings with the
bay's own ship; `TurnsBack` calls her in again from ten places on her way out, and `SecondThoughts` belays and changes every order; `Gauge` holds the measures in `Spacedock.h` to the walls, and `Lens` the camera. What the officers and the crew make of it is in `Officers`, `SameHand`,
`AnotherHand` and `Odds`, `TwoDocks` sends her from one dock to another and elsewhere, and there is
`Slonk.Crew.DoorRuns`.

**Lightning close by.** In a storm over the camera (a thunderstorm's, an ash plume's, an ion storm's, now and then a dust
storm's) flashes come within 12 km on the world's own seconds: a bolt to the ground drawn from the cloud's base
(M_LightningBolt over cylinders, built by `tools/planet_materials/lightning_material.py`, three pixels wide at least),
its light on the land (a point light, no shadows), the cloud's base lit from within about each flash (through M_PP_Fog).
`slonk.Weather.Lightning` (1; 0 none) switches it. `ship weather flash [km] [degrees] [ground|cloud]` makes a flash now
that far off, that many degrees right of the camera's heading (in any sky, for filming); `ship weather goto storm 25
across night` finds a thunderstorm on the night side. A flash lasts a few frames: film it with `r.DumpingMovie 12`.

**Splashes.** Rain still falling on standing water (the sea, lakes and rivers, and the puddles of wet ground) rings it
where its drops land, within some 30 m of the camera, and dimples it past that as far as the wet ground is drawn, so it
mirrors less sharply (the terrain material's RainRate, the liquid reaching the ground in mm an hour, from
UPlanetPrecipComponent): a jet where each drop struck, then rings spreading to 11 cm, the more the harder it rains (all
the cells of their lattice struck from 6 mm an hour). Under an overcast sky they show as a fine stir on the water about
the camera rather than as crisp rings: there is little in the sky for them to mirror. On foot (`terrain goto river 40`,
`stand`, `beam down`, `person look 0 -25`) with `slonk.Weather.Precip 0` (no drops in the way; what falls is still
reckoned) and `slonk.Weather.PrecipForce 2` against `0`; the world-normal view (`viewmode visualizebuffer`,
`r.BufferVisualizationTarget WorldNormal`) shows the rings themselves.

**Auroras from the ground.** From inside the top of the auroras' layer (from the ground under them, or a craft among them)
the aurora mesh wears M_PlanetAuroraSky (`tools/planet_materials/aurora_sky_material.py` over `unreal/Shaders/Aurora.ush`)
in place of M_PlanetAurora: the same ovals, traced along the field, their arcs drawn as thin curtains carrying the arcs'
power (folded, curled, combed into rays that meet overhead at the magnetic zenith), fogged by the volumetric clouds in
front of them. `slonk.Aurora.SkyGain` (1) sets how bright they are from there beside the view from orbit. `ship aurora
ground [km] [pole|along|equator] [m] [cloudy]` sets the ship on the night side that far toward the equator from the
oval's middle near magnetic midnight (150 km: its curtains hang toward the pole; 0: under them), m up (30), looking
toward the pole, along the oval or away, where the sky is clearest (cloudy: nearest half covered); then `camera orbit 0
25 0.3` looks up at them, `camera orbit 0 75 0.3` overhead. `ship aurora storm` brightens them. With curtains across
most of the view they cost 0.47 ms of the GPU at 1600x900 (the same place on and off twice); away from the ovals, or by
day, a pixel gives up after three points.

**Storms off a star.** A star flares by its kind, and the strongest flares throw off a cloud of its plasma that crosses to its
worlds in hours or days (`SpaceWeather.h`: a pure function of the star's rolls and the ship's calendar, the crew's hours).
While it is on a world its ovals lie nearer the equator, broader and brighter. Their arcs break up and the band
between them fills (`SlonkAuroraStormAt` in Aurora.ush, for both materials, and nothing of it without a storm): more arcs that
come and go, green toward the pole and red toward the equator, a surge toward the pole round midnight, and a faint glow over
the cap about the pole with two thin arcs across it (`ship jump 2 70 night` looks down on that). `ship aurora cme [0..1] [hours]` sends one of
that strength, its front there in so many hours (two hours ago if not said; under 0 for one that has come), and `ship aurora`
lists what is on the world and on its way. (A mission's storm on the same world takes its place again.) `ship aurora goto 26000 40`, then `ship aurora cme 0.5 -3` and `ship aurora cme 1
-3`, shows the ovals come down; `ship aurora ground 700 pole 30` stands where they are seen only then. The star throws the
cloud off to be seen, the science station says so and when it gets there, and the scanner has it among the star's facts and
the world's. Tests: `Slonk.Aurora.Flares`, `Slonk.Aurora.Storm`. The mission is in docs/missions-design.md (11);
`slonk.Storm.Case` picks its case and `ship mission dev starstorm` raises it at a world with people on it here.
To see a city lose its power: `ship people modern`, `ship terrain goto city 110` where it is night, `slonk.Storm.Case 16`, `ship
mission dev starstorm` and its last order (let it come): windows, street lamps and their light on the walls go down together
(`LampsLit` in M_PlanetTerrain and M_Building, 1 unless a storm or the ship has put them out), and only the red lamps on the
roofs burn on.

**Cities burned to glass.** One empty world in eight, at the furthest (one in twenty of ice), was somebody's: a modern or a starfaring people, two
hundred years gone or ten thousand (`SlonkCivs::Perish`; none at strangeness 0, and only where their kind could have lived).
Their cities are laid out as they would have been and then burned (PlanetCities.cpp's `Burn`): nothing on the glass, which lies
to one side of each city's heart, stumps and heaps about it with the frames of towers among them, husks leaning from it further
out, and at the edge most of what there was with its windows out. One town in two only burned. No lamp or window is lit, nobody
has planted a tree, and no colony is founded there. The ground is burned by the same numbers (`SlonkBlast` and
`SlonkBurnedGround` in Streets.ush, `Glassed` in M_PlanetTerrain, `Ruin` in M_Building), and sinks under the grass toward the
town's edge. `ship people modern gone` (and `hex`, `stacked` and the rest) makes the nearest world one; `ship terrain goto city
300`. Low over the glass it costs the GPU 1 ms more than open land in the same place (1600x900). Test: `Slonk.Cities.Glassed`.
The mission about one is in docs/missions-design.md (12): it is raised when the ship comes into a system that has one, and
`ship mission dev inquest` raises it for the nearest. `slonk.Inquest.Case` picks what burned the next one and what their last
record says (cause times 4 and which of four: 0 a war, 4 from outside, 8 by their own hand, 12 an accident, 16 taken; -1 the world's own).
`ship crew time 10` brings the salvager, and `ship crew time 72` after it the word of whether the report was right. Tests: `Slonk.Missions.InquestRules` and `Slonk.Missions.Inquest`.
What wakes over one afterwards is section 13 there: `ship mission dev sentry` raises it for the nearest burned world, and
`slonk.Sentry.Case` picks what the next one is for and how it was made (0 a gun, 100 a gate, 200 a guard, and 0 to 69 added to
it: what it goes by is put in the log; -1 the world's own). It comes to the ship when she is at rest over the world. Tests:
`Slonk.Missions.SentryRules` and `Slonk.Missions.Sentry`.
Those who got away from one are section 14: `ship mission dev ark` opens the book of the nearest burned world, and `slonk.Ark.Cause`
picks what burned it (0 a war, 1 from outside, 2 their own hands, 3 an accident; -1 the world's own). Which star they are at is on
the board to be read off, and in the log where the cause was picked (`ship mission act 1` lays their sky over the chart, `ship mission act 3` works it out in a day); `ship nav
target` and `ship jump` go there, and she comes off the bow when the ship is at rest and not low. Tests: `Slonk.Missions.ArkRules`
and `Slonk.Missions.Ark`.
Who burned one is section 15: `ship mission dev hand` opens the drawer of calendars of the nearest burned world, and `slonk.Hand.Kept`
picks how they keep the night (0 as a feast, 1 hidden, 2 mourned, 3 as a victory; 4 for a world that was taken, and burned by none of
them; -1 the world's own). Whose it was is in the log where that was picked. `ship mission act 1` puts the calendars in our own years,
`ship mission act 2` works it out in a day, and the ship has to be over their world, not at warp, to find them. The first time that
anybody asks, the stars round about are looked up for who lives there, and the log has how long that took. Tests:
`Slonk.Missions.HandRules` and `Slonk.Missions.Hand`.

**A mission by itself.** `ship mission dev quiet` keeps everything that would come up by itself away for the rest of the session
(events, orders, what a new system brings), so that one mission can be played or filmed alone.

**City lights from orbit.** The glow of an electric people's towns on the ground is a few lights to a pixel from low down and
one pixel in many from orbit: it strengthens as the camera climbs from 30 km, as the 0.55 power of the height, to
`slonk.Planet.OrbitLights` times (16; 1 for none of it). `ship people modern`, then `ship jump 2 20 night`.

**A giant's face.** A gas or ice giant's deck wears M_GiantFace (`tools/planet_materials/giant_face_material.py` over
`unreal/Shaders/Giant.ush`) in place of the painted deck, its bands its own before its weather map is made and its
storms and ovals fading in with the map (over its first two seconds): its zones and belts where the
map's are (the map read in the cloud shell's frame and carried on as the shell carries it), each band its own width,
tint and depth, the edges scalloped, turbulence drawn out along the jets and filaments along them, the map's ovals and
thunderstorms white in the belts, the poles darker; detail of its own down to a few km (the engine's cloud volume, its
mips fading what a pixel cannot hold), drifting in the shell's two phases (the bands' edges' low warp in two of its
own, ten times as long-lived, so a time-lapse does not melt them); the rings' shadow; the storms' lightning on
the night side. The shell over it then draws nothing but is still the debug views' (`ship weather show`).
`slonk.Giant.Face` (1; 0 the painted deck and the shell's clouds as before) compares them; `slonk.Giant.Albedo` (0.3,
the brightest the face gives back: a real giant's half would sit in the tone curve's shoulder at the exposure the game
is filmed at), `slonk.Giant.Contrast` (1, the belts' depth), `slonk.Giant.Stretch` (4, how long the turbulence is
drawn out along the parallels), `slonk.Giant.Warp` (2.5) and `slonk.Giant.Filaments` (1) tune it live. With the deck
filling the view (1.1 radii) a frame takes 4.3 ms of the GPU at 1600x900 with the face, 11.1 ms with the painted deck
and the shell's clouds (the same place, twice each way). `ship spawnplanet gasgiant|icegiant` then `ship jump 3.2 12
sun`, `jump 1.3 12 sun` and `jump 1.1 12 sun` look at it from far to close.

**A giant's decks by depth.** The face stands on decks of its own height (`slonk.Giant.Relief`, 40 km from the deck's
datum to the highest tops; 0 flat): a belt's lower, darker cloud, its deepest holes darkest; a zone's higher tops; the
map's ovals as domes and its thunderstorms as towers over them. Its slope lights it as the sun falls on it (the normal
from the height's slope over the screen, taken from the detail the volume is magnified in, so it is smooth), and where
the sun is low (under 30 degrees) the storms' towers shadow the decks beside them, some 300 km long with the sun 6
degrees up. They cost nothing measurable. `slonk.Giant.Debug` shows the parts: 1 the height, 2 the shadow (red) over
it, 3 the normal's tilt (exaggerated twenty times). `ship jump <radii> <degrees> low [sun's height]` sets the ship over
the day side where the sun stands that many degrees up (8; as close as 1.01 radii), to see them: `jump 1.1 10 low 8`
then `camera orbit 0 8 0.3`. The night side's lightning flashes in fewer of the storms' cells, each lighting the cloud
it is in, and the shell over the face is hidden (shown again for `ship weather show`).

**A giant's decks inside.** From 5000 km down (at full density from `slonk.Giant.DeckRangeKm`, 3000, thinning to the
face over `slonk.Giant.DeckFadeKm`, 2000, above it) a giant wearing its face draws its decks in depth with a density of our own (M_GiantDecks on the engine's volumetric cloud layer; `unreal/Shaders/GiantDecks.ush`,
`tools/planet_materials/giant_decks_material.py`): from 7 bar to 0.3 over the deck's datum, a column's top deck tops out
at the face's own height in the face's own colour (so from above the decks are the face), under a zone's top deck the
belts' deck at its own depth, the water clouds deepest and broken, the thunderstorms rising from them to their tops;
the face's turbulence heaping and thinning them, the cloud volume's puffs over it, drawn out along the jets; a zone's
tops heaped into convection cells a few hundred km across (domes and the troughs between them); the storms' anvils
spreading flat over their reach where its storms are dense; a thin high haze over all; a finer erosion within some 100 km of the camera; their
shadows marched toward the sun. Over the top deck of the column the camera is in, the sun's cloud shadow map is left
off (it keeps one slab a texel and smears its edge beyond its reach, and so shadowed the ship over a belt and the face
past the decks as if under every deck: a dark band along the horizon); under that deck or an anvil it shades the ship
(`APlanetBody::GiantSunShadowAt`: the column's top as the decks draw it, continuous across a band's edge, a zone's
domes over its mean top, the ovals, the towers and the anvils' reach from the map's mip 3; eased over a third of a
second). A band's depth and tints are drawn from an integer hash of its index and the face's seed (`SlonkGiantHash`),
which the CPU repeats bit for bit (`GiantBandHash`), so the column it works out is the one the decks draw. From over
the decks the layer marches a view ray out to where they thin out to the face (`APlanetBody::GiantDeckTraceKm`;
`slonk.Giant.DeckTrace` 0 the 400 km it marches among them, wherever the camera is), at the same cost, and the decks
thin out short of where it stops, so they never end along a line. They are drawn most of the way to the horizon (`APlanetBody::GiantDeckReachKm`) and
thin out before it, so the limb is the face's. They lie in the rings' shadow as the face does. Their lightning lights
the decks within `slonk.Giant.DeckFlashKm` (150) of each flash, glowing over some 0.45 s (`SlonkVolumeFlashOn`), as an
Earth-like world's does.
The face's detail round the camera is drawn into a deck map every other frame (M_GiantDeckMap, M_GiantFlashMap) that the
march reads. Among them snow falls from each column's own top deck (a zone's ammonia, a belt's tan) and from the belts'
deck under a zone's, a downpour and hail in a thunderstorm (`UPlanetPrecipComponent`, `SlonkPrecip::GiantPrecipFor`,
the column worked out as the decks draw it: `APlanetBody::GiantColumnAt`), and lightning flashes close by within the
storms, all within the cloud, lighting the cloud about the ship. `ship weather goto <zone|belt|storm> [km over the
deck's datum, 60] [the sun's height, 30] [along|across|down|up]` puts the ship among them, deep in a band as the decks
draw it (`weather here` says the column, how deep in the decks the ship is and what falls). `slonk.Giant.Decks`
(1; 0 the engine's cloud material), `slonk.Giant.DeckDensity` (1: some five optical depths through a zone's top deck),
`slonk.Giant.DeckAlbedo` (0.3: from 3000 km up the decks give back what the face does, in its colours),
`slonk.Giant.DeckColour` (1), `slonk.Giant.DeckPuffs` (1), `slonk.Giant.DeckCells` (1), `slonk.Giant.DeckAnvils` (1),
`slonk.Giant.DeckShear` (1), `slonk.Giant.DeckLight` (1), `slonk.Giant.DeckMap` (1024 texels a side) and
`slonk.Giant.DeckMapEvery` (2 frames) tune them; among them the ship's camera opens up by `slonk.Giant.DeckAdapt`
(1.3 stops). They cost about 1.2 ms of the GPU at 1600x900 over the face alone at 3000 km and about 1.0 over the
engine's layer at 160 km.

**A world's clouds in depth.** Any other world with weather (not a giant) draws its clouds in depth with a density of
our own (M_WorldClouds on the engine's volumetric cloud layer; `unreal/Shaders/WorldClouds.ush`,
`tools/planet_materials/world_clouds_material.py`), laid out as its cloud shell lays its clouds out, so it takes over from
the shell from 4000 km down (at full density from `slonk.Clouds.RangeKm`, 2500, thinning to the shell over
`slonk.Clouds.FadeKm`, 1500, above it; as its weather map comes in, the engine's layer thins out over the first half of
the map's fade-in and ours comes in over the second, the layer's material changed where there is none of either), out
toward the horizon, the shell coming in beyond them over the band they thin
out in (`APlanetBody::WorldCloudShellBandKm`; the shell's LayerReachKm and LayerFadeKm). The shell's field round the camera
(its masses and cells, its detail averaged along the wind, its cirrus: cloud_storms.py's CODE, `SlonkWorldFieldAt`, change
the two together) is drawn into maps: the costly detail, with the cirrus's noise and the storm, into a detail map (512
texels a side, `slonk.Clouds.DetailMap`), then the field, cirrus and type into the cloud map (1024, `slonk.Clouds.Map`).
Between drawings the layer carries the maps on with the wind itself (it reads them where they had the field when drawn,
turned back about the pole by the wind's travel since at each latitude: `SlonkWorldCarried`, `MapCarry` and
`DetailCarry`, each from its own map's drawing), so they are
drawn again only at once when the camera has moved a twentieth of their reach, the reach has changed or a new map has
come in, every `slonk.Clouds.MapEvery` frames (2) while a weather map fades in, when one of the detail's phases is born
anew, and otherwise every 16 frames (about where the camera is then, if it has moved; over a still camera the detail map
one frame and the cloud map the next). Close up, where the weather map's texels (some 20 km on an Earth) are wider than
the cloud map's, the field reads the weather map smoothly (a cubic B-spline), so a cyclone's eye and the clouds' edges no
longer follow its squares. The flash map (512 texels a side) is drawn on any world whose storms carry lightning (the
style's, whether a storm is in view or not), and a flash lights
the cloud within `slonk.Clouds.FlashKm` (60) of it, glowing over some 0.45 s from when the shell's flashes (a main stroke
over a quarter of a second rising over its first half, a second after it: `SlonkVolumeFlashOn`). The shell's flashes, a
lattice cell of some 200 km across, flicker frame by frame over a twentieth of their cycle: in depth they lit a third of
the view at once from 60 km up, and the cloud renderer, which traces a quarter of its pixels each frame and keeps the
rest from the frames before, showed its tracing pattern over them as a grid of dots, and over a flash at night as
stripes. A flash close by is eased in and out over some 50 ms (`APlanetBody::EaseNearGlow`). A storm cell's flashes come
one a cycle, at a moment, a strength and a place of their own each time (`SlonkCellFlash`), and their glow, near or far, is
broken by the cloud it is seen through, bright in its thin parts and dim in its lumps, and yellowed by the air between: seen
from the ground a cell beyond the horizon had been a smooth white bar along the sky, the same every two seconds. `weather goto <tropical|low>
[km] [degrees] [night]` (night anywhere after the kind) looks down on a storm on the night side, `weather goto ringshadow [km] [degrees]` where the rings' shadow lies on the day side
(none on the worlds spawned for tests: they have no tilt, the sun always in the rings' plane). In depth each column stands as the map's type has it: heaped (cumulus, the columns whose ranks at the
layer's base stand over 1 less the shell's cover, so from above exactly that share of them is cloud: by the puff's
value, which is not uniform, a shell's 0.3 had some 12% of the columns and its 0.7 some 90%), each domed and no taller than
goes with its width (`SlonkHeapRise`, `SlonkHeapMost`: by the field alone the smallest stood as pillars, a few hundred
metres across and two or three km high; a sheet's scraps the same), its thinnest columns broken into puffs with clear air
between them (`SlonkHeapThin`), its sides and top cleft between billows a km or so across where the finer puffs in depth are
thin, the clefts a little darker (by its column's one height alone a big heap was as smooth as a haystack; near enough only,
as those puffs are), and a broken sheet's scraps domed as heaps are (`SlonkSheetRise`: level, the sheet's share of
a small cloud stood over its round top as a pale upright box), or a deck (stratus, nimbostratus in a
mass) whose top rises and falls with the shell's streaks, with domes of convection where the field is strongest; the
storms' towers to the layer's top with their anvils (thunder and ion storms), a storm's veil low down (its cover), the
cirrus high over all drawn out along the wind; tinted, glowing and lit by lightning (a flash map, M_WorldFlashMap, the
shell's own cells) as the shell's storms are, and in the rings' shadow as the shell is. The shell's storms are drawn where
its clouds are, beyond the layer too, and it is opaque where its deck is as the layer takes over (ShellOpacityScale).
Once they are drawn, the cover the ground's shade and what falls on it read is the shell's, which they follow
(`SlonkWeather::ShellCoverOf`), and a storm's veil shades the ground under it (`APlanetBody::CloudShadeAt`). Deep in the
cloud (from 200 m under a column's top to 2 km) its light is brought from the sun's colour at the shell's height to its
own brightness, as the sky's blue light scattered in over the top does to a real overcast; under a deck the fog's veil is
lit the same way (`Fog.ush`: the sun's brightness, the star's tint and the clouds', not the low air's). (From under a deck
the sky was tan, the sun's light through the low air alone; it is grey now under a sun-like star, and the tops seen from
above keep their colour.) They are lit as the shell is, at its height:
the sun's light at each sample has the sky's haze between there and the shell's height taken back off (`SlonkSunGain`,
from the sky's own coefficients), and the light's cloud scattered luminance is `slonk.Clouds.LightScale` (1.93) while
they are drawn, their albedo `slonk.Clouds.Albedo` (0.7, which leaves room for that gain before a colour clips); their phase and multiple scattering are `slonk.Clouds.PhaseG`/`PhaseG2`/`PhaseBlend` and
`slonk.Clouds.MSContribution`/`MSOcclusion`/`MSEccentricity` (calibrated against the shell over a low's deck from 2000 km:
within a few levels of sRGB). A conservative density lets the renderer skip the air over them, and a sample is worked
out only as far as what it may hold needs (its puffs only where a heap, a deck, a tower, the veil or an anvil may be).
They cost about 0.45 ms of the GPU at 1600x900 over the shell alone at 2500 km and about as much as the engine's layer
at 900 and 250 km, at the game's usual clock (60 times) and at real time alike, the maps carried on between drawings.
(Drawn as the field moved, at 60 times they cost twice that at 2500 km and 0.4 to 0.5 ms over the engine's layer lower
down.) The anvils' reach is read smoothly from the map's mip 3 (`SlonkWorldReach`). The sun's cloud shadow map reaches
`slonk.Clouds.ShadowKmPerKm` (5) times the camera's height round it over them, from 150 km to `slonk.Clouds.ShadowKmMax`
(400), so its edge, where its texels smear, stays out of the view from a few tens of km up (at 1000 km it shaded the ship
and the ground in the clouds' gaps). Everywhere the clouds' shadow on the ground, the ship and the air fades out between
50 and 250 km up by the light's cloud shadow strengths on surfaces and on the atmosphere (`CloudShadowOnSurfaceStrength`,
`CloudShadowOnAtmosphereStrength`; its cloud shadow strength scales the optical depth the map keeps, so under a thick deck
it hardly faded, and at 0 the map is not drawn: as the fade it was nearly a switch at 250 km), a giant's shadow switch
eases the same way.
The air's goes sooner, as she climbs from a quarter of the way up the style's clouds to their tops
(`APlanetBody::CloudShadeOnAir`, `Slonk.Weather.ShadeOnAir`): from there hundreds of km of air are in view and the map's
last texels, carried on past its edge, laid a dark wedge up the sky from any cloud that stood on it.
Inside a cyclone's eye from 60 km the map's one slab a texel still lights the sea in blocks and throws shafts through the
air: the engine's map. `slonk.Clouds.Ours` (1; 0 the engine's cloud material), `slonk.Clouds.Density`, `Albedo`,
`Colour`, `Puffs`, `Storms`, `Cirrus`, `Near`, `NoiseKm`, `Light` and `MapEvery` tune them.

**The clouds' organisation.** Where the weather has the air for it, the columns of a world's clouds in depth organise as
they do over an Earth's oceans: closed cells in a marine deck over a cool sea, open cells in heaped cold air over the sea
(a gate as the others are, whole once the wind turns some 12 degrees toward the equator in mid-latitudes or where the
water is some six hundredths of the liquid's range warmer than the ground upwind (some 6 degrees for water), air off ice,
colder land or colder water; it reads the wind's
direction and the warmth upwind, not how strong the outbreak is: as a lean, under the cover's cascade they spread over
every broken heaped sea),
and streets in a wind of air colder than the sea under it (off a cold coast or ice, not any coast) or over sunlit land,
clear of frost (`unreal/Shaders/CloudOrg.ush`). An
organisation map (M_WorldOrgMap, the cloud map's size and layout) is drawn with the cloud map and carried with it. Each
regime is as strong as the least of its conditions, eased to whole where they hold 0.6 of the way:

- the map's field, cirrus, type and storm;
- the wind;
- the ground layer's land share and warmth, which Generate writes into its B and A (the warmth as 0.2 + 0.8 of it, so
  as far as a quarter of the way under freezing reads: the cold of air off ice or snow).

A cool sea's deck is a ground layer whose air sinks over water cooler than some 0.12 of the way from the solvent's
freezing point to its boiling, fading out by 0.22. (Generate's own cool test passes nearly every sea, and closed cells came out in a tropical
cyclone's bands.) The CPU has the same regimes from the weather's maps (`SlonkWeather::OrgRegimes`,
`APlanetBody::OrgRegimesAt`: change the two together; test `Slonk.Clouds.OrgRegimes`). `weather goto
<closed|open|streets> [km] [degrees]` (400 km and 20 degrees) looks down on where the day side has the most of one.

The pattern takes the place of the column puffs' rank, not their value. A column's rank is blended with the pattern's
(each uniform) into a rank that is uniform again (`SlonkEqBlend`, the exact distribution of their weighted sum), then
read back through the puffs' own quantiles (`SLONK_PUFF_Q` at the ranks `SLONK_PUFF_U`, k/16 and finer toward the ends,
measured in game with `slonk.Clouds.OrgDebug 3` and then `slonk.Clouds.OrgDump`; straight from the 1/16 quantile to the
0.1% one, the tails held too many columns, and a cover of 0.1 came back some 2.5 times what it was). So the share of
columns over the shell's cover is kept, and with it the cover the layer agrees with the shell on. The pattern takes at
most 0.7 of the rank: at that weight the cells and rows read plainly with their edges still ragged with the puffs. The
columns' heights go halfway to their own puffs, so the tops keep their texture. Through the detail's crossfade a
column's puff, organised or not, is the two phases' raw puffs averaged and taken back out to one phase's spread about
the puff's mean (`SlonkPuffCross`), so the cover holds as the phases trade places: within 0.0024 over a puff with the
measured spread (kept about 0.5, the saturated puffs drifted it by up to 1.4%; ranking each phase and blending the ranks
exactly held it to the bit but cost 0.05 to 0.1 ms). `tools/planet_materials/cloud_org_lab.py` checks:

- the blend's uniformity and the cover kept, exactly and through the shader's table over a puff with a Gaussian's tails,
  and through the crossfade;
- the streets' smoothness across their lattice;
- the cells' size and how fast a closed cell's rank grows from its rim;

and it writes masks of each pattern.

Most of a deck is under a cover of 1, where every column is cloud, so there only the closed cells can show, in their
depth:

- each cell's rims are thinned, the heaps and the deck alike and their extinction with them (`slonk.Clouds.OrgRim`, 0.9),
  so the sea shows faint through them;
- the rims reach to a rank of `slonk.Clouds.OrgRimWidth` (0.25), whole to 0.3 of that. The rank is some 0.04 where two
  cells meet (each cell's own brightness is blended into it) and reaches 0.25 some a twentieth of the lattice out, some
  2 km on an Earth;
- the rims are lowered by 0.3, and the middles thickened so a deck at full cover keeps its mean extinction (heaps,
  which the pattern places too, stand more in the middles and come out a little denser). The rim is worked out at the
  map's four texels about each sample (gathered at their shared corner) and blended as its filter blends them (from
  the filtered rank instead, which filled in each rim's dip where the rims were a texel or two across, the deck had
  come out 2 to 9% more opaque than unorganised);
- the deck is thinner and as much denser (`slonk.Clouds.OrgThin`, 0.6), without domes.

From 380 km under a low sun, a cool sea's deck shows its cells plainly; under a high sun over a thick deck, faintly. Its
brightness is not kept where its rims open, though its cover is. Open cells and streets show where the cover is partial:
under the cover's cascade, at a field's edges and over broken heaped fields (streets over land plainly). A world whose
style keeps a deck (an ocean world's) has its masses whole sheets with sharp edges, and so seldom open cells.

The cells' lattice points are pushed about by the cloud volume's smooth noise, so the rims wander. Sizes come from the
layer's depth (the style's cloud base as rolled, before its lift over the land, plus 0.3 km: the layer's bottom at sea
level, on an Earth 1.5 to 2.5 km, some twice its marine boundary layer's depth; the lift, the uplands' height, raises the
whole layer some 1.3 to 1.7 km on an Earth and sized the cells some 40 km and the open ones some 70 before). A Poisson lattice cuts the sphere into cells 0.74 of its spacing, so:

- closed cells' lattice is 16 times the depth (20 to 60 km), the cells some 12 times it across: on an Earth 21 to 33 km,
  some 27 times its marine boundary layer's depth (the lattice some 37), near the 30 to 40 satellites find (the research
  read the depth here as the boundary layer's and had the cells two or three times too narrow);
- open cells' lattice is 1.7 times that (a cold outbreak's layer deeper);
- rows lie 2.5 times the depth apart (3 to 10 km).

`slonk.Clouds.OrgCellKm`, `OrgOpenKm` and `OrgStreetKm` set them. The streets' kernels lie eight to a cell of a lattice
3.4 times the rows' spacing, each reaching under a cell along any axis, so the 27 cells searched hold every kernel that
reaches a point and the rows run on across the lattice's planes. (With four to a cell, one point in some 800 had none.)

The patterns are drawn only where both the map and the view resolve them, and are gated:

- off over `slonk.Clouds.OrgTopKm` (2500, fading over its last 40%);
- short of the shell's band, and over the far stretch of a view ray where the layer thins out (its shadow rays too);
- wherever `slonk.Clouds.Organise` is 0.

They cost at most some 0.065 ms of the GPU on the median frame at 250 to 2500 km, at clock 1 and 60, and some 0.1 to
0.23 ms more on the frames that draw the maps (1600x900, on and off within one run, measured on the final shaders: the
streets' eight kernels a cell, the rims at four texels). With it on and off, each ninth of the view kept its brightness
within 0.3% at four places from 300 to 900 km. Over a cool sea's deck at 380 km, where the closed cells' weight has a
median of 0.7, the view was 1.1% darker, the ninths to 2%: their rims opened (both measured before the rims were taken
at four texels). `slonk.Clouds.OrgDebug` shows:

- 1: the closed cells' share and the pattern's hold;
- 2: the pattern's rank;
- 4: the ground as the organisation reads it;
- 5, 6, 7: one regime everywhere;
- 17: closed cells everywhere, as the clouds read them.

Modes 8 to 16 have the map hold one regime's conditions or weights for `slonk.Clouds.OrgDump` (8 the closed cells' deck
type, cover and cool sea's deck or quiet cool sheet; 13 the wind, the cold air fresh over the sea and the heat over land,
the streets'). It logs each channel's spread, each texel weighed by the ground it covers, over all of it and over where
it is above 0.01, and the puff's table only from a map drawn in mode 3 (a mode reaches the map at its next drawing, some
17 frames at the most). The map holds 0 where the cover is under 0.1, where no regime organises, so that second spread
leaves out both the empty texels and those where the condition or weight itself is 0. In modes 3, 4, 8 to 16 and 18 the
clouds are drawn unorganised: the map holds no pattern.

`slonk.Clouds.DetailDebug 1` has the detail map hold one phase of the shell's detail as it is, before its stretch (its
two octaves and the wind's speed), and `slonk.Clouds.OrgDebug 18` copies the detail map into the organisation map, where
`slonk.Clouds.OrgDump` logs the detail's octaves' means, spreads and correlation and the combined detail's (0.6 and 0.4
of them) mean, spread and deciles, by the detail map's footprint and by the wind. Over an Earth-like world and an ocean
world from 300, 900 and 2400 km (2026-12-13): octave 1 has a mean of 0.535 and a spread of 0.105, octave 2 0.451 and
0.085, uncorrelated; combined, a mean of 0.50 and a spread of 0.073, its deciles a Gaussian's within 0.02, the spread
0.086 in winds under 0.3 and 0.067 over 0.6 (the stronger the wind, the longer the streaks it is averaged along). The
phases are summed about 0.45 (cloud_storms.py and WorldClouds.ush), so midway through a crossfade octave 1's sum rises
by some 0.035 and the field by some 0.07: the shell's cover rises and falls with each phase's life.

**The cover's cascade.** `slonk.Clouds.Cover` (1, on; 0 the shell's own field as before, to compare) has the shell, the
clouds in depth and the CPU's readers share one cover (`unreal/Shaders/CloudCover.ush`, `SlonkWeather::CloudCoverOf`):
the sky is cloud where the shell's own field (its masses, cells and deck, saturating deep in a mass so its cells and its
detail still break a low's deck), its detail at its own strength (measured: `slonk.Clouds.DetailDebug`) and the columns
of the clouds in depth (a spread of their own) stand over a bias. The shell draws the field and the detail and gives
each place the share of its columns that are cloud, `Phi(S / sigma)`; the clouds in depth draw the columns themselves
(by rank, so their share is that cover); the CPU has the mean over the detail. So a large gap is clear in all three, a
deck solid, and where the field stands about the bias the small clouds the shell cannot draw show on it as their share.
The bias is set for each world from its weather map so it keeps the shell's own mean cover, over its detail and the
detail's crossfade, whose 0.45 centring had raised the old shell's cover midway (`SlonkWeather::CoverBiasFor`, logged
as it is worked out, once a world and again when a knob it depends on changes: some 8000 texels, what does not
depend on the bias worked out once and the search reading only Phi). A column is cloud, and how
much, by a ramp across the threshold as wide as the cover leaves room for (to 0.3), heaps and sheets alike, so a whole
cover is solid and the columns' mean is the cover (from the threshold up alone, a fifth of a whole heaped mass's columns
were thinned and it showed the sea through in flecks). The cloud map holds the cover as a field the old readers take (`smoothstep(0, 1, e)` is the
cover; past a whole cover the field grows as before). Each octave of the detail, and the cirrus's noise, is summed through a
crossfade about its own mean, as measured, so the cover and the cirrus no longer rise and fall with the detail's phases.
The CPU reads the wind's speed where the weather map was carried from (the detail narrows in a strong wind), and its
field for the organisation is the cloud map's averaged over the detail (seven Gauss-Hermite points). Its knobs:
`slonk.Clouds.CoverHeapSpread` (0.12) and `CoverSheetSpread` (0.05), the columns' spread in the field's units for heaped
cloud and for sheets (the old edge of cloud some 0.06: larger, more partial cover in small clouds); `CoverHeapDetail` and
`CoverSheetDetail` (1, the detail's strength); `CoverStormSheet` (1, a thunderstorm as a sheet; a dust, ash or ion storm
never); `CoverKappa` (1, a
deck's height past full); `CoverFill` (1, the shell's small clouds at their share, under 1 fainter); `CoverBias` (under 0:
set per world). Over an Earth-like map at three coverages (`Slonk.Clouds.Cover.Mean`, per pixel of the shell under eight
draws of its detail at four points of its crossfade), the mean cover is kept within 0.005, some twice as many pixels are
partly cloudy (20 to 26%, from 11 to 13%) and 81 to 94% of the old clear sky stays nearly clear. In captures a low's breaks are where they were, its edges and heaped fields go partial, and streets show over
land. It costs the GPU within the runs' noise (within 0.04 ms on the median frame, at most some 0.07 on the 95th, at
250 to 2500 km, clock 1 and 60). Tests: `Slonk.Clouds.Cover.Phi`, `Fold` (the shell's cover averaged over the detail is the
CPU's mean: 0.015 at the worst, the test allows 0.02), `Field` (the cloud map's field holds its cover; the CPU's is its
mean over the detail, within 0.009), `Mean`. Readers: the ground's shade (`CloudShadeAt`, which now lays the map's type back
over its ground too), `SkyOver` and `OrgRegimesAt` take the cascade's cover where it is on.

**A deck world's deck in layers.** `slonk.Clouds.DeckLayers` (1; 0 the heaps and the deck an Earth's have) draws a deck
world's clouds in depth (its style's deck from 0.8 to 1: a Venus's, a hazy moon's) as a Venus's deck is layered
(`SlonkDeckLayers` in `WorldClouds.ush`, `SlonkWeather::DeckLayerShare` its CPU twin): its lower cloud the densest (some
3.5 optical depths a km at a Venus's density, 48 to 51 km on a Venus), its middle cloud 2 a km to 57 km, its upper cloud
0.8 a km to its top at 70 km, and a haze over it to 90 km (0.03 a km): some 32 optical depths through the column, 10 of
them in the lower cloud (inside the older tabulations' 6 to 12; the middle's, the upper's and the total are this game's
choices, each layer thinner than the one under it). A Venus's, where one cell reaches from its equator to its poles, sinks
by 8 km of its 22 from 50 degrees to 80 (Venus's tops fall from 72 km to 64), and its column is deeper in a collar about
75 degrees, twice the low latitudes' (`SlonkWeather::DeckLayerFrame`; Titov et al.); a hazy moon's stays level. The
shell's streaks churn it by some 40% either way about their mean and the puffs in depth by 25%. Over the layers' top the
haze alone is drawn cheaply, without the columns' puffs or the organisation. A deck far over its world's highest peaks
(three times their height) is no longer lifted by the land: a Venus's had been raised 2.5 km. Test:
`Slonk.Weather.DeckLayers` (the fall and the collar on a one-cell Venus alone: `SlonkWeather::DeckPoles`). `weather column` logs the clouds in depth over the middle of their maps as the layer's
material has them: its parameters read back, the cloud and detail maps' texels there, an Earth's heaps' and deck's tops,
a deck world's layers' top, its haze's and its collar's factor, and the extinction up the column (its middle column's, at
its share of the cover: none where the sky is clear). (`weather goto
<tropical|low|noon> [km]` stands that far from the storm, or from the middle of the day side with noon, along the line of
sight, so 54 km at 30 degrees is some 47 km up, under a Venus's deck; the log gives the height.)

**A Venus's superrotation.** A Venus's day is rolled as other worlds' are (9 to 71 hours, so it has a day and a night to
fly through), and its deep air (a scale height of some 16 km) runs in one cell from its equator to each pole when its day
is longer than about a day of Earth's (a Venus-sized world's: some 25 hours; a smaller world's sooner). Where it does and
the sky is one deck (`FPlanetWeatherSpec::Superrotation`, the style's deck from 0.8 to 1), the deck superrotates
(`SlonkWeather::DriftAt`): some 95 m/s at the equator, lapping a Venus-sized world in some 4.5 days, as fast out to 50
degrees and a little faster about 45 (Venus's mid-latitude jet, 102 against 94 m/s), slowing to nothing over the poles.
The air under it keeps the cells' own wind, and a one-cell world under heaps keeps half its wind (some 21 m/s). Test: the
Venus case in `Slonk.Weather.Moves`.

**A deck seen from orbit.** A deck world's cover (its style's deck from 0.8 to 1: a Venus's, a hazy moon's) is whole as
the cover's cascade draws it (`CloudCover.ush`'s `SlonkCoverAt` and its CPU twins): its bias, set by its mean, had left
the detail's dips some 1% of the sky as sharp-edged brown holes to the ground, which a Venus's deck does not have. Its
weaker streaks stay as thinner cloud. The shell over a whole deck is opaque from orbit (an Earth's lets some 15% of the
ground through). Test: `Slonk.Clouds.Cover.Deck`. The shell's sphere (and the far ground's, the aurora's and the near
ground's) has each normal along its vertex (`SlonkSetSphereNormals`): recomputed from the triangles, those along the
box's twelve edges leaned into their own face, and the shell's terminator drew a line round the world at every edge,
turning with the ground. Test: `Slonk.Planet.Mesh.SphereNormals`. The shell's lightning is drawn as the clouds in depth's
is (`Flash.ush`, shared): each flash lights the cloud 60 km about it (`slonk.Clouds.FlashKm`; they were a 200 km cell and
blinked for a frame), glows some half a second, never under a pixel and a half across from afar (its light spread over
that, but never over more than a cell, as wide as a flash is drawn: dimmed for the whole of a wider spread, as they had
been once a pixel and a half spanned more than a cell, some 100 pixels across an Earth, 60 to 180 by the world's size, a
far world's flashes had come out a third as bright as their light, or less; and spread from its own size or a cell's,
the less, so a small world's flashes, wider than a cell, are not brightened), and only on the night side (`StormSun`, the sun in the shell's frame), as the clouds in depth's are too. A Venus's
thunder flashes a hundredth as often, and from over its deck some 15% as brightly (its light out through the deck; a
flash close by seen from under or in the deck is as bright as anywhere), so its night side shows a faint flash now and
then, not some thirty bright discs at once. The shell's storms fade with the hand-over by the world's own full opacity
(a deck's 1, an Earth's 0.85). Check: `spawnplanet venus 6052 day 48`, `zoom 4`, `jump 2.6 30 dusk`,
`clock 1200`: no holes, no line on the disc, and at most a flash or two on the night side.

**The view from space.** The ship's star dome is opaque and stands behind everything, and the engine draws its atmosphere
only on empty sky, so the dome draws the air itself over its stars (M_Stars: flagged as the sky, with the atmosphere's
view luminance in what it gives out; `tools/ship_materials/stars_material.py`). Without that a world has no rim of air
from orbit, by day or round its night side: it had none from the rebuilding of the stars' material, which kept the flag
and lost the luminance, until that was put into the script. (The sky light's capture sees the dome too, so where the dome
shows, at dusk, by night and high up, it has the air's light in it again.) Test: `Slonk.Sky.StarDome`.
The engine has one atmosphere: it is the world's whose air looks the deepest from the camera
(`ASlonkGameMode::AirWidth`), out to 40 of its radii, or as far as its air looks half a pixel deep (an Earth's does to
some 40, a hazy moon's to hundreds); a plain shell stands for the others'. To 14 radii only, an Earth's rim went out at
once on the way off, a pixel of it; and by the distance in radii a giant's hazy moon lost its to the giant some 6 to 9 of
its own radii off, twenty pixels of it. The other side of it: straight in from the moon, a giant has its own only from
some 2 to 4 of its radii off, so its shell's glow is about as thin as its air's rim (the style's `Falloff`), not 40 pixels
wide. The log says whose the atmosphere is ("Sky atmosphere:"). (0.12 ms of GPU at 14 radii, against the shell.) Test:
`Slonk.Sky.WhoseAir`.
Each cloud hides what is under it as far as it is thick (`CloudCover.ush`'s `SlonkCloudHides`): by how far its field
stands over the edge of cloud, from some 0.2 of it through a sheet's thin edge and 0.35 through a heap's to all of it
deep in a mass (a mass's inside is some 0.55, its streaks a spread of some 0.25 about that), more on a slant, and a deck
world's deck whole. It had been one flat white wherever there was cloud. (A deck world's thunderheads stay in its deck,
their lightning with them: their towers stood out of a Venus's smooth tops as speckled patches.) The shell draws it at
any distance; the clouds in depth take their columns' optical depth from it as the camera rises from 20 km to 200, so it
agrees with the shell where that takes over and nothing changes from in the air or under them. The cover itself, what
falls from it and the shade it gives the ground's life are as they were; the shadows it casts on the ground lighten with
it as the camera climbs, so a cloud one sees through has no black shadow under it. The storms' towers are not thinned,
nor the flashes' glow. Test: `Slonk.Clouds.Cover.Hides` (the CPU's twins of the thinning, and the shaders' text for the
same); `weather column` gives the thinning and what a whole column hides over the middle of the maps. (With
`slonk.Clouds.Cover 0`, the shell's cover from before, the shell is drawn whole as it was, the clouds in depth thinned;
with `slonk.Clouds.DeckLayers 0` a deck world's are thinned as any other's.)
The renderer draws the clouds in depth at a part of the picture's resolution, and its own way of bringing them up to it
(`r.VolumetricRenderTarget.UpsamplingMode` 4) leaves them out round anything near the camera once they are some 1500 km
off: a blocky rim of bare sea about the ship. From 600 km up (to under 500 on the way down) the game uses its smooth way,
3 (`ASlonkGameMode::ApplyCloudUpsampling`), unless it was set by hand.

**A deck's face.** A deck world's deck shows a face from orbit (`DeckFace.ush`'s `SlonkDeckFace`, shared by the shell
and the clouds in depth, near the deck's top; its CPU twin `SlonkWeather::DeckFaceAt`, its parameters
`SlonkWeather::DeckFaceParams`; `slonk.Clouds.DeckFace`, 1): Venus's ultraviolet face (an unknown absorber some 70 km up
marks it by up to some 30% at 365 nm; in visible light it is near featureless, 0 here) in the deck's own colours, dark
markings tan and bright ones whiter. A one-cell Venus: its low latitudes darker, where convection mixes the absorber up;
its mid-latitudes brighter and the brightest ring over its cold collar about 75 degrees, the polar hood flat; the dark
sideways Y, an equatorial Kelvin wave lapping 1.15 times as fast as the deck (Venus's 4-day mode) and a Rossby wave about
35 degrees 0.88 times (its 5-day mode), taking turns over some three weeks, their arms bent back as the mid-latitudes lap
faster; bright lace over the convection under the sun and after noon; streaks spiralling poleward through the
mid-latitudes. A Venus in cells (a faster day) banded, its rising branches darker; a hazy moon's summer hemisphere
brighter and a darker hood over its winter pole, its seasons fading to nothing at its equinox. Test:
`Slonk.Weather.DeckFace` (the bands' contrast, the waves' speeds, the hood, a Venus in cells, a hazy moon and its
equinox). From in or under the deck it is even, as Venus's is.

**The terminator's colour.** A world's clouds toward its terminator are lit by the sunlight that has crossed the air
and haze over their tops at the sun's slant (`Terminator.ush`'s `SlonkTerminatorT`, shared by the shell, through a node
put where its lit term took the sky's light, and the clouds in depth, the engine's own transmittance to each sample taken
back out; its CPU twin `SlonkWeather::TerminatorT`, its air `SlonkWeather::TerminatorAir`, `APlanetBody::GetTerminatorAir`;
`slonk.Clouds.Terminator`, 1, and `slonk.Clouds.TermHaze`): the gas reddening as the fourth power of the wavelength, the
haze's small droplets more gently, an Earth's ozone; relative to an overhead sun, so a world's cloud colour is its noon
colour; the tops lit past the ground's terminator till the ground, or a deck's body under its top, shades them. An Earth's
tops orange-red at the horizon (0.26, 0.20, 0.06 of noon's) and lit a little into the night; a Venus's a softer
tan-orange (0.39, 0.29, 0.14: some 40 mbar of carbon dioxide and its upper haze over its tops at 70 km); a Mars's near
grey, its dust taking the colours nearly alike, its twilight long; a hazy moon's red-brown; a lava world's deep red. The
shell's fixed sunset tint is set to its own cloud colour while it is on (it had made the warm-sky worlds' terminators
blue). Tests: `Slonk.Clouds.Terminator.Chapman` (the air mass along the ray), `.Shape` (noon kept, never brighter,
dark past the floor's shadow, falling without a step), `.Colours`. Check: a world from 2.6 radii at dusk, with
`slonk.Clouds.Terminator 0` and 1.

**Lightning after the clouds are rebuilt.** The cloud renderer traces a quarter of the clouds' pixels and rebuilds the
rest from the frames before, so a flash in the clouds in depth, which rises and fades within a few frames, showed the
tracing pattern as a grid of dots and dashes (from orbit at night; with
`r.VolumetricRenderTarget.MinimumDistanceKmToEnableReprojection 100000` it was smooth). The storms' flashes and the near
flash are now drawn after the clouds are rebuilt (`M_PP_CloudFlash`, a post-process before depth of field ahead of the
fog's; `WorldClouds.ush`'s `SlonkWorldFlashPP`; `slonk.Clouds.FlashPP`, 1, 0 the layer's own as before): along each
pixel's ray through the layer from its base to the style's clouds' top, six stretches, each giving out the flash map's
light (read with a B-spline: its texels are several km from high up) and the near flash's, and hiding what lies past it,
thinning toward the maps' edge as the layer does, the storms' flashes on the night side alone as the shell's, up to the storms' anvils' tops where towers are drawn; a stretch a
flash lights reads the clouds' own density there (`SlonkWorldCloudsAt`'s shadow path, as the renderer's own shadow rays
do: the pass takes the layer's whole parameters, `SLONK_WORLD_CLOUDS_PARAMS`, copied from it at the end of each frame's update while the pass is on), so the glow
has the clouds' puffs and the gaps between them, and one no flash lights only the cloud map's cover, which is cheap;
the layer's own flashes dark, the flash map drawn every frame. An opaque cloud glows at the shell's radiance (the engine had added the layer's
emission once per multiple-scattering octave, some 4 to 10 times the shell's). Check: a night-side thunderstorm
(`weather storms thunder`, `weather goto storm 300000 across night`, the camera turned down) frame by frame through a
flash, with `slonk.Clouds.FlashPP` 0 and 1; from under the base, `weather flash 3 30 cloud`.

**A giant's lightning after its decks are rebuilt.** Among a gas or ice giant's decks a flash lit the whole view in the
cloud renderer's blocks of two pixels, and from orbit its edge was speckled the same way. Its storms' flashes and the
flash close by are now drawn after the decks are rebuilt as well (`M_PP_GiantFlash`, built by
`giant_decks_material.py flashpp`; `GiantDecks.ush`'s `SlonkGiantFlashPP`; the same `slonk.Clouds.FlashPP`): along each
pixel's ray among the decks, as far as the layer traces it, eight steps closer together near the camera, or where the ray
passes the flash close by, five out to its glow, four through it (within two of its reach either side) and three beyond.
Each step is read at a place of its own for each pixel and frame (the temporal upscaling after the pass averages them:
read at their middles, the steps' ends drew arcs over the decks). A ray down through the decks to their bottom, from
over them or steeply (over 30 degrees) from among them, and not past the flash close by, takes sixteen steps by height
instead (from their top, or from the camera among them), as the cube of the height left, so the storms' thin water deck, where the light is,
spans several, each read at its middle (by distance, that deck fell in one long step its jitter hit or missed, and from
1500 to 4000 km a flash came out in the jitter's hatching; jittered within their middle halves, grainy; at their middles
and only twelve, in bright lines where a deck's edge crossed one). A step a flash lights reads the decks' own density
there and the lightning's shares of it (`SlonkGiantDecksAt` with Sh under 0: the layer's whole parameters,
`SLONK_GIANT_DECKS_PARAMS`, copied from it at the end of each frame's update while there is lightning), and one no flash
lights only their density as the shadow rays read it, thinned out short of the layer's trace as the layer draws them; a
pixel no flash lights along its ray is left as it is, after a cheaper first look along it that reads the flash map as
the glow does (a B-spline reaching a texel further than a bilinear read: read bilinearly there, the glow ended in a rim). The storms' flashes on the night side alone, as the face's; the decks' own flashes dark, the
flash map drawn every frame. The light is gathered as the renderer gathers a sample's, once for each order of its multiple
scattering (three with the decks' two octaves): frozen at the same moment, a frame with the pass comes out some 0.75 to
0.95 as bright as with the decks' own flashes (whose coarse steps had added the higher orders over again), and from
2500 km a flash the decks and the face both draw peaked a little under the face's (0.46 and 0.55 in linear light, before
the face took the decks' flashes; counted once, it was a quarter of it). The face's flashes are now the decks' own
(`Giant.ush`'s `SlonkGiantFlash`, which the decks' flash map draws too): `Flash.ush`'s stroke and second stroke over some
half a second, `slonk.Giant.DeckFlashKm` (150) across (`LightningSize`, in the planet's radii), never under a pixel and a
half, a far one's light spread over that as the cloud shell's, a cell lit where the storm at its own point beats its draw.
They had been a blink a twentieth of the cycle long and a whole cell across, some 1200 km on a large giant, where the
decks' were 150 km and half a second: a flash changed as the decks came in over the face. From 1.3 radii they are small
round sparks; from 3 radii and more they are too faint to see, as the shell's are (spread no wider than a cell, as wide as
a flash is drawn, so a far one is dimmed only by what it is spread over). (The decks' flash map had read the storm about
each texel, so a flash was cut along the weather map's texels and lit where the face did not.) Some 0.7 ms with a flash
close by lighting the whole view from among the decks, less as a flash lights less of it, 0.03 by day. Check: `spawnplanet gasgiant seed 3` or `icegiant`,
`weather goto storm 60 -25 across`, `weather flash 30 0 cloud` and the storms' own, frame by frame with
`slonk.Clouds.FlashPP` 0 and 1; `exec slomo 0.0001` holds a flash while the pass is switched; from over the decks,
`weather goto storm 4000 -25 down` and `1500`; the face, `jump 1.3 20 night`.

**A low sun over a giant's domes.** Over a zone's tops with the sun some 10 degrees up, seen from a little over them
(`weather goto zone 60 10 along` on a Jupiter), a band of bright specks a few pixels across stood over the convection
cells' domes, the same in every frame. Under a dome's lit top the light falls off within a km or two toward a low sun,
and the renderer's steps among the decks are some 7 km (its 57 samples over the 400 km it traces), so where a step first
landed in a dome decided its pixel; the renderer traces a pixel every fourth frame with its jitter cycling every eighth,
so a pixel kept nearly the same landing and the noise stood still. More view samples take it away; more shadow samples
do nothing (its five shadow samples a ray are not jittered at all, but they were not the cause), nor do any of its
reconstruction settings. Among a giant's decks the layer now takes `slonk.Giant.DeckSamples` (0.6) of its 96 samples a
ray with the sun 30 degrees up or more over the camera, as 1/sin of the sun's height under that, at most 2.5 times
(1.5) from some 11.5 degrees down, eased back out between 3 and 9 degrees under the horizon, and eased out over the decks
as they are (`ASlonkGameMode::UpdateSkyAtmosphere`; still 0.3 from 300 km up, as for any world). At 60 km with the sun 10 degrees up the decks cost some 1.25 ms against 0.55; with the sun high,
unchanged. A faint grain is left at 1.5 (at 3, five times the samples, it is smooth). The bright mottling and the orange
specks along an ice giant's lit limb by its terminator from 4000 km are not this: they stay just as they are at eight
times the samples there (0.3 to 2.4, the clouds 0.4 to 3.1 ms), and the face alone is dark at that limb; they are the
decks' highest tops still in the sun past the terminator, the puffs seen edgewise, and single tops catching its last,
reddened light (`spawnplanet icegiant seed 1`, `weather goto storm 4000 -25 down`). Over a terminator from above (`weather
goto zone 4000 6 down`, and `1500`) there are none. (The engine's noise volume, `VT_PerlinWorley_Balanced`, has no
mips, so a level of detail read from it does nothing; the giant's face leaves its finer octaves out itself.)

**A giant's face past its decks, hazed as the sky.** Among a giant's decks they are drawn out to the 400 km the layer
traces, and past that the face shows to its horizon, some 2900 km off from 60 km up on a Jupiter. The air's haze over it
comes from the renderer's aerial perspective volume, only 96 km deep in the distance the sky scales by 0.35, past which
everything is hazed as at its far end; and with a low sun ahead the face's own lighting is dark (a surface, it cannot
scatter forward as the decks do). So from 60 km over a belt with the sun 6 degrees up the face was a dark navy band
between the bright orange decks and the bright sky over the horizon. Among a giant's decks the volume now reaches the
face's horizon (`ASlonkGameMode::ApplyGiantHazeDepth`: `r.SkyAtmosphere.AerialPerspectiveLUT.Depth`, a tenth over the
horizon's distance as the volume takes it, eased out with `GiantDeckInside`; as it was elsewhere, and left as set from
the console), and the band is the haze over the horizon. Check: `spawnplanet gasgiant seed 3`, `weather goto belt 60 8
along`, with `r.VolumetricCloud 0` to see the face alone.

**Under a deck.** The sky light's real-time capture is taken where the light stands, and the floating origin left it
wherever the world was last shifted onto the ship: after a glide down from 120 km it saw the sky from over the deck, and
the ground and the ship under the deck were near black under a bright base. It is kept on the view, within a km
(`slonk.Sky.CaptureFollows`, 0 for the old way). Under a deck world's deck its deep air glows, lit by the deck's diffuse
light (`Fog.ush`'s `SlonkDeckHaze` in the fog's pass, `SlonkFog::DeckAirLight` and `DeckSunShare`; `APlanetBody::GetDeckAir`):
its optical depth a share (`slonk.Deck.AirTau`, 0.1) of a Venus's (some 8, 15 and 33 in red, green and blue from its ground
up, as its 92 bars scatter), its light just under the base `slonk.Deck.HazeLight` (0.36) of an overhead sun's over the deck,
by the sun's height as the deck's diffuse transmission is (0.35 of it at 60 degrees from the zenith, none at night but a
trace of twilight), falling and reddening the deeper (on a Venus's ground some 0.16, 0.09 and 0.04 of it, at its own air).
At 0.1 the ground is a darker limb under the bright base from just under the deck and comes out of the haze some 10 km
up; at 1, Venus's own, it is hidden till the last km or so. From inside the deck's cloud the air is seen through its base as well, behind what
of the deck lies under the camera (`APlanetBody::DeckOpticalDepthBelow`, the fog's `DeckBelowTau`: the haze laid over
the share of the scene that cloud lets through, all of it at the base, as just under it, none some 6 optical depths up,
a km or so into a Venus's lower cloud); it had gone the moment the camera crossed the base, and the ground under it came
out crisp through the thin cloud there. (The fog's pass has the cloud's light and the ground's through it together, so it
lays the haze over that share of both: for the first few hundred metres the ground's detail shows some twice as strongly
as it should, though faint. Looked at again from 1 km, 600, 300 and 100 m over a Venus's base looking down, with
`slonk.Deck.AirTau` 0.1 and 0: the ground is hardly seen through the cloud there either way, and the two alike, so it is
left so; seen right it would need the ground's own materials hazed before the clouds are laid over them, as the engine
composites the clouds before any post-process.) Not over a gap in the deck, nor over its top. The sky light dims and reddens with it as the camera goes
down; under a whole deck its intensity is 1.2 (the capture sees the base now; 2 had been set against the stale one).
Test: `Slonk.Weather.Fog.DeckAir`. Check: on that Venus, `terrain goto dir:<a place> 120000 across`, `terrain glide dir:<the same>
41000 across 40`, then `terrain goto` lower (the haze, the base glowing over it, the ground coming out lower down). Inside
the deck the ship's shadow on the clouds goes from 0.6 optical depths of deck over the camera (it had thrown a dark plume
through the upper cloud), and back under 0.4. The far stars and worlds drawn as glow sprites (`M_StarGlow`, from
`UDistantStarsComponent`, millions of km off) are fogged by the air and the clouds as the sky behind them is (the material's
three translucency fog flags, as the aurora curtains'): they had shone through a Venus's deck by night as bright points
with rays. Check: under that Venus's deck at night (a `terrain goto` where the sun is 8 or 20 degrees down) no point
shows, and with `r.VolumetricCloud 0` the same place shows the far world again.

**The clouds' shadows from high up.** The renderer's cloud shadow map reaches 400 km round the camera at some 0.8 km
a texel, and fades out between 50 and 250 km up (from orbit its edge texels smeared into dark arcs along a low sun), so
from orbit a field of cumulus cast no shadows and read as white paint on the ground. From there the sun's light function
(`M_LF_CloudShadow`, built by `world_clouds_material.py lfshadow`; `APlanetBody::GetCloudShadowLF`, set on the
directional lights by `ASlonkGameMode::ApplyCloudShadowLF`) gives each lit point the sun's share past the clouds in depth:
their optical depth along its ray toward the sun through the layer, `slonk.Clouds.GroundShadowSamples` (4) samples of
their density as the renderer's own shadow rays read it, jittered per pixel and frame, times the light's cloud shadow
strength. It comes in as the map fades out (its strength one less the map's; on from 3% of it and off under 1%, so a
ship hovering at 50 km does not set it on and off), on a directional light with no function of its own, and leaves no
less than
`slonk.Clouds.GroundShadowFloor` (0.3) of the sun: the clear sky's share of a place's light and the sunlit clouds'
about it, which the sky light, faded out from orbit where its capture sees space, no longer gives, so shadows from orbit
are dark but not black. The layer's
parameters are copied to it at the end of the planet's update of its clouds each frame (`CopyParameterOverrides`), so
a redrawn cloud map or a shifted origin does not leave the shadows a frame behind. Some 0.1 ms at 1336x752 from 380 km.
`slonk.Clouds.GroundShadow 0` for none. Check: `jump 1.06 20 low 25` on an Earth-like world (the sun 25 degrees up),
with it 1 and 0.

**Inside a deck: the trace.** The cloud renderer marches each view ray in at most 96 samples times the layer's
`ViewSampleCountScale` (the game's 0.6: 57), spread over the ray as far as it is traced; a ray shorter than
`r.VolumetricCloud.DistanceToSampleMaxCount` (15 km) takes a whole number of them in proportion to its length. Inside a
Venus's deck that drew two faults: going up through its 300 km of trace the samples were some 5 km apart, each many
optical depths deep, so a band of sky some ten times too bright lay along where the view turned upward, its edge sharp;
and down to the base, 1 to 6 km off, each ray took 6 to 20 of them, one more every 260 m of its length, which drew rings
of about 1% about the nadir (a GPU dump, `DumpGPU`, showed both in the renderer's own trace, before anything of ours).
Inside a deck world's whole deck the clouds are now traced only as far as can be seen through it
(`APlanetBody::DeckSightKm`, `SlonkWeather::DeckSightKm`: `slonk.Clouds.DeckSightDepth` optical depths, 8, over the
thinnest of the deck between its base and where the column over the camera has gathered that many: some 6.5 km from the
lower cloud, 10 from the middle, 17 from the upper), and every ray takes the whole count (the game mode brings
`DistanceToSampleMaxCount` to 0.05 km there, and back as it was outside), at `slonk.Clouds.DeckSamples` (0.3) of the 96,
the sky light's capture of the clouds at the same share of its 80. At
1336x752 from 49 km up the clouds cost 0.6 ms there against the old 0.2 (1.2 at 0.6 for no better look). The deck seen
from inside is some 12% darker for it (the coarse steps had brightened it), and the ship, 500 m off in the lower cloud's
3.5 optical depths a km, is veiled as it should be (the coarse trace had put the cloud's front behind it).
Under the deck too: the clouds' layer starts at the deck's base, which is already some 1.2 optical depths a km, so every
ray from below comes into it there, climbing, and the same sight holds from where it comes in (the base seen from below
had been brightened the same way); so crossing the base changes nothing in a frame. Where the column over the camera is
thinner than 8, in the upper cloud, it reaches further: as far as a ray that climbs out of it steeply needs to cross its
thinning and the haze's first scale depth over it (8 over its thinnest, times one and 0.44 of its depth over the
camera's height under where it thins: some 24 km from 61 km up, 39 from 64.5), so the haze over it is traced too
(each bound holds by itself, so the nearer serves, and the two meet without a step as the camera climbs); it eases out
from 45 to 60 km of sight, toward the deck's top. The samples are no fewer than keep each step to 0.8 optical depths of
the thinnest of the deck (some 40 over the 40 km from 64.5 km up; that no more than the 0.6). And it comes in as the
cover closes from 0.95 to whole, so a cover wavering about whole does not switch it in a frame. The renderer's count is put back as play ends too (it is the process's, and outlives a play
session in the editor), and is changed at the priority it has. `slonk.Clouds.DeckSight 0` for the old way; `weather column` prints the
sight. Test: `Slonk.Weather.DeckSight` (the sights, and rays at every degree round a Venus's curve from 49 km up, each
falling out through the base or having gathered 8 optical depths within it, and from the ground under it, each from
where it comes in, and from 61 km up in the upper cloud, each gathering 8 or climbing through the haze). Check: on that
Venus, `weather goto noon 49 0` (and 61),
`camera orbit 0 -70 0.1`, with `slonk.Clouds.DeckSight` 1 and 0.
Under and among a world's clouds, a ray low in the sky runs a hundred km and more through their layer; at the 0.6 of
those 96 samples taken elsewhere, a small cloud there was a patch of dots. `slonk.Clouds.LowSamples` (3) is their share
there, eased to 0.6 over the 20 km above the layer. What is left of the dots the renderer smooths over some frames, which a
view flying through the clouds at a km a second does not give it: they came apart in specks above the horizon, with a line
along it where the rays that end on the ground, more finely stepped, begin. In among the clouds the line stood however still
she was, and more samples did not take it away: the ray that touches the layer's bottom ends there, and the one a hair over it
ran on for 300 km, its steps longer and the cloud before it brighter. The bottom was the clouds' base, 80 km off from half a km
over it; so from their base up the renderer's layer is let down (`APlanetBody::WorldCloudsDropKm`: to the sea under an
Earth's, by 5 km under a Mars's, which stand higher, and to the ground under a hazy moon's; the clouds stay where they are),
and a ray is marched `slonk.Clouds.Among` (0.5) of the way to its bottom's horizon, 80 km at an Earth's cloud base and more
the higher (`APlanetBody::WorldCloudTraceKm`; test `Slonk.Weather.Among`). Nothing is drawn past that from under the shell,
which is not seen from inside (an Earth's stands at its clouds' tops, a Mars's lower, among its clouds or under them, a hazy
moon's far under its haze): marched half the way to the clouds' own base there was no line either, and no cloud past 40 km.
Two things of the renderer's own go by its layer's height, and are kept as they were: the sky's light on the clouds, half at
their base and all of it from halfway up (the material's own now, `SlonkWorldCloudsSky`; let down without it their
undersides came out 29% lighter on an Earth), and the cloud shadow map's samples (`ASlonkGameMode::ApplyCloudShadowSamples`:
at fewer the ship was lit with a cloud right over her, and with the layer 16 km down under a cloud's edge on a Mars at any
number; 0.05 ms of the GPU more, where the clouds themselves cost 1.4 less for the shorter rays). In their lower half
`slonk.Clouds.AmongSamples` (7) are taken, as in fast flight: at 5 a cloud close by was left with a grain over the horizon
and a soft edge along it, for 0.7 ms of the GPU less (1600x900, 0.5 to 2 km over the base). The step across the line, median
over the cloud either side of it, in levels of 255: 11 with 0, 1.2 at 0.6 with 5, 0.8 as it is. Check: `spawnplanet
terrestrial seed 5`, `terrain goto dir:0.487656,0.858201,-0.160261 3500 across`, with `slonk.Clouds.Among` 0.5 and 0.
`slonk.Clouds.FastSamples` (7) is the share at
800 m a second and more, eased in from 150 (`ASlonkGameMode::FastThroughClouds`, against the turning world). The layer's
cost goes up as its samples do, at 1600x900: 0.8 ms of the GPU at 2, 1.15 at 3, 1.5 at 4 and 2.8 at 8 on the ground of an
Earth under broken cloud; 1.8, 2.7, 3.7 and 7.2 at the worst place found, low over a lake with a wall of heaped cloud ahead;
1.2, 1.75, 2.3 and 4.4 inside one (each place's six settings one after another, the first again last).

**Holes in the ground.** `tools/perf/ground_holes.py` checks a capture's frames for holes in the land: frames where the sky
shows through the ground for a frame or a few. Run it in Blender:
`blender -b --python-exit-code 1 -P tools/perf/ground_holes.py -- <frames dir> <first> <last> <out.csv>`. The frames are
the `MovieFrame*.png` that `r.DumpingMovie` saves. It counts the sky-blue pixels in each frame's lower half and prints the
runs of frames whose count is well over the frames 4 to 10 away on either side, and any frames missing from the take.
`python tools/perf/ground_holes.py --counts <out.csv>` counts them again from a run's counts. A 30 s glide over the hills
(the hero's, `terrain glide cliffs 200 uphill 30`) had 12 before the fix behind `slonk.Terrain.FreshOcclusion`, and none
after. Run it over a take before cutting it into a video, and look at what it names: something blue coming into the
view, a craft's hull or a river's water, is counted too.

**Waiting for the ground in a take.** A capture's `wait <s>` is on the app's clock. Between recordings, that clock runs about
four times faster than real time, so a take could start recording before the ground under a camera that had just moved was
built. That gave bare ground with the rocks and plants popping in, and a herd sliding while the ground under it was
refined. `waitterrain [max s]` waits until the ground under the view is drawn as finely as the view wants: no chunk is
drawn coarser than wanted, and no place is bare. The ground is the world's whose terrain follows the player's view (a watch
camera's or a walker's, wherever the ship is), the nearest such, once it has been updated for the view for a few frames
since the wait began. It waits at most that many seconds of real time (60 by default; a limit that is not a number is
warned of and taken as 60) and logs how long it took, and when the ground right under the pawn and all of it on the screen
were done. With no world's ground in the view for 10 s it says so and goes
on. Put it after every move that a recording follows: `terrain goto`, `fauna goto`, `fauna watch`, a beam-down.

Measured on 2026-12-06, real time on the development PC:
- after `terrain goto` across a world: about 30 s;
- after `fauna goto herd` 8 km on: about 10 s;
- after the watch camera's 240 m jump down to a walker's eye height: about 4 s.

In each case all 15 build slots were busy throughout, and a chunk's wait was nearly all queueing.

What a sample costs, and which part of the land it goes on, is the dev command `terrain cost [depths]`: it times the
structure samples of the chunk under the ship at each depth (14 and 16 by default) on one thread, whole and with the
land's fine tiles, its small valleys and gullies, or its land model taken away.

## 4. Continuous integration

Building the editor module takes minutes and needs the engine installed, so hosted runners are out for now. A
self-hosted runner on the development Mac can run `Build.sh SlonkEditor Mac Development` and `tools/run_tests.sh`
on every pull request; the PIE scripts stay a manual step until the runner has a display. Until then: the headless
tests before a push, the PIE scripts before a merge.

## Later

Golden-image checks of the panels (the screenshots the PIE scripts already take, compared against a kept set with
a tolerance); property tests of the generators (every seed gives a valid complement and a mission with at least
one option per stage); a save-compatibility test that loads the previous round's save slots; timing budgets for
the hourly simulations (502 people, 65 ships) so a round cannot quietly make the hour expensive.

## Checking Windows C++ compatibility

On a Windows checkout with the Unreal 5.8 C++ toolchain installed, run `tools\check_windows_build.bat` from a command prompt. Set `UE_ROOT` if the engine is outside the default Epic Games directory. The script invokes UnrealBuildTool for both SlonkEditor and Slonk in Win64 Development and stops on failure. It disables unity builds so each source must supply its own includes. It does not package the game.

On an Apple Silicon Mac, first build SlonkEditor Development, then run the following from the repository root with the source files you changed. Include translation units that consume any changed headers.

```sh
python3 tools/check_slonk_cpp.py VesselDesign.cpp SpaceTraffic.cpp ImperialStations.cpp OrionYards.cpp Tests/SlonkStationTests.cpp
```

The Mac check reuses the Slonk module's editor flags and precompiled header. It flags project shadowing and brace narrowing that the standard Mac compile can miss. It cannot check Windows headers, exports, linking or game-only branches. For future changes, check these cases when reviewing both targets.

- MSVC C4458 can reject even lambda arguments that hide inherited members. Check the base classes before choosing a local name.
- UE 5.8's `FRandomStream::FRandRange` can return double even with float arguments. Keep the calculation in double and explicitly convert once at a float field boundary when appropriate.
- For exported classes, put each static constexpr member on its own declaration to avoid C2487.
- Check editor-only data and constructors with the standalone target. Guard references with the corresponding Unreal feature flag.
