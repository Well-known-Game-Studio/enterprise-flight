# Predators, colonies and facial motion · R127

![Four silhouettes in Unreal](media/r127_animals.jpg)

## Populations

On planets with the Earth walker plan, the live fauna component enables mixed wildlife. The existing group seed chooses a build before the habitat loop is tested. Two of sixteen rolls propose a stalker pack, three propose a long-ear colony and eleven keep the grazing population. Terrain, water and settlements still decide which groups survive. The same seed is used when looking up groups for the debug camera. The reference population used by the legacy generator tests remains available with `bMixedWildlife` off.

| Form | Group | Features |
| --- | --- | --- |
| Stalker | 2–4 | A low head, pronounced shoulders, upper canines, cheek tufts and a curved tail |
| Long-ear | 6–12 | Rounded haunches, long back feet, paired ear folds and a short tail |
| Crown | Six-legged species | Three pairs of flared fans and additional lateral eyes |
| Reaper | Insectoid species | Folded sickles, high joints and a tapered, banded abdomen |

Long-ears measure about 0.58–0.92 m individually. Their walking and trotting speeds, spacing and feeding circles scale down. The same minimum size is used for both the group stride bound and the actual instances. On alien worlds, the species plan hash selects the crown and reaper, keeping the same appearance across groups of that species.

These are visual and population changes. Stalkers use the existing movement, disturbance and avoidance system. They keep their heads low and have no grazing jaw animation. There is no prey tracking, hunting or combat behavior in this pass.

The first landing builds at most one previously unseen walker mesh per component per frame. Already cached groups can appear together. A group that leaves view while queued is dropped. A herd encountered during a scheduled walk recovers the distance since its last turn from its walk and trot intervals.

## Animation

Long-ears take a shorter escape path, including the return loop. Their approach to top speed therefore takes about as long as a grazer’s while preserving the stride limit. When a pivot lasts longer than the normal one-second look-ahead, the steering probe samples the intended direction one second into the escape.

The field meshes for glowing insects map their flanks to the same material coordinates as the distant silhouette. On a Reaper the row follows the slope of the abdomen. Run `Slonk.Fauna.GlowOrgans` for side views across all four levels of detail and `Slonk.Fauna.WalkerWildlife` for mixed-herd motion, including a low flyby.

The shared `M_Fauna` material uses the existing per-instance seed and periodic game clock. The eyelids mask the eye dome in its local UVs and change the highlight as the eye shuts. All eyes on an individual blink together. Independent left and right pulses bend the ear tips. A separate lower jaw drops and moves sideways while feeding. Travel, alarm, rest and vigilance suppress chewing. The CPU motion reference and vertex shader apply those offsets before the neck turns.

The studio views use a fixed light and a common coat seed for the four silhouettes. Each model fills its own frame. The close-up uses a separate seed, a stationary feeding pose and the same material clock. No runtime camera hooks or per-animal tick components are required.

## Unreal checks

Both field cameras used `SpaceTest` with a G star, seed 5, strangeness 0 and terrain erosion off. The temporary inspection commands searched the existing groups by role and followed a member before and after `fauna startle`. The renderer used Metal SM5 at 1152 × 648 with motion blur disabled and 16 fixed steps per second. The studio camera ran at 20 steps per second.

![Generated populations on terrain](media/r127_field.jpg)

- `Slonk.Fauna.WalkerWildlife` found 929 groups, including 121 packs and 186 colonies, across 30,000 sample cells. It checked member counts, size, transform scale, whole strides, both ear pulses, feeding and travel.
- `Slonk.Fauna.FieldForms` sampled 134 builds at three distances. Peak triangle counts were 3,036, 492 and 32. The sampled meshes passed winding, contact and grazing clearance checks.
- `Slonk.Fauna.WalkerEyes` validated 202 eye domes on 74 animals. The blink uses the pixel shader, so its visual check is separate.

![Eyelid timing](media/r127_blink.jpg)

![Ear flicks and jaw movement](media/r127_motion.jpg)

The Mac editor target rebuilt after removal of the temporary inspection code. Of 25 selected tests, 23 passed. The two failures were `Slonk.Fauna.EarthGolden` and `Slonk.Flora.EarthGolden`. All 13 fauna and 7 flora messages, including the checksum lists, matched R126 exactly on this Mac. The expected Earth values remain unchanged.

The project's strict C++ checks passed for all four edited translation units. The saved material contains both shader blocks from the generator. The Mac build still reports a CountBits deprecation in Assize.h. The offscreen game sessions with Python disabled logged experimental Python plugin startup errors, as in R126. No capture reported a failed material compilation. Windows and packaged builds were not tested in this pass.
