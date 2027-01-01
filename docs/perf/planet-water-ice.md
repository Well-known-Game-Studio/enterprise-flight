# Rivers, deltas and glacial terrain

## What to compare

The [Starship Simulator estuary](https://www.youtube.com/watch?v=43IVH5ZYjJs&t=939s) shows a gradual change from suspended soil to coastal water. Its [delta](https://www.youtube.com/watch?v=43IVH5ZYjJs&t=2424s) spreads into separate outlets, with much greener land between them. The [later demonstration](https://www.youtube.com/watch?v=y7r7ahVeZYU&t=1529s) shows how the rivers recede as the camera moves out. The [glacial terrain](https://www.youtube.com/watch?v=y7r7ahVeZYU&t=1045s) is useful for reading the valley profile from far away. These are references for shape and contrast from altitude. The close views below use separate physical references.

* **Point bars.** Compare the alternating shelves of light deposits and the steeper opposite bank against the [USGS Landsat examples](https://eros.usgs.gov/earthshots/point-bars). Follow one reach through two bends. Look for a margin that changes width, a dark wet edge and a distinct deeper channel.
* **Delta.** In [NASA’s Wax Lake imagery](https://science.nasa.gov/earth/earth-observatory/airborne-instruments-look-for-changes-in-the-delta-86104/), submerged channels continue beyond the islands. Check whether the channels in Slonk reach the sea, where they divide and whether the shallow water makes the outlet legible. Shelf shading is still an approximation.
* **Ice.** Compare [NASA’s Alaska flights](https://science.nasa.gov/earth/earth-observatory/dirty-crevassed-glaciers-in-alaska-92277/) for debris along valley glaciers and [NSIDC’s tabular berg](https://nsidc.org/learn/cryosphere-glossary/tabular-berg) for the difference between a broad shelf and a high broken crown. Look for icefalls across steep runs and snow on upward faces. Debris here is procedural. The model does not transport material from one tributary to another.

## Generation and rendering

1. When the land model builds its mouth index, each fan has a signed distance to the sea and a mask of cells built by deposition. The derived field stores a count and additional small channels after its two distance arrays. A seeded search starts at parent channel knots and traces curved routes through deposited land. It rejects routes into pre-existing land, very short routes and tips near another outlet. Each accepted route inherits its initial stage and slopes to sea level. The same reconstruction runs on load. The saved channel bytes and drainage graph are unchanged. The model does not redistribute discharge among these visual branches.
2. The river solve cuts these courses with the same level and bank rules used for the main network. Small branches and braids fade as the mesh spacing approaches their width so a handful of wet vertices cannot break up the parent channel. Tidal reaches vary in width. The shallow sea picks up a widening, deflected patch of shelter and brackish water near an estuary. Offshore depth limits the extent. The deflection is seeded and does not respond to tides.
3. The material uses the signed distance across a channel to position gravel and submerged bars. For resolved channels it recovers a tangent from the screen derivatives of that distance and planet position. Two water normal samples move in staggered cycles. The general approach follows [Vlachos, Water Flow in Portal 2](https://advances.realtimerendering.com/s2010/). Slonk derives the direction procedurally and falls back to ordinary water at junctions. These ripples have no effect on physics.
4. The ice fill checks how much higher the terrain is at both 800 m and 1.6 km scales. A depression on a broad ridge receives less ice than a trough within a larger basin. Ice coverage controls tint and roughness. Elevation and slope constrain the broken crevasse pattern. Offshore bergs use sheared slabs, a wave-cut foot and fractured ridges. The pack material breaks up the ice cover independently of their geometry.

## Reproduce the review

Use the [packaged Mac flight instructions](planet-first-use.md) with the same cached seed 5 planet. Run the [polar coast](../../tools/perf/planet_coast.txt), [delta](../../tools/perf/planet_delta.txt), [estuary](../../tools/perf/planet_estuary.txt), [glacier](../../tools/perf/planet_glacier.txt) and [river bend](../../tools/perf/planet_inland.txt) routes separately to avoid carrying tile and memory pressure across distant jumps. Each writes PNGs, a profile and a report. The river route captures two frames two seconds apart at 142 m and again at 24 m before dropping to 17 m. Check for ripples in the direction of the channel and discontinuities where the texture offsets wrap. Check the script log for the expected camera directions and for any terrain wait that reached its limit. A chunk can be visible at reduced detail. The wait clock measures time to the requested refinement after a jump. Consult the frame profile separately to identify stalls.

Run Slonk.Land.Cache for reconstruction, Slonk.Land.Water and Slonk.Land.Coasts for river and coast continuity, and Slonk.Terrain.Streaming.PackIce and Slonk.Terrain.Streaming.RiverMargins for geometry checks.

## R173 observations

The five short, stationary samples used an M1 Pro, the packaged Mac Development app, Metal SM5 and an offscreen 1280 × 720 view. The shader libraries cooked for both SM5 and SM6. Local builds used a temporary namespace change in CornerPictures.cpp to avoid a unity build conflict with CornerRows.cpp. This terrain revision leaves those UI files unchanged. The glacier sample precedes the last changes to outlets, water and iceberg faces.

| View | First wait after jump | Median frame | Median GPU | Median game thread |
| --- | ---: | ---: | ---: | ---: |
| Delta | 144.1 s | 223.2 ms | 220.9 ms | 9.5 ms |
| Estuary | 64.5 s | 124.7 ms | 122.9 ms | 8.7 ms |
| Pack ice | 43.8 s | 127.6 ms | 125.8 ms | 7.6 ms |
| Glacier | 113.5 s | 157.5 ms | 155.0 ms | 8.6 ms |
| River | 243.4 s | 166.4 ms | 163.9 ms | 9.6 ms |

Each stop reached the requested refinement. Until that happens a channel can appear to stop on land. Earlier combined flights exposed this at both coastal stops. During the stationary samples GPU time closely tracked frame time. A per-pass GPU profile is needed to separate the water material from terrain, foliage, atmospheric rendering and other costs. The samples are too short to establish a performance change across revisions.

The delta still has long parallel channels. The estuary has a hard boundary across the mouth, and the ice against rock has a jagged edge on some slopes. Check these at full detail as well as during descent.
