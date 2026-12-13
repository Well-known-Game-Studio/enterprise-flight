# Procedural and simulated clouds: shapes and how they evolve

Scope: methods for generating cloud shapes and making them evolve over time in graphics and games, from noise and weather maps to physically based simulation, LES data, mesoscale patterns and planet-scale drivers. Costs and resolutions are given where the sources state them. Research date 2026-12-12.

## Noise and map-driven modelling (Perlin-Worley, weather maps, erosion, advection) and how shipped games animate clouds

### Takeaway
The shipped-game standard (Guerrilla's Nubis line, 2015-2023) builds density from a 2D weather/"modelling" map plus a height gradient by cloud type, eroded by Perlin-Worley and Worley noise. Its own authors say noise plus height gradient alone gives clouds that look "very procedural", because nothing shows why a cloud has the shape it has. Shipped clouds mostly evolve by scrolling and changing the maps. Real formation and dissipation, or simulated shapes, arrived only with Guerrilla's voxel/SDF work for Burning Shores (2023). Other things known to look wrong: frequent birth and death (flicker), cotton-ball contrast, and repetition at sky scale.

### Cited Findings
- Schneider's Horizon Zero Dawn system combines Perlin and Worley noise. One description: Perlin is multiplied by inverted Worley, or Worley's web-like shapes are subtracted from Perlin's low-density regions, so one 3D texture sample gives both billows and wisps. — [GameDev.net HZD cloud thread](https://gamedev.net/forums/topic/680832-horizonzero-dawn-cloud-system/5307801/); [Schneider SIGGRAPH 2015 slides](https://www.advances.realtimerendering.com/s2015/The%20Real-time%20Volumetric%20Cloudscapes%20of%20Horizon%20-%20Zero%20Dawn%20-%20ARTR.pdf)
- The 2015 talk names the core failure of the textbook method: noise combined with a gradient for density over height gives nice but obviously procedural clouds, because there are no larger governing shapes or visual cues for what is going on. — [Schneider 2015, ARTR slides](https://www.advances.realtimerendering.com/s2015/The%20Real-time%20Volumetric%20Cloudscapes%20of%20Horizon%20-%20Zero%20Dawn%20-%20ARTR.pdf)
- Schneider said the HZD weather map is not a dedicated asset. It is a combination of several kinds of scrolling noise, some of it hand-painted. Weather changes therefore came from scrolling and blending maps, not from simulated life cycles. — [GameDev.net HZD cloud thread (Schneider's post)](https://gamedev.net/forums/topic/680832-horizonzero-dawn-cloud-system/5307801/)
- Nubis rendered whole weather scenarios in about 2 ms on PS4. — [Nubis: real-time volumetric cloudscapes in a nutshell (Guerrilla, SlideShare)](https://www2.slideshare.net/guerrillagames/nubis-realtime-volumetric-cloudscapes-in-a-nutshell)
- Nubis Evolved (SIGGRAPH 2022 Advances, Horizon Forbidden West) followed the 2015 and 2017 talks. It stores instructions for building 3D clouds from limited 2D information rather than storing 3D clouds. — [SIGGRAPH 2022 Advances slides](https://advances.realtimerendering.com/s2022/SIGGRAPH2022-Advances-NubisEvolved-NoVideos.pdf); [Guerrilla: Nubis Evolved](https://www.guerrilla-games.com/read/nubis-evolved); [PlayStation Blog on Burning Shores clouds](https://blog.playstation.com/?p=377555)
- Nubis Cubed (SIGGRAPH 2023, Burning Shores) moved away from the 2.5D methods to voxel clouds:
  - Clouds are modelled with fluid simulation.
  - Ray marching is accelerated with compressed signed distance fields.
  - Dense voxel data is up-rezzed in a way that avoids memory-access bottlenecks.
  - Clouds work as a time-of-day skybox and as fly-through "explorable" terrain. The renderer was built in under six months.
  - The public abstract gives no voxel resolution or ms cost.
  — [Guerrilla: Nubis Cubed](https://www.guerrilla-games.com/read/nubis-cubed); [Nubis Cubed slides, Advances 2023](https://advances.realtimerendering.com/s2023/Nubis%20Cubed%20(Advances%202023).pdf); [Schneider portfolio: voxel storm cloud in Burning Shores](https://andrewschneider.artstation.com/projects/dK93zW)
- Guerrilla also gave a GDC talk, "The Real Time Volumetric Superstorms" (Forbidden West storms). — [GDC Vault](https://gdcvault.com/play/1027688/The-Real-Time-Volumetric-Superstorms)
- Cotton balls and repetition (a renderer vendor's guide, not peer-reviewed):
  - Too much density contrast gives hard, artificial "cotton ball" forms; too little gives flat fog.
  - Noise that looks right on a small object looks repetitive when stretched across a sky. The suggested fix is several noise frequencies with varied mapping coordinates.
  — [Novedge V-Ray tip on volumetric clouds](https://novedge.com/blogs/design-news/v-ray-tip-creating-realistic-volumetric-clouds-in-v-ray)
- Vimont et al. (2020) survey procedural practice:
  - Stratiform clouds are usually slabs of multiresolution noise, which animate consistently from place to place.
  - Convective clouds are usually scaffolds of implicit shapes (proto-particles, warped blobs, ellipsoids) with noise added.
  - Procedural animation relies on user key-frames with in-betweening by linear blending or optimal transport.
  — [Vimont et al. 2020, Interactive Meso-scale Simulation of Skyscapes (PDF)](https://people.cs.uct.ac.za/~Jgain/wp-content/papercite-data/pdf/vimont2020.pdf)
- Webanck et al. 2018, "Procedural Cloudscapes" (Eurographics, CGF 37(2)):
  - A compact procedural model for cloud types across altitudes, with primitive-based field functions so a user can author cover over large distances.
  - Animation is key-frame interpolation, with morphing solved as optimal transport.
  - The paths of cover primitives come from an anisotropic shortest-path problem whose cost depends on terrain elevation and wind.
  — [Eurographics DL](https://diglib.eg.org/handle/10.1111/cgf13373); [HAL hal-01730789](https://hal.archives-ouvertes.fr/hal-01730789); [author PDF](https://perso.liris.cnrs.fr/eric.galin/Articles/2018-cloudscapes.pdf)
- Dobashi et al., SIGGRAPH 2000, "A simple, efficient method for realistic animation of clouds":
  - A cellular automaton over binary cloud states, with Boolean rules for growth, extinction and advection by wind, extending Nagel's CA. It suits landscape-scale cumulus animation.
  - The authors note that a plain CA gave unnatural animation because clouds were born and died too often. This flicker is an early, documented tell of cheap evolution models.
  — [SIGGRAPH history entry](https://history.siggraph.org/?p=118250); [paper PDF (aminer)](https://static.aminer.org/pdf/PDF/000/593/259/a_simple_efficient_method_for_realistic_animation_of_clouds.pdf)
- Double Negative's "Timeless Advection" (Jupiter Ascending, SIGGRAPH 2015 talk):
  - A sculpted velocity field is made non-divergent, and density is advected along it with a strength set as a function of time.
  - The volume at any frame therefore does not depend on history, so each frame of a huge VDB can be computed alone on its own machine.
  - They also stamped animated VDB instances onto a base cloud to get pyroclastic detail without simulating it.
  — [Keip & Walsh 2015, Wrangling a Gas Giant for Jupiter Ascending](https://history.siggraph.org/wp-content/uploads/2022/10/2015-Talks-Keip_Wrangling-a-Gas-Giant-for-Jupiter-Ascending.pdf)

### Inferences
- Our setup is the HZD/Nubis pattern: a map, a type and height profile, Perlin-Worley detail, and noise layers that drift and are reborn every couple of days. Their documented weakness is ours too: no governing shapes. Recognisable shapes need a structure between the coverage map and the noise: anvils, towers, roll-cloud edges, the organised cells we already add. Nubis moved to SDF/voxel shapes taken from fluid simulations for this reason.
- Timeless advection fits a time-lapse clock. Density at time t is a closed-form function of t (a displacement along a divergence-free field, scaled by t), not an integrated state. Scrubbing or jumping the clock then costs nothing and never drifts. Cross-fading two such phases (like our noise rebirth) would hide the fact that the displacement stays bounded.
- Dobashi's flicker note argues for hysteresis or minimum lifetimes wherever our rank transport or regime switches let a column change state. Columns that blink on and off each frame read as a CA at time-lapse speeds.

### Gaps
- I could not read the full Nubis Evolved (2022) or Nubis Cubed (2023) slide decks: both PDFs exceed the 10 MB fetch limit. Missing: voxel resolutions, SDF compression ratios, ms costs on PS5, and whether Burning Shores clouds evolve in time (flipbooks or simulation) or are static sculpted volumes. The GDC "Superstorms" talk content was also not read.
- I found no primary source on how other shipped games (e.g. MSFS, RDR2, Star Citizen) handle formation and dissipation in detail, as opposed to scrolling. Only forum discussion of MSFS was found (see the planet-scale section).
- Noise texture resolutions for HZD (commonly cited as 128³ Perlin-Worley base and 32³ Worley detail) were not confirmed by any source I read.

## Physically based simulation for graphics (Dobashi/Miyazaki, Goswami/Neyret, Hädrich/Pirk, Vimont, Thunderscapes, learned generation)

### Takeaway
Physically based cloud simulation in graphics has gone from cellular automata and coupled map lattices (2000-2002) to full atmospheric solvers with microphysics, ground coupling and data assimilation: Stormscapes 2020, Weatherscapes 2021, Thunderscapes 2025. These cover domains of about 10-50 km at roughly 0.2-7 s per frame, far from game real time. The approaches that do run in real time are all hybrids: a coarse simulation (Lagrangian parcels, a few Eulerian layers) plus procedural noise amplification keyed to the simulated state. Learned 3D cloud generators exist but are small (32³-64³) research prototypes.

### Cited Findings
- **Dobashi line**
  - Dobashi, Nishita, Miyazaki and Yoshida, "Modeling and Dynamics of Clouds Using a Coupled Map Lattice". — [SIGGRAPH history](https://history.siggraph.org/learning/modeling-and-dynamics-of-clouds-using-a-coupled-map-lattice-by-blasko)
  - Miyazaki, Dobashi and Nishita's Japanese paper on cell dynamics driven by air currents and Bénard convection uses a CML. Updrafts give cumulus and cumulonimbus; Bénard convection gives cell-shaped and roll-shaped clouds such as altocumulus and cirrocumulus. — [IPSJ award PDF (Miyazaki)](https://ftp.ipsj.or.jp/award/9faeag0000004ej9-att/S_Miyazaki_Rei.pdf)
  - The CML cloud model descends from Yanagita and Kaneko (1996). They found phases matching stratus, cumulus, stratocumulus and cumulonimbus as ground temperature and air moisture are varied. — [Yanagita & Kaneko, Coupled Map Modeling for Cloud Dynamics (arXiv chao-dyn/9609011)](https://ar5iv.arxiv.org/html/chao-dyn/9609011)
  - Miyazaki, Dobashi and Nishita (Eurographics 2002 short paper) moved to a PDE atmospheric fluid model for cumulus and cumulonimbus with turbulent-vortex features. — [Eurographics DL](https://diglib.eg.org/items/ebb0bc5f-bbd8-4fde-925a-bfc910b3fdf9)
  - Dobashi, Kusumoto, Nishita and Yamamoto, "Feedback Control of Cumuliform Cloud Formation based on CFD" (SIGGRAPH 2008, TOG 27(3):94). Simulation parameters are adjusted automatically, plus artificial external forces, so a CFD cumulus grows into a target shape. A later keyframe extension lets users give shapes at several key frames. A later critique noted that the 2008 control converged slowly. — [Dobashi project page](https://ime.ist.hokudai.ac.jp/~doba/projects/cloud_control/cloud_control.htm); [follow-up paper (Hokkaido)](https://eprints.lib.hokudai.ac.jp/repo/huscap/all/62780/e98-d_11_2034.pdf)
- Harris (2003) ran cloud dynamics PDEs, with water phase changes, on GPUs in real time and rendered with impostors. — [UNC tech report TR03-040](https://techreports.cs.unc.edu/papers/03-040.pdf); [Harris 2003 paper](https://users.cg.tuwien.ac.at/bruckner/ss2004/seminar/A3b/Harris2003%20-%20Simulation%20of%20Cloud%20Dynamics%20on%20Graphics%20Hardware.pdf)
- **Goswami and Neyret**
  - "Real-time Landscape-size Convective Clouds Simulation and Rendering" (VRIPHYS 2017) is a hybrid: a coarse Lagrangian model of air parcels plus procedural amplification with volumetric noise (hypertextures inside large spherical parcels).
  - It avoids sampling the transparent air around clouds, validates against predictive (thermodynamic) diagrams, and lets users set cloud base and top altitudes.
  — [Eurographics DL](https://diglib.eg.org/handle/10.2312/vriphys20171078); [PDF](https://diglib7.eg.org/bitstream/handle/10.2312/vriphys20171078/001-008.pdf); [HAL](https://hal.univ-grenoble-alpes.fr/hal-03748553v2)
  - Goswami (STAG 2019) adds a precomputed noise "cloud map" for single-layer cumulus. Simulation plus rendering runs at about 200 fps at landscape scale. — [STAG 2019 PDF](https://diglib.eg.org/bitstream/handle/10.2312/stag20191365/071-078.pdf)
  - Goswami's survey (The Visual Computer 37(7), 2021) compares methods by simulation time, rendering time and frame rate, and names AI-based generation as future work. — [Springer](https://link.springer.com/article/10.1007/s00371-020-01953-y)
- **Stormscapes** (Hädrich, Makowski, Pałubicki, Banuti, Pirk, Michels; SIGGRAPH Asia 2020, TOG 39(6):175)
  - First-principles buoyancy and air pressure capture changes in atmospheric density and temperature gradients, including inversions.
  - Cloud types: cumulus, stratus, stratocumulus, and supercells (clusters of cumulonimbus). Three supercell variants: classic, low-precipitation, high-precipitation. Troposphere to about 13 km.
  - It can be coupled with real-time weather-service measurements ("clouds in the now").
  - Stated limits: no ice clouds (cirrus), and no ground-air heat feedback.
  - Extent conflict: the paper and press say about 20 × 20 km at interactive rates; Google Research's page says 10 × 10 km.
  — [Google Research](https://research.google/pubs/stormscapes-simulating-cloud-dynamics-in-the-now/); [80.lv interview](https://80.lv/articles/stormscapes-simulating-cloud-dynamics/); [KAUST Discovery](https://discovery.kaust.edu.sa/en/article/1086/cloud-simulations-get-a-dose-of-realism)
- **Weatherscapes** (Amador Herrera et al., SIGGRAPH Asia 2021, TOG 40(6):204)
  - Adds heat and water exchange between ground and atmosphere: radiative transfer, a soil-infiltration model coupled to microphysics, and a Kessler-type scheme extended with the Wegener-Bergeron-Findeisen process for mixed-phase ice growth.
  - Validated on precipitation events and Foehn winds.
  - Nowcasts by streaming weather data into the simulation.
  — [Google Research](https://research.google/pubs/weatherscapes-nowcasting-heat-transfer-and-water-continuity/); [author PDF](https://storage.googleapis.com/pirk.io/papers/Amador-Herrera.etal.2021-Weatherscapes.pdf)
- **Vimont, Gain, Lastic, Cordonnier, Abiodun, Cani** (Eurographics 2020, CGF 39(2))
  - Model: a stack of 3-7 irregularly spaced 2D Eulerian layers (e.g. 10/800/1600 m; up to 7000-9000 m for cirrus) on a 256²-512² grid with about 200 m cells, a 30 s time step and domains up to 50 × 50 × 10 km.
  - Cost: the CPU version averages 4.3 s per frame at 512². Per-scenario times are 1.3-6.75 s. The authors expect under 1 s on GPU.
  - Cloud type: each cell gets a WMO cloud form from altitude and convection strength, plus column thickness for nimbostratus versus stratocumulus. It is then upsampled with harmonic noise using type-specific parameters (e.g. low-frequency wispy noise where advection is strong and convection weak).
  - Stability: hard type boundaries caused flicker in space and time. They cluster cells by k-means on 5D vectors that include position, time, convection and altitude, so a type stays stable across cells and frames.
  - Vertical placement: cells are moved vertically by type (stratiform centred on the layer's isobar, cumuliform flat-bottomed).
  - In-betweening: density is semi-Lagrangian-advected for N frames between simulation steps.
  - Reproduced: shore breezes, convection cells, island cumulus, diurnal cycles, orographic stratus, and cumulus, altostratus, cirrus and cirrostratus together.
  - Limits: the sky ends abruptly at the 50 km margin. Coupling to a synoptic-scale weather model is named as future work. Rain is not modelled.
  — [Vimont et al. 2020 PDF](https://people.cs.uct.ac.za/~Jgain/wp-content/papercite-data/pdf/vimont2020.pdf); [Eurographics DL](https://diglib.eg.org/handle/10.1111/cgf13954)
- The same group's "Volcanic Skies" (2024) couples an eruption plume to the atmospheric model both ways. — [IP Paris research portal](https://researchportal.ip-paris.fr/en/publications/volcanic-skies-coupling-explosive-eruptions-with-atmospheric-simu/); [PDF](https://pubs.cs.uct.ac.za/1691/2/Volcanic%20Skies.pdf)
- **Thunderscapes** (Hao, Pan, Xiang, Shen; arXiv Dec 2024; PACMCGIT 2025, DOI 10.1145/3728312)
  - Physics: mesoscale microphysics in a Grabowski-style extended warm-cloud scheme with temperature interpolation for cold processes. Classes: vapour, cloud water, cloud ice, rain, snow. It is coupled with hydrometeor electrification for lightning.
  - Storm types: single-cell, multicell, squall line, supercell.
  - Grids and costs, uniform grid, Δt = 1 min, semi-Lagrangian, Houdini 20 with OpenCL on an RTX A6000:
    - Single cell: 18 × 12 × 18 km on 450 × 301 × 450, 0.48 s per frame.
    - Multicell: 20 × 15 × 20 km on 500 × 376 × 500, 0.81 s per frame.
    - Squall line and supercell: 30 × 15 × 30 km on 500 × 251 × 500, 0.54 s and 0.68 s per frame.
    - Real-case scenes: 0.24-0.64 s per frame.
  - Validation: 24-hour cloud coverage against weather-service data, cloud-fraction profiles, and a rise-peak-decline in flash rate.
  - Anvils: it argues that Stormscapes does not reproduce the downwind spread of anvils under upper-level winds and that Thunderscapes matches observations better. No dedicated anvil mechanism is described.
  — [arXiv 2412.00703 (v4 HTML)](https://arxiv.org/html/2412.00703v4); [OpenAlex record](https://api.openalex.org/works/doi:10.1145%2F3728312)
- **Learned 3D cloud generation (all small research prototypes)**
  - Leonard, Thuerey and Westermann (2025) train an unconditional diffusion model on 1,000 simulated volumetric clouds (JangaFX fluid simulator, buoyancy plus turbulence) and use it as a prior for single-view reconstruction with a differentiable physically based volume renderer. A monoplanar latent of about 2 MB is about 50× smaller than one cloud's volume. — [arXiv 2501.05226](https://arxiv.org/abs/2501.05226v3)
  - "NnD" (2025) generates 3D cloud scenes by diffusion from 32³ crops of physics-based simulations. — [arXiv 2506.10112](https://arxiv.org/pdf/2506.10112)
  - A public 3D DDPM produces 64³ convective-cloud vertical-velocity cells. The model card says only a minority of raw samples are usable single cells. — [Hugging Face model card](https://huggingface.co/HoqueMahmudul/convective-cloud-denoising-diffusion-probabilistic-model-3d)
  - 2D satellite-like cloud fields: a conditional GAN (2022) generates them from meteorological conditions and catches large-scale patterns but not fine texture. A later "CloudFlow" uses flow matching conditioned on environmental profiles. — [arXiv 2207.02191](https://arxiv.org/abs/2207.02191)

### Inferences
- Vimont et al. is the closest published analogue to our pipeline: a coarse simulated state, a cloud-form taxonomy, then type-specific noise upsampling. Two of its fixes carry straight over. (a) Stabilise each column's regime and type with clustering or hysteresis in space and time, so advected cells do not flip type frame to frame. (b) Put stratiform layers on an isobar (an iso-altitude), keep cumuliform bases flat, and set thickness from the connected column. They also name coupling to a synoptic model as future work, which our planet map already is.
- Yanagita and Kaneko's result is a cheap regime oracle that fits our map. Their CML moves between stratus, cumulus, stratocumulus and cumulonimbus phases as surface temperature and moisture vary. Our closed/open/streets choice could be driven by surface-air temperature contrast and moisture (or stability) per cell in the same way, instead of being painted.
- Thunderscapes, Stormscapes and Weatherscapes are offline at 0.2-1 s per frame on a workstation GPU for 10-30 km boxes, too slow for a game frame. They could be used offline to bake a library of storm life cycles (single cell, multicell, squall line, supercell anvil spread). The library could be stored as compressed SDF or VDB sequences (as Nubis Cubed does) and instanced where our weather map's storms are, played back at the time-lapse rate.
- Goswami/Neyret's Lagrangian parcels show how to get real cumulus life cycles cheaply: each parcel has buoyancy, a base, a top and a lifetime, with noise inside. A per-region pool of thermals rising, spreading and decaying could put real growth and death into the near 3D layer at about 200 fps-class cost.
- Learned generators are not ready to supply volumes in a game. Their sizes (32³-64³) and failure rates are far below what a cloud deck needs. A latent "shape library" (a monoplanar latent of about 2 MB per cloud) could be a future way to vary hero clouds.

### Gaps
- Stormscapes and Weatherscapes grid resolutions and per-frame timings were not found. The Weatherscapes PDF exceeds the fetch limit, and the Stormscapes summaries give only "interactive rates".
- Herrera's work beyond Weatherscapes, and any 2022-2026 SIGGRAPH/Eurographics cloud-authoring papers apart from Thunderscapes and the learned-volume papers above, were not found in this pass.
- The Goswami & Neyret 2017 resolution and timing figures were not extracted. The 200 fps figure is from the 2019 STAG follow-up.
- Years and venues of the CML cloud papers by Dobashi/Miyazaki (around 2000-2001) were not confirmed.

## LES and cloud-resolving model output in graphics; real fields versus procedural ones

### Takeaway
LES cloud fields are increasingly public: UCLA-LES and PALM shallow-cumulus runs with seconds-level output, MicroHH runs used in Cloud4D, and the Disney Cloud VDB as a single production asset. The usual conversion is liquid water content to a scattering coefficient, then Monte Carlo path tracing. Real cloud fields have measurable statistics a procedural sky can be tested against. Individual cloud area-perimeter fractal dimension is about 1.35 and depends on scale and type. Cloud number scales as a power law in area over at least six orders of magnitude.

### Cited Findings
- Cloud4D (arXiv Nov 2025):
  - Renders MicroHH LES cumulus by converting liquid water content to scattering coefficients and path tracing in Blender Cycles: 1,500 images per camera from MicroHH volumes and 1,000 from Terragen volumes, 15,000 images in all.
  - Terragen volumes are used only for pre-training because they are not physically realistic. This is an explicit judgement that procedural volumes differ from LES ones.
  — [arXiv 2511.19431](https://arxiv.org/pdf/2511.19431)
- LMU Munich UCLA-LES shallow-cumulus dataset: 3D cloud fields every 10 s over 6 h, for offline benchmarks such as radiative transfer and cloud-motion tracking. Its rendering ray-marches through precomputed two-stream irradiances and uses liquid water only. — [LMU open data 10.57970/5d0k9-q2n86](https://opendata.physik.lmu.de/5d0k9-q2n86/)
- LMU PALM-LES (EUREC4A) dataset: 8 h of trade-wind cumulus, with 3D output at 10 m and 5 m horizontal spacing, and 1 s output over a 2-minute window. Licence CC BY-SA 4.0. — [LMU open data 10.57970/r4wfp-kp367](https://opendata.physik.lmu.de/r4wfp-kp367/)
- Villefranque et al. (2019, JAMES): a Monte Carlo path-tracing library for 3D radiative transfer in highly resolved cloudy atmospheres. The authors had earlier rendered a large-domain ICON LES video with graphics path-tracing software. — [Villefranque et al. 2019 PDF](https://www.cnrm-game-meteo.fr/IMG/pdf/villefranque_et_al-2019-james.pdf)
- A PNNL/Geoscience Data Journal library (2026) collects liquid-cloud LES cases. It is a source of case set-ups rather than renderable fields. — [PNNL publication note](https://www.pnnl.gov/publications/data-library-liquid-clouds-modelled-large-eddy-simulation-framework)
- Disney Cloud dataset (Walt Disney Animation Studios):
  - One large, highly detailed volumetric cloud in Field3D and VDB, with a low-resolution "sixteenth" preview grid and a full-resolution grid.
  - The full grid is about 1.5 GB with conventional compression and 16-bit quantisation.
  — [Disney Animation: clouds](https://disneyanimation.com/resources/clouds); [Disney Research datasets](https://la.disneyresearch.com/datasets/); [NeuralVDB 2024 paper](https://research.nvidia.com/labs/prl/neuralvdb/neuralvdb2024.pdf)
- Fractal dimension:
  - Lovejoy (1982) measured individual cloud perimeter against area (p ∝ √a^D) and got D ≈ 1.35, close to 4/3, now the standard value.
  - Gifford (1989) found D rising from 1.35 to 1.77 for the largest clouds (over 2.5 × 10⁴ km²).
  - Counting interior holes inflates D.
  - By type: cirrus, with ragged tenuous edges, D = 1.37; cumulonimbus, with smoother edges, D = 1.18.
  — [EGUsphere preprint 2024-552](https://egusphere.copernicus.org/preprints/2024/egusphere-2024-552/egusphere-2024-552.pdf); [NPG 31, 497, 2024](https://npg.copernicus.org/articles/31/497/2024/)
  - A 2026 ACP paper argues that strict fractal dimension relates perimeter to measurement resolution, not to area, and proposes an "ensemble" fractal dimension for whole cloud fields. — [ACP 26, 6951, 2026](https://acp.copernicus.org/articles/26/6951/2026/acp-26-6951-2026.html)
- Cloud number scales with area as n ∝ a^−α, with a nearly constant exponent over at least six orders of magnitude. — [EGUsphere preprint 2025-3486](https://egusphere.copernicus.org/preprints/2025/egusphere-2025-3486/egusphere-2025-3486.pdf)

### Inferences
- These statistics are shape tests, not single numbers to tune to, which fits our "Earth is one sample" rule. Three checks a headless lab could compute from the 2D shell or a top-down render:
  - The slope of the area-perimeter log-log plot, with holes excluded.
  - How D changes with cloud size: it should rise for the largest systems.
  - The cloud-size histogram: it should be a power law with no preferred size.
  A Worley-cell or uniform-puff field shows up as a bump at one size in the histogram and too low or too constant a D.
- Edge character by type is measurable: cumulonimbus edges are smoother (D around 1.18), cirrus more ragged (around 1.37). Erosion noise strength could be keyed to cloud type so that storm towers get firmer edges than cirrus or stratocumulus.
- The UCLA-LES (10 s × 6 h) and PALM (1 s) sets are short time series of real cumulus life cycles. They could be used offline to fit lifetimes and the rates of growth and decay of individual cells for the near layer's thermals, or to make a small baked library of evolving cumulus.

### Gaps
- No graphics paper was found that measures procedural game clouds against LES fields quantitatively (D, size spectrum, edge sharpness). Cloud4D's "not physically realistic" verdict on Terragen is qualitative.
- The value of the size-distribution exponent α was not found in what I read. It is commonly quoted around 1.6-2 for number density, but that is unverified here.
- Disney Cloud's full-resolution grid dimensions were not confirmed.

## Mesoscale organisation in graphics (closed/open cells, streets, spirals, bands)

### Takeaway
Graphics has very little on purpose-built generators for mesoscale cloud organisation evaluated against satellite imagery. The relevant pieces are scattered:
- CML/Bénard-convection cloud cells and rolls (Miyazaki/Dobashi).
- Simulated convection cells in Vimont et al.
- Phasor noise, a controllable oriented-stripe primitive.
- Conditional GANs trained on satellite fields, which get large-scale patterns but not texture.

The meteorology gives clear targets for life cycles and sizes: open cells oscillate on about 3-hour periods; streets are 20-200 km long and 2-10 km wide; a fog → streets → open-cell sequence develops downstream in cold-air outbreaks.

### Cited Findings
- Miyazaki/Dobashi/Nishita's CML model produces cell-shaped and roll-shaped clouds (altocumulus, cirrocumulus) from Bénard convection, besides cumulus and cumulonimbus from updrafts. — [IPSJ award PDF](https://ftp.ipsj.or.jp/award/9faeag0000004ej9-att/S_Miyazaki_Rei.pdf)
- Vimont et al. reproduce convection cells forming cumulus with their layered simulation. The "convection cells" scene is 3 layers at 512² and 2.73 s per frame on CPU. — [Vimont et al. 2020](https://people.cs.uct.ac.za/~Jgain/wp-content/papercite-data/pdf/vimont2020.pdf)
- Procedural phasor noise (Tricard, Efremov, Zanni, Neyret, Martínez, Lefebvre; SIGGRAPH 2019, TOG 38(4):57):
  - It recasts Gabor noise as a phasor field that separates local intensity from phase. Passing the phase through a periodic profile gives oscillations with set frequencies and constant contrast.
  - Frequency, orientation and anisotropy can vary smoothly in space, and the authors target stripes, ridges and ripples.
  - 2D and 3D code is public.
  - "Phacelle" noise (2026 blog) is a much cheaper directional alternative.
  — [HAL hal-02118508](https://hal.archives-ouvertes.fr/hal-02118508/); [DOI 10.1145/3306346.3322990](https://www.doi.org/10.1145/3306346.3322990); [code](https://github.com/mfx-inria/phasornoise); [Phacelle blog](https://blog.runevision.com/2026/01/)
- NASA Earth Observatory: closed-cell decks give little or no rain, and open cells open up as rain begins. Open cells oscillate, forming and disappearing over about three hours. — [NASA Earth Observatory: open and closed cells over the Pacific](https://science.nasa.gov/earth/earth-observatory/open-and-closed-cells-over-the-pacific-87456)
- EUMeTrain: cloud streets are roughly 2D convection rolls, seen as parallel bands 20-200 km long and 2-10 km wide. A typical life cycle runs from stratus or sea fog to streets and often ends as open cells. — [EUMeTrain: Cloud Structure in Satellite Images](https://resources.eumetrain.org/satmanu/CMs/ClStr/navmenu.php)
- A conditional GAN (2022) produces satellite-like cloud fields from meteorological conditions. It captures large-scale patterns but needs work on fine texture. CloudFlow (flow matching, conditioned on environmental profiles) followed. — [arXiv 2207.02191](https://arxiv.org/abs/2207.02191)
- The LAPS cloud-downscaling write-up blends Worley cellular noise for cumulus with Perlin noise for stratus. It is an operational-meteorology visualisation, not peer-reviewed. — [LAPS cloud downscaling algorithm](https://stevealbers.net/allsky/downscaling/cloud_downscaling_algorithm.html)

### Inferences
- Our rank transport (Poisson/Worley cell ranks, phasor-noise streets) is consistent with the available primitives. The literature adds two things.
  - Life cycles: open cells should not be static Worley cells. Each cell's rim could be given a phase that cycles over about 3 h of game time, with neighbours out of phase, so the pattern churns at time-lapse speed while total cover stays fixed.
  - A downstream sequence: in cold air flowing off ice or a cold coast over warmer sea, the regime should go stratus/fog → streets → open cells with distance (fetch) along the trajectory. That is a spatial gradient our map can give from distance-from-coast along the wind.
- Street spacing and aspect ratio can be checked against EUMeTrain's 2-10 km width and 20-200 km length. Phasor noise's spatially varying frequency and orientation allow streets to widen downstream (rolls deepen with the boundary layer) and to follow the low-level wind.
- Rain as the trigger for the change from closed to open cells (NASA) suggests a cheap rule: where the map's drizzle or precipitation rate in a marine deck passes a threshold, let open cells spread through the closed field as pockets of open cells (POCs), rather than placing open cells by latitude alone.

### Gaps
- I found no graphics paper that generates tropical-cyclone spiral bands, frontal bands, gravity-wave bands or von Kármán vortex streets procedurally and evaluates them against satellite imagery. Searching for this was limited, and the gap may be real.
- Reaction-diffusion or spectral-synthesis methods for cloud cells in graphics were not found in this pass.
- No quantitative satellite metric for organisation used in graphics was found. In meteorology, organisation indices such as I_org or SCAI exist, but they were not sourced here.

## Planet-scale weather for games, learned weather models, and cheap believable time-lapse evolution

### Takeaway
Shipped planet games use deliberately simple climate. Universe Sandbox uses a meridional energy-balance model and clouds from pre-made pictures. Star Citizen's newer planet tech shows planetary volumetric clouds that move, grow and vanish, but no public technical detail. MSFS ingests Meteoblue model data and maps it onto a few appearance controls for volumetric clouds; players report mismatches. No game was found running a GCM, a spherical shallow-water core, or a learned weather model (GraphCast, NeuralGCM) at runtime. NeuralGCM costs about 2 s per step at 1.4° on an H100, which is usable offline but not per frame. A first paper on transferring AI weather models to other planets' atmospheres appeared in 2026.

### Cited Findings
- Universe Sandbox:
  - Climate is a basic open-ended meridional energy-balance model; the developers say a full 3D model would need a GCM.
  - Clouds are not simulated; they are drawn from pre-made cloud pictures. A later update tied cloud speed to a body's temperature and rotation rate.
  - Temperature, ice, water and vapour live on a surface grid, and the speed at which water may flow limits stability.
  — [Universe Sandbox: Climate](https://universesandbox.com/climate); [Climate blog post](https://universesandbox.com/blog/?p=766); [Cloud Speed Simulation, ScienceLog #5](https://universesandbox.com/blog/?p=4795); [Simulating Snow, ScienceLog #4](https://universesandbox.com/blog/?p=4654)
- Star Citizen:
  - The StarEngine demo lists planetary-scale volumetric clouds with volumetric cloud shadows cast into the atmosphere.
  - A CitizenCon 2954 (Oct 2024) recap says the new "Genesis" planet tech showed clouds that move, shrink, grow and vanish.
  - A German report mentions a cheaper quarter-resolution cloud rendering mode in a September 2026 monthly report. This is secondary and unverified.
  — [WCCFTech on StarEngine demo](https://wccftech.com/starengine-video-shows-off-stunning-visuals-for-an-open-galaxy-game/); [CitizenCon 2954 recap blog](https://scopique.github.io/scopique_blog/posts/2024/10/21/citizencon-2954-brave-new-worlds/); [PCGH](https://www.pcgameshardware.de/Star-Citizen-Spiel-3481/News/Wolken-Rendering-Quarter-Res-Monatsbericht-September-2026-1556196/)
- Microsoft Flight Simulator (2020/2024), from forum analyses and not official docs:
  - Meteoblue model data, built for atmospheric motion and thermodynamics, has to be turned into about three appearance properties that control the volumetric clouds. The cloud controls mostly shape appearance rather than meteorology.
  - Volumetric cirrus is hard, and so is adding density without hurting performance.
  - "METAR bubbles" appear where station reports clash with the model field.
  — [MSFS forum: Investigating how MSFS draws clouds](https://forums.flightsimulator.com/t/investigating-how-msfs-draws-clouds-for-weather/482387?page=9); [MSFS forum: Live Weather & cloud rendering thread](https://forums.flightsimulator.com/t/one-weather-presentation-thread-to-rule-them-all-live-weather-cloud-rendering-a-path-forward/781772); [FlyAwaySimulation: MSFS 2020 vs 2024 clouds](https://flyawaysimulation.com/ask/answers/msfs-2020-vs-2024-clouds/)
- Learned weather models, cost:
  - On one H100, per ensemble member and per autoregressive step: NeuralGCM at 1.4° takes about 2.2 s; GraphCast at 0.25° takes about 42.6 s in bf16. The two resolutions differ.
  - GraphCast needs about 25 s for a 24-hour forecast on one A100, about 3 s of it compute.
  - A 10-day GraphCast forecast takes about 1 minute on a TPU, or about 199 s on GPUs including overhead.
  — [arXiv 2604.16429](https://arxiv.org/pdf/2604.16429); [ESA-ECMWF workshop slides](https://airdrive.eventsair.com/eventsairwesteuprod/production-nikal-public/3210b44f47c143cc8c68c52321f565ed); [arXiv 2609.10564](https://arxiv.org/pdf/2609.10564)
- "MarsCast" (arXiv 2608.05054, 2026) studies transfer learning of AI weather foundation models to planetary atmospheres. Only the title and abstract-level listing was seen. — [arXiv 2608.05054](https://arxiv.org/pdf/2608.05054)
- Shallow-water cores on GPUs:
  - HOPE (EGUsphere 2025) is a finite-volume shallow-water core on the cubed sphere in PyTorch, about 2× faster on one RTX 3090.
  - DOE work used GPU implicit time-stepping for spectral-element cubed-sphere shallow water, aimed at climate throughput.
  - A planar GPU shallow-water solver ran interactively at about 15 fps on 512², on 2013-era hardware.
  — [HOPE preprint](https://egusphere.copernicus.org/preprints/2025/egusphere-2025-1889/egusphere-2025-1889.pdf); [DOE EESM](https://eesm.science.energy.gov/publications/accelerating-time-integration-shallow-water-equations-sphere-using-gpus); [arXiv 1309.1230](https://arxiv.org/pdf/1309.1230)
- Ground-to-space planet rendering: one paper combines volumetric clouds with precomputed atmospheric scattering, using a grid projected onto the sphere, for continuous transitions from ground to space. — [Michelic, CESCG 2020](https://old.cescg.org/CESCG-2020/wp-content/uploads/2018/04/Michelic-Real-Time-Rendering-of-Procedurally-Generated-Planets-2.pdf)
- Cheap evolution techniques, already cited above and relevant here:
  - Timeless advection: density as a function of t along a non-divergent field. — [Keip & Walsh 2015](https://history.siggraph.org/wp-content/uploads/2022/10/2015-Talks-Keip_Wrangling-a-Gas-Giant-for-Jupiter-Ascending.pdf)
  - Optimal-transport key-frame morphing with paths constrained by wind and terrain. — [Webanck et al. 2018](https://hal.archives-ouvertes.fr/hal-01730789)
  - Semi-Lagrangian in-betweening between coarse simulation steps. — [Vimont et al. 2020](https://people.cs.uct.ac.za/~Jgain/wp-content/papercite-data/pdf/vimont2020.pdf)
  - Feedback-controlled CFD towards target shapes. — [Dobashi et al. 2008](https://ime.ist.hokudai.ac.jp/~doba/projects/cloud_control/cloud_control.htm)

### Inferences
- Among the planet games surveyed, our storm-life-cycle map is already more physically structured than the cloud drivers of Universe Sandbox or MSFS. The gap is the link from the map to shapes and evolution, not the map itself. MSFS shows that real meteorological fields squeezed through a few appearance controls still look wrong. The mapping from weather state to cloud morphology (type, regime, edge character, vertical profile) matters more than the accuracy of the weather input.
- Several cheap layers could make time-lapse evolution believable without a 3D solver:
  1. Per-cell life cycles with phase (form → mature → decay), driven by the map's storm stage. Offline-baked sequences from a Thunderscapes- or Stormscapes-class run could supply anvil spread and tower collapse.
  2. Timeless, history-free advection for drift, so the clock can be scrubbed.
  3. Temporal hysteresis on regime and type (Vimont's k-means and Dobashi's flicker lesson).
  4. Life cycles tied to regimes: open cells oscillate on about 3 h, and streets give way to open cells downstream.
- A spherical shallow-water or quasi-geostrophic core on the GPU is plausible in cost: a 512² planar solver was interactive in 2013, and cubed-sphere PyTorch cores exist. But no game precedent was found. Its value over our analytic circulation cells would be emergent vortices, fronts and band interactions, especially on gas giants. That remains a hypothesis.
- Learned global models are trained on Earth reanalysis and cost seconds per step. At best they suit offline generation of Earth-like time series to fit statistics such as storm-track density and cyclone lifetimes. They do not suit runtime use on alien worlds. MarsCast shows that transfer to other atmospheres is an open research question.

### Gaps
- Space Engine's cloud and weather method was not found in this pass. Nothing primary was found on how Star Citizen's Genesis clouds evolve (simulation, map-driven, or authored).
- MSFS's official data path was not obtained: Meteoblue grid spacing, levels, update rate, interpolation between updates. The PC Gamer article could not be read.
- No source showed a game or interactive application running GraphCast, Pangu or NeuralGCM, or a GPU spherical shallow-water or QG model, for visuals in real time.
- No gas-giant-specific procedural or simulated band and vortex method with costs was found, apart from DNeg's film workflow. Jupiter Ascending's talk describes distributed Houdini simulation, timeless advection and VDB stamping, without per-shot costs.
