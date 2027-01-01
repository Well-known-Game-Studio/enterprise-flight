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
