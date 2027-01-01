# Rivers, deltas and glacial terrain

## What to compare

The [Starship Simulator estuary](https://www.youtube.com/watch?v=43IVH5ZYjJs&t=939s) shows a gradual change from suspended soil to coastal water. Its [delta](https://www.youtube.com/watch?v=43IVH5ZYjJs&t=2424s) spreads into separate outlets, with much greener land between them. The [later demonstration](https://www.youtube.com/watch?v=y7r7ahVeZYU&t=1529s) shows how the rivers recede as the camera moves out. The [glacial terrain](https://www.youtube.com/watch?v=y7r7ahVeZYU&t=1045s) is useful for reading the valley profile from far away. These are references for shape and contrast from altitude. The close views below use separate physical references.

* **Point bars.** Compare the alternating shelves of light deposits and the steeper opposite bank against the [USGS Landsat examples](https://eros.usgs.gov/earthshots/point-bars). Follow one reach through two bends. Look for a margin that changes width, a dark wet edge and a distinct deeper channel.
* **Delta.** In [NASA’s Wax Lake imagery](https://science.nasa.gov/earth/earth-observatory/airborne-instruments-look-for-changes-in-the-delta-86104/), submerged channels continue beyond the islands. Check whether the channels in Slonk reach the sea, where they divide and whether the shallow water makes the outlet legible. Shelf shading is still an approximation.
* **Ice.** Compare [NASA’s Alaska flights](https://science.nasa.gov/earth/earth-observatory/dirty-crevassed-glaciers-in-alaska-92277/) for debris along valley glaciers and [NSIDC’s tabular berg](https://nsidc.org/learn/cryosphere-glossary/tabular-berg) for the difference between a broad shelf and a high broken crown. Look for icefalls across steep runs and snow on upward faces. Debris here is procedural. Snow supply travels downslope, but the debris streaks do not track individual rock sources.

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

## R174 · Channel and glacier changes

* **Distributaries.** Start the extra outlets tangent to a parent, carry some of that heading through each bend and let the local coast gradient steer the final approach. Reject tightly grouped forks and crossings against the sampled channel segments on that fan. Only a single-channel fan still adds a braid that rejoins the parent. The check operates on centerlines. Wide banks or curves between samples can still overlap.
* **Deposits.** Locate the first crossing from built land into the sea on each outlet. Use the downstream direction and end width to form two uneven shoals on the sides of the exit. Apply the strongest deposit at each sea cell to the derived shoreline and sediment fields after routing all branches. This leaves a deeper path out through the center. Inland, the inside of a bend gains a low shelf up to 1.15 m high. Shallow water picks up the sand color and gravel extends across the bar. The shapes are static, with no sediment budget or evolving tide.
* **Glacier supply.** On the finest shaped grid, snow near and above the local snowline feeds the two steepest downhill land neighbors in proportion to grade. Each of 12 steps passes on 90% of the incoming pulse. The stencil fits inside the tile overlap. Store a byte per sample on tiles with snow and blend it across tile boundaries with the height field. Ice thickens where paths converge in sheltered valleys. The relief cap keeps it below the valley sides. Blue ice and dirty margins follow thickness. This estimates accumulation during generation. There is no moving ice front or time integration during play.
* **Material cost.** Reuse wrapped noise indices, skip fully filtered fine noise beyond 3 km and avoid settlement detail on uninhabited worlds and submerged surfaces. Ruined cities still use settlement detail. Regenerate the terrain material after changing its Python source.

### Reproducing the GPU comparison

Use [the delta profile](../../tools/perf/planet_gpu_delta.txt) and [the glacier profile](../../tools/perf/planet_gpu_ice.txt) as the flight scripts, one per process. Keep the same app settings, land cache and output resolution. Each flight takes the ordinary reference images first. After returning to the initial view, it records four seven-second phases, with a four-second settling interval before each. Compare Full (100% internal resolution), NoCloud (100% with volumetric clouds off), Reduced (70% with clouds) and Return (100% again). The final repeat helps identify drift. These commands only affect the test process.

Run `python3 tools/perf/summarize.py <flight-directory> --baseline <previous-flight-directory>` from the repository root. A single flight directory contains report.json and Profile*.csv. A parent directory of run* folders also works. The initial Delta or Ice phase is comparable to the original route. The later diagnostic phases need a matching script for a baseline. Use Slonk.Terrain.Streaming.SnowTransport and Slonk.Terrain.Streaming.RiverMargins to check downhill routing, slopes, outlet intersections and deposition.

### Packaged Mac results

Same M1 Pro, seed 5 cache and 1280 × 720 offscreen Metal SM5 Development configuration as R173. Both Metal targets cooked. Each route ran in a fresh process. A temporary namespace change for the unrelated Mac unity conflict in CornerPictures.cpp was reverted after compiling. The estuary and delta were rerun after limiting sand tint to clearer, submerged shoals. The inland river and glacier samples precede that last material adjustment.

| Site | R173 GPU | R174 GPU | R174 base pass | R174 frame p95 | R173 first wait | R174 first wait |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Delta | 221.7 ms | 135.0 ms | 90.8 ms | 142.9 ms | 144.1 s | 128.9 s |
| Glacier | 154.9 ms | 135.5 ms | 58.0 ms | 171.5 ms | 113.5 s | 162.9 s |
| Estuary | 123.1 ms | 97.7 ms | 61.0 ms | 107.8 ms | 64.5 s | 65.7 s |
| River | 164.0 ms | 141.5 ms | 98.6 ms | 152.5 ms | 243.4 s | 205.6 s |

GPU and base pass are medians of the initial six-second CSV regions. Frame p95 comes from the game recorder. First wait is the wall time until the view reaches target terrain detail after the jump. All four initial waits completed. The glacier was especially slow to refine. Both the 100 m and 400 m terrain grids took longer in its log, although only the fine grid routes snow. Isolate tile generation and queue delays before attributing the difference to any one change.

| Median GPU | Full | Clouds off | 70% with clouds | Full again |
| --- | ---: | ---: | ---: | ---: |
| Delta | 137.2 ms | 126.1 ms | 99.4 ms | 136.4 ms |
| Glacier | 140.6 ms | 104.1 ms | 111.1 ms | 140.7 ms |

The base pass still dominates the delta. It includes other visible geometry, so these measurements cannot isolate the water shader. At the glacier the cloud pass alone measured 33 ms at 100% and 32 ms at 70%. The game retains its normal settings. The short, single-run samples suggest where to profile next. They cannot establish a sustained speedup.

In the matched delta view, the lower crossing is gone and two projections flank the tip. The first fork is still too straight. One small outlet fades between the two camera heights. The estuary retains a color boundary and the glacier still has stepped margins on some slopes.

## R175 · River bends, ice streaks and terrain cost

### Surface changes

* Additional distributaries steer through broader bends on their way to the coast. Long channels on built fans also wander sideways with distance along the curve. Both endpoints stay fixed, and the center of a parent moves less than a quarter of its width. This preserves room for tributary junctions. The cached drainage graph stays the same. The change represents the shape after migration, with no time evolution during a session.
* The height and position of an inside bar now vary with the local gravel and drift fields. The crest is capped at 1.48 m above the prior bank profile. The shader varies the extent of exposed gravel, darkens tidal flats and carries the silt tint across the channel and sea salinity encodings.
* Negative UV7.x carries the downhill snow supply on glacier vertices. Reeds retain the positive range. Concentration and thickness control streaks and dark deposits where tributaries converge. Steep runs add cross fractures and thin melting margins expose more debris. These are visual approximations of moraines and icefalls. Actual debris trajectories are not tracked.
* The terrain shader fades three fine octaves between 650 m and 1.85 km, also fading them under open water. It skips fully filtered detail. The near texture layers fade by 1.15 km and earlier on oblique surfaces where a pixel covers a wide patch of ground. The distant swell normal stops evaluating once its contribution reaches zero. None of these settings changes output resolution or cloud quality.

### Measuring the first camera stop

The land solver now limits each tile's search for contributing valleys to its rectangle on the shared lattice. The search preserves row order, including at negative grid coordinates. Speculative work favors tiles in front of the camera. At low altitude its nominal search radius on the fine grid is 26 km, falling to 15 km with one prefetch slot. Each probe covers some surrounding ground. The coarser grids use scaled radii. Direct requests for the visible mesh still work outside that radius.

The [benchmark summarizer](../../tools/perf/summarize.py) reads the first terrain wait from stdout.log when available. Use the same single-stop flights as in R174. Compare the pawn, in-view and full refinement milestones separately. Terrain is progressively drawn while waiting. These measurements do not give the duration of a frozen frame.

The periodic `Land work` counters are cumulative for each grid. The summary uses the latest sample before the first wait ends. Counts may trail the wait's final tile count by several tiles. The queue time covers speculative tasks until execution. Wait time covers readers that find an unfinished tile, including any work they execute to complete it. Shape covers the tile solver and its dependencies. Snow covers snow seeding and transport. These worker times overlap and should not be added together. For a CPU trace, inspect `Slonk_TerrainShape` and `Slonk_TerrainSnow`.

### Packaged test results

R174 and R175 used the same cached seed 5 world, camera scripts, Mac Development configuration, M1 Pro, offscreen 1280 × 720 output and Metal SM5 runtime. Both Metal targets cooked. The temporary Mac unity workaround in CornerPictures.cpp was reverted after compiling. The first estuary launch crashed before writing a game log. Its macOS report showed the Unreal memory tracker in an AppKit startup call path also seen on earlier builds. The next launch completed. The table uses completed flights.

| Site | R174 on screen | R175 on screen | R174 full wait | R175 full wait | R174 GPU | R175 GPU | R175 base pass |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Delta | 82.0 s | 64.6 s | 128.9 s | 114.5 s | 135.0 ms | 131.5 ms | 88.2 ms |
| Glacier | 108.0 s | 47.6 s | 162.9 s | 80.5 s | 135.5 ms | 132.5 ms | 57.1 ms |
| Estuary | 45.9 s | 25.1 s | 65.7 s | 48.3 s | 97.7 ms | 94.7 ms | 58.2 ms |
| River | 137.8 s | 79.3 s | 205.6 s | 123.8 s | 141.5 ms | 139.3 ms | 97.3 ms |

GPU values are medians of the initial six-second stationary phases. A second independent glacier run reached the screen target at 44.0 s and full detail at 74.6 s, with a median GPU time of 131.7 ms. On the first glacier flight the last 100 m sample before the stop logged 65.442 worker seconds of shaping and 0.725 of snow processing. Scheduling, cache warmth and work on other grids also affect the total wait. These short runs do not establish how much each change saved. The delta base pass and the roughly 33 ms mountain cloud pass remain expensive.

The full Slonk.Land.Water check caught excessive drops at delta fronts. The final version rebuilds the offshore distance fields from the extended masks instead of offsetting individual distances. In the repeat test the worst excess drop over 50 m fell from 74.4 m to 52.9 m. 414 of 140,379 samples exceeded 25 m. Three of 557 channel ends still had intervening dry land. The test thresholds were unchanged. A thin channel also disappears at the high delta camera, and some ice edges still show steps.

## R176 · Surface shaders and cloud sampling

### Material selection

The chunk builder records coverage while writing vertex attributes. The game thread chooses a material when the mesh is installed. The specialized shaders come from the same terrain graph, share parameters and retain the same vertex displacement.

* Dry ground omits liquid shading. A river mask disqualifies a chunk even when the samples at its corners are dry. This preserves channels drawn between vertices.
* Open water requires every sample to be still water more than a meter deep, with no channel or iceberg. This variant skips the land textures and settlement search. The depth, liquid map, foam and sea ice still apply.
* The distant material handles the remaining chunks with edges at least 2.5 km long. It drops close detail textures and the three finest noise octaves. It retains analytic bank coverage, distant lights and the coastline. A coarse parent can temporarily stand in while the next level loads.
* Remaining chunks use the original mixed shader. Custom materials and bare spheres keep their supplied material. Set `slonk.Terrain.SurfaceVariants 0` before spawning a planet for an unspecialized control. `waitterrain` logs the material assignments on visible mesh components, including those outside the camera frustum. Counts measure chunks, not pixels.

Run `tools/planet_materials/terrain_material.py` in the Unreal Python build environment to rebuild all four assets together. The streaming component holds their soft references for cooking. The early pipeline pass requests all four on supported RHIs.

### Visibility and atmosphere

Secondary outlets keep their signed channel mask as the sampled wavelength rises past the limit for cutting a bed. The mask weight falls between 1.15 and 2.65 times the width and competes for the nearest river stem. The channel bed and the paired braids retain the earlier fade. The underlying drainage cache is unchanged.

Under sustained GPU pressure the stationary near-cloud view can now use up to 40% fewer samples than the earlier adaptive tier. The reduction fades with motion and respects low authored settings. High-altitude, giant planet, shadow and reflection settings are unchanged. Set `slonk.Clouds.TargetGpuMs 0` to disable automatic adjustment.

### Mac launch diagnostic

In several Development startup failures the main thread was in AppKit and `FLLMTracker::PopTag` while another thread was in `FLLMTracker::Clear` from `ProcessCommandLineInner` during PreInit. This suggests a race while Unreal disables its low-level memory tracker. The flight runner accepts `--keep-llm` to supply `-LLM` and avoid that shutdown path on this engine build. Use this for diagnosis only. It changes allocation tracking overhead. The normal command line and engine remain unchanged.

### Packaged test results

R175 and R176 used the same cached seed 5 world, camera scripts, Mac Development configuration, M1 Pro, offscreen 1280 × 720 output and Metal SM5 runtime. Both Metal targets cooked. The temporary Mac unity workaround in CornerPictures.cpp was reverted after compiling. The Xcode post-build touch step failed, so ApplePostBuildSync and WriteMetadata ran separately. The stage passed code signature verification and the executable UUIDs matched. The cook reported two host lookup warnings and a missing mannequin PoseSearch import.

| Site | R175 on screen | R176 on screen | R175 full wait | R176 full wait | R175 GPU | R176 GPU | R176 base pass |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Delta | 64.6 s | 66.2 s | 114.5 s | 116.0 s | 131.5 ms | 127.1 ms | 86.5 ms |
| Glacier | 47.6 s | 44.4 s | 80.5 s | 75.0 s | 132.5 ms | 111.4 ms | 49.1 ms |
| Estuary | 25.1 s | 23.3 s | 48.3 s | 45.3 s | 94.7 ms | 88.5 ms | 52.2 ms |
| River | 79.3 s | 82.0 s | 123.8 s | 128.5 s | 139.3 ms | 135.3 ms | 93.0 ms |

GPU figures are medians over six stationary seconds after terrain settled. These are single flights, so small differences can reflect run variability. Across all 11 camera stops Unreal reached the requested detail. The four recorded first views had zero median terrain detail debt. The slowest still took 128.5 seconds to reach full detail after the jump. Interactive performance remains well below 30 fps on this Mac.

The glacier cloud pass fell from 32.9 to 20.6 ms and its base pass from 57.1 to 49.15 ms. At the return camera with clouds off the GPU median fell from 102.3 to 92.6 ms. The estuary used 241 open-water chunks on the first stop and spent 52.2 ms in the base pass, down from 58.2 ms. In the overhead delta two narrow channels now continue to the shoreline. The lower fork is still too straight. The estuary corners, glacier steps, grain along cloud edges and repeating ripples at river level remain visible.

The prior climate material test expected zero ice even on rotating polar water worlds. The updated test verifies the three authored values (0, 0.5 and 1) and subsequent sky and ocean parameter changes on all four instances. That rerun and the streaming checks passed, along with six separate land and terrain regressions. The water check still found 3 dry ends among 557 channel ends. Of 140,379 steps across fan fronts, 414 exceeded 25 m of additional drop over 50 m and the maximum was 52.9 m. These match R175.

A separate R176 delta control used the full shader on all 534 chunks. With specialization enabled, 78 used the full shader, 69 dry, 20 water and 367 distant. The base pass measured 89.0 ms off and 86.5 ms on. Total GPU time was nearly equal at 127.3 and 127.1 ms. The two runs do not show a clear overall gain from specialization at this camera.

Three short launches with memory tracking enabled completed, as did the four ordinary packaged flights. This does not establish that the intermittent startup crash has been eliminated.
