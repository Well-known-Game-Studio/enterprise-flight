# Ship sectors

[Hull damage and repairs](hull-damage.md) · [Ship generation](vessel-generation.md) · [All guides](README.md)

## Target a system

1. Lock a generated ship. Open **Tactical** on the corner display and choose **Scan sectors**. Keep the target in the sensor cone until Science finishes.
2. Click a numbered marker on the schematic, choose the matching row or give an order such as **target sector three**. The large diamond marks the contact. The small brackets follow the selected equipment as the ship turns.
3. Fire when the sector faces you. Hull geometry can intercept a shot aimed at equipment on the far side. Phasers track the current aim point. A homing photon keeps the selection made at launch.
4. Read live output on the Tactical tab. The science report shows the readings at the time of the scan. Scan again to refresh the report without earning more points.
5. Choose **Center mass** or give the order **target center mass** to keep the ship locked and clear the subsystem aim. **Release** drops the lock.

### By name

Say what you want hit and leave the numbers to the bridge: **target her port nacelle**, **aim for her engines**, **target the Hood’s starboard engine**, **lock phasers on her weapons**. The parts are engines (or nacelles, drives, coils), phasers (or disruptors, banks, cutters), torpedo tubes (or launchers), shields (or shield generators) and weapons, which is whichever bank or tube is nearest. A side is optional: port, starboard, forward, aft, upper or lower.

- **Without a side** the bridge picks the one nearest to us that still works, and one that has power before one that has none. When it goes out the aim shifts to the next, and you hear about it: “Her port drive is out. Shifting to the starboard drive.” With a side, or a sector you picked yourself, the aim stays where you put it.
- **Before a scan** the bridge scans her first and aims as soon as the scan is done. The part you asked for is on the display until then. If the ship is outside the sensor cone you are asked to bring her ahead. If the scan is lost, so is the aim, and you are told.
- **To fire at a part** say **fire on her port nacelle**, **fire a torpedo at her engines**, **take out her weapons**, or **target her port nacelle and fire**. On a ship that has not been scanned nobody fires: the bridge scans her, aims, and holds fire until you give the order again.
- **“Take out the engines”**, **“disable shields”** and **“disable the ship’s weapons”** are asked for again, because they could be about our own. Say “her”, or whose they are.
- **By voice**, name another ship when you aim (“target the Hood’s engines”), and fire on “her”. The ear does not listen for a name in “fire on the Hood’s engines”, so that a name heard wrongly never gets a shot. Typed, both work.

The Tactical tab on the corner display has a line for this. It says **Scan sectors** before a scan and shows the progress during one. After it, the line names the part we aim at and how well that still works. Click it to aim at the middle of the ship again.

![The Tactical tab before a scan, during one that was asked for with “fire on her port nacelle”, and firing at the port drive](media/aim_by_name.jpg)

### What stays valid

The scan belongs to the observing ship and the specific target actor and layout. A different contact with the same name needs its own scan. A cloaked contact that has degraded to a bearing cannot be targeted. A fresh scan is needed after reloading the game. Switching contacts clears sector aim immediately. If you switch back to a ship you already scanned, you can select another sector without scanning again.

![Generated ships in plan and side elevation](media/r144_views.jpg)

## What a hit changes

Shields absorb damage first. Only penetrating point hits and explosions can wound equipment. The nearest sector within its damage radius takes the hit, even if the captain selected another sector. Hits outside those regions still count against the hull. Sector loss never adds a second charge to hull damage.

| Equipment | Effect |
| --- | --- |
| Drives and coils | Reduces acceleration under normal flight and combat helm control. Two equal drives share the load. The stronger of sector loss and existing engine circuit damage applies. With both offline a ship has a tenth of its thrust, from its thrusters, and does not go to warp by itself. A visitor in that state stays until you leave. (A companion or a ship under fleet orders still goes where it is sent.) A Borg cube without power feeds stops. |
| Port and starboard banks | Both banks contribute to a forward burst. If one fails, the surviving bank fires at half the combined output. A broadside uses only the bank on the facing side. |
| Fore tube | Reduces the damage of new torpedoes. An offline tube prevents launches. Photons already in flight continue on their previous course. |
| Shield grid | Reduces shield recharge after the normal delay. Stored shield charge remains available. |
| Borg cube | Two drive feeds share propulsion. The two cutters and two launchers have separate pools of firepower. The systems regenerate over 90 seconds from zero after eight quiet seconds. The hull stays damaged. |

A local breaker trips below 15% integrity. A site at 10% still has repairable hardware, but supplies no power. An ordinary sector takes 16% of the ship’s maximum hull strength in penetrating damage to reach zero integrity. A Borg feed takes 4.5%. Equipment condition follows registered fleet hulls through the existing damage save and yard repair system. Transient contacts use the lifetime of the actor. The Enterprise retains its existing player ship systems.

A captain knows what is left. A ship with nothing fit to fire for six seconds stops fighting and runs for it, whatever is left of its hull. If its drives are gone as well it surrenders, unless it belongs to people who never do, such as the Klingons. Six seconds is longer than an emergency power transfer takes, so a bank that is only waiting for power does not end a fight. A new attacker does not make a captain forget what has been lost, and a ship running from you does not turn back because one of your companions hits it. A Starfleet ship with nothing to fire does not come when you call, and a companion in that state leaves you to be repaired.

## Reading the schematic

Equipment follows the actual combat loadout. A beam-only vessel has no tube marker. An unarmed transport keeps its propulsion and shield targets. Use the numbers shown on the current ship.

Select **Plan** for a dorsal projection or **Side** for an elevation. Both point forward to the right. The selector keeps the current equipment lock. The upper row of the side view carries port hardware and the shield grid. The lower row carries starboard hardware and the fore tube. Follow the fine leader lines to the actual locations.

The orange border follows the selected sector. Hover over a number to preview its name and status. Blue markers are healthy, amber indicates reduced output and red indicates a loss of power. The short bar under each number shows available power.

The cube has six independently selectable faces. Each pair shares an axis. The negative face is above its positive counterpart. The marker follows the generated chamber feed on that face. A far-side lock is possible, so check your firing angle first.

## Following a power failure

On a conventional ship, each drive also feeds its own beam bank. Both drives feed the shield grid and torpedo tube. A converter can maintain full service down to 50% drive integrity. Below that, the schematic traces affected circuits from source to consumer. A moving amber pulse marks reduced service and a red line marks a blackout.

- **One drive lost** drains the local bank in up to 0.8 seconds. The opposite bank initially stays at full power if its drive is healthy. The shared launcher output and shield recharge settle at 60%.
- **Crossfeed** begins after four continuous seconds with one drive offline and the opposite converter at full capacity. A turquoise line runs from the donor to the stranded beam bank. The healthy bank gives up at most 35 percentage points of supply. With two intact banks the split settles at 35% and 65%. This recovers a weak broadside on the failed side while keeping total forward output at half strength. A damaged receiver draws only what it can use.
- **Both drives lost** drain the shared reserves in just over two seconds from a full charge. Stored shields still absorb hits.
- **No feed** means an intact component has lost its supply. **Offline** means its own breaker tripped. Restoring the upstream drive recovers only as much output as the component’s physical condition allows.
- **Borg redundancy** lets either drive maintain up to 80% service to both cutters and both launchers.

The fleet saves physical damage once per site and reconstructs the power network on load. The four-second isolation period starts again on load. Fixing the failed drive, tripping the receiving bank or dropping the donor below half integrity ends crossfeed. Old saves with a single Weapons or Disruptors entry apply that condition to both beam banks and the fore tube.

![Power loss on a Constitution-class ship](media/r144_power.jpg)

![Emergency transfer and return to local power](media/r145_crossfeed.jpg)

## What you see outside

The first hit that trips a local breaker triggers a short chain of secondary explosions. Drives vent three times in blue, progressing along the pod where the generator supplies a nacelle axis. Other equipment flashes twice in amber. These effects follow the ship and add no damage. Further hits on a tripped breaker and loading a damaged ship leave the sequence dormant.

Damage dims nearby banks of lights. As service fails, some existing illuminated fixtures pulse amber on reserve power. The Borg restore their circuits in green waves. Further hits interrupt regeneration and restart the eight-second delay. Repaired systems return to their normal lighting, subject to any separate hull scar outages.

[The power shader](../tools/ship_materials/sector_power.hlsl) receives six ship-local positions, inverse falloff distances and loss fractions from the vessel. Negative loss signals active regeneration. The material uses game time for pulsing. Run [sector_power.py](../tools/ship_materials/sector_power.py) with the Unreal Python commandlet after rebuilding the ship materials to refresh these inputs.

On a ship with explicit drive geometry, individual sections of the damaged grille drop out. Brief blue arcs move along the failing coils. Run [repair_effects.py](../tools/ship_materials/repair_effects.py) with the Unreal Python commandlet to rebuild these two luminous materials and the breach metal.

## Watching repairs

At a friendly home yard, eligible live fleet ships regain up to four percentage points of hull per fleet hour. Tactical briefly shows **Yard** and the current hull percentage. Each step restores the same fraction of missing equipment integrity as it restores of missing hull. Power returns when the repaired hardware can carry it.

As plates cover a deep wound, blue weld points trace their edges and fade to amber. Restored saves start with cold plates. At-sea patches remain visible until full repairs. A ship that regenerates systems still needs hull work.

![Nacelle damage and staged yard repairs](media/r145_repairs.jpg)

## How the layout works

[ShipSectors.cpp](../unreal/Source/Slonk/ShipSectors.cpp) uses the generated nacelle axes when available. The Klingon muzzle sits below the command pod. Romulan escorts use an outboard fairing and Orion raiders use a swivel mount above the wing. Andorian pods follow the selected wing kit, Vulcan coils target the fixed ring supports and Tellarite drives use the lateral thrust pods. Placement snaps local reference points to the generated hull. Unknown civilizations fall back to positions in their generated bounds. These are estimates, especially for unusual alien hulls. The six cube aim points project the R141 power feeds onto the collision box. There is no route through the recessed geometry. Stations and probes retain whole-object targeting.

[The tactical display](../unreal/Source/Slonk/SectorSchematic.cpp) rasterizes the generated hull mesh once per view of the current layout. Moving trim and other cosmetic components are omitted. A change of target or layout invalidates the old selection. The numbered rows, schematic and spoken commands all use the same order checks.

`Slonk.Mind.Spent` and `Slonk.Conduct.Disabled` check what captains and visitors do without weapons or drives, thrust, shield recharge and the damage a fleet ship keeps. `Slonk.Vessel.WindowsFaceOut` checks that no flat window faces into the hull or stands clear of it.

Run `Slonk.Vessel.Sectors` to check Starfleet, Klingon, Romulan, Orion, Andorian, Vulcan, Tellarite, unknown and Borg targets. Check an unscanned lock, a completed scan, the tactical rows, rotation, intercepted damage, power loss and repair. For a visual check, use the four ships pictured above and watch the selected row as each beam hits.

### R145 Mac flight check

In Unreal 5.8 on Mac with Metal SM5, a phaser burst and a photon struck each stationary ship with shields down. A simulated click selected the sector. The scan was accelerated. The Constitution lost 159 hull points, ending at 881 of 1,040. Its secondary explosions caused no further loss. The K’t’inga lost the fore launcher while both beam banks stayed at full power.

For the repair check, the test called the [live yard service step](../unreal/Source/Slonk/SectorFailures.cpp) four times at short intervals. The [fleet simulation](../unreal/Source/Slonk/Fleet.cpp) normally checks location and orders once per fleet hour. This capture tests the repair sequence separately from the trip to a station.

| Constitution | Port drive | Port bank | Starboard bank | Fore tube and shield recharge |
| --- | --- | --- | --- | --- |
| Reserves drained | Offline | No feed | 100% | 60% |
| Emergency transfer | Offline | 35% | 65% | 60% |
| First yard step | 29% | 59% | 100% | 95% |
| Second yard step | 54% | 100% | 100% | 100% |
| Third yard step | 79% | 100% | 100% | 100% |
| Final yard step | 100% | 100% | 100% | 100% |

### R144 Mac flight check

Switch views before and after a click and check that the same point stays selected. The review flight used a fixed camera rig and stationary targets with shields lowered. The scanner clock and Borg regeneration were accelerated. Extra point hits simulated the second drive failure and completed the warbird and cube failures.

| Contact | Equipment targeted | Result |
| --- | --- | --- |
| Constitution | Port drive, then starboard drive | Port beam bank loses power first. The starboard bank remains available until the second drive fails. |
| K’t’inga | Fore tube | Tube offline with both beam banks available. |
| D’deridex | Port bank | Half forward beam output, full launcher output. |
| Cube | Port cutter | The other cutter and both launchers stay in service during regeneration. |

Run `Slonk.Conduct.IndependentBanks` for two D7 encounters. The test observes the beam and photon actors the ship fires with each weapon type disabled in turn.

### R143 Mac flight check

![Four surveyed targets in the tactical display](media/r143_schematics.jpg)

With stationary targets and shields down, simulated mouse clicks selected the Constitution’s port drive, K’t’inga’s disruptors, D’deridex’s shield grid and cube’s port cutter. The selected aim matched the intended point on all four ships. One phaser burst and photon tripped the first two breakers. The other ships took an additional test hit at the selected point to demonstrate a failure. The demonstration accelerated the scanner and the cube’s repair clock.

![A Borg feed darkens, regenerates and comes back online](media/r143_recovery.jpg)

The cutter returned to full output with the hull still at 5,719 of 6,000. The automated sector test also checks that a fresh hit delays recovery, a shielded hit preserves the repair already completed, and a repaired sector clears its material fault.

### R142 Mac firing check

![Historical phaser fire on four generated ship sectors in Unreal](media/r142_targets.jpg)

These are controlled UE 5.8 game runs. Targets were stationary with shields down, the scanner clock was advanced to complete the reading, and the camera switched to an external view. The player's weapons fired a phaser burst and one photon at each target. Each took 99 points of beam damage followed by 60 from the photon.

| Target | Selected equipment | After phasers | After photon | Hull remaining |
| --- | --- | ---: | ---: | ---: |
| Constitution | Port drive | 41% | 4% | 85% |
| K’t’inga | Disruptors | 43% | 9% | 85% |
| D’deridex | Shield grid | 83% | 73% | 96% |
| Borg cube | Port cutter | 63% | 41% | 97% |

Run `Slonk.Torpedo.SectorHoming` for a separate test against a rolling, crossing D7. It changes the gunner’s selected aim after launch and checks the impact on the original engine.
