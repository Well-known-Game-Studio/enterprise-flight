# Land animals and undergrowth · R124

![Earth and alien habitats in SpaceTest](media/r124_ecosystems.jpg)

## Field observations

The four sites below use the normal generators, terrain, instance materials and map light in SpaceTest. The camera for this review follows a member from the side or looks down on the group. The search for the first two groups sampled nearby habitat cells. The camera and search hooks are temporary and are absent from the game.

| Star | Terrain seed | Strangeness | Selected herd | Site |
| --- | --- | --- | --- | --- |
| G | 5 | 0 | 48 grazing quadrupeds | Green savanna |
| G | 12 | 0 | 15 crested runners | Shaded woodland |
| M | 5 | 1 | 43 burrowers | Rust-colored plain |
| A | 12 | 1 | 21 compass walkers | Golden plain with turquoise understory |

The terrain seed alone does not fix the camera or the nearest herd. The chosen groups are recorded below so the individual silhouettes can also be checked in isolation.

| Group ID | Visible form |
| --- | --- |
| `100001352000085d` | Common grazer |
| `100000d3e00007f5` | Runner |
| `10000134e0000851` | Burrower on the M-star planet |
| `100000d3800007f6` | Compass on the A-star planet |

To inspect the red-star planet, start SpaceTest with the following Slonk script. Use a fresh session for each planet. Substitute the other seed, star type and strangeness above for other sites. Use the species index from `fauna plans` when switching profiles.

```text
spawnplanet terrestrial 6300 seed 5 strange 1 star m storms none
wait 1
terrain goto green 350
wait 1
fauna only herd
fauna plans
fauna goto herd 250 species 1
wait 1
waitterrain
fauna watch herd 10 low
waitterrain
wait 2
fauna startle
wait 4
fauna watch herd 21
waitterrain
wait 4
fauna watch off
fauna only all
```

The review uses Unreal 5.8 on Mac, Metal SM5, offscreen at 1152 × 648. The game clock advanced 1/16 s per captured frame. Motion blur, dynamic GI, reflections and terrain erosion were disabled for inspection. Terrain streaming used bounded waits. A few distant patches were still refining. These are Development game views and give no measure of shipping frame rate.

## Form and distance

![Study of nine animal forms](media/r124_animals.jpg)

Earth herd IDs choose among the previous four builds and four new ones. The runner uses the hind pair of the herd gait. Its forelimbs are tucked against the torso. The underlying habitat, threat and navigation simulation still treats it as a herd animal. The plan description in the console describes that base grazer. New six-legged variants use paired dorsal sails or a broad armored wedge. Three arthropods have radial eyes, high stilt legs or digging claws. Their shape follows the species genome, so different groups of one alien species agree.

The close, middle and distant meshes retain each new form's silhouette, with a shared tiny final mesh per base plan. The gallery uses independent framing and controlled pigments. Actual size, color and markings come from the planet.

![Four plant families at two scales](media/r124_plants.jpg)

Half of non-Earth grass and shrub variant IDs select folded foliage. Stalk caps bloom, fans carry paired leaflets, tubes grow spear rosettes and bulbs form seed heads. Grass and bushes share a family but use different part counts. Each leaf tapers from root to tip and folds on a central rib. Intermediate and far meshes use simpler blades. Trees and giants retain the R123 habits.

## Movement and testing

Every member has a stable step phase, lift and path frequency derived from its existing seed. Stride length still follows body size and divides the route into whole strides. The phase is included at turn boundaries as well as in the current stride. The individual path moves inward along the radius of its grazing circle, at most a quarter of a body length and never beyond the space reserved for that member. A planted foot keeps its touchdown offset. It blends toward the next one in swing. The offset eases out before the simulation clamps the last turn to one kilometre of history.

Keep the walker branch of `tools/planet_materials/fauna_material.py`, the saved `M_Fauna` material and the CPU model in `FaunaHabitat.cpp` together. The walker test checks the source fingerprint. The field tests cover the saved material on Metal.

- `Slonk.Fauna.FieldForms` checks 132 samples for winding, triangle budgets, support points and ground clearance across three distances.
- `Slonk.Flora.Forms` checks 360 forms and counts both halves of each new folded leaf.
- `Slonk.Fauna.IndividualGait` holds stride, size and heading constant across 48 seeds. It checks variation, repeatability, clearance and planted feet across the hourly clock wrap.
- `Slonk.Fauna.HerdNoSlide` and `Slonk.Fauna.AlienHerdNoSlide` measure contact through turns, stops, escape and changes of direction. The two herd spacing tests cover separation.

## Mac verification

The editor module rebuilt with the capture hooks removed. The five changed C++ translation units passed the repository's strict compile check. The stored vertex shader text matches the material builder. Windows and packaged builds remain untested.

The final Development automation run covered 24 tests. 21 succeeded, one succeeded with an unrelated HTTP timeout warning, and two failed. The two spacing checks passed separately. The largest alien herds averaged 0.18 cm/s of planted-foot drift on the move. Of the six Earth herds, the highest mean through a turn scenario was 0.77 cm/s. Brief higher slips still occur during abrupt turns. The controlled 48-member test covered eight phase bins and 2,203 consecutive stance samples across the clock wrap.

Both EarthGolden tests already failed on this Mac. Flora matched the earlier run exactly. The only changed fauna fingerprint against that run was walker motion, from `0xe836b5cc` to `0xe93843b1`, expected for the new movement. The historical golden values are unchanged. Check the motion fingerprint on the platform used to record the reference before refreshing it.

The video shows three moving herds in real time followed by half-speed close views. The shaded runners are briefly occluded by a tree. The green savanna and blue-white star captures preceded the long-route safeguard. The woodland and red-star views use the updated shader. All four field runs started with grazing herds and cover short departures. The long-distance check uses automation.
