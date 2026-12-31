# Ship sectors

[Hull damage and repairs](hull-damage.md) · [Ship generation](vessel-generation.md) · [All guides](README.md)

## Target a system

1. Lock a generated ship. Open **Tactical** on the corner display and choose **Scan sectors**. Keep the target in the sensor cone until Science finishes.
2. Click a numbered marker on the schematic, choose the matching row or give an order such as **target sector three**. The large diamond marks the contact. The small brackets follow the selected equipment as the ship turns.
3. Fire when the sector faces you. Hull geometry can intercept a shot aimed at equipment on the far side. Phasers track the current aim point. A homing photon keeps the selection made at launch.
4. Read live integrity on the Tactical tab. The science report shows the readings at the time of the scan. Scan again to refresh the report without earning more points.
5. Choose **Center mass** or give the order **target center mass** to keep the ship locked and clear the subsystem aim. **Release** drops the lock.

The scan belongs to the observing ship and the specific target actor and layout. A different contact with the same name needs its own scan. A cloaked contact that has degraded to a bearing cannot be targeted. A fresh scan is needed after reloading the game.

![Phaser fire on four generated ship sectors in Unreal](media/r142_targets.jpg)

## What a hit changes

Shields absorb damage first. Only penetrating point hits and explosions can wound equipment. The nearest sector within its damage radius takes the hit, even if the captain selected another sector. Hits outside those regions still count against the hull. Sector loss never adds a second charge to hull damage.

| Equipment | Effect |
| --- | --- |
| Drives and coils | Reduces acceleration under normal flight and combat helm control. Two equal drives share the load. The stronger of sector loss and existing engine circuit damage applies. |
| Weapons and disruptors | Lowers beam and torpedo damage. A disabled battery stops new fire. |
| Shield grid | Reduces shield recharge after the normal delay. Stored shield charge remains available. |
| Borg cube | Two drive feeds share propulsion and four weapons feeds share firepower. The systems regenerate over 90 seconds from zero after eight quiet seconds. The hull stays damaged. |

A local breaker trips below 15% integrity. A site at 10% still has repairable hardware, but supplies no power. An ordinary sector takes 16% of the ship’s maximum hull strength in penetrating damage to reach zero integrity. A Borg feed takes 4.5%. Equipment condition follows registered fleet hulls through the existing damage save and yard repair system. Transient contacts use the lifetime of the actor. The Enterprise retains its existing player ship systems.

## Reading the schematic

The top view points forward to the right. The orange border follows the selected sector. Hover over a number to preview its name and status. Blue markers are healthy, amber indicates damage and red indicates a tripped breaker. The short bar under each number shows available power.

The cube has six independently selectable faces. Each pair shares an axis. The negative face is above its positive counterpart. The marker follows the generated chamber feed on that face. A far-side lock is possible, so check your firing angle first.

## What you see outside

Damage dims nearby banks of lights. As service fails, some existing illuminated fixtures pulse amber on reserve power. The Borg restore their circuits in green waves. Further hits interrupt regeneration and restart the eight-second delay. Repaired systems return to their normal lighting, subject to any separate hull scar outages.

[The power shader](../tools/ship_materials/sector_power.hlsl) receives six ship-local positions, inverse falloff distances and loss fractions from the vessel. Negative loss signals active regeneration. The material uses game time for pulsing. Run [sector_power.py](../tools/ship_materials/sector_power.py) with the Unreal Python commandlet after rebuilding the ship materials to refresh these inputs.

## How the layout works

[ShipSectors.cpp](../unreal/Source/Slonk/ShipSectors.cpp) uses the generated nacelle axes when available. The Klingon muzzle sits below the command pod. Romulan escorts use an outboard fairing and Orion raiders use a swivel mount above the wing. Andorian pods follow the selected wing kit, Vulcan coils target the fixed ring supports and Tellarite drives use the lateral thrust pods. Placement snaps local reference points to the generated hull. Unknown civilizations fall back to positions in their generated bounds. These are estimates, especially for unusual alien hulls. The six cube aim points project the R141 power feeds onto the collision box. There is no route through the recessed geometry. Stations and probes retain whole-object targeting.

[The tactical display](../unreal/Source/Slonk/SectorSchematic.cpp) rasterizes the generated hull mesh once per observed layout. Moving trim and other cosmetic components are omitted. A change of target or layout invalidates the old selection. The numbered rows, schematic and spoken commands all use the same order checks.

Run `Slonk.Vessel.Sectors` to check Starfleet, Klingon, Romulan, Orion, Andorian, Vulcan, Tellarite, unknown and Borg targets. Check an unscanned lock, a completed scan, the tactical rows, rotation, intercepted damage, power loss and repair. For a visual check, use the four ships pictured above and watch the selected row as each beam hits.

### R143 Mac flight check

![Four surveyed targets in the tactical display](media/r143_schematics.jpg)

With stationary targets and shields down, simulated mouse clicks selected the Constitution’s port drive, K’t’inga’s disruptors, D’deridex’s shield grid and cube’s port cutter. The selected aim matched the intended point on all four ships. One phaser burst and photon tripped the first two breakers. The other ships took an additional test hit at the selected point to demonstrate a failure. The demonstration accelerated the scanner and the cube’s repair clock.

![A Borg feed darkens, regenerates and comes back online](media/r143_recovery.jpg)

The cutter returned to full output with the hull still at 5,719 of 6,000. The automated sector test also checks that a fresh hit delays recovery, a shielded hit preserves the repair already completed, and a repaired sector clears its material fault.

### R142 Mac firing check

These are controlled UE 5.8 game runs. Targets were stationary with shields down, the scanner clock was advanced to complete the reading, and the camera switched to an external view. The player's weapons fired a phaser burst and one photon at each target. Each took 99 points of beam damage followed by 60 from the photon.

| Target | Selected equipment | After phasers | After photon | Hull remaining |
| --- | --- | ---: | ---: | ---: |
| Constitution | Port drive | 41% | 4% | 85% |
| K’t’inga | Disruptors | 43% | 9% | 85% |
| D’deridex | Shield grid | 83% | 73% | 96% |
| Borg cube | Port cutter | 63% | 41% | 97% |

Run `Slonk.Torpedo.SectorHoming` for a separate test against a rolling, crossing D7. It changes the gunner’s selected aim after launch and checks the impact on the original engine.
