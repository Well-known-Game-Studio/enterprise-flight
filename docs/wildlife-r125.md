# Wildlife in motion · R125

![Herd movement on planetary terrain](media/r125_field.jpg)

## Behavior on the ground

Each animal uses its existing stable member seed to time its bites, breaths, pauses and looks around. A feeding animal can straighten partway and settle its chest while neighbors keep eating. An alarm raises the head. Rest is a standing posture. The herd still decides where to travel together.

During a run the shoulders and hips alternate, with a smaller vertical movement at the head. The effect follows distance through the stride. It fades down each leg to zero at the planted foot. The final ground sample accounts for the displaced position. Whole cycles in the hourly material clock avoid a jump at the wrap. Keep the saved M_Fauna material, the walker branch in tools/planet_materials/fauna_material.py, and WalkerMotion in FaunaHabitat.cpp together.

![Matched close views from both versions](media/r125_anatomy.jpg)

The large body and neck sections now round the intervening corners while preserving both ends. The same interpolation carries the bend weights into each new section. Thighs taper into the hocks, tails gain a tuft, and the arthropods have joint plates driven by the phase of the corresponding leg. These extra sections are confined to the closest meshes.

## Understory

The terrain component enables patchy cover on generated planets. Broad patches roughly ten metres across break into smaller tufts around two metres across. The field follows the planet surface in three dimensions. Grass reuses its existing probability draw and shrubs retain their footprint. Shrubs in thin patches have shorter crowns. Uniform scatter remains available for the existing reference worlds in the test harness.

## Field review

The captures use SpaceTest with the map's directional light, fixed steps at 16 frames per second and a temporary side camera tracking an individual. The game generated each group, its pose, terrain, vegetation and movement. The camera and targeted search were removed before the final build.

| Star | Seed | Strangeness | Group | Members |
| --- | --- | --- | --- | --- |
| G | 5 | 0 | `10000130e0000843` | 18 grazers in open grassland |
| G | 12 | 0 | `1200006e700009f8` | 25 crested runners at a woodland edge |
| G | 5 | 0 | `100001317000084f` | 37 crested runners in a forest |
| M | 5 | 1 | `10000130e0000843` | 18 six-legged compass walkers |

Group IDs encode the kind, cube face and cell on a planet. The same cell on another planet can contain a different species.

The scripts used a terrestrial planet with radius 6300 km, storms off, a jump to green terrain, then `fauna only herd`, `fauna goto herd 250 species 0`, `fauna watch herd 8 low` and `fauna startle`. The red-star planet used species 1. A seed alone can select a different nearby herd. The matched dust test used the same cell explicitly.

## Visibility in motion

![Woodland dust comparison](media/r125_dust.jpg)

On the first pass the herd disappeared behind bright plumes in woodland. Niagara now starts each puff at 58 cm per metre of body length, down from 110 cm. Daytime opacity ranges from 0.10 on wet ground to 0.30 on dry ground, down from 0.60. The tint retains more soil color. The speed, rainfall and night gates are unchanged.

The forest replay uses the same herd, viewing distances and flight sequence. The exact pose, clock time and particle positions differ. The grassland and woodland-edge recordings predate the dust adjustment. The matched forest run and red-star world use the revised settings.

## Verification on Mac

Unreal 5.8 on Mac Metal SM5, 1152 × 648 offscreen. The editor module rebuilt after the camera and search hooks were removed. Seven C++ translation units passed the project's strict shadowing and narrowing checks. The saved shader text matched the material generator. Windows was not tested.

Of 29 selected automation tests, 27 passed. Both EarthGolden tests also failed on this Mac in R124. The flora fingerprints were unchanged. Of the fauna fingerprints, only walker motion changed, from `0xe93843b1` to `0xd6544c60`. The historical references are intact.

- Across 132 cases, the largest close, middle and distant meshes contained 2,924, 412 and 32 triangles. The tests found no invalid faces, incorrect foot counts or ground penetrations.
- BodyLanguage checks independent head positions, settling, alert override, the hourly wrap and opposite shoulder and hip movement. Both herd contact tests, both spacing tests and HerdDust passed.
- Understory retained 1,529 of 2,260 cover instances across the test patches. All 170 sampled instances outside cover and shrubs kept their transforms. Rebuilding the same patches produced identical transforms.

The optional synchronous shader compilation override caused an engine assertion in a separate studio run. The comparison uses the successful replay with normal asynchronous compilation. Launching with Python disabled also logged an experimental Toolset Registry startup error about PythonTestRunner. No field capture reported a material compilation failure.
