# R105 · Fleet visual review

**Start with the Andorian escort and cruiser, then tackle repetition within roles.** The closest overall pair is the Klingon K’t’inga and its ceremonial flagship. That relationship is intentional. The Andorians are a more useful place to change geometry because ships with different jobs and very different lengths share nearly the same side outline.

Across 528 design pairs, the seven highest overlaps are within a fleet. The closest pair from different groups is the civilian freighter and Andorian cruiser at 65.3%. Even there, the broad gray cargo blocks and blue armor make them easy to distinguish in a well-lit close view. The bigger opportunity is to give a player approaching a second ship of the same class something new to see.

Three kinds of repetition need different responses.

- **Ships with different jobs share a profile.** The Andorian pair scores 93.1% from the side and 66.6% overhead. The Tellarite cruiser and freighter share 75.1% overall, with a similar stack of luminous engines. Change a major volume and the stern layout before adding small details.
- **A small number of kits do most of the work.** The Miranda scores 76.3% across seeds and 97.9% among matching seed residues. The Andorian patrol goes from 69.3% to 96.7%. The Vulcan survey ship goes from 70.0% to 95.2%. Additional random span changes alone will rarely show from a distance.
- **Shared geometry can be desirable.** Keep the ceremonial cruiser related to its base ship, the Vulcan launch compatible with its berth and the Borg silhouette cubic. Their visual identity can live in the fittings, patterned lighting and surface hierarchy.

**Engineering priority alongside the art pass.** Check the cube’s duplicate pipe joints before increasing mesh density anywhere. The nine cube samples each contain over 134,000 coincident triangles beyond the first copy. The generated Starfleet hangars also have a small, reproducible fixture placement error.

## Recommended order

1. **Andorian escort and cruiser.** The strongest avoidable confusion is in profile. Seed 66 makes a good baseline. Compare 67 and 68 from the side, then from above. For an especially close combination compare escort 66/81/120 against cruiser 67/82/121. These groups reach 87.7% median overlap across the three views. Both classes change their wing sweep together. The cruiser is over twice as long in the test, yet the bridge height, thin waist and horizontal drive line imply similar scale. Keep the escort compact and move the cruiser machinery vertically. Carry the new section through to the stern. Protect the patrol dish and the blue-white strips. Check against all three roles in the same formation.
2. **Starfleet and civilian traffic.** Correct the duplicate hangar fixtures first. Compare the generated refit directly with the player model. Refine the saucer-to-neck joint, pylon roots and dorsal housings. Carry the Miranda's level of configuration change into Excelsior. Give the civilian ship purpose-built support structures and contrasting service materials. The Orion and Tellarite merchants already demonstrate how a different payload changes a hull. Keep the civilian bridge, cargo attachment and propulsion language separate from both.
3. **Civilization variants.** Keep the existing role choices. Add a second independent geometry choice within each Halo, Bastion and Bloom role, then reuse its design language on the corresponding station. Tune Prism and Foundry across culture keys. Use Kestra as a comparison for how far handedness can move the outline.
4. **Romulan line.** Start with the Escort and the two large warbirds. The big ships are easier to tell apart head-on than their aft rails suggest in profile. Use the negative space between wings as a design parameter. Vary the aft arch, ventral mass and head carriage together. Keep the classic gray Bird-of-Prey separate from the later green line. Check side, rear and oblique views before increasing feather density.
5. **Klingon refits.** The closest outlines are also the most understandable. Preserve the common cruiser frame. Spend the changes on the D7 wing cut, K’t’inga drive shoulders and ceremonial crown. Check a reduced-light pass and distant formation before increasing emissive intensity. A flagship should still look like a K’t’inga.
6. **Secondary variants.** Break up repeated kit combinations with two independent, bounded options per role, such as a stern assembly and a forward instrument package. Use stable draws derived from the existing seed. Protect existing identity, names, registries, saved classes and clearance. Try this on the Orion interceptor, Vulcan survey ship and Tellarite tug. The cube and docked launch have good reasons for keeping a fixed envelope.

## Checks for the next pass

- Repeat the same seeds and cameras. Compare 66 with 81 and 120 as well as 67 and 68. A change visible only between adjacent seeds can still repeat through a fleet.
- Render a mixed formation at common world scale, then render small contacts against a bright planet and dark sky. Ask a second viewer to call out class and heading without labels. Use disagreement to decide whether to spend more geometry. The scores below do not estimate how often a player will confuse ships.
- Inspect aft lights while rotating and receding, including temporal shimmer and texture streaming. Verify that recognition survives disabling emissives. Give bright rings a recessed physical surround so bow sensors and propulsion look different.
- Retest collision bounds, berth clearance, moving rings, auxiliary craft recovery, cloaking and registry placement after hull changes. Profile busy yards on Mac and Windows before choosing detail cutoffs. Avoid raising every mesh to the most expensive ship's density.

## Lighting, materials and distance

The two review lights were reduced together with the camera held fixed. The ship lights remain enabled. Use the distant view to check the outline and the reduced-light view to see which details still carry identification.

- **Starfleet and civilian.** The saucer windows and radial pools remain visible. The refit and Excelsior also retain their long blue nacelle strips. The repeating wedge-shaped pools look deliberately regular. Check the fixture aim and falloff before adding more. The civilian carrier loses most of its gray cargo arrangement. Put handling lights at real latches with different spacing per load.
- **Klingon and Romulan.** The D7's cooler tips still separate it from the red later cruisers. Gold alone barely separates the flagship in shadow. Keep the dark armor and give the crown a short, localized reflected highlight. The orange engines on the early Bird-of-Prey are unusually strong. Later ships share the same green edge strip. Use the inner arch and rear tower to signal size on the larger ships.
- **Orion and Andorian.** Warm bridge rows and violet drives survive on the merchant. The interceptor loses much of the cockpit. Use a fine reflected canopy edge. The three blue Andorian hulls leave almost identical warm bridge rows, cyan cheek lights and short engine grilles. Change the spacing and placement with the underlying machinery.
- **Vulcan and Tellarite.** The lit copper-ring liners remain among the clearest family identifiers. Keep the segmented pattern. Give the small launch a more modest inset. Tellarite green apertures read clearly while the arm ends and cargo sides disappear. Use paired work lamps on the tug and recessed light along the freighter rail.

- **Unknown civilizations.** The cyan Halo rim, amber Bastion edges, magenta Bloom tips, cyan Prism seams, Foundry work lights and lime Kestra collar are legible. The small white window strip recurs across otherwise unrelated ships. Try a culture-specific opening shape and interval before changing palettes.
- **Borg and player reference.** The cube becomes a nearly black silhouette against the star field. Move a few groups of lights along continuous trenches to establish scale. The player's saucer has fewer, broader pools than the generated refit. Match their reach and keep the registry readable.


## Closest pairs

| First | Second | Overall % | Top % | Side % | Bow % |
|---|---|---|---|---|---|
| Klingon K’t’inga | Klingon K’t’inga flagship | 92.7 | 95.7 | 95.2 | 88.4 |
| Klingon D7 | Klingon K’t’inga flagship | 87.0 | 93.3 | 85.5 | 82.2 |
| Klingon D7 | Klingon K’t’inga | 86.3 | 93.3 | 84.9 | 80.6 |
| Andorian Escort | Andorian Cruiser | 80.2 | 66.6 | 93.1 | 76.8 |
| Tellarite Cruiser | Tellarite Freighter | 75.1 | 76.0 | 76.6 | 72.3 |
| Romulan D’deridex | Romulan Heavy warbird | 66.7 | 75.2 | 77.2 | 47.9 |
| Tellarite Cruiser | Tellarite Salvage tug | 66.6 | 55.8 | 71.0 | 71.0 |
| Encounters Civilian freighter | Andorian Cruiser | 65.3 | 53.8 | 81.1 | 61.0 |
| Romulan Stormwing | Romulan Escort | 63.7 | 74.6 | 65.0 | 51.4 |
| Tellarite Freighter | Tellarite Salvage tug | 63.5 | 48.4 | 76.7 | 65.5 |

## Repetition within each design

Higher percentages mean more shared silhouette. The ratios use the measured longitudinal extent. Triangles and proportions are medians of the nine main seeds.

| Design | Within % | Same residue % | Beam ÷ length | Height ÷ length | Triangles | Closest other design | Overlap % |
|---|---|---|---|---|---|---|---|
| Starfleet Constitution refit | 83.5 | 96.4 | 0.472 | 0.217 | 21,914 | Starfleet Excelsior | 55.5 |
| Starfleet Miranda | 76.3 | 97.9 | 0.586 | 0.248 | 16,064 | Tellarite Freighter | 42.9 |
| Starfleet Excelsior | 92.5 | 98.8 | 0.417 | 0.2 | 21,922 | Starfleet Constitution refit | 55.5 |
| Encounters Civilian freighter | 92.7 | 91.0 | 0.41 | 0.176 | 4,100 | Andorian Cruiser | 65.3 |
| Encounters Visitor | 48.1 | 42.0 | 0.565 | 0.581 | 7,808 | Encounters Civilian freighter | 36.8 |
| Klingon D7 | 92.8 | 92.0 | 0.728 | 0.255 | 10,064 | Klingon K’t’inga flagship | 87.0 |
| Klingon K’t’inga | 93.1 | 92.9 | 0.73 | 0.282 | 17,200 | Klingon K’t’inga flagship | 92.7 |
| Klingon K’t’inga flagship | 93.3 | 93.2 | 0.732 | 0.282 | 19,988 | Klingon K’t’inga | 92.7 |
| Romulan Bird-of-Prey | 96.9 | 96.6 | 1.296 | 0.271 | 5,292 | Unknown Bastion | 51.3 |
| Romulan Stormwing | 96.1 | 96.0 | 0.937 | 0.284 | 37,568 | Romulan Escort | 63.7 |
| Romulan Scout | 91.9 | 92.5 | 1.193 | 0.19 | 29,740 | Romulan Escort | 45.7 |
| Romulan Escort | 97.6 | 97.3 | 0.853 | 0.296 | 57,456 | Romulan Stormwing | 63.7 |
| Romulan D’deridex | 94.9 | 94.5 | 0.742 | 0.365 | 122,964 | Romulan Heavy warbird | 66.7 |
| Romulan Heavy warbird | 94.6 | 94.4 | 0.947 | 0.406 | 124,540 | Romulan D’deridex | 66.7 |
| Orion Raider | 76.5 | 97.2 | 0.72 | 0.307 | 4,900 | Unknown Bastion | 60.8 |
| Orion Merchant | 87.2 | 97.0 | 0.426 | 0.369 | 4,864 | Tellarite Freighter | 53.3 |
| Orion Interceptor | 85.3 | 98.4 | 0.652 | 0.211 | 3,152 | Andorian Cruiser | 60.8 |
| Andorian Escort | 82.0 | 97.3 | 0.763 | 0.189 | 6,552 | Andorian Cruiser | 80.2 |
| Andorian Cruiser | 82.2 | 97.1 | 0.712 | 0.189 | 6,376 | Andorian Escort | 80.2 |
| Andorian Patrol | 69.3 | 96.7 | 0.581 | 0.249 | 6,208 | Andorian Cruiser | 53.6 |
| Vulcan Survey | 70.0 | 95.2 | 0.49 | 0.49 | 22,408 | Vulcan Cruiser | 36.5 |
| Vulcan Cruiser | 80.4 | 96.3 | 0.704 | 0.426 | 38,824 | Andorian Cruiser | 43.7 |
| Vulcan Auxiliary launch | 100.0 | 100.0 | 0.557 | 0.557 | 10,204 | Tellarite Cruiser | 56.7 |
| Tellarite Cruiser | 82.8 | 98.7 | 0.629 | 0.524 | 64,576 | Tellarite Freighter | 75.1 |
| Tellarite Freighter | 88.0 | 98.1 | 0.543 | 0.449 | 19,864 | Tellarite Cruiser | 75.1 |
| Tellarite Salvage tug | 91.7 | 98.0 | 0.724 | 0.526 | 16,320 | Tellarite Cruiser | 66.6 |
| Unknown Halo | 50.6 | 100.0 | 0.749 | 0.31 | 21,472 | Unknown Bastion | 60.9 |
| Unknown Bastion | 62.6 | 100.0 | 0.734 | 0.314 | 5,208 | Unknown Halo | 60.9 |
| Unknown Bloom | 58.5 | 100.0 | 0.783 | 0.414 | 18,608 | Unknown Bastion | 59.1 |
| Unknown Prism | 64.1 | 77.1 | 0.906 | 0.391 | 6,016 | Romulan Escort | 60.6 |
| Unknown Foundry | 47.3 | 89.7 | 0.615 | 0.256 | 14,996 | Unknown Bastion | 47.0 |
| Unknown Kestra | 53.7 | 66.1 | 0.691 | 0.316 | 11,520 | Orion Raider | 53.3 |
| Borg Cube | 98.2 | 98.3 | 1.0 | 1.003 | 1,201,352 | Romulan Heavy warbird | 34.6 |

## Civilization keys

The last three columns compare different keys at fixed seeds 66, 67 and 68. Counts of unique geometry and outlines use only the nine ships from the first key. Geometry hashes include vertex and index order. The masks can match even when the meshes differ.

| Family | Keys | Meshes | Outlines | Escort % | Cargo % | Survey % |
|---|---|---|---|---|---|---|
| Halo | 42 and 99 | 3 | 3 | 91.9 | 86.6 | 87.3 |
| Bastion | 43 and 100 | 9 | 3 | 96.3 | 93.6 | 91.3 |
| Bloom | 44 and 101 | 3 | 3 | 92.1 | 85.1 | 80.2 |
| Prism | -45 and -102 | 9 | 9 | 95.7 | 97.1 | 96.0 |
| Foundry | -46 and -103 | 8 | 8 | 94.6 | 91.4 | 93.5 |
| Kestra | -47 and -104 | 9 | 9 | 64.2 | 68.4 | 59.2 |


### What the keys change

Halo, Bastion and Bloom each yielded just three distinct silhouette sets across nine primary samples. The three Halo and Bloom samples for each role also repeated their exported geometry exactly. Bastion varied geometry inside those outlines. The repeated raised bridge on the three forward decks is particularly noticeable side by side. Start by giving one family a different bridge position and another a different centerline section. Keep the role and culture stable while adding a second seed-dependent option to each role.

Prism, Foundry and Kestra already vary within a role. Across the two tested keys, Prism retained 96.0% median overlap. A culture-specific facet direction could do more than a palette change. Kestra reached 64.2%, with striking changes in which side carries the major mass. Preserve that handedness across related ships and stations. These are two example cultures per family.

## Geometry and construction findings

- **Borg cube.** Median 1,201,352 triangles, including a median 139,500 exact repeated triangles per sample. The range is 134,100–147,000 repeats. Seed 66 has 454 consecutive runs of 300 repeated triangles and three of 600. In `BorgCube.cpp`, Pipe emits a ball joint at both ends, then the next leg emits another at the shared elbow. Emit each shared joint once. Preserve random draws and compare identical camera views before and after. Also inspect vent depth. The plate extends 0.004 times the side length above Top, while the glow box only reaches 0.002 above Top. This can bury that light behind the plate. Check with a section cut. The editor stage recorded multi-second cube construction, so profile game-thread work separately from drawing the surface.
- **Starfleet.** Across all 27 samples the refit and Excelsior each repeat 12 triangles and the Miranda repeats 24. In `SpaceVessel.cpp`, Hangar emits one small glow box per side at the same positive lateral offset. Confirm the intended pair and apply the side sign to the offset, or emit it once if intentionally asymmetric. Check every stern in motion.
- **Survey arrays.** Some Halo and Bastion survey samples repeat up to 14 and 6 triangles respectively. Duplicate faces cluster at the shared spoke origin in `SpaceCulture.cpp` near normalized coordinates (−0.192, 0, 0.176). Start each spoke at the hub edge or remove hidden caps. Recheck all arm counts.
- **Mesh integrity.** No generated sample showed a zero-area triangle in the scaled projection test. Two triangles on the player reference collapsed in that calculation. Rechecking the exported reference in double precision found no zero-area triangles. Those two values reflect rounding during projection. The largest opposite-facing coverage on any generated axis was below 0.003%. No large reversed patch emerged. Exact repeated faces do not by themselves establish visible flicker.
- **Detail budgets.** The two large warbirds exceed 100,000 triangles each. The 96 m Romulan scout uses about 27,000 at seed 66, versus about 6,200 on the 324 m Andorian cruiser. Check screen coverage and spawn frequency before spending more on small wing curves. Use the cube’s trenches, the warbirds’ openings and the Tellarite drive housings as features to preserve at distance.

### Player refit baseline

The reference measures 305.0 × 142.6 × 71.7 m. Generated refit 66 measures 306.2 × 142.7 × 66.5 m. The length and width agree closely. Top overlap is 89.1%, side 70.0% and bow 74.6%. Compare the vertical separation of the saucer, engineering hull and nacelles first. Raising the whole ship uniformly would also thicken the already substantial dorsal blocks.

## Ship notes

### Starfleet

- **Constitution refit** — The saucer edge and paired swept pylons carry the refit. In high views the raised blocks crowd the spine. Match neck taper and the secondary hull shoulder to the player ship before adding plate detail.
- **Miranda** — The missing roll bar on 68 is a useful silhouette change. The twin rectangular hangar masses still dominate the stern. Recess their shoulders and give the barless version a dedicated sensor deck.
- **Excelsior** — The long side profile works. The broad rectangular dorsal step competes with the saucer. Flow that step into a terraced impulse deck and keep the long nacelle overhang.

### Encounters

- **Civilian freighter** — The cargo count changes, but flat gray boxes, bright end caps and a tiny bridge carry almost the whole read. Give tankers, container haulers and refrigerated carriers different cross sections, handling gear and lamp spacing.
- **Visitor** — The empty lens is memorable. The pale surface and exposed spar ends leave the heading ambiguous. Preserve the void and add a recessed drive and one distinct leading edge. Check fallback usage before investing.

### Klingon

- **D7** — The simple shoulder and long boom are useful baseline shapes. Keep the plain planes and give the stern a cleaner straight cut and a lower command tower to separate it from later ships.
- **K’t’inga** — The plated wing and red forward aperture help at close range. Deepen the engine shoulders and notch the aft wing so the upgrade still reads with the lights off.
- **K’t’inga flagship** — Gold trim distinguishes the ceremonial fit close up. Keep the common airframe and concentrate a brighter crest and stepped crown around the command pod for recognition in formation.

### Romulan

- **Bird-of-Prey** — The gray disc, orange engines and underside markings separate the early design from the green ships. The dorsal disc is bare in comparison. Add a recessed crown and repeat a small part of the ventral motif at the shoulder.
- **Stormwing** — The forked tail and layered swept wings read well from above. The side collapses to a narrow wedge. Vary the rake and height of the aft fins while protecting the fork.
- **Scout** — The thin uninterrupted gull wing is the strongest small Romulan cue. Keep that arc and use alternate sensor noses and short tip fairings for variants.
- **Escort** — The bow aperture separates this from the Scout. The upper and lower wings merge in oblique views. Offset their trailing edges and vary the depth of the lower cradle.
- **D’deridex** — The hollow body reads beautifully abeam but closes into a green mass at the high forward angle. Offset the upper feather edges and light a few inner decks to expose depth.
- **Heavy warbird** — The wider tips and dorsal rails read best overhead. The side and stern repeat the smaller warbird. Change the aft bridge between the wings and deepen the lower keel while keeping the void.

### Orion

- **Raider** — The projecting claw arms and exposed bronze joints make the job legible. Vary the reach and end tools independently of the center hull and leave the gap open.
- **Merchant** — The raised bridge, orange truss and change from drums to box cargo work together. Refine the broad dark underside with recessed service tracks and load-specific restraints.
- **Interceptor** — The canopy gives scale and the three wing cuts work. The flat underside has little relief. Continue the intake channels under the cockpit and split the engine skirts.

### Andorian

- **Escort** — The short forward body and wide outboard mounts are useful. The same angular bridge and forward lamp recur on all three Andorians. Bury this bridge lower and keep the broad shoulders.
- **Cruiser** — The deep center and filled wing roots distinguish it overhead. Add a second stepped engineering volume and a different stern drive spacing so the larger scale reads head-on and aft.
- **Patrol** — The long sensor spars and raised dish are good tells. The central prow still reads like the cruiser. Cut the cheek armor back to an exposed sensor neck and simplify the drive cluster.

### Vulcan

- **Survey** — The narrow spine and open vertical ring read well from the bow. A second ring changes the side view. Give each survey package its own forward instrument contour.
- **Cruiser** — The horizontal loop around the drive distinguishes it from the survey vessel. Preserve both openings and move mass toward the aft machinery for a heavy variant.
- **Auxiliary launch** — All nine samples have identical geometry. Preserve the shared berth envelope and vary canopy framing, service panels and markings on the same attachment points.

### Tellarite

- **Cruiser** — The rounded brow and thick barrel housings are convincing. The identical bright green circles on both ends weaken heading cues. Recess the forward optics and break up the large smooth brow with shallow seams.
- **Freighter** — Drums, cases and mixed loads read clearly. The vertical engine stack still echoes the cruiser. Add a keel conveyor and use a flatter drive cluster to frame the load.
- **Salvage tug** — The gap between the bronze arms works from above. From behind the drive pattern can pass for the freighter. Extend the tow winches aft and give the tips load-specific heads.

### Unknown

- **Halo** — The arches above the escort and twin cargo rings are strong landmarks. The second civilization still uses a similar nose. Let the key set arch tilt and rim segmentation while retaining the circular opening.
- **Bastion** — The low armored wedge, box payloads and survey outriggers give useful role variation. Both cultures retain much the same stacked deck. Split the prow or change the plate rake by culture.
- **Bloom** — Pods and swept petals make the cargo role legible. The circular bridge still echoes Halo. Grow it into the leading leaf and vary the branching, membrane openings and tip lights with the key.
- **Prism** — The violet facets, pale tips and cyan seams make a clear material identity. Carry a key-dependent fracture plane across the bridge and outer blades to separate related fleets.
- **Foundry** — Open trusses and squared forward blocks distinguish this from a conventional hauler. The three bright aft circles dominate. Set the center drive deeper and vary the bridge gantry by culture.
- **Kestra** — The offset hull and swapped side masses survive at distance. The gold pods and thin survey ring are good role cues. Carry the asymmetry into the stern exhausts, which currently line up as a pair.

### Borg

- **Cube** — The dark lattice and pin lights give scale without changing the outline. Group some illumination along deep trenches. Profile construction and distant detail before adding more surface meshes.

### Reference

- **Enterprise-A** — The player hull has a cleaner saucer, a taller vertical profile and more legible markings than the generated refit. Use it to tune the refit’s neck height, upper deck edges and nacelle finish. Keep the other outfits distinct.

## Scope and method

I reviewed the Mac Unreal 5.8 game view at source revision `21a7bf86c2f37ca45c0e4b311152e22e4d4d7521`. The temporary stage selected classes directly and disabled ship tick and collision for the captures. The sample covers the 26 explicit starship classes including the unkeyed Visitor, six additional keyed Visitor families and the separate Borg cube. Auto resolves to existing classes. The Enterprise-A is an additional player reference. Stations, probes, shuttles, debris, damage states and cloaking transitions are outside this ship review.

- Each design used seeds 66, 67, 68, 81, 82, 83, 120, 121 and 122. These are targeted comparisons across three residues modulo three. They do not predict how frequently a variant spawns. Each keyed family also ran the first three seeds with a second key. The two keys are examples. A wider key sweep could change the conclusions.
- 315 generated samples plus the reference. Every case has a forward three-quarter render. The first three seeds add aft oblique, overhead and side views. Seed 66 and the reference also have bow, underside, stern, distance and reduced-light views. The final set has 786 renders. The stage fits each mesh separately at a 32° field of view. The distance camera is five times as far away. The reduced-light pass uses 5% of both review light intensities. Exposure and ambient contributions remain in the image. Treat these as controlled lighting comparisons. Actual encounter lighting varies.
- Dimensions use the visible dynamic mesh components in actor coordinates, with nominal test lengths chosen per design. All keyed Visitors use 350 m to isolate shape. Live traffic varies in size. The player reference uses the main exterior mesh at LOD 0. The stage uses fixed names per Starfleet class. It does not validate registry uniqueness, gameplay frequency or saved fleet distribution.
- For each mesh, project solid triangles orthographically onto top, side and bow planes, center on the bounding box and scale the longitudinal axis to 200 pixels on a 640-pixel square. This counts openings and ignores paint, transparency, normals and real-world length. For each view divide intersecting pixels by the union. Average the three percentages equally. Tiny details can disappear or shift by a pixel.
- Within a design, use the median of 36 distinct pairs. The same-residue column uses nine pairs with the same seed remainder modulo three. Some builders use that remainder to select a kit. Others vary continuous parameters instead. Across two designs use the median of 81 pairs. The three view medians need not average to the median overall score. The alternate keys and Enterprise-A stay out of these rankings.
- Triangle counts include visible extracted mesh components, including luminous geometry. They exclude particle costs, material passes, separate actors and engine culling. The six-direction winding check samples the nearest surface from both ends of each axis at 452 pixels across the largest dimension. A tiny reversed coverage value can come from an open edge or rasterization. This cannot rule out hidden faces, shading normal errors or near-coplanar shimmer.

### Code paths to revisit

All paths are relative to `unreal/Source/Slonk`.

| Area | Entry points | Why |
|---|---|---|
| Selection | `VesselDesign.cpp`, `SpaceTraffic.cpp`, `ImperialStations.cpp` | Auto and traffic select subsets. Imperial yards only show some classes. Check encounter placement independently. |
| Refit assemblies | `SpaceVessel.cpp` • Hangar, BuildMiranda, BuildExcelsior | Check mirrored fittings and how outfit controls pylons and the impulse deck. |
| Encounters | `EncounterHulls.cpp`, `SpaceCulture.cpp` • Identity, Ship, NewFamily | Keep the legacy Visitor separate from the six keyed builders. Preserve continuity with their stations. |
| Warships | `KlingonHulls.cpp`, `RomulanHulls.cpp` | Span, rise and small detail counts vary within a largely fixed class structure. |
| Other fleets | `AndorianHulls.cpp`, `OrionHulls.cpp`, `TellariteHulls.cpp`, `VulcanHulls.cpp` | Inspect the kit choice and random variation separately. The independent Vulcan launch shares geometry with the attachment. |
| Cube | `BorgCube.cpp` • BuildMeshes | Evaluate surface organization and cost separately from the bounding silhouette. |

### Validation limits

The temporary capture files were restored byte for byte before the normal Mac editor rebuild. The rebuild succeeded and all 98 selected Unreal automation tests passed, covering vessels, fleet, frontier, missions, UI, systems, autopilot, exploration and sky. The Unreal capture logs contained startup errors from experimental Python tools looking for AgentSkill and PythonTestRunner. The two game sessions finished and all 786 selected images and 316 masks decoded successfully. The offline viewer passed 26 comparison presets plus filtering, swapping, zoom and overlay checks in Chrome. This review did not run Windows, a packaged build, multiplayer, a performance benchmark or a moving-camera flicker test.
