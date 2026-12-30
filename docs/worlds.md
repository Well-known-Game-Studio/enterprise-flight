# Worlds

[Back to the README](../README.md) · [All the docs](README.md)

Every world is there at its real size, from orbit down to the pebbles, and nothing is loaded in between. This page is what can be found on them. [How worlds are made](how-worlds-are-made.md) is how it comes to be there.

https://github.com/user-attachments/assets/36df6d62-e5e1-4171-9d36-a8f8467c0d71

<img width="49%" alt="An Earth-like world from three radii out" src="media/still_earthlike.jpg" /> <img width="49%" alt="The Earth-like world along its terminator from two radii out" src="media/still_nightside.jpg" />
<img width="49%" alt="A Venus from 80 km up: the top of the sulphuric cloud deck" src="media/still_venus.jpg" /> <img width="49%" alt="A Mars from 25 km up: dunes, rock and a thin pink sky" src="media/still_mars.jpg" />
<img width="49%" alt="Sunrise over the ocean world from low orbit" src="media/still_ocean.jpg" /> <img width="49%" alt="A lava world glowing through its crust" src="media/still_lava.jpg" />

## The kinds

| | What to expect |
|---|---|
| **Earth-like** | continents and seas, ranges with snow on them, rivers from the hills to a delta, forests, weather, and often people |
| **Ocean** | a few islands, and swell a long way from any of them |
| **Desert** | tablelands cut by canyons, mesas, badlands, salt pans, dunes, and cliff towns |
| **Ice** | glaciers, and seas of water or of ammonia |
| **Mars-like** | craters, old lava, dust, thin pink air |
| **Venus-like** | a deck of acid cloud twenty kilometres deep, and dim hot ground under it |
| **Lava** | black crust, and what glows through it |
| **Moons** | craters of every size where there is no air; an icy moon's cracks and plumes; a hazy moon's methane seas and dunes |
| **Gas and ice giants** | no ground at all: bands, storms and cloud decks to fly down between, till the pressure is more than the hull can take |

## Weather and sky

Clouds come in the kinds the air has them in: heaped ones, decks, streets over a warm sea, anvils, cyclones with eyes. They throw shadows and reach from the ground to orbit without changing into something else. Under them there is rain and snow, fog, lightning, wet ground, and puddles that hold the sky. Auroras stand over the poles of a world that has a magnetic field, and can be seen from orbit and from the ground.

A giant's face is made of the same stuff. Its belts lie low and its zones high, storms tower out of them, and lightning goes off inside at night.

## Water, and what is not water

Rivers fall where the land falls, join, wander across floodplains, and come out in deltas or estuaries. Lakes take the colour of what is in them: peat, algae, rock flour, salt. Closed basins dry to salt pans. On a cold enough world all of it is methane, and on a stranger one ammonia or acid.

Worlds with rain and warm rock have hot springs: basins of blue pools ringed with colour, steam vents, mud pots, and geysers that each keep their own time.

## Life

Forests stand in the valleys and thin out on the ridges, with meadows by the rivers, reeds in the shallows, salt marsh and mangroves on sheltered coasts. Herds graze and bolt from a ship that comes low, flocks wheel, fish leap, and motes of light come out at dusk.

Some worlds are strange, more or less so. Their plants have other shapes and other colours, some of them glow, and where the air is thick there may be jellies up to eighty metres across drifting in the sky.

Come down near a clearing and watch the animals before you move in. A grazer lowers its head to feed. A long-ear turns one ear at a time. Startle a group and the animals break into different strides as they scatter. On other planets you can find six-legged grazers with fans of horns, or creatures with folded sickles for forelimbs.

See [wildlife in motion](wildlife-r127.md) for the close-ups, [coats and ground cover](wildlife-r126.md) for the variation within a species and [planetary ecosystems](wildlife-r124.md) for the range of habitats.

## Peoples

A people has an age, from stone to starfaring, and builds as its age does: hamlets round a fire, walled villages, brick towns with chimneys, cities with streets and towers and suburbs, spires and domes. Some grow their buildings instead of building them. Some live on cliffs. The stranger ones stack their cities, or hang them, or dig them in, on honeycombs or in rings, at whatever size their own bodies are.

Their windows are lit at night and can be seen from orbit. Now and then there is only what is left: a world where every city was burned to glass, and nobody to say by whom.

And on the strange worlds there are things nobody can account for, a few kinds to a world: standing stones, a great ring half sunk in the ground, a shell the size of a hill, rocks that hang in the air.

## Finding things

`ship terrain goto <what> <height in metres>` parks the ship over a good one: the nearest lake or geyser, the deepest canyon, the highest mountain, a big city within six hundred kilometres. `ship hover off` lets go of the ground again.

| What | |
|---|---|
| The land | `mountain` `canyon` `mesa` `badlands` `dune` `coast` `land` |
| Water | `river` `stream` `fall` `meeting` `delta` `estuary` `lake`, and `lake:pink` `lake:peat` `lake:algae` for one of a colour |
| Hot ground | `geyser` `spring` `steam` `mud` |
| Plants and people | `forest` `green` `city`, and `cliffs` for a town built into a cliff |
| Strange things (on strange worlds only) | `landmark`, or one kind of it: `arch` `monolith` `greatring` `reef` `mound` `shell` `skyrock` |
| Icy moons | `linea` `plume` |

Words after the height turn the ship: `along` a river or a canyon, toward the `sun`, `away` from it, `across` with the sun on the beam (as it is with nothing said), `uphill`; and `night` finds one that is in the dark. `ship fauna goto <flier|herd|leaper|floater> <height>` finds animals, and `ship fauna watch` puts a camera beside them.

`ship spawnplanet <kind>` puts a new world ahead of the ship: `terrestrial`, `ocean`, `desert`, `ice`, `lava`, `moon`, `venus`, `mars`, `gasgiant`, `icegiant`. `strange 0.7` after it makes it a strange one, and `seed <n>` gives the same one again; `ship spawnplanet moon 2575 hazy` is a hazy moon of that radius in km. `ship people <age>` changes who lives on the nearest world: `none`, `stone`, `iron`, `industrial`, `modern` or `starfaring`, with `organic` for grown buildings and `cliff` for towns on cliffs.

## Going down

O holds an orbit. `ship hover <m>` follows the ground at a height, and `ship hover <m> canyon` steers along the canyon as well. The shuttle can land anywhere that is not too steep, and you can get out and walk: see [the ship](the-ship.md#the-shuttle).

There is nothing to land on in a giant. The flight display gives the pressure in bar as you go down, and past three the hull starts to give.
