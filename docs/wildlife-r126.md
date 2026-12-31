# Coats, faces and foliage · R126

![Same generated forms in R125 and R126](media/r126_comparison.jpg)

## Animal materials

The walker branch of `M_Fauna` now uses the existing member seed for pied, spotted and barred coats. The marks are laid out in the animal's rest coordinates. The finer directional grain fades as the projected size shrinks. The shader simulates a short coat on the surface. The mesh has no individual hair strands. Arthropods have curved shell bands with polished lips and darker seams.

The two animal comparison rows use the same R125 studio setup and the same seed across all animals. That deliberately produces the same marking family on the soft-bodied animals. The separate coat study varies only the seed.

![Nine seeds on a single grazer](media/r126_markings.jpg)

## Face geometry

Close meshes carry the eyes with the grazing head, or with the rigid body on a compass walker. Each eye dome has a separate UV disc for the iris, pupil and painted glint. Red vertex color values in the walker branch identify the eye (1.0), light facial markings (0.625) and the recesses of the lip and nostril (0.85). The eye and jaw are static within the animated head. Medium and distant meshes keep the earlier geometry.

![Close views of nine forms](media/r126_faces.jpg)

## Alien ground cover

The folded leaves now have variations in curvature, tip position and twist. Additional sections broaden and cup the flower petals, bend the spear tips and round the tallest seed heads. Paired leaflets vary in angle and length. Existing species finishes control the surface pattern. Fungal surfaces carry spots, membranes show lateral veins, chitin emphasizes edges and crystals divide into facets. The standard leaf finish is unchanged.

![Plant materials at different scales and under low light](media/r126_plants.jpg)

The plant comparison keeps the R125 genomes, tints and light positions. The old studio used the default leaf finish. R126 applies a representative species finish per column. The bottom row is a controlled low-light preview using the existing glow channels with emission turned on. Actual night glow depends on the species and local sun direction.

## Field review

![Two planetary habitats in SpaceTest](media/r126_field.jpg)

For each capture, SpaceTest generated a terrestrial world of radius 6,300 km with terrain seed 5 and storms disabled. The G-star grassland used strangeness 0 and herd species 0. The M-star plain used strangeness 1 and herd species 1. Both runs found the same group IDs as the R125 recordings. Both IDs encode the same cell on different planets. The groups each contain 18 animals.

The temporary camera followed a single member from 6 m while stationary and 9 m after `fauna startle`. The comparison cameras were farther back in R125. Lighting came from the map and the renderer used Metal SM5 with motion blur off, 1152 × 648 and 16 fixed steps per second.

## Verification

The Mac editor rebuilt with all temporary capture code removed. The four edited C++ translation units passed the repository's strict shadowing and narrowing check. Both saved materials contained the matching surface and motion code. Windows compilation remains untested.

- 22 of 24 selected Unreal tests passed. The two historical EarthGolden failures had the same recorded fingerprints as R125 on this Mac. The reference values are unchanged.
- The eye test checked 204 domes on 72 walkers, including iris UV bounds, joint assignments and isolation of eye triangles.
- Across 132 field samples the peak triangle counts were 3,036, 412 and 32 at the three mesh distances. The 68 close-grazer samples also passed.
- The flora tests check both sides of each folded leaf, the shaped tips, UV bounds, repeatability and triangle limits.

The initial studio run populated the shader cache. The plates use the subsequent fully shaded captures. The headless game launches with Python disabled logged experimental Python plugin startup errors. No final capture reported failed material compilation.
