# R129 · Hull breaches and field repairs

## Taking a hit

A shield intercept leaves the hull intact. When enough damage penetrates at one spot, the surface mark gains a mesh with broken outer sheets, deck edges, cross members, exposed conduits and service lights. A newly opened wound throws tumbling fragments with the ship’s velocity plus an outward impulse. Local secondary flashes follow the ship. They do no additional damage and never replay on load.

The opening is a visual cutaway above the existing surface. It does not carve through the collision mesh, connect exterior shots to interior rooms or simulate loss of atmosphere. Fragments are cosmetic and have short lifetimes.

![Shield and impact sequence](media/r129_impact.jpg)

## Field repairs

The fraction of the original damage repaired at each wound drives the visual stage. A new strike elsewhere cannot undo a repair. Repeated hits in the same spot can reopen a sealed patch.

| Restored at the wound | Visible work |
| --- | --- |
| Under 12% | Exposed frames and torn metal |
| 12–37% | Battens and partial cover with a gap over the internals |
| 37–76% | Mismatched metal sheets, dark backing, fasteners and hazard paint |
| 76–93.5% | Reinforced seams over the sealed patch |
| Above 93.5% | Refinished plating with residual staining until fully repaired |

![Field repairs](media/r129_repair.jpg)

The player’s engineering system still controls hull repair. Idle registered ships inside their home station’s harbour can restore 4% of maximum hull per simulated hour alongside the yard’s existing mission-condition repair.

## Save behaviour

The Fleet save carries flagship damage and individual records for registered Starfleet vessels. Geometry is reconstructed in ship space with a fixed seed. The saved fraction is independent of the mission simulator’s Condition. A fleet hull must match the record’s name, class, seed and size. Lost commissions keep their own history. Old records default to intact. Ambient ships without a matching persistent record and shuttles keep only live damage. A ship retains at most sixteen wounds.

![Enterprise-A repair](media/r129_enterprise.jpg)

## Verification

Two separate launches of Unreal 5.8 on Mac with Metal SM5 showed a blue ripple on the first phaser strike with no prior shield impacts. The editor now finishes loading the shield shader before it is needed. A first-run rectangular decal seen on the first capture was absent on the second after preparing the decal and cutaway materials at startup. These checks used fresh processes with the normal shader cache.

The movie uses the game actors in a controlled scene, scripted point damage and launched torpedoes. The test drove hull integrity in steps to inspect each repair phase. It did not time a yard visit or the crew's repair rate. Health and wound counts were checked against the 370 captured frames at 16 points. The 26.6-second review includes two half-speed replays.

The clean development editor build passed all 60 focused tests. The new repair test writes and reads a Fleet save in memory, restores a damaged vessel at a different position and rotation, and checks rebind, repair stages and removal. The registry test checks legacy defaults and separate flagship and retired-hull records. These tests left the user’s save slots alone. Full disk quit/relaunch, Windows and packaged builds remain untested.

The project’s strict C++ checks passed for all six changed translation units. Nine existing tests logged temporary-world cleanup warnings. The build reported the existing Assize.h CountBits deprecation. Offscreen runs with Python disabled logged AgentSkill and PythonTestRunner startup errors. The material commandlet ran separately with Python enabled and both capture runs finished without shader errors.
