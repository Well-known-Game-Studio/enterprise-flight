"""cloud_org_lab.py: the clouds' mesoscale organisation (unreal/Shaders/CloudOrg.ush) off the engine, in seconds.

python -I tools/planet_materials/cloud_org_lab.py [out dir]

Ports, bit for bit where it matters, the shader's pieces:
  - the lattice hash (SlonkVolumeFlash's: GiantDecks.ush);
  - SlonkEqBlend, the exact rank of (1 - w) u + w v for two independent uniform ranks;
  - SlonkPoissonRatio, (F1 / F2)^3 of a 3D Poisson process of 2 points a cell: exactly uniform at any point;
  - SlonkOrgStreets, the rows' phasor noise: 1 - |phase| / pi, uniform, a triangle wave across the rows, smooth across
    its lattice's planes.
Checks that each rank is uniform (Kolmogorov-Smirnov distance), that the column puffs' rank carried through a blend
with a pattern keeps the share of columns over any threshold (the cover the shell agrees with), measures how wide the
cells the lattice cuts on a plane are (PlanetBody.cpp sizes the lattice by it) and how far from its rim a closed cell's
rank reaches the rims' width (WorldClouds.ush sizes the rims by it), and writes cover masks of 400 km squares
(closed cells, open cells, streets, and the puffs alone, at the weight the shader gives them) as PNGs to look at.
"""
import math
import os
import struct
import sys
import zlib

import numpy as np

U32 = np.uint32


def hash_cell(c, salt=0):
    """GiantDecks.ush's lattice hash of integer cells c (N, 3), with a salt folded in."""
    ci = c.astype(np.int64).astype(np.int32).view(np.uint32)
    with np.errstate(over="ignore"):
        h = (ci[:, 0] * U32(73856093)) ^ (ci[:, 1] * U32(19349663)) ^ (ci[:, 2] * U32(83492791)) ^ U32(salt)
        h = (h ^ (h >> U32(13))) * U32(0x5bd1e995)
        h ^= h >> U32(15)
    return h


def hash_next(h, k):
    """A further hash from h (the k-th draw): h * 2654435761 + 0x9E3779B9 + k, mixed."""
    with np.errstate(over="ignore"):
        g = h * U32(2654435761) + U32(0x9E3779B9) + U32((k * 0x632BE5AB) & 0xFFFFFFFF)
        g ^= g >> U32(16)
        g *= U32(0x85EBCA6B)
        g ^= g >> U32(13)
        g *= U32(0xC2B2AE35)
        g ^= g >> U32(16)
    return g


def unit(h):
    return (h >> U32(8)).astype(np.float64) / 16777216.0


POISSON2_CDF = [0.135335, 0.406006, 0.676676, 0.857123, 0.947347, 0.983436]


def poisson_ratio(p, salt=1):
    """SlonkPoissonRatio: (F1/F2)^3 at the points p (N, 3), lattice units, 2 points a cell on average (capped at 6)."""
    base = np.floor(p)
    f1 = np.full(len(p), 1e9)
    f2 = np.full(len(p), 1e9)
    for dz in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                c = base + np.array([dx, dy, dz])
                h = hash_cell(c, salt)
                u = unit(h)
                count = np.zeros(len(p), dtype=np.int32)
                for t in POISSON2_CDF:
                    count += (u > t).astype(np.int32)
                for j in range(6):
                    g = hash_next(h, j + 1)
                    q = c + np.stack([unit(g), unit(hash_next(g, 7)), unit(hash_next(g, 11))], axis=1)
                    dd = np.sum((p - q) ** 2, axis=1)
                    live = j < count
                    dd = np.where(live, dd, 1e9)
                    nf2 = np.where(dd < f1, f1, np.minimum(f2, dd))
                    f1 = np.minimum(f1, dd)
                    f2 = nf2
    return np.clip((f1 / f2) ** 1.5, 0.0, 1.0), f2 > 1e8


def eq_blend(u, v, w):
    """SlonkEqBlend: the exact CDF of (1 - w) u + w v for independent uniform u, v: uniform again."""
    w = np.clip(w, 0.0, 1.0)
    a = np.maximum(w, 1.0 - w)
    b = np.maximum(np.minimum(w, 1.0 - w), 1e-4)
    x = (1.0 - w) * u + w * v
    r = np.where(x < b, x * x / (2 * a * b), np.where(x < a, (x - b / 2) / a, 1.0 - (1.0 - x) ** 2 / (2 * a * b)))
    return np.where(w <= 0.0, u, np.clip(r, 0.0, 1.0))


def streets(p, across, lam, salt=3, reach=False):
    """SlonkOrgStreets: rows along the wind lam apart, as a uniform rank: 1 - |the phasor's phase| / pi. Eight kernels a
    cell on a lattice of 3.4 lam, each window reaching 0.95 of a cell along the wind and up and 0.36 across, so within
    the 27 cells searched. p (N, 3) in km, across (N, 3) unit vectors across the rows. With reach=True, also how many
    kernels reach each point."""
    cell = 3.4 * lam
    pl = p / cell
    base = np.floor(pl)
    z = np.zeros((len(p), 2))
    hits = np.zeros(len(p), dtype=np.int32)
    up = p / np.linalg.norm(p, axis=1, keepdims=True)
    along_dir = np.cross(across, up)
    along_dir /= np.linalg.norm(along_dir, axis=1, keepdims=True)
    for dz in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                c = base + np.array([dx, dy, dz])
                h = hash_cell(c, salt)
                for j in range(8):
                    g = hash_next(h, j + 1)
                    q = (c + np.stack([unit(g), unit(hash_next(g, 7)), unit(hash_next(g, 11))], axis=1)) * cell
                    r = p - q
                    al = np.sum(r * along_dir, axis=1) / (0.95 * cell)
                    ac = np.sum(r * across, axis=1) / (0.36 * cell)
                    ar = np.sum(r * up, axis=1) / (0.95 * cell)
                    win = np.clip(1.0 - (al * al + ac * ac + ar * ar), 0.0, 1.0) ** 2
                    hits += (win > 0.0).astype(np.int32)
                    ph = 2 * np.pi * np.sum(r * across, axis=1) / lam + 2 * np.pi * unit(hash_next(g, 13))
                    z[:, 0] += win * np.cos(ph)
                    z[:, 1] += win * np.sin(ph)
    u = 1.0 - np.abs(np.arctan2(z[:, 1], z[:, 0])) / np.pi
    return (u, hits) if reach else u


def streets_seams(lam=6.0, lines=24, seed=3):
    """The largest change of the streets' rank between two points 6 m apart where they straddle a plane of the kernels'
    lattice (where a search block's edge falls), beside the 99.9th percentile of the change elsewhere, along lines due
    north at 20 to 60 degrees of latitude, the rows north to south."""
    rng = np.random.default_rng(seed)
    at_planes, elsewhere = [], []
    rkm = 6371.0
    for _ in range(lines):
        lat0, lon = math.radians(rng.uniform(20, 60)), rng.uniform(0, 2 * math.pi)
        lats = lat0 + np.arange(3000) * (0.006 / rkm)
        p = np.stack([np.cos(lats) * math.cos(lon), np.cos(lats) * math.sin(lon), np.sin(lats)], axis=1) * rkm
        u = streets(p, np.tile(np.array([-math.sin(lon), math.cos(lon), 0.0]), (len(p), 1)), lam)
        step = np.abs(np.diff(u))
        b = np.floor(p / (3.4 * lam))
        plane = np.any(b[1:] != b[:-1], axis=1)
        at_planes += list(step[plane])
        elsewhere += list(step[~plane])
    return max(at_planes), float(np.percentile(elsewhere, 99.9))


def cell_diameter(n=400, size=32.0):
    """The mean width (as a circle's of the same area) of the cells SlonkPoissonRatio's lattice cuts on a plane, in
    lattice units: the owners of the nearest point counted over a square."""
    t = (np.arange(n) + 0.5) / n * size
    x, y = np.meshgrid(t, t)
    p = np.stack([x.ravel(), y.ravel(), np.full(n * n, 17.37)], axis=1)
    base = np.floor(p)
    best = np.full(len(p), 1e9)
    owner = np.zeros(len(p), dtype=np.int64)
    for dz in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                c = base + np.array([dx, dy, dz])
                h = hash_cell(c, 1)
                u = unit(h)
                count = sum((u > t_).astype(np.int32) for t_ in POISSON2_CDF)
                for j in range(6):
                    g = hash_next(h, j + 1)
                    q = c + np.stack([unit(g), unit(hash_next(g, 7)), unit(hash_next(g, 11))], axis=1)
                    dd = np.where(j < count, np.sum((p - q) ** 2, axis=1), 1e9)
                    key = ((c[:, 0].astype(np.int64) * 1000 + c[:, 1].astype(np.int64)) * 1000 + c[:, 2].astype(np.int64)) * 10 + j
                    better = dd < best
                    best = np.where(better, dd, best)
                    owner = np.where(better, key, owner)
    area = size * size / len(np.unique(owner))
    return 2.0 * math.sqrt(area / math.pi)


def rim_reach(n=200000, seed=5):
    """The closed cells' rank as the shader writes it (1 - SlonkPoissonRatio, each cell's own brightness blended in at
    0.2) on a plane, against the distance from the rim (the bisector of the nearest two points, taken in the plane), in
    lattice spacings: the rank on a rim itself (median), and how far out it reaches 0.25 (median; WorldClouds.ush sizes
    the rims by it)."""
    rng = np.random.default_rng(seed)
    p = np.column_stack([rng.random(n) * 40, rng.random(n) * 40, np.full(n, 17.37)])
    base = np.floor(p)
    f1 = np.full(n, 1e9)
    f2 = np.full(n, 1e9)
    q1 = np.zeros((n, 3))
    q2 = np.zeros((n, 3))
    g1 = np.zeros(n, dtype=np.uint32)
    for dz in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                c = base + np.array([dx, dy, dz])
                h = hash_cell(c, 1)
                u = unit(h)
                count = sum((u > t).astype(np.int32) for t in POISSON2_CDF)
                for j in range(6):
                    g = hash_next(h, j + 1)
                    q = c + np.stack([unit(g), unit(hash_next(g, 7)), unit(hash_next(g, 11))], axis=1)
                    dd = np.where(j < count, np.sum((p - q) ** 2, axis=1), 1e9)
                    b1 = dd < f1
                    b2 = (~b1) & (dd < f2)
                    q2 = np.where(b1[:, None], q1, np.where(b2[:, None], q, q2))
                    f2 = np.where(b1, f1, np.where(b2, dd, f2))
                    q1 = np.where(b1[:, None], q, q1)
                    f1 = np.where(b1, dd, f1)
                    g1 = np.where(b1, g, g1)
    rank = eq_blend(1.0 - np.clip((f1 / f2) ** 1.5, 0.0, 1.0), unit(hash_next(g1.astype(np.uint32), 5)), 0.2)
    nrm = q2 - q1
    span = np.linalg.norm(nrm, axis=1)
    inplane = np.linalg.norm(nrm[:, :2] / span[:, None], axis=1)
    x = (f2 - f1) / (2.0 * span) / np.maximum(inplane, 1e-6)
    return float(np.median(rank[x < 0.005])), float(np.median(x[np.abs(rank - 0.25) < 0.008]))


def ks(x):
    """Kolmogorov-Smirnov distance of x from the uniform on [0, 1]."""
    s = np.sort(np.asarray(x).ravel())
    n = len(s)
    i = np.arange(1, n + 1)
    return float(max(np.max(i / n - s), np.max(s - (i - 1) / n)))


def value_noise(p, scale_km, seed):
    """A smooth stand-in for the column puffs (the cloud volume's Perlin-Worley, some 5 km across): trilinear value noise
    of two octaves, raw (unsaturated, as the plan ranks it)."""
    out = np.zeros(len(p))
    for octave, (s, amp) in enumerate(((scale_km, 0.65), (scale_km / 2.3, 0.35))):
        pl = p / s + seed * 13.7 + octave * 3.1
        b = np.floor(pl)
        f = pl - b
        f = f * f * (3 - 2 * f)
        acc = np.zeros(len(p))
        for dz in (0, 1):
            for dy in (0, 1):
                for dx in (0, 1):
                    w = (f[:, 0] if dx else 1 - f[:, 0]) * (f[:, 1] if dy else 1 - f[:, 1]) * (f[:, 2] if dz else 1 - f[:, 2])
                    acc += w * unit(hash_cell(b + np.array([dx, dy, dz]), 977 + octave))
        out += amp * acc
    return (out - 0.5) * 2.2 + 0.5


def write_png(path, img):
    """A greyscale PNG of img (H, W) in 0..1."""
    h, w = img.shape
    raw = b"".join(b"\x00" + bytes((np.clip(img[y], 0, 1) * 255 + 0.5).astype(np.uint8)) for y in range(h))
    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 0, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def patch(rkm=6371.0, size_km=400.0, n=400, lat=35.0):
    """Points (n*n, 3) in km on the sphere over a size_km square at a latitude, and the local east and north."""
    la = math.radians(lat)
    up = np.array([math.cos(la), 0.0, math.sin(la)])
    east = np.array([0.0, 1.0, 0.0])
    north = np.cross(up, east)
    t = (np.arange(n) + 0.5) / n - 0.5
    x, y = np.meshgrid(t * size_km, t * size_km)
    d = up[None, :] * rkm + x.reshape(-1, 1) * east + y.reshape(-1, 1) * north
    d = d / np.linalg.norm(d, axis=1, keepdims=True)
    return d * rkm, east, north


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    os.makedirs(out, exist_ok=True)
    rng = np.random.default_rng(7)
    ok = True

    # (a) Uniformity.
    u = rng.random(400000)
    v = rng.random(400000)
    for w in (0.05, 0.3, 0.5, 0.7, 0.95):
        d = ks(eq_blend(u, v, w))
        print(f"EqBlend w {w:.2f}: KS {d:.4f}")
        ok &= d < 0.005
    chain = eq_blend(eq_blend(u, v, 0.4), rng.random(400000), 0.3)
    print(f"EqBlend chain: KS {ks(chain):.4f}")
    pts = rng.random((60000, 3)) * 300.0
    r, miss = poisson_ratio(pts)
    print(f"Poisson ratio: KS {ks(r):.4f}, second nearest beyond the searched cells {miss.mean() * 100:.2f}%")
    ok &= ks(r) < 0.01 and miss.mean() < 0.005
    p, east, north = patch(n=300)
    across = np.tile(north, (len(p), 1))
    s = streets(p, across, 6.0)
    print(f"Streets: KS {ks(s):.4f}")
    ok &= ks(s) < 0.01
    seam, smooth = streets_seams()
    print(f"Streets across their lattice's planes: largest step {seam:.4f} (elsewhere 99.9% under {smooth:.4f})")
    ok &= seam < 0.02
    d = cell_diameter()
    print(f"Cells cut on a plane: some {d:.3f} of the lattice across (PlanetBody.cpp takes 0.74)")
    ok &= abs(d - 0.74) < 0.03
    on_rim, at25 = rim_reach()
    print(f"Closed cells' rank: {on_rim:.3f} on a rim, 0.25 some 1/{1 / at25:.1f} of the lattice out (WorldClouds.ush takes some 0.04 and 1/20)")
    ok &= on_rim < 0.08 and abs(1.0 / at25 - 20.0) < 4.0
    _, hits = streets(p, across, 6.0, reach=True)
    print(f"Streets: points no kernel reaches {np.mean(hits == 0) * 100:.4f}%, kernels reaching a point on average {hits.mean():.1f}")
    ok &= np.mean(hits == 0) < 1e-4

    # (b) Cover kept: the puffs' rank carried through a blend with the pattern and back through their quantile, over a
    # square 1600 km wide (some 3000 cells: over fewer, the share any one square's cells happen to cover strays by more
    # than the bound, the blend kept or not).
    p, east, north = patch(size_km=1600.0, n=800)
    x0 = value_noise(p, 5.0, 1)
    xs = np.sort(x0)
    F = lambda x: np.interp(x, xs, (np.arange(len(xs)) + 0.5) / len(xs))
    Q = lambda q: np.interp(q, (np.arange(len(xs)) + 0.5) / len(xs), xs)
    cells, _ = poisson_ratio(p / 37.0)
    for w in (0.3, 0.6, 0.7, 0.85):
        N = Q(eq_blend(F(x0), 1.0 - cells, w))
        worst = max(abs(np.mean(np.clip(N, 0, 1) > 1 - c) - np.mean(np.clip(x0, 0, 1) > 1 - c)) for c in np.linspace(0.1, 0.95, 18))
        print(f"cover kept, w {w:.2f}: worst |difference| {worst:.4f}")
        ok &= worst < 0.01

    # (c, d) Cover masks of 400 km squares, 1 km a pixel, beside the puffs alone.
    p, east, north = patch(n=400)
    x0 = value_noise(p, 5.0, 1)
    xs = np.sort(x0)
    F = lambda x: np.interp(x, xs, (np.arange(len(xs)) + 0.5) / len(xs))
    Q = lambda q: np.interp(q, (np.arange(len(xs)) + 0.5) / len(xs), xs)
    rk = F(x0)
    closed, _ = poisson_ratio(p / 37.0, salt=1)
    opened, _ = poisson_ratio(p / 63.0, salt=2)
    st = streets(p, np.tile(north, (len(p), 1)), 6.0)
    def mask(U, w, c):
        N = np.clip(Q(eq_blend(rk, U, w)), 0, 1)
        return (N > 1 - c).reshape(400, 400).astype(np.float64)
    for name, U, w, c in (("puffs_c45", rk, 0.0, 0.45), ("closed_c90", 1.0 - closed, 0.7, 0.9), ("closed_c70", 1.0 - closed, 0.7, 0.7),
                          ("open_c45", opened, 0.7, 0.45), ("streets_c35", st, 0.7, 0.35)):
        m = mask(U, w, c)
        write_png(os.path.join(out, f"org_{name}.png"), m)
        print(f"{name}: cover {m.mean():.3f} (puffs alone {np.mean(np.clip(x0, 0, 1) > 1 - c):.3f})")
    print("all checks pass" if ok else "SOME CHECKS FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
