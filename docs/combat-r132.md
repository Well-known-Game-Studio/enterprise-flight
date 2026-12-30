# R132 · Engineering damage and loss of containment

## What the player sees

A moving phaser now leaves a cut that follows the ship. Each emitter follows its own last penetrating contact. The next sample must arrive within 150 ms on the same hull with a compatible surface normal and a small step. A miss, a shield interception, a switch to another ship or a large aim jump breaks the link. A stationary beam still drills a local opening. A moving beam across a previously punctured area can leave both kinds of damage.

The continuous mark consists of short projectors with overlapping ends. Once a segment cools, irregular raised edges and interrupted crosspieces appear. Long cuts share the existing sixteen-wound budget with other marks. Very long passes or sustained bombardment can replace the oldest sections. Saved wounds include cut length, orientation and texture seed. Loading a damaged hull restores cold damage without replaying the impact.

Photon openings have a broader footprint, buckled plates, interrupted deck edges, emergency lights, cables, gas and longer-lived fire. At a given location, a stable local seed controls the texture, profile and distribution of fittings. This makes neighboring hits distinct and a saved wound repeatable. Returning to exactly the same coordinate and energy can reproduce a similar pattern. The cutaways are surface geometry and shading. They do not alter collision or expose a traversable interior.

The reference for exposed metal and localized lighting was the [ILM secondary-hull insert catalogued by Propstore](https://propstore.com/product/star-trek-ii-the-wrath-of-khan-1982/lot-338-screen-matched-light-up-battle-damaged-uss-enterprise-hull-insert-model-miniature/). The review footage uses the game's own Enterprise-A and generated hulls.

## Repair rules

Shipboard repairs normally stop at 95% hull integrity. A hit that leaves the hull above 95% does not take it down to that threshold. Crews can still finish plating a small wound. A crippled ship retains the previous 40% limit. A surface seal leaves temporary panels and a scorch border on deep damage until the damaged skin is replaced.

Use the existing resupply order within range of a live station and at low speed. Range and speed are rechecked against that same station throughout the job. Pulling away or losing the station interrupts service and preserves the patches. Only completion restores the player ship to 100%. The separate fleet yard path already requires a registered ship to be in its home harbour for physical hull repairs. There is no new docking minigame or change to the repair limits of individual subsystems.

## Catastrophic failure

A lethal direct phaser or photon path through a warp-capable generated Starfleet or Klingon ship's core volume can rupture containment. The volume uses a class-specific estimate in ship space. Generic damage and indirect splash do not trigger it automatically. Scripts can call `FailContainment()` on a generated starship. The controlled player ship retains its existing disabled-ship rules.

Secondary blasts travel from the damaged area toward engineering. Generated Miranda, Constitution refit and Excelsior ships can shed the struck side's nacelle and pylon during the death sequence. The renderer removes the recorded triangle ranges, and the final breakup excludes them to avoid duplicate pieces. Collision remains intact until the existing ship destruction step. The detached parts have no collision or gameplay damage.

A conventional blast expands to a nominal radius of 2.2 ship lengths. A containment failure instead uses a blue-white shell with a nominal radius of 4.6 lengths and a double front spreading in the ship's plane over 4.4 seconds. Those are visual dimensions. Nearby ships do not take additional damage from the effect.

## Review and verification

The offscreen game ran under Unreal Engine 5.8 on Mac with Metal SM5, a fixed 20 Hz simulation and extra directional lighting. The camera rig, scripted aiming, in-memory saves and accelerated repair rates were temporary. The review uses the destruction sequence from the first run and the revised hull shots from the second. The camera pulls back farther during the containment event to fit the expanding front.

- Three 0.65-second bursts each applied 19.5 damage through the phaser hit path. Three launched photons each applied 60 damage to a fresh hull. The same local targets were used for both runs. The controlled test resets the player hull between weapon types. The shots compare normal impact strengths, not equal energy.
- The overall comparison uses the same camera distance for both weapons. The closer inspection views use different distances to fit the different sizes. The game serialized the damage record in memory and reloaded it before inspection. This is a cold-state check, not a game restart.
- The sweep measured 76.76 metres along the hull in seven connected sections. An initial axis error caused perpendicular marks and was corrected before the final hull run.
- Accelerated crew repairs brought the Enterprise from 10% to 95%. The plates remained visible while resupplying. Completion at a live station returned the hull to 100% and cleared the marks.
- The first station automation test advanced the game in steps longer than the simulation clock allows. Stepping at 50 ms verified the field limit, interruption, completion and a minor breach at 98%. All 74 selected Unreal tests passed, including nine with existing temporary-world cleanup warnings. Eleven changed C++ translation units passed the Mac shadowing and narrowing checks. Windows, packaged builds and Metal SM6 remain untested here. The existing disabled-Python startup errors and CountBits deprecation remain.

The cold phaser openings still share a similar tilt in this sample. The photon silhouettes have more variety, but the repeating rows of lifted panels and the regular plate outlines are easy to spot at close range.

![Matched impacts](media/r132_impacts.jpg)

![Cold damage at closer range](media/r132_closeups.jpg)

![A sustained sweep](media/r132_sweep.jpg)

![Temporary plating and station service](media/r132_repairs.jpg)

![Two destruction sequences](media/r132_failure.jpg)
