# R131 · Power loss and hull breakup

A deep hit starts a short pressure discharge and a longer plasma leak. The fire cools over 16 seconds or goes out when the first repair plate goes on. A cold breach can still disrupt a drive or darken nearby windows. Rebuilding a ship from its fleet record reuses the wound position, coverage and severity. It does not replay fire, venting or explosions.

## Flight and lighting

- Miranda, Constitution refit, Excelsior, D7, K’t’inga and the Klingon flagship record the axes of their actual engines while building each seeded hull. The imported Enterprise uses two fixed volumes in pawn coordinates. Other hulls can lose local lighting without a drive penalty.
- Each damaged engine on a paired installation can cost up to 45% of available acceleration. Repeated hits on the same engine count once. A brief restart brings back both grille light and thrust. Two failed engines still leave enough control to move. This affects sublight acceleration. Existing warp, collision avoidance and player braking controls stay in place.
- Four local masks control emissive materials on each ship. Drives have priority, followed by the most severe open compartments. Other scars keep their physical detail. The masks leave reflected light, separate navigation lamps and exterior floodlights alone.
- Power follows the existing ship damage components in the standalone game. There is no new save format. Only ships with a persistent record retain damage between sessions. The current implementation does not simulate these components on a dedicated server.

## Final destruction

Secondary blasts sample the generated hull. Power cuts out 45% of the way into the existing death sequence. A recently rendered procedural ship can split into up to twelve sections that keep the original triangular surfaces and material assignments. The cuts have open edges. These pieces tumble for six to nine seconds without collision or salvage. The ordinary fragment cloud remains available for distant ships, meshes over 180,000 triangles and other vessel types.

## Rebuilding the materials

Run `tools/ship_materials/combat.py` in the Unreal project after regenerating hull, window, glow and nacelle materials. It adds a local attenuation stage to their existing emissive outputs. Re-running the script updates that stage in place. The new additive fire material uses a local volume attached to the wound.

## R131 review

The Mac Unreal Engine 5.8 editor ran the game offscreen on Metal SM5. This was a controlled damage exercise with additional lighting, stationary targets, scripted damage and repair increments, and in-memory fleet records. The generated ships received point hits. The Enterprise test applied a flank wound directly. The gauge in the review video samples the available thrust multiplier five times per game second. The ships were held still, so the gauge does not show measured acceleration.

| Ship | Observed result |
| --- | --- |
| Miranda | The nacelle grille cycled with the drive fault. A second hit darkened a nearby pair of saucer windows. |
| Excelsior | The drive cycled between 55% and 94.6% available thrust. Partial repairs extinguished the leak. Full repairs restored 100%. |
| Enterprise-A | The engineering hull lost local window light. A plate covered the wound, then full repair removed the plate. |
| Klingon flagship | A drive hit interrupted the cyan strip. A lethal follow-up produced eight generated sections in addition to small debris. |

![Three nacelle comparisons](media/r131_drives.jpg)

![Enterprise repairs](media/r131_power.jpg)

![Klingon hull breakup](media/r131_breakup.jpg)

The first capture produced 12 invalid parent warnings for the small fragments. Using the underlying material as parent cleared all 12 on the second run. The second run also included the plated hull shaders, a stronger plasma core and a wider view of the breakup. After capture, the source switched to the current Unreal 5.8 split-mesh overload and preserved the original secondary blast distribution for non-ship targets.

The restored development build passed all 71 selected tests across Combat, Conduct, Fleet, Systems, Torpedo, Vessel and Watch. Nine had existing temporary-world cleanup warnings. The new drive test checks six generated variants, cold restoration, single-engine lighting and thrust, repairs, and the flagship with both drives affected. R131 exercised restoration in memory. R130 covers the separate-process save and restart test.

The ten modified C++ translation units passed the repository's stricter Mac shadowing and narrowing checks. The build still reports an unrelated CountBits deprecation in Assize.h. Startup with Python disabled still logs AgentSkill and PythonTestRunner plugin errors. No material warnings remained in the second capture. Windows, SM6 and packaged builds were not tested in this pass.
