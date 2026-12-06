# Terrain benchmark: baseline-real

_The baseline before any terrain change (2026-12-05): branch terrain-measure, that is 95fdf4f with the benchmark's instrumentation and nothing else; the editor's -game (Development build) on an RTX 4090 and an i9-14900K with 64 GB. Made by tools/perf/terrain_bench.sh; its raw runs are not kept in the repository._

Settings: mode real, 3 runs, 1920x1080, EXEC="", 95fdf4f. 3 runs; each figure the median of the runs'.

## Arrive

15 s of wall time, 3304 frames.

| | |
|---|---|
| Frame | 4.39 |
| Frame p95 | 5.86 |
| Frame max | 23.34 |
| Game thread | 3.76 |
| Game thread p95 | 5.51 |
| Render thread | 4.18 |
| Render thread p95 | 5.42 |
| RHI thread | 1.57 |
| GPU | 2.85 |
| GPU p95 | 3.64 |
| Process memory max | 6320 |
| Terrain update (game thread) | 0.04 |
| Terrain update p95 | 0.08 |
| Chunk applied (game thread, each) | 0.12 |
| Chunk applied max | 0.54 |
| Chunks built | 240 |
| Build (worker, each) | 18.89 |
| Build p95 | 48.75 |
| Asked to landed | 56.32 |
| Asked to landed p95 | 780 |
| Asked to landed max | 867 |
|   waiting for a launch slot | 19.72 |
|   waiting for a launch slot p95 | 755 |
|   waiting for a worker | 0.01 |
|   built, waiting for an upload slot | 2.91 |
| Uploads a frame (max) | 6 |
| Chunks shown | 148 |
| Chunks shown max | 149 |
| Chunks built and kept | 253 |
| Chunks built and kept max | 253 |
| Deepest level shown | 6 |
| Builds wanted (queue) | 0 |
| Builds wanted max | 86 |
| Drawn coarser than wanted (detail debt) | 0 |
| Detail debt max | 24 |
| Chunk and set flips a second | 18 |
| Terrain configured again (every chunk rebuilt) | 0 |
| Scatter-carrying chunks rebuilt (times) | 0 |
| Frames over 33 ms | 0 |
| Frames over 100 ms | 0 |
| GPU memory in use max | 3858 |

A build's stages (the mean build's time in each; the share of all the builds' time):

| stage | mean ms | share |
|---|---|---|
| Structure | 20.11 | 83% |
| Slope | 0.00 | 0% |
| Refine | 0.00 | 0% |
| Scatter | 0.00 | 0% |
| Motes | 0.00 | 0% |
| Cover | 0.51 | 2% |
| Mesh | 3.52 | 15% |

Builds by depth (build and wait in ms; the stages' columns are the mean build's ms in each):

| depth | builds | build median | build p95 | asked to landed median | p95 | Structure | Slope | Refine | Scatter | Motes | Cover | Mesh |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 4 | 17.19 | 23.48 | 845 | 867 | 15.57 | 0.00 | 0.00 | 0.00 | 0.00 | 0.29 | 3.33 |
| 2 | 24 | 17.27 | 26.31 | 25.74 | 855 | 14.45 | 0.00 | 0.00 | 0.00 | 0.00 | 0.30 | 3.51 |
| 3 | 40 | 18.81 | 31.71 | 94.15 | 804 | 15.80 | 0.00 | 0.00 | 0.00 | 0.00 | 0.28 | 3.85 |
| 4 | 64 | 15.56 | 37.71 | 56.32 | 525 | 14.94 | 0.00 | 0.00 | 0.00 | 0.00 | 0.30 | 3.50 |
| 5 | 60 | 20.12 | 35.20 | 52.52 | 432 | 18.10 | 0.00 | 0.00 | 0.00 | 0.00 | 0.55 | 3.49 |
| 6 | 48 | 43.75 | 67.64 | 70.37 | 160 | 36.34 | 0.00 | 0.00 | 0.00 | 0.00 | 1.06 | 3.37 |

The GPU's passes (CSV capture; the median frame's ms):

| pass | ms |
|---|---|
| ShadowDepths | 0.45 |
| Unaccounted | 0.39 |
| Basepass | 0.27 |
| Translucency | 0.24 |
| Postprocessing | 0.20 |
| NaniteVisBuffer | 0.18 |
| VolumetricCloud | 0.15 |
| LumenReflections | 0.13 |
| RenderVelocities | 0.07 |
| RenderDeferredLighting | 0.06 |
| SkyAtmosphereLUTs | 0.06 |
| TAA | 0.05 |

The game thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| FEngineLoop::Tick | 14980 | 3306 |
| Frame | 14961 | 3306 |
| Tick_Engine | 10881 | 3306 |
| UWorld_Tick | 9202 | 3306 |
| TickCompletionEvents | 7845 | 23136 |
| ProcessUntilTasksComplete | 7793 | 23136 |
| Sync_RenderingThread | 2823 | 3305 |
| GameThreadWaitForTask | 2792 | 2049 |
| SpaceTarget | 1497 | 370160 |
| Body | 1450 | 916807 |
| FViewport_Draw | 1251 | 3305 |
| FActorComponentTickFunction::ExecuteTick | 1030 | 743625 |
| BeginRenderingViewFamily | 922 | 3305 |
| StarBody | 897 | 85930 |

The render thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Frame | 14953 | 3416 |
| SceneRender | 13804 | 3394 |
| FDeferredShadingSceneRenderer_Render | 11150 | 3305 |
| Scene | 9976 | 13306 |
| RenderGraphExecute | 2648 | 6720 |
| FDeferredShadingSceneRenderer_InitViews | 2477 | 3305 |
| WaitForTasks | 2448 | 6080 |
| WaitUntilTasksComplete | 2370 | 19834 |
| ProcessVisibilityTasks | 2249 | 3305 |
| WaitForVisibilityTasks | 2228 | 3305 |

The terrain's own timers, every thread (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Slonk_TerrainChunk | 5812 | 240 |
| Slonk_Chunk_Structure | 4828 | 240 |
| Slonk_Chunk_Mesh | 846 | 240 |
| Slonk_TerrainUpdateView | 182 | 3305 |
| Slonk_Chunk_Cover | 123 | 240 |
| Slonk_TerrainSelect | 108 | 3305 |
| Slonk_TerrainCollect | 33 | 3305 |
| Slonk_TerrainApply | 33 | 240 |
| Slonk_TerrainEvictParked | 3 | 413 |
| Slonk_TerrainLaunchBuilds | 2 | 3305 |
| Slonk_TerrainSolidRocks | 2 | 3305 |

## Orbit

25 s of wall time, 5322 frames.

| | |
|---|---|
| Frame | 4.69 |
| Frame p95 | 5.86 |
| Frame max | 8.78 |
| Game thread | 3.79 |
| Game thread p95 | 5.52 |
| Render thread | 4.49 |
| Render thread p95 | 5.75 |
| RHI thread | 1.61 |
| GPU | 3.81 |
| GPU p95 | 4.75 |
| Process memory max | 6294 |
| Terrain update (game thread) | 0.04 |
| Terrain update p95 | 0.06 |
| Chunk applied (game thread, each) | - |
| Chunk applied max | - |
| Chunks built | 0 |
| Build (worker, each) | - |
| Build p95 | - |
| Asked to landed | - |
| Asked to landed p95 | - |
| Asked to landed max | - |
|   waiting for a launch slot | - |
|   waiting for a launch slot p95 | - |
|   waiting for a worker | - |
|   built, waiting for an upload slot | - |
| Uploads a frame (max) | 0 |
| Chunks shown | 148 |
| Chunks shown max | 148 |
| Chunks built and kept | 253 |
| Chunks built and kept max | 253 |
| Deepest level shown | 6 |
| Builds wanted (queue) | 0 |
| Builds wanted max | 0 |
| Drawn coarser than wanted (detail debt) | 0 |
| Detail debt max | 0 |
| Chunk and set flips a second | 0 |
| Terrain configured again (every chunk rebuilt) | 0 |
| Scatter-carrying chunks rebuilt (times) | 0 |
| Frames over 33 ms | 0 |
| Frames over 100 ms | 0 |
| GPU memory in use max | 3858 |

The GPU's passes (CSV capture; the median frame's ms):

| pass | ms |
|---|---|
| Basepass | 0.89 |
| ShadowDepths | 0.45 |
| Unaccounted | 0.41 |
| Translucency | 0.31 |
| Postprocessing | 0.20 |
| VolumetricCloud | 0.19 |
| NaniteVisBuffer | 0.18 |
| LumenReflections | 0.14 |
| RenderVelocities | 0.10 |
| SkyAtmosphere | 0.09 |
| RenderDeferredLighting | 0.07 |
| SkyAtmosphereLUTs | 0.06 |
| TAA | 0.05 |

The game thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| FEngineLoop::Tick | 25002 | 5324 |
| Frame | 24972 | 5324 |
| Tick_Engine | 17844 | 5324 |
| UWorld_Tick | 15536 | 5324 |
| TickCompletionEvents | 13375 | 37262 |
| ProcessUntilTasksComplete | 13292 | 37262 |
| Sync_RenderingThread | 5085 | 5323 |
| GameThreadWaitForTask | 5040 | 3650 |
| SpaceTarget | 2964 | 596176 |
| Body | 2736 | 1475218 |
| FViewport_Draw | 1648 | 5323 |
| StarBody | 1537 | 138398 |
| SpaceStation | 1459 | 165013 |
| FActorComponentTickFunction::ExecuteTick | 1422 | 1197675 |

The render thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Frame | 24959 | 5324 |
| SceneRender | 23167 | 5323 |
| FDeferredShadingSceneRenderer_Render | 18983 | 5323 |
| Scene | 17200 | 21292 |
| WaitForTasks | 5242 | 11519 |
| FDeferredShadingSceneRenderer_InitViews | 5148 | 5323 |
| WaitUntilTasksComplete | 4996 | 32536 |
| ProcessVisibilityTasks | 4773 | 5323 |
| WaitForVisibilityTasks | 4736 | 5323 |
| RenderGraphExecute | 4183 | 10646 |

The terrain's own timers, every thread (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Slonk_TerrainUpdateView | 246 | 5323 |
| Slonk_TerrainSelect | 178 | 5323 |
| Slonk_TerrainEvictParked | 5 | 665 |
| Slonk_TerrainSolidRocks | 3 | 5323 |
| Slonk_TerrainLaunchBuilds | 2 | 5323 |
| Slonk_TerrainCollect | 0 | 5323 |

## Descent

61 s of wall time, 9946 frames.

| | |
|---|---|
| Frame | 5.42 |
| Frame p95 | 10.54 |
| Frame max | 501 |
| Game thread | 4.61 |
| Game thread p95 | 6.61 |
| Render thread | 5.16 |
| Render thread p95 | 10.50 |
| RHI thread | 1.85 |
| GPU | 3.08 |
| GPU p95 | 8.77 |
| Process memory max | 8835 |
| Terrain update (game thread) | 0.05 |
| Terrain update p95 | 0.14 |
| Chunk applied (game thread, each) | 0.18 |
| Chunk applied max | 5.74 |
| Chunks built | 433 |
| Build (worker, each) | 78.86 |
| Build p95 | 357 |
| Asked to landed | 148 |
| Asked to landed p95 | 1376 |
| Asked to landed max | 3907 |
|   waiting for a launch slot | 40.10 |
|   waiting for a launch slot p95 | 1101 |
|   waiting for a worker | 0.01 |
|   built, waiting for an upload slot | 5.09 |
| Uploads a frame (max) | 6 |
| Chunks shown | 148 |
| Chunks shown max | 309 |
| Chunks built and kept | 253 |
| Chunks built and kept max | 686 |
| Deepest level shown | 14 |
| Builds wanted (queue) | 0 |
| Builds wanted max | 179 |
| Drawn coarser than wanted (detail debt) | 0 |
| Detail debt max | 62 |
| Chunk and set flips a second | 12 |
| Terrain configured again (every chunk rebuilt) | 0 |
| Scatter-carrying chunks rebuilt (times) | 0 |
| Frames over 33 ms | 10 |
| Frames over 100 ms | 3 |
| GPU memory in use max | 5300 |

A build's stages (the mean build's time in each; the share of all the builds' time):

| stage | mean ms | share |
|---|---|---|
| Structure | 76.54 | 49% |
| Slope | 74.04 | 46% |
| Refine | 0.88 | 1% |
| Scatter | 1.17 | 1% |
| Motes | 0.00 | 0% |
| Cover | 1.13 | 1% |
| Mesh | 4.79 | 3% |

Builds by depth (build and wait in ms; the stages' columns are the mean build's ms in each):

| depth | builds | build median | build p95 | asked to landed median | p95 | Structure | Slope | Refine | Scatter | Motes | Cover | Mesh |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 5 | 20 | 16.67 | 37.82 | 20.46 | 41.71 | 16.11 | 0.00 | 0.00 | 0.00 | 0.00 | 0.37 | 3.64 |
| 6 | 32 | 19.51 | 57.12 | 52.45 | 187 | 23.97 | 0.00 | 0.00 | 0.00 | 0.00 | 0.36 | 4.57 |
| 7 | 76 | 64.39 | 82.88 | 73.75 | 107 | 58.19 | 0.00 | 0.00 | 0.00 | 0.00 | 1.45 | 4.66 |
| 8 | 61 | 66.45 | 85.25 | 75.37 | 124 | 62.21 | 0.00 | 0.00 | 0.00 | 0.00 | 1.45 | 4.63 |
| 9 | 44 | 85.81 | 1192 | 604 | 1830 | 279 | 0.00 | 0.00 | 0.00 | 0.00 | 1.52 | 5.51 |
| 10 | 44 | 81.55 | 98.46 | 263 | 567 | 76.57 | 0.00 | 0.00 | 0.00 | 0.00 | 1.25 | 5.36 |
| 11 | 31 | 338 | 381 | 675 | 1205 | 64.05 | 268 | 1.93 | 0.00 | 0.00 | 1.11 | 5.10 |
| 12 | 45 | 301 | 325 | 566 | 3658 | 53.85 | 237 | 1.70 | 6.30 | 0.00 | 0.95 | 4.44 |
| 13 | 60 | 293 | 320 | 751 | 1539 | 52.96 | 229 | 2.67 | 3.13 | 0.00 | 0.94 | 4.14 |
| 14 | 36 | 77.48 | 96.16 | 226 | 364 | 54.23 | 13.56 | 3.08 | 1.88 | 0.00 | 0.99 | 4.46 |

The GPU's passes (CSV capture; the median frame's ms):

| pass | ms |
|---|---|
| ShadowDepths | 0.47 |
| Unaccounted | 0.40 |
| Basepass | 0.40 |
| Translucency | 0.25 |
| Postprocessing | 0.20 |
| NaniteVisBuffer | 0.18 |
| VolumetricCloud | 0.15 |
| LumenReflections | 0.13 |
| RenderVelocities | 0.09 |
| RenderDeferredLighting | 0.06 |
| SkyAtmosphereLUTs | 0.06 |
| TAA | 0.05 |

The game thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| FEngineLoop::Tick | 60541 | 9948 |
| Frame | 60469 | 9948 |
| Tick_Engine | 44635 | 9948 |
| UWorld_Tick | 37393 | 9948 |
| TickCompletionEvents | 32535 | 69630 |
| ProcessUntilTasksComplete | 32352 | 69630 |
| Sync_RenderingThread | 12036 | 9947 |
| GameThreadWaitForTask | 11956 | 5813 |
| SpaceTarget | 6864 | 1114064 |
| Body | 6479 | 2797356 |
| FViewport_Draw | 5894 | 9947 |
| FActorComponentTickFunction::ExecuteTick | 4921 | 2238075 |
| BeginRenderingViewFamily | 4725 | 9947 |
| SendAllEndOfFrameUpdates | 4148 | 9948 |

The render thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Frame | 60440 | 11758 |
| SceneRender | 53647 | 11679 |
| FDeferredShadingSceneRenderer_Render | 44066 | 9947 |
| Scene | 39149 | 42578 |
| WaitForTasks | 13911 | 22662 |
| FDeferredShadingSceneRenderer_InitViews | 11786 | 9947 |
| WaitUntilTasksComplete | 11416 | 59214 |
| ProcessVisibilityTasks | 10959 | 9947 |
| WaitForVisibilityTasks | 10899 | 9947 |
| RenderGraphExecute | 9578 | 21703 |

The terrain's own timers, every thread (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Slonk_TerrainChunk | 71028 | 441 |
| Slonk_Chunk_Structure | 34479 | 441 |
| Slonk_Chunk_Slope | 33756 | 173 |
| Slonk_Chunk_Mesh | 2078 | 434 |
| Slonk_TerrainUpdateView | 731 | 9947 |
| Slonk_Chunk_Scatter | 550 | 142 |
| Slonk_Chunk_Cover | 508 | 434 |
| Slonk_TerrainSelect | 456 | 9947 |
| Slonk_Chunk_Refine | 411 | 168 |
| Slonk_TerrainCollect | 92 | 9947 |
| Slonk_TerrainApply | 91 | 433 |
| Slonk_TerrainEvictParked | 12 | 1243 |
| Slonk_TerrainLaunchBuilds | 9 | 9947 |
| Slonk_TerrainSolidRocks | 7 | 9947 |

## LowFlight

60 s of wall time, 6082 frames.

| | |
|---|---|
| Frame | 7.63 |
| Frame p95 | 19.99 |
| Frame max | 32.98 |
| Game thread | 5.31 |
| Game thread p95 | 7.89 |
| Render thread | 7.59 |
| Render thread p95 | 19.98 |
| RHI thread | 2.18 |
| GPU | 6.75 |
| GPU p95 | 17.80 |
| Process memory max | 11013 |
| Terrain update (game thread) | 0.26 |
| Terrain update p95 | 0.76 |
| Chunk applied (game thread, each) | 0.16 |
| Chunk applied max | 23.26 |
| Chunks built | 2167 |
| Build (worker, each) | 75.50 |
| Build p95 | 307 |
| Asked to landed | 92.23 |
| Asked to landed p95 | 9494 |
| Asked to landed max | 19111 |
|   waiting for a launch slot | 0.11 |
|   waiting for a launch slot p95 | 9170 |
|   waiting for a worker | 0.01 |
|   built, waiting for an upload slot | 4.92 |
| Uploads a frame (max) | 6 |
| Chunks shown | 664 |
| Chunks shown max | 716 |
| Chunks built and kept | 1301 |
| Chunks built and kept max | 1373 |
| Deepest level shown | 17 |
| Builds wanted (queue) | 4 |
| Builds wanted max | 231 |
| Drawn coarser than wanted (detail debt) | 1 |
| Detail debt max | 74 |
| Chunk and set flips a second | 409 |
| Terrain configured again (every chunk rebuilt) | 0 |
| Scatter-carrying chunks rebuilt (times) | 0 |
| Frames over 33 ms | 0 |
| Frames over 100 ms | 0 |
| GPU memory in use max | 5572 |

A build's stages (the mean build's time in each; the share of all the builds' time):

| stage | mean ms | share |
|---|---|---|
| Structure | 53.60 | 50% |
| Slope | 42.46 | 40% |
| Refine | 3.39 | 3% |
| Scatter | 1.64 | 2% |
| Motes | 0.04 | 0% |
| Cover | 0.90 | 1% |
| Mesh | 4.11 | 4% |

Builds by depth (build and wait in ms; the stages' columns are the mean build's ms in each):

| depth | builds | build median | build p95 | asked to landed median | p95 | Structure | Slope | Refine | Scatter | Motes | Cover | Mesh |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 8 | 23 | 72.47 | 89.09 | 15255 | 19053 | 67.68 | 0.00 | 0.00 | 0.00 | 0.00 | 1.78 | 4.37 |
| 9 | 37 | 75.19 | 1157 | 16611 | 17806 | 235 | 0.00 | 0.00 | 0.00 | 0.00 | 1.23 | 4.87 |
| 10 | 52 | 65.88 | 76.54 | 8836 | 15438 | 59.70 | 0.00 | 0.00 | 0.00 | 0.00 | 1.24 | 4.35 |
| 11 | 73 | 300 | 328 | 9016 | 11601 | 58.64 | 230 | 1.57 | 0.00 | 0.00 | 0.97 | 4.43 |
| 12 | 92 | 292 | 338 | 338 | 4044 | 53.29 | 223 | 1.65 | 7.05 | 0.00 | 0.93 | 4.08 |
| 13 | 164 | 291 | 328 | 302 | 2794 | 51.23 | 217 | 2.49 | 3.83 | 0.00 | 0.91 | 4.24 |
| 14 | 268 | 74.87 | 89.02 | 87.78 | 1765 | 50.52 | 12.34 | 2.93 | 2.13 | 0.00 | 0.88 | 4.15 |
| 15 | 541 | 74.30 | 85.78 | 85.14 | 398 | 48.57 | 12.63 | 3.35 | 1.35 | 0.06 | 0.86 | 4.03 |
| 16 | 856 | 72.90 | 82.89 | 83.19 | 261 | 49.32 | 10.41 | 4.25 | 1.10 | 0.05 | 0.87 | 4.10 |
| 17 | 50 | 68.92 | 79.38 | 87.15 | 277 | 48.53 | 6.05 | 5.98 | 0.49 | 0.01 | 0.87 | 4.30 |

The GPU's passes (CSV capture; the median frame's ms):

| pass | ms |
|---|---|
| Basepass | 2.12 |
| ShadowDepths | 0.96 |
| RenderVelocities | 0.59 |
| Unaccounted | 0.53 |
| Postprocessing | 0.20 |
| NaniteVisBuffer | 0.19 |
| SkyAtmosphereLUTs | 0.09 |
| VolumetricCloud | 0.08 |
| RenderDeferredLighting | 0.08 |
| LumenReflections | 0.07 |
| Lights | 0.06 |
| ShadowProjection | 0.06 |

The game thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| FEngineLoop::Tick | 60005 | 6084 |
| Frame | 59966 | 6084 |
| Tick_Engine | 31747 | 6084 |
| UWorld_Tick | 26281 | 6084 |
| Sync_RenderingThread | 25733 | 6083 |
| GameThreadWaitForTask | 25679 | 5698 |
| TickCompletionEvents | 23279 | 42582 |
| ProcessUntilTasksComplete | 23163 | 42582 |
| FViewport_Draw | 4560 | 6083 |
| Body | 4367 | 1813824 |
| SpaceTarget | 4029 | 681296 |
| BeginRenderingViewFamily | 3873 | 6083 |
| FActorComponentTickFunction::ExecuteTick | 3861 | 1368675 |
| SendAllEndOfFrameUpdates | 3531 | 6084 |

The render thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Frame | 59961 | 7069 |
| SceneRender | 56785 | 7010 |
| FDeferredShadingSceneRenderer_Render | 50334 | 6084 |
| Scene | 46479 | 31340 |
| WaitForTasks | 27985 | 9804 |
| FDeferredShadingSceneRenderer_InitViews | 27846 | 6084 |
| WaitUntilTasksComplete | 27795 | 39352 |
| ProcessVisibilityTasks | 27387 | 6084 |
| WaitForVisibilityTasks | 27222 | 6084 |
| VisibilityCommands | 8688 | 8737 |

The terrain's own timers, every thread (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Slonk_TerrainChunk | 225672 | 2166 |
| Slonk_Chunk_Structure | 113777 | 2159 |
| Slonk_Chunk_Slope | 89828 | 2048 |
| Slonk_Chunk_Mesh | 8914 | 2166 |
| Slonk_Chunk_Refine | 7218 | 2048 |
| Slonk_Chunk_Scatter | 3496 | 1970 |
| Slonk_TerrainUpdateView | 2129 | 6083 |
| Slonk_Chunk_Cover | 1936 | 2166 |
| Slonk_TerrainSelect | 1473 | 6083 |
| Slonk_TerrainCollect | 414 | 6083 |
| Slonk_TerrainApply | 411 | 2167 |
| Slonk_Chunk_Motes | 80 | 1447 |
| Slonk_TerrainEvictParked | 54 | 761 |
| Slonk_TerrainLaunchBuilds | 15 | 6083 |
| Slonk_TerrainSolidRocks | 7 | 6083 |

## FastFlight

30 s of wall time, 2155 frames.

| | |
|---|---|
| Frame | 13.86 |
| Frame p95 | 16.49 |
| Frame max | 28.40 |
| Game thread | 6.17 |
| Game thread p95 | 8.45 |
| Render thread | 13.86 |
| Render thread p95 | 16.48 |
| RHI thread | 2.19 |
| GPU | 12.03 |
| GPU p95 | 14.36 |
| Process memory max | 11139 |
| Terrain update (game thread) | 0.20 |
| Terrain update p95 | 0.63 |
| Chunk applied (game thread, each) | 0.15 |
| Chunk applied max | 0.76 |
| Chunks built | 1078 |
| Build (worker, each) | 225 |
| Build p95 | 405 |
| Asked to landed | 363 |
| Asked to landed p95 | 3590 |
| Asked to landed max | 24854 |
|   waiting for a launch slot | 161 |
|   waiting for a launch slot p95 | 3188 |
|   waiting for a worker | 0.01 |
|   built, waiting for an upload slot | 6.56 |
| Uploads a frame (max) | 6 |
| Chunks shown | 356 |
| Chunks shown max | 688 |
| Chunks built and kept | 903 |
| Chunks built and kept max | 1333 |
| Deepest level shown | 16 |
| Builds wanted (queue) | 122 |
| Builds wanted max | 186 |
| Drawn coarser than wanted (detail debt) | 33 |
| Detail debt max | 50 |
| Chunk and set flips a second | 286 |
| Terrain configured again (every chunk rebuilt) | 0 |
| Scatter-carrying chunks rebuilt (times) | 0 |
| Frames over 33 ms | 0 |
| Frames over 100 ms | 0 |
| GPU memory in use max | 5541 |

A build's stages (the mean build's time in each; the share of all the builds' time):

| stage | mean ms | share |
|---|---|---|
| Structure | 60.83 | 29% |
| Slope | 140 | 66% |
| Refine | 2.91 | 1% |
| Scatter | 3.27 | 2% |
| Motes | 0.00 | 0% |
| Cover | 0.97 | 0% |
| Mesh | 4.46 | 2% |

Builds by depth (build and wait in ms; the stages' columns are the mean build's ms in each):

| depth | builds | build median | build p95 | asked to landed median | p95 | Structure | Slope | Refine | Scatter | Motes | Cover | Mesh |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 10 | 11 | 74.54 | 86.39 | 17864 | 24854 | 71.09 | 0.00 | 0.00 | 0.00 | 0.00 | 1.02 | 4.46 |
| 11 | 47 | 362 | 407 | 7259 | 11609 | 70.39 | 283 | 1.66 | 0.00 | 0.00 | 1.05 | 4.54 |
| 12 | 140 | 342 | 417 | 831 | 4186 | 63.52 | 265 | 1.74 | 7.45 | 0.00 | 1.00 | 4.51 |
| 13 | 368 | 332 | 410 | 626 | 1859 | 61.28 | 258 | 2.72 | 3.87 | 0.00 | 0.97 | 4.48 |
| 14 | 513 | 84.09 | 105 | 186 | 367 | 58.58 | 14.03 | 3.50 | 2.18 | 0.00 | 0.95 | 4.43 |
| 15 | 4 | 83.71 | 87.84 | 110 | 127 | 59.17 | 14.89 | 4.24 | 0.93 | 0.04 | 0.59 | 4.41 |

The GPU's passes (CSV capture; the median frame's ms):

| pass | ms |
|---|---|
| Basepass | 2.18 |
| ShadowDepths | 1.99 |
| Unaccounted | 1.31 |
| VolumetricCloud | 0.71 |
| NaniteVisBuffer | 0.63 |
| RenderVelocities | 0.27 |
| Postprocessing | 0.21 |
| LumenReflections | 0.13 |
| SkyAtmosphereLUTs | 0.09 |
| RenderDeferredLighting | 0.08 |
| Lights | 0.05 |
| ShadowProjection | 0.05 |
| MotionBlur | 0.05 |

The game thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| FEngineLoop::Tick | 29998 | 2157 |
| Frame | 29981 | 2157 |
| Sync_RenderingThread | 16095 | 2156 |
| GameThreadWaitForTask | 16075 | 2128 |
| Tick_Engine | 13046 | 2157 |
| UWorld_Tick | 10661 | 2157 |
| TickCompletionEvents | 9465 | 15093 |
| ProcessUntilTasksComplete | 9420 | 15093 |
| Body | 2087 | 711918 |
| FViewport_Draw | 2042 | 2156 |
| BeginRenderingViewFamily | 1779 | 2156 |
| PlanetBody | 1673 | 122892 |
| SpaceTarget | 1664 | 241472 |
| SendAllEndOfFrameUpdates | 1644 | 2157 |

The render thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Frame | 29977 | 2639 |
| SceneRender | 28628 | 2623 |
| FDeferredShadingSceneRenderer_Render | 26129 | 2157 |
| Scene | 24990 | 11247 |
| FDeferredShadingSceneRenderer_InitViews | 17850 | 2157 |
| WaitForTasks | 17734 | 2321 |
| WaitUntilTasksComplete | 17715 | 13016 |
| ProcessVisibilityTasks | 17685 | 2157 |
| WaitForVisibilityTasks | 17663 | 2157 |
| VisibilityCommands | 2793 | 4269 |

The terrain's own timers, every thread (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Slonk_TerrainChunk | 230824 | 1086 |
| Slonk_Chunk_Slope | 151862 | 1069 |
| Slonk_Chunk_Structure | 66785 | 1086 |
| Slonk_Chunk_Mesh | 4882 | 1078 |
| Slonk_Chunk_Scatter | 3570 | 1019 |
| Slonk_Chunk_Refine | 3152 | 1066 |
| Slonk_Chunk_Cover | 1049 | 1078 |
| Slonk_TerrainUpdateView | 642 | 2156 |
| Slonk_TerrainSelect | 373 | 2156 |
| Slonk_TerrainCollect | 165 | 2156 |
| Slonk_TerrainApply | 163 | 1078 |
| Slonk_TerrainEvictParked | 23 | 269 |
| Slonk_TerrainLaunchBuilds | 15 | 2156 |
| Slonk_TerrainSolidRocks | 0 | 2156 |
| Slonk_Chunk_Motes | 0 | 4 |

## Ground

59 s of wall time, 5761 frames.

| | |
|---|---|
| Frame | 8.62 |
| Frame p95 | 17.91 |
| Frame max | 203 |
| Game thread | 5.18 |
| Game thread p95 | 7.63 |
| Render thread | 8.59 |
| Render thread p95 | 17.90 |
| RHI thread | 2.51 |
| GPU | 7.71 |
| GPU p95 | 15.89 |
| Process memory max | 11882 |
| Terrain update (game thread) | 0.32 |
| Terrain update p95 | 0.58 |
| Chunk applied (game thread, each) | 0.16 |
| Chunk applied max | 2.18 |
| Chunks built | 874 |
| Build (worker, each) | 88.28 |
| Build p95 | 384 |
| Asked to landed | 417 |
| Asked to landed p95 | 26570 |
| Asked to landed max | 42538 |
|   waiting for a launch slot | 258 |
|   waiting for a launch slot p95 | 26506 |
|   waiting for a worker | 0.01 |
|   built, waiting for an upload slot | 5.57 |
| Uploads a frame (max) | 6 |
| Chunks shown | 879 |
| Chunks shown max | 888 |
| Chunks built and kept | 1579 |
| Chunks built and kept max | 1592 |
| Deepest level shown | 20 |
| Builds wanted (queue) | 0 |
| Builds wanted max | 235 |
| Drawn coarser than wanted (detail debt) | 0 |
| Detail debt max | 67 |
| Chunk and set flips a second | 91 |
| Terrain configured again (every chunk rebuilt) | 0 |
| Scatter-carrying chunks rebuilt (times) | 0 |
| Frames over 33 ms | 7 |
| Frames over 100 ms | 4 |
| GPU memory in use max | 6069 |

A build's stages (the mean build's time in each; the share of all the builds' time):

| stage | mean ms | share |
|---|---|---|
| Structure | 73.46 | 51% |
| Slope | 60.04 | 42% |
| Refine | 3.73 | 3% |
| Scatter | 1.31 | 1% |
| Motes | 0.02 | 0% |
| Cover | 0.92 | 1% |
| Mesh | 4.53 | 3% |

Builds by depth (build and wait in ms; the stages' columns are the mean build's ms in each):

| depth | builds | build median | build p95 | asked to landed median | p95 | Structure | Slope | Refine | Scatter | Motes | Cover | Mesh |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 6 | 4 | 49.20 | 54.13 | 35117 | 35134 | 45.02 | 0.00 | 0.00 | 0.00 | 0.00 | 1.30 | 3.53 |
| 7 | 16 | 60.20 | 73.85 | 23897 | 42538 | 55.12 | 0.00 | 0.00 | 0.00 | 0.00 | 1.59 | 4.44 |
| 8 | 12 | 79.13 | 107 | 20851 | 42184 | 78.25 | 0.00 | 0.00 | 0.00 | 0.00 | 1.81 | 4.60 |
| 9 | 28 | 75.18 | 897 | 26642 | 39314 | 315 | 0.00 | 0.00 | 0.00 | 0.00 | 1.59 | 4.32 |
| 10 | 49 | 68.10 | 80.87 | 21478 | 38864 | 62.20 | 0.00 | 0.00 | 0.00 | 0.00 | 0.99 | 4.09 |
| 11 | 53 | 324 | 396 | 604 | 10226 | 64.13 | 253 | 1.28 | 0.00 | 0.00 | 0.78 | 3.93 |
| 12 | 44 | 343 | 391 | 951 | 8048 | 65.64 | 269 | 1.06 | 5.95 | 0.00 | 0.63 | 4.55 |
| 13 | 75 | 369 | 416 | 1312 | 6930 | 69.25 | 287 | 1.78 | 3.58 | 0.00 | 0.71 | 4.60 |
| 14 | 84 | 94.96 | 107 | 344 | 2663 | 68.90 | 16.05 | 2.29 | 2.16 | 0.00 | 0.76 | 4.57 |
| 15 | 84 | 92.67 | 105 | 279 | 2854 | 65.39 | 16.68 | 2.60 | 1.39 | 0.07 | 0.70 | 4.48 |
| 16 | 108 | 88.83 | 95.95 | 234 | 2649 | 63.95 | 13.13 | 4.01 | 1.28 | 0.06 | 0.88 | 4.54 |
| 17 | 112 | 83.85 | 90.83 | 154 | 2522 | 63.85 | 7.97 | 5.08 | 0.64 | 0.01 | 0.95 | 4.51 |
| 18 | 64 | 80.08 | 89.54 | 1406 | 2107 | 62.59 | 5.16 | 6.93 | 0.50 | 0.00 | 0.99 | 4.80 |
| 19 | 64 | 80.70 | 87.54 | 164 | 559 | 63.24 | 3.95 | 7.70 | 0.48 | 0.00 | 0.99 | 4.64 |
| 20 | 68 | 80.48 | 87.29 | 132 | 252 | 62.15 | 3.28 | 8.67 | 0.46 | 0.00 | 0.96 | 4.53 |

The GPU's passes (CSV capture; the median frame's ms):

| pass | ms |
|---|---|
| Basepass | 1.73 |
| ShadowDepths | 1.44 |
| Unaccounted | 0.61 |
| RenderVelocities | 0.56 |
| VolumetricCloud | 0.32 |
| Postprocessing | 0.21 |
| NaniteVisBuffer | 0.19 |
| Prepass | 0.17 |
| LumenReflections | 0.14 |
| RayTracingScene | 0.14 |
| RenderDeferredLighting | 0.11 |
| SkyAtmosphereLUTs | 0.08 |
| BeginOcclusionTests | 0.08 |
| LumenSceneUpdate | 0.06 |

The game thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| FEngineLoop::Tick | 59022 | 5763 |
| Frame | 58992 | 5763 |
| Tick_Engine | 29171 | 5763 |
| Sync_RenderingThread | 27298 | 5762 |
| GameThreadWaitForTask | 27245 | 5610 |
| UWorld_Tick | 24750 | 5763 |
| TickCompletionEvents | 21838 | 40335 |
| ProcessUntilTasksComplete | 21728 | 40335 |
| Body | 4057 | 1737909 |
| FViewport_Draw | 3590 | 5762 |
| SpaceTarget | 3456 | 645344 |
| PlanetBody | 3023 | 328434 |
| BeginRenderingViewFamily | 2862 | 5762 |
| SendAllEndOfFrameUpdates | 2588 | 5763 |

The render thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Frame | 58982 | 7024 |
| SceneRender | 55761 | 6968 |
| FDeferredShadingSceneRenderer_Render | 49656 | 5763 |
| Scene | 45011 | 30015 |
| WaitForTasks | 27732 | 12205 |
| WaitUntilTasksComplete | 27257 | 38857 |
| FDeferredShadingSceneRenderer_InitViews | 25970 | 5763 |
| ProcessVisibilityTasks | 25484 | 5763 |
| WaitForVisibilityTasks | 25280 | 5763 |
| VisibilityCommands | 11524 | 8604 |

The terrain's own timers, every thread (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Slonk_TerrainChunk | 125876 | 874 |
| Slonk_Chunk_Structure | 64160 | 870 |
| Slonk_Chunk_Slope | 52317 | 764 |
| Slonk_Chunk_Mesh | 3987 | 874 |
| Slonk_Chunk_Refine | 3258 | 764 |
| Slonk_TerrainUpdateView | 2226 | 5762 |
| Slonk_TerrainSelect | 1776 | 5762 |
| Slonk_Chunk_Scatter | 1150 | 711 |
| Slonk_Chunk_Cover | 813 | 874 |
| Slonk_TerrainCollect | 156 | 5762 |
| Slonk_TerrainApply | 155 | 874 |
| Slonk_TerrainSolidRocks | 80 | 5763 |
| Slonk_TerrainEvictParked | 47 | 720 |
| Slonk_Chunk_Motes | 14 | 504 |
| Slonk_TerrainLaunchBuilds | 13 | 5762 |

