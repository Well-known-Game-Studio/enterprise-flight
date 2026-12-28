# Vessel generation

## What a design controls

The fleet and the renderer share the class resolution in `VesselDesign.cpp`. The registry uses the full USS name as its legacy lookup key. A deterministic choice supplies a hull for an unassigned name, including numeric successors. The stock assignments for named Mirandas, Excelsiors and the listed refit cruisers remain explicit. Saved class takes priority for a surviving ship. The first binding of an old fleet entry supplies its missing hull seed and length. The crew seed stays separate. A lost record is retired by the existing fleet system.

Ship class and station style are available before deferred mesh creation. Auto resolution consumes the same initial random draw when building as it does when queried. Hull construction should not advance the shared traffic stream. The two reserved draws in the patrol spawner keep subsequent traffic placements stable.

A saved design currently holds class, seed, length and a version marker. The save lookup still depends on names. A true persistent ID, rename migration, separate owner and builder IDs, a civilization-wide style record and compatibility dispatch for future recipe versions remain to be implemented. A reused name can currently produce the same physical design. Changing seeds for a lost ship must never transfer its personnel or its loss history.

## Encounter geometry

The civilian builder attaches 3–6 paired cargo modules to a backbone with a raised command section, drive cradles and loading clamps. The visitor builder samples a radial arrangement of 3–6 arches around a spindle. Both have explicit lamps and three material slots on the hull. Each glow mesh uses one slot. The two encounter classes are excluded from fleet registration and loss accounting. Scanner readouts use the encounter type and withhold the roster discovery on an unidentified contact.

These are initial designs. The cargo is fixed geometry. It does not yet detach or represent actual inventory. The visitor represents one design family. Other known factions and culture-specific unknown builders are future work.

## Geometry contracts

- Local units are centimeters with the bow along +X and dorsal along +Z for conventional vessels.
- Pole-to-pole profiles use the welded path generator. Annular profiles continue to use a closed polygon.
- Measure hull and glow vertices before moving the geometry into game components. Keep the previous nominal sphere as a floor, expand it for protruding spires and corners, and derive shield extent from the resulting radius. This radius is conservative. It is not a docking corridor or a replacement for collision.
- The Borg cube remains an expensive special case. Profile its bounds pass on hardware before optimizing it.
- Frame timing and packaged rendering require measurements separate from the geometry tests.

## Spacedock entrances

The three entrances face 60, 180 and 300 degrees in station space. In each port frame X points out, Y follows the paired sliding doors and Z points up the shaft. Multiply coordinates by the diameter and apply the station transform. At a 5.5 km base, the opening between the posts is about 655 m wide and the sill clearance is 319 m high. The approach centreline runs from (0.84, 0, 0.29) to (0.36, 0, 0.29). Follow the paired floor and ceiling lights and stop before the service gantries.

Approach slowly. The doors take six simulation seconds to open. Station rotation pauses during approach and while any door is moving or open. Each doorway senses ships independently, including unpiloted shuttles. Its wider threshold keeps the panels open for an off-centre ship, with an eight-second hold after departure and an eight-second closing cycle. A ship returning mid-cycle reverses the panels. The sensors test actor origins and assume normal docking speeds. They do not predict warp-speed crossings or arbitrate competing traffic. Proximity resupply is unchanged.

## Next experiments

1. Add explicit design, role and hardpoint records for Starfleet yards. Preserve connection transforms through refits. Test side, underside and distant silhouettes before detailing the nacelles.
2. Add approach reservations and autopilot braking based on ship bounds and closing speed. Test concurrent arrivals and departures.
3. Compare generated mesh strips with instanced static parts for repeated clamps, plates and light housings. Batch only identical material and collision sets. Measure generation time, draw calls and memory across a 1, 10 and 50 vessel scene before choosing. See Epic's [instanced static mesh guide](https://dev.epicgames.com/documentation/unreal-engine/instanced-static-mesh-component-in-unreal-engine).
4. Give each shipyard its own silhouette rules. Start with Klingon and Romulan contrasts, then test Orion traders and Andorian escorts. Use a persistent civilization seed to correlate unknown ships with their orbital facilities.

## Reproduce the checks

Build SlonkEditor and run `tools/run_tests.sh 'Slonk.Vessel+Slonk.Fleet+Slonk.Frontier+Slonk.Missions'`. The vessel tests cover stock assignments, legacy classes, saved recipes, numbered names, deterministic parameters, sampled mesh geometry, slots and caps. Gameplay tests do not validate a complete legacy save migration or a packaged game.
