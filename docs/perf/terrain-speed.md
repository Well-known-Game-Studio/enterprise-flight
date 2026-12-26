# Terrain speed pass (2026-12-06)

_After the first baseline (`terrain-baseline-fixed.md`, `terrain-baseline-real.md`) and the land work that followed it, the terrain was measured again on main (722a7c8, the land as #135-#149 left it) and made to build sooner and cost less. Every figure is from `tools/perf/terrain_bench.sh` in fixed mode (`-benchmark -fps=60`, 1920x1080), the editor's -game on an RTX 4090 and an i9-14900K, the median of three runs; the raw runs are not kept in the repository._

## What a chunk's build spends its time on

`terrain cost [depths]` (`UPlanetTerrainComponent::LogSampleCost`) times one chunk's structure samples on one thread on seed 5:

| place | a structure sample | without the fine tiles | without small valleys and gullies | without the land model |
|---|---|---|---|---|
| a mountain range | 6.3-7.2 µs | about the same | 2.7-3.0 µs | 5.9-6.6 µs |
| beside a river | 6.6 µs | about the same | about the same | 1.5 µs |
| a coast, a canyon | 2.5-8 µs | mixed | mixed | mixed |

On a range, the gullies and small valleys are 57% of a sample. Beside a river, the land model's water (`FLandModel::WaterAt`) is 77%: most of it is finding the nearest point of each nearby river's curve. A build takes a 69×69 grid of them, about 30 ms on one thread and 45-60 ms on a busy worker.

The refinement's slope took more than that on the coarse levels. At depths 11-13 (cells 76, 38 and 19 m on an Earth), the slope stencil's samples fall off the grid: four more structure samples per vertex, 180-220 ms a build, against 50 for the grid itself. And one ring of the slope lattice was computed that nothing reads; on depth 14 and finer, where the stencil lies on the grid, that ring was most of the stage's 10 ms.

## What changed

| change | exact? | switch |
|---|---|---|
| The slope lattice only where the refinement reads it, each point taken when a land vertex first needs it; off-grid structure samples kept per build (at depth 13 the stencils of neighbouring points meet) | yes: the golden chunks are unchanged | none |
| The coarsest refining level (cells at least 8 slope steps wide: depth 11 on an Earth, 5 km chunks seen from 5-15 km) takes its slope over its own cell: the refinement's first octaves, a few metres, under a pixel at that range | no, at that level only: its ground moves by 4 m at most (0.2 m rms), and the step where it meets its children's is 4 m at most (0.2 m rms) against 0.2 m before; `Slonk.Terrain.CoarseSlope` holds both under a pixel there | `slonk.Terrain.CoarseSlope` 8 (0: off) |
| A river's reach whose whole course lies further off than its valley reaches is passed over before its nearest point is found. The bound: a Catmull-Rom cubic strays from its chord by at most 4/27 of how far its tangents differ from it, plus the reach's bend amplitudes | yes: `Slonk.Land.WaterSkip` compares 240,000 reads field by field | `FLandModel::bSkipFarReaches` (tests) |
| Builds in flight: half the task workers, 4-16 (15 here) instead of 8 | | `slonk.Terrain.Builds` 0 (n: that many), over the terrain's own `MaxConcurrentBuilds` (0: by the machine) |
| Build order: ground with nothing drawn yet first, then by distance in the chunk's own edges (what the eye sees of a level change, alike at every level), chunks wholly out of view (65° off) later | | `slonk.Terrain.BuildOrder` 1 (0: nearest first) |
| Builds as background tasks, behind the frame's own work | | `slonk.Terrain.BuildPriority` 1 (0: normal) |
| The ground where the ship will be in the next seconds (a glide's way, or straight on at its speed under 100 km), built after what the view wants now and kept from being let go | | `slonk.Terrain.LookAhead` 1 |

## Before and after

Each column is the median of its runs:
- **main:** main as it was (722a7c8).
- **all off:** this branch with every switch at main's setting, so only the exact build changes, and the autopilot PR's paths, differ from main. Three runs, flown alternately with an earlier all-on build.
- **all on:** the defaults, two runs, flown alternately with 12 slots and with no look-ahead.

"Wait" runs from a chunk's first ask to its being applied. "Detail debt" is the chunks drawn coarser than wanted at once.

| phase | | main | all off | all on |
|---|---|---|---|---|
| Arrive | frame (ms) | 3.96 | 4.50 | 4.66 |
|  | game thread | 3.51 | 4.14 | 4.29 |
|  | render thread | 3.91 | 4.15 | 4.06 |
|  | GPU | 3.10 | 3.09 | 3.09 |
|  | terrain update (game thread) | 0.04 | 0.05 | 0.06 |
|  | chunks shown | 148 | 148 | 148 |
|  | wait, mean (ms) | 64.13 | 63.94 | 70.47 |
|  | wait, p95 | 573 | 799 | 324 |
|  | wait, worst | 753 | 860 | 426 |
|  | detail debt, most | 29 | 29 | 24 |
|  | frames over 33 ms | 0 | 0 | 0 |
| Descent | frame (ms) | 4.13 | 5.26 | 5.42 |
|  | game thread | 3.81 | 4.66 | 4.90 |
|  | render thread | 4.03 | 4.90 | 4.95 |
|  | GPU | 3.34 | 4.37 | 4.38 |
|  | terrain update (game thread) | 0.04 | 0.07 | 0.10 |
|  | chunks shown | 148 | 192 | 192 |
|  | wait, mean (ms) | 127 | 69.91 | 72.95 |
|  | wait, p95 | 828 | 807 | 378 |
|  | wait, worst | 1624 | 2648 | 1532 |
|  | detail debt, most | 61 | 42 | 10 |
|  | frames over 33 ms | 13 | 12 | 9.50 |
| LowFlight | frame (ms) | 6.68 | 7.00 | 7.16 |
|  | game thread | 5.19 | 5.53 | 5.61 |
|  | render thread | 6.46 | 6.86 | 7.04 |
|  | GPU | 5.82 | 6.31 | 6.41 |
|  | terrain update (game thread) | 0.30 | 0.31 | 0.36 |
|  | chunks shown | 462 | 585 | 664 |
|  | wait, mean (ms) | 153 | 118 | 68.78 |
|  | wait, p95 | 3247 | 2390 | 283 |
|  | wait, worst | 27483 | 18656 | 1216 |
|  | detail debt, most | 89 | 72 | 30 |
|  | frames over 33 ms | 0 | 0 | 0 |
| FastFlight | frame (ms) | 5.46 | 5.67 | 6.16 |
|  | game thread | 4.77 | 5.24 | 5.99 |
|  | render thread | 5.34 | 5.53 | 5.64 |
|  | GPU | 4.65 | 4.82 | 5.02 |
|  | terrain update (game thread) | 0.14 | 0.17 | 0.40 |
|  | chunks shown | 274 | 320 | 386 |
|  | wait, mean (ms) | 354 | 335 | 480 |
|  | wait, p95 | 3578 | 3499 | 1616 |
|  | wait, worst | 37023 | 8139 | 7220 |
|  | detail debt, most | 49 | 41 | 63 |
|  | frames over 33 ms | 1 | 0 | 1 |
| Ground | frame (ms) | 7.32 | 7.42 | 7.70 |
|  | game thread | 4.40 | 5.19 | 5.19 |
|  | render thread | 7.28 | 7.35 | 7.63 |
|  | GPU | 6.62 | 6.76 | 6.97 |
|  | terrain update (game thread) | 0.26 | 0.37 | 0.45 |
|  | chunks shown | 778 | 849 | 873 |
|  | wait, mean (ms) | 357 | 293 | 491 |
|  | wait, p95 | 20113 | 15681 | 5057 |
|  | wait, worst | 52212 | 22256 | 14240 |
|  | detail debt, most | 80 | 69 | 80 |
|  | frames over 33 ms | 5 | 6 | 6 |

**Waits:**
- Low flight's 95th-percentile wait for a chunk fell from 2.4 s (all off) to 0.28 s, and its worst from 18.7 s to 1.2 s.
- On the ground, the p95 fell from 15.7 s to 5.1 s.
- In the descent (a glide), the p95 halved and the detail debt fell from 42 to 10.

**Detail drawn:** in low flight 664 chunks against 585 (462 on main): what was wanted and still waiting before.

**Frame cost:**
- Drawing that detail costs 0.1-0.3 ms a frame in low flight, the descent and on the ground.
- In fast flight (2 km/s) it costs 0.5 ms, mostly on the game thread. That is twice as many chunks built and applied, and the frame's own tasks share the CPU with 15 builds.
- 12 slots saved 0.17 ms there, but made the waits 1.5-2x longer in fast flight and the descent.
- The look-ahead runs every fourth update. Every update, it had cost the terrain update 0.1 ms more in fast flight. On every update or every fourth, it halves the descent's p95 (378 ms against 892 without it).

## Each change alone

Each change was turned off on its own while the others stayed on, three runs each:
- **Slots:** 8 at a time, as before.
- **Order:** the nearest chunk first.
- **Priority:** builds as normal tasks.
- **Coarse slope:** every level by the one step.
- **Static draw:** the chunks on the engine's static draw path.
- **RT 2 km:** chunks over 2 km left out of the ray-traced scene.

Shown: the 95th-percentile wait from asking for a chunk to its being applied (ms), the most chunks drawn coarser than wanted at once (detail debt), and the frame time (ms). The first column is main; the second is all changes on.

| phase | | main | all on | slots 8 | nearest first | normal priority | every level one step | static draw | RT 2 km |
|---|---|---|---|---|---|---|---|---|---|
| Descent | wait p95 | 828 | 412 | 1100 | 428 | 371 | 541 | 401 | 457 |
| | detail debt max | 61 | 12 | 28 | 13 | 10 | 14 | 12 | 12 |
| LowFlight | wait p95 | 3247 | 280 | 561 | 283 | 283 | 257 | 284 | 412 |
| | wait max | 27483 | 1203 | 6768 | 1334 | 1222 | 1104 | 1220 | 2812 |
| | detail debt max | 89 | 30 | 56 | 31 | 30 | 29 | 29 | 30 |
| | frame | 6.68 | 7.06 | 7.03 | 7.06 | 7.05 | 7.13 | 7.13 | 7.13 |
| FastFlight | wait p95 | 3578 | 1655 | 2857 | 1292 | 1645 | 1912 | 1660 | 1689 |
| | frame | 5.46 | 6.07 | 5.64 | 6.20 | 6.09 | 5.85 | 6.17 | 6.11 |
| Ground | wait p95 | 20113 | 5158 | 9684 | 8662 | 5130 | 5542 | 5131 | 5039 |
| | wait max | 52212 | 14236 | 19119 | 14700 | 14349 | 14059 | 14423 | 14428 |
| | frame | 7.32 | 7.88 | 7.81 | 7.91 | 7.92 | 8.02 | 7.69 | 7.97 |

- **More builds at once is most of the gain.** With all the others on and 8 slots, low flight still waited 6.8 s at the worst.
- **The order counts most on the ground,** where the view turns about a crew member: p95 8.7 s nearest first, 5.2 s by the order.
- **The other changes matter little alone once there are 15 slots,** because the queue seldom backs up. With 8 slots, everything else on cut low flight's p95 from 2.5 s (all off) to 0.56 s.
- **The coarse slope makes a depth-11 build 4× shorter** (260 to 67 ms). Its effect on the waits is small here because the flight builds few depth-11 chunks.
- **The static draw path drew no faster.** The render thread was 1-3% either way phase by phase, worse on the ground. A chunk shown again is a new proxy, whose draw commands the static path must cache anew. It is off by default (`slonk.Terrain.StaticDraw` 0).
- **Leaving coarse chunks out of the ray-traced scene was slower** (the render thread +0.6 ms on arrival, frames over 33 ms in low flight), so `slonk.Terrain.RayTraceKm` stays 0.

The frame costs 0.4-0.6 ms more in low and fast flight and on the ground. That is the detail now drawn where it was wanted: 664 chunks shown in low flight against 462, 384 against 274 in fast flight. Before, they were still waiting to be built.

**A trap in measuring:** from one config's three runs to the next, the game thread moved by up to 0.7 ms even on arrival, where no chunk refines at all. That is the desktop's background load. Compare frame times only between configs flown alternately (the final table above was).

## Holes in the ground

The hero's glide filmed again with the new autopilot (`terrain glide cliffs 200 uphill 30`: 141 km in 30 s, about 200 m a frame) showed the sky through the land: chunk-sized holes, each for a frame or two. They appeared on open ground under the ship as well as behind rises. The cause was the renderer's occlusion culling. A chunk shown again, or a pooled component shown for other ground, kept the occlusion it had where it was last drawn. With no query of its own from the frame before, the renderer culls it if that was occluded (`docs/research/terrain-rendering.md` 2.2). The fix gives a chunk a new primitive id each time it is shown, so to the renderer it is a new primitive, unoccluded in its first frame (`slonk.Terrain.FreshOcclusion` 1).

The same glide filmed once for each setting, with the holes counted by `tools/perf/ground_holes.py` (745 frames; counted again on 2026-12-07 with each frame held against the frames 4 to 10 away from it, which counts a hole of two frames as well, where the first count, frame against frame, had 9 before the fix and none after):

| Occlusion | Holes |
|---|---|
| Hardware queries, as before | 12 (three of them two frames long) |
| None (`r.AllowOcclusionQueries 0`) | 0 |
| HZB (`r.HZBOcclusion 1`) | 0 |
| Hardware queries, with the fix | 0 |

What each costs, in the terrain benchmark (3 runs each, flown alternately with the queries as before):
- **No occlusion:** the render thread falls 12-29%, so the median frame falls 4-25% (7.76 to 5.80 ms on the ground). But the 95th centile frame rises 14-15% in low flight and on the ground, the worst frame in low flight rises from 26-29 ms to 115-128 ms, and the process holds 1.2-1.8 GB more, already on arrival: everything in the view is taken as seen and streamed in, the world's far side too.
- **HZB:** no memory cost and the render thread 13-33% lower, but the median frame is 0.4-1 ms slower in every phase (+5 to +19%). It waits on the GPU's results.
- **The fix:** within 2% of the old frame everywhere (frame, threads, GPU and memory).

So the hardware queries stay, with the fix.

## Arriving somewhere new: the land's fine tiles

After a jump across a world (`terrain goto`), the ground under the view took about 30 s of real time to be drawn as wanted (`waitterrain` measures it). All 15 build slots were busy throughout. Half the builds' worker time went to the 39 km chunks (depth 8), 2.6 s each. Each was waiting on the land's fine tiles (`LandDetail.h`: 24 km of land eroded at 100 m, 0.4 to 1.4 s to make). The first build that needs a tile makes it, and every other build that needs it waits.

A sample reads the tiles by the wavelength it asks for, twice its chunk's cells. The cells of one level span 1.41 times over a cube face, smallest at its corners. With the old bounds (in full under 600 m, none past 1.2 km), the 39 km chunks read none in a face's middle but 40% by its edges. Shown out to about 150 km from the view, those chunks wanted about 280 tiles on arriving by a face's edge: three times the area the 20 km chunks do, for part of valleys finer than their cells. Only 160 were kept, so 313 were made.

Now the bounds fall between the levels: on an Earth in full at 620 m and under, none from 849 m (`slonk.Land.TileLevels` 1; 0 is the old bounds). Every sample of the 20 km chunks and finer asks for 611 m or less and reads them in full, as before. No sample of the 39 km chunks (864 m or more) reads any. On a world of another size they lie in the same gap between its own levels: a level's widest cells are its radius times a quarter turn over its vertices across, and the bounds are 1.015 and 1.39 of them, at the level whose gap is nearest an Earth's (`Slonk.Land.DetailTileLevels` checks worlds of 1,500 to 12,000 km). 320 are kept (`slonk.Land.MaxDetailTiles`).

The same arrivals, two runs each, alternated (real time; tiles made):

| Arrival | Before | After |
|---|---|---|
| Across the world to salt-scrub country, by a face's edge | 31.1 / 28.2 s (313 tiles) | 15.8 / 14.8 s (96) |
| To the hero's canyon | 33.3 / 29.3 s (270) | 17.2 / 14.6 s (76) |
| To a herd 8 km on | 10.0 / 8.2 s | 8.9 / 10.2 s |
| The watch camera's jump to a walker's eye height | 3.6 / 3.0 s | 3.8 / 2.9 s |

The last two make no new tiles, so they are the chunk builds' alone. The frame and the process's memory were the same either way.

## Deep chunks: the structure on a lattice

Once the tiles were made, the ground's arrivals were the chunk builds' alone: all 15 slots busy, and a deep chunk (cells of 10 m and less) about 90 ms. Nearly all of that was its 4761 structure samples. On one thread at depth 18 (`terrain cost`), a sample was:

| | Green country | Salt scrub | Canyon |
|---|---|---|---|
| The whole sample | 6.3 µs | 12.0 µs | 7.9 µs |
| Of it: the base field | 1.5 | 2.4 | 3.1 |
| The land model's rivers (`WaterAt`) | 4.3 (2.9 their nearest points) | 0.8 | 0.7 |
| Closed basins (twice) | 0.2 | 3.0 | 0.2 |
| Small valleys and the ranges' gullies | 0.1 | 4.2 | 3.7 |

It was the same at every depth from 12 to 20. The structure's detail stops at 200 m (`RefineStartCm`): the refinement draws what is finer. Only two parts are finer than that: the water (cut as fine as the sample asks) and the field's own sharp profiles (a canyon's stepped walls, its gorge, badlands, lineae). So on the deep levels the structure was taken 20 to 1000 times more densely than its detail.

Now, on the deep levels, it is taken on a lattice of its own no more than 5 m apart (`slonk.Terrain.StructureSpacing` 5; 0 samples every vertex as before). Each vertex between is laid between the lattice's points (Catmull-Rom, every field) where every point its weights reach is smooth (`SlonkTerrain::IsSharpSample`). Otherwise it is sampled itself, as before. "Sharp" means:
- the water, a model river's channel and banks within six of its half-widths, and the edge of the ground a valley holds;
- the field's river, a salt crust, a delta's sediment, a canyon's walls, badlands, lineae, a strange world's geology;
- or, between the points, a change of the nearest water's level or of the nearest river.

Not the water's reach over a whole valley, nor a canyon's floor: those are regions, smooth where their edges are not. The lattice's points lie on dyadic face coordinates, so chunks side by side take the same ones. Its stride is the level's, taken from the widest cells any chunk of that depth has, so neighbours never take different lattices (on Mars's 16th level a chunk's own cells would have) and the points are no more than 5 m apart either way. A vertex on a lattice line reads only that line's points, so both sides of a shared edge read alike. The spacing is at most a quarter of the slope's 20 m step, so every point the slope reads on the grid is a lattice point, the same in both chunks. The fields other than the heights are kept within their points' own (the curve would lay a mask under 0 or past 1), and how far across the nearest river is laid between where every point has the same one on one side.

The slope's step is the level's as well, in the same cells (it was each chunk's own). Two neighbours either side of where their own cells cross a power of two of the step read their slopes over 5 m and 10 m, and the refinement, which the slope scales, stood their shared edge up to 14 cm apart, with every vertex sampled too. That line is on every face of a world whose levels' cells cross there, as Mars's do a fifth of the way from a face's middle to its edge; an Earth's never do, so its ground is as it was.

`Slonk.Terrain.StructureLattice` builds 42 deep chunks both ways. The worlds are an Earth's green and rocky ground, a desert, Mars, an ice world, and an Earth with its land model, by its rivers and over its valleys' held ground. The drawn ground moved by at most 0.4 cm rms on any of them. The most at any one point was 18.5 cm, on a floodplain 80 cm over its river, at the 2.4 m cells where the lattice is widest. Two chunks side by side meet along their shared edge to a float's last place, as they do with every vertex sampled. So do the chunks either side of Mars's line on its 16th level, both ways (with each chunk's own step, 226 of 520 points there were apart, by up to 13.7 cm, either way). The game's own views from 30 m (a meadow, a river's valley, a mountain), filmed both ways, differ only on the river's moving surface. With the lattice at 0, the golden chunks build as they did, bit for bit; the five deep ones were taken again for the lattice.

In the game, the same arrivals, two runs each, alternated (real time):

| | At every vertex | On the lattice |
|---|---|---|
| To a herd 8 km on | 7.3 / 7.4 s | 4.9 / 5.0 s |
| The watch camera's jump to a walker's eye height | 2.8 / 2.9 s | 1.6 / 1.6 s |
| Across the world, and to the canyon | about 13 s each | the same (the tiles, and the canyon's walls) |
| A build at depth 16 | 98 ms | 33 to 36 ms |
| at depth 17 | 97 ms | 16 to 19 ms |
| at depths 18 to 20 | 89 to 96 ms | 10 to 14 ms |

The frame was the same either way.

Also tried: 24 build slots instead of 15. Arrivals were 15-35% faster, but the frame's 95th centile went from about 21 ms to 29 ms, and the tiles took longer each. So it stays 15. And asking for every level under the camera at once, rather than each once the level above it is drawn, made no difference: the queue, not the chain of levels, is what holds the ground back.

## Arriving: the herds' footing, and the rocks and plants fading in (2026-12-07)

**The herds.** In the herd shot of 2026-12-06, a walker's body and its planted hooves glided together, about 14 cm/s for the first second and a half. The herd's frame is fitted to the drawn ground, so the ground refining under it was the suspect. Followed frame by frame in the game (each planted hoof where the material puts it, through the watch camera's jump down to the herd on the salt pan, and again with one build slot so the ground refined while it filmed), a planted hoof moved less than a centimetre in the frame the ground under it was drawn finer, and not at all between. On screen the walker did not drift. `Slonk.Fauna.HerdRefiningGround` steps six herds, grazing and walking, while the ground under them is drawn finer a level every quarter second, from cells of 38 m to 15 cm: a planted hoof stepped 3.2 cm in a frame at most (on ground leaning 0.1, at the first and coarsest step) and slid 0.5 cm/s more on average than on the finest ground alone. The old take had begun filming as the camera cut to its place: its first frames are another view, blurred. The drift there was most likely the frame's temporal smoothing settling after the cut. The herds are unchanged.

**The rocks and plants.** A chunk's rocks and plants appeared with it. The plants fade out with distance, so in flight a finer chunk's plants arrive beyond where they could be seen. But after a jump the chunks land close by, and the rocks never faded at all. Now the rocks and plants a chunk brings that the ground drawn there before had not fade in over half a second (`slonk.Scatter.FadeInSec` 0.5; 0 at once), dithered as the plants' far fade is.
- Each piece carries one more float, the longest edge of a chunk that carries it (`SlonkScatter::CarriedEdge`: its class's limit on the last far level its keep draw falls under). A chunk carries the piece exactly when its built edge is no longer. Eleven floats fit in the three float4s ten took; the animals' slot is unused.
- As a chunk is shown, each of its sets is given the time and the edge of the chunk that drew its ground till then (`FadeFromEdge`, custom primitive data 0 and 1). Where finer chunks drew it (a merge), that is 0 and nothing fades: they carried everything it has. Where a coarser one did (a split, hidden by the same update), it is that one's edge, and only the pieces it did not carry fade in. Where nothing was drawn, everything fades.
- `M_GroundRock` is now masked so that it can dither; a rock not fading is kept whole. On a world that holds still, a fading set's shadow is drawn again each frame of its fade (the shadow maps keep what is still); a turning world moves every set each frame anyway.
- The materials tell a fade's age on the hour's clock, within half an hour either way. So once its fade is done a set is told it has nothing to fade from (its data 1 set to 0). Before that, the pieces faded in went out half an hour after they came, and stayed out for the next half hour: filmed with the world's time run twenty times as fast, every rock on a sand bank was gone some 2,000 s after the jump, and with the fix it stayed. The fade is a minute at most.
- Where a coarser chunk shows in place of finer ones that drew only some of its ground (it was built late, and they were kept on screen meanwhile but were not all built), what is in the rest comes in at once, as the ground there does: a set has one edge to fade from, and fading all of it would take out for half a second what the finer chunks had drawn.

`Slonk.Terrain.ScatterCarriedEdge` builds the golden chunks with their parents and grandparents: of 29,568 pieces, every one is carried by its own chunk's edge. Of the chunks' own pieces, none that a coarser chunk has is taken as new (it would blink out and fade back in as that chunk splits). Of those taken as carried on, 99.4% are on the coarser chunk; the rest differ by what the coarser ground under them says, and come in at once as before. With the new float left out of the hash, the golden chunks build as before at both spacings; with it, all eight were taken again.

Filmed after a jump to a canyon, with the fade and without: the trees landing on a slope come in over about half a second rather than in one frame, and the settled ground is the same either way. The benchmark's fixed flight, the new materials against main's flown alternately (three runs each, the assets swapped between runs), measured no change in any phase: the frame, the GPU and its passes (the prepass 0.19 ms either way, the base pass 1.65 against 1.66 on the ground).

## What is underfoot first (2026-12-25)

Landing on a Titan, the ground right underfoot was among the last to be done. A trace of one landing showed what it waited for:

- **A ladder.** Each level was asked for only once the one over it had landed: ten and more, one after another. Every level about the view is asked for at once now (`slonk.Terrain.AllLevels`).
- **The fourth of four.** A chunk's children are drawn only when all four are ready. Three were built early and the fourth stood behind hundreds. Each four go by the most urgent of them now (`slonk.Terrain.Fours`).
- **Slots held by builds that only wait** for a tile of the land. Up to four more may start in their place (`slonk.Terrain.WaitSlots`).

| Sum over the landings, s | Underfoot, before | after | On the screen, before | after | All round, before | after |
|---|---|---|---|---|---|---|
| Titan, five | 38 | 20.5 | 55 | 44 | 60 | 57 |
| Earth, seven | 17 | 13 | 22.5 | 21 | 28.5 | 28 |

Before is the same build with all three settings at 0, after with them as they are; each the mean of two runs, which agree within 2 s.

It costs frames only while the ground comes in: a Titan's landings run at some 108 frames a second where they ran at about 123, for the most part because more ground is drawn sooner, and an Earth's at 101 where they ran at 105. In the benchmark's flights the mean frame is within 2% of what it was in every phase. Chunks are asked for earlier than before, so "asked to applied" and "builds wanted" in the benchmark no longer compare with older runs.

Tried, and no quicker: a narrower margin about each valley's ground, half the land read, fewer tiles at once, the tiles ahead of the view first, what is behind the view put last of all. A small world's landings are slow because its valleys lie close together, and there are more of them to work out.

## Next

- **The sample itself, where it is still taken at every vertex:** by the water and in canyons, and on the levels from 38 m to 5 m cells. There the river's nearest points (2.9 µs of a sample in green country, its curve made again for each sample) could be laid out once a chunk in its own plane, and the closed basins' search (twice a sample) done once.
- **The land's fine tiles** are most of an arrival across a world now: 96 of them, about 65 s of work. A build that needs one waits for it.
- **Depth 12's slope** still takes four structure samples a vertex (about 200 ms a build). An exact way needs the structure's own gradient.
- **The research report's lean chunk primitive (step 2) and geomorphing (step 3).** The render thread follows the primitive count, and it now draws more chunks.
