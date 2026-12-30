# Planetary life · R122 visual review

The grazer is the first asset to improve for an away team on foot. Its unbroken torso, featureless face and straight legs are easy to see at eye level. Changing the head and the joints makes its stance clearer, even at the current triangle count. The next test should show a herd moving on actual slopes at walking distance.

![Original and revised grazer from three angles](media/r122_grazer.jpg)

## Optional Earth grazer

Launch with `-SlonkGrazerStudy` to preview the revised middle-distance mesh on standard Earth grazers. Omit it to restore the default. On a world that supports grazers, use `ship fauna plans`, `ship fauna only herd` and `ship fauna goto herd 5`. Use `ship fauna startle` to compare escape with grazing, then `ship fauna only all` to restore the other groups.

The study tapers the chest and rump, raises the neck, shapes the muzzle and horns, and gives the forelegs and hind legs opposing bends. Triangulating the two flat torso ends without center points frees four triangles for cheek-mounted eyes. The current close mesh takes over before the older 150, 30 and 2 triangle tiers. The study switch affects only the 150-triangle tier. Hoof positions, gait controls, species selection and population seeds stay fixed. The render plan has its own key so a preview mesh and a stock mesh can coexist.

In the three-quarter view the upper legs jut out at the hips. The eyes and horns are still flat. The shoulders and knees need volume for close views. The newer [close mesh](wildlife-r123.md) should be judged against the current 150-triangle version at the same screen size. Keep the simpler tiers for herd shots. Check the feet through several steps, grazing and alarm poses, and watch for a silhouette jump during a continuous approach. Measure the cost of the whole herd before changing the default.

## Animals

![Land and air samples](media/r122_walkers.jpg)

| Sample | Triangles near / middle / far | What to address |
| --- | --- | --- |
| Earth grazer | close mesh / 150 / 30 / 2 | Test a lower jaw, ears, shoulder mass and hoof shape up close. Preserve the existing planted feet. |
| Six-legged grazer | 179 / 32 / 5 | The extra pair reads well in profile. Vary the chest, pelvis and joint spacing so the legs have distinct attachment points. |
| Insectoid | 171 / 38 / 4 | The splayed legs give it identity. Check tip contact on slopes and add a readable sensory cluster to its head. |
| Bird | 60 / 12 / 2 | Break the straight wing edges at the wrist and separate the tail from the body in silhouette. |
| Four-winged flier | 96 / 40 / 6 | Give the two wing pairs different sweep and roots. Check overlap through a full beat. |
| Membrane flier | 101 / 50 / 6 | Keep the scalloped edge. Test a thicker leading edge and clearer struts against a bright sky. |
| Fish, eel, spinefin | 55 / 19 / 2, 84 / 38 / 3, 66 / 21 / 5 | The tail and fins carry most of the identity. Differentiate jaws, eyes and body cross sections for near-water shots. Check a whole leap at the waterline. |
| Sky jelly | 312 / 68 / 16 | Test tendril visibility and bell depth in motion against clouds before adding geometry. |

![Leapers and sky jelly](media/r122_water.jpg)

## Plants

![Earth vegetation](media/r122_flora.jpg)

| Sample | Triangles from near to far | What to address |
| --- | --- | --- |
| Grass, shrub, reeds | 80 / 21 / 3, 260 / 100 / 20, 240 / 105 / 24 | Review patches in wind for repeated angles and hard cutouts. Vary height and clumping before increasing density. |
| Broadleaf | 546 / 210 / 72 / 8 | Break up the crown and give the trunk visible forks. Retain a few gaps between masses through the middle distance. |
| Conifer | 348 / 88 / 36 / 5 | Stagger the tiers and preserve the tapered outline as individual boughs disappear. |
| Mangrove | 540 / 220 / 60 / 10 | Preserve the arching roots against water at the middle distance and check shoreline anchoring. |
| Stalk cap, fan | 260 / 88 / 30 / 10, 474 / 166 / 36 / 10 | Vary cap pitch and thickness, fan branching and the gaps between plates. |
| Tubes, bulb | 576 / 160 / 48 / 10, 530 / 205 / 60 / 10 | Give the cut tube rims a lip and vary their direction. Test asymmetric growth around the bulb. |

![Alien tree samples](media/r122_alien.jpg)

## How to read these results

Unreal Engine 5.8 on Mac used Metal SM5. The controlled inspection sampled ten animal and ten plant forms with the game meshes and materials. Each was framed individually and captured at forced LOD 0, 1 and 2. Triangle counts come from the generated render resources. The fourth tree level was counted only. The Earth walker targets roughly 30 and 6 pixels for its two changes in detail. Enlarged distance views expose construction and cannot establish whether a player will see a transition.

Lighting and pigments were controlled, shadows suppressed, and non-walker vertex movement held for inspection. Fish were timed for the visible part of a leap. The study views select the same variant directly for side-by-side comparison. The temporary capture setup is excluded from the game. These are stills, with no measurement of frame time, terrain contact, live ecosystem density or animation quality.

For regression coverage run `Slonk.Fauna.GrazerStudy`, `Slonk.Fauna.Walker`, `Slonk.Fauna.AlienWalkers`, `Slonk.Fauna.Meshes` and `Slonk.Flora.Meshes`. The study test checks the triangle budgets, face winding, knee positions, foot anchors and plan hash. Keep the two Earth golden fixtures unchanged while investigating the existing Mac mismatches.
