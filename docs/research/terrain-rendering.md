# Planet terrain: how others load and draw it, and what to change in Slonk

Research report, 2026-12-05. No repository file was changed.

## 0. How to read the markers

Every claim carries one of these:

- **[V: source]** I read it in that source during this research (the paper, the slides, the page, or the engine source).
- **[V: UE 5.8 source]** I read it in the engine source installed at `C:/Program Files/Epic Games/UE_5.8/Engine` (file named).
- **[V: Slonk code]** I read it in this repository (file and line named).
- **[S: source]** I saw it only in a search engine's summary of the source, or in a short excerpt. I did not read the full source.
- **[I]** My own inference or estimate. It is not taken from a source. Treat it as a hypothesis for the measurements in section 6.

---

## 1. Summary

### 1.1 Key findings

1. **Each chunk costs about 2.3 MB of GPU vertex data, roughly ten times what it needs.** [V: UE 5.8 source] `UDynamicMeshComponent` builds its render buffers **without vertex sharing**: `InitializeBuffersFromOverlays` sets `NumVertices = NumTriangles * 3` (`GeometryFramework/Public/Components/MeshRenderBufferSet.h`, about line 524). It also forces full-precision UVs and high-precision tangents (`MeshRenderBufferSet.h` lines 100-101).
   - [V: Slonk code] A chunk has 64×64×2 + 512 skirt = 8,704 triangles (`PlanetTerrainComponent.cpp` 2575-2618).
   - [I] That makes 26,112 vertices × 88 bytes (12 B position + 16 B tangents + 7 × 8 B UVs + 4 B colour), about **2.3 MB per chunk** with its 32-bit index buffer.
   - [I] Indexed and compact, the same chunk is 4,481 vertices × about 52 B, about **0.23 MB**. The vertex shader would also run about 83% fewer times, and that saving applies in every pass, the shadow passes included.
2. **Showing a parked chunk is not instant.** [V: UE 5.8 source] `SetVisibility` calls `MarkRenderStateDirty` (`SceneComponent.cpp` 3574). A hidden primitive is not added to the scene (`PrimitiveComponent.cpp` 2106-2121). So every show creates a **new scene proxy**.
   - For a dynamic mesh, a new proxy converts all 9 overlays again, computes tangents, uploads the buffers, builds a ray-tracing BLAS, and regenerates Lumen cards from the bounds (`BaseDynamicMeshSceneProxy.cpp` 831-853, `MeshRenderBufferSet.cpp` ~190-205).
   - [V: Slonk code] Every split or merge toggles 1 parent and 4 children (`SetChunkVisible`, `PlanetTerrainComponent.cpp` 769-783). Each chunk's scatter sets are toggled too.
3. **The chunks use the "dynamic" draw path,** which is meant for meshes that change most frames. [V: UE 5.8 source] `BaseDynamicMeshComponent.h` 81-87 and 615 set `DrawPath = DynamicDraw` by default. [V: Slonk code] Slonk never changes it. Terrain chunks never change after upload, so they should use `StaticDraw`.
4. **Several things can make the shadows redraw every frame. Each one needs measuring.**
   - [V: Slonk code] The terrain material drives World Position Offset for the sea swell (`terrain_material.py` 1166-1171).
   - [V: UE 5.8 source] The default `EShadowCacheInvalidationBehavior::Auto` invalidates cached shadows "based on World Position Offset material, and transform changes" (`SceneTypes.h` 222-235).
   - [V: Slonk code] In play the planet turns every tick (`PlanetBody.cpp` 2815-2818). `slonk.Planet.HoldSpin` defaults to 0, so every chunk's transform changes every frame.
   - [V: Epic VSM docs] Non-Nanite geometry "is much more expensive to render into VSMs than Nanite geometry".
5. **Nanite, Nanite tessellation, Landscape, Virtual Heightfield Mesh and the new Mesh Terrain cannot carry this terrain.**
   - [V: UE 5.8 source] `NaniteBuilder` is a Developer module, linked by `Engine.Build.cs` only inside `if (Target.bBuildEditor)`. So stock 5.8 cannot build Nanite data for a mesh made at runtime.
   - [V: UE 5.8 source] Tessellation and displacement are material settings in the Nanite category (`Materials/Material.h` 585-591). Hardware tessellation is gone.
   - [V: UE 5.8 source] A Runtime Virtual Texture projects planar from its volume's axes (`VT/RuntimeVirtualTexture.cpp` 615-616), so it cannot wrap a sphere. Virtual Heightfield Mesh ("mesh renderer for virtual texture heightfields") and Mesh Partition / Mesh Terrain are both Experimental.
6. **Level changes pop because half of Ulrich's method is missing: the morph.**
   - [V: Ulrich 2002] Each chunk gets a morph parameter from its distance: 0 when the chunk is about to split, 1 when it is about to merge. Each vertex stores a delta to its parent's surface.
   - [V: CDLOD paper] CDLOD morphs each vertex individually and needs no stitching.
   - [V: UE 5.8 source] UE's own Landscape does the same per vertex (`LandscapeVertexFactory.ush` 655-684).
   - [I] Slonk already keeps each parent's height grid, so the delta costs almost nothing to compute.
7. **Detail is chosen by distance only.** [V: Slonk code] There is no screen-space error, no frustum in the split rule, and build priority is distance alone (`Select`, `LaunchBuilds`, lines 1196-1281).
   - [V: Cesium, BF3] Others refine by projected error, around 1-2 px. Their priority falls for culled nodes and rises for large or fast-approaching ones.
   - [I] On a 1600-px, 90° view, a 64-cell chunk at its split distance shows its nearest cells at about 8 px.
8. **Far terrain is missing a band of shading detail.** [V: Slonk code] The mesh carries relief down to two of its own cells, and the material's bump noise covers 16 m to 1 m (`terrain_material.py` 327-329). [I] From the air and at range, everything between two cells and 16 m is absent from the shading, which is why distant relief reads smooth. Others fill this band with normal maps finer than the geometry:
   - [V: GPU Gems 2 ch. 2] normals at 2× the geometry resolution;
   - [V: 80.lv, Elite Dangerous] "generated textures for normals and height" on far patches;
   - [V: Proland docs] normal tile producers.

### 1.2 Ranked shortlist

The details, costs and sources are in section 7.

| # | Change | Main gain | Cost / risk |
|---|---|---|---|
| 0 | **Measure first:** trace scopes, counters, a scripted flight and a baseline (no behaviour change) | Makes every later step provable | Low / none |
| 1 | **One-line engine settings, each tested A/B:** `StaticDraw` path, background task priority, ray tracing off on coarse chunks, VSM `Rigid` on terrain, spin held near the ground | Render-thread time, shadow GPU time, frame hitches | Very low / low |
| 2 | **A lean chunk primitive** to replace `UDynamicMeshComponent` + `FDynamicMesh3`: indexed, compact, one shared index buffer, render-ready arrays built on the worker | About −90% vertex memory and upload, about −83% vertex-shader work in all passes, less game-thread time per show | Medium (1-2 weeks) / medium |
| 3 | **Geomorphing:** a parent delta per vertex and Ulrich's per-chunk morph in the vertex shader, with normals blended too | Removes geometric pops and most lighting pops | Low-medium / low |
| 4 | **Selection by screen-space error, aware of the frustum,** with build priority and staged builds | Fewer chunks over flat ground and sea, more on rough ground, shorter queue and latency | Medium / medium (needs tuning, rivers need a floor) |
| 5 | **Fill the missing shading band:** Refine ported to HLSL, writing a per-chunk normal map at 4× (RDG compute) | Crisper distant relief, fewer lighting pops | High / medium-high (CPU/GPU match, float precision) |
| 6 | **Near-ground relief experiment:** POM with Pixel Depth Offset and contact shadows on the texture sets, within about 30-50 m | Close-up depth on soil, scree and rock | Medium / medium (GPU cost, PDO defeats early-Z) |
| 7 | **Not now:** full GPU height generation with readback for collision. Revisit only if step 0 shows the CPU build is still the bottleneck after steps 2-4 | — | Very high |

**Where it stands (2026-12-07).**
- **Step 0** is the benchmark (`tools/perf/`).
- **Step 1:** background build tasks are in. Measured, the static draw path drew no faster and leaving coarse chunks out of ray tracing was slower; both stay switches, off.
- **Step 4:** the build scheduling is in: by distance in the chunk's own edges, out-of-view later, uncovered ground first, and the ground ahead of a ship in flight. Selection itself is still by distance.
- **The chunk build:** the slope stage's waste is gone and the far river reaches are skipped. See `docs/perf/terrain-speed.md`.
- **Holes in the ground:** a chunk shown again, or a pooled one shown for other ground, was culled for a frame by the occlusion it had where it was last drawn. It is now a new primitive to the renderer each time it is shown (`slonk.Terrain.FreshOcclusion`; see 2.2 and `docs/perf/terrain-speed.md`).
- **Arriving somewhere new:** the land's fine tiles are read by whole levels (the 20 km chunks and finer), not by a face's distortion, so an arrival makes a third of them. On the deep levels the structure (its detail stopping at 200 m but for the water and the sharp profiles) is taken on a lattice no more than 5 m apart and laid between the vertices where it is smooth. Deep builds are 3 to 9 times as quick, and the ground under a camera come somewhere new is drawn in half the time or less (`docs/perf/terrain-speed.md`).
- **Steps 2, 3, 5 and 6** are still to do.

---

## 2. Today's design, and what the engine does with it

### 2.1 What the build produces [V: Slonk code]

- **Per chunk:** 65² grid vertices and a 256-vertex skirt ring, giving 8,704 triangles (`PlanetTerrainComponent.cpp` 2575-2618).
- **Attributes:** seven UV layers plus a colour carry the per-vertex fields (lines 2468-2469, 2549-2553).
- **Structure samples:** the structure is sampled at (Steps+1+4)² = 69² points (lines 2354-2368). Refine runs on every point finer than 200 m cells (lines 2370-2432). Scatter, motes and tree cover are computed inside the same task (lines 2439-2453).
- **What goes back:** the result returns as `TUniquePtr<FDynamicMesh3>` together with a height array (lines 2455-2463).
- **Waiting for land detail:** a build waits for the land's fine tiles. If no one has started a tile, the build makes it inline (`LandDetail.cpp` 503-518), so some builds also pay for a detail tile.

### 2.2 What the engine does with it [V: UE 5.8 source]

- **Mesh handoff:** `ApplyResult` calls `SetMesh(MoveTemp(...))` (`PlanetTerrainComponent.cpp` 1319). That resets the proxy.
- **Proxy creation:** `FDynamicMeshSceneProxy::InitializeSingleBufferSet` builds position, tangent, UV and colour buffers from the overlays, then enqueues `Upload()` (`DynamicMeshSceneProxy.h` 195-230).
- **Vertex layout:** one vertex per triangle corner (`MeshRenderBufferSet.h` 524-531). UVs are full precision and tangents are 16-bit (lines 100-101).
- **Ray tracing:**
  - `bEnableRaytracing` defaults to `true` (`BaseDynamicMeshComponent.h` 587).
  - The project sets `r.RayTracing=True` (`DefaultEngine.ini` 21).
  - `r.Lumen.HardwareRayTracing` defaults to 1 (`LumenHardwareRayTracingCommon.cpp` 17-18).
  - So each upload validates ray-tracing geometry, which means a BLAS build (`MeshRenderBufferSet.h` ~189-205).
- **Lumen cards:** generated from the bounds for every dynamic mesh proxy unless `geometry.DynamicMesh.AllowMeshCardGeneration` is 0 (`BaseDynamicMeshSceneProxy.cpp` 26-39, 831-853).
- **Show and hide:** both recreate render state (see 1.1 item 2). A hidden component keeps a proxy in the scene that is not drawn (`USceneComponent::ShouldComponentAddToScene` does not look at visibility).
- **Occlusion:** the hardware occlusion queries keep each primitive's history by its id (`FPrimitiveOcclusionHistoryKey`, `SceneVisibility.cpp` 2788). With no query of its own from the frame before, a primitive takes the state it had when last considered (`WasOccludedLastFrame`, 2861), however long ago and wherever it was drawn then. The history is dropped only after `PrimitiveProbablyVisibleTime` (8 s) unconsidered. A primitive with no history is unoccluded. `SetChunkVisible` gives a chunk a new id from the engine's counter (`FPrimitiveSceneInfoData::NextPrimitiveId`) each time it is shown, so it is drawn on its first frame. The old proxy is removed by the id in its own `FPrimitiveSceneInfo`. HZB occlusion (`r.HZBOcclusion 1`) and no occlusion at all also ended the holes, at a cost (`docs/perf/terrain-speed.md`).

**[I] Estimate of the scale.** With the split rule `Dist < 1.6 × Edge` (line 1212), each depth shows a ring of roughly 25-50 chunks around a camera near the ground. Twenty depths then give something like 500-1,000 resident chunk proxies. At 2.3 MB each that would be **1-2 GB of vertex buffers**, plus a BLAS each.

This is a back-of-envelope figure. Step 0 must replace it with the measured `VisibleChunks` and VRAM. If it holds, the vertex format matters more than anything else.

### 2.3 LOD rule [V: Slonk code]

- **Split rule:** split when the camera (or pawn) is within `1.6 × EdgeCm` of the node's near side, with 1.2× hysteresis on merge (line 1212).
- **Culling:** horizon culling only (lines 1198-1207). There is no frustum term, so the quadtree refines behind the camera just as far as in front.
- **Build priority:** the distance to the child's origin (lines 1218-1221, 1257). Up to 8 tasks run at once, launched at the default priority (lines 1262-1272).
  - [V: UE 5.8 source] The default is `ETaskPriority::Normal`, a foreground priority. `BackgroundNormal` exists (`Async/Fundamental/Task.h` 18-31).
- **Uploads:** at most 6 completed builds are applied per update (lines 1285-1297).
- **Pops:** children are shown only once all four are ready, so there are no holes. Nothing morphs, so every swap pops.

---

## 3. Survey

### 3.1 Papers and talks

**Chunked LOD (Ulrich 2002)**
- **What it does:**
  - [V: tulrich.com chunklod page] It draws a quadtree of preprocessed chunks, chosen against a screen-space error tolerance. The 2002 demo used about 2 px at 1024×768.
  - [V: Ulrich paper, HTML copy] It morphs each chunk by one parameter from distance: 0 about to split, 1 about to merge. The morph target keeps x and y and takes z from the parent. A per-vertex delta is preferred because it "can be quantized to very few bits". Skirts close the cracks.
- **Cost:** a preprocessing step, about 25-35 bytes per output vertex on disk.
- **What it fixes:** popping, through the morph; cracks, through skirts; CPU load, through batches.
- **Fit:** Slonk is this design minus the morph and the screen-space error. Both can be added without changing the structure.
- **Licence:** [V: tulrich.com] the code is placed "in the public domain".

**CDLOD (Strugar 2010)** [V: CDLOD paper, `cdlod_paper_latest.pdf` in github.com/fstrugar/CDLOD; repo MIT]
- **What it does:**
  - One shared grid mesh is drawn per quadtree node. Ranges double per level, and the morph area is "the last 15%-30% of every LOD range".
  - Each vertex morphs by its own distance. Vertices with an odd index move onto their even neighbour, using `frac(gridPos*gridDim*0.5)*2/gridDim*quadScale*morphK`.
  - Selection culls nodes against the frustum while it walks the tree.
  - It needs no stitching or skirts, but limits a node to one transition between two levels.
- **Measured cost:** about 0.5 ms of CPU for selection and about 0.3 ms for streaming on 2010 hardware. On the GPU, the vertex texture fetch was the bottleneck.
- **What it fixes:** popping, seams, and uneven triangle distribution.
- **Fit:** the per-vertex morph is the stronger variant of item 3. It needs a distance function that agrees between neighbours, which Slonk's chunk-distance rule only roughly provides, so keep the skirts.
- **Licence:** MIT.

**Geometry clipmaps (Losasso & Hoppe 2004) and GPU clipmaps (Asirvatham & Hoppe, GPU Gems 2 ch. 2)**
- **What they do:**
  - [V: hhoppe.com] Nested regular grids centred on the viewer are refilled incrementally. A compressed pyramid shrank 40 GB of US heights by a factor of 100. Fractal noise synthesizes the finest levels. The flight ran at 60 fps.
  - [V: GPU Gems 2 ch. 2] Elevation lives in vertex textures. Every block shares one vertex and one index buffer. Near each ring's edge, geometry blends to the coarser level over width n/10, with the coarse height packed into the same texture. Normal maps sit at 2× the geometry resolution. Updates are toroidal.
- **Cost:** 130 fps with 11 levels of 255² on a GeForce 6800 GT, about 60 M triangles/s; the vertex texture lookup was the main cost.
- **What they fix:** CPU cost, popping (through the blend), and constant memory.
- **Fit:** poor on a sphere and for Slonk's CPU-side ground queries. Two ideas carry over: normals at 2× and the shared index buffer.

**Spherical clipmaps (Clasen & Hege 2006)**
- **What it does:** [S: Eurographics digital library abstract] clipmaps adapted to planets. Static ring geometry centred on the viewer is displaced from a height texture, with a texture-coordinate mapping from a static vertex offset and the view position.
- **Fit:** the same limits as clipmaps. Kept as background only.

**Concurrent Binary Trees (Dupuy, HPG 2020; Unity SIGGRAPH 2021 talk)**
- **What it does:**
  - [V: libcbt repo; SIGGRAPH 2021 talk notes] Longest-edge bisection runs entirely on the GPU.
  - The tree is a bitfield with a sum-reduction. Split and merge use bitwise atomics, one thread per triangle.
  - Unity drew 256-triangle "meshlets" per leaf to reach triangles 1.5 cm across on a 2×2 km terrain. They also culled splits by the frustum.
- **Cost:** a CBT of depth 28 needs careful sum-reduction (countbits per 32 leaves).
- **Licence:** [V: libcbt] "released in public domain" and also MIT.

**CBT for large-scale game components (Benyoub & Dupuy, HPG 2024)** [V: arXiv 2407.02215 HTML]
- **What it does:** it uses the CBT as a GPU memory pool for "bisectors" on any halfedge mesh, which lifts the depth limit.
- **Measured cost:** on an RX 6800 XT, the update takes about 0.1 ms. Rendering an Earth-sized planet took 1.745 ms with 64k triangles. The pool is 2^17 bisectors, about 7 MiB.
- **Limits:** it needs double precision for world-space vertices. It refines at most one level per bisector per update. It runs entirely on the GPU, and the paper does not discuss collision.
- **Fit:** an impressive all-GPU path. It would mean rewriting the terrain, the material inputs, the ground queries and the scatter, and it does not fit Unreal's mesh pipeline (VSM, Lumen and ray tracing all expect real primitives). Not recommended.
- **Licence:** the paper is CC BY 4.0. [V: github.com/AnisB/large_cbt] The repo shows **no licence file**, so treat its code as all rights reserved.

**Proland (Bruneton & Neyret)** [V: Proland 4.0 core docs]
- **What it does:**
  - `TileProducer` returns Ork tasks. A `TileCache` holds slots under LRU eviction, and `GPUTileStorage` keeps tiles in texture arrays.
  - An elevation tile is "upsampling [the parent] and adding to it residual elevations". Normal tiles depend on elevation tiles through a task graph.
  - An asynchronous mode draws an ancestor tile while a child loads.
  - On the sphere, quad corners are computed on the CPU in double and interpolated in the shader.
  - Levels blend progressively, with a coefficient from distance.
- **Fit:** the producer and task-graph model and the double-corner trick suit a future GPU path (item 5).
- **Licence:** [S: search summary of a distribution README] BSD-3. [V: download page] It does not name the licence; it says the code can be used in commercial projects and to contact Inria. Treat it as unclear and implement from the papers.

**Kooima et al., "Planetary-scale terrain composition" (IEEE TVCG 2009)** [S: EVL abstract]
- **What it does:** GPU tessellation of spherical height fields, composing datasets that differ in projection and resolution out of core. It renders correctly "approaching one meter".
- **Fit:** background only.

**Outerra**
- **Depth precision:** [V: outerra.blogspot.com 2012] it uses a logarithmic depth buffer. Writing depth per pixel "breaks depth-related optimizations", so only under-tessellated objects write it.
- **Refinement:** [S: moddb/gamedev pages] real elevation data is refined by multichannel fractals ("1+4" channels), and most algorithms run on the GPU.
- **Fit:** Slonk already follows Outerra's slope-driven refinement. UE uses reversed-Z float depth, so the log-depth trick is not needed. [I]

**Space Engine:** not verified. I found no primary source on its terrain pipeline, so nothing here relies on it.

**Star Citizen**
- **Talk coverage:** [V: GamersNexus, CitizenCon interview]
  - It uses POM on terrain and "per-pixel edge blending" of placed objects through the depth buffer.
  - LOD was refactored to "polygons per pixel" rather than distance.
  - The team still had popping on trees.
- **Planet Tech v4:** [S: news coverage of CitizenCon 2949 "Terra Firmer"] texturing driven by temperature and humidity, with the same terrain from orbit and on the ground.
- **Fit:** supports items 4 and 6.

**No Man's Sky (McKendrick, GDC 2017, "Continuous World Generation")**
- [V: Game Developer write-up and GDC Vault abstract] The pipeline runs "from voxel-based world generation, through polygonization, texturing, to eventual population and simulation", continuously at run time.
- [S: third-party 2015 blog] Dual contouring, meshed on the CPU.
- **Fit:** voxels allow overhangs, which Slonk does not need. The confirmed lesson is architectural: a staged pipeline with population as its own stage (item 4, staged builds).

**Elite Dangerous (Stellar Forge; Doc Ross)** [V: 80.lv "Generating the Universe in Elite Dangerous"]
- A cube of quadtree faces whose patches are spherified "using compute shaders" with noise graphs.
- Noise uses 64-bit doubles **or emulated double-float**, depending on the GPU.
- Patches are evenly spaced so that "there is always a physics patch available".
- "Above a certain LOD", flat geometry uses **generated normal and height textures**.
- Texturing is triplanar, with Wang tiles and blending driven by masks.
- **Fit:** confirms the precision problem a GPU port would face (item 5). It also shows the split between physics patches and drawn patches, and the case for normal maps on far patches.

**Kerbal Space Program 2**
- [S: search snippets of KSP2 Developer Insights #12; the site now returns 404]
  - PQS quad-sphere.
  - Vertex data "never gets sent back to the CPU", drawn with a procedural draw call from compute buffers.
  - Colliders are made by the same system "with a few differences in the requirements".
  - Frustum culling skips GPU work.
  - GPU tessellation was rejected because it gives too little "control over the terrain height".
- [S: Developer Insights #18] Terrain was the largest GPU cost in the scenes they profiled.

**Microsoft Flight Simulator (Fuentes, GDC 2022 "Designing the Terrain System of Flight Simulator")** [S: search summary of the Asobo deck; the PDF is over 10 MB and was not fetched]
- A quadtree over Mercator.
- Tiles are requested recursively inside the frustum, by estimated on-screen size **and available bandwidth**.
- Cracks are closed by skirts, plus a pixel-shader discard in the general case.
- **Fit:** supports item 4. It refines by on-screen size and budget, not by a fixed distance factor.

**Frostbite (Andersson 2007, procedural shader splatting)** [V: SIGGRAPH 2007 course notes, pdftotext]
- Height, slope and normal are computed **per pixel** from a 16-bit heightfield; the normal comes from a 4-tap cross filter.
- Materials are masked procedurally by slope and height, and blurred masks get detail noise.
- Every leaf is a fixed 33×33 grid from **one shared vertex buffer** of 4-byte UVs, with the height fetched in the vertex shader.
- T-junctions are removed with 9 index-buffer permutations, under a one-level difference between neighbours.
- **Fit:** shared vertex buffer and per-pixel normals (items 2 and 5).

**Battlefield 3 (Widmark, GDC 2012)** [V: EA slides PDF, pdftotext]
- Quadtrees for everything, with payloads.
- **Procedural virtual texturing:**
  - 32 samples/m, 256² tiles, a 4k×2k atlas, a "CLOD fade" for new tiles.
  - Compositing costs 0.2-0.5 ms per frame.
  - Splatting fills detail up to 500-1,000 samples/m.
- **Global priority:** priority 1.0 means "one pixel per texel". It rises for closer and larger nodes and is "modified by culling, updates and speed". Evaluation and sorting take <1 ms (SPU).
- **Mesh:** patches of 16×16 triangle pairs. "Edges are stitched by index permutations - vertices are unchanged."
- **Fit:** priority by needed resolution, culling and speed (item 4), and cached shading (a later option).

**Far Cry 5 (Moore, GDC 2018, "Terrain Rendering in Far Cry 5")**
- [V: GDC Vault abstract] "A GPU compute pipeline used for LODing, culling, stitching and rendering the height field terrain", plus procedural cliffs and displacement geometry.
- I could not read the slides. Details beyond the abstract are not verified.

**Far Cry 4 (Ka Chen, GDC 2015, "Adaptive Virtual Texture")**
- [S: GDC Vault abstract via search] 10 texels/cm in a 10×10 km world, "20 times higher than traditional virtual texturing".

**Horizon Zero Dawn (van Muijden, GDC 2017)** [V: Slideshare transcript of the official deck]
- Placement goes through 2D density maps, discretized with ordered dithering on the GPU, so no readback is needed between matching layers.
- Trees are placed in 128 m blocks and grasses in 32 m blocks, each with a 64² density map.
- About 250 µs of average GPU load; the generate stage takes about 10 µs and placement about 7 µs.
- World data is about 4 MB/km² and placement is deterministic.
- **Fit:** Slonk's scatter already has a GPU instance writer. HZD's split is worth copying: density on the GPU, placement IDs stable by tile. It is not on the shortlist because the terrain mesh comes first.

**Cesium (globe terrain)**
- [V: CesiumJS `Globe` docs] `maximumScreenSpaceError` defaults to **2**. `preloadAncestors` defaults to true. There is a `loadingDescendantLimit` (20), past which a tile draws before its descendants.
- [V: Cesium blog 2013] Horizon culling against the ellipsoid uses one occludee point per tile and avoids "about 15% of the tiles".
- **Fit:** item 4.

### 3.2 Unreal 5.8's own tools

**Landscape**
- [V: UE 5.8 source] Heights come from textures. `FLandscapeSharedBuffers` holds index buffers shared across components (`LandscapeRender.h` 343, 737).
- The vertex shader computes a fractional LOD per vertex, blended with the neighbour's at the edges, and lerps both position and normal to the next LOD (`LandscapeVertexFactory.ush` 120-148, 655-684).
- **Fit:** planar only, so unusable for a planet. It is the best in-engine reference for items 2 and 3.

**Virtual Heightfield Mesh**
- [V: UE 5.8 source] "Mesh renderer for virtual texture heightfields". Experimental. Draws with `DrawInstancedIndirect` from a GPU quadtree.
- **Fit:** its heights come from a planar RVT, so it cannot cover a sphere.

**Runtime Virtual Texturing**
- [V: UE 5.8 source] UVs are a planar projection from the volume's origin and its X/Y axes (`RuntimeVirtualTexture.cpp` 615-616).
- [V: UE 5.8 source] Dynamic meshes can write to an RVT (`BaseDynamicMeshSceneProxy.cpp`, `bSupportsRuntimeVirtualTexture = true`).
- **Fit:** [I] at most a local tangent-plane RVT that follows the camera, caching the costly layer blend of the ground within a few km, as BF3 did. It invalidates on re-centring and is only worth trying if the terrain base pass is the measured bottleneck.

**Nanite**
- **Runtime meshes:** [V: UE 5.8 source] the Nanite builder is editor-only (see 1.1 item 5). [V: Epic docs, Nanite page "UE 5.9 documentation"] Nanite is enabled "on Static Meshes and Geometry Collections" (and skeletal meshes). The page says nothing about runtime building. [V: Epic Geometry Scripting docs, via search] dynamic meshes support ray tracing, "however, Nanite and Lumen are not" supported.
- **Third party:** [V: RealtimeMeshComponent page] RMC Pro, a commercial plugin, advertises a runtime Nanite builder. That is a vendor claim I could not test.
- **Tessellation:** Nanite tessellation is "dynamic programmable displacement that allows for Nanite meshes to be modified at runtime" [V: Epic Nanite docs]. It applies only to Nanite meshes, so not to runtime chunks.
- **Fit:** not usable for runtime chunks without a third-party builder. [I] Even with one, building Nanite clusters for every chunk at run time would add build latency, for little gain at 8.7k triangles per chunk.

**Mesh Partition / Mesh Terrain (new, Experimental in 5.8)**
- [V: UE 5.8 plugin descriptor and headers] "Large-scale mesh authoring system through spatial partitioning, non-destructive modifier editing, and platform-adaptive runtime representations".
- Its tessellation and remesh ops live in the Editor module, and it compiles to static mesh sections.
- **Fit:** authored in the editor, so it does not fit a runtime procedural planet.

**Virtual Shadow Maps**
- [V: Epic VSM docs]
  - Moving shadow casters invalidate the pages under their bounds, and deforming geometry invalidates them "every frame".
  - Non-Nanite geometry is much more expensive to render into VSMs.
  - "Disabling non-Nanite geometry in coarse pages can often net a large performance gain."
- [V: UE 5.8 source] `r.Shadow.Virtual.NonNanite.IncludeInCoarsePages` defaults to 1.

**Contact shadows**
- [V: Epic docs] A screen-space ray march per light, off until Contact Shadow Length is above 0. They can replace a POM material's own shadow pass, but "your parallax occlusion mapping materials should output the pixel depth offset". With VSMs they "usually aren't needed for sharp contact detail".

### 3.3 Mesh component options, with upload costs

| Option | Vertex sharing | Format control | Show/hide | Draw path | RT / Lumen | Verdict |
|---|---|---|---|---|---|---|
| `UDynamicMeshComponent` (today) | None: 3 vertices per triangle [V: UE] | Full-precision UVs and 16-bit tangents forced [V: UE] | New proxy and buffers rebuilt from overlays [V: UE] | Dynamic by default; Static available [V: UE] | BLAS per upload; cards from bounds [V: UE] | Convenient, but heavy |
| `UProceduralMeshComponent` | Indexed | 4 UV channels max (`FProcMeshVertex` UV0-UV3) [V: UE], so too few for today's 7 layers | `CreateMeshSection` recreates the proxy [V: UE] | Dynamic | BLAS | Not better |
| RealtimeMeshComponent **Core** (MIT, UE 5.5-5.8) [V: GitHub] | Indexed | "Normal or high-precision UVs and normals", up to 8 UVs, variable index widths [V: triaxis page] | Partial section updates | Static and dynamic section modes | Lumen cards and distance fields are **Pro** [V: triaxis page] | Lower effort than a custom proxy, but loses the Lumen cards the dynamic mesh gets today |
| **Custom chunk component + `FPrimitiveSceneProxy`** with `FLocalVertexFactory` | Indexed; **one** shared 16-bit index buffer for all chunks | Full: per-stream precision, half UVs where safe | Proxy wraps arrays already built on the worker, so creation is a memcpy-sized upload | `DrawStaticElements` (static, cached) | Per-chunk choice; cards from bounds as the dynamic mesh does | **Recommended (item 2)** |
| A single instanced patch displaced in the vertex shader from height textures (FC5, BF3, GPU clipmaps, Landscape) | Shared by construction | Data in textures | No buffers at all; only texture slices change | One draw per pass for all chunks | **[I] The BLAS would be the flat patch.** Landscape needs a special ray-tracing path for this. WPO displacement would also invalidate VSM pages (`Auto`). Ray tracing would need `bEvaluateWorldPositionOffsetInRayTracing` [V: UE `StaticMeshComponent.h` 187-191], which rebuilds geometry per frame | Elegant for a pure-GPU pipeline. Wrong for Lumen HWRT and VSM today |

---

## 4. Performance ideas, grounded in this design

### 4.1 GPU height generation (RDG compute) with readback

- **What it would take:** [I] `SampleStructure` depends on the land model (`LandWater.cpp` alone is 3,558 lines), the fine erosion tiles, and long chains of noise.
  - A full port means the land model faces as textures, the detail tiles in an atlas, and all the noise in HLSL.
  - It would also need two implementations (CPU and HLSL) kept equal, because the ground queries, scatter, tests and the land lab read the CPU heights.
- **Precision:** [V: Slonk code] Refine evaluates noise at `Q = Dir * (R / 200 m)` with up to 12 octaves (`PlanetTerrain.cpp` 1497-1560). [I] On a 6,000 km world, Q is about 3×10⁴, and its finest octave is about 6×10⁷, past float's 24 bits.
  - Elite solves this with doubles or emulated double-float [V: 80.lv]. CBT 2024 "must rely on double precision" [V: arXiv].
  - A port would need chunk-relative evaluation: an integer lattice cell and a float offset, as the material's `NoisePeriodCm` wrap already does [V: Slonk code, `terrain_material.py` header].
- **Readback:** [V: UE 5.8 source] `FRHIGPUBufferReadback` and `AddEnqueueCopyPass(FRDGBuilder&, FRHIGPUBufferReadback*, FRDGBufferRef, NumBytes)` exist (`RenderGraphUtils.h` 847). [I] Readback costs 1-3 frames of latency, so keep CPU heights for the chunks under the pawn, as Elite's physics patches and KSP2's separate colliders do.
- **Verdict:** do it partially, Refine only and for normals only (item 5). Leave full GPU heights until step 0 shows that CPU builds still limit the game after items 1-4.

### 4.2 Cheaper vertex formats

- **What is used today:** [V: Slonk code] the seven UV layers carry: height/relief and slope; wet and rock; ice and canyon; lineae and forest cover; RiverS and one-river; salt/reeds and in-river; shelter and brackish. The colour carries crater, water, wall and stratum.
- **Compact format:** [I] half precision suits most of these. Values in [0,1] could even be 8-bit. Audit before narrowing:
  - `RiverS` is a signed distance in half-widths, so check its range.
  - `HeightN`: halves keep about 3 significant digits, which is ample near sea level (the beaches test 30-80 cm) but coarse at peaks, where nothing fine depends on it.
- **Easiest win:** sharing vertices (26,112 → 4,481) and a shared index buffer gain more than any packing. They work even with every UV kept as float.
- **Moving data into textures** (Landscape's weightmaps) only pays once the chunks use a single instanced patch, which 3.3 argues against.

### 4.3 Screen-space error instead of a fixed distance factor

- **Rule:** split when `ε · K / D > τ`, with `K = viewport_width / (2·tan(fov/2))` and τ of 1-2 px [V: Ulrich; Cesium default 2].
- **Where ε comes from:** [I] ε, the chunk's geometric error, is exactly the largest morph delta of its children (item 3). Before the children exist, estimate ε from the parent's ratio, or keep today's rule.
- **Floor for the material's fields:** [I] RiverS, shore and salt fields are drawn from per-vertex values, so a flat chunk still needs enough vertices for them. Keep a minimum depth by distance (for example today's rule with SplitFactor about 0.8) as a floor.
- **Frustum:** refine nodes outside the frustum to a coarser target (τ × 4), so the camera can still turn [I]. CDLOD and Unity's CBT cull by the frustum during selection [V].
- **Horizon:** Slonk already culls by horizon. Cesium's per-tile occludee point is a refinement worth about 15% of tiles [V: Cesium blog].

### 4.4 Reducing build latency, caching and priority

- **Background priority:** launch the builds at `ETaskPriority::BackgroundNormal`, so they stop competing with frame tasks [V: UE source for the enum; I for the effect].
- **Better priority:** order builds by needed SSE × frustum weight × speed toward the node, as BF3 does [V: BF3]. Drop requests that went stale before launch; Slonk already re-collects them each update.
- **Staged builds:** build the mesh and heights first, then scatter, motes and tree cover in a follow-up task. The terrain appears a stage earlier [I]. NMS separates population from meshing [V: Game Developer].
- **Detail tiles as prerequisites:** make the tile tasks prerequisites of the chunk task (`UE::Tasks::Launch(..., Prerequisites(...))`) instead of filling or waiting inline in a worker (`LandDetail.cpp` 503-518) [I].
- **Reuse parent samples** where the structure no longer depends on the level (finer than 200 m) [I]. The gain is modest. Measure first.
- **Parked chunks:** after item 2 they hold compact arrays (about 0.23 MB) instead of `FDynamicMesh3`, so the parked budget can grow cheaply [I].

### 4.5 Reducing pops

- **Geomorph (item 3):** [V: Ulrich] per-chunk morph with a parent delta per vertex.
  - In Slonk the parent's `Heights` grid is kept per node [V: Slonk code, lines 2455-2463], so the child's build can take its even vertices straight from it and interpolate the odd ones along the parent's triangulation. The parent's quads use the B-C diagonal (lines 2575-2582).
  - Normals pop more visibly than positions [I], so store the parent normal too (octahedral, 2 floats) and blend it in the material.
- **Cross-fade:** a dithered cross-fade of parent and children needs a masked material. That defeats early-Z on a full-screen surface, so use it only for scatter [I].
- **Time-based morph** (children start at the parent's shape and settle over about 0.3 s) is a simpler fallback with no distance agreement needed [I]. BF3 used a timed "CLOD fade" for its virtual-texture tiles [V].

---

## 5. Fidelity ideas

### 5.1 Per-chunk normal maps finer than the geometry

- **The gap:** [I] see 1.1 item 8. Distant relief loses everything between two cells and 16 m.
- **Others:** GPU clipmaps keep normals at 2× [V]; Elite uses generated normal and height textures for far patches [V]; Proland has normal producers [V]; Frostbite computes normals per pixel from heights [V].
- **Plan:** a 4× normal map, 257² per chunk, in a `Texture2DArray` atlas. Each chunk's slice index goes in custom primitive data. Store it as RG8 or BC5: about 64-130 KB per chunk, roughly 60-130 MB for 1,000 chunks [I].
- **Where to compute it:** at 16× the samples, the CPU cannot afford it. Compute it on the GPU: upsample the chunk's CPU structure samples bicubically (passed as a small texture) and add Refine ported to HLSL, evaluated chunk-relative. It is shading only, so a small mismatch with the CPU geometry is harmless.
- **Side benefit:** the normal changes far less at a swap, so it also hides lighting pops.

### 5.2 Detail and macro textures; triplanar

- **Today:** [V: Slonk code] the material already projects four texture sets triplanar in a hashed 20 m lattice, two lattices blended, faded out beyond a few km, with procedural noise beyond.
- **Gaps:** [I] a **macro variation** layer (very low frequency colour and roughness noise from km to tens of km) to break the uniform tone seen from altitude. Frostbite's low-resolution colour map plays this role [V: Andersson 2007].
- **Cost of POM here:** [I] adding triplanar POM would multiply the samples, because each set costs 2 lattices × 3 planes × 2 textures. Restrict any POM (5.3) to the dominant plane and the nearest lattice.

### 5.3 POM and contact shadows (the "POM + contact shadows" video)

- **What it gives on terrain:** [V: Epic contact-shadow docs] the material ray-marches a height map in tangent space, so soil, scree and pebbles show parallax depth on flat geometry. If the material outputs **Pixel Depth Offset**, the depth buffer follows the relief, so screen-space contact shadows (and VSM receivers) see the bumps and the relief shadows itself. Contact shadows can replace the material's own per-light POM shadow march.
- **Others:** Star Citizen uses POM on planet terrain [V: GamersNexus]. [S: Unreal forums] users report "swimming at grazing angles" on landscapes.
- **Cost:** [I]
  - Each step samples the height map: 8-16 steps per pixel per active set.
  - PDO writes depth from the pixel shader, which disables early-Z / HiZ for those pixels.
  - Contact shadows cost a fixed number of depth samples per light, and are noisier at longer lengths [V: docs].
- **Recommendation:** an experiment (item 6), limited to within about 30-50 m and to sets with a height channel. Compare against simply relying on depth-22 geometry (25 cm cells) plus the 4× normal map.
- **Not available:** Nanite tessellation would be the "real" answer, and it is not available for runtime chunks (3.2).

### 5.4 Virtual texturing for far detail

- [V: BF3] Procedural VT at 32 samples/m cached the splatted shading. [S: GDC Vault] FC4's adaptive VT reached 10 texels/cm near the player.
- [V: UE source] UE's RVT is planar.
- [I] For Slonk, the per-chunk normal atlas (5.1) is the "virtual texture" that matters at range. A local RVT that follows the camera is a later optimisation of the base pass, not a fidelity win.

### 5.5 Tessellation and displacement close up

- **What remains:** [V: UE source] no hardware tessellation in 5.8; Nanite tessellation needs Nanite meshes. The remaining levers are finer chunks near the pawn (already depth 22 / 25 cm), the 4× normal map, and POM.
- **Ratio:** [I] keep the ratio of geometry to normal-map density at about 4.

### 5.6 Atmospheric perspective and precision

- **Aerial perspective:** [V: Slonk code] planets can use UE's `SkyAtmosphere` (`PlanetBody.cpp` 2906-2910). Its aerial-perspective LUT already shades distant terrain [I].
- **Precision:** [V: Slonk code] vertex positions are relative to each chunk's origin, with a floating origin (`RebaseDistance` 1,000 km) and a periodic noise origin in custom primitive data.
- **Risk to watch:** [I] float noise in any HLSL port (4.1). Keep any new HLSL noise on the same "whole periods" lattice the material uses.

---

## 6. Measure first: a profiling plan for UE 5.8

### 6.1 Instrumentation (PR "A", no behaviour change)

- **CPU scopes:** add `TRACE_CPUPROFILER_EVENT_SCOPE(Slonk_...)` around:
  - `UpdateView`, `Select`, `LaunchBuilds`, `CollectFinished`, `ApplyResult`, `ApplyScatter`, `EvictParked`, `UpdateSolidRocks`;
  - inside `BuildChunk`: structure grid, slope lattice, Refine, scatter, motes, tree cover, normals and attributes, `FDynamicMesh3` assembly, skirts;
  - `FLandDetailTiles::Fill`.
  - Note that `FSlonkScopeTimer` exists (`SlonkTiming.h`) but only logs above 0.25 s.
- **Counters** [V: UE source `CountersTrace.h`]: `TRACE_INT_VALUE` / `TRACE_COUNTER_SET` and `CSV_CUSTOM_STAT` for:
  - pending requests, in flight, visible chunks, built, parked;
  - uploads this frame and chunk flips (`ChunkFlips` already exists);
  - deepest depth;
  - **detail debt**: nodes whose wanted depth is deeper than the depth shown.
- **Per-depth build times:** record each build's wall time with its depth into a per-depth histogram (min, median, p95, max). Log it at the end of a run and as CSV stats `Slonk/BuildMs_D10` and so on.
- **Latency:** time from `RequestBuild` to first shown, per depth. (As built, `Terrain.Latency.ms` stops where the result is applied, `ApplyResult`: a chunk applied waits there for its three siblings before `Select` shows the four, and that wait is not in it.)
- **Pop size** (after item 3, or estimated before): at each swap, `maxDelta · K / D` in pixels. "Pops per second over 1 px" is then the honest pop metric. Flips alone count invisible swaps too.
- **Regions:** mark the flight phases with `TRACE_BEGIN_REGION` / `TRACE_END_REGION` (or `CSV_TRACE_REGION_BEGIN/END`, which emit both) [V: `CsvProfiler.h` 193-202].

### 6.2 The benchmark flight

- **How to run it:** a script run through the existing guarded capture runner (`-SlonkScript=`), on one fixed world and seed, with the dev commands that exist: `orbit`, `autopilot`, `hover`, `throttle`, `steer`, `terrain goto`, `stand`, `camera` [V: Slonk code, `StarshipPawn.cpp`]. Back up the save slots first, as the memory notes require.
- **Phases:**
  1. **Orbit:** 400 km, 30 s, slow camera orbit.
  2. **Descent:** 400 km → 2 km over 60 s, over mixed land and coast.
  3. **Low flight:** `hover 300` (or 500 m) at constant speed over mountains, then rivers, then sea, 90 s; include one 180° yaw.
  4. **Landing:** 2 km → touchdown, then `stand` and a slow 360° turn on foot, 30 s.
- **Two passes:**
  - **(a) Fixed time step** (`-benchmark -fps=60`, as captures already use): comparable CPU cost per chunk and per frame.
  - **(b) Real time:** latency, queue length and pops as the player would see them.
- **Three repeats each;** report medians.

### 6.3 Commands

**Record a trace**

Launch:

```
UnrealEditor.exe <uproject> -game -RenderOffscreen -ResX=1600 -ResY=900 -ForceRes -benchmark -fps=60
  -trace=default,counters -tracefile=<dir>/flight.utrace "-SlonkScript=<flight.txt>" -csvGpuStats -csvCaptureFrames=<N>
```

- `default` = cpu, gpu, frame, log, bookmark, screenshot, region [V: `TraceAuxiliary.cpp` 138].
- Add `-trace=default,counters,memory_light` for a memory run (`Memory_Light` = memtag, memalloc) [V: same file, 140].
- `-tracefile=` is verified [V: same file, 1987]. `-csvCaptureFrames=` and `-csvGpuStats` are verified [V: `CsvProfiler.cpp` 5049, 5098].
- `csvprofile start` / `stop` from the script also works [V: `CsvProfiler.cpp` 1059-1079].

**Export timings headlessly** [V: UE source `TimingProfilerManager.cpp` 753-1205 and `ExportCommandsTests.cpp`]:

```
UnrealInsights.exe -OpenTraceFile="<dir>/flight.utrace" -NoUI -AutoQuit -ABSLOG="<dir>/insights.log"
  -ExecOnAnalysisCompleteCmd="TimingInsights.ExportTimerStatistics <dir>/descent.csv -threads=* -timers=* -region=Descent -sortBy=TotalInclusiveTime"
```

- Other commands: `TimingInsights.ExportTimingEvents` (with `-columns= -threads= -timers= -startTime= -endTime= -region=`), `TimingInsights.ExportCounterValues <file> -counter=<name>`, `ExportThreads`, `ExportTimers` and `ExportTimerCallees`.
- `-ExecOnAnalysisCompleteCmd="@=<file>"` runs a file of several commands, as the engine's own tests do.

**CSV and A/B**

- `PerfreportTool.exe` and `CSVToSVG.exe` are in `Engine/Binaries/DotNET/CsvTools` [V: directory listing].
- A/B in one run [V: `CsvProfiler.cpp` 611-700]: `-csvABTest="slonk.Planet.HoldSpin=0,1" -csvABTestSwitchDuration=600`. The format is `cvar=v1,v2;cvar2=...` and the values are floats.
- Use A/B for standing-still views, and separate runs for the flight.

**Stats to watch live**
- `stat unit`, `stat gpu`, `stat rhi` (draw calls, primitives, VRAM), `stat scenerendering`, `stat initviews`.
- `ProfileGPU` for one frame.
- `slonk.Terrain.LogFlips 1` (already exists).
- `memreport -full`, and LLM (`-llm`, `stat llmfull`) for memory.

### 6.4 Numbers to record per phase

**CPU**
- Game-thread ms (p50, p95, max).
- Render-thread ms.
- Ms in `UpdateView`.
- Ms in `ApplyResult` and proxy creation (game thread).

**Builds**
- Build ms by depth (median, p95).
- Share of builds that filled a detail tile.
- Builds per second.
- Queue length (pending, in flight).
- Latency from request to applied, by depth (see above: not to shown).

**Uploads**
- Uploads per frame.
- Upload and proxy ms.
- Ray-tracing geometry build time (Insights GPU track).

**Draws and GPU**
- Draw calls and primitives (`stat rhi`).
- Visible chunks.
- GPU ms in total, and for PrePass, BasePass, ShadowDepths/VSM, Lumen, ray-tracing geometry updates.

**Visual quality**
- Chunk flips per second and pops per second over 1 px.
- Detail debt.

**Memory**
- VRAM for vertex and index buffers.
- BLAS memory.
- CPU memory for `FDynamicMesh3` (Memory Insights by tag or callstack).

**A/B tests on the baseline**

| Setting | Values |
|---|---|
| `slonk.Planet.HoldSpin` | 0 / 1 |
| `r.Shadow.Virtual.NonNanite.IncludeInCoarsePages` | 1 / 0 |
| `geometry.DynamicMesh.AllowMeshCardGeneration` | 1 / 0, with a Lumen visual check |
| `r.Shadow.Virtual.Cache` | 1 / 0, to size the invalidation cost |

---

## 7. Recommendations, ranked

Every gain below is **[I]** until step 0 measures it. The fixed numbers are arithmetic from verified facts.

### Item 0: Measurement harness and baseline (PR A)
- **Gain:** none by itself. It turns every later PR into a before/after with numbers, and it shows which of items 1-5 matter most.
- **Cost:** about 1-2 days. **Risk:** none (scopes compile out of shipping builds).
- **Depends on:** nothing.
- **Follows:** UE Insights and CSV tooling (verified commands in 6.3); BF3's practice of profiling priority and update cost separately [V].

### Item 1: One-line engine settings, each A/B'd (PR B)

| Setting | Expected gain [I] | Risk |
|---|---|---|
| `SetMeshDrawPath(EDynamicMeshDrawPath::StaticDraw)` in `AcquireMesh` | Less render-thread time per view per frame. Chunks enter cached mesh draw commands. | Low. Fast-update paths are unused (`SetMesh` only) [V: Slonk code]. |
| Build tasks at `ETaskPriority::BackgroundNormal` | Fewer frame hitches when 8 builds contend with frame work | Low. Builds may take slightly longer under load. |
| `SetEnableRaytracing(false)` for chunks with edge > a few km | Fewer BLAS builds and less BLAS memory. Far chunks are culled from the TLAS anyway (`r.RayTracing.Culling` 3, radius 300 m) [V: UE source]. | Check Lumen GI and reflections near ridgelines. |
| `ShadowCacheInvalidationBehavior = Rigid` on chunks | VSM pages stop redrawing for the swell's WPO. The swell is on the sea, which hardly casts shadows. | Stale shadows only if the morph (item 3) moves geometry a lot, so re-test after item 3. |
| HoldSpin near the ground, or rotating the sun and sky instead of the world | If the A/B shows the spin costs real ms (transform updates of hundreds of components, VSM invalidation), a design decision for William | Behavioural: captures already hold the spin. |
| `r.Shadow.Virtual.NonNanite.IncludeInCoarsePages 0` | Epic calls it "a significant performance win" [V] | Distant mountain shadows from coarse pages may vanish, so check visually. |

- **Cost:** about 1 day plus the A/B runs.
- **Depends on:** item 0.
- **Follows:** Epic VSM docs and UE 5.8 source.

### Item 2: Lean chunk primitive (PR C)

- **What:**
  - A `UPlanetChunkComponent` with an `FPrimitiveSceneProxy` that uses `FLocalVertexFactory`.
  - **One shared 16-bit index buffer** for every chunk, 8,704 triangles.
  - Per-chunk position, tangent and UV buffers built **as final arrays on the worker** (no `FDynamicMesh3`), with half UVs where the audit allows.
  - Static draw path, ray tracing and Lumen cards per chunk (bounds cards, as the dynamic mesh does).
  - Parked chunks keep their compact arrays.
- **Gain** (arithmetic from verified facts):
  - Vertex data 2.3 → about 0.23-0.36 MB per chunk.
  - Vertex-shader invocations −83% in every pass: depth, base, VSM and the shadow cascades.
  - Upload bandwidth about −90%.
  - No game-thread overlay conversion or tangent computation per show [I].
  - Lower build time, since 9 overlays × 8.7k triangles are no longer appended [I].
- **Cost:** about 1-2 weeks. **Risk:** medium:
  - matching ray-tracing and Lumen behaviour;
  - the precision audit of the UV channels;
  - tests that use `FDynamicMesh3` (`ChunkBuildCrcForTest`, `BuildChunkScatterForTest` with `OutSkirtCm`) must be ported.
- **Alternative:** RealtimeMeshComponent Core (MIT) cuts the effort but lacks Lumen cards in Core [V].
- **Depends on:** item 0. It makes items 3 and 5 cheaper.
- **Follows:** Landscape's shared buffers [V: UE source]; Frostbite's single shared grid buffer [V]; GPU Gems 2's single vertex and index buffer [V]; Ulrich's compact per-chunk data [V].

### Item 3: Geomorphing (PR D)

- **What:**
  - Per vertex, the radial delta to the parent's surface, from the parent's kept `Heights` (exact at even vertices, interpolated along the parent's diagonal at odd ones), plus the parent's normal (octahedral).
  - Per chunk, the parent's centre and edge as static custom primitive data.
  - In the vertex shader, `m = saturate((d − a·E_p)/(b·E_p − a·E_p))` with `b = SplitFactor`, so the chunk looks exactly like its parent at the swap, and the merge hysteresis covers the return. Apply `WPO −= Dir·Δ·m` and blend the normal in the pixel shader. Skirts stay.
- **Gain:** removes geometric pops, and most lighting pops if the normal is blended. Measured as pops per second over 1 px.
- **Cost:** about 3-5 days (build + material). **Risk:** low to medium:
  - neighbours from different parents can disagree slightly at shared edges (the skirts hide it);
  - the WPO now moves geometry, so revisit the VSM `Rigid` choice;
  - motion vectors from WPO need the material's velocity output.
- **Depends on:** easier after item 2. With today's component it would add an eighth UV layer, the most `FLocalVertexFactory` takes [I].
- **Follows:** Ulrich 2002 [V]; CDLOD's per-vertex variant [V] as a later refinement; Landscape's vertex-factory morph [V].

### Item 4: Screen-space-error, frustum-aware selection and build scheduling (PR E)

- **What:**
  - Split by `ε·K/D > τ` (τ about 1.5 px), with ε = the largest delta among the children's vertices from item 3, plus a minimum depth by distance for the fields the material draws.
  - Nodes outside the frustum get τ × 4.
  - Priority = needed SSE × in-frustum × approach speed.
  - Staged builds (mesh first, scatter after).
  - Detail tiles become task prerequisites.
  - Prefetch ancestors and the path ahead.
- **Gain** [I]:
  - Fewer chunks over the sea and plains, which are most of a planet. Today the sea is refined to 25 cm cells near the camera although its height is flat.
  - More detail on rough ground.
  - A shorter queue and less latency.
  - Fewer chunks built behind the camera.
- **Cost:** about 1 week. **Risk:** medium (tuning; rivers drawn from vertex fields need the floor).
- **Depends on:** item 3, which supplies ε; it can start with ε estimated per level.
- **Follows:** Ulrich and Cesium SSE [V]; BF3 global priority [V]; MSFS requests by on-screen size and bandwidth [S]; Star Citizen "polygons per pixel" [V]; CDLOD frustum selection [V].

### Item 5: Fill the missing shading band with GPU normal maps (PR F, possibly two PRs)

- **What:**
  - Port `Refine` to HLSL, evaluated chunk-relative on an integer lattice plus a float offset.
  - An RDG compute pass per new chunk: bicubic upsample of the CPU structure samples, plus Refine at 4× → a 257² RG8/BC5 normal slice in a texture-array atlas.
  - The material uses the slice beyond the near field and keeps its 16 m-1 m bump noise near.
- **Gain** [I]:
  - Distant mountains and slopes keep their relief from orbit, descent and low flight. This is the band no layer currently draws.
  - Lighting stops jumping at swaps.
  - Allows `GridSteps` 64 → 32 later if measured fine, a further 4× vertex saving.
- **Cost:** about 2-3 weeks. **Risk:**
  - medium-high: a CPU/GPU noise mismatch shows only as shading, which is acceptable;
  - float precision handling;
  - texture-array lifetime.
- **Depends on:** items 2 and 3, for a clean custom data and material path.
- **Follows:** GPU Gems 2 normals at 2× [V]; Elite's generated normal textures and double or double-float noise [V]; Proland's normal producers [V]; Frostbite's per-pixel normals [V].

### Item 6: Near-ground POM + PDO + contact shadows experiment (PR G, material only)

- **What:** within about 30-50 m, on the dominant plane of the nearest lattice, POM on the sets with a height channel. The material outputs Pixel Depth Offset, and the sun gets a short contact-shadow length.
- **Gain:** ground depth on foot and in landing views.
- **Cost:** about 3-5 days, plus the 12-minute material rebuilds.
- **Risk:** medium. There is a GPU cost, and PDO defeats early-Z on near ground. Grazing-angle swimming [S]. Compare with item 5 alone before keeping it.
- **Depends on:** item 0, to measure the BasePass delta.
- **Follows:** Epic's contact shadow docs [V]; Star Citizen [V]; Tatarchuk's POM [S].

### Grouping into PRs, each with a before/after

| PR | Contents | Before/after measurement |
|---|---|---|
| A | Item 0 | Baseline report only |
| B | Item 1 | Render-thread ms, VSM ms, BLAS count and memory, frame-time p95, A/B tables |
| C | Item 2 | VRAM for vertex buffers, upload and proxy ms, vertex-shader-bound passes (PrePass, ShadowDepths), build ms by depth |
| D | Item 3 | Pops per second over 1 px (near 0 expected), a capture pair |
| E | Item 4 | Visible and built chunks per phase, queue length, latency by depth, detail debt |
| F | Item 5 | GPU ms for the compute pass, VRAM of the atlas, capture pairs from 2 km / 20 km / orbit |
| G | Item 6 | BasePass ms within 50 m, a capture pair on foot |

### Not recommended now
- **Full GPU height generation with readback:** it doubles every land rule (CPU and HLSL) and must solve float precision. Revisit after C-E if builds still dominate.
- **CBT, clipmaps or spherical clipmaps rewrite:** none fits UE's VSM, Lumen and ray-tracing expectations as well as real chunk primitives do. They would also replace a working, tested system.
- **Nanite, Virtual Heightfield Mesh, global RVT, Landscape, Mesh Terrain:** not usable for runtime planets in stock 5.8 (section 3.2).
- **Raising `MaxConcurrentBuilds` or `MaxUploadsPerUpdate`** before step 0 shows where the time goes.

---

## 8. Licences of code found

| Code | Licence | Use |
|---|---|---|
| Ulrich chunklod demo | Public domain [V] | Free to read and follow |
| CDLOD (fstrugar/CDLOD) | MIT [V] | Free with attribution; the paper is the reference |
| libcbt / libleb (Dupuy) | Public domain and MIT [V] | Free |
| large_cbt (AnisB) | **No licence file** [V] | Do not copy; follow the CC BY 4.0 paper |
| Proland | BSD-3 per a README [S]; the download page names no licence and points to Inria for commercial use [V] | Treat as unclear; implement from the papers |
| RealtimeMeshComponent Core | MIT [V]; Pro is commercial | Usable as a dependency |
| UE engine source (Landscape, Water, VHM, GeometryFramework) | Epic's UE EULA | Use and adapt inside this UE project. [I] Check the EULA before pasting engine code into a public repository. |
| GPU Gems 2, BF3, Frostbite, HZD, FC5, Star Citizen, Elite, KSP2, MSFS, NMS | Talks and articles | Ideas only; no code was taken |

---

## 9. Sources

**Papers and talks**
- Ulrich, chunked LOD page and code (public domain): https://tulrich.com/geekstuff/chunklod.html
- Ulrich 2002 paper (HTML copy): https://masters.donntu.ru/2011/fknt/liseenko/library/article1.htm
- Strugar, CDLOD repo and paper (MIT): https://github.com/fstrugar/CDLOD (`cdlod_paper_latest.pdf`)
- Losasso & Hoppe, geometry clipmaps: https://hhoppe.com/proj/geomclipmap/
- Asirvatham & Hoppe, GPU Gems 2 ch. 2: https://developer.nvidia.com/gpugems/gpugems2/part-i-geometric-complexity/chapter-2-terrain-rendering-using-gpu-based-geometry
- Clasen & Hege, spherical clipmaps (EuroVis 2006): https://diglib.eg.org/items/7b198898-fef4-4d95-9e5b-2141938ad59b/full
- Dupuy, libcbt: https://github.com/jdupuy/libcbt
- Unity / Dupuy CBT terrain, SIGGRAPH 2021: https://www.advances.realtimerendering.com/s2021/Siggraph21%20Terrain%20Tessellation.pdf
- Benyoub & Dupuy 2024: https://arxiv.org/abs/2407.02215 (full text https://arxiv.org/html/2407.02215); code https://github.com/AnisB/large_cbt; Intel article https://www.intel.com/content/www/us/en/developer/articles/technical/cbt-for-large-scale-game-components.html
- Proland docs: https://proland.inria.fr/doc/proland-4.0/core/html/index.html; download page https://proland.inria.fr/download.html
- Kooima et al. 2009: https://www.evl.uic.edu/pubs/1561
- Outerra, depth precision: https://outerra.blogspot.com/2012/11/maximizing-depth-buffer-range-and.html
- Star Citizen, CitizenCon interview: https://gamersnexus.net/gg/2636-citizencon-parallax-occlusion-mapping-sean-tracy-interview
- No Man's Sky, GDC 2017: https://gdcvault.com/play/1024265/Continuous-World-Generation-in-No; write-up https://gamedeveloper.com/programming/video-how-continuous-world-generation-works-in-i-no-man-s-sky-i-
- Elite Dangerous: https://80.lv/articles/generating-the-universe-in-elite-dangerous/
- KSP2 Developer Insights #12 (now 404; search snippets only): https://www.kerbalspaceprogram.com/news/dev-diaries-developer-insights-12-planet-tech
- MSFS, Fuentes GDC 2022 deck (not fetched, over 10 MB): https://www.asobostudio.com/files/inline-images/Designing_Terrain_System_Fuentes_Lionel.pdf; https://gdcvault.com/play/1027838/Advanced-Graphics-Summit-Designing-the
- Andersson 2007, Frostbite: https://www.advances.realtimerendering.com/s2007/Andersson-TerrainRendering(Siggraph07)-CourseNotes.pdf
- Widmark 2012, BF3: https://media.contentapi.ea.com/content/dam/eacom/frostbite/files/gdc12-terrain-in-battlefield3.pdf
- Far Cry 5 terrain, GDC 2018: https://gdcvault.com/play/1025480/Terrain-Rendering-in-Far-Cry
- Far Cry 4 adaptive VT: https://gdcvault.com/play/1021761/Adaptive-Virtual-Texture-Rendering-in
- Horizon Zero Dawn placement: https://www.slideshare.net/guerrillagames/gpubased-procedural-placement-in-horizon-zero-dawn (official PDF https://www.guerrilla-games.com/media/News/Files/GDC2017_VanMuijden_GPUBasedProceduralPlacementInHorizonZeroDawn.pdf timed out)

**Cesium**
- Globe settings: https://cesium.com/learn/cesiumjs/ref-doc/Globe.html
- Horizon culling: https://cesium.com/blog/2013/04/25/horizon-culling/

**Unreal**
- Virtual shadow maps: https://dev.epicgames.com/documentation/en-us/unreal-engine/virtual-shadow-maps-in-unreal-engine
- Nanite: https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-virtualized-geometry-in-unreal-engine
- Contact shadows: https://dev.epicgames.com/documentation/en-us/unreal-engine/contact-shadows-in-unreal-engine
- Geometry Scripting (dynamic meshes: no Nanite or Lumen), via search: https://dev.epicgames.com/documentation/en-us/unreal-engine/geometry-scripting-users-guide-in-unreal-engine
- RealtimeMeshComponent: https://github.com/TriAxis-Games/RealtimeMeshComponent; features https://triaxis.games/realtime-mesh

**UE 5.8 engine source** (local, `C:/Program Files/Epic Games/UE_5.8/Engine/`)
- `Source/Runtime/GeometryFramework/{Public/Components/MeshRenderBufferSet.h, Private/Components/DynamicMeshSceneProxy.h, Private/Components/BaseDynamicMeshSceneProxy.cpp, Public/Components/BaseDynamicMeshComponent.h}`
- `Source/Runtime/Engine/{Private/Components/SceneComponent.cpp, Private/Components/PrimitiveComponent.cpp, Public/SceneTypes.h, Engine.Build.cs, Public/Materials/Material.h, Private/VT/RuntimeVirtualTexture.cpp, Classes/Components/StaticMeshComponent.h}`
- `Source/Runtime/Landscape/Public/LandscapeRender.h`, `Shaders/Private/LandscapeVertexFactory.ush`
- `Plugins/Experimental/{VirtualHeightfieldMesh, MeshPartition, MeshTerrainMode}`
- `Plugins/Runtime/ProceduralMeshComponent`
- `Source/Runtime/Renderer/Private/{VirtualShadowMaps/VirtualShadowMapArray.cpp, Lumen/LumenHardwareRayTracingCommon.cpp, RayTracing/RayTracingInstanceCulling.cpp}`
- `Source/Runtime/Core/{Private/ProfilingDebugging/TraceAuxiliary.cpp, Private/ProfilingDebugging/CsvProfiler.cpp, Public/ProfilingDebugging/CountersTrace.h, Public/ProfilingDebugging/CsvProfiler.h, Public/Async/Fundamental/Task.h}`
- `Source/Runtime/RHI/Public/RHIGPUReadback.h`, `Source/Runtime/RenderCore/Public/RenderGraphUtils.h`
- `Source/Developer/TraceInsights/Private/Insights/TimingProfiler/TimingProfilerManager.cpp`, `.../Tests/FunctionalTests/ExportCommandsTests.cpp`

**Slonk code**
- `unreal/Source/Slonk/PlanetTerrainComponent.cpp` (lines cited inline), `PlanetTerrain.cpp` 1497-1560, `LandDetail.cpp` 490-518, `PlanetBody.cpp` 2808-2818, `SlonkTiming.h`
- `tools/planet_materials/terrain_material.py` 1-60, 327-329, 1088-1171
- `unreal/Config/DefaultEngine.ini` 15-42
