# R134 · Hull wounds and ship-relative decks

R133 used the decal axes for both the damage and the exposed decks. That turned the compartments with the impact. In this revision the incoming ray still shapes the tear and soot, while the ship defines the floor planes.

![Matched views of R133 and R134](media/r134_comparison.jpg)

## Where the deck edges land

The mesh builder measures the ship-space height of the fitted skin and uses a shared 3.05 m deck pitch. This is an estimate for the exterior effect. It does not read compartment layouts. Broken frames are clipped to the tear along those planes. The material uses the same coordinates for deck edges, partitions and lighting. At steep dorsal or ventral impacts the cutaway looks onto a ship-aligned floor grid. The model retains the original exterior collision.

![Pitch check](media/r134_alignment.jpg)

## Torn surfaces and repair work

The new lip follows a finer, continuous profile. Raised pieces of laminate roll over and taper, with dark backing and exposed cut edges. Internal beams break at different lengths. Bent brackets, hanging service lines, diagonal braces and intermittent lighting interrupt the intact structure. The deeper compartments still use view-dependent shading.

![Matched paired hits](media/r134_closeups.jpg)

Each temporary plate has its own wear pattern, including rubbed edges, oxide tint, soot and fine scratches. The wear is generated from the hit and sheet position. It stays fixed through reloads and repair stages. The field cap and station service rules are unchanged.

![Stages of repair](media/r134_repairs.jpg)

## Verification

The Unreal Engine 5.8 Mac review uses Metal SM5, 1152 × 648 game frames, a fixed 20 Hz simulation, two inspection lights and the R133 impact locations. Motion blur, dynamic GI and reflections are disabled. The three phaser bursts and three photon strikes use separate undamaged starting hulls. The camera passes each opening after an in-memory save and reload. An additional photon opening is filmed from a fixed direction as the ship pitches. The smaller pieces moving across the start of that shot are ejected debris.

The accelerated repair sequence pauses during the first stage for the close-up. It reaches 95% before station resupply clears the temporary plates and restores the hull to 100%. The game retains its normal timing. The inspection rig lives outside the repository.

The new Slonk.Combat.DeckAlignment test checks the calculated deck coordinates against the rotated ship and the material UVs on a curved test surface, using five impact inclinations and four roll angles. It includes dorsal and ventral cases.

The regular editor build succeeded after the camera rig was removed. All 75 selected Unreal tests passed, including DeckAlignment and RepairPersistence. Nine reported temporary-world teardown warnings. All eleven translation units passed the stricter Mac compile check. The game log showed the existing Python toolset startup errors and no material compilation errors. The editor build retained the existing CountBits deprecation warning.

Windows, SM6, packaged builds and large fleet performance were outside this run. The plate weathering and spacing are visual choices. A close grazing view can still reveal the limits of the shallow cutaway.
