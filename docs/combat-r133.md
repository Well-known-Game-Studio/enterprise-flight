# R133 · Engineering hull damage

The [ILM secondary-hull insert photographed by Propstore](https://propstore.com/product/star-trek-ii-the-wrath-of-khan-1982/lot-338-screen-matched-light-up-battle-damaged-uss-enterprise-hull-insert-model-miniature/) shows several separate grey plates, exposed structure between them and long, uneven soot trails. The photos guided the silhouette, spacing and color choices. The runtime uses procedural geometry and materials.

![Matched R132 and R133 cameras](media/r133_comparison.jpg)

## How a hit is drawn

An oblique phaser hit projects the incoming ray onto the skin. A near-normal shot uses a seeded roll relative to the ship. The initial contact fixes the local burn direction, including when subsequent hits deepen the same wound. The wound record stores both tangent components. Older records start with zero drift and use a short fallback along the local cut. Reloading keeps the original pose and resumes cold. The updated appearance also applies to older marks.

A beam that moves across the ship still produces linked cuts. The cut shader varies the width of the carbon around the groove. A stationary hit can pierce the skin with a skewed, notched opening. Photon hits have broader openings and expose broken beams, rails, service lines and illuminated fittings. The deeper surfaces use four view-dependent layers and a rear wall inside the aperture. The raised rim and framing are meshes. The ship keeps its original collision and closed flight mesh, so the inside cannot be entered through a wound.

The glancing-strike check calls the same wound entry point twice on a reset hull, with the longitudinal direction reversed. The hit points landed 0.008 cm apart on opposite sides of a whole-centimeter seed boundary. The footprint changes as well as the direction. The repair persistence test separately checks the projected ray after restoring onto a rotated ship.

![Opposite directions](media/r133_direction.jpg)

Openings and their repair plates use a 9 by 9 hull sample grid on mesh rebuild. The shader surface is split into four radial spans per sector. A single flat span on the curved engineering hull had allowed the intact hull seam to obscure the decks. The narrow sweep retains its cheaper 5 by 5 fit. The recorded 76.76 m sweep uses seven wound records.

![Paired weapon hits](media/r133_closeups.jpg)

![Sweeping beam](media/r133_sweep.jpg)

## Repair sequence

The first sheets sit around the perimeter. Rows have different lengths, seam positions and plate counts. A stable random stream generates the same layout at each repair stage. The remaining sheets and reinforcing strips go on as repairs advance. The normal 95% field limit and the 40% crippled limit are unchanged. Station service removes the temporary plating and remaining char when it completes.

![From open damage through station service](media/r133_repairs.jpg)

## Review setup

Unreal Engine 5.8 on Apple silicon, editor game mode, 1152 × 648, fixed simulation at 20 Hz. The inspection camera and two extra directional lights match R132. The rig disables motion blur, dynamic GI and reflections and uses an isolated user directory. The three phaser bursts target the same locations as three photon torpedoes on a fresh hull. The moving close-ups follow a save to memory and reload. Field repair and station service run at accelerated rates. The paused close-up of the partially plated opening uses a separate staged repair. The camera code and temporary lighting are excluded from the game.

## Checks and limits

* All six target coordinates matched R132 in the log. In both runs a complete station resupply cleared the marks. The video uses the first run for the sweep and the revised fit for the paired impacts. The separate midships insert holds hull integrity at 31% for inspection.
* The regular Mac Development editor rebuilt after removing the capture rig. All 74 selected Unreal automation tests passed, including repair persistence on a rotated ship. Nine reported temporary-world teardown warnings. Eleven translation units passed the stricter Mac compiler check.
* Unreal used Metal SM5. No material compilation errors appeared. The editor logged a CountBits deprecation during compilation and unrelated Python toolset startup errors in game mode. Windows, SM6 and packaged builds were not exercised.
* The emitter and clamp values are artistic choices. The projected cutaway can still look shallow at grazing angles. Additional traces happen on mesh rebuilds. Large fleet battles have not been profiled.
