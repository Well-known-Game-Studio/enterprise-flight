# Planet first use

The first trip to a planet exercises two independent caches. The land cache stores a planet's erosion and drainage model. Unreal caches material shaders and graphics pipelines separately. A fresh land cache says nothing about the state of the graphics driver cache.

## How a visit works

* Nearby planets start their existing read-or-build job when terrain activates. A worker validates and unpacks a hit or generates, erodes and saves a miss. Rendering can use the procedural surface in the meantime. The job owns its input and result. Changing the planet discards the pending result.
* On the game thread, the planet adopts a ready model when it is safe for the ground to move. A late result near the ground waits until the view rises. A wormhole destination can prepare before arrival. The explicit `slonk.Land.Sync 1` capture mode still waits.
* For a visible surface, the old chunks stay out of the reuse pool until the new selection covers the view. One update hides the old meshes and shows the replacements. Hiding the planet also retires the old meshes. This protects a change of land model. It does not stitch mismatched detail levels or hold back the arrival of individual fine tiles.
* The game world requests fog and the two lightning post-processes at startup. Each cloud layer queues its map shaders as a group when its materials are created. In editor games, the renderer waits to **enable** the pass until shader jobs complete. This avoids both the default material and a blocking compile in the render-target draw. Cloud lightning can fall back to the cloud material. Cooked builds use cooked shaders and still stream the post-process assets.

## Reproduce

Use a Development Editor game, the real-time clock and a separate absolute user directory for each run. Put a copy of [the flight](../../tools/perf/planet_first_use.txt) in an empty output directory and replace `OUTPUT` in the copy with its absolute path. Use the same resolution, scalability settings and renderer across runs. For example, with the engine executable and paths set in the environment, run

```sh
"$EDITOR" "$PROJECT" -game -RenderOffscreen -windowed -ResX=1280 -ResY=720 -ForceRes \
  -NoVSync -NoSound -NoMicrophone -unattended -nop4 -nosplash -NoScreenMessages \
  -SaveToUserDir -UserDir="$RUN/user" -SlonkScript="$RUN/flight.txt" \
  -csvGpuStats -LogCmds="LogTemp Verbose" -abslog="$RUN/game.log"
```

For a return visit copy only the seed 5 land cache into the new user's `Saved/LandCache`. Generating a full model can outlast a short flight. Check for a completed cache file before using a run as a warm-up. Run flights separately from builds and automation tests.

1. Check the cache read time and the separate `adopted cached land` log. Look for `(worker)` and `Terrain.AdoptLand.ms` in the Spawn phase. `Terrain.HandoffChunks` counts the meshes retired together when the provisional surface was visible.
2. Check for the first cloud map draw and the cloud flash and fog passes becoming ready. Startup submission alone cannot establish that they rendered. Review the screenshots after the measured descent. The script forces fog and requests two lightning strikes after recording stops. A short flash can fall between screenshots.
3. Compare frame times as well as game-thread work in `report.json`. The debug teleport deliberately waits for a precise local terrain sample. Separate that StarshipPawn tick from the subsequent PlanetBody view update. Use the CSV for GPU time including the late VolumetricCloud column.
4. Run `Slonk.Terrain.LandHandoff` for the one-upload-per-update transition and hide/show case. `Slonk.Land.Cache` covers full-resolution packing, round trips, invalid data and eviction. Run `python3 -m unittest test_summarize` in `tools/perf` to check profiler parsing.

## Interpreting render stalls

In the installed UE 5.8.3 source, `PipelineStateCache::IsPSOPrecachingEnabled()` in `Runtime/RHI/Private/PipelineStateCache.cpp` returns false for `WITH_EDITOR`. Launching the editor with `-game` still uses that code path. Material shader readiness and a pipeline state cache hit are separate checks. Compare the CSV's graphics and compute misses with slow frames, allowing for the render queue. A nearby miss alone does not establish what blocked the frame.

To check the pipeline cache, repeat with a cooked Development game, the same feature level and the same seed. Record first and repeat visits separately. Keep the land cache state fixed while changing the graphics cache state. Avoid clearing a player's caches to do this. The performance summary reads `report.json` and `Profile*.csv` from each `run*` folder under a benchmark directory.

## Packaged Mac descent

Stage a Mac Development game using the same cook for both binaries when content is unchanged. Keep the app, Engine and Slonk together in the staged Mac folder. Once macOS has initialized the app container, run these from the checkout with a **new** output directory each time.

```sh
python3 tools/perf/mac_planet_flight.py /tmp/first/run1
python3 tools/perf/mac_planet_flight.py /tmp/revisit/run1 --land /tmp/first/run1/user/Saved/LandCache
python3 tools/perf/summarize.py /tmp/revisit --baseline /tmp/first
```

The runner puts its flight script and isolated profile inside the app sandbox, then saves the log, profile, CSV, phase report and screenshots in the output directory. It never clears driver caches. The seed 5 route goes from 400 km to a 2 km target, then requests a 500 m hover. The last capture returns to a fixed mountain direction 1.8 km above the local ground. Compare the last capture for shape and snow. The earlier views move with the ship and vary with frame rate. The timeout accounts for the waits and glides in each script. Use `--timeout 1800` to set a fixed 30-minute limit for a custom route. Pass a directory containing exactly one completed `.land` file or give the file path directly. The cache file must match the seed and terrain version. Check the log for a hit and adoption before labeling a flight a revisit.

* `slonk.Terrain.Precache` requests material pipelines on supported game RHIs. Set it before world startup. The same asynchronous load includes nearby precipitation, lightning, spring and wildlife effect assets so their first use can reuse resident packages. Check the **Planet PSO** log for engine support, individual requests and pending work. Completion covers submitted requests only. The CSV counts misses across the whole frame, including unrelated passes.
* `slonk.Terrain.Adaptive` defaults to 1. A fast descent reduces speculative tile reads and parked meshes. Recent expensive terrain updates or memory pressure restrict concurrent builds. The pressure hold is four seconds and descent holds for two. Excess idle meshes shed their CPU buffers gradually. Active meshes and the handoff surface stay intact. Set 0 to compare with fixed caps.
* `slonk.Terrain.UploadMs` defaults to 2 ms per component update. This is a soft game-thread budget for applying completed chunks. A single ready chunk can exceed it. The oldest ready job goes first. Compare upload batch p95, worker latency, detail debt, parked targets, resident slots and process memory together. The resident count includes reusable meshes still holding buffers.
* `slonk.Terrain.Outcrops` controls the two bands of outcrops. Set it before creating a planet, with 0 to disable them or 1 for full strength. The drainage and snow changes below are independent of this setting. The two detail bands fade with sample spacing and on dry worlds. Ribs break through patchy snow without thinning the continuous snowpack. They do not alter the stored erosion model. Run `Slonk.Terrain.Streaming.` for budget recovery and terrain sampling checks.

## Moving canyon descent

Run the [canyon flight](../../tools/perf/planet_canyon_descent.txt) from the checkout with a staged Mac Development game.

```sh
python3 tools/perf/mac_planet_flight.py /tmp/canyon/run1 --script tools/perf/planet_canyon_descent.txt
```

The ship starts above a seed 5 desert world. After the approach loads, the 16-second glide crosses about 5.3 km while descending from 6,200 m toward a 240 m target. The planner can raise the route to clear the hull. Check the `Glide done` line for actual altitude and minimum keel clearance. Compare the `CanyonDescent` phase with the final screenshot taken after terrain settles. A timeout in the second `waitterrain` means detail was still arriving. Keep frame capture off for timing runs.

## Mountain terrain and cloud sampling

The whole-planet erosion file still holds the same watershed data. Once the game has adopted it, local terrain tiles use drainage area to steepen small headwaters and grade larger valleys. The change fades over low relief and in dry climates. Long bands of resistant rock in planet coordinates modify the uplift target and slope above the tree line. Narrow cross folds fade before the coarse grid undersamples them. The solver reduces soil creep on divides, cuts more deeply where small tributaries meet and keeps the existing slope limit. The outlets remain fixed. Once the tile is ready, the outcrop displacement fades out to keep its channels open. The rock and snow masks use heights relative to an 800 m neighbourhood. Snow collects more readily in sheltered hollows and leaves exposed ribs visible near the snowline. Collision and render samples use the same height adjustment at equal sample spacing. A provisional surface on a first visit can still be quite different from the eroded one.

Cache reads and the long erosion solve use Unreal’s background thread pool where available. Parallel terrain sampling still shares the scheduler and uses small work units. Inspect the time to finish erosion as well as the longest frame and terrain update cost. A quick game thread alone does not rule out a rendering stall.

Run the extended route with a fresh profile to check the first visit, then repeat with the generated land file to compare eroded terrain.

```sh
python3 tools/perf/mac_planet_flight.py /tmp/cloud-first/run1 --script tools/perf/planet_clouds.txt
python3 tools/perf/mac_planet_flight.py /tmp/cloud-return/run1 --script tools/perf/planet_clouds.txt --land /tmp/cloud-first/run1/user/Saved/LandCache
```

The route holds the ship over the pass during three nine-second windows. **Stationary** uses adaptive samples, **Fixed** sets `slonk.Clouds.TargetGpuMs` to 0 for the authored sample counts, and **Restored** returns to the default 33.3 ms target. The target is a GPU feedback threshold. The actual frame rate also depends on other rendering costs. Check `Cloud.AuthoredScale` and `Cloud.ViewScale` alongside `GPU/VolumetricCloud` in the CSV. Both scales include the dense deck override. The view scale reports the setting applied after the component’s 0.02 update tolerance. Compare screenshots four and five for edge noise. Clouds can drift during the measurement. Inspect fast motion separately for temporal breakup.

Only low-altitude world clouds adapt. Higher rays, giant decks, reflections and shadow samples keep their original budgets. The controller uses smoothed GPU time, ignores unavailable timings and spikes above 500 ms, and restores quality more slowly than it cuts it. Under moderate load it retains at least 40% of the authored low-altitude scale, rising to 50% during fast flight or inside clouds. The usual minimum is 1.25. If smoothed GPU time stays above 2.2 times the target, a second adjustment ramps in over about 1.5 seconds. At maximum pressure the floors are 30% for a stationary view and 34% for flight or in-cloud views, with a minimum of 1.0. This adjustment unwinds over 2.5 seconds below 1.65 times the target. Neither minimum increases a lower authored value. Run `Slonk.Terrain.Streaming.` and `Slonk.Land.Shape` to check the controller, local relief, drainage and tile boundaries.

## Inspect mountain surfaces

Use the same land file for each build. [The ridge route](../../tools/perf/planet_ridges.txt) holds four cameras over the same pass at 540, 310, 64 and 19 metres above their local ground. The cameras face a fixed geographic point. Terrain changes can move both ends of the sight line. Check slopes, snow margins and distant cloud edges in the captures. Use the separate flight route for timing.

```sh
python3 tools/perf/mac_planet_flight.py /tmp/ridges/run1 --script tools/perf/planet_ridges.txt --land /tmp/cloud-first/run1/user/Saved/LandCache
```

The [terrain material source](../../tools/planet_materials/terrain_material.py) uses the mesh's hollow and ridge channel for sheltered snow and exposed stone. Its tilted beds and joints use periodic coordinates for continuity across chunks. Pixel derivatives soften snow margins and filter thin fractures. As one pixel approaches the width of a five-metre texture tile, or snow covers the surface, the material fades out the fine triplanar projections. Regenerate `M_PlanetTerrain` after editing the material source and recook before packaging. The whole-planet erosion cache remains compatible.

## Compare mountain ranges

Use [the range route](../../tools/perf/planet_ranges.txt) for a wide view of the terrain geometry. It reuses the pass from the ridge route. At each camera it calls `waitterrain` with a timeout, measures five seconds, then captures a frame. Check the log for `waitterrain:` and compare `Terrain.Visible` and `Terrain.DetailDebt` before judging the apparent sharpness of a ridge. A coarse placeholder can remain in view when the timeout expires. Compare flight performance separately with the descent route.

The same route logs three 16 km elevation profiles in the directions across the sunlight, toward the sun and away from it. Each `Terrain ahead` trace includes 401 points at 40 m spacing. The samples wait for terrain and run outside the timed phases. They read the height field directly, independent of the surface material. Keep the planet seed, time of day and direction the same when comparing runs.

```sh
python3 tools/perf/mac_planet_flight.py /tmp/ranges/run1 --script tools/perf/planet_ranges.txt --land /tmp/cloud-first/run1/user/Saved/LandCache
```

The erosion solve varies uplift, the slope limit and soil creep according to altitude, local relief, rainfall and rock resistance. A broad variation in rock strength along each fold changes both uplift and the final slope limit, alternating steep blocks with saddles. Small drainage basins hold steep spurs and larger streams grade the channels between them. The final slope limiter uses the lower cell to keep an apron beside water. On the finest grid, smoothing can leave hollows between watersheds. A bounded search from each low point raises the basin to its local spillway, using the unmodified tile and its margin. Mapped water, valley floors and lake beds are fixed. These changes affect local tiles. The planet-wide erosion file stays reusable.

The camera's speculative terrain budget is shared across the 100 m, 400 m and 1.6 km grids. A tile's priority comes from its closest probe. A chunk that needs a tile directly can still build it, and exact height queries can still block while the ground is being generated.

## Inspect ice and shorelines

[The water route](../../tools/perf/planet_waters.txt) samples polar pack ice, a delta, an estuary, a large river and the high pass. Use the same seed 5 land cache as the ridge route. The fixed cameras target the coordinates returned by `terrain goto delta`, `terrain goto estuary` and `terrain goto stream` on that planet. Regenerate the coordinates for another seed.

```sh
python3 tools/perf/mac_planet_flight.py /tmp/water/run1 --script tools/perf/planet_waters.txt --land /tmp/cloud-first/run1/user/Saved/LandCache
```

* `terrain goto packice 680 across` searches for a sunlit cold sea on a rotating water world. The material uses the climate's ice channel and a warped cell pattern to break the surface into floes with open leads. Tidally locked seas keep their continuous freeze.
* Icebergs are static visual geometry in the terrain mesh. Tabular, tilted and pinnacled forms use seven indexed rings with shared normals, with consistent fracture directions from waterline to crown. A seeded lattice assigns each centre to one chunk as the view refines. The centre must be over 120 metres of seawater, clear of lake and river channels. The mesh carries an ice marker and relative height in UV2 to tint the waterline and crown. They have no separate buoyancy, drift, collision or navigation model.
* On wet water worlds the resolved terrain estimates glacial ice thickness from the surrounding ground over 800 m and 1.6 km. The finest shaped tiles route a finite pulse of snow downhill. Well-fed troughs can fill by up to 140 m, capped at 88% of the available relief, and taper out up to 1,040 m below the local snowline. Isolated pockets get thinner cover and taper out 650 m below it. The same calculation runs for height queries before channels are cut. Negative UV2.y carries the normalized ice thickness where the canyon channel is unused. Negative UV7.x carries downhill supply under glacial ice. See [river and glacier profiling](planet-water-ice.md) for the first camera stop and tile timings. Compare the blue ice, its darker margins and the powder on the adjacent slopes. There is no glacier advance or calving simulation.
* The river solver varies channel width, bank rise and underwater shelves with bends and sediment. Long delta channels can split around a bar and rejoin at the downstream end. A rejoining arm shares the parent water level. New outlets start at the parent level and descend to the sea. See the [water and ice review](planet-water-ice.md) for the generation rules, visual references and close-up flights. The estuary widens towards its mouth and carries scour and sheltered water into the first 35 m of sea depth. The original drainage graph, discharge records and erosion cache are reusable.
* Run `Slonk.Terrain.Streaming.RiverMargins` and `Slonk.Terrain.Streaming.PackIce` for focused checks. Use `Slonk.Land.Water` and `Slonk.Land.Shape` for the longer river and drainage checks. Let them finish before capturing a flight. Inspect `waitterrain:` in each flight log and report any view that timed out with coarser chunks.

## Metal stalls on descent

`Config/Mac/MacEngine.ini` sets `r.AsyncPipelineCompile=2` at startup. In UE 5.8 the Mac branch of `FCompilePipelineStateTask::GetDesiredThread` schedules live pipeline work on background workers. Large river and terrain jobs also use these workers. The render thread can end up waiting for a missing pipeline while those jobs are still running. Mode 2 keeps file-cache precompilation asynchronous and handles on-demand misses inline. This is independent of requesting planet materials early. It does not eliminate pipeline misses.

The setting applies to the whole Mac project, including unrelated scenes. Inline creation can still hitch, particularly on a fresh driver cache. Compare the whole descent, a return visit, and other scenes after an engine or driver change. To test the engine default, remove the Mac override and restage. Confirm `r.AsyncPipelineCompile:2` in the normal package startup log. This is a read-only startup setting, so changing it during the scripted flight does not give a valid comparison.

For a diagnosis, check frame time, render thread time and PSO misses together. GPU pass timings may include idle gaps while new work is queued. A long translucency or lighting marker alone does not identify expensive shaders. Also check worker completion time and the climb when the first erosion result becomes active. The scripted arrival and climb use instant position changes.
