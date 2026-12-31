# Vessel generation

The generator builds ships and stations at runtime. For a starting point, see [fleet design](#what-a-design-controls), [Spacedock entrances](#spacedock-entrances), [native civilizations](#local-species-and-first-contact) and [regression checks](#reproduce-the-checks). The images are staged Unreal captures from development builds.

![Starfleet vessels inside Spacedock](media/vessel_spacedock.png)

## Starfleet exterior lights

The refit overlay and generated engineering hulls use a 3.05 m vertical pitch, matching the visual floor spacing in [damaged compartments](hull-damage.md). Projected windows follow the hull in ship coordinates. A rounded frame, header, sill and occasional centre bar suggest depth without adding geometry to every cabin. The fine lines fade at distance. The local power mask still acts on the resulting light.

The Miranda, Constitution refit and Excelsior have modeled windows on the saucer. They use that row alone. The player's refit overlay leaves space for the ship name beside the two lateral docking hatches.

![Enterprise pylon and lamp housing comparison, including both blink phases](media/r137_enterprise.jpg)

[Earlier close view of the engineering hull and saucer rim](media/r136_cabins.jpg)

Navigation lamps use a second instanced mesh for the fixed bases. Only the lenses grow with viewing distance. The player ship probes its own surface at fit-out. Generated hulls use a temporary nearest-triangle index because their collision can still be cooking. The closest point must be within the fitting distance. If no nearby face qualifies, the original marker stays in place without a base. Starfleet blink periods and phases are preserved. The base now extends about 10% beyond the lens radius. Its previous 62% overhang produced a dark ring on light hulls.

![Generated hulls and a local loss of cabin light during repair](media/r136_running.jpg)

To refresh the window shader after editing `tools/ship_materials/windows.hlsl`, run `tools/ship_materials/window_refresh.py` with the Unreal Python commandlet. This replaces the window expression in the base hull, plated hull and refit overlay in place, preserving the other material connections. The full hull generator reads the same file.

These are staged Mac Unreal captures. The comparison uses fixed lighting, with a tracking camera for the lamp close-ups. Generated Starfleet pylons and fittings use unglazed material slots. Switching off emission alone still leaves the pane in the base color. The Enterprise overlay also excludes the aft shoulder above the cabins and restricts the saucer projection to the rim.

## Alien exterior lights

The six ship families use modeled ports. Edit the window placement in each hull builder alongside the hull sections, keeping the openings clear of wing supports. The warm mesh also contains equipment lights on some classes, so turning down the whole mesh can unintentionally dim propulsion.

![Alien deck windows in Unreal](media/r137_windows.jpg)

| Family | Deck treatment | Running lights |
| --- | --- | --- |
| Klingon | Framed command pod ports and solid bands along the boom | Red-orange |
| Romulan | Narrow and wide panes on curved courses | Green, with the warbird lamp above the aft grille |
| Orion | Paired lookout panes and divided front glazing | Gold |
| Andorian | Staggered blue-white rows under the bridge brow | Ice blue |
| Vulcan | Groups of amber panes separated by solid sections | Warm white |
| Tellarite | Paired groups of circular ports on the cruiser | Orange |

The two navigation lights on each sampled ship share a phase derived from the vessel seed. This leaves the geometry random stream untouched. The same surface fitting and lens scaling apply to all six families. Housings disappear when the cloak suppresses the lamps. Shuttlecraft, stations and custom encounter designs keep their own layouts.

Run `Slonk.Vessel.AlienRunningLights` to check both mounts, visibility under cloak and recovery on reveal. For visual checks use K’t’inga, D’deridex, Orion raider, Andorian cruiser, Vulcan cruiser and Tellarite cruiser with seeds 68 through 73 respectively.

### Recessed glazing and cabin occupancy

![Modeled glazing on six ships in Unreal](media/r138_glass.jpg)

Rectangular windows use four sloped edges and an inset pane. This replaces each twelve-triangle light box with ten triangles. The frame sits on the existing hull surface. Round ports keep their original cylinders and shade the recess on the cap. An occupied cabin can show a header light, a partly lowered blind or a divider. An empty cabin retains a cool reflection. These are exterior effects with no room behind the glass.

Use `SlonkGlass::PaneAt` for normalized ship coordinates, `Pane` for centimeters or `Port` for a round fitting. Each emits a stable UV0 tile for `M_CabinGlass`. Ordinary UVs in the unit square keep the original emitter color and intensity. Keep engines, docking lights and instruments on that path. The warm mesh still receives cloak fading and local damage masks.

The ship seed and civilization key select a repeatable layout. Time drives independent fades on the GPU, with each window reconsidered every 90–126 seconds. Stations tend to have more occupied cabins. This is a visual approximation independent of the crew roster. Starfleet’s projected engineering windows use their existing period with staggered transitions. The modeled Starfleet saucer windows retain their original treatment.

To regenerate the assets, run [cabin_glass.py](../tools/ship_materials/cabin_glass.py) through Unreal’s Python commandlet. It rebuilds the glass shader, reconnects the local power mask and refreshes the three projected window materials. Run `Slonk.Vessel.CabinGlass` for frame depth and UV assignments, then `Slonk.Vessel.AlienRunningLights` to check the material on completed ships.

### Signals shared by ships and orbitals

![Local ships beside their orbital counterparts](media/r138_signals.jpg)

Civilizations use the same palette and timing on ships and stations. At build time the generator selects outer hull vertices in four directions for a ship, or one direction per orbital arm. It skips points within 2.5% of nominal size of another lamp and fits the remaining markers to the completed mesh. This leaves the random stream used for the design untouched.

| Family | Physical detail | Signal period |
| --- | --- | --- |
| Halo | Paired marks on ring bearings | 3.6 s blink |
| Bastion | Paired rib caps and tower bars | 2.4 s double flash |
| Bloom | Tapered veins along petal ridges | 4.2 s sequence |
| Prism | Short cyan segments on alternating crystal edges | 3.1 s double flash |
| Foundry | Module roof and service door strips | 4.8 s blink |
| Kestra | Offset collars on vanes and fan roots | 2.8 s sequence |

Use `Slonk.Vessel.SpaceCulture` to exercise all six families over multiple seeds, including spacing, timing, bounds and docking clearance. The comparison uses civilization keys 42, 43, 44, −45, −46 and −47 with vessel seed 68.

## What a design controls

The fleet and the renderer share the class resolution in `VesselDesign.cpp`. The registry uses the full USS name as its legacy lookup key. A deterministic choice supplies a hull for an unassigned name, including numeric successors. The stock assignments for named Mirandas, Excelsiors and the listed refit cruisers remain explicit. Saved class takes priority for a surviving ship. The first binding of an old fleet entry supplies its missing hull seed and length. The crew seed stays separate. A lost record is retired by the existing fleet system.

Ship class and station style are available before deferred mesh creation. Auto resolution consumes the same initial random draw when building as it does when queried. Hull construction should not advance the shared traffic stream. The two reserved draws in the patrol spawner keep subsequent traffic placements stable.

A saved design currently holds class, seed, length and a version marker. The save lookup still depends on names. A true persistent ID, rename migration, separate owner and builder IDs, a civilization-wide style record and compatibility dispatch for future recipe versions remain to be implemented. A reused name can currently produce the same physical design. Changing seeds for a lost ship must never transfer its personnel or its loss history.

## Encounter geometry

The civilian builder attaches 3–6 paired cargo modules to a backbone with a raised command section, drive cradles and loading clamps. The legacy visitor builder samples a radial arrangement of 3–6 arches around a spindle. Both have explicit lamps and three material slots on the hull. Each glow mesh uses one slot. The two encounter classes are excluded from fleet registration and loss accounting. Scanner readouts use the encounter type and withhold the roster discovery on an unidentified contact.

The cargo is fixed geometry and does not represent inventory. Visitors with a nonzero civilization key use the six families described below.

## Borg cube

The cube keeps its three-kilometer collision box. The geometry inside the outer shell is decorative. Gaps in the armor reveal service galleries, but they do not admit ships or let shots bypass the collision surface.

![The six machinery chambers on one R141 cube](media/r141_chambers.jpg)

[BorgCube.cpp](../unreal/Source/Slonk/BorgCube.cpp) builds each face in a local coordinate frame with 1,000 units per side. Each face reserves an offset machinery well before splitting the surrounding armor into unequal regions. The floor sits 93 units below the collision surface. Each cube uses six different assemblies, shuffled by seed. A stepped crown, accumulator bank, segmented coil, radiator, split vane assembly and transfer frame each occupy one well. Slatted bridges and feeder pipes surround them. A pair of offset service trenches changes width and direction at independent junctions on either side of each well. The surrounding panels have clipped corners and occasional angled covers.

The generator splits the longer side of each remaining region, reserving wider channels at the first few splits. Pipe bundles, braces and bridges span these channels. Smaller regions contain raised plates, shuttered vents, valve housings or pressure drums. A separate pass wraps the twelve edges. The same seed reproduces the division pattern and equipment.

The green and warm emitters have separate meshes. The [surface shader](../tools/ship_materials/borg.hlsl) adds smaller details in hull space, projects them along the dominant normal of each triangle and fades out fine lines at a distance. Each hull material instance receives six power feed positions as fractions of a side. Green spill falls off with distance from the local feed and fades out near the surface. Smaller pools break up the light along the service runs. This approximates reflected light without spawning a light for each opening. Run [borg.py](../tools/ship_materials/borg.py) through the Unreal Python commandlet to regenerate `M_BorgStructure` with the local power mask.

### Scanning and targeting

After mesh installation, `ABorgCube::GetChambers()` exposes six records in −X, +X, −Y, +Y, −Z, +Z order. The array index identifies the face even when the equipment changes. `CenterCm` and `FeedCm` are hull-local positions. Transform them through the actor for world coordinates. The view is empty before installation and a rebuild invalidates prior views.

A completed [sector scan](ship-sectors.md) shows the six feed locations and their condition in Tactical. The weapon lock follows the selected feed at the surface of the collision box. Penetration reduces local integrity. The other feeds continue to supply the ship while damaged systems regenerate.

### Loading and testing the cube

On spawn a background task builds the triangles and normals directly in three private dynamic meshes using only the size and seed. The load queue can process other ready work while it waits. The game thread checks the owner and layout, moves the finished meshes onto the actor and sets up materials, collision and shields. A changed seed or size triggers a replacement build. Removing the actor discards its result. Explicit `Rebuild()` calls remain synchronous and take precedence over a pending spawn. Worlds without a load queue or multithreading use the synchronous path.

In an R140 UE 5.8 Mac development run, the first seed 68 build spent 37.7 ms generating geometry on a worker and 7.4 ms in the game-thread rebuild, including material setup. The R139 game-thread rebuild took 258 ms on the same machine. These single samples measure CPU work and exclude queue latency and rendering. The three R140 layouts tested ranged from 261,964 to 268,492 triangles including emitters. R141 measured 282,128, 282,688 and 270,616 triangles for seeds 68, 12345 and 978 respectively. The cube disables complex mesh cooking and uses its simple collision box for both simple and complex traces.

Run `Slonk.Vessel.LoadQueue` to check that a pending cube allows ready work through while keeping the loading screen active. Run `Slonk.Vessel.BorgStructure` for repeatability, six distinct chambers, face registration, seed variation, closed surfaces, normal orientation, geometry cost and material coverage. It traces rays outward from the recessed power strips and inward through the six machinery wells. For visual checks compare seeds 68, 12345 and 978 from a corner, then move in along a channel to check surface projection and parallax. Compare the [R140 wells](media/r140_wells.jpg) and [R139 seed layouts](media/r139_borg.jpg) for earlier versions.

## Geometry contracts

- Local units are centimeters with the bow along +X and dorsal along +Z for conventional vessels.
- Pole-to-pole profiles use the welded path generator. Annular profiles continue to use a closed polygon.
- Measure hull and glow vertices before moving the geometry into game components. Keep the previous nominal sphere as a floor, expand it for protruding spires and corners, and derive shield extent from the resulting radius. This radius is conservative. It is not a docking corridor or a replacement for collision.
- The Borg geometry check budgets 400,000 triangles across structural and emissive meshes for each tested layout. The collision box stays independent of that budget.
- Frame timing and packaged rendering require measurements separate from the geometry tests.

## Spacedock entrances

The three entrances face 60, 180 and 300 degrees in station space. In each port frame X points out, Y follows the paired sliding doors and Z points up the shaft. Multiply coordinates by the diameter and apply the station transform. At a 5.5 km base, the clear lane tested across the sloped mouth is 319 m wide by 165 m high. The approach centreline runs from (0.84, 0, 0.45) to (0.31, 0, 0.45). Follow the paired floor and ceiling lights and stop before the service gantries.

Approach slowly. The doors take six simulation seconds to open. Station rotation pauses during approach and while any door is moving or open. Each doorway senses ships independently, including unpiloted shuttles. Its wider threshold keeps the panels open for an off-centre ship, with an eight-second hold after departure and an eight-second closing cycle. A ship returning mid-cycle reverses the panels. The sensors test actor origins and assume normal docking speeds. They do not predict warp-speed crossings or force a pilot to yield. Proximity resupply is unchanged.

## R47 station families

The [Federation station gallery](https://www.ex-astris-scientia.org/scans/fedstations1.htm) provides side, plan and studio-model views. The [Orbital Office model history](https://www.ex-astris-scientia.org/articles/orbital-office.htm) documents how a single lab design served several roles. The generator borrows those proportions and makes original parts. It does not load reference images or external models at runtime.

| Family | Shape retained across seeds | Variable structures |
| --- | --- | --- |
| Spacedock | shallow crown, three sloping entrances, stepped shaft and lower globe | mast arrays, berth occupancy and gallery details |
| K-7 | three equally spaced terminal skirts and tiered concourse | transfer decks, lifts, terminal span and roof ribs |
| Regula | observatory and instrument drum on an open frame | suspended cylinders or outrigger labs, gallery count |
| Orbital wheel | circular rim and vertical hub | braces, service towers and secondary ring |
| Research campus | paired command cores with saucers and bridges | two to four levels, hull spread and instrument arrays |
| Relay | triangular truss and end reflectors | bay spacing, antenna clusters and cross bracing |

StationKit works in fractions of nominal diameter. The layout draws from a separate stream initialized with the existing station seed. Changing part counts leaves the orbit and patrol random draws alone. The two new styles are appended to the enum. Auto keeps the original Spacedock and K-7 ranges and assigns part of the remaining range to the new families. Regenerated systems can therefore have different station geometry. Navigation names stay stable.

A station at a world called Jupiter is a research campus; none of the home system's worlds has that name now. Epsilon IX uses the relay and Starbase 375 uses the laboratory family. Planet-named stations elsewhere draw from all six styles. Only Spacedock has working internal gates. Its service vessels give way to a ship in the lane, and within its harbour (inside, and out to 1.25 diameters from each entrance) the drive is held to 250 m/s, and the game clock to x1 while the ship moves. The hull casts the sun's shadow, so the bays are lit by their own lamps (`LightBays`) and by what sun comes in at an open door. Docking collars on the other families are architectural details.

## R48 dock modules and interior

The [Spacedock interior miniature](https://www.ex-astris-scientia.org/scans/shipcollection/spacedock-model1.jpg) informed the vaulted roof, suspended frames and central galleries. The [film exterior](https://www.ex-astris-scientia.org/observations/11001001/02a-startrekiii.jpg) informed the stepped crown and stacked light bands. These are procedural interpretations scaled for gameplay.

Dry docks are open to space at both ends. Keep to the longitudinal axis through each frame. Small hangars have a solid back wall.

DockModules uses station-local coordinates. An FModule supplies three mesh targets, diameter, origin, yaw and scale. Cradle repeats 0.018-unit sections along X. Hangar extends from its back wall toward +X. The frames, galleries, lit fixtures and recessed bays are part of the station meshes. No additional actors tick per berth. Current docking is manual. There is no collision-triggered repair, automatic mooring or new resupply rule.

The Berths test traces across different headings, frame counts and scales and checks the back walls. Clearance checks the gate mechanics, the lane and the open space above and below each berth approach.

## R49 Spacedock

The [side elevation](https://www.ex-astris-scientia.org/scans/shipcollection/spacedock-side.jpg) guided the proportions of the crown, shoulder, shaft and globe. StationKit builds the lower body. SlonkDock builds the hollow crown with radial plating, overhead lighting and stacked galleries around a solid core. The repair frames moved inside. Keep the three working doors for gameplay. The raised entrance invalidates the old R48 approach height.

R49 initially used three fixed Mirandas. R52 replaces them and relocates the cradles for manoeuvring clearance. Six nonblocking workbees follow local elliptical routes beside the lanes. BeePose controls position and heading independently of station rotation. These are visual service craft with no traffic assignments.

For an in-game clearance check, trace from X 0.64 to 0.18 at Z 0.435, 0.45 and 0.465 across the lane at Y ±0.029 and just off centre. All nine rays should strike a closed gate and clear an open one. Repeat on neighbouring ports to check independent operation.

## R50 Spacedock exterior

The [angled model view](https://www.ex-astris-scientia.org/scans/shipcollection/spacedock-angled.jpg) guided the curved banks of glazing and the break between the two courses of crown plating. Panels follow the local slope. Seeded plate lengths and missing strips vary the finish without consuming the station random stream. The three doorways retain the R49 lane, pocket and sensor dimensions. The door trim travels with each leaf.

Spacedock reserves hull slot 3 for cooler, rougher plating and cool mesh slot 1 for blue glazing. Keep the interior lights on their original materials. The blue strips are emissive meshes with no added point lights. The StationFamilies test checks these slots on two seeds and enforces the original limits on other station types. Its 40,000 triangle ceiling applies to the StationKit hull alone. Measure the complete assembled station separately, including the crown, traffic and lights.

## R51 Enterprise approach

The entrance numbers 01, 02 and 03 follow the station-local bearings 60°, 180° and 300°. The dark stencil segments sit on clear areas of the upper plating. The stepped surround, clamp plates and underside service covers stay fixed while the doors travel. No new textures or material slots are required.

For a visual regression run, use a 5.5 km Spacedock with seed 42 and no rotation. Approach 02 along the centreline at Z 0.45. The Enterprise-A player hull measures 305 × 142 × 72 m. Allow the proximity sensor to open the leaves. Trace the normal aperture grid plus nine longitudinal segments from 0.028 diameters aft of the ship centre to 0.028 forward, at lateral offsets of 0 and ±0.014 and vertical offsets of 0 and ±0.009. The latter grid samples a 308 × 154 × 99 m envelope at this diameter. These traces supplement physical flight testing and can miss obstructions between rays.

The preview used a temporary camera and a terrestrial planet of radius 6,371 km at a centre distance of 1.61 radii. The camera rig, lighting and ship path are excluded from normal play.

## R52 Traffic and pilot guidance

Each Spacedock entrance has one shared channel and two cradles. A is at (0.205, +0.084, 0.45), B is at (0.205, −0.084, 0.45). Approach bow first. A ship must fit the size limits of 7.5%, 4.4% and 3.2% of station diameter in length, beam and height. These limits cover the standard Enterprise-A at the smallest generated Spacedock.

1. Keep outside X 0.84 if the helm says **STAND CLEAR**. A vessel that presses into a busy approach stops service traffic. Back out of the channel so it can finish.
2. A free entrance assigns an eligible player ship the unoccupied cradle. Wait at the amber marker for the doors. The cyan chevron travels down the lane and turns toward the assigned berth. The helm gives distance and direction in ship axes.
3. Stop at X 0.302, translate across to the assigned Y and advance into the frame. **ALONGSIDE** means the ship centre is within 0.005 diameters of the berth centre. The pilot still controls speed and orientation.
4. Back out to the apron, translate to centre and exit. Crossing X 0.90 releases the claim. Leaving the approach volume or destroying the pawn also releases it. The Blueprint query DockingGuidance returns a positive bay and target on assignment, zero outside and a negative bay to indicate no clearance.

Each station operates one Miranda, one Constitution refit and either a cargo vessel or a large explorer. The seed rotates their ports and starting sides. They use the existing procedural builders as moving station components with query collision. The controller retracts the access tunnel, backs the ship out, translates it across the apron and turns it to face the gate. Outside the station it follows a return loop, requests the opposite berth and waits for clearance. The tunnel extends only after arrival. The service schedule and pilot claims reset when the station rebuilds. These local ships have no persistent fleet identity, combat AI or sector navigation orders.

For seed 42 at 5.5 km, watch the Miranda depart 02 A and return to 02 B. The cargo vessel returns to 01 A. Approach 03 with the Enterprise-A to claim 03 A opposite the Constitution refit. Run at 10 fps or above when using a fixed time step because the game clock caps each frame at 0.1 simulation seconds at normal speed.

## R53 Film-era Starfleet hulls

The fleet actor and local service traffic both call BuildFamily. The [Miranda drawings](https://www.ex-astris-scientia.org/scans/shipcollection/miranda-views.jpg) informed the short twin-hangar stern, swept weapons bridge and low engines. The [Excelsior drawings](https://www.ex-astris-scientia.org/scans/shipcollection/excelsior-views.jpg) informed the round primary hull, stepped impulse deck, flared stern and long nacelle placement. The player Enterprise-A provides the proportions for the procedural Constitution refit. The player mesh itself is unchanged.

Each builder records its saucer centre, rim, engines and pylons before adding details. Hull slots 1 and 2 carry dark fittings and contrasting panels. Cold and warm emission stay on separate meshes. R53 derived the NCC digits from the hull seed. R54 replaces those paint codes for named ships in the game.

A Spacedock of at least 6.25 km has room for a nominal 467 m Excelsior on the freighter route. The size threshold keeps length under 7.5% of diameter. Smaller stations keep the freighter. The 243 m Miranda and 305 m refit remain at both sizes. Fleet patrols retain their existing length variation. RefitGeometry samples six seeds per class and checks material IDs, face area, extent, nacelle symmetry and fit at the smallest eligible station size.

For the traffic run use seed 42 at 6.3 km. Follow the Excelsior into bay 01, the Miranda out through 02 and park the Enterprise-A opposite the refit in 03. The comparison lineup uses a temporary pause and camera rig to show all four hulls in one gallery at their original sizes.

## R54 Hulls and commissions

The saved hull seed selects one of three equipment layouts per family. Miranda has a weapons bridge, a wide survey array or a clear stern. Both larger families offer a standard saucer, paired survey instruments or broad ribbed equipment banks. The larger ships share these two optional assemblies. The deck profiles now have flat terraces and a shallow bridge cap. Nacelles use tapered octagonal sections. A 24-degree normal split keeps the shoulders and panel edges sharp. The player Enterprise-A stays on its authored mesh.

The bow carries two curved rows of relief lettering. Each stroke follows the local slope of the saucer. The station attaches running lights and two nameplate spots to each visiting Starfleet hull. Each spot targets 4 lux for station traffic and 18 lux for fleet patrols. The choice follows the ship builder and does not switch at the door. Rebuilding traffic destroys the visitor lights and their spot components first.

Fleet saves now store a commission number per ship and a map of pending and station-local numbers. The first build can reserve a number before the fleet scan creates a crew. Fleet registration consumes that reservation. The allocator excludes 1701, checks active, lost and reserved numbers, and fills in missing numbers from old saves. A successor with a reused name gets a fresh number. Mission list and detail views display the same NCC field. These numbers are generated for this save and can differ from screen registries.

Local traffic has no crew record. Its reservation key combines station name, seed and traffic slot. Its name is selected deterministically from a small pool by station seed and class. Names can recur at other docks. Keep the pool order stable for save compatibility. Unnamed previews without a fleet subsystem still use a seed-based number.

Run Slonk.Fleet.RegistryPersistence for the in-memory Unreal save round trip and 240-name allocation check. Slonk.Vessel.RefitGeometry includes seeds 12, 13 and 14 for the three layouts within every family.

## R55 Engineering hulls and engine mounts

The refit and Excelsior share a longitudinal profile builder. Each station gives the radius and axial distance from the stern as fractions of ship length. The shell, service rings, keel plating and window rows use those same stations. The refit has a round section and a shorter fantail. Excelsior stretches the beam by 1.19 and retains its flared stern. Each bow profile ends behind a separate recessed dish. Keep the hull cap behind the glowing bowl when changing the forward lip.

The pylon outline uses the plane spanned by the ship axis and the root-to-pod direction. The two end chords, root fairing and tip saddle set the sweep independently. The light origin follows the centre of the root chord. Miranda uses short drop supports, twin hangars and ventral reinforcement in place of a separate engineering hull. All three families have tapered nacelle collars and divided impulse outlets.

RefitGeometry checks the first mesh intersected at both nacelle tails, both impulse assemblies and the main deflector where present. For visual inspection, use the R53 gallery setup. From below the saucer, cross the bow to see the depth of the dish. Follow with a stern pass from above the nacelle axis to below it. Compare the generated 305 m refit with the player model at the same focal length and distance. The player mesh and its materials are unchanged.

## R56 Hangar geometry and drive materials

The hangars are closed exterior models. Each leaf follows a curved sill in plan, slopes forward to the lintel and gets shorter near the jambs. The Miranda has twin openings. The refit uses a narrower raised stern, a lower engineering axis and slimmer pods. The Excelsior retains the widest engineering section and a single broad hangar. These changes apply to generated ships only.

The cold glow mesh now uses slot 0 for lamps and exhaust, slot 1 for the inboard grille, and slot 2 for the deflector on ships with a secondary hull. The warm mesh still has one slot. The ship, its warp copies and station visitors use the same slot order. The UE 5.8 revolved path builder skips the primitive material ID, so FinishDriveSurface applies it explicitly to the appended triangles. RefitGeometry checks the first material hit by rays through both grilles and each deflector opening.

M_NacelleGrille uses a normalized UV square scaled to the side of the pod. The shader resolves five or seven rows at close range and blends toward their average intensity beyond the pixel limit. M_Deflector uses local centimetres and the engineering axis and beam to center a radial gradient on the moving bowl. Hull plating, dark trim and metallic panels use separate roughness and metal values.

Both generated assets live in Content/Slonk/Materials/Starfleet. To regenerate them after editing the shader source, run the Python commandlet from the repository root with UE_EDITOR set to UnrealEditor-Cmd.

```sh
"$UE_EDITOR" "$PWD/unreal/Slonk.uproject" -run=pythonscript -script="$PWD/tools/ship_materials/deflector.py" -nullrhi -unattended -nop4
```

## R57 Hull plating and Starfleet hull forms

The refit has a lofted fantail above the engineering hull and a tapered connection to each nacelle. The three families vary their nacelle spacing by equipment layout. Outboard red pennants use hull slot 3. Renderers that previously assumed three solid slots must also bind this fourth paint slot. The drive slots from R56 are unchanged.

The shared pattern source is [aztec.hlsl](../tools/ship_materials/aztec.hlsl). It changes base colour and roughness. The painted Enterprise-A and the masked stern retain their normal, emissive, texture and opacity inputs. Door leaves, thruster grilles, generated pennants and registry ink have zero pattern strength. Standard Enterprise-A skins use 74% strength. Custom skin parents are left in place.

### Reusing the material

In the Unreal Content Browser, create a material instance from `/Game/Slonk/Materials/Plating/M_Hull_Plated` or duplicate one of the two examples in that folder. The generated fleet uses stepped keys by default. `MI_SweptArmour` uses chevrons on a green finish and `MI_OverlappingScales` uses scallops on blue-green panels. These are design studies for future ships. Neither example is assigned to a faction.

| Control | Use |
| --- | --- |
| PlateOrigin, PlateRadius | Set the saucer centre and radius in mesh-local units. For a non-disc hull use the main hull's half-width as the reference size. |
| PlateForward, PlateSide, PlateUp | Supply an orthonormal ship frame expressed in mesh-local axes. Imported Enterprise-A slots use the inverse mesh rotation. |
| PlateStyle | 0 selects stepped keys, 1 swept chevrons, 2 overlapping scales. |
| PlateRadial | 1 wraps saucer faces in radial courses, 0 uses planar mapping throughout. Sides and engineering hulls use the dominant face plane. |
| PlateCourses, PlateSectors | Set rows per reference radius and wedges per turn. Sector counts round to a multiple of four to close the angular seam. Start with 10 and 48. |
| PlateShear, PlateSeed | Offset the motif across a row and vary panel tones deterministically. Geometry and registry identity are unaffected. |
| PlateStrength, PlateContrast, PlateGloss | Control total effect, diffuse variation and roughness variation. Use zero strength to compare with the source finish. |
| HullColor, PlateTint, PlatePearl | Choose the generated hull's paint, the secondary hue and how much that hue varies between panels. |

The shader uses mesh-local positions so the pattern travels with the hull through rotations and origin shifts. It fades narrow seams first, then suppresses the larger tile contrast as the screen footprint grows. Check a grazing view and a moving approach. Avoid judging the finish from one front-lit image.

### Regeneration and verification

The three plated parents and two example instances are checked in. The command below updates the custom expression on existing plated assets and writes the example values. On first creation the script duplicates the original graphs. Changes to the parent topology or the parameter list need a fresh output folder and a review of the resulting asset references. Run with the editor closed and `UE_EDITOR` pointing to UnrealEditor-Cmd.

```sh
"$UE_EDITOR" "$PWD/unreal/Slonk.uproject" -run=pythonscript -script="$PWD/tools/ship_materials/aztec.py" -nullrhi -unattended -nop4
```

Run `Slonk.Vessel.HullPlating` for asset loading, preset identity, masked-stern blend mode and per-instance controls. The null-RHI checks do not exercise shader compilation. Use the Metal game view for a visual check.

## R58 Hand-masked hull finish

[ILM modelmaker Kim Smith's account of the Star Trek VI restoration](https://www.ilm.com/ilm-celebrates-60-years-star-trek-part-two/) describes the small differences in the engraved lines, masking sections individually, and using pearlescent paint for the restoration. [Jason Ware's refit paint study](https://www.galaxyphoto.com/jw_ent_paint.htm) compares the original finish in different light. [The Starship Modeler masking study](https://www.starshipmodeler.com/tech/cz_mask.htm) suggests a small family of recurring templates. The latter two are modelers' interpretations of the refit. The exact colour layout of the VI miniature remains uncertain.

The Starfleet shader keeps the saucer's radial structure. The number of wedges decreases inboard. Small offsets move entire boundaries together, and four related shapes vary the central mask from panel to panel. Some cells get almost no primary pattern. Secondary patches are denser beneath the saucer. Roughness contrast is reduced around strong reflections. These are procedural approximations. No photographs or mask artwork are embedded. The other two styles use the R57 mapping.

Each ship uses its saved seed for the plating, a mirrored seed for access panels, and a separate stream per bank for lit and unlit windows. This leaves the engine and pylon random sequence independent of cabin placement. The three families use different bridge spine lengths, rim deck heights and cabin grouping.

Compare the same ship and camera against R57. Inspect the name under a moving highlight, the registration of each course near the aft seam and the transition to the smaller inboard sectors. Use the generated refit to judge the primary mask and the Enterprise-A to check interaction with the existing hull textures.

## R59 Klingon battlecruisers

For a deferred AProceduralStarship spawn, set ShipClass to D7 or Ktinga and set SizeCm and Seed before FinishSpawning. The comparison uses 22800 and 21400 cm respectively, following the [class table](https://www.ex-astris-scientia.org/schematics/klingon_ships.htm). These are working scales. The [model gallery](https://www.ex-astris-scientia.org/scans/d7ktinga1.htm) informed the underslung pod, flared neck sockets, canted wings and dropped drives.

Both classes share normalized stations in KlingonHulls.cpp. The seed controls span, rib count and the dorsal profile. The refit adds boom reinforcement, wing armor, a heavier neck, segmented engine grilles and a red drive. Every third refit seed uses brass trim. The shared plated material uses planar chevrons with reduced contrast on the D7. The ship has explicit ports instead of projected saucer windows.

Selection is explicit. Existing Auto patrols, unidentified encounters and Starfleet records keep their previous behavior. The guns and torpedo aperture are visual geometry. They do not define weapons or faction behavior.

## R60 Wings, engine housings and ceremonial flagship

The [Klingon cruiser gallery](https://www.ex-astris-scientia.org/scans/d7ktinga1.htm) informed the swept wing outline and engine proportions. Nine cross sections carry each wing from a thick root across a narrow outer panel to a flared drive saddle. The nacelles use flat side elevations with a stepped top, a chamfered keel and inset grilles on both faces. The forward emitters have rectangular housings.

To spawn the ceremonial cruiser, select **Ktinga Flagship** on a procedural starship, or set these fields before finishing a deferred spawn.

```cpp
Ship->ShipClass = EStarshipClass::KtingaFlagship;
Ship->SizeCm = 21400.f;
Ship->Seed = 24;
```

The selected class supplies a warm metallic finish, raised wing chevrons, a taller command deck with bronze bands and decorated drive rails for any seed. Seed 24 matches the review footage. Standard Ktinga ships still have their occasional brass trim. Flagship selection carries no automatic mission, crew or traffic assignment.

## R61 Command pods, engineering and weathering

The D7 keeps the simpler cap and a recessed emitter. Both refits have tapered radial plates, side armor, paired service galleries and a stepped sensor turret. The flagship adds thin bronze borders, split wing chevrons and a series of diamond inlays. For direct comparisons use D7 seed 17, Ktinga seed 14 and KtingaFlagship seed 24 at the R59 lengths.

The generic plated hull now supports PlateStyle 3. This mode uses the swept layout with three bands of local surface variation, increased roughness around deposits and more soot aft. The shader fades the finer bands with screen-space derivatives. PlateStrength controls overall wear. Recess and livery slots use zero strength. Starfleet and the material examples retain their existing styles. The R61 asset update is confined to M_Hull_Plated. The regular material generation command above rebuilds all parents.

## R62 External lighting, ventral hulls and impulse exhausts

The D7, refit and flagship use paired louvered impulse banks and a ventral sensor housing. Refits add side galleries, ribbed covers and service lines. A painted pennant and five short or long bars sit on each lower wing. These original markings use the low five bits of the ship seed as a decorative yard code. They can repeat and are independent of the ship's identity.

Each hull supplies four local spotlights through the existing running-light component. The bow pair aims down at the command deck, and the keel pair aims up along the underside of each wing. The two amber nacelle beacons remain separate. The exhausts are emissive geometry with no new propulsion behavior. Slonk.Vessel.KlingonCruisers checks fixture count, direction and reach across the three families.

## R63 Romulan families

Select the class on a procedural starship and set SizeCm and Seed before the deferred spawn finishes. The [Romulan ship table](https://www.ex-astris-scientia.org/schematics/romulan_ships.htm) gives the working lengths for the two established classes. The warbird uses Probert’s design length. Stormwing is an original film-era concept.

| ShipClass | SizeCm | Review seed | Design |
| --- | ---: | ---: | --- |
| RomulanBirdOfPrey | 13100 | 17 | Disc, dorsal fin, swept wings and red ventral livery |
| RomulanStormwing | 34000 | 14 | Low forward hull, split stern and paired green drives |
| Dderidex | 135300 | 24 | Tall prow and separated hulls with an open center |

The seed controls span, feather count and the height of the split shells. PlateStyle 2 provides overlapping scale patterns in local space. Explicit windows and luminous drive surfaces replace projected Starfleet windows. Slonk.Vessel.RomulanHulls checks the central clearance using triangle bounds, material coverage, symmetry, dimensions and repeatability. This is a mesh clearance test. The shield envelope still surrounds the whole ship. The staged formation uses disabled actor collision and does not test passage through the opening in gameplay. The classes are opt-in and do not change the Starfleet or unknown-contact populations.

## R64 D’deridex

For the review ship, use Dderidex, seed 24, SizeCm 135300. The extra nacelle detailing and three forehead rows draw on the [second TNG filming miniature](https://www.ex-astris-scientia.org/articles/warbird.htm). The overall hull and panel shapes are procedural interpretations.

The head is built from stacked elliptical sections. The window rows interpolate adjacent rings and use their local slope. The paired shells use angular stations to keep the curvature near the engine saddles smooth. The feather tips follow a shorter span than the skin, and each shaft follows the local slope of the wing. The nacelle channels use a separate swept profile. The inside of the arch has slimmer ribs. Slonk.Vessel.RomulanHulls checks the central clearance and verifies that all three forehead rows extend around both sides of the bow. The review is visual and does not establish navigable collision clearance.

## R65 Warbird stern and surface finish

The D’deridex uses an aft spindle with three window rows above the bay and three below, split drive grilles, a stepped dorsal housing and paired side supports. The shutter is a visual detail with no docking logic. The six lights use the existing range-limited running-light component. They illuminate the shutter, inner wings and brow from modeled fixtures. The other two Romulan classes retain their prior lighting.

PlateStyle 4 uses variable panel widths, staggered courses, fine arced seams and seeded color and roughness variation in local space. Deposits concentrate aft and toward the drives. The recessed and gold trim slots have zero plate strength. The checked-in M_Hull_Plated asset includes this mode. The Enterprise materials and other painting modes keep their previous settings.

Use the R63 comparison sizes and seeds. Slonk.Vessel.RomulanHulls checks the aft window distribution, fixture count and range, clear opening, repeatability and material coverage.

## R66 Romulan role variants

These are original designs with working lengths chosen for scale comparisons. Set ShipClass, SizeCm and Seed before FinishSpawning on an AProceduralStarship. The three new enum entries follow Dderidex to preserve existing class values. Selection is explicit. Auto, patrol recipes and unidentified encounters keep their previous distributions.

| ShipClass | SizeCm | Seed | Recognition features |
| --- | ---: | ---: | --- |
| RomulanScout | 9600 | 17 | Single gull wing, trailing centerline boom, ventral sensor pod and pale jade plating |
| RomulanEscort | 24600 | 14 | Swept upper and shorter lower wings, paired forward weapon housings and dark green plating |
| RomulanHeavyWarbird | 158000 | 24 | Wider arch, twin dorsal fins and armored rails, elongated drives and olive plating |

Both small hulls vary span and feather layout by seed. The scout also varies wing camber and sweep. They share the R65 plate shader with 10 courses on the scout and 16 on the escort. The heavy reuses the large warbird command decks, stern and six exterior fixtures with a wider shell and a deeper outer chord. Compare with Dderidex at 135300 cm using the same seed. Role attachments are visual. They do not add sensor, combat or cloaking behavior.

Slonk.Vessel.RomulanHulls exercises all six classes with repeated and different seeds. The large hull clearance check covers both warbirds. The staged Unreal comparisons use disabled collision and the 305 m Enterprise-A for scale.

## R67 Romulan visual cloak

On a built Romulan procedural starship call SetCloaked(true) to engage and SetCloaked(false) to reveal. Both are available in Blueprint. GetCloakPhase returns 0 when visible and 1 when fully hidden. CloakSeconds sets the full travel time in presentation seconds and defaults to 3. Reversing preserves progress. The command returns false for an unbuilt, dying, non-Romulan or warping ship, or if the transition assets cannot load. Warp entry, destruction and rebuilding clear the effect.

The cut follows the ship's local coordinates. A masked copy of the plated hull retains per-slot overrides while a second, collision-free hull samples scene color with a moving offset. That surface is allocated on first use and retained for subsequent cycles. Emissive meshes, formation lamps and floodlights fade before the cut reaches the bow. At full concealment the main visual components are hidden. Returning to zero restores the original opaque materials. Horizon and away-run visibility still apply.

This pass leaves gameplay contacts, collision, shields, weapons and AI decisions unchanged. No automatic cloaking is enabled. Use the stock plated hull. To build the two material assets from scratch run tools/ship_materials/cloak.py via Unreal Python after aztec.py. Rerunning cloak.py updates the custom expressions in existing assets. Slonk.Vessel.RomulanCloak checks blend modes, control parameters and lamp falloff.

## R68 Cloak timing and refraction

The three-second default includes the residual shimmer. Most of the solid hull disappears in the first two seconds. The remaining field bends the background and fades to zero by phase 1. The masked hull uses Unreal's dithered opacity mask for a softer edge with temporal antialiasing. The field samples scene color, so the distortion depends on the background being visible in that pass.

On reveal, the field brightens before the hull reforms. A narrow crest follows the returning hull. Drives, windows, running lights and floodlights briefly brighten as the bow returns, then settle at their original intensities. RevealWeight blends over about 0.14 seconds when the command changes. Reversals preserve the current phase. Rerun tools/ship_materials/cloak.py to update R67 material graphs in place. Both materials need the RevealWeight scalar.

## R69 Romulan sensors and defensive cloaking

These are working game balance values. SlonkCloak::Observe evaluates the contact from the observing ship's location. The targetable tag stays on the physical hull.

| Cloak progress | At most 5 km from the ship center | Beyond 5 km |
| --- | --- | --- |
| Below 18% | Identified track | Identified track |
| 18% to below 65% | Anonymous bearing | Anonymous bearing |
| 65% and higher | Anonymous bearing | No return |

The tactical panel and flight HUD report distortions by sector. A trace gives no exact range, hull integrity, navigation fix or weapons lock. Science scans and tractor holds break when a track degrades. Phaser banks stop firing on lock loss. Released torpedoes fly on without reacquiring. A new untargeted shot can still hit physical geometry. An equipped procedural ship cannot fire or acquire targets from cloak activation until its phase returns to zero.

A Romulan patrol with bAutoEvade enabled responds to a sustained local player weapons lock within the player's search range after 0.75 seconds. It holds full cloak for six seconds and starts a 20-second cooldown on reveal. Timings use presentation seconds. A tractored ship cannot initiate automatic evasion. A manual cloak command takes priority. AI patrol warp waits for the reveal to finish. No traffic distributions or weapon loadouts change.

To reproduce, spawn a Romulan class using the R66 settings, set CruiseSpeed to zero and disable patrol warp for a stationary test. Start 10 km away, acquire a lock and begin scanning. Approach inside 5 km during concealment, then back out. The anonymous bearing should disappear, the ship should reveal and a new lock should be possible. Slonk.Vessel.RomulanContact checks both phase boundaries and the five-kilometre cutoff.

## R70 Paired Romulan encounter and sensor sweep

Use two Romulan procedural starships with the same non-empty AmbushPair name, matching CloakSeconds and bAutoEvade enabled. Keep both within 12 km of the player. The test uses a 1,353 m D’deridex (seed 24) and a 340 m Stormwing (seed 14) 5.6 and 6 km ahead, on opposite sides of the flight path. Set CruiseSpeed to zero and bCanWarp to false to isolate the choreography. Default patrols have no pair name.

A sustained lock on one partner triggers the pair. They bank outward, take curved paths to opposing positions aft of the player's initial heading and reveal. Each ship makes one short attack from its forward emitter after coming out of cloak. The wing follows 0.32 seconds later. The beams use the normal point damage and shield response. A blocked route cancels that ship's maneuver. The endpoint stays fixed if the player moves, so a pilot can evade the attack. This is a two-ship encounter, with no new fleet spawning or mission rules.

Use the console command `Ship sweep` or the science scanner's Blueprint ActiveSweep function. The wave expands to 12 km over 2.5 seconds, with eight seconds between starts. It briefly outlines fully cloaked ships as it reaches them. The observer gets a bearing for 1.45 seconds and no precision lock. R69 passive detection still works inside 5 km. The effect is intended for the local player. Run tools/ship_materials/sensor_sweep.py with Unreal Python to regenerate M_SensorSweep. The same additive material draws the expanding sphere and the animated hull return.

## R71 Orion ship families

These three original designs are opt-in procedural assets. Set ShipClass, SizeCm and Seed before finishing a deferred AProceduralStarship spawn. The example lengths are art-direction choices. Existing automatic traffic selection, weapons, cargo handling and encounter rules are unchanged.

| ShipClass | SizeCm | Example seeds in order | Variants |
| --- | ---: | --- | --- |
| OrionPirate | 17200 | 42, 43, 44 | Grappling arms, wide jaws with offset bridge, deep inward hooks |
| OrionMerchant | 24800 | 45, 46, 47 | Six tanks, eight enclosed containers, ten mixed modules |
| OrionInterceptor | 4800 | 48, 49, 50 | Short sweep, extended swept-back wings, forward sweep |

The unsigned seed modulo three selects the structural variant. Further seed variation affects width and paint, plus cargo livery on merchants. Shared fittings include split violet exhaust slots, drive vanes, exposed plumbing and amber navigation lamps. The large ships have two local deck lamps. The hull uses the existing plated material's weathering mode with darker machinery, ceramic markings and copper fittings. Rebuilds reproduce the same components without storing generated meshes.

Slonk.Vessel.OrionHulls checks the three classes at their working lengths, including repeated seeds and a negative seed. It checks dimensions, light counts, triangle area, material IDs and span. The staged comparison uses a 305 m Enterprise-A with actor collision disabled. The single-family plan views use independent camera distances.

## R72 — Orion freighters and interceptors

The merchant bridge sits above stepped crew decks. Tankers have raised filler caps and transfer pipes. Container ships have transverse loader beams over alternate bays. Mixed freighters interleave taller loaders with tank manifolds. Both aft exhaust trunks sit on the machinery block, inboard of the main drives.

Interceptor material slot 4 is reserved for opaque, low-roughness cockpit glazing. It uses the plated hull parent with plating disabled. The canopy has a separate sill and frame. Wing strips interpolate between the leading and trailing edges so their positions track seed-dependent span and sweep. Raised intake louvers sit on an engine fairing, with split shields around each exhaust.

Use the R71 sizes and seeds for comparison. No changes to traffic selection or saved recipes.

## R73 — Orion raiders

The 172 m raiders retain their existing seeds and drive spacing. Each boom has a two-sided pivot, paired struts, a sloping jaw, a toothed clamp and a separate raised emitter bank. The bridge sits over an armored deck with a sensor mast behind it. A pair of strapped tanks and one replacement plate mark the salvage side. On wide-jaw hulls the rack sits opposite the offset bridge.

| Seed | Boom design | Emitters per side | Teeth per jaw |
| --- | --- | ---: | ---: |
| 42 | Standard grapple | 2 | 1 |
| 43 | Wide jaw | 3 | 2 |
| 44 | Deep hook | 1 | 3 |

These fittings are static mesh details. They do not add weapon hardpoints or grappling mechanics. Slonk.Vessel.OrionHulls checks the number of forward emitter boxes in addition to the existing mesh, light and size checks.

## R74 — Andorian ship families

These original designs take their forward command section, narrow spine and outboard engines from the [Kumari reference in the Starship Handbook](https://www.cygnus-x1.net/links/lcars/blueprints/starship-handbook-5/starship-handbook-5.pdf#page=14). Lengths are working design values. Choose the class, SizeCm and Seed on a procedural ship. Existing traffic tables remain unchanged.

| Class | SizeCm | Seeds | Distinguishing features |
| --- | ---: | --- | --- |
| AndorianEscort | 15400 | 51–53 | Wide short wings and paired forward lances |
| AndorianCruiser | 32400 | 54–56 | Reinforced wing roots, second spar and canted drive fins |
| AndorianPatrol | 9200 | 57–59 | Narrow bow, dorsal sensor platform and paired probes |

The unsigned seed modulo three selects aft, near-transverse or forward sweep. Span and plating tint also vary by seed. The three families use five hull slots, cyan engine and instrument lights, separate warm windows and two navigation lights. The fittings are visual. Slonk.Vessel.AndorianHulls exercises the three classes across repeated and negative seeds.

For scale comparison stage seeds 55, 52 and 58 beside the 305 m Enterprise-A, 172 m Orion raider and 248 m merchant. Individual family views use different camera distances.

## R75 — Andorian command sections and drive variants

Use the R74 sizes and seeds for matched comparisons. Each command section has an inset window band, a projecting bridge roof, layered cheek armor and a forward instrument. Paired engineering housings carry slatted vents, conduits and outboard impulse lights. The nacelles have split intake lips, dorsal channels and three exhaust slots.

| Wing sweep | Command section | Stern | Wing markings |
| --- | --- | --- | --- |
| Aft | Narrow bow with paired fins | Upright twin fins | One chevron |
| Near transverse | Broad command hull | Central bay with shutter and light | Two chevrons |
| Forward | Flanking pods | Outward-canted fins and additional wing spars | Three chevrons |

The markings and bay shutter are static geometry. Slonk.Vessel.AndorianHulls checks outboard impulse coverage and drive light separation alongside the R74 invariants.

## R76 — Andorian finishes and Vulcan ring drives

The Andorian families retain the R75 dimensions and seed mapping. Each wing layout selects a different blue alloy finish. Seeded plating wear is strongest on the armor, reduced on the polished rails and disabled on the enamel and recesses. A raised split-spear emblem sits on the dorsal neck. Compare seeds 51, 55 and 59 against R75.

The Vulcan generator uses an annular cross-section revolved around local X. The inner luminous channel, exterior casing, edge bands and radial ribs share a center and radius. Each hull has a tapered keel, layered command section and paired tail pods. The survey ship uses vertical supports. The cruiser has a wider bow, broader engineering hull and four diagonal supports.

| Class | SizeCm | Single | Tandem | Concentric |
| --- | ---: | ---: | ---: | ---: |
| VulcanSurvey | 18600 | 60 | 61 | 62 |
| VulcanCruiser | 35200 | 63 | 64 | 65 |

Unsigned seed modulo three selects a single ring, two axially separated rings, or a smaller ring within the outer drive. The seed also changes radius and paint. Sizes and insignia are original design choices. The classes are opt-in. No changes to traffic selection, propulsion behavior or missions.

Slonk.Vessel.VulcanHulls checks geometry, slot coverage, dimensions, drive lighting and repeatable span. For a scale comparison stage the Enterprise-A with the Andorian cruiser (55), Vulcan cruiser (63) and Vulcan survey ship (61).

## R77 — Vulcan split hulls and swept supports

The [Vulcan ship survey from Ex Astris Scientia](https://www.ex-astris-scientia.org/schematics/vulcan_ships.htm) illustrates the narrow Surak (Suurok) hull and the D’Kyr’s horizontal outer hull. R77 adapts those two arrangements for the existing six seeds. Sizes, ring layouts and surface finishes are design choices.

* Survey ships carry a continuous keel through the drive. Swept blades attach the dorsal and ventral rim to the keel. Tandem drives have two sets of blades. The stern has paired impulse pods.
* Cruisers carry a broad forebody and a separate stern joined by a plated elliptical hull. Paired bearings tie the drives to the sides of this hull. The central opening is clear. The bearings are fixed and the collision model has not been changed to support flying through the drive.
* The material uses the existing local-coordinate wear shader, with higher gloss on the copper trim. The blue inner channels and warm windows use separate emissive meshes.

Use the R76 class, size and seed table. Slonk.Vessel.VulcanHulls checks for the survey spine, the open center of the cruiser and the additional beam of the outer hull.

## R78 — Folding cruiser drives

Set ShipClass to VulcanCruiser with SizeCm 35200. Seeds 63, 64 and 65 select the single, tandem and concentric assemblies. The cruiser uses a smaller drive diameter than R77 to clear the bow and stern when horizontal. VulcanSurvey retains fixed blades.

Call SetVulcanDriveStowed(true) to fold the drive through 90 degrees about the transverse bearing axis. Pass false to deploy it. VulcanDriveSeconds is the full travel time (default 4 s). Reversing the command retraces the same eased path. For cinematic playback SetVulcanDrivePhase accepts 0 through 1. Drive the phase continuously while scrubbing, as normal actor ticks move it toward the selected target.

The moving hull and liner share a local transform. The structural part has query collision and the liner is visual. Warp afterimages show the deployed pose. The dorsal launch, cradle, glyphs and cooling panels are fixed fittings. The launch does not undock or fly. The blue glow on its small ring stays fixed as the ship's main drive turns.

Slonk.Vessel.VulcanTravel samples 37 poses per seed, checking the pivot and rotating geometry against the stationary hull with the engaged spindle sockets excluded. The cinematic showcase uses direct phase control at a fixed frame rate with actor collision disabled.

## R79 — Vulcan launch and recovery

Choose VulcanLaunch on AProceduralStarship for the standalone craft. Set SizeCm to 2992 to match a 352 m cruiser. The attached model uses the same generator at 8.5% of the parent length. The stern has an open well with raised copper sides, a ribbed floor, seating rails and guide lights.

On a VulcanCruiser call StartVulcanSortie with the ring upright and the craft docked. A false return means the craft is absent, already in flight or the drive is folded. The default VulcanSortieSeconds is 30. The cycle folds the drive, lifts the launch clear, banks through a port circuit, seats it and deploys the drive again. SetVulcanSortiePhase stops automatic playback and sets the entire sequence to a normalized position. Use 0 or 1 to reset to a docked pose. The separate drive control resumes at the endpoints.

Flight is a parent-relative animation. It follows the cruiser through origin shifts and does not spawn an AI pilot, transfer passengers, or switch player control. The independent class is available for separate placement. The cinematic uses the phase control with actor collision disabled.

Slonk.Vessel.VulcanSortie checks standalone geometry, material slots, lights, the terminal docking transform and 121 sampled positions on each of seeds 63, 64 and 65. The three launch mesh layers are tested against the fixed hull, drive structure and drive liner. These are sampled triangle intersection checks.

## R80 — Tellarite hulls

The [Ex Astris Scientia comparison of the Tellarite cruiser in United](https://www.ex-astris-scientia.org/articles/arkonian-warship.htm) shows gray armor, green side tubes and six exhausts. The three original procedural families share two stacked inner exhausts and four surrounding engine pods. The working dimensions and role variants are design choices.

| Class | SizeCm | Seeds | Variants |
| --- | ---: | --- | --- |
| TellariteCruiser | 23200 | 66–68 | Compact, standard, broad beam with longer tubes and cheek armor |
| TellariteFreighter | 28200 | 69–71 | Six containers, eight tanks, ten mixed modules |
| TellariteTug | 11600 | 72–74 | Side clamps, tractor heads, vertical claws |

Unsigned seed modulo three selects a layout. Additional seed variation adjusts engine span and steel tint. Set ShipClass, SizeCm and Seed on AProceduralStarship. The classes are opt-in and the salvage fittings are static. No changes to AI, traffic selection or mission logic.

For a scale check, stage the 305 m Enterprise-A, a 243 m Miranda, a Tellarite cruiser (67), an Andorian cruiser (55) and a Vulcan cruiser (63). Family plan views use separate camera distances. Slonk.Vessel.TellariteHulls checks material coverage, triangle areas, dimensions, repeatability and all six aft emitter positions.

## R81 — Tellarite cruiser profiles

The [Eaglemoss model views](https://www.away-mission.com/products/star-trek-tellarite-cruiser-model-with-magazine-115-by-eaglemoss) informed the rounded bow and engine housings. The [Ex Astris Scientia comparison](https://www.ex-astris-scientia.org/articles/arkonian-warship.htm) shows the illuminated tubes, belly light and six aft exhausts. The three variants and their dimensions are game design choices.

Keep the 232 m length and use seeds 66, 67 and 68 for comparison with R80. As beam increases, the overlapping armor extends farther aft and the lateral tubes lengthen. Seed 68 adds paired fairings above the tubes. The cruiser uses two passes of corner cutting on the oval shell profiles, leaving the mechanical collars sharp. The cargo and salvage hulls retain their angular sections.

For visual review, compare bow, aft and plan views, then orbit below the bow to inspect the sloped emitter. Check that the paired center exhausts read separately from the four surrounding pods. Slonk.Vessel.TellariteHulls also checks the forward shell vertex count and the positions of the lateral and ventral emitters.

## R82 — Tellarite plating and working ships

Compare the 232 m cruisers from the side at the same distance. Seed 66 has a low stern and higher lateral tubes. Seed 67 carries a two-tier command deck. Seed 68 has tall aft housings, dropped tubes and extended fairings. The vessel test checks the change in overall height between successive variants as well as length, beam and emitter layout.

The freighter and tug use rounded sections with interpolated shoulders. Engine and cab sections have nearly elliptical cross sections. Container sides retain broad flats for the vents and mounting hardware. Compare freighter seeds 69–71 and salvage tug seeds 72–74 with R80, their last geometry revision. The fittings remain static.

TellariteFinish uses the existing plated hull master. Slots 0–4 are satin armor, dark seals, weathered structural metal, bronze and pale ceramic. Plating density scales with length, clamped to 12–25 courses. Only the structural metal uses the weathering pass. Service bands on cruiser drives and collars behind the working ships’ bows are geometry.

![Enterprise-A and vessels from the four founding species at relative scale](media/vessel_lineup.png)

## R83 — shared designs for unknown civilizations

Set CivilizationSeed to the same nonzero value on a Visitor and a NativeOrbital before spawning. Seed still controls the individual layout. CivilizationSeed determines the family, width, symmetry, shell section, materials and engine and port lighting. For positive keys the remainder modulo three selects a family. The study names below describe the visual families and do not rename any species.

| Example key | Study | Patrol ships | Orbital |
| --- | --- | --- | --- |
| 42 | Halo | Horizontal annular drives, swept pods | Nested illuminated rings, radial braces |
| 43 | Bastion | Stepped vanes and faceted engines | Polygonal rim and alternating towers |
| 44 | Bloom | Paired fins and tapered lobes | Open double corolla and luminous tips |

For the side-by-side review, set individual ship seeds to 66, 67 and 68 at 270, 350 and 460 m. Use orbital seed 69 at 1,550 m. Those dimensions are review examples. Runtime station and patrol sizes still vary.

The orbital passes its key to local patrols. The home system, colonies, uninhabited and earlier-age planets retain their existing traffic rules. A Visitor with key zero retains the legacy hull. See [local species](#local-species-and-first-contact) for key selection in generated systems.

Slonk.Vessel.SpaceCulture exercises selection, repeatability, material coverage, triangle areas and dimensions. These are exterior designs. No docking sequences, diplomacy, station interiors or saved faction records are added.

## R84 — ship roles and station fittings

For the R83 keys, compare the same seeds and sizes. The unsigned vessel seed modulo three selects a visual equipment layout within each family.

| Remainder | Example seed | Layout | Identifying features |
| --- | --- | --- | --- |
| 0 | 66 | Escort | Flared shoulders with paired forward emitters |
| 1 | 67 | Cargo | Six slung canisters with straps and service hatches |
| 2 | 68 | Survey | Elevated array and two long outboard receivers |

The ship bridge and station crown carry the same raised crest. Radial symmetry, arm angle and the bend in each stroke come from CivilizationSeed. The bend consumes a separate draw after the existing palette and proportions. Halo uses radial plating, Bastion uses weathered plates and Bloom uses overlapping scales. Accent slots retain separate finishes for the dark frames and bright trim. The existing plated material is shared with warp echoes.

Inspect the orbital from outside a radial arm for paired habitat decks, service tanks, guide lights and the docking collar. The fittings are static. Traffic, weapons, cargo, sensor and docking logic are unchanged. These roles describe silhouettes and do not reassign the underlying Visitor actors.

## R85 — family-specific layouts

Continue using the R83 keys and R84 role seeds. The same civilization key still supplies the crest, colors and hull sections. The family now selects the main structures as well as their surface finish.

| Family | Escort, cargo and survey configurations | Orbital |
| --- | --- | --- |
| Halo | Paired canted drives, two transverse hoops, wide concentric drive | Ribbed outer ring with two tilted inner rings and suspended galleries |
| Bastion | Swept armor and extra engines, reinforced cargo blocks, outboard sensor banks | Twin longitudinal gantries with alternating cranes, storage tanks and a clear forward approach |
| Bloom | Swept wings, hanging cargo sacs, forked sensory lobes | Branching canopy with suspended buds and six petals per docking socket |

Orbital seeds vary ring tilt, number of gantry bays or the rise of the canopy. Bastion uses lower-contrast linear plating across ships and stations. For visual inspection, compare the forward and top views at fixed scale, then check the paired rings from astern and the branching sockets from the approach direction. The drydock opening is geometric clearance only. Berthing, animation and navigation rules remain unchanged.

## R86 — crystalline, modular and asymmetric families

Positive civilization keys keep the R83 mapping. Negative keys select one of three additional families by absolute value modulo three. Zero remains reserved for legacy Visitor geometry. Existing explicit positive keys are stable, but regenerated world and contact keys can now produce different families. The generator keeps organic starfaring societies on Bloom and varies the five other styles across built societies. Species name hashes select either set for contacts.

| Key | Family | Ships | Orbitals |
| --- | --- | --- | --- |
| −45 | Prism | Polished hexagonal crystals, luminous bands, fins and hanging cargo crystals | Axial spire with a variable number of radial crystal clusters |
| −46 | Foundry | Lattice rails, pressure modules, external drive collars and antenna banks | Alternating modular crossarms on a vertical trunk |
| −47 | Kestra | Single offset drive and a shorter counterweight, with a sail, cargo rack or survey hoop | Habitation tower, long tapered fan and offset counterweight |

Inspect escorts 66 and 81 at 270 m, cargo 67 at 350 m, survey 68 at 460 m and orbitals 69 and 71 at 1,550 m. The matched escorts vary the crystal forks, raised pressure hulls or handedness without changing roles. The SpaceCulture test compares generated positions and triangle counts for the same seed and a different escort seed. Crystals are opaque, with an emissive band and contrasting edges.

![Prism, Foundry and Kestra ship and orbital designs](media/vessel_cultures.jpg)

## Local species and first contact

A named starfaring civilization derives its orbital and patrol identity from its species name and architecture. When the exploration subsystem identifies the same local species during first contact, the event ship uses that identity with its own vessel seed. Traffic order can change without changing the visual family. This association does not reveal the species name to the player.

| First matching property | Family |
| --- | --- |
| Organic construction | Bloom |
| Stacked cities | Foundry |
| Hanging cities | Kestra |
| Buried cities | Bastion |
| Hexagonal streets | Prism |
| Ring streets | Halo |
| Other built cities | Stable choice from the species name |

The name hash is case-insensitive. Unnamed starfaring planets retain the traffic-seed fallback. Visitors from outside the current system use a species-name key, falling back to the encounter name. A previously generated appearance can change when the game first associates a local species with its homeworld. This does not rewrite player saves.

## Next experiments

1. Add explicit design, role and hardpoint records for Starfleet yards. Preserve connection transforms through refits. Test side, underside and distant silhouettes before detailing the nacelles.
2. Add multi-ship queues and autopilot braking based on ship bounds and closing speed. Test concurrent arrivals and departures.
3. Compare generated mesh strips with instanced static parts for repeated clamps, plates and light housings. Batch only identical material and collision sets. Measure generation time, draw calls and memory across a 1, 10 and 50 vessel scene before choosing. See Epic's [instanced static mesh guide](https://dev.epicgames.com/documentation/unreal-engine/instanced-static-mesh-component-in-unreal-engine).
4. Give each shipyard its own silhouette rules. Compare the Klingon cruisers with Romulan designs, then test Orion traders and Andorian escorts. Compare silhouettes at long range and test whether nearby ships remain distinguishable in shadow.

## Reproduce the checks

Build SlonkEditor and run `tools/run_tests.sh 'Slonk.Vessel+Slonk.Fleet+Slonk.Frontier+Slonk.Missions'`. The vessel tests cover stock assignments, legacy classes, saved recipes, numbered names, deterministic parameters, sampled mesh geometry, slots and caps. Gameplay tests do not validate a complete legacy save migration or a packaged game.

For Mac Shipping builds, check the cook log for `Failed to compile Material` and `Unhandled FP64 usage` even when packaging succeeds. Metal SM6 can reject a ray hit shader and silently substitute the default material in the game. Keep the constants in nested HLSL conditionals explicitly single precision (for example, `0.28f`). After changing the plating code, regenerate both the plated hull and its masked cloak copy with `aztec.py` followed by `cloak.py`. Verify both Metal shader formats in the cook log and launch the packaged app.

## R88 · Klingon and Romulan shipyards

Select `KlingonFortress` or `RomulanAerie` on a station, or launch the normal game with one of these pairs of options.

```text
-SlonkYard=Klingon -SlonkYardSeed=67
-SlonkYard=Romulan -SlonkYardSeed=81
```

The preview places a yard 6.5 km ahead of the start. It assigns two patrol ships at the Klingon fortress and three at the Romulan aerie. The layout seed is the station's own seed. Try 67, 73 and 81 with each family. Traffic varies size and orientation. A Klingon fortress has three to five radial repair forks, segmented blast doors and a stepped command tower. A Romulan aerie has two forward approaches between tapered crescents. Wider sweeps carry an observation arc and shallow crescents have a longer ventral spindle.

Remote planets whose local starfaring species is named Klingon or Romulan use the corresponding style. Generated names usually follow the existing native orbital rules. The default Starfleet station pool and the settlement styles are unchanged.

These are exterior berths with fixed doors. The Spacedock reservation system, scripted traffic and animated doors still apply only to Spacedock. The `Slonk.Vessel.ImperialYards` test checks patrol assignments, layout repeatability, hull and emissive geometry, material indices and sample approach clearances. The vertex check does not guarantee clearance for an entire ship.

## R89 · Shipyard scale and detailing

The Klingon repair arms carry lift towers, handling cranes, outside pipe runs and triangular braces. The Romulan wings have swept overlapping vanes with brass seams. The wing tips enclose luminous spindle mounts, and curved ribs connect the docking locks to the interior.

Patrol assignments use the study lengths. Klingon yards receive a 214 m K’t’inga and a 228 m D7. Romulan yards rotate between a 246 m escort, a 96 m scout and a 340 m Stormwing as described in R121. The variation in size on other visitor hulls remains unchanged. The separate scale study places a 1,353 m D’deridex outside a 2 km station. The large warbird remains outside the smaller forward berths.

The yard automation test traces three parallel approach lines against the hull triangles at each entrance. This checks for crosswalls up to the threshold. Clearance for the wings of an individual craft still depends on its size and attitude.

## R90 · Orion facilities

Use `-SlonkYard=Orion` with `-SlonkYardSeed=65` for an exchange, `66` for a storage depot with a concealed pirate berth or `67` for a salvage yard. Seeds 80, 81 and 82 show another example of each. The same styles are selectable on ASpaceStation as OrionExchange, OrionRefuge and OrionSalvage. A seed selects the layout, pier or tank count and the stacks of individually banded containers.

The exchange has a central market with lit galleries and radial freight piers. The depot hides its lock behind a bank of cylindrical tanks when viewed from the negative X side. Approach on local positive X under the container shelf. Concealment comes from the layout and the storage depot name. There is no sensor masking. The open yard has a deep channel with lifting frames above and stripped drive rings on a cradle below. All three use the same container fittings and compatible dock widths, with different hull finishes, lighting and traffic.

The preview spawns one interceptor and a merchant or pirate according to the site's role. The comparison captures stage all three ship classes at a nominal 1.8 km station. Cargo, cranes and lock doors are fixed geometry. The `Slonk.Vessel.OrionYards` automation test checks six seeds, station and patrol selection, repeatability, triangle areas, slot indices, bounds and six approach rays per berth. These sample lines are a geometry check, not a whole-ship collision simulation.

## R91 · Andorian stations

Launch with `-SlonkYard=Andorian` and one of the layout seeds below. For example, `-SlonkYard=Andorian -SlonkYardSeed=91` places the Forge in front of the starting ship. Explicit Andorian home systems also use this family. The normal station pool remains unchanged.

| Site | Seeds | Exterior | Approach study |
| --- | --- | --- | --- |
| Rampart | 90, 105 | Two swept armor decks with paired projectors at each tip | 154 m escort |
| Forge | 91, 106 | Open repair channel between a pair of gantries with outboard machinery | 324 m cruiser |
| Watchtower | 92, 107 | Tall sensor spine with staggered wings and lateral braces | 92 m patrol ship |

The stations share the ships' five hull finishes. Blue strips trace the defensive edges and mark the locks. White windows and work lamps pick out occupied decks and maintenance platforms. The patrol pair includes an escort and either a cruiser or a patrol ship. The review scenes stage all three ship classes around a station of 1.8 km nominal diameter.

The geometry test `Slonk.Vessel.AndorianYards` traces nine longitudinal rays per berth through each of six generated sites. The test also checks bounds, repeatability, material indices and geometry in both light meshes. Projectors, cranes and pressure doors are fixed meshes. The staged approach does not engage automated docking.

### R92 · Andorian station variants

Each swept deck has 10–15 individually beveled armor shells per side. Twin projectors sit below armored turrets with blue traverse bearings. The lock uses a projecting brow, mirrored door ribs and illuminated rail ends. The Forge adds articulated-looking crane joints, jack sleeves and vented gantry ends.

Family selection still cycles every three seeds. Even seeds select the standard structure and odd seeds select the reinforced version, so adding three to the seed changes the structure within the same family.

| Family | Standard | Reinforced |
| --- | --- | --- |
| Rampart | 90 · clear upper shoulders | 105 · paired elevated fire-control decks |
| Forge | 106 · four or five cranes per side | 91 · six or seven cranes per side, longer wings and external heat exchangers |
| Watchtower | 92 · ventral sensor ring | 107 · flared trusses with two additional batteries |

The geometry test now covers seeds 90–107 and extreme Rampart seed 8484. It checks physical features in the outer hull to distinguish the variants, repeats generation and checks nine approach lines per layout. The lines sample clearance up to the lock, without simulating a swept ship volume. All machinery and defensive fixtures are static.

### R93 · Vulcan stations

Use `-SlonkYard=Vulcan -SlonkYardSeed=121` to stage the shipyard with a 352 m cruiser and a 186 m survey ship. The stationary review scenes use a nominal 1.8 km diameter. Normal traffic scales these stations to 1.5–3 km. Copper plating, gold trim and dark recessed bands use the Vulcan ship material settings. Red annular lights mark the station rings, with amber windows along the rim.

| Family | Standard seed | Extended seed | Approach study |
| --- | --- | --- | --- |
| Consulate | 120 · three pavilions | 135 · six pavilions and a lower gallery | Survey ship |
| Shipyard | 136 · paired service hoops | 121 · four service hoops | Cruiser through the central channel |
| Observatory | 122 · single tilted ring | 137 · nested rings on different axes | Auxiliary launch |

The family follows the seed modulo three. Odd seeds select the extended structure. When generating planetary traffic, dedicated species yards use the system draw for the mesh while the original seed still controls scale, orientation and patrols. Generic native orbitals keep the shared civilization key.

`Slonk.Vessel.VulcanYards` checks seeds 120–137 twice, including family selection, patrols, material slots, triangle area, bounds, structural changes and geometry hashes. It checks a continuous square approach channel extending from 0.044 diameters ahead of each port face to 0.61 diameters from the origin. Its width is 11% of the nominal diameter. The test rejects any triangle bounding box overlapping that channel. The ports are static and the staged flythrough does not exercise automatic docking.

### R94 · Vulcan architecture and metal finishes

The R93 review seeds retain their ring radii and camera positions. The consulate has a pointed entrance arch, eight door leaves, ribbed pavilion roofs and a central finial. The shipyard uses split industrial doors and six service arms with pistons, illuminated jaws and outboard cooling fins. The observatory uses a twelve-leaf hatch, an inner collar and six optical instruments at each pole.

Both sides of each entrance carry a raised inscription based on the cruiser markings. The symbols identify the installation and side decoratively. They do not spell out Vulcan words. The entrance leaves and machinery remain fixed.

The station seed sets the copper color, trim, recesses and surface roughness independently of the geometry stream. The roughness range is 0.29–0.52. The station material uses finer plate courses than the ship material. The Vulcan yard test also checks repeatable metal finishes, visible color variation across the sample and illuminated marks on both jambs.

### R95 · Tellarite industrial stations

Use `-SlonkYard=Tellarite -SlonkYardSeed=151` for a heavy cargo terminal. The dedicated yard selector cycles through three families. Adding three to a seed switches between standard and heavy machinery in the same family. The stations share the Tellarite ships’ satin armor, dark seals, steel frames, bronze and ceramic finishes. Green lamps trace the approach and amber lights mark occupied decks and machinery.

| Family | Standard | Heavy | Review ship |
| --- | --- | --- | --- |
| Foundry | 150 · five furnace drums | 165 · eight furnace drums | 232 m cruiser |
| Terminal | 166 · four racks per side and one crane | 151 · six racks per side and three cranes | 282 m freighter |
| Mine | 152 · three ore claws | 167 · six claws and upper storage drums | 116 m tug |

All three use the existing local traffic system. The foundry pairs a cruiser with a tug, the terminal a freighter with a tug, and the mine a cruiser with a freighter. The review places each of the three ships at each site for comparison. Machinery and doors are static. The scripted approaches stop short of the shutters.

`Slonk.Vessel.TellariteYards` checks seeds 150–167 twice. It verifies the material slots, light meshes, triangle areas, bounds, guide lamps, patrol assignments and reproducibility. A 198 m square clearance check at the 1.8 km review scale rejects triangle bounds intruding into the approach up to 45 m ahead of the lock face.

### R96 · Tellarite industrial detailing

The same six R95 review seeds now have distinct approaches. The foundry uses a braced split blast door with a vented header. The cargo terminal uses vertical shutter panels, illuminated cross rails and piston-driven crane geometry. The mine has a circular ore hatch with a bronze rim and exposed rotary machinery on its processing drums. The doors, claws and cranes are fixed meshes.

Adding six to a positive seed keeps the family and weight class while cycling among three equipment layouts. Foundries have two to four roof stacks and segmented furnace armor. Terminals alternate between rounded tanks, braced containers and empty upper rack positions. Mines vary the reach of the claws and the number of masts. In the review set, seeds 150–167 cover all 18 family, weight and equipment combinations.

A sixth material slot adds dark heat scale to selected armor panels, hot fittings and working surfaces. The station seed varies the steel and bronze shades, plating contrast and roughness separately from the geometry stream. This treatment uses the existing plated hull material and leaves the ship finishes unchanged.

The yard test checks geometry variation independently of lights and material assignments. It compares the heavy and standard triangle counts within each equipment layout and checks the range of the wear parameter. The R95 bounds, repeatability and continuous approach checks still apply.

### R97 · Starfleet probe assets

`AStarfleetProbe` is a reusable space vessel with a mission type and the inherited design seed. Set both before spawning, or call `Rebuild()` in a game world after changing them. C++ callers can use `AStarfleetProbe::SpawnProbe(World, Pose, Type, DesignSeed)`. The local forward axis is +X. The generator sets the following axial lengths at unit scale. These are art choices for this project.

| Mission | Length | Equipment |
| --- | --- | --- |
| Reconnaissance | 2.4 m | Three, four or six swept vanes, a nose camera and flank optics |
| Planetary survey | 3.6 m | Two to four deployed panel bays per side, downward sensors and a raised instrument boom |
| Long-range science | 5.8 m | Parabolic collector, tripod feed, open truss and twin engine pods |

Start the game with `-SlonkProbeSeed=96` to place a group of three 360 m ahead of the starting pawn, spaced 9.5 m apart. Try 97 and 98 for the other equipment layouts. The preview uses the normal traffic startup path, independent of the traffic random stream. Without the flag, no group is added. The assets stay deployed. The existing mission choices and outcomes are unchanged.

`Slonk.Vessel.StarfleetProbes` builds all three families with six seeds twice. It checks mesh bounds, axial length, non-degenerate faces, six hull material slots, both emissive channels, variation and repeatability. The review uses seeds 96 and 98, with each camera distance scaled to the probe length.

### R98 · Probe equipment and visual controls

Starfleet probes carry raised red pennants and a three-digit equipment code derived from the seed modulo 1000 (interpreted as unsigned). The code is decorative and can repeat. The reconnaissance probe has flank cameras and small secondary optics. The survey probe has a downward filter wheel, lateral sensors and articulated solar arrays. Long-range science probes have a ribbed collector dish with separate instrument pairs on booms (96), antenna racks (97) or longer optical barrels (98).

The actor exposes these controls to C++ and Blueprints.

| Control | Behavior |
| --- | --- |
| `SetArrayPhase(0.f)` | Immediately stow the survey arrays. Values from 0 to 1 set intermediate poses and cancel any movement. |
| `DeployArrays(true)` | Extend the survey arrays over two seconds by default. Pass false to retract. Reversing mid-cycle preserves the current pose. |
| `SetEnginePower(0.8f)` | Set a sustained visual burn. Power is clamped to 0–1. Pass zero for shutdown. |

Each solar leaf has a rigid mesh, its own hinge transform and query collision. Vessel clearance reserves the extended span. Rebuilding recreates leaves and resets the thruster nozzle list from the engine geometry. The existing RCS effect supplies ignition, core, envelope and flare without extra point lights. It does not accelerate the probe. The `-SlonkProbeSeed=` preview starts the survey probe folded and requests deployment. Mission logic is unchanged.

`Slonk.Vessel.ProbeMechanisms` samples hinge continuity and span on both sides of all three panel lengths. `Slonk.Vessel.StarfleetProbes` checks the one or three exhaust ports as well as the static meshes.

### R99 · Klingon and Romulan probes

Use `-SlonkAlienProbeSeed=99` or `-SlonkAlienProbeSeed=101` to stage the four designs 390 m ahead of the starting pawn. The preview has an independent seed and does not add encounters during normal play. The lengths below are project design choices.

| Design | Axial length | Equipment and variation |
| --- | --- | --- |
| Klingon scout | 2.95 m | Armored sensor head, extended boom with collar sets, angled outriggers and twin outboard drives |
| Klingon sentry | 3.85 m | Three to five radial sensor pods with braced joints and forward aerials |
| Romulan glider | 3.40 m | Low swept wings with raised feather ribs and paired tip sensors |
| Romulan watcher | 4.65 m | Paired upper and lower arches with variable separation, a central sensor mast and wingtip drives |

Spawn these instruments using `AAlienProbe::SpawnProbe(World, Pose, Type, DesignSeed)`. As with the Starfleet probes, `SetEnginePower` drives the visual exhaust. Once the mesh has built, `SetProbeCloaked(true)` starts a Romulan transition. Passing false reverses it. `GetProbeCloakPhase()` returns 0 for visible and 1 for concealed. The visual transition shares ship hull masking, refraction and light fade. Its field mesh is allocated on first use and released on rebuild. It leaves collision, targeting, physics and mission decisions to the caller. Klingon probes reject the cloak request.

`Slonk.Vessel.AlienProbes` generates four designs with six seeds twice, including a negative seed. It checks geometry and material hashes, extents, triangle area, nozzle counts and exhaust directions. The shot review uses seeds 99 and 101 with a fixed 20 fps timestep.

### R100 · Deployable sensor heads

The scout varies outrigger span, height and sweep with its equipment kit. Glider kits range from a narrow swept planform to a broad wing with a longer row of inlaid feathers. For a direct comparison, use seeds 99 and 101.

The `-SlonkAlienProbeSeed` preview raises all four sensors automatically. Call `DeploySensors(true)` on an alien probe to raise the paired optical head and start the lateral sweep. Calling `DeploySensors(false)` returns the head to center as it retracts. The animation reverses from the current position. `GetSensorDeployment()` reports linear progress between 0 and 1. The moving head shares the hull material slots through the cloak transition. Its travel and scan are cosmetic and add no collision or sensor detection.

The alien probe test also checks the stowed orientation, deployed sweep, stroke and clearance within the moving bounds at five points in the motion.

### R101 · Orion and Andorian probes

Run with `-SlonkAlienProbeSeed=99 -SlonkOrionAndorianProbes` to preview this group with scanners raised. Repeat with seed 101 to compare the other end of the equipment range. Omitting the second flag keeps the Klingon and Romulan preview. These designs use the same spawn and sensor controls as R100 and have no cloak. Names, dimensions and roles are original project choices.

| Design | Length | Visual features |
| --- | --- | --- |
| Orion Talon | 4.10 m | Twin salvage jaws with copper pivots, illuminated teeth and violet optics |
| Orion Prospector | 4.85 m | Ringed sampling head and paired racks holding four, six or eight canisters |
| Andorian Lance | 3.25 m | Forward or aft swept wings, raised stabilizers and blue-white tip drives |
| Andorian Arc | 4.40 m | Curved receiver wings with raised tips and paired vertical antenna assemblies |

The Orion mast carries a single optical barrel and offset aerial. The Andorian head has a flat scanning bar with two angled pickups. Salvage, sampling and reconnaissance are visual roles only. The alien probe test covers 48 seeded configurations across eight designs.

### R102 · Salvage jaws, receivers and drive effects

Call `OpenSalvageJaws(true)` on a Talon to swing both jaws out 46 degrees around their copper pivots. Passing false closes them. A command during motion reverses travel from the current position. `GetJawOpening()` returns linear progress from 0 to 1. The Orion and Andorian preview opens the jaws automatically. The Talon's nominal length describes its closed pose.

The Arc's two receiver assemblies follow `DeploySensors`. They tilt out 25 degrees and sweep in opposite directions through 36 degrees to each side. The moving assemblies use the probe's hull and emissive material instances. They are cosmetic and have no collision or salvage logic.

The Prospector has indexed sample racks with lid locks and retaining straps. The Lance uses a narrow central spike and paired illuminated rails. The Arc carries a three-aperture bow. Both use segmented wing plates. Orion plumes are broader and violet, Andorian plumes are longer and blue. Existing probe preview flags and power controls are unchanged.

### R103 · Vulcan and Tellarite probes

Use `-SlonkAlienProbeSeed=99 -SlonkVulcanTellariteProbes` to place the four probes ahead of the starting ship. Repeat with seed 101 for larger rings, wider tool spacing and additional fittings. The earlier preview groups remain available. These names, sizes and roles are original design choices for the game.

| Design | Stowed length | Equipment |
| --- | --- | --- |
| Vulcan Meridian | 4.15 m | Lenticular survey hull, paired side optics and one drive with two counter-rotating copper rims |
| Vulcan Observatory | 5.40 m | Two separated rings, a broad collector dish and tripod-supported forward sensor |
| Tellarite Inspector | 3.65 m | Rounded pressure hull and paired inspection drums with six peripheral apertures each |
| Tellarite Corer | 4.65 m | Armored sampling barrels with telescoping, counter-rotating toothed cutters |

All four use `AAlienProbe::SpawnProbe`, `SetEnginePower` and `DeploySensors`. Engine power increases Vulcan ring speed. Deploying the Tellarite sensors sweeps the inspection heads or extends the coring tools by about 64 cm over two turns. Reversing deployment withdraws the tools. The mechanisms are visual only. They have no collision, mining, detection or warp behavior.

The alien probe automation test covers twelve designs at six seeds each. It checks moving meshes at thirteen points through their travel, including Vulcan radial clearance and Tellarite lateral separation.

### R104 · Vulcan and Tellarite refinements

The R103 preview flags and animation controls are unchanged. The Meridian carries paired optics, while the observatory has a recessed single aperture and a ribbed dish. Both use original decorative glyphs on copper panels. The glyphs have no assigned translation. Each ring carries finned housings, braces and status lights that rotate with the liner.

Tellarite pods vary in height as well as span. The tool head, shaft and drive share a common axis on each side. Compare seeds 99, 100 and 101 for low, level and high coring barrels. The inspection drones reverse this arrangement. Both types have a pressure deck, vented armor and striped guards. Coring tools pass through fixed hydraulic glands as they extend and spin.

### R106 · Miranda and Excelsior profiles

Both generators still use the saved class, seed and length. No third-party mesh is part of the game. Compare seeds 66, 67 and 68 to see the three outfits. The generation changes also apply to existing ships when rebuilt.

- Miranda 66 has wide drop pylons, vertical engine intakes and an arched weapons bridge. The two nacelle axes are about 53% of ship length apart, with a small seeded variation. Seed 67 uses the broad sensor module. Seed 68 keeps its open dorsal deck and closer engines. The aft shoulders and tapered spine are common to all three.
- Excelsior carries the drives above the saucer center on horizontal shelves with rising outer supports. Its shorter secondary hull has an overhanging lip and ribbed neck. The deflector material uses the same aperture and center height as the geometry. The ventral light tracks the broad part of the new hull.
- The common hangar builder now places the two sill lights on opposite sides. This also affects the generated Constitution refit.

Run `tools/run_tests.sh Slonk.Vessel.RefitGeometry` after rebuilding the editor. It checks the outboard engine spacing on armed Mirandas, drive elevation, hull bounds, visible glow surfaces and cradle clearance. For visual checks, use the Reliant approach in *The Wrath of Khan* and the Praxis sequence in *The Undiscovered Country*. Compare a level bow view as well as the film angles so that perspective does not mask the engine spacing.

### R107 · Saucer profiles and film-angle checks

The Miranda and Excelsior use independent radial profiles in `Disc`. Distances and heights are in units of the saucer radius. The upper and lower curves run outward from the center. Keep radius values strictly increasing in each curve. The same tables place the registry, deck plates, phaser banks, sensor collar and floodlight targets. The Constitution retains its existing profile.

The Miranda has a raised center, thin outer shelf, curved lower bowl and staggered shoulder windows. A separate random stream controls lit panes so window changes do not move the running lights. The Excelsior has a wider upper crown, a dished underside and a rising fantail. Its deflector and recess follow the forward rake together. The local Y and Z values around the aperture are preserved for the radial material.

Use seed 66 to compare the Miranda from just above the bow with [Reliant approaching in Star Trek II](https://movies.trekcore.com/gallery/albums/movie-02/screencaps/wrath-of-khan-2016/chapter10/st2-twok-dc-1200.jpg). Check the Excelsior from below against the [Praxis wave](https://movies.trekcore.com/gallery/albums/movie-06/screencaps/undiscovered-country-2022/chapter-01/st-tuc-remaster-bluray-0107.jpg) and the [engineering hull close-up](https://movies.trekcore.com/gallery/albums/movie-06/screencaps/undiscovered-country-2022/chapter-01/st-tuc-remaster-bluray-0049.jpg). These TrekCore frames are visual guides. The film camera settings are approximate.

### R108 · Warp nacelles and upper works

Miranda uses a swept exhaust and raked intake. Excelsior uses a tapered, raised exhaust and a deeper forward housing. The end transforms apply to the casing and glow vertices together, leaving the central grille span unchanged. Miranda's tail lights use the same axial inset as the exhaust.

The shoulder section on Miranda is swept along the ship axis and sheared at the bow to follow the window plane. Excelsior's deflector center uses the existing warm mesh and shares the housing rake. The two classes share a stepped bridge collar and additional radial deck seams. Constitution retains its original section.

Run `Slonk.Vessel.RefitGeometry` to check the lights and openings on both pods and the visible center and perimeter of the dish. For a visual check, compare seed 66 in profile and from below the bow. Use 67 and 68 to check the alternate pylon arrangements.

### R109 · Stern fittings and plate finishes

Miranda's twin bays use 14 door leaves per side, curved eyebrows, apron extensions and paired approach lights. The rollbar widens toward its supports. Seed 66 carries twin launchers, 67 uses the sensor module and 68 omits the arch. Inspect the launcher mouths from directly aft. The aft visibility test covers both tubes.

Excelsior has broader pylon knees and a tapered saddle below each drive. The inner return of the deflector opening uses the dark trim slot on the existing hull triangles. Assign that slot before applying the hull rake, while the aperture still has a simple elliptical section.

The hull material uses 11 plating courses on Miranda and 14 on Excelsior. Use the class argument to `PlatingFrame` for the flight, echo and station instances so all three paths agree. Run `Slonk.Vessel.HullPlating` and `Slonk.Vessel.RefitGeometry` when changing these settings or fittings.

### R111 · Klingon wing and command geometry

Use seed 66 on the D7, K’t’inga and K’t’inga flagship for matched top, bow and quarter views. Check the [D7 drawing](https://www.ex-astris-scientia.org/scans/factfiles/d7-views.jpg) and [K’t’inga miniature](https://www.ex-astris-scientia.org/scans/mechanics/ktinga-model2b.jpg) at equal length. The model photograph is a perspective guide. Use the [Kronos One close-up](https://www.ex-astris-scientia.org/scans/christies/ktinga-christies2.jpg) to check the upper deck and round lower pod.

In `KlingonHulls.cpp`, longitudinal positions increase toward the bow and dimensions are fractions of nominal length. `SweepOffset` and `Rise` locate the wing rails and surface fittings relative to the existing engine saddles. `BoomWidth` controls the neck and side ports. The upper deck and rim lights follow the same fan stations. Keep the rounded lower pod separate from the fan.

Run `Slonk.Vessel.KlingonCruisers` after changing these sections. It checks the occupied and empty areas on each side of the plan, including the shoulder cutback and the taper behind the command deck.

### R112 · Klingon engineering hulls and warp drives

Compare seed 66 from the stern, side and above. The [D7 drawing](https://www.ex-astris-scientia.org/scans/factfiles/d7-views.jpg), [K’t’inga plan photograph](https://www.ex-astris-scientia.org/scans/mechanics/ktinga-model2b.jpg) and [Kronos One aft view](https://www.ex-astris-scientia.org/scans/caps/ktinga-2-stvi.jpg) show the relationship between the long drive housings and the shorter central hull.

In `KlingonHulls.cpp`, `DrivePoint` shortens the casing, luminous strips and rail fittings about the stern datum. Use it for the formation lamps as well. `EngineeringPoint` moves the center hull, impulse bank, service bay and their lights together. Its influence fades toward the outer wing and forward boom.

Run `Slonk.Vessel.KlingonCruisers` to check the occupied drive saddles and stern, nose clearance, inset center hull and lamp placement. Check the R111 shoulder and boom measurements at the same seeds when changing the aft profile.

### R113 · Klingon wing edges, finishes and drive lighting

Inspect seed 66 from above and from the bow. The D7 has its leading corner farther outboard than the refits. The rear point and bend above each nacelle track the seeded drive spacing. The reference views are the [D7 drawing](https://www.ex-astris-scientia.org/scans/factfiles/d7-views.jpg), [K’t’inga model](https://www.ex-astris-scientia.org/scans/mechanics/ktinga-model2b.jpg) and [Kronos One stern](https://www.ex-astris-scientia.org/scans/caps/ktinga-2-stvi.jpg).

The D7 uses a light satin shell with minimal wear. The standard K’t’inga uses seeded green armor and the soot and joint wear in plating style 3. The flagship uses style 4 on the armor, lighter cheek plates and a dedicated sixth hull material for lacquer. Keep the lacquer and brass separate from the weathered surfaces.

Glow slot 0 carries impulse lighting and the standard K’t’inga emitter. Slot 1 carries the nacelle strips and end faces. The flagship uses cyan in slot 1 while the two impulse banks remain red. The D7 and flagship use a dark, fixed torpedo aperture. This pass does not animate a firing state.

Run `Slonk.Vessel.KlingonCruisers` to check the shoulder points, trailing edges and material assignments on the generated meshes. Verify the drive and impulse colors in a lit Unreal capture.

## R115 D’deridex proportions

Spawn `Dderidex` at 135300 cm with seed 66. Compare the [plan and side elevations](https://www.ex-astris-scientia.org/scans/shipcollection/dderidex-views.jpg) with the [studio and episode views](https://www.ex-astris-scientia.org/scans/romulans1.htm). Use the second [filming miniature](https://www.ex-astris-scientia.org/articles/warbird.htm) for the illuminated forehead. Width and height are approximately 63% and 27% of length. In profile, look for the narrow throat, descending beak and a long opening behind each engine.

The standard ship fits the shared command loft, stern and drives in separate vertex ranges. Keep the window meshes, hull fittings, flood targets and formation lights in the corresponding frames. The wing and its cover strips use the same span curve. See R118 for the later heavy warbird arch and command deck changes.

Run `Slonk.Vessel.RomulanHulls` for the envelope, prow, deck rows, fixture ranges and clearance through the central opening. Check both warbirds from the front, side and above using the same seed.

## R116 D’deridex interior surfaces and engines

Use seed 66 under fixed lighting, then inspect the stern and engine ends in flight. The [second filming miniature](https://www.ex-astris-scientia.org/articles/warbird.htm) guides the engine details. Compare the [aft view](https://www.ex-astris-scientia.org/articles/warbird/08-tinman-b.jpg), [side channel](https://www.ex-astris-scientia.org/articles/warbird/10-datasday-e-2.jpg) and [window and emitter layout](https://www.ex-astris-scientia.org/articles/warbird/14-faceoftheenemy-d.jpg).

The standard warbird adds thickness towards the inner surface where the arch permits. The housing, cover strips and shafts share the curved cross section. Keep the flight clearance box in Slonk.Vessel.RomulanHulls clear of every mesh, including luminous trim. The inner aft gallery uses the stern loft for its window positions.

The standard ship uses a brighter yellow-green emissive material on the engine ends and short side strips. Check the dark center louvers at close range. The R118 heavy warbird has segmented side grilles on four separate drives.

## R117 D’deridex angular detailing and distance rendering

Inspect seed 66 at a low forward quarter to see the ridge, brow plates and swept jaw. In profile, the long nacelle rails terminate in slanted apertures. Four additive engine halos use the existing thruster flare material. They follow the engine spacing and share the main glow component’s visibility during cloak and warp.

The standard warbird records the triangle ranges for its secondary feather sweeps. At a projected length below 20% of horizontal view width the hull renderer omits those ranges. Above 25% the full mesh returns. These thresholds use the first player's camera distance and field of view, so zoom can restore the detail. The underlying collision mesh, engine meshes and windows remain intact. R118 extends this filter to the heavy warbird.

Compare the hull component's GetRenderMesh triangle count with GetDynamicMesh while approaching and receding. The render count should drop in the far view and recover on approach. The source count should stay fixed. Run Slonk.Vessel.RomulanHulls to verify the range boundaries, central clearance, aft gallery and downturned tip.

## R118 Heavy warbird

Spawn `RomulanHeavyWarbird` with SizeCm 158000 and seed 66. This original command ship uses a wide, faceted flag bridge, gold-trimmed brow plates, paired communications arrays and two engine housings at each wingtip. Seed controls the wing span, armor courses and longitudinal stagger of the upper and lower drives. Inspect from the bow and side to see all four apertures and the clear passage between the wing roots.

Both large warbirds use the R117 render filter. The heavy retains the structural foil and broad armor courses at distance, dropping raised shafts and inner ribs. Run `Slonk.Vessel.RomulanHulls` for engine placement, clearance, light positions, window coverage, symmetry and detail ranges. Compare with a `Dderidex` using the same seed at 135300 cm.

## R119 Classic Romulan Bird-of-Prey

Spawn `RomulanBirdOfPrey` at SizeCm 13100 with seed 66. From the bow, check that the central disk sits below both nacelles. In plan, the engine bells end well forward of the concave trailing edge. The low aft angle in *Balance of Terror* shows the gap between the bells and tail particularly well. Check the swept fin from above and the spread bird from below.

Five inner and six outer feathers on each side use thin plates in the hull's accent material slots. The outer feathers and wing share a transform so the pattern follows changes in span and rise. Keep the central bird above the innermost feather layers to avoid coplanar surfaces. The small blue collectors use the glow mesh, separate from the amber running lights.

Run `Slonk.Vessel.RomulanHulls` to check the raised collector positions, feather coverage on both wings and aft extent. For visual comparison, use the [episode stills and illustrated views](https://www.ex-astris-scientia.org/scans/romulans1.htm). The drawings are a proportion guide. The episode frames are perspective views.

## R120 Classic hull finish

Use the R119 setup for a direct comparison. Look along the underside from aft to check the pale breast, three-part tail and two rows of shorter feathers over the primaries. The fan tapers from 3.6% of nominal length at the wing to 1.8% at the trailing corners (2.36 m at 131 m). The underside stays fixed so the markings meet across the bend. The Romulan hull test also checks the thickness and width of the trailing corners.

From above, the sixth hull material (slot 5) tints groups of existing disk faces without adding another surface. From behind, look for silver lips around dark exhaust cavities. The aft ends stay unlit. The forward collectors retain their separate blue emission.

## R121 · Romulan patrols

Launch with `-SlonkYard=Romulan -SlonkYardSeed=67` to place all three patrol classes at one aerie. Normal traffic keeps the configured ship count. At the default count of two, seeds 66, 67 and 68 select escort and scout, scout and Stormwing, and Stormwing and escort respectively. The rotation uses the station seed and preserves the existing traffic random stream. The ships start as undeclared contacts.

![Stormwing, scout and escort from the front quarter, aft quarter and above](media/romulan_patrols.jpg)

Each row is framed independently. The Stormwing has a forked stern with two splayed fins. The scout carries a single long survey wing with short drive pods drooping below the body. The escort has forward emitter fairings and two compact armor arches. The hull seed varies the Stormwing fin height and rake, the scout sweep and rise, and the escort's emitter reach and lower arch depth.

After building the editor, use `Automation RunTests Slonk.Vessel.AeriePatrol+Slonk.Vessel.ImperialYards+Slonk.Vessel.RomulanHulls+Slonk.Watch` in the Unreal console. The patrol test spawns the station and checks vessel classes, lengths and declaration status. The hull test checks emitter placement, fins, survey pod lights, symmetry, materials and repeatability.
