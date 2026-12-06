# Wormholes for Slonk: the physics, real-time rendering and a recommended design

Research report, 2026-12-05. Scope: drawing a wormhole realistically in UE 5.8 and letting the ship fly through it. This is a report and a recommended design only. No repository file was changed.

## How to read the tags

Every claim carries one of these tags:

- **[S]**: I verified it by reading the cited source. The URL is given at the claim or in section 6.
- **[N]**: I checked it numerically with my own programs. They are in the scratchpad (`wh_check\wh_check.cpp`, `table2.cpp`, `sharp.cpp`) and the outputs are in Appendix A.
- **[U]**: I verified it by reading the local UE 5.8 engine source (`C:\Program Files\Epic Games\UE_5.8\Engine\...`) or the Slonk source.
- **[I]**: my own inference, derivation or design. Treat it as unverified until it is tested.

Units: geometrised units (G = c = 1) in the physics; ρ is the throat radius.

---

## 0. Summary

1. **The metric to use is the "Dneg" wormhole** of James, von Tunzelmann, Franklin and Thorne (2015) [S]. It has three parameters: the throat radius ρ, the cylinder length 2a and the lensing mass 𝓜 (or the lensing width 𝒲 = 1.42953 𝓜). Its metric is ultrastatic: g_tt = −1 when there is no gravity [S]. That has five consequences, which the design relies on:
   - There is no horizon and no frequency shift, so colours pass through unchanged [S].
   - Light rays and coasting ships follow the same spatial geodesics [I], so a single deflection function serves both the picture and the ship's flight path.
   - Where a ray ends up is set by one test: its impact parameter B against ρ. If B < ρ the ray goes through; if B > ρ it turns back [I][N].
   - The wormhole's disc on the sky has an exact angular radius, arcsin(ρ/r_camera) [I][N].
   - The Ellis wormhole, which is the same family with a = 0 and r = √(ℓ²+ρ²), has closed-form elliptic-integral answers. They make an exact unit test [I][N][S].
2. **Precomputed tables beat per-pixel integration, and the singularity can be isolated in 1D tables.** The angle a ray sweeps can be written as G(β) − F(σ, ζ) or H(β) − F(σ, ζ) [I]:
   - G and H are 1D functions of the impact parameter, 1024 texels each. They hold all the divergence at the critical curve.
   - F is a smooth 64×64 2D correction that depends on the camera's position.

   Against direct RK4 integration, the worst error was **0.16 arcminutes on screen**, about a twelfth of a 1080p pixel. The paper's parameter sets were all tested, and no ray was put on the wrong side [N]. Bruneton (2020) had already shown that precomputed tables reach full quality at about 150 fps on a GTX 960, where ray marching to the same precision ran at 45 fps [S].
3. **Sky sources.** The far mouth is light-years away, far beyond UE's world limit of `UE_LARGE_WORLD_MAX` = 8.8×10¹² cm [U]. Its sky therefore cannot come from rendering the far side in place. The recommended sources are:
   - the background star function `STAR_FN`, evaluated analytically (it already depends only on direction) [U];
   - an analytic list of the bright objects as seen from the far mouth, which gives the near stars their parallax;
   - later, a low-rate HDR cube capture for extended content near each mouth.

   UE 5.8 supports what that needs: single-pass cube captures (`r.SceneCapture.CubeSinglePass`), HDR cube targets with auto mips, show-only lists and `bVisibleInSceneCaptureOnly` [U]. The same near-mouth capture plus the analytic sky would fix the black hole's off-screen problem.
4. **Passage.** Inside the lens sphere, track the ship in wormhole coordinates (ℓ, n̂). The two mouths are joined by n̂_B = −R·n̂_A, where R is any rotation; that form is forced if space is to keep its handedness [I]. When the camera's ℓ changes sign:
   - Teleport the ship to the far mouth.
   - Rotate its state by M = R·Rot_π(n̂).
   - Shift the floating origin.

   The picture is the same function evaluated in two charts, so nothing pops [I]. Lighting and temporal history need explicit handling.
5. **Tides set the speed limit.** In the ultrastatic case radial tides are zero. Lateral tides go as γ²v²·r''(ℓ)/r [S for the form, I for the ℓ form]. For *Interstellar*'s wormhole (ρ = 1 km, 𝒲 = 0.05ρ), crossing the mouth edge faster than about 657 m/s puts 1 g across a 2 m body. For a 300 m ship the limit is about 54 m/s [N]. Gentle, wide wormholes allow impulse speeds.

The recommended build has five stages. Each ends in something visible and testable (section 4).

---

## 1. Physics

### 1.1 Metrics used for pictures

**General Morris–Thorne form** (Morris & Thorne 1988, Am. J. Phys. 56, 395, DOI 10.1119/1.15620). This is the standard form; the 1988 text was not read in full. [S, via its use in https://arxiv.org/abs/1110.1572 and https://arxiv.org/abs/2409.16184]

```
ds² = −e^{2Φ(r)} dt² + dr² / (1 − b(r)/r) + r² (dθ² + sin²θ dφ²)
```

Here b(r) is the shape function and Φ(r) the redshift function. With proper radial distance ℓ (dℓ = ±dr/√(1−b/r)), every spherically symmetric static wormhole can be written as

```
ds² = −e^{2Φ(ℓ)} dt² + dℓ² + r(ℓ)² (dθ² + sin²θ dφ²)        (James et al. eq. 1 and 8)
```

where r(ℓ) is the areal radius (circumference / 2π) and ℓ runs from −∞ to +∞ through the throat. [S: https://arxiv.org/abs/1502.03809, ar5iv text https://ar5iv.arxiv.org/html/1502.03809]

**Ellis–Bronnikov drainhole ("Ellis wormhole")** (Ellis 1973, J. Math. Phys. 14, 104; independently Bronnikov 1973, Acta Phys. Polon. B4). Morris and Thorne later re-derived it, so it is sometimes misnamed the Morris–Thorne wormhole. [S: James et al. eq. 2 and footnote 14; https://en.wikipedia.org/wiki/Ellis_wormhole]

```
Φ = 0,   r(ℓ) = √(ℓ² + ρ²)      (equivalently b(r) = ρ²/r)
```

It has one parameter, the throat radius ρ, and no mass (dr/dℓ = 1 − ρ²/2r² + …). Its lensing is therefore weak and short-ranged: deflection ≈ (π/4)(ρ/b)² for b ≫ ρ [S: https://arxiv.org/abs/1204.3710 and its summary]. It needs a phantom scalar field and is linearly unstable [S: title and abstract of https://arxiv.org/abs/1805.02602]. Thomas Müller's pictures and the GeodesicViewer use this metric [S: James et al. ref. 15; Müller 2008, below].

**Dneg wormhole** (James et al. 2015, section II.B) [S]. It has three parameters:

- **ρ**, the throat (cylinder) radius;
- **a**, half the cylinder's length (the cylinder is 2a long);
- **𝓜**, the "lensing mass", which sets how gently the cylinder flares into flat space.

```
r(ℓ) = ρ                                                for |ℓ| ≤ a                (5c)
r(ℓ) = ρ + (2/π) ∫₀^{|ℓ|−a} arctan(2ξ/(π𝓜)) dξ
     = ρ + 𝓜 [ x·arctan(x) − ½ ln(1 + x²) ]            for |ℓ| > a                (5a)
x    = 2(|ℓ| − a) / (π𝓜)                                                           (5b)
```

The derivatives below are [I], from differentiating (5a):

```
r'(ℓ)  = sign(ℓ) (2/π) arctan(x)                 (0 at the mouth edge |ℓ| = a, → ±1 far away)
r''(ℓ) = (4 / (π² 𝓜)) / (1 + x²)                 (jumps from 0 to 4/(π²𝓜) at |ℓ| = a)
```

- **Lensing width** 𝒲 is the lateral distance in the embedding diagram over which the surface turns from vertical to 45° [S]. 𝒲 = 1.42953… 𝓜 (eq. 7) [S]. The paper's footnote 19 prints 1.42053; evaluating its own formula, −ln sec(π/2√2) + (π/2√2) tan(π/2√2), gives **1.429527** [N]. Eq. 7 is right and the footnote is a typo.
- **Embedding**: z(ℓ) = ∫₀^ℓ √(1 − r'(ℓ')²) dℓ' (eq. 6) [S].
- **Dneg with gravity** (eq. 8): −(1+2Φ)dt². The paper's Φ gives g = −dΦ/dℓ ≲ 10 m/s² (eq. 9), so |Φ| ≲ 10⁻¹² for ρ = 1 km. The paper then ignores Φ for light "to ultrahigh accuracy" [S].
- **Interstellar's choice**: ρ = 1 km, 2a = 0.01ρ, 𝒲 = 0.05ρ [S]. Figure 3 uses a/ρ = 1 and 𝓜/ρ = 0.5, so 𝒲/ρ = 0.715 [S].
- **Large distances** [I][N]: r'(ℓ) ≈ 1 − 𝓜/r, the same to first order as Schwarzschild's √(1−2𝓜/r). Only the spatial half of Schwarzschild is copied, because g_tt = −1. Weak-field deflection is therefore **2𝓜/b**, half the GR value for a mass 𝓜. Measured at b = 100: 0.00987 against 2𝓜/b = 0.01000 [N].

### 1.2 Ray (null geodesic) equations

These are from James et al.'s Appendix [S]. With p_t = −1, the affine parameter equals coordinate time t.

```
H = ½ [ −p_t² + p_ℓ² + p_θ²/r² + p_φ²/(r² sin²θ) ]                                 (A.4)
b = p_φ ,   B² = p_θ² + p_φ²/sin²θ          (B = total impact parameter)           (A.5)

dℓ/dt   = p_ℓ                                                                     (A.7a)
dθ/dt   = p_θ / r²                                                                (A.7b)
dφ/dt   = b / (r² sin²θ)                                                          (A.7c)
dp_ℓ/dt = B² r'(ℓ) / r³                                                           (A.7d)
dp_θ/dt = b² cosθ / (r² sin³θ)                                                    (A.7e)
```

**Camera set-up** [S]. The camera's local frame is e_x = e_ℓ̂, e_y = e_φ̂, e_z = −e_θ̂ (A.8). A sky direction N = (sinθ_cs cosφ_cs, sinθ_cs sinφ_cs, cosθ_cs) (A.9a) receives the incoming ray n with components n_ℓ̂ = −N_x, n_φ̂ = −N_y, n_θ̂ = +N_z (A.9b). The momenta are p_ℓ = n_ℓ̂, p_θ = r n_θ̂ and p_φ = r sinθ n_φ̂, with b = p_φ and B² = r²(n_θ̂² + n_φ̂²) (A.9c, A.9d). Integrate backward to t → −∞: if ℓ → −∞ the ray reached the lower celestial sphere (s = −); if ℓ → +∞, the upper (s = +). The result is a map {θ_cs, φ_cs} → {θ′, φ′, s}. Kip Thorne tabulated it in Mathematica and drew images through `ImageTransformation` [S].

**Reduction to the ray's own plane.** This is [I]; it is the same reduction the black hole material and Bruneton use, and it is checked to 3×10⁻¹¹ rad against the Ellis closed form [N]. Rays move along great circles [S, James et al. p. 13]. Work in the plane that contains the camera's radial direction n̂ and the look direction N, with ψ the angle in that plane measured from n̂:

```
dℓ/dt = p_ℓ ,   dψ/dt = B / r(ℓ)² ,   dp_ℓ/dt = B² r'(ℓ) / r(ℓ)³
null condition:  p_ℓ² + B²/r(ℓ)² = 1     so   dψ/dℓ = ± B / ( r √(r² − B²) )
camera:          B = r(ℓ_c) sin χ ,   p_ℓ(0) = cos χ
```

Here χ is the angle between N and +e_ℓ (on the + side, +e_ℓ points away from the throat).

**A ray's fate is decided by B against ρ** [I][N]. Outside the throat r(ℓ) increases monotonically, so the "potential" B²/r² peaks at the throat, where it is flat over the whole cylinder:

- Looking away from the throat (cos χ ≥ 0): the ray stays on this side (s = +).
- Looking toward it with **B < ρ**: the ray passes through (s = −).
- Looking toward it with **B > ρ**: the ray turns where r(ℓ_t) = B and returns (s = +).

Nothing here needs integrating: B is known from the pixel. The critical curve is B = ρ, so **the disc's angular radius is exactly χ_c = arcsin(ρ / r(ℓ_c))**, measured from the direction to the mouth's centre. That is the size of a ball of radius ρ at areal distance r_c, whatever a and 𝓜 are. At a fixed proper distance, a larger 𝓜 makes r_c smaller, so the disc looks larger; this is the "lensing of the wormhole mouth itself" in the paper's Fig. 9 [S for the observation, I for the explanation].

**The sweep as quadratures** [I][N]. The rays come from infinity in both directions, and r(ℓ) is even. Define:

```
F(B, ℓ) = ∫_ℓ^∞ B dℓ' / ( r(ℓ') √(r(ℓ')² − B²) )      sweep from ℓ out to infinity (ℓ ≥ turning point)
G(B)    = 2 F(B, 0)                for B < ρ           full sweep, −∞ → +∞ (through rays)
H(B)    = 2 F(B, ℓ_t(B))           for B > ρ           full sweep, ∞ → turning point → ∞
```

For a camera outside the cylinder at ℓ_c > a:

```
cos χ ≥ 0           :  s = +,  ψ_∞ = F(B, ℓ_c)
cos χ < 0, B < ρ    :  s = −,  ψ_∞ = G(B) − F(B, ℓ_c)
cos χ < 0, B > ρ    :  s = +,  ψ_∞ = H(B) − F(B, ℓ_c)
```

Inside the cylinder (|ℓ_c| ≤ a), every ray has B = ρ sinχ ≤ ρ and leaves by the end it is heading for. Since r = ρ is constant there, dψ/dℓ = |tan χ|/ρ, so

```
ψ_∞ = (distance to that end) · |tan χ| / ρ + F(B, a)
```

That is analytic plus a 1D slice of F [I]. On the − side, use |ℓ_c| and swap the sides.

**Closed forms for the Ellis wormhole** [I], checked to 3×10⁻¹¹ rad [N]. Let β = B/ρ, K(k) be the complete and F(φ|k) the incomplete elliptic integral of the first kind:

```
G = 2 β K(β)                                (β < 1)
H = 2 K(1/β)         ⇒ deflection α = H − π = 2K(ρ/b) − π     (β > 1)
F(B, ℓ) = β · F( arcsin(ρ/r) | β )          (β < 1)
F(B, ℓ) =     F( arcsin(B/r) | 1/β )        (β > 1)
```

The deflection 2K(ρ/b) − π matches the published Ellis result [S: Nakajima & Asada, https://arxiv.org/abs/1204.3710, attributing it to Chetouani and Clément]. Müller (2008) solved all geodesics of this spacetime with elliptic integrals and Jacobi elliptic functions [S: https://www.osti.gov/biblio/21039163].

**Sharp-transition limit** (𝓜 → 0) [I][N]: G = 2 arcsin β + (2a/ρ) β/√(1−β²). This makes a second analytic test. It converges as 𝓜 ln 𝓜, with differences of about 10⁻³ rad at 𝓜 = 10⁻⁴.

### 1.3 What a viewer sees from outside

- **The other side's sky in a disc** [S]. Through a short wormhole the camera sees a large, distorted primary image of the far side filling much of the mouth, plus thin lenticular secondary images near the edge (paper Fig. 7 top). The disc's radius is arcsin(ρ/r_c) [I][N].
- **This side's sky bent into an Einstein ring round it** [S]. The ring is the ring image of a point exactly behind the wormhole on the camera's own side, which is a caustic of the camera's past light cone. As the camera moves, a star near that caustic gives two images, one just inside the ring and one just outside, that race round it in opposite directions, faster the nearer they are to it. The film's 0.02 s exposure turned them into arcs (paper section V.C, Figs. 11 and 12). In the tables' terms, rings fall where ψ_∞ = mπ: sin ψ_∞ = 0, so the tangential magnification is infinite [I].
- **Magnification and brightness** [I]. Azimuth about the camera–mouth axis is preserved, so the point-source magnification is

  ```
  μ = sin χ / ( |sin ψ_∞| · |dψ_∞/dχ| )
  ```

  This is the solid-angle ratio Ω_camera/Ω_emitter that Bruneton uses [S, Bruneton eq. 10, citing Virbhadra & Ellis]. Specific intensity divided by ν³ is invariant (Liouville) [S, Bruneton §3.4.2], and there is no frequency shift here [S, James et al. §IV.A]. So extended skies are simply looked up at the exit direction with unchanged radiance, and only point sources need the μ factor.
- **Length 2a** [S]. Longer wormholes shrink the existing images and move them inward, and new lenticular images emerge alternately from the right and left edges, carried by rays that wind round the cylinder (paper Figs. 7 and 8). In my runs, a through-ray at β = 0.99 sweeps 3.6, 10.6 and 73.7 rad for 2a = 0.01ρ, ρ and 10ρ [N].
- **Lensing width 𝒲** [S]. A small 𝒲 (0.014ρ) leaves the exterior star field nearly undistorted right up to the edge. A large one (0.43ρ) distorts it strongly, enlarges the mouth, and thickens and adds secondary and tertiary images (paper Fig. 9).
- **Distance.** All values below are [N]. Interstellar's parameters (2a = 0.01ρ, 𝒲 = 0.05ρ) are compared with an Ellis wormhole of the same ρ. D is the proper distance from the mouth edge.

  | D / ρ | Dneg disc radius | Dneg Einstein ring | ring/disc | Ellis disc | Ellis ring | ring/disc |
  |---|---|---|---|---|---|---|
  | 6.25 (paper's camera) | 8.16° | 9.83° | 1.21 | 9.09° | 16.6° | 1.83 |
  | 25 | 2.23° | 3.91° | 1.76 | 2.29° | 6.35° | 2.77 |
  | 100 | 0.569° | 1.72° | 3.02 | 0.573° | 2.48° | 4.33 |
  | 400 | 0.143° | 0.806° | 5.64 | 0.143° | 0.978° | 6.83 |

  Far away, the ring approaches the weak-field estimates: √(2𝓜/D) for Dneg (0.758° at D = 400) and ((π/4)(ρ/D)²)^{1/3} for Ellis (0.974°) [I][N]. The disc shrinks as 1/D, the Dneg ring as 1/√D and the Ellis ring as D^{−2/3}. A massive (𝓜 > 0) wormhole is therefore seen from afar mainly by its ring. Up close, Interstellar's ring lies only about 1.7° outside the disc's edge, so it hugs the mouth.

### 1.4 What a traveller sees passing through

- **The paper's account** [S, section VI and Fig. 13, a/ρ = 0.5, 𝒲/ρ = 0.05]. The wormhole's image scales up from its centre until it fills the frame, and none of the starting galaxy is left. There is no parallax, so it reads as a zoom rather than travel. For a long wormhole it was "like traveling through a long tunnel". Nolan found none of the physically computed clips right, and the film's passage is interpretive effects layered over DNGR interiors. **Pure physics gives a correct but visually undramatic passage**; a game may want a stylised layer on top.
- **Geometry of the view** [I][N].
  - The far side fills a cone of half-angle χ_c = arcsin(ρ/r_c) straight ahead.
  - At the throat (r = ρ), χ_c = 90°: the forward hemisphere is exactly the destination's sky and the backward hemisphere the origin's.
  - The band at 90° holds infinitely many stacked images of both skies, because those rays have B = ρ and orbit.
  - Throughout a Dneg cylinder (r ≡ ρ) the split stays at 90°. Images bunched near the equator spread forward as the far end approaches (the "tunnel").
  - Past the throat the picture is the mirror image with the skies swapped: r(ℓ) is even.
- **Other pictures** [S]: Müller's MTVis movies (flight after an orbit, flight along the throat) at https://www.vis.uni-stuttgart.de/forschung/wissenschaftliche-visualisierung/relativistische-visualisierung/mtvis (all rights reserved); Corvin Zahn's Ellis flight at https://spacetimetravel.org/wurmlochflug (cited in James et al. ref. 15). The MIT demo kbur-coder/wormhole3d moves its camera along geodesics with parallel-transported orientation "so flying through the throat is seamless" [S: README].

### 1.5 Horizons, tides and time

- **No horizon** [I from the metric; S for traversability as the defining condition]. g_tt = −1 (or −(1+2Φ) with |Φ| ~ 10⁻¹²) never vanishes. James et al. state the physics caveats [S, section I.B]: no known way to make a wormhole; creating one changes topology, which classically needs negative energy and closed timelike curves; without exotic (negative-energy) matter it pinches off; quantum inequalities probably forbid macroscopic ones. Treat it as engineering by an arbitrarily advanced civilisation, as the paper does.
- **Time** [S]. Clocks near the Dneg wormhole slow by at most about a part in 10¹². Two mouths at rest in the galaxy's frame make an ordinary shortcut. Moving a mouth (the twin paradox) can make a time machine (Morris, Thorne & Yurtsever 1988, PRL 61, 1446, James et al. ref. 9) [S for the reference]. Keep every mouth static in the galaxy's frame [I].
- **Gravity** [S][I]. Without Φ, a ship at rest feels nothing and is not pulled in: it must be aimed. The paper added a pull of g ≲ 10 m/s² so the Endurance could approach slowly. A gentle Φ is optional for gameplay.
- **Tides.**
  - The lateral (tangential) constraint for Φ = 0, from Rahaman et al. citing Morris & Thorne 1988 [S: https://arxiv.org/abs/1110.1572 eq. 55]:

    ```
    |γ² v² / (2 r²) · (b' − b/r)| ξ ≤ g_⊕   (ξ ≈ 2 m)
    ```

    Radial tides vanish when Φ' = 0 [S, same and https://arxiv.org/abs/2409.16184].
  - In ℓ form [I], with r'² = 1 − b/r:

    ```
    Δa_lateral = γ² v² · |r''(ℓ)| / r(ℓ) · ξ
    ```

    A static observer feels no tide, because the spacetime is ultrastatic.
  - For Dneg [I]: r''/r is zero in the cylinder and jumps to its maximum, 4/(π²𝓜ρ), at the mouth edge. That is a sudden onset of lateral tide.
  - Numbers [N]:

    | Wormhole | max r''/r | v for 1 g over 2 m | v for 1 g over 300 m |
    |---|---|---|---|
    | Interstellar (ρ = 1 km, 𝒲 = 0.05ρ) | 1.16×10⁻⁵ m⁻² | **657 m/s** | **54 m/s** |
    | Ellis, ρ = 1 km | 10⁻⁶ m⁻² (at the throat) | 2.2 km/s | 183 m/s |

  - **Design rule** [I]. To cross at speed v with a ship of length ξ and at most g_max across it, you need:
    - Dneg: ρ𝓜 ≥ 4v²ξ / (π² g_max). For example, v = 10 km/s, ξ = 300 m and g_max = 10 m/s² need ρ ≈ 50 km and 𝓜 ≈ 24 km (𝒲 ≈ 35 km).
    - Ellis: ρ ≥ v√(ξ/g_max), about 55 km for the same case.

    Wormholes tens of km across or more are the ones that make sense to fly through at impulse speed. Going through at warp would be lethal.
- **Ship paths** [I]. Timelike geodesics of an ultrastatic spacetime project onto geodesics of the 3-space and are traversed at constant speed. A coasting ship's path through or past the mouth is therefore governed by the same G and H as light. A ship aimed at b < ρ goes through, but off-centre it comes out deflected: G(β) − π, which is about 55° at β = 0.9 for Ellis. One aimed at b > ρ is slung back out with no change of speed. An autopilot should aim at b ≈ 0.

### 1.6 Müller's work and other authoritative sources

- **T. Müller, "Visual appearance of a Morris–Thorne wormhole"**, Am. J. Phys. 72, 1045 (2004). James et al. cite it as visualising an Ellis wormhole "in various environments by methods similar" to theirs [S for the citation; I did not read the paper].
- **T. Müller, "Exact geometric optics in a Morris–Thorne wormhole spacetime"**, Phys. Rev. D 77, 044043 (2008). It solves null and timelike geodesics analytically with elliptic integrals and Jacobi elliptic functions, which allows exact lensing, an illumination calculation and interactive visualisation [S: abstract summaries at https://www.osti.gov/biblio/21039163 and https://peeref.com/works/14621825].
- **GeodesicViewer** (Müller & Grave, Comput. Phys. Commun. 181, 413, 2010). It draws exocentric 2D and 3D views of light-like and timelike geodesics with interactive parameters [S: https://www.visus.uni-stuttgart.de/forschung/publikationen/geodesicviewer/]. It is built on the Motion4D library (CPC 180, 2355, 2009).
  - **Licences.** The GitHub GeodesicViewer (https://github.com/tauzero7/GeodesicViewer) has no licence file: no grant, so all rights are reserved. Motion4D on GitHub is **GPL-3.0** (https://github.com/tauzero7/Motion4D). The CPC version was under the **Standard CPC licence**, which is non-profit only and forbids commercial use and re-distribution [S: https://data.mendeley.com/datasets/9x4cnrrfx4 and https://www.elsevier.com/about/policies-and-standards/open-access-licenses/elsevier-user/cpc]. **Read the papers; do not copy this code.**
- **Müller & Weiskopf, "Distortion of the stellar sky by a Schwarzschild black hole"**, Am. J. Phys. 78, 204 (2010). About 120,000 stars drawn as points, positioned through a precomputed 4096×4096 lookup table [S: Bruneton §2]. Their page offers two 128 MB distortion arrays, one for inside the horizon and one outside [S: https://www.vis.uni-stuttgart.de/forschung/wissenschaftliche-visualisierung/relativistische-visualisierung/distortion-of-the-stellar-sky-by-a-schwarzschild-black-hole].
- **Weiskopf, Schafhitzel & Ertl, "GPU-based nonlinear ray tracing"**, CGF 23(3), 2004. Bent rays are polylines integrated as ODEs on the GPU, with early termination and adaptive steps [S: abstract, https://diglib.eg.org/handle/10.2312/CGF.v23i3pp625-634].
- **James, von Tunzelmann, Franklin & Thorne, "Gravitational lensing by spinning black holes … Interstellar"**, CQG 32, 065001 (2015). This is DNGR: elliptical ray bundles traced with the geodesic-deviation equation, which was "crucial for achieving IMAX-quality smoothness without flickering" [S: https://arxiv.org/abs/1502.03808, CC BY-NC-SA 3.0]. The wormhole paper describes the same use of beams [S].
- Hartle's textbook §7.7 (Ellis embedding diagram) and Ruder et al., NJP 10, 125014 (2008), are cited by James et al. [S for the citations].

---

## 2. Real-time rendering techniques

### 2.1 Per-pixel integration against precomputed deflection

**What Slonk does now** [U]. `M_BlackHole` runs a 240-step RK4 in angle (h = 0.03 rad) per pixel. That is about 10⁴ flops per covered pixel, and the sweep is capped at about 7 rad, so rays winding more than about once are cut off.

**What the literature measured** [S, Bruneton 2020, https://arxiv.org/abs/2010.08735, report at https://ebruneton.github.io/black_hole_shader/paper.pdf]:

- **Tables.** Two small tables: a deflection table D(e, u), 512×512 RG32F, and a disc-crossing table U(e, φ), 64×32. Both use non-linear texel mappings that crowd samples near the photon sphere.
- **Precompute.** About 11 s on an i5-6500 with Euler steps of 10⁻⁵. Unit tests put results within 10⁻³ of untabulated reference values.
- **Speed.** About 150 fps at 1080p on a GTX 960.
- **Ray marching instead.** At equal speed only 25 steps were possible, and stars landed "several degrees" off. Equal precision needed up to 1000 steps and gave about 45 fps.
- **Footprint.** The beam's footprint comes from screen-space derivatives of the exit direction.
- **Licence.** The code is **BSD-3-Clause** (https://github.com/ebruneton/black_hole_shader).

**For the wormhole** [I][N]:

- **The plain 2D table you proposed.** Index (ℓ_c, χ) → (s, ψ_∞, dψ/dχ). It works for directions well away from the critical curve, but my first try, with 64×256 in (ℓ_c, β), had errors of tens of arcminutes. The cause is that ψ diverges at β → 1 along a curve that moves with the camera, so no fixed 2D grid samples it well everywhere.
- **The composed table (recommended).** Store:
  - **G(β)** and **H(β)** as 1D textures of 1024 texels. Use log mappings: for G, β = 1 − e^{(1−u)·ln 10⁻⁷} (β just under 1 at u = 0, falling to 0 at u = 1); for H, β − 1 log-spaced from 10⁻⁷ to 80. These carry all the divergence.
  - **F(σ, ζ)** as a 64×64 2D texture, with σ = sin χ (local) and ζ = ρ/r_c. It is smooth except at the single corner σ = ζ = 1. Mappings: σ = sin(uπ/2), ζ = 1 − 0.999(1−u)².

  Then ψ_∞ = F, G − F or H − F, and s comes from the analytic test (B vs ρ, sign of cos χ).
- **Accuracy** [N]. Over 400 random cameras (r_c from 1.001ρ to 60ρ) and directions spread logarithmically round the critical curve, for (2a, 𝒲) = (0.01, 0.05), (0.01, 0.43), (1, 0.05) and (1, 0.43):
  - zero wrong sides;
  - **worst on-screen shift 0.16 arcmin** (error in ψ divided by |dψ/dχ|);
  - for comparison, a 1080p pixel at 60° FOV is about 1.9 arcmin.
- **Cost.** Two fetches (one 1D, one 2D) per pixel for ψ, plus two to four more if derivatives come from neighbouring texels. The tables use 1024×2 + 4096 floats, about 25 KB. My double-precision CPU build took about 3–4 s per parameter set with tiny fixed steps [N timing]; adaptive steps or the quadrature form will be much faster. Build them on a worker thread when a wormhole spawns, and cache them on disk keyed by (a/ρ, 𝓜/ρ), as the land cache does.
- **float32 precision** [I]. Near the edge, compute 1 − β² as (cos²χ − (1 − ζ²))/ζ². Pass (1 − ζ²) from C++, computed in double, and take cos χ from the dot product. This keeps 1 − β accurate to about 10⁻⁷ in the shader.
- **When per-pixel integration still wins.** For non-spherical metrics (spinning wormholes) or for intersecting finite-distance geometry along the bent ray. Neither is needed here.

### 2.2 Supplying each side's sky

**The far side cannot be rendered in place** [U]. Star systems sit at `HomeStarLocation + direction × DistanceLy × 9.4607e17 cm` (`StarSystem.cpp:248`), while `UE_LARGE_WORLD_MAX` is 8.796×10¹² cm, about 88 million km across (`EngineDefines.h:41`). Distant bodies are already drawn through proxies placed relative to the viewer: `AStarBody::PlaceSurroundings`, `ProxyCm` = 4.5×10¹¹ cm, and `UDistantStarsComponent` sprites at 4×10¹¹ cm. Proxies built for the player's camera are wrong for any other viewpoint, so the far mouth's sky needs its own sources.

**Recommended layered sky provider, one per mouth exterior** [I]:

1. **Background star field.** `STAR_FN` in `tools/ship_materials/stars_material.py` hashes the direction alone [U], so evaluate it analytically at the exit direction. No capture is needed and it is exact. Two consequences:
   - The faint background is identical on both sides. That is consistent with how the game already treats the far background, but it means the difference between the two sides comes only from the near stars and bodies. Mouths kiloparsecs apart would want a region-dependent field, which is out of scope.
   - Prefiltering is easy. `STAR_FN` draws dots in latitude–longitude cell space, about 0.6° cells with about 1.5% occupancy, so its mean radiance is the same at every latitude. When the footprint exceeds a cell, fade to that constant mean [I].
2. **Bright objects seen from that mouth.** On the CPU, run the `UDistantStarsComponent` logic with the origin at the mouth's universe position. This gives the brightest N (16–64) star actors as direction, angular radius, black-body colour and radiance, plus the mouth's own system's star and planets as discs and points with phase. The near-star parallax is then exact.
   - **Upload.** Use a small float texture or a block of vector parameters. Evaluate per pixel with a footprint-scaled, energy-conserving kernel, in the spirit of Bruneton's "flux × pixel-overlap" star filter [S for his filter].
   - **Exit-point error** [I]. Rays leave the lens sphere at radius R_L, not at the mouth's centre. The error is about R_L/d, negligible for stars and planets an AU away.
3. **Extended and near content: cube captures** (`USceneCaptureComponentCube`) [U, UE 5.8 source].
   - **One pass.** `r.SceneCapture.CubeSinglePass` (default on) renders all six faces in a single scene-renderer pass (`SceneCaptureRendering.cpp:70`).
   - **HDR and mips.** Cube captures honour `CaptureSource`, so use `SCS_SceneColorHDR`. On `UTextureRenderTargetCube`, `bHDR` gives RGBA16F and `bAutoGenerateMips` builds a mip chain.
   - **On demand.** Set `bCaptureEveryFrame = false` and call `CaptureScene()` / `CaptureSceneDeferred()` when needed. `bCaptureOnMovement` and `bAlwaysPersistRenderingState` also exist.
   - **Content.** `ShowOnlyComponents` with `PrimitiveRenderMode` set to the show-only list, `HiddenComponents`, and `UPrimitiveComponent::bVisibleInSceneCaptureOnly` / `bHiddenInSceneCapture` let a hidden "sky rig" exist only for a capture.
   - **Near mouth.** Capture at the near mouth's world position, hiding the lens proxy, the ship's star sphere and the ship-centred distant-star sprites (layers 1 and 2 supply those). Re-capture every 1–2 s, or when the ship has moved more than a set fraction of the mouth distance; the content is quasi-static. This also gives the **black hole** what it lacks: off-screen and behind-camera exits sample this cube instead of going dark.
   - **Far mouth.** Stage 5, optional: a hidden rig of `bVisibleInSceneCaptureOnly` proxies (the far system's star and planets placed with the `PlaceSurroundings` k-scaling relative to a capture point inside world bounds), captured once on approach and again every few seconds. Until then, layer 2 draws the far planets as lit discs.
   - **Size** [I]. 512² × 6 × 8 B × 4/3 for mips ≈ 17 MB per cube; 256² is enough when it carries only low-frequency content.
   - **Exposure.** Scene colour in UE5 is pre-exposed. Check in Stage 2, by capturing a known emissive, whether `SCS_SceneColorHDR` cube output includes pre-exposure; the capture pixel shader calls `CalcSceneColor` [U, but I did not trace the scaling].
4. **Near side, on screen.** Keep the black hole's screen-space lookup where the exit direction lands on screen; it is exact, current and includes everything. Blend to the cube plus layers 1 and 2 near the screen edges and off screen, with weights summing to 1 so stars are not counted twice.

**Capture cost** [I, to be measured with `ProfileGPU` and `stat SceneRendering`]. A six-face 512² capture of a sparse, mostly emissive space scene with shadows, fog, Lumen and post-processing off is perhaps 0.5–2 ms when it runs. At 1 Hz or less that is negligible on average, but it will hitch a frame. Spread it out or lower its resolution if that shows up.

### 2.3 Antialiasing and mip selection near the critical curve

Near β = 1, |dψ/dχ| → ∞: one pixel covers many windings of both skies. Options, from simplest:

1. **Analytic footprint from the tables** (recommended) [I]. For a pixel of angular size δ:
   - the footprint on the exit sky is |dψ/dχ|·δ along the ray's plane and |sin ψ / sin χ|·δ across it (azimuth about the camera–mouth axis is preserved);
   - |dψ/dχ| comes from the slopes of G and H plus F, or from two extra taps;
   - build the cube-sample gradients from those two axes and call `SampleGrad`, or take the lod from the larger axis for `SampleLevel`.

   This avoids `ddx`/`ddy` problems at the disc edge, where neighbouring pixels exit on different sides, and at ψ's 2π wrap.
2. **Fade to the sky's mean.** Once the footprint passes about 2π along the plane, the correct filtered radiance is that side's full-sky mean: the top mip of its cube, plus the `STAR_FN` constant and the bright-object flux / 4π [I]. This also defines the **edge ring**. A wormhole has no bright photon ring of its own: the band at the critical curve shows the average of each sky, faint in a star field and brighter if a star is near [I].
3. **Edge coverage.** The disc edge is the circle χ = χ_c. Blend the two sides by the pixel's analytic coverage of it [I].
4. **Point stars** [S]. Bruneton keeps at most one star per cube texel and filters a footprint parallelogram of up to 9×9 texels at the chosen mip, weighting each star by its 1×1 overlap with the pixel. Point stars then stay points instead of streaks; he notes that a few stars still flicker. Slonk gets most of this from layers 1 and 2 being analytic. Use a Bruneton-style star cube only if a dense catalogue is ever baked.
5. **Beams** [S]. DNGR traces an elliptical ray bundle with geodesic deviation and integrates the image under the ellipse. It is the gold standard, offline. The analytic footprint is the real-time stand-in.
6. **Temporal** [U][I]. In UE 5.8, post-process materials at `BL_SceneColorBeforeDOF` and `AfterDOF` run before the temporal upscaler (TSR or TAA); `BL_SceneColorBeforeBloom` and later run after it (`PostProcessing.cpp` lines 962/1018, then the upscaler around 1120–1200, then 1315). Lensed images near the Einstein ring move fast (the film's streaks) and carry no motion vectors. So:
   - draw the full-screen in-throat pass **after** TSR, self-antialiased;
   - the translucent sphere proxy is drawn before TSR, so try Responsive AA on it, and test for ghosting.

### 2.4 Existing implementations and their licences

| Implementation | Method | Licence |
|---|---|---|
| **SpaceEngine** | Added "Ellis wormholes (traversable for camera and ships)" in build 0.990.44.1910 beta, 2022-09-20, in its general-relativity update [S: https://gogdb.org/product/2000350026/releasenotes]. I found no public description of its method. | Proprietary |
| **Universe Sandbox** | I found no evidence of a wormhole feature (searched forum and web). | Proprietary |
| **Fab "Wormhole Portal"** (UE 5.8, free) | Volumetric traversable wormhole that "warps the view through a configurable spherical throat and transition field". Settings name **LUT resolution**, **cubemap resolution**, a VRAM budget and pre-baked LUTs; "actor transit" is server-authoritative and reports *NotReady* until the destination has streamed in [S: https://www.fab.com/listings/db5a77b9-d2a8-4e39-86b5-ba86b667b66c]. This is independent evidence that LUT + cubemap is the practical UE design. | Licence field blank on the listing; treat as Fab standard and do not copy |
| Fab "Black Hole Volumetric" | Says its lensing is not GR-accurate [S, search summary of https://www.fab.com/listings/734d4c47-65cc-4589-a729-314958312bdb] | Fab |
| ebruneton/black_hole_shader | WebGL2; precomputed tables + footprint-filtered star cubemap (above) | **BSD-3-Clause** |
| sirxemic/Interstellar (WebGL) | Wormhole and black hole demo; the author's README says the effects are "not in any way realistic or accurate". Passage flips a per-player "galaxy" flag and swaps which sky is "this side". | MIT |
| zyddnys/wormhole-raytracer | Offline C++ implementation of the 2015 paper, tracing in the equatorial plane | MIT |
| zyddnys/wormhole-realtime | DX12 real-time version of the paper | none (all rights reserved) |
| kbur-coder/wormhole3d | WebGL2 per-pixel Ellis geodesics; camera on geodesics with parallel-transported orientation; unit tests | MIT |
| Silvera0218/Real-time-3D-Wormhole… | Python/ModernGL, per-pixel GLSL Morris–Thorne geodesics | Apache-2.0 |
| T-Lind/wormhole | GPU: approximate "refraction" look; CPU: exact geodesics, slow [S: https://t-lind.github.io/wormhole] | none |
| johnvsbabylon/ordis_wormhole | Single-file HTML Ellis/Morris–Thorne lab | MIT |
| javirk/Wormhole-simulation; lennrt/Interstellar-Wormhole-Ray-Tracing (Mathematica) | Offline | none |
| oseiskar/black-hole (WebGL) | Per-pixel Schwarzschild | MIT; its Milky Way texture is CC BY-NC 2.0 |
| rantonels/starless | CPU black hole ray tracer | **GPL-3.0** (do not copy) |
| Motion4D / GeodesicViewer (Müller) | Research tools | GPL-3.0 / standard CPC non-profit / none (above) |
| Shadertoy | Many curved-space shaders, e.g. a general geodesic tracer at https://www.shadertoy.com/view/fdBGDz | Default **CC BY-NC-SA 3.0** unless the author says otherwise [S, secondary: godotshaders.com statements; shadertoy.com returned 403 to me]. Do not copy. |
| Verbraeck & Eisemann, "Interactive Black-Hole Visualization", IEEE TVCG 27(2), 2021 | Kerr; an adaptive grid maps the 360° view to the distorted sky, reused across camera orientations and interpolated along a path; real star catalogues [S: https://graphics.tudelft.nl/Publications-new/2020/VE20] | Paper |

The papers' equations are facts and free to implement. Their figures and text are CC BY-NC-SA or CC BY-NC-ND and should not be redistributed [S: figure captions in James et al.]. DNEG's high-resolution Saturn and galaxy images are offered "for use by students" (https://www.dneg.com/interstellar-wormhole/). Use our own procedural test skies.

---

## 3. Unreal implementation options

### 3.1 Material on a sphere proxy, as the black hole has

This is [I], modelled on `M_BlackHole` and `AStarBody::PlaceSurroundings` [U].

**Placement.** A new `AWormhole` actor owns a `LensVolume` sphere at each mouth. It is placed at scale k toward the camera so that it stays within `ProxyCm`. The material works in units of ρ, so the picture is unchanged by the scaling. C++ passes per frame:

- the camera's ℓ, as ζ = ρ/r(ℓ_c), (1 − ζ²) and the side;
- the mouth's centre;
- the rotation R;
- the tables as texture parameters, made with `UTexture2D::CreateTransient` as R32F with bilinear filtering and clamp addressing, plus HLSL copies of the mapping functions;
- the far sky's layer-2 list.

**Per pixel.**

1. Compute n̂, χ and t̂; σ = sin χ; then β.
2. Determine the side.
3. Compute ψ_∞ from G, H and F.
4. Compute the exit direction d = cos ψ_∞·n̂ + sin ψ_∞·t̂. If the ray went through, apply **d_far = −R d** (section 3.4).
5. Compute the footprint.
6. Evaluate the sky provider.

**Lens radius.** Lensing must be sub-pixel at the rim:

```
R_L ≳ max( ρ·√(π/(2θ_pix)) ,  4𝓜/θ_pix )
```

The first term is the Ellis tail and the second the 2𝓜/b tail, both [I]. For Interstellar at 1080p, 4𝓜/θ_pix ≈ 255ρ, so size the proxy dynamically. Exit early (opacity 0) where the deflection is below a quarter of a pixel. Keep the black hole's rim fade, which blends the lensed and straight directions.

**Opacity.** Opaque inside the disc, since the far sky replaces the background. Outside it, write the lensed near sky with the black hole's "nearer than the mouth" depth test, so ships in front stay visible.

**Limits.** Objects inside the lens sphere are drawn unlensed at their Euclidean positions. Translucent sort order with nebulae and the black-hole lens needs care: `SetTranslucentSortPriority`.

### 3.2 Post-process pass for a camera in the mouth or throat

When the camera is within a few ρ of the throat, or in the cylinder, its engine position stops meaning anything. In the cylinder r ≡ ρ, so the engine position does not move while ℓ does. Switch to a full-screen pass driven only by the camera's ℓ and orientation [I].

**Precedent** [U]. `M_PP_Warp` is an unbound `UPostProcessComponent` blendable on the pawn. It already synthesises `STAR_FN` per pixel and keeps the hull by depth with `NearExcludeCm` / `FarIncludeCm`. Build `M_PP_Wormhole` the same way, with the same HLSL as the proxy (one shared custom-node function block, as `black_hole_material.py` does), at **`BL_SceneColorBeforeBloom`** so it runs after TSR.

**Scene view extension.** `FSceneViewExtensionBase` with `SubscribeToPostProcessingPass` or `PrePostProcessPass_RenderThread` [U] is only needed for compute work. One example: rendering a low-resolution *lensed environment cube at the camera* each frame, to feed the ship's reflections and sky light during the passage. That is a later nicety.

**Hand-over.** Switch from proxy to post-process at a radius inside which nothing but the ship may exist; hide or freeze other actors within r < kρ while the camera is there. The two give identical pixels, so the switch is invisible.

### 3.3 The far side's stars and nearby system, from the far mouth's position

Section 2.2, layers 1, 2 and 3, covers this. In short:

- the background is analytic;
- every star and body of the far region is a CPU-computed list of bearings from the far mouth's universe position, which gives the near stars their parallax correctly;
- extended near content comes from a far rig capture in Stage 5.

Generate the far star system, which the game builds from a seed when a ship approaches, as soon as the ship enters the near mouth's lens sphere: through the wormhole the ship *is* approaching it. Recursion, a second wormhole seen through the first, is capped at one level [I].

### 3.4 A seamless passage

**State** [I]. Inside the larger lens sphere, the ship and camera carry wormhole coordinates:

- signed ℓ (+ on side A, − on side B);
- a unit vector n̂ in the shared sphere coordinates;
- the velocity and orientation in the local orthonormal frame (e_ℓ, e_θ, e_φ).

The engine position is derived from them: P = Mouth_side + r(ℓ)·(world image of n̂).

**Gluing** [I]. On side A, n̂ maps to n̂_A in world space; on side B it must map to **n̂_B = −R n̂_A** with R ∈ SO(3). Space stays orientable only if the gluing reverses the boundary spheres' induced orientation: the antipodal map has degree −1 on S², while a pure rotation n̂_B = R n̂_A would produce a non-orientable, mirror-making space. Tangent vectors map as derivatives of n̂, and e_ℓ flips from outward at A to inward at B. So a state vector crosses with world-frame map

```
M(n̂_A) = R · Rot_π(n̂_A)        (det M = +1: no parity flip)
```

Two choices of R:

- **R = I.** Every entry acts as a window: you enter A heading −n̂ and leave B heading −n̂. Your attitude arrives rolled 180° about the heading.
- **R = Rot_π(f), recommended default** with f the unit vector from A to B. Flying along ±f is a pure translation: you skip the straight path from A to B and carry on beyond B. Entries from the side come back out the same way, rotated 180° about f × n̂.

The same R enters the shader (d_far = −R d), so what is seen through the mouth always agrees with where the ship emerges.

**Crossing** [I]. When the *camera's* ℓ changes sign, all in one frame, before rendering:

1. Set the pawn's world position to the B-chart point: B + ρ n̂_B.
2. Apply M to its rotation, velocity, angular velocity and controller rotation.
3. Call `UFloatingOriginComponent::ShiftWorld` so the ship is back near the origin [U], and move `OriginUniversePosition` by the jump.
4. Flip which mouth is "near" in the lens shader.
5. Tell exploration and streaming, and the distant-star rescan, that a jump happened, as a warp arrival does.

**Why it does not pop.** The pixel colour is a function of (ℓ, direction in the local frame, the two sky providers). The two charts describe the same point, and the camera's world rotation changes by exactly the M the shader uses. The images at ℓ = 0⁺ and 0⁻ are identical. Check this in a test (section 4.3).

**What can still pop, and the fixes** [I]:

| Problem | Fix |
|---|---|
| The ship's lighting, as the near sun becomes the far one | Crossfade the two suns over |ℓ| ≲ a few ρ, weighting each by its sky's share of the camera's sphere, (1 ± cos χ_c)/2 (½ at the throat). Optionally drive the sky light from a lensed environment cube. |
| TSR or TAA history and motion blur, because the camera transform jumps | Flag a camera cut on that frame, or keep the in-throat pass after TSR, as recommended, so the lensed image has no history to smear. Find out which works better in testing. |
| World-space particles: RCS, streaks, Niagara near-camera effects | Shift them with the origin, as the floating origin presumably already does. |
| The ship mesh, which is drawn unlensed in the camera's chart | Fine while ship and camera-boom ≪ ρ. Recommend ρ ≫ ship size. A third-person camera may still be on side A while the ship's nose is through, and the error grows with ship/ρ. |
| Streaming | The far system must be generated before the crossing. The Fab plugin's *NotReady* has the same cause. |

### 3.5 The ship and its physics during the passage

All of this is [I].

- **Movement.** Inside the lens sphere, switch `UStarshipMovementComponent` to a wormhole mode. It integrates the planar geodesic equations of 1.2 for the ship's own state, with timelike paths in the ultrastatic metric following spatial geodesics at constant speed. Thrust is applied in the local orthonormal frame, and the optional Φ pull is added with g ≤ 10 m/s². Orientation is parallel-transported: relative to world axes it turns by (1 − r'(ℓ))·dψ about n̂ × v̂ as the ship moves round, which is zero in flat space and maximal at the throat.
- **Rules.**
  - Disable warp and collisions with ordinary actors inside the lens sphere.
  - Have the autopilot aim at b ≈ 0. Off-centre transits emerge deflected by G(β) − π.
  - Show a tidal-stress readout, γ²v²|r''|/r × ship length, and warn above the hull limit (1.5).
  - Save and load the wormhole state mid-transit.
- **Time.** Proper time equals coordinate time, so no clocks need adjusting.

---

## 4. Recommended design

### 4.1 Architecture

- **`FWormholeMetric`** (C++, plain): ρ, a, 𝓜 (or 𝒲), r, r' and r''; a reference RK4 tracer; quadratures; table builder (G and H 1D, F 2D); gluing math (R, M); tidal readout. Header-only, testable without the engine.
- **`AWormhole`** (pair of mouths): universe positions of A and B; R; lens proxies; sky providers (bright-object lists, near cube capture); table textures; generation hooks.
- **`M_Wormhole`** (proxy) and **`M_PP_Wormhole`** (post-process): one shared HLSL function block, built by `tools/planet_materials/wormhole_material.py` in the `uemat` style.
- **Movement and transit:** the wormhole mode in the ship movement component, and the crossing logic in the pawn or the wormhole actor.

### 4.2 Staged steps

Each step ends with something visible and testable.

1. **Stage 0: model and lab.**
   - Build: `FWormholeMetric` with its tables, plus a headless `Lab.Wormhole` command (in the spirit of `Lab.Land.Atlas`). It renders camera-sky PNGs on the CPU from the tables, with procedural test skies (coloured latitude–longitude grid, checkerboard, a ringed-planet disc).
   - **Visible:** a sheet reproducing the set-ups of the paper's Figs. 3, 7, 9, 11 and 13.
   - **Testable:** the automation tests in 4.3.
2. **Stage 1: the lens from outside.**
   - Build: `AWormhole` with a proxy sphere and `M_Wormhole`. Near side screen-space, like the black hole; far side analytic, with `STAR_FN` and a bright-object list from the far mouth. Debug commands to spawn a wormhole near the ship and to set ρ, a and 𝒲.
   - **Visible:** a disc showing the far stars, and an Einstein ring that hugs it and moves as the paper describes.
   - **Testable:** in-engine frames taken with `r.DumpingMovie 1` from fixed camera ℓ, compared with the lab render (same tables and sky) within a tolerance.
3. **Stage 2: sky providers and antialiasing.**
   - Build: analytic footprint, mip and fade-to-mean, edge coverage; a near-mouth HDR cube capture for off-screen exits; footprint-aware bright stars. Port the off-screen fix to `M_BlackHole`.
   - **Visible:** a clean ring and edge with no sparkle; lensed sky arriving from behind the camera; the same for the black hole.
   - **Testable:** a scripted orbit, measuring frame-to-frame luminance variance in a band round the ring against a supersampled lab reference; and a capture-cost measurement.
4. **Stage 3: the inside view, without crossing.**
   - Build: `M_PP_Wormhole` after TSR with the hull kept by depth; proxy-to-post-process hand-over; a debug mode that moves the camera in ℓ on side A, into the throat and back.
   - **Visible:** the Fig. 13 sequence, and the 90° split at the throat.
   - **Testable:** frames at matched ℓ against the lab; a hand-over frame-difference test.
5. **Stage 4: passage.**
   - Build: wormhole-mode movement, gluing R, the crossing with teleport, M and origin shift, far-system generation on approach, light crossfade, tidal readout and limits.
   - **Visible:** flying through seamlessly and arriving in the other system.
   - **Testable:** automation of a scripted transit. Images at ℓ = ±ε must match; position, velocity and orientation must be continuous in wormhole coordinates; arrival must not be "NotReady"; the round trip A→B→A must give back the original state.
6. **Stage 5: optional detail.**
   - Build: a far rig capture for the far system's planets; Φ pull; near-camera Niagara (dust glints at the mouth), following the project's rule that Niagara is for near-camera effects only; traffic AI using wormholes; star-chart integration.
   - **Visible and testable:** each item on its own.

### 4.3 Validation plan

**Automation tests** (under `Tests\`, e.g. `Slonk.Wormhole.*`). These are already prototyped in my check programs [N]:

1. **Metric.** 𝒲/𝓜 = 1.429527; r and r' continuous at |ℓ| = a; r'' jumps by 4/(π²𝓜); r'(ℓ) → 1 − 𝓜/r far away.
2. **Ellis closed forms.** Integrator against 2βK(β), 2K(1/β) and the incomplete forms, |Δψ| < 10⁻⁹. MSVC has `std::comp_ellint_1` and `std::ellint_1`; I used them.
3. **Sharp limit.** G → 2 arcsin β + (2a/ρ)β/√(1−β²) as 𝓜 → 0, within C·𝓜 ln(1/𝓜).
4. **Weak field.** Dneg deflection within 2% of 2𝓜/b at b = 100ρ; Ellis within 2% of (π/4)(ρ/b)².
5. **Classification.** Side = sign rule; disc edge at sin χ = ρ/r_c, both checked against tracing.
6. **Table accuracy.** Composed tables against direct tracing over random (r_c, χ), both branches, all the paper's parameter sets: on-screen shift < 0.5 arcmin, wrong sides = 0. Measured: 0.16 arcmin.
7. **Symmetry and gluing.** The view from −ℓ is the mirror of the view from ℓ with skies swapped; det M = +1; going through and back is the identity; the shader's −R matches the transit's M.
8. **Ship geodesic.** A coasting ship's through-deflection equals G(β) − π, and its speed is conserved to 10⁻⁹.
9. **Tides.** The readout matches γ²v² r''/r. Reproduce 657 m/s and 54 m/s for Interstellar's parameters.

**Reproducing the 2015 paper** (lab images, compared by eye and by counts), with the camera at ℓ = 6.25ρ + a unless stated [S for the parameters]:

- **Fig. 7.** 𝒲 = 0.05ρ; 2a = 0.01ρ, ρ and 10ρ. Check that the number of distinct through-images of a test source grows with a, that the new images appear alternately at opposite edges, and the order primary, secondary, tertiary.
- **Fig. 9.** 2a = ρ; 𝒲 = 0.014ρ and 0.43ρ. Check that the edge is undistorted at the small 𝒲, and that at the large 𝒲 the exterior is strongly lensed and the mouth is enlarged.
- **Fig. 3.** The embedding diagram for a/ρ = 1, 𝓜/ρ = 0.5, with 𝒲/ρ = 0.715 marked.
- **Figs. 11 and 12.** The Einstein ring for Interstellar's parameters. In a short orbit, two images of a star near the caustic should move in opposite directions round the ring. Check the ring radius against section 1.3's table: 9.83° against a disc of 8.16° at D = 6.25ρ.
- **Fig. 13.** Trip stills for a/ρ = 0.5, 𝒲/ρ = 0.05.

**In engine:** in-engine against the lab at fixed poses (Stage 1–3); temporal stability (Stage 2); the transit continuity test (Stage 4). Following the project's rule that odd renders are bugs first, check odd frames with the debug views before calling them physics.

### 4.4 Main risks and rough GPU costs

**Risks** [I]:

| Risk | Mitigation |
|---|---|
| The far side cannot be in the world (precision and world bounds) | Analytic layers first; the rig capture is the riskiest piece, so it comes last |
| Temporal artefacts on fast lensed motion near the ring | Post-process after TSR; Responsive AA on the proxy; analytic prefilter |
| Translucent ordering between wormhole lens, black-hole lens, nebulae and the warp post-process | Sort priorities and explicit tests |
| Popping at the crossing from lights, TSR history or particles | Section 3.4 |
| float32 precision near β = 1 | The 1 − β² form; tables in R32F |
| Same background star field on both sides | A design decision; flag it to William |
| Gameplay: tides make small wormholes impassable at speed; off-centre transits deflect | Parameter choice (section 1.5); autopilot aims at the centre |
| AI, save/load and streaming in transit | Explicit wormhole state; generate the far system early |
| Licence hygiene | Implement from the equations; do not copy GPL, CPC or CC-NC code or shaders |

**Rough GPU costs** [I]; all estimates, to measure:

| Item | Estimate |
|---|---|
| Current `M_BlackHole` | about 240 RK4 steps, ~10⁴ flops per covered pixel; full-screen at 1440p, a few ms on a mid-range GPU |
| `M_Wormhole` / `M_PP_Wormhole` per pixel | 3–6 table fetches, 1–3 cube fetches, `STAR_FN` (~30 ALU, more if supersampled), bright list N ≤ 32 (~10 ALU each), ~300–600 ALU in all: about 0.2–0.6 ms full-screen at 1440p on a current mid or high desktop GPU, and less when the lens covers part of the screen |
| Near cube capture (6×512², sparse emissive scene, heavy features off) | ~0.5–2 ms per capture, at ≤ 1 Hz |
| Far sky baking (if used) | one-off |
| Memory | tables < 50 KB; each 512 HDR cube with mips ≈ 17 MB |
| CPU table build | a few seconds per parameter set on a worker, then cached |

For reference, Bruneton's full black hole at 1080p on a GTX 960 spent 3 ms on stars, 0.8 ms on the disc and 1.1 ms on bloom [S].

---

## 5. Notes on the existing black hole that this work fixes

These are [I], from reading `black_hole_material.py` [U]:

- Escaped rays look up scene colour on screen and go dark off screen or behind the camera. The near-mouth cube plus analytic `STAR_FN` plus the bright list from section 2.2 fixes that for the black hole too.
- Its 240-step RK4 at h = 0.03 caps the sweep at about 7.2 rad, cutting off rays that wind more than once. A Bruneton-style table (deflection D(e, u) plus disc crossings U) would remove that limit and the per-pixel cost; that code is BSD-3 if wanted, and equally implementable from the paper.

---

## 6. Sources

**Papers and pages read or summarised:**

- James, von Tunzelmann, Franklin, Thorne, "Visualizing Interstellar's Wormhole", Am. J. Phys. (2015), DOI 10.1119/1.4916949. https://arxiv.org/abs/1502.03809 (CC BY-NC-SA 3.0); ar5iv equations https://ar5iv.arxiv.org/html/1502.03809; DNEG page https://www.dneg.com/interstellar-wormhole/ — full text read (pdftotext), equations from ar5iv.
- James et al., "Gravitational lensing by spinning black holes … Interstellar", CQG 32, 065001 (2015). https://arxiv.org/abs/1502.03808 — abstract.
- E. Bruneton, "Real-time High-Quality Rendering of Non-Rotating Black Holes" (2020). https://arxiv.org/abs/2010.08735 ; https://ebruneton.github.io/black_hole_shader/paper.pdf ; code https://github.com/ebruneton/black_hole_shader (BSD-3-Clause) — full text read.
- T. Müller, "Exact geometric optics in a Morris–Thorne wormhole spacetime", PRD 77, 044043 (2008). https://www.osti.gov/biblio/21039163 ; https://peeref.com/works/14621825 — abstract summaries.
- T. Müller, MTVis page. https://www.vis.uni-stuttgart.de/forschung/wissenschaftliche-visualisierung/relativistische-visualisierung/mtvis
- GeodesicViewer: https://www.visus.uni-stuttgart.de/forschung/publikationen/geodesicviewer/ ; https://github.com/tauzero7/GeodesicViewer ; Motion4D https://github.com/tauzero7/Motion4D ; CPC licence entry https://data.mendeley.com/datasets/9x4cnrrfx4 ; https://www.elsevier.com/about/policies-and-standards/open-access-licenses/elsevier-user/cpc
- Müller & Weiskopf 2010 page: https://www.vis.uni-stuttgart.de/forschung/wissenschaftliche-visualisierung/relativistische-visualisierung/distortion-of-the-stellar-sky-by-a-schwarzschild-black-hole
- Weiskopf, Schafhitzel, Ertl 2004: https://diglib.eg.org/handle/10.2312/CGF.v23i3pp625-634
- Verbraeck & Eisemann 2021: https://graphics.tudelft.nl/Publications-new/2020/VE20 ; https://virtual.ieeevis.org/year/2020/paper_f-scivis-1170.html
- Nakajima & Asada, "Deflection angle of light in an Ellis wormhole geometry", PRD 85, 107501 (2012). https://arxiv.org/abs/1204.3710
- Ellis–Bronnikov background: https://en.wikipedia.org/wiki/Ellis_wormhole ; https://en.wikipedia.org/wiki/Ellis_drainhole ; instability https://arxiv.org/abs/1805.02602
- Tidal constraint forms: Rahaman et al. https://arxiv.org/abs/1110.1572 (eq. 55, citing Morris & Thorne 1988); Kuhfittig https://arxiv.org/abs/2409.16184 (radial form, eq. 9).
- Morris & Thorne 1988, Am. J. Phys. 56, 395, DOI 10.1119/1.15620; Morris, Thorne & Yurtsever 1988, PRL 61, 1446 — cited, not read.
- SpaceEngine release notes: https://gogdb.org/product/2000350026/releasenotes
- Fab listings: https://www.fab.com/listings/db5a77b9-d2a8-4e39-86b5-ba86b667b66c ; https://www.fab.com/listings/734d4c47-65cc-4589-a729-314958312bdb

**Code repositories** (licences from the GitHub API):

- https://github.com/sirxemic/Interstellar
- https://github.com/zyddnys/wormhole-raytracer
- https://github.com/zyddnys/wormhole-realtime
- https://github.com/kbur-coder/wormhole3d
- https://github.com/Silvera0218/Real-time-3D-Wormhole-from-Visualizing-Interstellar-s-Wormhole-
- https://github.com/T-Lind/wormhole and https://t-lind.github.io/wormhole
- https://github.com/johnvsbabylon/ordis_wormhole
- https://github.com/javirk/Wormhole-simulation
- https://github.com/lennrt/Interstellar-Wormhole-Ray-Tracing
- https://github.com/oseiskar/black-hole
- https://github.com/rantonels/starless

**Shadertoy:**

- default licence, secondary sources: https://godotshaders.com/shader/seascape-shader/ and related godotshaders.com pages;
- geodesic tracer: https://www.shadertoy.com/view/fdBGDz, via https://sibaku.github.io/site/playground/shadertoy/geodesic_raytracer.

**UE 5.8 source** [U]:

- `Engine/Source/Runtime/Engine/Public/EngineDefines.h:41` (`UE_LARGE_WORLD_MAX`)
- `Engine/Source/Runtime/Engine/Classes/Components/SceneCaptureComponentCube.h`, `SceneCaptureComponent.h` (`ShowOnlyComponents`, `HiddenComponents`, `CaptureSource`, `bCaptureEveryFrame`, `bCaptureOnMovement`)
- `Engine/Classes/Engine/TextureRenderTargetCube.h` (`bHDR`, `bAutoGenerateMips`)
- `Engine/Classes/Components/PrimitiveComponent.h:715–718` (`bVisibleInSceneCaptureOnly`, `bHiddenInSceneCapture`)
- `Renderer/Private/SceneCaptureRendering.cpp:70` (`r.SceneCapture.CubeSinglePass`) and `:2021` (cube capture source)
- `Engine/Public/SceneViewExtension.h` (post-processing pass hooks)
- `Renderer/Private/PostProcess/PostProcessing.cpp` (material locations relative to the upscaler)

**Slonk source** [U]: `tools/planet_materials/black_hole_material.py`, `unreal/Source/Slonk/StarBody.cpp/.h`, `DistantStarsComponent.h`, `FloatingOriginComponent.h`, `StarSystem.h/.cpp`, `StarshipPawn.cpp`, `tools/ship_materials/stars_material.py`, `warp_materials.py`.

---

## Appendix A: numeric check outputs [N]

The checks were first run as standalone programs: RK4 in affine time with step 0.002·r, units ρ = 1, and the tail beyond ℓ = 3000–5000 added as arcsin(B/r). Stage 0 turned them into the automation tests `Slonk.Wormhole.*` on `Wormhole.h`, which reproduce every figure below.

```
W/M = 1.429527
Ellis beta=0.10..5.00: integrator vs closed form, worst |diff| = 3.05e-11 rad (sides correct)
Dneg  D=  6.25 r_c=7.0494 disc=8.1552 deg  ring=9.8295 deg  ring/disc=1.205
Dneg  D= 25.00 r_c=25.751 disc=2.2256 deg  ring=3.9128 deg  ring/disc=1.758  weak sqrt(2M/D)=3.0308
Dneg  D=100.00            disc=0.5690 deg  ring=1.7200 deg  ring/disc=3.023  weak=1.5154
Dneg  D=400.00            disc=0.1430 deg  ring=0.8060 deg  ring/disc=5.636  weak=0.7577
Ellis D=  6.25            disc=9.0903 deg  ring=16.635 deg  ring/disc=1.830  weak=15.580
Ellis D= 25.00            disc=2.2906 deg  ring=6.3500 deg  ring/disc=2.772  weak=6.1829
Ellis D=100.00            disc=0.5729 deg  ring=2.4794 deg  ring/disc=4.327  weak=2.4537
Ellis D=400.00            disc=0.1432 deg  ring=0.9777 deg  ring/disc=6.826  weak=0.9737
Dneg M=0.5 deflection at b=20/50/100: 0.04857/0.01963/0.00987  vs 2M/b 0.05/0.02/0.01
Through sweep at beta 0.9/0.99, camera 6.25+a: 2a=0.01: 2.51/3.61 rad; 2a=1: 4.56/10.56; 2a=10: 23.1/73.7
Composed tables (G,H 1024; F 64x64), 400 random rays each, worst on-screen shift (arcmin) by |beta-1| band
  2a=0.01 W=0.05: >0.1: 0.075  >0.01: 0.043  >0.001: 0.125  <0.001: 0.164   wrong sides 0/400
  2a=0.01 W=0.43: 0.142 0.062 0.156 0.160                                    wrong sides 0/400
  2a=1.00 W=0.05: 0.028 0.009 0.019 0.164                                    wrong sides 0/400
  2a=1.00 W=0.43: 0.108 0.020 0.022 0.160                                    wrong sides 0/400
Plain 2D (l_c, beta) table 64x256 (first attempt): errors of 15-80 arcmin near the throat -> rejected
Sharp limit (M=1e-4, 2a=1): G vs 2asin(b)+2a b/sqrt(1-b^2): diffs 1.8e-4, 1.0e-3, 3.3e-3 (beta 0.1, 0.5, 0.9)
Tides: Dneg rho=1 km, W=0.05 rho: r''/r = 1.159e-5 /m^2 -> 657 m/s for 1 g over 2 m (54 m/s over 300 m)
       Ellis rho=1 km: 1e-6 /m^2 -> 2236 m/s over 2 m (183 m/s over 300 m)
```
