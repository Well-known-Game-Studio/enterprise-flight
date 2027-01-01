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
python3 tools/perf/mac_planet_flight.py /tmp/revisit/run1 --land /path/to/dcfd49d5b8fefc64.land
python3 tools/perf/summarize.py /tmp/revisit --baseline /tmp/first
```

The runner puts its flight script and isolated profile inside the app sandbox, then saves the log, profile, CSV, phase report and screenshots in the output directory. It never clears driver caches. The seed 5 route goes from 400 km to a 2 km target, then requests a 500 m hover. The last capture returns to a fixed mountain direction 1.8 km above the local ground. Compare the last capture for shape and snow. The earlier views move with the ship and vary with frame rate. The cache file must match the seed and terrain version. Check the log for a hit and adoption before labeling a flight a revisit.

* `slonk.Terrain.Precache` requests material pipelines on supported game RHIs. Set it before world startup. The same asynchronous load includes nearby precipitation, lightning, spring and wildlife effect assets so their first use can reuse resident packages. Check the **Planet PSO** log for engine support, individual requests and pending work. Completion covers submitted requests only. The CSV counts misses across the whole frame, including unrelated passes.
* `slonk.Terrain.Adaptive` defaults to 1. A fast descent reduces speculative tile reads and parked meshes. Recent expensive terrain updates or memory pressure restrict concurrent builds. The pressure hold is four seconds and descent holds for two. Excess idle meshes shed their CPU buffers gradually. Active meshes and the handoff surface stay intact. Set 0 to compare with fixed caps.
* `slonk.Terrain.UploadMs` defaults to 2 ms per component update. This is a soft game-thread budget for applying completed chunks. A single ready chunk can exceed it. The oldest ready job goes first. Compare upload batch p95, worker latency, detail debt, parked targets, resident slots and process memory together. The resident count includes reusable meshes still holding buffers.
* `slonk.Terrain.Outcrops` controls the alpine relief and exposed rock. Set it before creating a planet, with 0 for the previous appearance or 1 for the new shapes. The two detail bands fade with sample spacing and on dry worlds. Ribs break through patchy snow without thinning the continuous snowpack. They do not alter the stored erosion model. Run `Slonk.Terrain.Streaming.` for budget recovery and terrain sampling checks.
