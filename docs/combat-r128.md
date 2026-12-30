# R128 · Shield hits, explosions and hull damage

## Impact placement

The shared impact code intersects the incoming beam with the shield ellipsoid in mesh space. Generated starships now use their hull and luminous vertices to fit the shield height. Stations retain their original coverage. A held beam moves its current contact as the aim shifts. Only absorbed damage produces a shield flare.

A direct torpedo hit follows the projectile heading for visual placement. Nearby ships receiving splash damage still use the radial direction. The explosion uses the shield state immediately before damage. Gameplay continues to use the original collision point, damage radius and falloff. The projectile still flies to its original fuse or collision trigger, so interception is visual.

![Shield and hull contacts](media/r128_impacts.jpg)

## Hull response

Point damage burns an elongated scar. Radial damage leaves a wider cracked crater. A trace against the struck ship's mesh locates the surface, including when the player's flight box reported the original hit. The game creates a decal only for a valid contact with damage through the shields. A held beam grows one nearby wound, with a normal check to keep opposite faces separate. The oldest mark is retired when the ship exceeds 16 simultaneous impacts.

The hot rim fades with time. Cold damage follows the ship until repairs reduce the missing hull points. Returning to full health removes the decals and restores the original ground decal setting. During damage, the affected hull can receive other decals that overlap it. The marks hide with the ship's hull and during a cloak.

![Cooling and repair](media/r128_repairs.jpg)

The marks are transient and ship-local. They do not survive save and reload or actor replacement. They represent surface damage and leave collision, hull topology, compartments and atmosphere unchanged.

## Unreal inspection

The temporary test camera rendered the actual game actors in a controlled scene on Mac at 1152 × 648 and 20 fixed steps per second. The sequence uses a generated Miranda and the player Enterprise-A, a scripted phaser burst through the point-damage path and launched photon torpedoes. The inspection script toggled the Miranda's shields between the two bursts and restored hull points directly to demonstrate repair. It did not time a crew repair or dockyard visit.

![Player ship](media/r128_player.jpg)

The reproducible material source lives in `tools/ship_materials/combat.py`. Run it through the Unreal editor Python commandlet with the project closed to regenerate the four material assets. The noise and color fields are procedural. The blast uses an emissive shell and core with a camera-facing shock front and streaks.

## Verification

Mac Development editor build, UE 5.8 with Metal SM5. The focused run passed 50 of 50 tests across combat, vessels, conduct, torpedoes, watch and systems. Both new tests passed without warnings. Nine other tests logged warnings from actor cleanup in temporary worlds. The build also reported a CountBits deprecation in Assize.h. The project’s strict C++ check passed on 12 translation units. Windows and packaged builds remain untested.

The offscreen game log includes Python plugin startup errors for AgentSkill and PythonTestRunner with Python disabled. The material generator ran separately with Python enabled. The four saved material assets contain the expected shader source.

The displayed capture warmed the shield material with three contacts before recording. On a fresh editor launch the phaser ripple was absent on the first burst even though the shield was active and the hit was absorbed. The later torpedo ripple and both contacts in the warmed run were visible. First-use rendering remains a follow-up. The inspection camera and warm-up are excluded from game code.
