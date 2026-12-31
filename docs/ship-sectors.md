# Ship sectors

[Hull damage and repairs](hull-damage.md) · [Ship generation](vessel-generation.md) · [All guides](README.md)

## Target a system

1. Lock a generated ship. Open **Tactical** on the corner display and choose **Scan sectors**. Keep the target in the sensor cone until Science finishes.
2. Select a numbered sector or give an order such as **target sector three**. The large diamond marks the contact. The small brackets follow the selected equipment as the ship turns.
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

The first tuning uses 16% of maximum hull strength to disable one ordinary sector and 4.5% for each distributed Borg sector. Equipment condition follows registered fleet hulls through the existing damage save and yard repair system. Transient contacts use the lifetime of the actor. The Enterprise retains its existing player ship systems.

## How the layout works

[ShipSectors.cpp](../unreal/Source/Slonk/ShipSectors.cpp) uses the generated nacelle axes when available. Other placements use hull vertices nearest to class-specific or generic positions in the generated bounds. These are estimates, especially for unusual alien hulls. The six cube aim points project the R141 power feeds onto the collision box. There is no route through the recessed geometry. Stations and probes retain whole-object targeting.

Run `Slonk.Vessel.Sectors` to check Starfleet, Klingon, Romulan, Orion, Andorian, Vulcan, Tellarite, unknown and Borg targets. Check an unscanned lock, a completed scan, the tactical rows, rotation, intercepted damage, power loss and repair. For a visual check, use the four ships pictured above and watch the selected row as each beam hits.

### R142 Mac firing check

These are controlled UE 5.8 game runs. Targets were stationary with shields down, the scanner clock was advanced to complete the reading, and the camera switched to an external view. The player's weapons fired a phaser burst and one photon at each target. Each took 99 points of beam damage followed by 60 from the photon.

| Target | Selected equipment | After phasers | After photon | Hull remaining |
| --- | --- | ---: | ---: | ---: |
| Constitution | Port drive | 41% | 4% | 85% |
| K’t’inga | Disruptors | 43% | 9% | 85% |
| D’deridex | Shield grid | 83% | 73% | 96% |
| Borg cube | Port cutter | 63% | 41% | 97% |

Run `Slonk.Torpedo.SectorHoming` for a separate test against a rolling, crossing D7. It changes the gunner’s selected aim after launch and checks the impact on the original engine.
