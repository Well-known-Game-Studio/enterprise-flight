# Hull damage and repairs

[Back to the ship](the-ship.md#where-a-hit-lands) · [All guides](README.md)

After a fight, take a look along the engineering hull. A phaser can draw a scorched line across several panels. A photon torpedo can open a much wider breach. Once the fire goes out, you can still see which decks took the hit and where the crew has been working.

![Photon hits on the engineering hull, exposed structure, temporary plates and the restored hull](media/clips/damage.webp)

The clip uses live impacts, a close look at the saved damage and accelerated repairs. In play, the crew needs time and spare parts.

See [ship sectors](ship-sectors.md) for how to scan another ship and aim for a drive, battery or shield grid.

## What to do under fire

- **Turn a stronger shield toward the attacker.** The four facings carry their own charge. A hit stopped by a shield leaves a ripple on that facing. Only damage that gets through can mark the hull.
- **Watch where the next shot lands.** Another hit of the same kind close to an existing wound can tear it open further. The local damage determines what you see there. Two ships with the same overall hull integrity can look quite different.
- **Check engineering.** A hit to a drive can darken the grille and cost acceleration on ships with mapped engines. The lights in nearby compartments can go out. Fire subsides on its own, so a dark opening can still need repair.

The Enterprise also tracks [which compartment was struck](the-ship.md#where-a-hit-lands). The exterior cutaway gives a sense of the damage. Its visible rooms are generated scenery and do not provide a passage into the playable interior.

## Reading a breach

![Four successive hits on the same part of the engineering hull](media/r135_progression.jpg)

The four views show a puncture, buckled framing, lost sections of deck and finally several decks opened into a single cavity. A fresh rupture can throw fragments, vent gas and expose arcing cables. The deck lines stay level with the ship even when the tear runs diagonally.

### Different hulls

![A Miranda, Excelsior, K’t’inga and D’deridex shown at three distances after a hit](media/r136_fleet.jpg)

In this Unreal comparison each ship took one scripted blast with the same penetrating energy. The size of the mark scales with the ship up to a cap. The camera moves closer across each row. The ships were stationary with shields down and additional lighting for inspection.

## Containment failure

![Secondary explosions reach the core of a generated ship](media/clips/containment.webp)

On supported generated Starfleet and Klingon designs, a lethal direct hit through the estimated warp core can cause a containment failure. A chain of blasts leads into a much larger blue-white flash and an expanding double front. The front is visual and deals no extra damage. The player ship keeps its [disabled ship rules](the-ship.md#losing).

## Getting the hull back

| Where | What to expect |
| --- | --- |
| Under way | Give the chief time and parts. Frames and temporary sheets appear over the gap. Repairs normally stop at 95% integrity, or 40% while crippled. Minor hits above the limit can still be patched. |
| Alongside a station | Come to all stop within 50 km. Choose **Resupply** on the engineering or sickbay board, or enter `ship order resupply`. Stay there until the crew finishes, normally 45 seconds or three times as long when crippled. |
| After service | At 100% the temporary plates and scorch marks disappear. Pulling away early interrupts the job and leaves the patches in place. |

![An open breach, the first sheets, a sealed field patch and the finish after station service](media/r135_repairs.jpg)

Idle registered ships can recover up to four percent of their maximum hull per simulated hour in harbour or within 200 km of their home station, including ordinary patrol stations. The ship must be out of combat and warp. Unloaded ships on idle home duty receive the same service on their saved damage.

## How the game keeps track

The impact code traces against the struck ship’s own surface. Consecutive contacts from a moving phaser can form a continuous cut. A miss, shield interception or change of target breaks the line. The renderer builds torn edges, frames and plates over the surface and gives the interior depth through layered materials. Collision geometry stays intact. At grazing angles the illusion of depth can flatten.

The fleet save keeps up to 16 wounds per ship in local coordinates, together with hull integrity, repair progress, flagship subsystem health and disabled state. At the limit, lighter wounds make way first while the strongest hit on each drive stays in place. The flagship and matching registered Starfleet ships retain them across sessions. Name, class, seed and length protect a replacement ship from inheriting the old hull’s scars. Reloading rebuilds the structure without replaying the explosion. Ambient vessels without a matching record keep their damage for the current session.

For implementation details see [impact placement](combat-r128.md), [saving and restoring wounds](combat-r130.md), [drive damage and breakup](combat-r131.md), [phaser sweeps and containment failure](combat-r132.md) and [progressive breaches](combat-r135.md).
