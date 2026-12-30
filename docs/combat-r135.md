# R135 · Progressive hull breaches

A hit on an existing opening adds to its local energy. The surface and interior now change at three thresholds. The same weapon type still has to strike close enough to merge into the wound. Hull integrity alone does not determine what any individual opening looks like.

| Local energy after penetration | Visible damage |
| --- | --- |
| 8 for blasts or 12 for beams through 20 | Local puncture, mostly intact framing |
| 21 to 44 | Buckled girders and broken service lines |
| 45 to 79 | Receding partitions and lost sections of deck |
| 80 to 100 | A connected cavity spans several levels, with twisted stubs around the perimeter |

The effect caps energy at 100 per wound. Additional hits still apply gameplay damage. Crossing into either of the two highest bands during play can vent newly exposed compartments and eject another burst of debris. Reloading restores a cold wound from its existing record, with no new save fields.

![Four hits at the same point](media/r135_progression.jpg)

## Structure

Each floor keeps the ship-relative height and 3.05 m visual spacing introduced in R134. The frame mesh starts on that plane, then bends and twists the web and flanges separately from the surrounding structure. The clipped ends carry torn brackets and service lines. Each floor and side has a stable random stream, so a newly exposed floor does not reshuffle existing fittings.

The material samples four layers of walls, braces, cabinets and pipe runs. Ship coordinates control deck alignment. The aperture coordinates are stored separately in the mesh vertex colors so that the loss of internal partitions follows a common path through the layers. The physical ship and collision remain intact. A very shallow view can reveal the limits of the depth effect.

![R134 and R135 from the same camera](media/r135_comparison.jpg)

## Review footage

The fixed-camera sequence uses four test torpedoes with controlled damage of 15, 16, 29 and 40 at the same point. The test rig changes only the spawned test projectiles. Their total local energies are 15, 31, 60 and 100. Each close-up follows an in-memory save and reload so that fire and escaping gas do not obscure the damage.

A separate sequence repeats R134's three phaser bursts and three standard photon hits, starting each set with a clean hull. The review uses Unreal Engine 5.8 game mode on Mac with Metal SM5, a fixed 20 Hz simulation and two inspection lights. Dynamic GI, reflections and motion blur are disabled. The camera rig is outside the repository.

![Three paired impacts](media/r135_closeups.jpg)

Field work trims the twisted ends and covers the breach with weathered plates. The recording pauses accelerated repairs during the partial patch and then shows the 95% field limit and completion of station service.

![Repairs and station service](media/r135_repairs.jpg)

After the standard photon threshold the opening grows mostly along the flank. The decal narrows vertically and accounts for its aspect ratio when projecting the incoming ray. That keeps the soot from stopping abruptly where the hull curves away. The four-hit segment is from the final capture. The regular-yield matched shots and repairs use the preceding capture, with all wounds at or below 60 energy.

## Checks

The regular editor rebuilt after removing the temporary inspection cameras. All 76 selected tests passed, including breach progression, cold restore, deck alignment, repair persistence and station service. Nine reported temporary-world teardown warnings. Eleven translation units passed the stricter Mac checks. No damage-material compilation errors appeared. The build retained a CountBits deprecation warning and the capture log contained Python toolset startup errors. The first automation launch logged an engine Dataflow date-initialization error that did not recur in the final run.

This is an exterior effect. The rooms do not represent navigable compartments. Windows, SM6, packaged builds and fleet-scale performance were not tested in this pass.
