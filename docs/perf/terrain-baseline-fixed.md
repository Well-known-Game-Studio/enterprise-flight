# Terrain benchmark: baseline-fixed

_The baseline before any terrain change (2026-12-05): branch terrain-measure, that is 95fdf4f with the benchmark's instrumentation and nothing else; the editor's -game (Development build) on an RTX 4090 and an i9-14900K with 64 GB. Made by tools/perf/terrain_bench.sh; its raw runs are not kept in the repository._

Settings: mode fixed, 3 runs, 1920x1080, EXEC="", 95fdf4f. 3 runs; each figure the median of the runs'.

## Arrive

4.42 s of wall time, 900 frames.

| | |
|---|---|
| Frame | 4.58 |
| Frame p95 | 7.09 |
| Frame max | 26.65 |
| Game thread | 4.32 |
| Game thread p95 | 7.06 |
| Render thread | 4.13 |
| Render thread p95 | 5.44 |
| RHI thread | 1.64 |
| GPU | 2.83 |
| GPU p95 | 3.76 |
| Process memory max | 6314 |
| Terrain update (game thread) | 0.05 |
| Terrain update p95 | 0.36 |
| Chunk applied (game thread, each) | 0.13 |
| Chunk applied max | 0.35 |
| Chunks built | 240 |
| Build (worker, each) | 20.83 |
| Build p95 | 57.84 |
| Asked to landed | 74.21 |
| Asked to landed p95 | 822 |
| Asked to landed max | 898 |
|   waiting for a launch slot | 30.91 |
|   waiting for a launch slot p95 | 798 |
|   waiting for a worker | 0.01 |
|   built, waiting for an upload slot | 3.13 |
| Uploads a frame (max) | 6 |
| Chunks shown | 148 |
| Chunks shown max | 148 |
| Chunks built and kept | 253 |
| Chunks built and kept max | 253 |
| Deepest level shown | 6 |
| Builds wanted (queue) | 0 |
| Builds wanted max | 98 |
| Drawn coarser than wanted (detail debt) | 0 |
| Detail debt max | 26 |
| Chunk and set flips a second | 61 |
| Terrain configured again (every chunk rebuilt) | 0 |
| Scatter-carrying chunks rebuilt (times) | 0 |
| Frames over 33 ms | 0 |
| Frames over 100 ms | 0 |
| GPU memory in use max | 3857 |

A build's stages (the mean build's time in each; the share of all the builds' time):

| stage | mean ms | share |
|---|---|---|
| Structure | 23.06 | 82% |
| Slope | 0.00 | 0% |
| Refine | 0.00 | 0% |
| Scatter | 0.00 | 0% |
| Motes | 0.00 | 0% |
| Cover | 0.53 | 2% |
| Mesh | 4.36 | 16% |

Builds by depth (build and wait in ms; the stages' columns are the mean build's ms in each):

| depth | builds | build median | build p95 | asked to landed median | p95 | Structure | Slope | Refine | Scatter | Motes | Cover | Mesh |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 4 | 19.51 | 23.65 | 734 | 892 | 16.01 | 0.00 | 0.00 | 0.00 | 0.00 | 0.32 | 4.14 |
| 2 | 24 | 20.34 | 27.16 | 30.43 | 888 | 15.97 | 0.00 | 0.00 | 0.00 | 0.00 | 0.33 | 4.19 |
| 3 | 40 | 19.84 | 34.25 | 73.86 | 824 | 17.20 | 0.00 | 0.00 | 0.00 | 0.00 | 0.29 | 4.39 |
| 4 | 64 | 18.35 | 37.23 | 114 | 536 | 16.42 | 0.00 | 0.00 | 0.00 | 0.00 | 0.31 | 4.40 |
| 5 | 60 | 21.88 | 39.95 | 48.03 | 423 | 21.21 | 0.00 | 0.00 | 0.00 | 0.00 | 0.59 | 4.26 |
| 6 | 48 | 53.77 | 68.10 | 100 | 212 | 42.99 | 0.00 | 0.00 | 0.00 | 0.00 | 1.09 | 4.36 |

The GPU's passes (CSV capture; the median frame's ms):

| pass | ms |
|---|---|
| ShadowDepths | 0.45 |
| Unaccounted | 0.38 |
| Basepass | 0.27 |
| Translucency | 0.24 |
| Postprocessing | 0.20 |
| NaniteVisBuffer | 0.17 |
| VolumetricCloud | 0.16 |
| LumenReflections | 0.13 |
| RenderVelocities | 0.07 |
| RenderDeferredLighting | 0.06 |
| SkyAtmosphereLUTs | 0.06 |

The game thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| FEngineLoop::Tick | 4417 | 902 |
| Frame | 4412 | 902 |
| Tick_Engine | 3881 | 902 |
| UWorld_Tick | 3178 | 902 |
| TickCompletionEvents | 2810 | 6308 |
| ProcessUntilTasksComplete | 2795 | 6308 |
| Body | 709 | 309264 |
| PlanetBody | 620 | 51357 |
| FViewport_Draw | 592 | 901 |
| SpaceTarget | 538 | 100912 |
| BeginRenderingViewFamily | 497 | 901 |
| SendAllEndOfFrameUpdates | 448 | 901 |
| UWorld_SendAllEndOfFrameUpdates | 445 | 901 |
| DeferredRenderUpdates_GameThread | 429 | 901 |

The render thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Frame | 4410 | 1003 |
| SceneRender | 3538 | 992 |
| FDeferredShadingSceneRenderer_Render | 2769 | 901 |
| Scene | 2431 | 3692 |
| WaitForTasks | 782 | 3850 |
| RenderGraphExecute | 769 | 1903 |
| FRDGBuilder::CollectResources | 435 | 1801 |
| Nanite::DrawGeometry | 426 | 1859 |
| WorldTick | 344 | 901 |
| FDeferredShadingSceneRenderer_InitViews | 332 | 901 |

The terrain's own timers, every thread (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Slonk_TerrainChunk | 6725 | 240 |
| Slonk_Chunk_Structure | 5534 | 240 |
| Slonk_Chunk_Mesh | 1046 | 240 |
| Slonk_Chunk_Cover | 128 | 240 |
| Slonk_TerrainUpdateView | 82 | 901 |
| Slonk_TerrainCollect | 35 | 901 |
| Slonk_TerrainApply | 35 | 240 |
| Slonk_TerrainSelect | 32 | 901 |
| Slonk_TerrainLaunchBuilds | 1 | 901 |
| Slonk_TerrainEvictParked | 1 | 112 |
| Slonk_TerrainSolidRocks | 1 | 901 |

## Orbit

7.32 s of wall time, 1500 frames.

| | |
|---|---|
| Frame | 4.75 |
| Frame p95 | 6.59 |
| Frame max | 7.96 |
| Game thread | 4.28 |
| Game thread p95 | 6.65 |
| Render thread | 4.28 |
| Render thread p95 | 5.65 |
| RHI thread | 1.62 |
| GPU | 3.89 |
| GPU p95 | 4.75 |
| Process memory max | 6308 |
| Terrain update (game thread) | 0.05 |
| Terrain update p95 | 0.07 |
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
| GPU memory in use max | 3857 |

The GPU's passes (CSV capture; the median frame's ms):

| pass | ms |
|---|---|
| Basepass | 0.94 |
| ShadowDepths | 0.45 |
| Unaccounted | 0.39 |
| Translucency | 0.32 |
| Postprocessing | 0.20 |
| VolumetricCloud | 0.19 |
| NaniteVisBuffer | 0.18 |
| LumenReflections | 0.14 |
| RenderVelocities | 0.11 |
| SkyAtmosphere | 0.09 |
| RenderDeferredLighting | 0.07 |
| SkyAtmosphereLUTs | 0.06 |

The game thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| FEngineLoop::Tick | 7323 | 1502 |
| Frame | 7315 | 1502 |
| Tick_Engine | 6256 | 1502 |
| UWorld_Tick | 5384 | 1502 |
| TickCompletionEvents | 4781 | 10508 |
| ProcessUntilTasksComplete | 4758 | 10508 |
| Body | 1266 | 514843 |
| PlanetBody | 1072 | 85557 |
| SpaceTarget | 969 | 168112 |
| FViewport_Draw | 694 | 1501 |
| BeginRenderingViewFamily | 538 | 1501 |
| Sync_RenderingThread | 471 | 1501 |
| GameThreadWaitForTask | 463 | 566 |
| SendAllEndOfFrameUpdates | 458 | 1501 |

The render thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Frame | 7310 | 1502 |
| SceneRender | 6088 | 1501 |
| FDeferredShadingSceneRenderer_Render | 4827 | 1501 |
| Scene | 4341 | 6001 |
| WaitForTasks | 1474 | 6827 |
| RenderGraphExecute | 1264 | 3001 |
| FDeferredShadingSceneRenderer_InitViews | 902 | 1501 |
| WaitUntilTasksComplete | 798 | 9091 |
| ProcessVisibilityTasks | 779 | 1501 |
| WaitForVisibilityTasks | 771 | 1501 |

The terrain's own timers, every thread (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Slonk_TerrainUpdateView | 78 | 1501 |
| Slonk_TerrainSelect | 54 | 1501 |
| Slonk_TerrainEvictParked | 1 | 188 |
| Slonk_TerrainSolidRocks | 1 | 1501 |
| Slonk_TerrainLaunchBuilds | 1 | 1501 |
| Slonk_TerrainCollect | 0 | 1501 |

## Descent

20 s of wall time, 3600 frames.

| | |
|---|---|
| Frame | 5.04 |
| Frame p95 | 7.45 |
| Frame max | 267 |
| Game thread | 4.81 |
| Game thread p95 | 7.22 |
| Render thread | 4.38 |
| Render thread p95 | 6.01 |
| RHI thread | 1.71 |
| GPU | 3.05 |
| GPU p95 | 5.10 |
| Process memory max | 8232 |
| Terrain update (game thread) | 0.05 |
| Terrain update p95 | 0.28 |
| Chunk applied (game thread, each) | 0.20 |
| Chunk applied max | 6.14 |
| Chunks built | 324 |
| Build (worker, each) | 66.39 |
| Build p95 | 335 |
| Asked to landed | 159 |
| Asked to landed p95 | 905 |
| Asked to landed max | 1669 |
|   waiting for a launch slot | 56.04 |
|   waiting for a launch slot p95 | 632 |
|   waiting for a worker | 0.01 |
|   built, waiting for an upload slot | 3.34 |
| Uploads a frame (max) | 6 |
| Chunks shown | 148 |
| Chunks shown max | 227 |
| Chunks built and kept | 253 |
| Chunks built and kept max | 577 |
| Deepest level shown | 14 |
| Builds wanted (queue) | 0 |
| Builds wanted max | 214 |
| Drawn coarser than wanted (detail debt) | 0 |
| Detail debt max | 67 |
| Chunk and set flips a second | 23 |
| Terrain configured again (every chunk rebuilt) | 0 |
| Scatter-carrying chunks rebuilt (times) | 0 |
| Frames over 33 ms | 11 |
| Frames over 100 ms | 2 |
| GPU memory in use max | 5780 |

A build's stages (the mean build's time in each; the share of all the builds' time):

| stage | mean ms | share |
|---|---|---|
| Structure | 76.80 | 63% |
| Slope | 39.18 | 32% |
| Refine | 0.45 | 0% |
| Scatter | 0.51 | 0% |
| Motes | 0.00 | 0% |
| Cover | 1.15 | 1% |
| Mesh | 4.52 | 4% |

Builds by depth (build and wait in ms; the stages' columns are the mean build's ms in each):

| depth | builds | build median | build p95 | asked to landed median | p95 | Structure | Slope | Refine | Scatter | Motes | Cover | Mesh |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 5 | 20 | 17.86 | 42.55 | 26.74 | 193 | 17.24 | 0.00 | 0.00 | 0.00 | 0.00 | 0.35 | 4.13 |
| 6 | 20 | 20.96 | 58.67 | 49.86 | 73.46 | 27.38 | 0.00 | 0.00 | 0.00 | 0.00 | 0.53 | 4.29 |
| 7 | 74 | 62.28 | 77.97 | 78.11 | 391 | 56.48 | 0.00 | 0.00 | 0.00 | 0.00 | 1.44 | 4.60 |
| 8 | 56 | 60.43 | 79.56 | 145 | 255 | 56.76 | 0.00 | 0.00 | 0.00 | 0.00 | 1.37 | 4.50 |
| 9 | 49 | 71.34 | 798 | 622 | 1367 | 215 | 0.00 | 0.00 | 0.00 | 0.00 | 1.32 | 4.72 |
| 10 | 36 | 68.22 | 76.21 | 208 | 377 | 62.77 | 0.00 | 0.00 | 0.00 | 0.00 | 1.09 | 4.60 |
| 11 | 23 | 313 | 337 | 523 | 929 | 60.65 | 249 | 1.77 | 0.00 | 0.00 | 1.05 | 4.49 |
| 12 | 16 | 288 | 297 | 563 | 838 | 54.31 | 220 | 1.65 | 5.67 | 0.00 | 0.92 | 4.34 |
| 13 | 17 | 284 | 299 | 533 | 987 | 54.16 | 221 | 2.39 | 3.15 | 0.00 | 0.94 | 4.36 |
| 14 | 16 | 71.72 | 78.27 | 159 | 234 | 50.44 | 12.06 | 2.82 | 1.78 | 0.00 | 0.91 | 4.34 |

The GPU's passes (CSV capture; the median frame's ms):

| pass | ms |
|---|---|
| ShadowDepths | 0.47 |
| Basepass | 0.41 |
| Unaccounted | 0.39 |
| Translucency | 0.25 |
| Postprocessing | 0.20 |
| NaniteVisBuffer | 0.17 |
| VolumetricCloud | 0.15 |
| LumenReflections | 0.13 |
| RenderVelocities | 0.09 |
| RenderDeferredLighting | 0.06 |
| SkyAtmosphereLUTs | 0.06 |

The game thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| FEngineLoop::Tick | 20271 | 3602 |
| Frame | 20252 | 3602 |
| Tick_Engine | 17193 | 3602 |
| UWorld_Tick | 13931 | 3602 |
| TickCompletionEvents | 12326 | 25208 |
| ProcessUntilTasksComplete | 12263 | 25208 |
| Body | 2965 | 1235143 |
| FViewport_Draw | 2857 | 3601 |
| PlanetBody | 2590 | 205257 |
| BeginRenderingViewFamily | 2457 | 3601 |
| SendAllEndOfFrameUpdates | 2258 | 3602 |
| UWorld_SendAllEndOfFrameUpdates | 2245 | 3602 |
| SpaceTarget | 2240 | 403312 |
| DeferredRenderUpdates_GameThread | 2174 | 3601 |

The render thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Frame | 20241 | 5331 |
| SceneRender | 15932 | 5269 |
| FDeferredShadingSceneRenderer_Render | 12515 | 3602 |
| Scene | 10632 | 16671 |
| WaitForTasks | 4166 | 16802 |
| RenderGraphExecute | 3409 | 8931 |
| WorldTick | 1829 | 3601 |
| FRDGBuilder::CollectResources | 1790 | 7202 |
| Nanite::DrawGeometry | 1736 | 8010 |
| DiffuseIndirectAndAO | 1379 | 14745 |

The terrain's own timers, every thread (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Slonk_TerrainChunk | 40687 | 332 |
| Slonk_Chunk_Structure | 25259 | 332 |
| Slonk_Chunk_Slope | 13225 | 75 |
| Slonk_Chunk_Mesh | 1471 | 325 |
| Slonk_Chunk_Cover | 377 | 325 |
| Slonk_TerrainUpdateView | 299 | 3601 |
| Slonk_Chunk_Scatter | 170 | 49 |
| Slonk_TerrainSelect | 165 | 3601 |
| Slonk_Chunk_Refine | 150 | 72 |
| Slonk_TerrainCollect | 64 | 3601 |
| Slonk_TerrainApply | 63 | 324 |
| Slonk_TerrainLaunchBuilds | 5 | 3601 |
| Slonk_TerrainEvictParked | 4 | 450 |
| Slonk_TerrainSolidRocks | 2 | 3601 |

## LowFlight

24 s of wall time, 3602 frames.

| | |
|---|---|
| Frame | 6.32 |
| Frame p95 | 8.53 |
| Frame max | 27.93 |
| Game thread | 5.72 |
| Game thread p95 | 7.94 |
| Render thread | 5.98 |
| Render thread p95 | 8.17 |
| RHI thread | 2.00 |
| GPU | 5.35 |
| GPU p95 | 7.35 |
| Process memory max | 9727 |
| Terrain update (game thread) | 0.28 |
| Terrain update p95 | 0.75 |
| Chunk applied (game thread, each) | 0.21 |
| Chunk applied max | 22.49 |
| Chunks built | 1849 |
| Build (worker, each) | 73.65 |
| Build p95 | 288 |
| Asked to landed | 168 |
| Asked to landed p95 | 2034 |
| Asked to landed max | 24779 |
|   waiting for a launch slot | 87.20 |
|   waiting for a launch slot p95 | 1757 |
|   waiting for a worker | 0.01 |
|   built, waiting for an upload slot | 3.17 |
| Uploads a frame (max) | 4 |
| Chunks shown | 415 |
| Chunks shown max | 495 |
| Chunks built and kept | 1006 |
| Chunks built and kept max | 1103 |
| Deepest level shown | 17 |
| Builds wanted (queue) | 167 |
| Builds wanted max | 306 |
| Drawn coarser than wanted (detail debt) | 54 |
| Detail debt max | 95 |
| Chunk and set flips a second | 937 |
| Terrain configured again (every chunk rebuilt) | 0 |
| Scatter-carrying chunks rebuilt (times) | 0 |
| Frames over 33 ms | 0 |
| Frames over 100 ms | 0 |
| GPU memory in use max | 4992 |

A build's stages (the mean build's time in each; the share of all the builds' time):

| stage | mean ms | share |
|---|---|---|
| Structure | 51.48 | 52% |
| Slope | 36.55 | 37% |
| Refine | 3.57 | 4% |
| Scatter | 1.69 | 2% |
| Motes | 0.04 | 0% |
| Cover | 0.89 | 1% |
| Mesh | 4.48 | 5% |

Builds by depth (build and wait in ms; the stages' columns are the mean build's ms in each):

| depth | builds | build median | build p95 | asked to landed median | p95 | Structure | Slope | Refine | Scatter | Motes | Cover | Mesh |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 10 | 2 | 59.25 | 62.57 | 24663 | 24779 | 53.38 | 0.00 | 0.00 | 0.00 | 0.00 | 1.37 | 4.47 |
| 11 | 25 | 282 | 294 | 11244 | 22697 | 55.16 | 221 | 1.66 | 0.00 | 0.00 | 1.06 | 4.39 |
| 12 | 56 | 290 | 305 | 1806 | 8737 | 54.39 | 222 | 1.61 | 6.99 | 0.00 | 0.93 | 4.42 |
| 13 | 138 | 285 | 300 | 1518 | 3405 | 53.16 | 220 | 2.38 | 3.77 | 0.00 | 0.91 | 4.42 |
| 14 | 244 | 74.56 | 80.03 | 357 | 1429 | 51.94 | 12.44 | 2.84 | 2.17 | 0.00 | 0.90 | 4.44 |
| 15 | 509 | 74.35 | 79.29 | 194 | 837 | 51.32 | 12.86 | 3.35 | 1.40 | 0.07 | 0.88 | 4.48 |
| 16 | 829 | 71.83 | 77.52 | 108 | 334 | 50.82 | 10.32 | 4.20 | 1.11 | 0.05 | 0.87 | 4.47 |
| 17 | 42 | 68.31 | 72.43 | 95.75 | 401 | 50.00 | 6.16 | 5.84 | 0.50 | 0.01 | 0.90 | 4.68 |

The GPU's passes (CSV capture; the median frame's ms):

| pass | ms |
|---|---|
| Basepass | 1.39 |
| ShadowDepths | 0.81 |
| Unaccounted | 0.51 |
| RenderVelocities | 0.33 |
| Postprocessing | 0.20 |
| NaniteVisBuffer | 0.18 |
| SkyAtmosphereLUTs | 0.09 |
| RenderDeferredLighting | 0.08 |
| VolumetricCloud | 0.08 |
| LumenReflections | 0.07 |
| Lights | 0.06 |
| ShadowProjection | 0.06 |

The game thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| FEngineLoop::Tick | 23691 | 3604 |
| Frame | 23669 | 3604 |
| Tick_Engine | 20250 | 3604 |
| UWorld_Tick | 16426 | 3604 |
| TickCompletionEvents | 14741 | 25222 |
| ProcessUntilTasksComplete | 14671 | 25222 |
| FViewport_Draw | 3274 | 3603 |
| Body | 3134 | 1235829 |
| PlanetBody | 2867 | 205371 |
| BeginRenderingViewFamily | 2858 | 3603 |
| SendAllEndOfFrameUpdates | 2647 | 3604 |
| UWorld_SendAllEndOfFrameUpdates | 2632 | 3604 |
| DeferredRenderUpdates_GameThread | 2548 | 3603 |
| FActorComponentTickFunction::ExecuteTick | 2348 | 810675 |

The render thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Frame | 23663 | 3797 |
| SceneRender | 20445 | 3754 |
| FDeferredShadingSceneRenderer_Render | 16633 | 3603 |
| Scene | 14580 | 18165 |
| WaitForTasks | 4800 | 7466 |
| RenderGraphExecute | 3813 | 7399 |
| FDeferredShadingSceneRenderer_InitViews | 3640 | 3603 |
| WaitUntilTasksComplete | 3408 | 21896 |
| ProcessVisibilityTasks | 3371 | 3603 |
| WaitForVisibilityTasks | 3306 | 3603 |

The terrain's own timers, every thread (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Slonk_TerrainChunk | 182227 | 1857 |
| Slonk_Chunk_Structure | 94641 | 1850 |
| Slonk_Chunk_Slope | 67479 | 1849 |
| Slonk_Chunk_Mesh | 8251 | 1850 |
| Slonk_Chunk_Refine | 6561 | 1845 |
| Slonk_Chunk_Scatter | 3112 | 1820 |
| Slonk_Chunk_Cover | 1643 | 1849 |
| Slonk_TerrainUpdateView | 1368 | 3603 |
| Slonk_TerrainSelect | 768 | 3603 |
| Slonk_TerrainCollect | 427 | 3603 |
| Slonk_TerrainApply | 424 | 1849 |
| Slonk_Chunk_Motes | 78 | 1382 |
| Slonk_TerrainEvictParked | 35 | 450 |
| Slonk_TerrainLaunchBuilds | 35 | 3603 |
| Slonk_TerrainSolidRocks | 4 | 3603 |

## FastFlight

11 s of wall time, 1800 frames.

| | |
|---|---|
| Frame | 5.58 |
| Frame p95 | 7.65 |
| Frame max | 58.05 |
| Game thread | 5.36 |
| Game thread p95 | 7.22 |
| Render thread | 5.29 |
| Render thread p95 | 6.64 |
| RHI thread | 1.94 |
| GPU | 4.53 |
| GPU p95 | 5.45 |
| Process memory max | 9773 |
| Terrain update (game thread) | 0.14 |
| Terrain update p95 | 0.40 |
| Chunk applied (game thread, each) | 0.16 |
| Chunk applied max | 0.35 |
| Chunks built | 375 |
| Build (worker, each) | 277 |
| Build p95 | 375 |
| Asked to landed | 565 |
| Asked to landed p95 | 9432 |
| Asked to landed max | 36862 |
|   waiting for a launch slot | 263 |
|   waiting for a launch slot p95 | 9362 |
|   waiting for a worker | 0.01 |
|   built, waiting for an upload slot | 2.99 |
| Uploads a frame (max) | 5 |
| Chunks shown | 228 |
| Chunks shown max | 477 |
| Chunks built and kept | 728 |
| Chunks built and kept max | 1089 |
| Deepest level shown | 16 |
| Builds wanted (queue) | 145 |
| Builds wanted max | 186 |
| Drawn coarser than wanted (detail debt) | 43 |
| Detail debt max | 55 |
| Chunk and set flips a second | 323 |
| Terrain configured again (every chunk rebuilt) | 0 |
| Scatter-carrying chunks rebuilt (times) | 0 |
| Frames over 33 ms | 4 |
| Frames over 100 ms | 0 |
| GPU memory in use max | 4992 |

A build's stages (the mean build's time in each; the share of all the builds' time):

| stage | mean ms | share |
|---|---|---|
| Structure | 56.23 | 24% |
| Slope | 163 | 71% |
| Refine | 2.29 | 1% |
| Scatter | 3.38 | 1% |
| Motes | 0.00 | 0% |
| Cover | 0.94 | 0% |
| Mesh | 4.28 | 2% |

Builds by depth (build and wait in ms; the stages' columns are the mean build's ms in each):

| depth | builds | build median | build p95 | asked to landed median | p95 | Structure | Slope | Refine | Scatter | Motes | Cover | Mesh |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 9 | 6 | 70.21 | 79.26 | 36482 | 36862 | 65.88 | 0.00 | 0.00 | 0.00 | 0.00 | 1.11 | 4.40 |
| 10 | 24 | 65.55 | 76.43 | 9361 | 29519 | 60.03 | 0.00 | 0.00 | 0.00 | 0.00 | 1.18 | 4.04 |
| 11 | 38 | 310 | 370 | 1693 | 4339 | 61.91 | 241 | 1.68 | 0.00 | 0.00 | 1.03 | 4.06 |
| 12 | 87 | 298 | 386 | 613 | 2519 | 57.85 | 240 | 1.68 | 6.74 | 0.00 | 0.94 | 4.25 |
| 13 | 130 | 284 | 375 | 632 | 1319 | 56.42 | 235 | 2.62 | 3.80 | 0.00 | 0.91 | 4.39 |
| 14 | 91 | 72.11 | 82.73 | 154 | 312 | 49.91 | 12.18 | 3.30 | 1.99 | 0.00 | 0.91 | 4.31 |
| 15 | 2 | 76.39 | 76.39 | 183 | 183 | 52.12 | 13.61 | 3.18 | 0.89 | 0.05 | 0.67 | 3.96 |
| 16 | 3 | 70.96 | 74.64 | 114 | 135 | 49.92 | 10.31 | 4.69 | 1.02 | 0.05 | 0.92 | 4.71 |

The GPU's passes (CSV capture; the median frame's ms):

| pass | ms |
|---|---|
| Basepass | 0.74 |
| ShadowDepths | 0.70 |
| Unaccounted | 0.51 |
| VolumetricCloud | 0.20 |
| Postprocessing | 0.20 |
| NaniteVisBuffer | 0.18 |
| RenderVelocities | 0.15 |
| LumenReflections | 0.13 |
| SkyAtmosphereLUTs | 0.09 |
| RenderDeferredLighting | 0.08 |
| RayTracingScene | 0.06 |
| ShadowProjection | 0.05 |

The game thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| FEngineLoop::Tick | 10967 | 1802 |
| Frame | 10956 | 1802 |
| Tick_Engine | 9507 | 1802 |
| UWorld_Tick | 7866 | 1802 |
| TickCompletionEvents | 7029 | 12608 |
| ProcessUntilTasksComplete | 6995 | 12608 |
| Body | 1539 | 617743 |
| PlanetBody | 1409 | 102657 |
| FViewport_Draw | 1385 | 1801 |
| BeginRenderingViewFamily | 1178 | 1801 |
| FActorComponentTickFunction::ExecuteTick | 1174 | 405225 |
| SpaceTarget | 1130 | 201712 |
| SendAllEndOfFrameUpdates | 1073 | 1802 |
| UWorld_SendAllEndOfFrameUpdates | 1064 | 1802 |

The render thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Frame | 10950 | 3100 |
| SceneRender | 9458 | 3050 |
| FDeferredShadingSceneRenderer_Render | 7437 | 1801 |
| Scene | 6439 | 10250 |
| RenderGraphExecute | 2019 | 4900 |
| WaitForTasks | 1712 | 4760 |
| FRDGBuilder::CollectResources | 1075 | 3601 |
| Nanite::DrawGeometry | 1015 | 4286 |
| WaitUntilTasksComplete | 1001 | 10681 |
| FDeferredShadingSceneRenderer_InitViews | 938 | 1801 |

The terrain's own timers, every thread (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Slonk_TerrainChunk | 86244 | 383 |
| Slonk_Chunk_Slope | 61369 | 351 |
| Slonk_Chunk_Structure | 21182 | 376 |
| Slonk_Chunk_Mesh | 1598 | 375 |
| Slonk_Chunk_Scatter | 1262 | 308 |
| Slonk_Chunk_Refine | 854 | 346 |
| Slonk_Chunk_Cover | 352 | 373 |
| Slonk_TerrainUpdateView | 339 | 1801 |
| Slonk_TerrainSelect | 199 | 1801 |
| Slonk_TerrainCollect | 60 | 1801 |
| Slonk_TerrainApply | 59 | 375 |
| Slonk_TerrainEvictParked | 15 | 225 |
| Slonk_TerrainLaunchBuilds | 12 | 1801 |
| Slonk_TerrainSolidRocks | 0 | 1801 |
| Slonk_Chunk_Motes | 0 | 3 |

## Ground

26 s of wall time, 3544 frames.

| | |
|---|---|
| Frame | 7.31 |
| Frame p95 | 9.69 |
| Frame max | 143 |
| Game thread | 5.26 |
| Game thread p95 | 7.65 |
| Render thread | 7.13 |
| Render thread p95 | 9.58 |
| RHI thread | 2.38 |
| GPU | 6.48 |
| GPU p95 | 8.42 |
| Process memory max | 11481 |
| Terrain update (game thread) | 0.33 |
| Terrain update p95 | 0.63 |
| Chunk applied (game thread, each) | 0.18 |
| Chunk applied max | 2.18 |
| Chunks built | 859 |
| Build (worker, each) | 80.36 |
| Build p95 | 358 |
| Asked to landed | 498 |
| Asked to landed p95 | 26627 |
| Asked to landed max | 55766 |
|   waiting for a launch slot | 278 |
|   waiting for a launch slot p95 | 26560 |
|   waiting for a worker | 0.01 |
|   built, waiting for an upload slot | 3.64 |
| Uploads a frame (max) | 6 |
| Chunks shown | 686 |
| Chunks shown max | 846 |
| Chunks built and kept | 1329 |
| Chunks built and kept max | 1534 |
| Deepest level shown | 20 |
| Builds wanted (queue) | 112 |
| Builds wanted max | 303 |
| Drawn coarser than wanted (detail debt) | 33 |
| Detail debt max | 86 |
| Chunk and set flips a second | 156 |
| Terrain configured again (every chunk rebuilt) | 0 |
| Scatter-carrying chunks rebuilt (times) | 0 |
| Frames over 33 ms | 7 |
| Frames over 100 ms | 2 |
| GPU memory in use max | 5939 |

A build's stages (the mean build's time in each; the share of all the builds' time):

| stage | mean ms | share |
|---|---|---|
| Structure | 68.95 | 46% |
| Slope | 70.07 | 47% |
| Refine | 3.06 | 2% |
| Scatter | 1.31 | 1% |
| Motes | 0.01 | 0% |
| Cover | 0.86 | 1% |
| Mesh | 4.39 | 3% |

Builds by depth (build and wait in ms; the stages' columns are the mean build's ms in each):

| depth | builds | build median | build p95 | asked to landed median | p95 | Structure | Slope | Refine | Scatter | Motes | Cover | Mesh |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 6 | 8 | 39.27 | 55.26 | 22932 | 55766 | 34.01 | 0.00 | 0.00 | 0.00 | 0.00 | 0.75 | 4.33 |
| 7 | 17 | 58.11 | 69.32 | 20260 | 52551 | 52.87 | 0.00 | 0.00 | 0.00 | 0.00 | 1.47 | 4.25 |
| 8 | 32 | 71.73 | 101 | 34562 | 54762 | 68.99 | 0.00 | 0.00 | 0.00 | 0.00 | 1.56 | 4.58 |
| 9 | 41 | 69.03 | 769 | 21951 | 51972 | 223 | 0.00 | 0.00 | 0.00 | 0.00 | 1.27 | 4.74 |
| 10 | 53 | 68.05 | 83.22 | 1286 | 44233 | 64.07 | 0.00 | 0.00 | 0.00 | 0.00 | 0.91 | 4.55 |
| 11 | 64 | 324 | 379 | 503 | 11093 | 64.35 | 259 | 1.20 | 0.00 | 0.00 | 0.76 | 4.49 |
| 12 | 64 | 337 | 363 | 640 | 9383 | 63.63 | 259 | 1.21 | 6.32 | 0.00 | 0.72 | 4.42 |
| 13 | 84 | 336 | 369 | 2655 | 3688 | 63.67 | 264 | 1.65 | 3.30 | 0.00 | 0.68 | 4.30 |
| 14 | 76 | 84.87 | 99.51 | 248 | 1943 | 62.38 | 14.77 | 1.91 | 1.77 | 0.00 | 0.65 | 4.20 |
| 15 | 72 | 84.02 | 92.05 | 192 | 2690 | 59.98 | 15.12 | 2.11 | 1.20 | 0.06 | 0.64 | 4.37 |
| 16 | 76 | 82.69 | 89.41 | 241 | 2597 | 59.80 | 11.90 | 3.48 | 1.09 | 0.05 | 0.78 | 4.46 |
| 17 | 72 | 75.91 | 83.13 | 1940 | 2419 | 57.91 | 7.05 | 4.71 | 0.55 | 0.01 | 0.91 | 4.35 |
| 18 | 68 | 76.28 | 81.51 | 866 | 1934 | 59.33 | 4.88 | 6.36 | 0.47 | 0.00 | 0.92 | 4.26 |
| 19 | 68 | 75.33 | 81.76 | 136 | 773 | 58.76 | 3.52 | 7.24 | 0.48 | 0.00 | 0.91 | 4.28 |
| 20 | 64 | 75.65 | 80.38 | 149 | 280 | 58.51 | 2.94 | 7.92 | 0.43 | 0.00 | 0.93 | 4.22 |

The GPU's passes (CSV capture; the median frame's ms):

| pass | ms |
|---|---|
| Basepass | 1.37 |
| ShadowDepths | 1.29 |
| Unaccounted | 0.59 |
| RenderVelocities | 0.36 |
| VolumetricCloud | 0.32 |
| Postprocessing | 0.20 |
| NaniteVisBuffer | 0.19 |
| Prepass | 0.16 |
| LumenReflections | 0.14 |
| RayTracingScene | 0.14 |
| RenderDeferredLighting | 0.10 |
| SkyAtmosphereLUTs | 0.08 |
| BeginOcclusionTests | 0.07 |
| LumenSceneUpdate | 0.06 |

The game thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| FEngineLoop::Tick | 26420 | 3546 |
| Frame | 26399 | 3546 |
| Tick_Engine | 18468 | 3546 |
| UWorld_Tick | 15426 | 3546 |
| TickCompletionEvents | 13782 | 24816 |
| ProcessUntilTasksComplete | 13718 | 24816 |
| Sync_RenderingThread | 6315 | 3545 |
| GameThreadWaitForTask | 6286 | 2813 |
| Body | 3201 | 1219790 |
| PlanetBody | 2791 | 202065 |
| FViewport_Draw | 2542 | 3545 |
| SpaceTarget | 2304 | 397040 |
| BeginRenderingViewFamily | 2153 | 3545 |
| SendAllEndOfFrameUpdates | 1961 | 3546 |

The render thread's heaviest timers (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Frame | 26393 | 4621 |
| SceneRender | 24181 | 4544 |
| FDeferredShadingSceneRenderer_Render | 20384 | 3545 |
| Scene | 18002 | 18719 |
| WaitForTasks | 7934 | 8077 |
| WaitUntilTasksComplete | 7237 | 23115 |
| FDeferredShadingSceneRenderer_InitViews | 6724 | 3545 |
| ProcessVisibilityTasks | 6439 | 3545 |
| WaitForVisibilityTasks | 6336 | 3545 |
| RenderGraphExecute | 3762 | 8164 |

The terrain's own timers, every thread (Insights; total inclusive ms over the phase, median of 3 runs):

| timer | ms | count |
|---|---|---|
| Slonk_TerrainChunk | 125612 | 859 |
| Slonk_Chunk_Slope | 59032 | 708 |
| Slonk_Chunk_Structure | 58306 | 854 |
| Slonk_Chunk_Mesh | 3744 | 859 |
| Slonk_Chunk_Refine | 2609 | 708 |
| Slonk_TerrainUpdateView | 1249 | 3545 |
| Slonk_Chunk_Scatter | 1116 | 644 |
| Slonk_TerrainSelect | 905 | 3545 |
| Slonk_Chunk_Cover | 734 | 859 |
| Slonk_TerrainCollect | 163 | 3545 |
| Slonk_TerrainApply | 161 | 859 |
| Slonk_TerrainSolidRocks | 48 | 3546 |
| Slonk_TerrainEvictParked | 26 | 444 |
| Slonk_TerrainLaunchBuilds | 19 | 3545 |
| Slonk_Chunk_Motes | 9 | 420 |

