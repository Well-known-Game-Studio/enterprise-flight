# Grazers and alien tree variation · R123

![Earth and six-legged herds on terrain](media/r123_field.jpg)

## Reproducing the field check

Use a Mac Development editor build and SpaceTest. Run the game with an isolated user directory. The following commands are for a `-SlonkScript` file. The console equivalents take the `ship` prefix. Ground details and the nearest herd depend on the start location and local star direction.

```text
spawnplanet terrestrial 6300 seed 5 strange 0 storms none
wait 1
terrain goto green 350
wait 1
fauna only herd
fauna goto herd 250
wait 1
waitterrain
fauna watch herd 8 low
waitterrain
wait 3
fauna startle
wait 6
fauna watch herd 22
waitterrain
wait 3
fauna watch off
fauna strange 1
fauna plans
```

Find the six-legged grazer in the printed herd plans and repeat from `fauna goto herd 250 species 0` using its zero-based index. Restore `fauna only all` after inspection. The watch in the game centers on the group. The review camera followed the first member's grazing circle from the side. It used the game’s generated terrain, instanced herd meshes and movement material. The temporary camera and recording code are excluded from the game.

## Rendering

![Earlier and revised close meshes](media/r123_before.jpg)

The comparison uses separate camera angles and lighting. The six-legged samples use different seeds.

The closest grazer tier is enabled by default. Four-legged herds select one of four builds from their persistent group ID. Six-legged species select a dorsal profile from their body plan and retain their own leg height, girth, barrel length, horn trait and gait. The material reads the same head pivot, gait phases, leg flex and hoof anchors as before. A herd still draws as one instanced component. The three distance meshes retain their budgets and the camera thresholds for the last two tiers. The previous R122 study switch affects the 150-triangle tier only.

The close tier switches to the former near mesh at a projected size of 1.24 including the large bounds used for animated herds. This targets roughly 85 pixels of animal length at 1080p, with variation by aspect, build and orientation. The older 30- and 2-triangle Earth tiers remain useful at a distance. No skeletal actors, texture imports or additional material slots are required.

## Variety

![Tree families from four variant seeds each](media/r123_flora.jpg)

| Family | Variation |
| --- | --- |
| Earth grazer | Standard, heavy with wide horns, slender with tall horns, hornless |
| Six-legged herbivore | Fan, overlapping plates, narrow spines, paired ridges |
| Stalk cap | Free growth, solitary dome, overlapping shelves, bowls |
| Fan | Free growth, upright blades, spreading rosette, broad parasol |
| Tubes | Free growth, sparse trumpets, narrow spires, splayed sprays |
| Bulb | Free growth, single lantern, satellite pods, slender clusters |

Tree and giant proportions use a growth habit selected from the species' existing variant. Each family retains one unconstrained form. The other three bias its parameters while leaving some individual variation. The same form drives the near mesh, distant crown and footprint fitting. Existing alien plants can therefore change appearance and footprint. The code makes no extra population rolls. This pass leaves shrubs, grass, aquatic fauna, fliers and insectoids alone.

## Checks

`Slonk.Fauna.CloseGrazers` checks the mesh budget, normal orientation, ground clearance at full neck dip, foot placement and phases over four Earth builds and 64 alien samples. `Slonk.Flora.GrowthHabits` checks all four profiles for trees and giants in all four families, verifies structural differences with random placement excluded, and checks the three detailed tiers against their existing budgets.

## Field observations

The 13-second recording combines two fixed-step Unreal runs on the Mac. The first 6.5 seconds follow a 43-member Earth herd. The second half follows a 45-member six-legged herd in another patch of the same generated world. Each sequence has a cut from grazing to startle, then a cut to the higher camera. The animals use the game's own movement and coat shading. The alien run changes the fauna profile on a terrestrial world. The tree and giant variants were inspected separately in the controlled comparisons.

SpaceTest supplied the directional light. The review used Metal SM5, 1152 by 648 pixels, 16 frames per simulated second, with erosion, dynamic global illumination, reflections and motion blur disabled for capture. The fixed step does not measure real-time performance. Terrain waits hit their time limits with some chunks still refining. Ground was present in both close shots. Shrubs briefly obscure the nearest animals. Ground shadows are faint enough that individual hoof contact is difficult to judge across the whole stride. This run does not establish contact on steep slopes.

The close-up geometry checks found 68 distinct meshes from the 68 samples. Counts ranged from 1,548 to 2,588 triangles. No reversed or degenerate faces or misplaced hoof anchors were detected. The lowest head vertex remained 2.35 cm above the reference plane in normalized mesh space at full grazing tilt.

The Mac editor rebuild passed after removal of the recording rig. The final headless run passed 28 of 30 targeted checks, including animal spacing, startle, sliding, changing terrain resolution, ground contact, mesh cache lifetime and plant budgets. The two failing checks, `Slonk.Fauna.EarthGolden` and `Slonk.Flora.EarthGolden`, produced the same checksum values and error messages as the original R122 control run with unmodified wildlife code. The reference values were left unchanged. Unreal also logged Python toolset startup errors for AgentSkill and PythonTestRunner during capture. Windows, packaged builds and frame rate were not tested.
