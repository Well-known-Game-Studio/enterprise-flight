"""Builds M_PlanetTerrain and its Dry, Water and Far specializations for UPlanetTerrainComponent.

The mesh carries the height field: positions, smooth normals and per-vertex biome data (UV0 = height/relief and
slope, UV1 = moisture and rock, UV2 = ice and canyon (negative canyon encodes glacial thickness, on bergs 2 and relative height), UV3 = lineae (or, under nought, how the ground lies where the
land is shaped by its water: -(3 + lie) / 2, -1 a rib to 1 a hollow) and forest cover, UV4 and UV5 = the land model's
nearest river (how far across it, signed, in its half-widths; whether it has that river all about it; whether it is
in its water) and, in UV5.x, a salt crust, UV6 = how sheltered from the sea's waves the shore is
and how salt the water beside it (the land model's coasts; one more than that in a wide channel's own water), UV7.x = negative glacial supply on ice, otherwise a bed of reeds (how likely a clump stands there), UV7.y = the sea's and a lake's depth under their water in km,
signed (their edge to the pixel; 0 on a chunk with none of it), colour = crater, the sea's water (0 in a lake's;
a river's is drawn from UV4 and UV5), canyon wall, alpha
the stratum). On a strange world with a geology of its own (GeoKind over 0: EGeology, PlanetTerrain.h) the
lineae's place in the vertex carries that geology's mark instead, and the material draws it in the world's two geology
colours: a crystal field clear on its tops and deep on its walls, a pan cracked into polygons, a terrace's stone with a
pool on every tread, a spire's banded rock, a plain of glass crazed with pale lines. The material only
shades: it picks layer colours from those, adds a periodic detail bump that stays continuous across chunks (the
chunk origin modulo the noise period arrives through custom primitive data 0..2, the cell size in 3, the origin over
the radius in 4..6 and its tile of the period in whole periods in 7..9), and fades each noise octave out once it is
smaller than a pixel. Every lattice in noise space has a whole number of cells to the period, so the look carries on
across a wrap; the settlements are drawn in planet space instead, as SlonkCities places the towns.

Run with the editor open and no play session:  python3 tools/planet_materials/terrain_material.py
This script is the material's source: change the graph here, not in the editor (a rebuild undoes an edit made there).
To see whether the asset has drifted from it:  python3 tools/ue_mcp/matgraph.py check tools/planet_materials/terrain_material.py M_PlanetTerrain
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

BASE_NAME = "M_PlanetTerrain"
NAME = BASE_NAME


# A second custom node that only defines functions: its body returns at once and the closing brace the compiler
# adds ends a dummy function, so everything between is at file scope and the main node (compiled after it, since
# it takes this node's output as an input) can call it. The texture sets are sampled per hashed lattice cell:
# each 20 m cell of a planet-local lattice (two lattices, offset by half a cell, blended by distance to their
# centres so no cell edge shows) gets its own rotation and offset in a frame tied to the ground (radial up, a
# hashed heading), and the set is projected triplanar in that frame, so 5 m tiles never line up into a quilt
# and cliff faces get the beds horizontal. Beyond a few kilometres the sets fade out and the procedural noise
# above carries the look, as it did before.
FUNCS = r"""
return 0.0;
}
// The template emits every custom node twice, for the pixel and the vertex stage, once a node feeds the world
// position offset; the functions are defined on the first pass only and the dummy that swallows the closing
// brace takes a different name each time.
#ifndef SLONK_FUNCS
#define SLONK_FUNCS
#define SLONK_TEX_FLIPY (-1.0)
void SlonkCellFrame(int3 c, uint salt, float3 U, out float3 E, out float3 N2, out float2 off)
{
    uint hh = ((uint)c.x * 73856093u) ^ ((uint)c.y * 19349663u) ^ ((uint)c.z * 83492791u) ^ (salt * 2654435761u);
    hh = (hh ^ (hh >> 13)) * 0x5bd1e995u; hh ^= hh >> 15;
    float ang = (float)(hh & 0xffffu) / 65535.0 * 6.2831853;
    off = float2((float)((hh >> 16) & 0xffu), (float)((hh >> 24) & 0xffu)) / 255.0;
    float3 E0 = normalize(cross(abs(U.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0), U));
    float3 N0 = cross(U, E0);
    E = E0 * cos(ang) + N0 * sin(ang);
    N2 = cross(U, E);
}
void SlonkProj(Texture2D bc, SamplerState bcs, Texture2D nr, SamplerState nrs,
    float3 d, float3 dpx, float3 dpy, float3 T, float3 B, float3 A, float2 off, float tileCm, float wgt,
    inout float3 obc, inout float3 on, inout float3 oorm)
{
    float2 uv = float2(dot(d, T), dot(d, B)) / tileCm + off;
    float2 ux = float2(dot(dpx, T), dot(dpx, B)) / tileCm;
    float2 uy = float2(dot(dpy, T), dot(dpy, B)) / tileCm;
    float4 c = Texture2DSampleGrad(bc, bcs, uv, ux, uy);
    float4 n = Texture2DSampleGrad(nr, nrs, uv, ux, uy);
    float2 txy = n.rg * 2.0 - 1.0;
    float tz = sqrt(saturate(1.0 - dot(txy, txy)));
    obc += wgt * c.rgb;
    on += wgt * (T * txy.x + B * (SLONK_TEX_FLIPY * txy.y) + A * tz);
    oorm += wgt * float3(n.b, n.a, c.a);
}
float SlonkCell(Texture2D bc, SamplerState bcs, Texture2D nr, SamplerState nrs,
    float3 p, float3 dpx, float3 dpy, float3 U, float3 Nn, float cellCm, float tileCm, float periodCm, uint salt, float shift,
    inout float3 obc, inout float3 on, inout float3 oorm)
{
    float3 q = p / cellCm + shift;
    float3 fl = floor(q); float3 fr = q - fl - 0.5;
    int3 c = (int3)fl & ((int)(periodCm / cellCm) - 1);
    float3 E, N2; float2 off;
    SlonkCellFrame(c, salt, U, E, N2, off);
    float3 d = fr * cellCm;
    float w = 1.0 - smoothstep(0.56, 0.68, length(fr));
    if (w <= 0.0) { return 0.0; }
    float3 a = abs(float3(dot(Nn, E), dot(Nn, N2), dot(Nn, U)));
    a = a * a; a = a * a; a = a * a;
    a = max(a - 0.05 * max(a.x, max(a.y, a.z)), 0.0); a /= (a.x + a.y + a.z);
    float3 cbc = 0, cn = 0, corm = 0;
    if (a.z > 0.0) { SlonkProj(bc, bcs, nr, nrs, d, dpx, dpy, E, N2, U, off, tileCm, a.z, cbc, cn, corm); }
    if (a.x > 0.0) { float s = dot(Nn, E) < 0.0 ? -1.0 : 1.0; SlonkProj(bc, bcs, nr, nrs, d, dpx, dpy, N2 * s, U, E * s, off.yx, tileCm, a.x, cbc, cn, corm); }
    if (a.y > 0.0) { float s = dot(Nn, N2) < 0.0 ? -1.0 : 1.0; SlonkProj(bc, bcs, nr, nrs, d, dpx, dpy, E * -s, U, N2 * s, off + 0.37, tileCm, a.y, cbc, cn, corm); }
    obc += w * cbc; on += w * cn; oorm += w * corm;
    return w;
}
void SlonkLayer(Texture2D bc, SamplerState bcs, Texture2D nr, SamplerState nrs,
    float3 meanBC, float3 p, float3 dpx, float3 dpy, float3 U, float3 Nn, float periodCm, float nearFade, uint salt,
    out float3 bcMod, out float3 nrm, out float3 oorm)
{
    float3 bcN = 0, nN = 0, ormN = 0;
    float w0 = SlonkCell(bc, bcs, nr, nrs, p, dpx, dpy, U, Nn, 2048.0, 512.0, periodCm, salt, 0.0, bcN, nN, ormN);
    float w1 = SlonkCell(bc, bcs, nr, nrs, p, dpx, dpy, U, Nn, 2048.0, 512.0, periodCm, salt + 7u, 0.5, bcN, nN, ormN);
    float wN = w0 + w1; bcN /= wN; nN /= wN; ormN /= wN;
    // Where the two lattices crossfade, the sum of two unrelated patches loses contrast; restore the deviation
    // from the mean by the blend's variance loss.
    float k = rsqrt((w0 * w0 + w1 * w1) / (wN * wN));
    bcN = meanBC + (bcN - meanBC) * k;
    ormN = float3(0.75, 0.85, 0.5) + (ormN - float3(0.75, 0.85, 0.5)) * k;
    nN = Nn + (nN - Nn) * k;
    bcMod = lerp(1.0, min(bcN / meanBC, 1.5), 0.75 * nearFade);
    nrm = (nN - Nn) * nearFade;
    oorm = lerp(float3(1.0, 0.85, 0.5), ormN, nearFade);
}
// Swell: four Gerstner waves with integer wave numbers across the noise period (so the field wraps with the
// chunk origins), deep-water dispersion in cm, amplitude scaled by swellCm. Returns the displacement in the
// (T, B, up) frame and the surface normal in the same frame.
void SlonkGerstner(float2 pu, float time, float periodCm, float swellCm, out float3 disp, out float3 nrm)
{
    const float2 K[4] = { float2(100.0, 70.0), float2(180.0, -60.0), float2(0.0, 256.0), float2(-300.0, 400.0) };
    const float A[4] = { 0.55, 0.3, 0.25, 0.12 };
    const float Q = 0.55;
    disp = 0; float2 dn = 0; float dz = 0;
    [unroll] for (int i = 0; i < 4; i++)
    {
        float2 k = 6.2831853 * K[i] / periodCm;
        float kl = length(k); float2 d = k / kl;
        float w = sqrt(981.0 * kl);
        float ph = dot(k, pu) - w * time;
        float a = A[i] * swellCm;
        float sn, cs; sincos(ph, sn, cs);
        disp.xy += d * (Q * a * cs); disp.z += a * sn;
        dn += d * (kl * a * cs); dz += Q * kl * a * sn;
    }
    nrm = normalize(float3(-dn, 1.0 - dz));
}
// How much of the sea's swell a lake has: a fifth. Its waves have some tens of km to grow over, not an ocean's thousands,
// and with the whole of it a lake seen from a few hundred metres up was a lattice of the same four waves from shore to shore.
// (sea: the colour's green, 1 at a corner in the sea's water and 0 at one in a lake's; between them as the surface lies.)
float SlonkSwellShare(float sea) { return lerp(0.2, 1.0, saturate(sea)); }
// Rain on standing water (rate: mm an hour of liquid reaching the ground): rings where its drops land. Two lattices of
// 36 cm cells turned against each other; a drop lands in a cell once a cycle (0.7 to 1.2 s, each cell its own) at a place
// and a time its hash gives, in the share of cells the rain's rate strikes (all of them from 6 mm an hour): a jet thrown
// up where it struck for the first tenth of a second, and rings a few millimetres high spreading to 11 cm and dying away.
// Returns the slope of the water it makes (cm per cm along q).
float2 SlonkRainRings(float2 q, float time, float rate)
{
    float2 g = 0;
    float share = saturate(rate / 6.0);
    [unroll] for (int L = 0; L < 2; L++)
    {
        float2 ql = L == 0 ? q : mul(float2x2(0.7986, -0.6018, 0.6018, 0.7986), q) + 17.0;
        float2 c = ql / 36.0; float2 cf = floor(c);
        uint2 ci = uint2(int2(cf) + 1048576);
        uint h = ci.x * 73856093u ^ ci.y * 19349663u ^ (uint)(L + 1) * 83492791u;
        h = (h ^ (h >> 13)) * 0x5bd1e995u; h ^= h >> 15;
        float period = 0.7 + 0.5 * (float)(h & 1023u) / 1023.0;
        float cyc = time / period + (float)((h >> 10) & 1023u) / 1023.0;
        float age = frac(cyc);
        uint hn = (h ^ ((uint)(int)floor(cyc) * 2654435761u)) * 0x27d4eb2du; hn ^= hn >> 15;
        if ((float)(hn & 4095u) / 4095.0 >= share) { continue; }
        float2 at = (cf + 0.3 + 0.4 * float2((float)((hn >> 12) & 255u), (float)((hn >> 20) & 255u)) / 255.0) * 36.0;
        float2 v = ql - at;
        float d = length(v);
        float x = d - 11.0 * sqrt(age);
        float e = exp(-x * x / 4.0) * (1.0 - age);
        float dh = 0.3 * e * (2.1 * cos(2.1 * x) - 0.5 * x * sin(2.1 * x));
        dh -= 0.55 * d * exp(-d * d / 1.44) * (1.0 - smoothstep(0.0, 0.12, age));
        float2 gl = v * (dh / max(d, 0.5));
        // (Back from the turned lattice's axes to q's.)
        g += L == 0 ? gl : mul(float2x2(0.7986, 0.6018, -0.6018, 0.7986), gl);
    }
    return g;
}
// The settlements' hash (SlonkCities' Mix and Hash01).
uint SlonkMix(uint a, uint b) { uint h = a ^ (b + 0x9e3779b9u + (a << 6) + (a >> 2)); h = (h ^ (h >> 13)) * 0x5bd1e995u; return h ^ (h >> 15); }
float SlonkU(uint h) { return (float)(h & 0xffffu) / 65535.0; }
// A level's weight at a settlement's point (at: the pixel less the point, in the level's cells), by the nearest of the level's
// points about the pixel (pts: each less the pixel, in cells): SlonkCities' WeightOf there.
float SlonkWeightNear(float3 pts[12], int n, float3 at, float from, float to)
{
    float best = to;
    [loop] for (int i = 0; i < n; i++) { float3 dp = pts[i] + at; best = min(best, dot(dp, dp)); }
    return 1.0 - smoothstep(from, to, best);
}
// Value noise on a lattice in a settlement's own frame: smooth, 0..1, a hash a corner (SlonkCities' Value2).
float SlonkValue2(float2 q, uint h)
{
    float2 f = floor(q); float2 u = q - f; u = u * u * (3.0 - 2.0 * u);
    int2 i = (int2)f;
    float a = SlonkU(SlonkMix(SlonkMix(h, (uint)i.x), (uint)i.y));
    float b = SlonkU(SlonkMix(SlonkMix(h, (uint)(i.x + 1)), (uint)i.y));
    float c = SlonkU(SlonkMix(SlonkMix(h, (uint)i.x), (uint)(i.y + 1)));
    float d = SlonkU(SlonkMix(SlonkMix(h, (uint)(i.x + 1)), (uint)(i.y + 1)));
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}
// Parks and the ground not built on yet in a settlement of some size, at a point in its frame (cm from its heart along
// its grid's axes): patches a few hundred metres across where its people left the forest standing, none at its very
// heart, few in the middle and more toward the edge; a village has none. 0 built on, 1 forest. SlonkCities' ParkOf mirrors this: its builders keep
// off the parks and the scatter grows trees in them.
float SlonkParkOf(float2 l, float radiusCm, uint h)
{
    float size = smoothstep(45000.0, 120000.0, radiusCm);
    if (size <= 0.0) { return 0.0; }
    float d = length(l) / (radiusCm * 1.05 + 2500.0);
    float n = 0.65 * SlonkValue2(l / 30000.0, SlonkMix(h, 61u)) + 0.35 * SlonkValue2(l / 12000.0, SlonkMix(h, 62u));
    float t = 0.66 + 0.3 * (1.0 - smoothstep(0.0, 0.2, d)) - 0.28 * smoothstep(0.55, 1.0, d);
    return size * smoothstep(t, t + 0.12, n);
}
// A settlement's clearing at a point (rel: the point less the settlement's point; up: the settlement's up): its own
// ground out to its radius (as SlonkCities builds on it and the scatter keeps its trees off it), then its fields, out to
// a forest's edge wandering between 1.08 and 1.88 times that by a noise of its own seed (so each has a shape of its own,
// with a spinney left standing or a glade beyond here and there); never past capCm, a cell of its level. Its parks and
// unbuilt ground (SlonkParkOf) keep their forest about its heart, less toward its rim and none past it (there they drew
// a disc of specks from the air). SlonkCities' ClearingOf mirrors this, number for number.
float SlonkClearingOf(float3 rel, float3 up, float radiusCm, uint h, float capCm)
{
    float3 r = rel - up * dot(rel, up);
    float d = length(r);
    float rb = radiusCm * 1.05 + 2500.0;
    if (d >= min(rb * 1.9, capCm)) { return 0.0; }
    float3 e = cross(float3(0.0, 0.0, 1.0), up);
    e = dot(e, e) > 1e-12 ? normalize(e) : float3(1.0, 0.0, 0.0);
    float3 n = cross(up, e);
    // (The grid's axes, as the builder lays them: FTownFrame.)
    float ang = SlonkU(SlonkMix(h, 11u)) * 3.14159265;
    float3 gx = e * cos(ang) + n * sin(ang); float3 gy = cross(up, gx);
    float2 l = float2(dot(r, gx), dot(r, gy));
    float w = 0.7 * SlonkValue2(l / (1.3 * rb), SlonkMix(h, 51u)) + 0.3 * SlonkValue2(l / (0.4 * rb), SlonkMix(h, 52u));
    float edge = min(rb * (1.08 + 0.8 * saturate((w - 0.2) / 0.6)), capCm);
    float park = SlonkParkOf(l, radiusCm, h) * (1.0 - smoothstep(0.55, 0.9, d / rb));
    return (1.0 - smoothstep(0.5 * (rb + edge), edge, d)) * (1.0 - park);
}
// A town's own ways, number for number as PlanetCities.cpp's FWays::TownClearance lays them for its builders: how far
// a point at (x, y) in the town's frame is from the edge of the nearest, cm (below 0 on one). style 3: a grown town's
// ring ways halfway between its rings of pods (one lobed shape scaled ring by ring) and its spokes, logarithmic
// spirals out from the plaza (plaza is 1 inside it); 1 and 2: a village's lanes or a hamlet's paths, wandering out
// from its heart.
float SlonkTownWays(float x, float y, uint H, float style, bool isCity, float radiusCm, out float plaza)
{
    plaza = 0.0;
    float r = length(float2(x, y)); float A = atan2(y, x);
    if (style > 2.5)
    {
        float ring = 3200.0 + 1200.0 * SlonkU(SlonkMix(H, 17u));
        float lobes = SlonkU(SlonkMix(H, 0x50u)) * 6.2831853;
        float k0 = isCity ? 2.0 : 1.0;
        float rings = max(k0, floor(radiusCm / ring));
        float hw = isCity ? 350.0 : 250.0;
        float w = 1.0 + 0.18 * sin(3.0 * A + lobes);
        float rho = r / (ring * w);
        float inner = k0 - 0.5;
        float kk = clamp(round(rho - 0.5), k0 - 1.0, rings);
        float ringClr = abs(rho - (kk + 0.5)) * ring * w - hw;
        if (rho < inner) { plaza = 1.0; return ringClr; }
        if (rho > rings + 0.5) { return ringClr; }
        float ns = 3.0 + (float)(SlonkMix(H, 0x52u) % 3u);
        float phi0 = SlonkU(SlonkMix(H, 0x53u)) * 6.2831853;
        float tw = SlonkU(SlonkMix(H, 0x54u)) < 0.5 ? -0.55 : 0.55;
        float sector = 6.2831853 / ns;
        float d0 = A - phi0 - tw * log(rho / inner);
        float dl = d0 - sector * round(d0 / sector);
        return min(ringClr, r * abs(dl) / sqrt(1.0 + tw * tw) - hw);
    }
    bool stone = style > 1.5;
    float vr = min(radiusCm, stone ? 18000.0 : 40000.0);
    float r0 = stone ? 500.0 : 1200.0;
    if (r < r0) { return r0 - r; }
    if (r > vr) { return r - vr; }
    float nl = stone ? 2.0 + (float)(SlonkMix(H, 0x60u) % 2u) : 3.0 + (float)(SlonkMix(H, 0x60u) % 3u);
    float p0 = SlonkU(SlonkMix(H, 0x61u)) * 6.2831853;
    float lw = stone ? 300.0 : 600.0, lam = stone ? 1800.0 : 2600.0, hw = stone ? 75.0 : 175.0;
    float ramp = smoothstep(0.0, 3000.0, r);
    float best = 1e9;
    [loop] for (int l = 0; l < 5; l++)
    {
        if ((float)l >= nl) { break; }
        uint hl = SlonkMix(H, 0x62u + (uint)l);
        float phil = p0 + 6.2831853 * (float)l / nl + (SlonkU(hl) - 0.5) * 1.8849556 / nl;
        float psi = SlonkU(SlonkMix(hl, 5u)) * 6.2831853;
        float da = A - phil; da -= 6.2831853 * round(da / 6.2831853);
        if (abs(da) > 1.5707963) { best = min(best, max(r0, r - lw) - hw); continue; }
        float lat = lw * sin(r / lam + psi) * ramp;
        best = min(best, abs(r * sin(da) - lat) - hw);
    }
    return best;
}
// The road a pixel lies on between its two nearest town points (ap: the pixel less the nearest, ab: the second less
// the nearest, both across the ground), as FWays::RoadClearance: out of the town it starts from (townR), straight for
// a grid-building people (style 0), an S-curve for a grown one (3), winding for the early ages (1, 2). How far from
// its edge, cm (below 0 on it).
float SlonkRoad(float3 ap, float3 ab, float3 U, uint hA, uint hB, float style, float townR)
{
    float L2 = max(dot(ab, ab), 1.0); float L = sqrt(L2);
    float t = saturate(dot(ap, ab) / L2);
    float3 perp = normalize(cross(U, ab));
    float sgn = (SlonkMix(hA ^ hB, 0x70u) & 1u) != 0u ? 1.0 : -1.0;
    float st = sin(6.2831853 * t);
    float off = 0.0, hw = 450.0;
    if (style > 2.5) { off = 0.12 * st; hw = 300.0; }
    else if (style > 1.5) { off = 0.06 * st + 0.03 * sin(18.849556 * t); hw = 75.0; }
    else if (style > 0.5) { off = 0.05 * st + 0.025 * sin(12.566371 * t); hw = 200.0; }
    float along = dot(ap, ab) / L, lat = dot(ap, perp);
    float curve = length(float2(along - t * L, lat - sgn * off * L)) - hw;
    return t * L < townR ? max(curve, townR - t * L) : curve;
}
float SlonkTexFuncsEnd1(FMaterialPixelParameters Parameters)
{
#else
float SlonkTexFuncsEnd2(FMaterialVertexParameters Parameters)
{
#endif
    return 0.0;
"""

# The vertex shader side: the swell as geometry on the water vertices, within a few kilometres.
WPO_CODE = r"""
float3 p = LP + float3(OX, OY, OZ);
// (The sea's and a lake's water: UV7.y, its depth there, over 0.)
float water = UV7.y > 0.0 ? 1.0 : 0.0;
// Frozen sea (SeaIce, a tidally locked world's far side) lies still: the ice runs over the water at the vertex.
float fade = (1.0 - smoothstep(80000.0, 250000.0, distance(Cam, WP))) * water * (1.0 - SeaIce * smoothstep(0.4, 0.7, UV2.x));
if (fade <= 0.001) { return float3(0, 0, 0); }
float3 U = normalize(float3(ORX, ORY, ORZ) + LP / PlanetRadiusCm);
float3 aU = abs(U); float2 pu; float3 Tw, Bw;
if (aU.x >= aU.y && aU.x >= aU.z) { pu = p.yz; Tw = float3(0, 1, 0); Bw = float3(0, 0, 1); }
else if (aU.y >= aU.z) { pu = p.xz; Tw = float3(1, 0, 0); Bw = float3(0, 0, 1); }
else { pu = p.xy; Tw = float3(1, 0, 0); Bw = float3(0, 1, 0); }
float3 d, n;
SlonkGerstner(pu, Time, NoisePeriodCm, SwellCm * SlonkSwellShare(Col.g), d, n);
return (Tw * d.x + Bw * d.y + U * d.z) * fade;
"""

# Shared HLSL: inputs are the custom node's pins. Value noise on a wrapped integer lattice: periodic in NoisePeriodCm.
CODE = r"""
float3 p = LP + float3(OX, OY, OZ);
float hN = UV0.x; float slope = UV0.y; float wet = UV1.x; float rock = UV1.y; float berg = step(1.5, UV2.x);
#if defined(SLONK_TERRAIN_WATER) || defined(SLONK_TERRAIN_DRY)
berg = 0.0;
#endif
float ice = saturate(UV2.x); float canyon = max(UV2.y, 0.0) * (1.0 - berg);

float tongue = saturate(-UV2.y) * (1.0 - berg);
float crater = Col.r; float wall = Col.b; float strat = ColA * 8.0;
// The sea's and a lake's edge to the pixel (UV7.y: on a chunk with any of their water, each vertex's depth under it in km,
// below zero on the land beside it): where that crosses zero between the vertices, straight across a triangle however
// coarse. (All 0 on a chunk with none of that water.) Its edge is softened over the half pixel inside it, and none of
// it lies on the land: past the shore's own triangles the ground goes to a kilometre under nought in one step, and the half
// pixel of water along that step was a faint line on the land about every lake and sea.
float wD = UV7.y; float wDpx = max(fwidth(wD), 1e-9);
float water = wD > 0.0 ? saturate(0.5 + wD / wDpx) : 0.0;
// The land model's rivers. Linear between the points, the distance across a river (UV4.x, in its half-widths, signed by
// the side) is exact along a straight stretch however coarse the mesh, so the river is drawn to the pixel from it, as far
// off as it is seen and with no steps at its banks: at least a pixel and a half wide, and fainter the narrower it is than
// that (by the root of it, with the bars along it: rBars, below). Only where the triangle is the one river's (UV4.y over
// nothing: a corner of it has that river all about it, so all three have it); where it is not (where rivers meet), from
// whether each corner is in its water (UV5.y).
float rS = UV4.x;
float rPx = max(fwidth(rS), 1e-4);
float rHw = max(1.0, 0.75 * rPx);
float rCov = saturate(0.5 + (rHw - abs(rS)) / rPx) / sqrt(rHw);
float rIn = saturate(0.5 + (UV5.y - 0.5) / max(fwidth(UV5.y), 1e-4));
#if defined(SLONK_TERRAIN_DRY)
water = 0.0;
#elif defined(SLONK_TERRAIN_WATER)
water = 1.0;
#else
water = max(water, UV4.y > 1e-4 ? rCov : rIn);
#endif
float dist = max(distance(Cam, WP), 1.0);
float3 Nn = normalize(N);
float3 T1 = normalize(cross(Nn, abs(Nn.x) < 0.9 ? float3(1, 0, 0) : float3(0, 1, 0)));
float3 T2 = cross(Nn, T1);

// Five octaves of value noise from 16 m down to 1 m (the mesh carries everything coarser, the texture sets everything finer), with the gradient
// taken analytically from the trilinear weights so the bump costs one lattice lookup per octave. Each octave is
// weighted out as it drops below a pixel. The octave values are kept for the texturing below. Each octave has a whole
// number of cells to the noise period (655, doubling: cells of 1600.9 cm down to 100.05 cm) and wraps its index by
// that count, so the noise is periodic and a chunk whose origin has wrapped matches its neighbour.
float fb0 = 0, norm = 0, amp = 1.0;
float3 gfb = 0;
float val[5]; float wgt[5];
// Fine terrain relief is hidden under open water. Keep it for river
// eddies, tidal shallows and floating ice. Fade before skipping octaves.
float coveredBed = smoothstep(0.002, 0.019, wD) * saturate(Col.g)
    * (1.0 - saturate(ice * 3.0 + UV4.y + UV5.y + UV6.x));
#if defined(SLONK_TERRAIN_FAR)
float detailReach = 0.0;
#else
float detailReach = 1.0 - smoothstep(65000.0, 185000.0, dist);
#endif
[unroll] for (int k = 0; k < 5; k++)
{
    int wrap = 655 << k;
    float cs = NoisePeriodCm / (float)wrap;
    float w = saturate(cs / (dist * 0.0045) - 0.35);
    if (k >= 2) { w *= (1.0 - coveredBed) * detailReach; }
    [branch] if (w <= 0.0)
    {
        val[k] = 0.5; wgt[k] = 0.0;
        norm += amp; amp *= 0.6;
        continue;
    }
    float3 q = p / cs;
    float3 fl = floor(q); float3 t = q - fl; float3 sm = t * t * (3.0 - 2.0 * t); float3 dsm = 6.0 * t * (1.0 - t);
    int3 c0 = ((int3)fl % wrap + wrap) % wrap;
    int3 c1 = c0 + 1;
    c1 -= (int3)(c1 == wrap) * wrap;
    float h[8];
    [unroll] for (int i = 0; i < 8; i++)
    {
        int3 c = int3((i & 1) ? c1.x : c0.x, (i & 2) ? c1.y : c0.y, (i & 4) ? c1.z : c0.z);
        uint hh = ((uint)c.x * 73856093u) ^ ((uint)c.y * 19349663u) ^ ((uint)c.z * 83492791u) ^ ((uint)k * 2654435761u);
        hh = (hh ^ (hh >> 13)) * 0x5bd1e995u; hh ^= hh >> 15;
        h[i] = (float)(hh & 0xffffu) / 65535.0;
    }
    float x00 = lerp(h[0], h[1], sm.x), x10 = lerp(h[2], h[3], sm.x), x01 = lerp(h[4], h[5], sm.x), x11 = lerp(h[6], h[7], sm.x);
    float y0 = lerp(x00, x10, sm.y), y1 = lerp(x01, x11, sm.y);
    float v = lerp(y0, y1, sm.z);
    float3 g;
    g.x = lerp(lerp(h[1] - h[0], h[3] - h[2], sm.y), lerp(h[5] - h[4], h[7] - h[6], sm.y), sm.z) * dsm.x;
    g.y = lerp(x10 - x00, x11 - x01, sm.z) * dsm.y;
    g.z = (y1 - y0) * dsm.z;
    val[k] = v; wgt[k] = w;
    fb0 += (v - 0.5) * amp * w; gfb += g / cs * amp * w;
    norm += amp; amp *= 0.6;
}
fb0 /= norm; gfb /= norm;
float crack = (1.0 - abs(val[3] - 0.5) * 2.0) * wgt[3];

// Jittered dots: one hashed disc per lattice cell of size cellCm, present in a fraction `density` of the cells,
// centred anywhere in the middle of its cell with a hashed radius, so no lattice shows. Returns coverage 0..1.
// (A function would need a separate custom node; the loop runs twice inline, scrub then stones.)
// The scrub dots are copied on the CPU: SlonkScatter::ScrubDotAt and ScrubZoneAt (TerrainScatter) stand a bush on each
// one. A change to their cell count, salt, gate, centre or radius here, or to the scrub zone below, goes there too.
// Each lattice has a whole number of cells to the noise period (about 450 cm and 180 cm a cell) and wraps its index
// by that count, so it is periodic: a chunk whose origin has wrapped draws the same dots as its neighbour.
float dotsA = 0, dotsB = 0;
[unroll] for (int kd = 0; kd < 2; kd++)
{
    int nc = kd == 0 ? 2330 : 5825;
    float cellCm = NoisePeriodCm / (float)nc;
    float wd = saturate(cellCm / (dist * 0.0045) - 0.35);
    [branch] if (wd <= 0.0 || coveredBed >= 1.0) { continue; }
    float3 q = p / cellCm; float3 fl = floor(q); float3 fr = q - fl;
    int3 c = ((int3)fl % nc + nc) % nc;
    uint hh = ((uint)c.x * 73856093u) ^ ((uint)c.y * 19349663u) ^ ((uint)c.z * 83492791u) ^ ((uint)(kd + 31) * 2654435761u);
    hh = (hh ^ (hh >> 13)) * 0x5bd1e995u; hh ^= hh >> 15;
    float gate = (float)(hh & 0xffu) / 255.0;
    float3 ctr = float3((float)((hh >> 8) & 0xffu), (float)((hh >> 16) & 0xffu), (float)((hh >> 24) & 0xffu)) / 255.0 * 0.5 + 0.25;
    float rad = 0.12 + 0.13 * (float)((hh >> 4) & 0xffu) / 255.0;
    // Distance in the tangent plane only: the third lattice axis is the radial one and would clip discs.
    float3 d = fr - ctr; d -= Nn * dot(d, Nn);
    float cov = 1.0 - smoothstep(rad * 0.6, rad, length(d));
    if (kd == 0) dotsA = (gate < 0.35 ? cov : 0.0) * wd; else dotsB = (gate < 0.3 ? cov : 0.0) * wd;
}

// Coarse value noise for the soil's patchiness by day: 3, 6 and 12 cells to the noise period (3.5 km, 1.7 km and
// 0.9 km), the index wrapped by that count, so the patches tile with the period and carry on across a wrap.
// One separate 164 m octave breaks up cliff exposures and drift margins.
// Keep the original three-octave field for vegetation and ground cover.
float cn = 0, cnorm = 0, camp = 1.0, weathered = 0.0;
[unroll] for (int kc = 0; kc < 4; kc++)
{
    int wrapc = kc == 3 ? 64 : (3 << kc);
    float ccs = NoisePeriodCm / (float)wrapc;
    float3 q = p / ccs; float3 fl = floor(q); float3 fr = q - fl; fr = fr * fr * (3.0 - 2.0 * fr);
    int3 c0 = ((int3)fl % wrapc + wrapc) % wrapc;
    int3 c1 = c0 + 1;
    c1 -= (int3)(c1 == wrapc) * wrapc;
    float h[8];
    [unroll] for (int i = 0; i < 8; i++)
    {
        int3 c = int3((i & 1) ? c1.x : c0.x, (i & 2) ? c1.y : c0.y, (i & 4) ? c1.z : c0.z);
        uint hh = ((uint)c.x * 73856093u) ^ ((uint)c.y * 19349663u) ^ ((uint)c.z * 83492791u) ^ ((uint)(kc + 11) * 2654435761u);
        hh = (hh ^ (hh >> 13)) * 0x5bd1e995u; hh ^= hh >> 15;
        h[i] = (float)(hh & 0xffffu) / 65535.0;
    }
    float v = lerp(lerp(lerp(h[0], h[1], fr.x), lerp(h[2], h[3], fr.x), fr.y), lerp(lerp(h[4], h[5], fr.x), lerp(h[6], h[7], fr.x), fr.y), fr.z);
    if (kc == 3) { weathered = (v - 0.5) * (1.0 - smoothstep(8.0e5, 2.5e6, dist)); }
    else { cn += (v - 0.5) * camp; cnorm += camp; camp *= 0.5; }
}
// The patches repeat with the noise period (about 10.5 km); from far enough off that a period is a few tens of pixels the
// repeat reads as a woven grid laid over the whole world (an icy moon from orbit showed it, its ice letting a share of
// the soil through), so they fade to their mean as the period shrinks on screen: whole within about 6 km, gone past 26 km.
float cfade = saturate(NoisePeriodCm / (dist * 0.0045) / 30.0 - 0.3);
cn = cn / cnorm * cfade + 0.5;

// Layers.
// Steep enough to be bare: from about 12 degrees, wholly by 33, in the mountains, on walls and crater rims, and where it
// is dry; on wet lowland hills, their soil held by what grows on it, from about 30 degrees, wholly by 45 (else every
// valley's side under the hills read as a dark band of rock).
float steepBare = saturate(slope * 7.0 - 0.15);
float steepHeld = saturate((slope - 0.134) * 6.5);
float held = saturate(wet * 2.0 - 0.2) * (1.0 - saturate(rock * 2.5 + canyon * 3.0 + wall * 3.0 + crater * 2.0));
float steep = lerp(steepBare, steepHeld, held);
float cliff = smoothstep(0.3, 0.55, slope);
// Bare rock where it is steep or mountainous; canyon floors are sediment, not rock.
float rocky = saturate(rock * 0.7 + steep * 1.2 + crater * 0.5);
float sediment = canyon * (1.0 - smoothstep(0.03, 0.3, slope + 0.08 * fb0));
// Where the rock shows its face: from about 18 degrees, wholly by 30, ragged by the land's own noise. Under that a range's
// ground is what has come down off it: broken rock and dust. All one colour from foot to crest, the ranges were dunes.
float ragged = 0.09 * fb0 + 0.04 * (val[0] - 0.5) * wgt[0];
// (How it lies in the land about it, where the land is shaped by its water: UV3.x under nought, -1 high on a rib to 1 low in a
// hollow. A rib shows its rock on gentler slopes, a hollow keeps what has come down into it on steeper.)
float lieOn = (GeoKind < 0.5 && UV3.x < -0.5) ? 1.0 : 0.0;
float lie = lieOn * clamp(-2.0 * UV3.x - 3.0, -1.0, 1.0);
ragged -= 0.02 * lie;
float face = smoothstep(0.05, 0.13, slope + ragged) * (1.0 - sediment);
// Turf, where it rains enough and anything grows, over the gentler of that ground, giving out up the slopes and where it is
// drier; and none on the ribs and crests, level though a crest is: a green line ran along every ridge.
float living = saturate(TreeLife * 3.0);
float turf = living * saturate(wet * 1.8 - 0.35) * (1.0 - smoothstep(0.03, 0.1, slope + ragged)) * smoothstep(0.3, 0.55, cn + 0.4 * fb0) * (1.0 - smoothstep(0.6, 0.9, rock));
turf *= lerp(1.0, smoothstep(-0.45, 0.0, lie), lieOn);
rocky *= 1.0 - 0.75 * turf * saturate(rock * 2.0) * (1.0 - wall);
// (And the crests of a range are bare, whatever soil lies below them.)
rocky = max(rocky, 0.85 * smoothstep(0.35, 0.8, -lie) * saturate(rock * 3.0) * (1.0 - sediment));
// (And show their rock's face, level as they are, or each is a pale line of debris between its darker flanks.)
face = max(face, smoothstep(0.35, 0.8, -lie) * saturate(rock * 3.0) * (1.0 - sediment));
float3 soil = lerp(LandColor2, LandColor, saturate(wet * 1.2 - rocky * 0.3));
// (Short and brown up on a range, where it is turf and not meadow. And duller on any slope: as bright as a meadow, the grass
// between the woods and the rock drew lime lines. SlonkScatter::GrassOnSlope mirrors the second for the tufts.)
soil *= lerp(float3(1.0, 1.0, 1.0), float3(0.66, 0.58, 0.55), turf * saturate(rock * 2.0));
soil *= lerp(float3(1.0, 1.0, 1.0), float3(0.74, 0.7, 0.72), living * smoothstep(0.006, 0.05, slope) * saturate(wet * 1.5) * (1.0 - turf * saturate(rock * 2.0)));
// Its beds: each some 150 to 500 m thick, dipping and waving over kilometres with the patches, of a tone of its own, dark or
// pale, warm or cold; on its faces alone. (One paler stripe every 220 m, from 12 degrees up, drew every smooth hill's
// contour lines on it, like a map's.)
float bedAt = hN * ReliefCm / 26000.0 + fb0 * 0.5 + (cn - 0.5) * 4.0;
bedAt += 0.8 * sin(bedAt * 0.83 + 1.3);
float bedIn = frac(bedAt); float bedNo = floor(bedAt);
float bedA = frac(sin(bedNo * 12.9898 + 4.1) * 43758.5453), bedB = frac(sin((bedNo + 1.0) * 12.9898 + 4.1) * 43758.5453);
float bedTone = lerp(bedA, bedB, smoothstep(0.7, 1.0, bedIn));
// (Fading to their mean as one comes down to a few pixels. And as far as a world's rock was laid in beds at all (Beds): a moon's
// never was.)
float bedSeen = saturate(26000.0 / (dist * 0.0045) / 3.0 - 0.3) * Beds;
bedTone = lerp(0.5, bedTone, bedSeen);
// (As dark as rock is, a quarter of the light sent back by its faces on the mean and a third by its debris, where a world's own
// rock is paler; one as dark already stays as it was, or a moon's craters sank into its plains. And a crust of ice, paler than
// any rock, is no rock: as it was, with no beds. SlonkScatter::RockShade mirrors this for the boulders.)
float rockLum = max(dot(MountainColor, float3(0.3, 0.59, 0.11)), 0.02);
float iceRock = smoothstep(0.6, 0.7, rockLum);
float3 facec = MountainColor * min(0.245 / rockLum, 0.9) * (0.64 + 0.72 * bedTone) * lerp(float3(0.92, 1.0, 1.08), float3(1.14, 0.98, 0.84), bedTone);
float3 debris = lerp(MountainColor, LandColor2, 0.45);
// (Nor paler than most of its own rock: a dry world's dust is far paler than that, and its craters sank into its plains too.)
debris *= min(min(0.33, 0.85 * rockLum) / max(dot(debris, float3(0.3, 0.59, 0.11)), 0.02), 1.0) * (0.9 + 0.24 * (fb0 + 0.5) + 0.33 * (cn - 0.5));
facec = lerp(facec, MountainColor * 0.9, iceRock);
debris = lerp(debris, MountainColor * 0.85, iceRock);
// Tilted layers and cross joints in exposed highland rock. Integer
// frequencies in the wrapped planet coordinates meet across chunk seams.
// Filter the narrow fractures before they become subpixel contour lines.
float alpineMask = lieOn * smoothstep(45000.0, 190000.0, hN * ReliefCm)
    * (1.0 - iceRock) * (1.0 - sediment) * (1.0 - water);
float3 foldUV = p / NoisePeriodCm;
float dipPhase = dot(foldUV, float3(7.0, -4.0, 5.0)) + 1.7 * cn;
float dipWave = sin(6.2831853 * dipPhase);
float jointPhase = dot(foldUV, float3(41.0, 63.0, -29.0)) + 0.57 * dipWave + 0.52 * fb0 + 1.8 * weathered;
float faultLine = abs(frac(jointPhase) - 0.5);
float faultWidth = clamp(fwidth(jointPhase), 0.008, 0.40);
float fissure = (1.0 - smoothstep(0.012, 0.035 + faultWidth, faultLine))
    * (1.0 - smoothstep(0.04, 0.24, faultWidth));
fissure *= smoothstep(0.015, 0.23, weathered + fb0) * (1.0 - smoothstep(6.0e4, 3.5e5, dist));
float lamina = bedAt * 3.2 + 0.32 * dipWave + 0.8 * fb0 + 1.65 * weathered;
float bedding = (1.0 - smoothstep(0.03, 0.17, abs(frac(lamina) - 0.5)))
    * (1.0 - smoothstep(0.045, 0.27, fwidth(lamina)));
bedding *= smoothstep(0.0, 0.26, -weathered - 0.4 * fb0);
float outcropMask = alpineMask * saturate(rocky * 1.4) * face;
float3 stoneTint = lerp(float3(0.64, 0.72, 0.82), float3(0.96, 0.88, 0.80), bedTone);
facec *= lerp(1.0, stoneTint * (1.0 - 0.20 * fissure - 0.15 * bedding * Beds + 0.24 * weathered), outcropMask);
debris *= lerp(1.0, float3(0.87, 0.91, 0.96), alpineMask * rocky);
float3 rockc = lerp(debris, facec, face);
rockc = lerp(rockc, rockc * float3(1.25, 0.9, 0.72), saturate(canyon * 1.5) * 0.7);
// Use one continuous exposure for rock colour and the triplanar texture
// weights. Dust accumulates on sheltered steps, scoured lips stay bare.
float strataRock = saturate(Beds) * (1.0 - saturate(GroundRegime.x + GroundRegime.y + GroundRegime.z))
    * (1.0 - water) * (1.0 - iceRock) * (1.0 - step(0.5, GeoKind) * smoothstep(0.1, 0.5, UV3.x));
float slopeDust = strataRock * (1.0 - smoothstep(0.055, 0.37, slope))
    * saturate(0.38 + 0.48 * lie - 0.67 * weathered - 0.65 * fb0);
float rockEdge = rocky * (1.0 - rocky);
rocky = saturate(rocky + rockEdge * strataRock * (1.1 * weathered + 1.35 * fb0 - 0.30 * lie));
rocky *= 1.0 - 0.36 * slopeDust;
float onwall = smoothstep(0.02, 0.79, wall) * (1.0 - sediment);
// Sedimentary cliffs only. Keep snow, wet sediment and other crusts on
// their own material responses. Use the same mask at each detail level.
float sandstone = strataRock * max(onwall, smoothstep(0.19, 0.56, slope) * rocky)
    * (1.0 - sediment) * (1.0 - smoothstep(0.18, 0.66, ice));
float crackShade = 0.0;
{
    // Sample neighbouring beds across each contact. Always meet at a
    // 50/50 mix, even if the projected width spans several pixels.
    // A regional dip carries over to neighbouring mesas. Vary the
    // thickness of individual beds instead of repeating the same bands
    // from the top of every tower. Integer wave vectors wrap with foldUV.
    float tiltR = sin(6.2831853 * (dot(foldUV, float3(-3., 5., 2.)) + 0.71 * cn));
    float foldR = (0.46 * tiltR + 0.21 * dipWave + 1.42 * (cn - 0.5)) * cfade;
    float lensR = sin(1.81 * strat + 2.7 * foldR + 0.62 * dipWave);
    float courseR = clamp(strat + strataRock * (foldR + 0.31 * lensR
        + 0.52 * weathered + 0.14 * fb0), 0.0, 7.999);
    float gradR = min(0.49, 0.19 + 0.75 * fwidth(courseR));
    float contactR = floor(courseR + 0.5);
    float2 pairR = clamp(float2(contactR - 1.0, contactR), 0.0, 7.0);
    float2 mineralR = frac((pairR * (pairR * 47.0 + 83.0) + 37.0) / 251.0);
    float blendR = smoothstep(-gradR, gradR, courseR - contactR);
    float pigmentR = lerp(mineralR.x, mineralR.y, blendR);
    float3 paleR = float3(0.63, 0.52, 0.40);
    float3 ironR = float3(0.47, 0.255, 0.16);
    float3 bed = lerp(paleR, ironR, smoothstep(0.14, 0.68, pigmentR));
    // Iron-rich beds grade into pale sand where they have weathered
    // away. A cool seam survives intermittently on the exposed wall.
    float oxideR = smoothstep(0.19, 0.78, cn + 0.53 * weathered - 0.18 * dipWave + 0.26 * fb0);
    float holdR = smoothstep(-0.18, 0.44, 0.24 * tiltR + weathered + 0.23 * lensR - 0.34 * fb0);
    float3 hostR = lerp(float3(0.58, 0.44, 0.326), float3(0.43, 0.237, 0.146), oxideR);
    bed = lerp(bed, float3(0.35, 0.315, 0.29), smoothstep(0.58, 0.95, pigmentR)
        * (1.0 - strataRock * (0.85 - 0.66 * holdR)));
    bed = lerp(bed, hostR, strataRock * (0.73 - 0.52 * holdR));
    bed = lerp(MountainColor * (0.65 + 0.3 * pigmentR), bed, strataRock);
    // Crossing joint sets are interrupted by softer courses. Integer
    // frequencies give the same phases on both sides of a coordinate wrap.
    // Keep the fracture direction independent of the fine grain. Feeding
    // that grain back into the phase traced closed loops around every bump.
    float2 phaseR = float2(dot(foldUV, float3(123., 189., -87.)) + 0.24 * dipWave + 0.34 * weathered,
        dot(foldUV, float3(-231., 92., 168.)) + 0.43 * weathered + 0.23 * tiltR);
    float2 pixelR = clamp(fwidth(phaseR), 0.001, 0.45);
    float2 linesR = (1.0 - smoothstep(0.004, 0.026 + pixelR, abs(frac(phaseR) - 0.5)))
        * (1.0 - smoothstep(0.035, 0.22, pixelR));
    float cutR = max(linesR.x * smoothstep(0.38, 0.79, bedTone + fb0 - 0.27 * holdR),
                     linesR.y * smoothstep(0.34, 0.73, 0.38 + weathered - fb0 + 0.19 * lensR));
    crackShade = onwall * strataRock * face * (1.0 - smoothstep(7.0e4, 3.0e5, dist))
        * saturate(0.64 * cutR + 0.23 * fissure + 0.21 * bedding);
    // Iron stains follow discontinuous, dipping beds. Vary their vertical
    // separation in metres using height, independent of the texture tiles.
    float seamHeight = hN * ReliefCm / 1420.0;
    float seamPhase = seamHeight + 0.41 * sin(1.34 * seamHeight + 2.9 * cn)
        + 0.53 * dipWave + 0.13 * fb0 + 0.43 * weathered;
    float seamWidth = fwidth(seamPhase);
    float seamBand = smoothstep(0.12, 0.63, 0.5 + 0.5 * sin(6.2831853 * seamPhase));
    float stain = (seamBand - 0.5) * (1.0 - smoothstep(0.07, 0.37, seamWidth))
        * smoothstep(0.18, 0.69, 0.49 + weathered + 0.62 * fb0);
    bed *= 0.91 + 0.21 * bedTone + 0.27 * weathered + 0.15 * fb0;
    // Broad, discontinuous bleaching follows the local bedding. Its
    // thickness and colour vary independently of the narrow iron seams.
    float washR = 0.21 * seamHeight + 0.24 * foldR + 0.31 * weathered + 0.14 * lensR
        + 0.23 * sin(0.54 * seamHeight + 3.1 * foldR) + 0.19 * sin(0.31 * seamHeight + 2.8 * cn);
    float paleBandR = sin(6.2831853 * washR) * (1.0 - smoothstep(0.08, 0.34, fwidth(washR)));
    float bleachR = smoothstep(-0.2, 0.87, paleBandR + 0.34 * fb0) * holdR
        * smoothstep(-0.16, 0.39, weathered + 0.37 * lensR - 0.36 * tiltR);
    bed *= 1.0 + sandstone * (stain * float3(0.059, 0.15, 0.19)
        + (bleachR - 0.12) * float3(0.082, 0.14, 0.17));
    float3 scree = lerp(bed, debris, 0.58);
    float3 wallc = lerp(scree, bed, smoothstep(0.06, 0.41, slope + ragged));
    rockc = lerp(rockc, wallc, onwall) * (1.0 - 0.23 * crackShade);
    rocky = max(rocky, onwall * (0.65 - 0.37 * slopeDust));
    rockc = lerp(rockc, soil, 0.35 * slopeDust * rocky);
}
// Patches of darker, wetter ground and paler dry ground at the kilometre scale, and again at 16 m and 8 m.
float patch = cn - 0.5;
soil = lerp(soil, soil * float3(0.72, 0.78, 0.7), saturate(patch * 3.0)) ;
soil = lerp(soil, soil * float3(1.15, 1.1, 1.0), saturate(-patch * 3.0));
soil *= 1.0 + 0.22 * (val[0] - 0.5) * wgt[0] + 0.14 * (val[1] - 0.5) * wgt[1];
// Rock gets stronger patchiness at 16 m and 8 m so the texture sets' 5 m tiles do not read as a weave.
rockc *= 1.0 + 0.25 * (val[0] - 0.5) * wgt[0] + 0.15 * (val[1] - 0.5) * wgt[1];
float3 land = lerp(soil, rockc, rocky);
// A beach (SlonkScatter::BeachShare mirrors this, and keeps the plants off it): the lowest ground over the sea (all of it
// to 30 cm, none past 80: the land's coasts rise so gently that this is a strip some 25 to 300 m wide), as gentle as a
// beach lies (its slope under 0.012, about 9 degrees; none past 0.04, 16), not a mountain's rock, behind an open coast
// (UV6.x: how sheltered from the waves the land model has the shore, an estuary's funnel or a delta; 0 on a world without
// one). In a triangle the sea reaches into (Col.g), by how high it stands over the water as the edge is drawn: hN is in shares of
// the relief on land and of the ocean's depth under the sea, so it passes nothing further inland, and the ground between had no sand.
float hCm = hN * ReliefCm;
if (Col.g > 0.0) { hCm = max(hCm, wD * -1.0e5); }
float beach = (hCm > 0.0 && hCm < 80.0) ? (1.0 - smoothstep(30.0, 80.0, hCm)) * (1.0 - smoothstep(0.012, 0.04, slope)) * (1.0 - smoothstep(0.35, 0.8, rock)) * (1.0 - saturate(UV6.x)) : 0.0;
// Scrub: dark bushes a few metres across on the gentler, moister ground; a mean tint holds the brightness where
// the dots have faded with distance. None on a beach. And the salt scrub's whatever the rain, a grey, silvery green,
// where the ground or the water beside is salt (UV6.y a tenth to a half: round a closed basin, by an estuary), off a
// salt crust, on a world with life (TreeLife, three times, to 1) (SlonkScatter's ScrubZoneAt mirrors this).
float saltScrub = 0.9 * smoothstep(0.1, 0.5, UV6.y) * (1.0 - smoothstep(0.2, 0.6, saturate(UV5.x))) * saturate(TreeLife * 3.0);
// (And none at all where nothing lives, however damp the ground: a Titan's.)
float scrubzone = (1.0 - steep) * max(saturate(wet * 1.6 + 0.15), saltScrub) * (1.0 - saturate(hN * ReliefCm / 350000.0)) * (1.0 - beach) * saturate(TreeLife * 40.0);
// (The salt scrub's grey-green only where it grows: none on a lifeless world.)
float3 scrubC = lerp(land * float3(0.45, 0.5, 0.35), float3(0.34, 0.37, 0.32), smoothstep(0.1, 0.5, UV6.y) * saturate(TreeLife * 3.0));
land = lerp(land, scrubC, scrubzone * saturate(dotsA + 0.1 * (1.0 - saturate(450.0 / (dist * 0.0045) - 0.35))));
// Stones: pale specks on the slopes and rock, a little darker on their shaded side.
float stony = saturate(rocky * 1.2 + (1.0 - scrubzone) * 0.3) * (1.0 - sediment);
land = lerp(land, land * float3(1.25, 1.2, 1.12), stony * dotsB * 0.35);
// Canyon floor: pale sediment with darker braided channels, from a three-octave sum so the lattice stays hidden.
float chanf = (val[0] - 0.5) + 0.5 * (val[1] - 0.5) + 0.25 * (val[2] - 0.5) * wgt[2];
float chan = smoothstep(0.82, 0.97, 1.0 - abs(chanf) * 2.4) * wgt[1];
float3 floorc = land * float3(1.08, 1.0, 0.9) * (1.0 - 0.28 * chan);
land = lerp(land, floorc, sediment * 0.7);
float3 U = normalize(float3(ORX, ORY, ORZ) + LP / PlanetRadiusCm);
// Settlements: Worley points at three scales (25 km regions, 6 km clusters, 1.6 km towns), each level present in
// only part of its cells, so the lights gather along a few belts with dark country between. Value noise peaked on
// its lattice corners, which from orbit read as rows of dots fanning into the poles.
// The points are SlonkCities' own, in planet space, so every town's buildings stand on its lit and paved ground: not
// in the wrapped noise space p, whose 10 km period no Worley level divides. The chunk's tile of the period (TX, TY,
// TZ: whole periods, exact in a float) and p within it give each level's cell in integers, as a period is 2^20 cm
// and the cells 2^12, 2^10 and 2^8 times 625 cm (a tile is 256, 1024 or 4096 625ths of a cell), and the fraction
// from what is left, small enough to keep its centimetres. The points are kept as offsets from the pixel (townRel
// is the pixel less the town's point), never as planet positions a float would round to metres.
// They are taken at sea level under the pixel (SlonkCities places its towns on the sea-level sphere): at a height the
// nearest point, and so the town, would be another.
float3 pS = p - U * (hN >= 0.0 ? hN * ReliefCm : hN * OceanDepthCm * (1.0 - water));
int3 fl1 = 0, fl2 = 0; float3 fr1 = 0, fr2 = 0;
float town = 0.0, cluster = 0.0, region = 0.0;
float townK = 0.0, clusterK = 0.0;
float3 townRel = 0; uint townH = 0u; float3 clusterRel = 0; uint clusterH = 0u; float3 town2Rel = 0; uint town2H = 0u; float paving = 0.0;
float dt1 = 99.0, dt2 = 99.0, dc1 = 99.0, dc2 = 99.0;
float wayCover = 0.0, wayGlow = 0.0; float3 streetGlow = 0.0; float streetNear = 0.0; float paved = 0.0;
// The regions' and the clusters' points about the pixel, less the pixel, in cells: what the weights at the settlements near it
// are taken by. (All that count where it matters: a point that weighs 0.35 at a cluster point near enough for its city to reach
// the pixel or claim a town that does, up to nine tenths of a cell off the ground, is within 0.96 cells of the pixel; one that
// weighs 0.3 at a town point within a cell, within 0.91. Of ten million pixels none had more than ten. The cells gone through
// again at each settlement's point were 4 ms a frame.)
float3 regionP[12] = { (float3)0, (float3)0, (float3)0, (float3)0, (float3)0, (float3)0, (float3)0, (float3)0, (float3)0, (float3)0, (float3)0, (float3)0 };
float3 clusterP[12] = { (float3)0, (float3)0, (float3)0, (float3)0, (float3)0, (float3)0, (float3)0, (float3)0, (float3)0, (float3)0, (float3)0, (float3)0 };
int nRegionP = 0, nClusterP = 0;
// The ground's glow comes with the people's light (Civilization.h's GroundLights): a city's electric light, or the dim
// warm firelight of a stone- or iron-age people's hearths; a world with nobody keeps its bare ground.
// (Lit: that anyone lives here to build at all, or did, Glassed. A gone people's towns have no lights, and their ground all the same.)
#if defined(SLONK_TERRAIN_WATER)
float lit = 0.0;
#else
float lit = NightLightIntensity > 0.0 || Glassed > 0.5 ? 1.0 : 0.0;
#endif
// Avoid 81 cell searches on uninhabited worlds and fully submerged pixels.
// Glassed cities still need the original layout.
[branch] if (lit > 0.0 && (wD <= 0.0 || water < 1.0))
{
    int3 tile = int3(round(TX), round(TY), round(TZ));
    float dmin[3] = { 9.0, 9.0, 9.0 };
    float dkept[3] = { 9.0, 9.0, 9.0 };
    [unroll] for (int kw = 0; kw < 3; kw++)
    {
        float wcs = kw == 0 ? 2560000.0 : (kw == 1 ? 640000.0 : 160000.0);
        int per = kw == 0 ? 256 : (kw == 1 ? 1024 : 4096);      // 625ths of a cell to a period
        uint keep = kw == 0 ? 3u : (kw == 1 ? 3u : 3u);        // of four cells
        int3 tn = tile * per;
        int3 ti = (int3)floor((float3)tn / 625.0);
        float3 qw = (float3)(tn - ti * 625) / 625.0 + pS / wcs - 0.5;
        float3 fq = floor(qw); float3 frw = qw - fq;
        int3 flw = ti + (int3)fq;
        if (kw == 1) { fl1 = flw; fr1 = frw; } else if (kw == 2) { fl2 = flw; fr2 = frw; }
        // From the pixel's cell and the 26 about it: the weights (SlonkCities' WeightOf), of all the level's points and of
        // those the people live at; and the nearest settlement points, only those near enough the surface to be settlements
        // (its NearestPoints).
        [loop] for (int iw = 0; iw < 27; iw++)
        {
            int3 off = int3(iw % 3, (iw / 3) % 3, iw / 9) - 1;
            int3 cwk = (flw + off) & 4095;
            uint hw = ((uint)cwk.x * 73856093u) ^ ((uint)cwk.y * 19349663u) ^ ((uint)cwk.z * 83492791u) ^ (0x9e3779b9u + (uint)kw * 0x85ebca6bu);
            hw = (hw ^ (hw >> 13)) * 0x5bd1e995u; hw ^= hw >> 15;
            if ((hw >> 30) >= keep) continue;
            float3 jit = float3(hw & 0x3ffu, (hw >> 10) & 0x3ffu, (hw >> 20) & 0x3ffu) / 1023.0;
            float3 dp = float3(off) + jit - frw;
            float dd = dot(dp, dp);
            dmin[kw] = min(dmin[kw], dd);
            if (kw == 0 && dd < 0.93 && nRegionP < 12) { regionP[nRegionP] = dp; nRegionP++; }
            if (kw == 1 && dd < 0.83 && nClusterP < 12) { clusterP[nClusterP] = dp; nClusterP++; }
            if (kw == 0) continue;
            if (SlonkU(SlonkMix(hw, 0xD5u)) <= SettleDensity) { dkept[kw] = min(dkept[kw], dd); }
            float3 rel = -dp * wcs;
            if (abs(dot(rel, U)) > 0.9 * wcs) continue;
            if (kw == 2 && dd < dt1) { town2Rel = townRel; town2H = townH; dt2 = dt1; townRel = rel; townH = hw; dt1 = dd; }
            else if (kw == 2 && dd < dt2) { town2Rel = rel; town2H = hw; dt2 = dd; }
            if (kw == 1 && dd < dc1) { clusterRel = rel; clusterH = hw; dc2 = dc1; dc1 = dd; }
            else if (kw == 1) { dc2 = min(dc2, dd); }
        }
    }
    region = 1.0 - smoothstep(0.05, 0.7, dmin[0]);
    cluster = 1.0 - smoothstep(0.02, 0.5, dmin[1]);
    town = 1.0 - smoothstep(0.03, 0.3, dmin[2]);
    clusterK = 1.0 - smoothstep(0.02, 0.5, dkept[1]);
    townK = 1.0 - smoothstep(0.03, 0.3, dkept[2]);
}
// The people live at only SettleDensity of the settlement points (SlonkCities' cut on each point's hash): the ground
// is paved and lit under the ones they live at.
uint hdT = townH ^ (0xD5u + 0x9e3779b9u + (townH << 6) + (townH >> 2)); hdT = (hdT ^ (hdT >> 13)) * 0x5bd1e995u; hdT ^= hdT >> 15;
uint hdC = clusterH ^ (0xD5u + 0x9e3779b9u + (clusterH << 6) + (clusterH >> 2)); hdC = (hdC ^ (hdC >> 13)) * 0x5bd1e995u; hdC ^= hdC >> 15;
float keptT = (float)(hdT & 0xffffu) / 65535.0 <= SettleDensity ? 1.0 : 0.0;
float keptC = (float)(hdC & 0xffffu) / 65535.0 <= SettleDensity ? 1.0 : 0.0;
float keptT2 = SlonkU(SlonkMix(town2H, 0xD5u)) <= SettleDensity ? 1.0 : 0.0;
// The lights: each town's they live at, by its own point's distance, and in a city they live in every town's there is. (By
// whether they live at the nearest point, a town's light ended half way to an empty neighbour's in a straight line.)
float settled = lit * region * max(cluster * townK, clusterK * town * smoothstep(0.25, 0.45, region));
// Clearings round the settlements, where the people live: every city point within a cell of the pixel across the ground
// whose region is strong enough, and every town point within a cell whose region x cluster is and that no city claims
// (as EnumerateTowns skips one inside a city's ground; the city points listed for that, lived at or not, those whose ground
// reaches a town within a cell of the pixel, at most six).
// The points of the pixel's cell and the 26 about it, as the search above takes them: all within a cell
// are among them, but for one in a hundred and fifty that lies well over the ground or under it as well. SlonkCities::ClearingAt mirrors this: the scatter thins its trees by it, so the ground and the trees part
// at the same edge, and it is the pixel's own, the same from any height (but on slopes, below, which are the chunk's)
// out to 50 km from the view, about as far as any tree is drawn: from there to 200 km each gives way to the share of the
// ground its people have cleared, or from orbit a continent was all pale spots. Only where the scatter clears its trees for
// settlements (Clearings, its own flag), and only over any forest: the clearing scales the forest alone.
// The forest's density at the vertex (UV3.y, the chance of a tree in its lattice cell) by the world's life and the
// density setting (TreeLife, as the scatter takes them), capped as the scatter caps it.
float treeD = min(max(UV3.y, 0.0) * TreeLife, 0.9);
float clearing = 0.0;
float farOff = smoothstep(5.0e6, 2.0e7, dist);
[branch] if (lit > 0.0 && (wD <= 0.0 || water < 1.0) && Clearings > 0.5 && treeD > 0.0 && farOff < 1.0)
{
    float3 cityU[6] = { (float3)0, (float3)0, (float3)0, (float3)0, (float3)0, (float3)0 };
    float cityR[6] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
    int nCity = 0;
    [unroll] for (int lv = 1; lv <= 2; lv++)
    {
        float wcs = lv == 1 ? 640000.0 : 160000.0;
        int3 flv = lv == 1 ? fl1 : fl2; float3 frv = lv == 1 ? fr1 : fr2;
        [loop] for (int iw = 0; iw < 27; iw++)
        {
            int3 off = int3(iw % 3, (iw / 3) % 3, iw / 9) - 1;
            int3 cwk = (flv + off) & 4095;
            uint hw = ((uint)cwk.x * 73856093u) ^ ((uint)cwk.y * 19349663u) ^ ((uint)cwk.z * 83492791u) ^ (0x9e3779b9u + (uint)lv * 0x85ebca6bu);
            hw = (hw ^ (hw >> 13)) * 0x5bd1e995u; hw ^= hw >> 15;
            if ((hw >> 30) >= 3u) { continue; }
            float3 jit = float3(hw & 0x3ffu, (hw >> 10) & 0x3ffu, (hw >> 20) & 0x3ffu) / 1023.0;
            float3 rel = -(float3(off) + jit - frv) * wcs;
            if (abs(dot(rel, U)) > 0.9 * wcs) { continue; }
            float3 relU = rel - U * dot(rel, U);
            if (dot(relU, relU) >= wcs * wcs) { continue; }
            float rg = SlonkWeightNear(regionP, nRegionP, rel / 2560000.0, 0.05, 0.7);
            bool kept = SlonkU(SlonkMix(hw, 0xD5u)) <= SettleDensity;
            if (lv == 1)
            {
                if (rg < 0.35) { continue; }
                float cr = 640000.0 * (0.25 + 0.2 * rg);
                if (nCity < 6 && length(relU) < cr + 270000.0) { cityU[nCity] = relU; cityR[nCity] = cr; nCity++; }
                if (kept) { clearing = max(clearing, SlonkClearingOf(rel, normalize(U * PlanetRadiusCm - rel), cr, hw, wcs)); }
            }
            else
            {
                float sT = rg * SlonkWeightNear(clusterP, nClusterP, rel / 640000.0, 0.02, 0.5);
                if (sT < 0.3 || !kept) { continue; }
                float rT = 160000.0 * (0.2 + 0.3 * sT);
                bool claimedT = false;
                [loop] for (int cj = 0; cj < nCity; cj++) { if (length(cityU[cj] - relU) < cityR[cj] + rT + 30000.0) { claimedT = true; } }
                if (!claimedT) { clearing = max(clearing, SlonkClearingOf(rel, normalize(U * PlanetRadiusCm - rel), rT, hw, wcs)); }
            }
        }
    }
}
// Only ground a town could be founded on is cleared (SlonkCities founds none on a slope over 1 in 4, 0.03 as drawn, nor
// over 2 km up): a point's clearing cannot tell what its middle is like, so steep slopes and high ground keep their woods.
// SlonkScatter::ClearedFor mirrors this.
// (The share cleared over a whole world on the mean, as Slonk.Cities.Weights takes it: 0.57 where every point is lived at.
// Not by how settled each region is: drawn by its cells it was paving stones from orbit.)
clearing = lerp(clearing, (1.0 - exp(-0.87 * SettleDensity)) * lit * step(0.5, Clearings), farOff);
clearing *= (1.0 - smoothstep(0.03, 0.07, slope)) * (1.0 - smoothstep(200000.0, 240000.0, hCm));
// Forest: the share of the ground the trees' crowns cover there (from treeD, the density that places the trees:
// a crown covers about 1.7 of its lattice cell, the crowns overlapping at random), painted the canopy's colour: the trees' own tint (the wet ground's colour browned toward
// the dry's) darkened by the shade inside and between the crowns (CanopyShade, matched to drawn forest against this
// ground with the trees hidden). A forest too far off for its trees to be drawn is there in colour, and the trees
// fade in over their own colour, not over bare soil. That is the cover seen from straight above; looked at from the
// side the crowns hide more of the ground between them, so the gap left (one minus the cover) goes as a canopy's by
// the Beer-Lambert law, to the power of the slant (CoverGain for how tall the trees stand for their spacing).
float vmu = max(dot(Nn, normalize(Cam - WP)), 0.08);
float cover = 1.0 - pow(saturate(exp(-treeD * 1.7) + (1.0 - exp(-treeD * 1.7)) * clearing), CoverGain / vmu);
float3 canopy = lerp(LandColor, LandColor2, saturate(1.0 - wet * 1.3) * 0.55) * CanopyShade;
land = lerp(land, canopy, saturate(cover));
// Reeds (UV7.x: how likely a clump of reeds is to stand in its lattice cell there, as the scatter places them, by
// the world's life and the density setting, TreeLife, as the trees'): a bed of them painted their colour, the living
// ground's browned toward its dry colour as it dries, darkened by the shade inside a bed of stems two or three metres tall,
// and in patches by the land's slow noise their plumes' buff over its top; so a bed too far off for its reeds to be drawn
// (past a few hundred metres) is there in colour, and the reeds come up over their own. (A paler green than the ground's
// was lost against the ground: a world's living ground is often as pale.)
float reedD = min(saturate(UV7.x) * TreeLife, 0.9) * (1.0 - water);
[branch] if (reedD > 0.001)
{
    float3 reedC = lerp(LandColor, LandColor2, 0.2 + 0.5 * saturate(1.0 - wet * 1.3)) * 0.72;
    reedC = lerp(reedC, float3(0.37, 0.30, 0.23), 0.35 * saturate(0.5 + 1.6 * fb0));
    // Where the water beside is salt (UV6.y: an estuary's, the sea's along a delta's front) the bed is the salt marsh's:
    // greyer, and in patches the red its succulents turn.
    float3 marshC = lerp(LandColor * float3(0.8, 0.9, 0.82) * 0.8, float3(0.30, 0.15, 0.12), 0.35 * saturate(0.5 + 1.6 * fb0));
    reedC = lerp(reedC, marshC, smoothstep(0.05, 0.3, UV6.y));
    land = lerp(land, reedC, 1.0 - exp(-reedD * 3.0));
}
// A beach's sand: the shallows' (the sea's sand where its water is shallow, LandColor2's), paler where it lies dry over
// the waves' reach (from 5 to 30 cm up), mottled a little.
[branch] if (beach > 0.001)
{
    float3 sandC = LandColor2 * lerp(0.85, 1.12, smoothstep(5.0, 30.0, hCm)) * (0.94 + 0.1 * saturate(fb0 + 0.5));
    land = lerp(land, sandC, beach);
}
land *= 0.8 * (0.94 + 0.12 * (fb0 + 0.5));
land *= 1.0 - saturate(rocky - sediment) * (0.45 - 0.33 * sandstone) * smoothstep(0.72, 1.0, crack);
// Gentle snow fans against lee slopes and scoured, sharper edges on
// exposed ribs. Most variation belongs to the 100 m to kilometre bands.
// Thin the fine noise with distance and filter the margin on screen.
float snowLoad = ice * (1.0 - saturate(slope * 3.0));
float driftBias = 0.14 * lie - 0.22 * smoothstep(0.09, 0.28, slope) + 0.05 * dipWave;
float snowAt = cn + 0.22 * fb0 + 0.1 * (val[0] - 0.5) * wgt[0];
float fineSnow = 1.0 - smoothstep(35000.0, 240000.0, dist);
float driftNoise = cn + 0.20 * weathered + 0.035 * dipWave + (0.07 + 0.14 * fineSnow) * fb0;
float snowField = snowLoad * 1.12 - 0.06 - smoothstep(0.244, 0.756, lerp(snowAt, driftNoise, alpineMask));
snowField += alpineMask * driftBias;
float snowEdge = lerp(0.06, clamp(0.072 + 0.47 * fwidth(snowField), 0.072, 0.22), alpineMask);
float patchy = smoothstep(-snowEdge, snowEdge, snowField);
float snowy = lerp(snowLoad, patchy, (1.0 - smoothstep(1.0e6, 3.5e6, dist)) * smoothstep(0.0, 0.08, snowLoad) * (1.0 - smoothstep(0.9, 1.0, snowLoad)));
float powder = saturate(0.46 + 0.42 * lie + 0.09 * dipWave + 0.55 * weathered + fb0);
float3 snowTint = lerp(float3(0.72, 0.81, 0.92), float3(1.0, 0.99, 0.98), powder);
land = lerp(land, IceColor * lerp(1.0, snowTint, alpineMask), snowy);
// Snow compressed into a cold, sheltered trough. Keep the crevasses
// independent of thickness so they cannot outline each closed hollow.
float glacial = alpineMask * smoothstep(0.53, 0.96, ice) * smoothstep(0.03, 0.75, lie)
              * (1.0 - smoothstep(0.035, 0.16, slope)) * snowy;
// Keep a compressed blue-grey centre even where seasonal powder melts.
float iceDepth = saturate(tongue + tongue * (1.0 - tongue) * (0.58 * weathered + 0.19 * fb0));
float iceBody = smoothstep(0.012, 0.49, iceDepth) * (1.0 - smoothstep(0.15, 0.39, slope));
glacial = max(glacial, iceBody);
// Fractures cross descending icefalls, keyed to true elevation. Break
// their spacing with weathering and fade them on the flat glacier bed.
float iceBand = hN * ReliefCm / 3100.0 + 3.8 * weathered + 0.68 * fb0 + 6.0 * cn;
float groove = abs(frac(iceBand + 0.5) - 0.5);
float iceCut = (1.0 - smoothstep(0.012, 0.073, groove)) * (1.0 - smoothstep(0.05, 0.48, fwidth(iceBand)));
iceCut *= smoothstep(0.025, 0.22, weathered + 0.51 * fb0 + 0.18 * (val[3] - 0.5) * wgt[3]) * smoothstep(0.018, 0.17, slope);
float moraine = smoothstep(0.38, 0.74, lie) * (1.0 - smoothstep(0.74, 0.89, lie)) * smoothstep(0.45, 0.65, cn + 0.24 * fb0);
float3 compactIce = IceColor * lerp(float3(0.50, 0.76, 0.87), float3(0.84, 0.93, 0.98), powder);
// Debris collects in broken patches below exposed rock, fading under powder.
float till = (1.0 - smoothstep(0.02, 0.75, iceDepth)) * smoothstep(0.025, 0.18, slope)
           * smoothstep(0.01, 0.23, weathered + 0.39 * fb0) * (1.0 - 0.78 * powder);
float abrasion = saturate(0.41 + 0.72 * weathered + 0.42 * fb0 + 0.24 * powder - 0.38 * slope);
float3 blueIce = IceColor * lerp(float3(0.18, 0.43, 0.56), float3(0.83, 0.94, 0.99), abrasion);
compactIce = lerp(compactIce, blueIce, iceBody);
compactIce *= 1.0 - (0.34 + 0.27 * fineSnow) * iceCut - 0.24 * moraine;
float rockDust = smoothstep(0.14, 0.35, weathered + 0.31 * fb0 + 0.16 * dipWave);
compactIce = lerp(compactIce, debris, rockDust * iceBody * (0.12 + 0.27 * moraine));
// A dirty ice margin follows the changing depth of the moving tongue.
// Filter subpixel streaks and lose them beneath fresh snow.
float flankDepth = iceDepth + 0.041 * weathered + 0.025 * fb0;
float lateralTill = smoothstep(0.035, 0.17, flankDepth) * (1.0 - smoothstep(0.18, 0.38, flankDepth));
lateralTill *= (1.0 - smoothstep(0.12, 0.45, fwidth(flankDepth))) * (1.0 - 0.65 * powder);
compactIce = lerp(compactIce, float3(0.29,0.58,0.67) * IceColor,
                  0.36 * smoothstep(0.5,0.95,iceDepth) * (1.0 - 0.8 * powder));
compactIce = lerp(compactIce, debris, saturate(0.42 * iceBody * till + lateralTill * (0.36 + 0.31 * weathered)));
// Concentration peaks follow the downhill paths on the bed. Narrow
// seams at high supply suggest medial debris below tributary junctions.
// Break the lateral streaks where the tongue steepens into icefalls.
float supply = saturate(-UV7.x);
float trunk = smoothstep(0.29, 0.78, supply) * iceBody;
float seamField = supply + 0.052 * weathered + 0.016 * fb0;
float seamAA = min(0.25, fwidth(seamField));
float flowLine = abs(frac(5.5 * seamField + 0.20 * cn) - 0.5);
float striae = (1.0 - smoothstep(0.018, 0.14, flowLine)) * (1.0 - smoothstep(0.012, 0.060, seamAA));
float medial = smoothstep(0.76, 0.92, seamField) * (1.0 - smoothstep(0.07, 0.23, slope));
float cascade = smoothstep(0.045, 0.22, slope) * smoothstep(0.08, 0.60, supply);
float fractureRun = iceBand * 1.84 + 1.91 * seamField + 0.45 * dipWave;
float breakLine = (1.0 - smoothstep(0.022, 0.151, abs(frac(fractureRun) - 0.5)))
    * (1.0 - smoothstep(0.10, 0.43, fwidth(fractureRun)));
float detritus = (0.58 * medial + 0.30 * striae) * trunk * (1.0 - 0.68 * powder);
float toe = (1.0 - smoothstep(0.13, 0.36, iceDepth)) * smoothstep(0.015, 0.1, iceDepth)
    * smoothstep(0.09, 0.52, supply) * (1.0 - powder);
compactIce *= 1.0 - 0.40 * cascade * breakLine - 0.12 * trunk * striae;
compactIce = lerp(compactIce, debris * 0.74, saturate(detritus + 0.54 * toe));
land = lerp(land, compactIce, glacial);
float3 dpx = ddx(p), dpy = ddy(p);
// A salt crust (UV5.x: a closed basin's salt pan, flat at its level, or the dry rim just over a salt lake's water):
// near-white, mottled by the land's slow noise, cracked into polygons some five metres across where they are near
// enough to see (the cells of a jittered lattice in the ground's own space, a whole number to the period; the line drawn
// where the pixel is as near the next cell's point as its own, faded as it thins under a pixel). Under a reed bed's cover
// where one grows over its edge (the bed's own share, as its colour is laid): the crust between the stems, not over them.
float salt = saturate(UV5.x) * (1.0 - water) * exp(-reedD * 3.0);
[branch] if (salt > 0.001)
{
    const int sn = 2048;
    float3 sq = p / (NoisePeriodCm / (float)sn);
    float3 sqi = floor(sq); float3 sqf = sq - sqi;
    float sd1 = 9.0, sd2 = 9.0;
    for (int sz = -1; sz <= 1; sz++) { for (int sy = -1; sy <= 1; sy++) { for (int sx = -1; sx <= 1; sx++)
    {
        float3 sc = float3(sx, sy, sz);
        int3 si = int3(sqi + sc);
        si = ((si % sn) + sn) % sn;
        uint sh = ((uint)si.x * 73856093u) ^ ((uint)si.y * 19349663u) ^ ((uint)si.z * 83492791u) ^ (131u * 2654435761u);
        sh = (sh ^ (sh >> 13)) * 0x5bd1e995u; sh ^= sh >> 15;
        float3 sr = sc + float3((float)(sh & 0xffu), (float)((sh >> 8) & 0xffu), (float)((sh >> 16) & 0xffu)) / 255.0 - sqf;
        float sd = dot(sr, sr);
        if (sd < sd1) { sd2 = sd1; sd1 = sd; } else if (sd < sd2) { sd2 = sd; }
    } } }
    float sedge = sqrt(sd2) - sqrt(sd1);
    float spix = dist * 0.0012 / (NoisePeriodCm / (float)sn);
    float scrack = (1.0 - smoothstep(0.03 + spix, 0.08 + spix * 2.0, sedge)) * saturate(0.06 / max(spix, 0.06));
    float3 crust = CrustColor * (0.9 + 0.14 * saturate(fb0 + 0.5));
    land = lerp(land, lerp(crust, crust * 0.72, scrack * 0.7), salt);
}
// Turquoise over the first forty metres of water, the deep colour beyond; the depth is in cm, not a fraction
// of the ocean floor, so a shelf sea reads as sea and not as a lagoon.
float depth = smoothstep(0.0, 4000.0, max(-hN * OceanDepthCm, 0.0));
float3 sea = lerp(ShallowColor, OceanColor, depth);
// Rivers and lakes (water above sea level): the colour of what each carries, from the world's map of its waters (LiquidMap,
// FLandLiquids::ToTexture: its cube's faces three across and two down, LiquidN texels to a face's side and one more about
// it of the faces it meets; each channel the root of the linear one, and in A how murky it is, 3 m over 3 m and how far
// down one sees). Without a map (LiquidN 0) all are the one FreshColor. Off a river's mouth the sea takes the colour of
// what it brings, as murky as that is.
// (Told from the sea so. Still water, UV7.y over 0, is a lake's in a triangle with no corner in the sea's (the colour's
// green), and the field's own canyon river's where its bed stands over the sea's level. In a river's channel (UV4, UV5.y) the
// water is the river's down to its mouth, though near the coast its bed lies under the sea's level and some of its points are
// the sea's; and it gives way to the sea's over a channel's width past its banks. Not by how much of the pixel is water,
// which is seen to at the end: its edge had the sea's sand and surf, a pale line about every lake and down each small river.
// On land it is whatever it is: nothing reads it.)
float still = wD > 0.0 ? max(saturate(hN * ReliefCm / 500.0), 1.0 - saturate(Col.g * 1000.0)) : 0.0;
float rOut = rHw + 0.5 * rPx;
float inChan = wD <= 0.0 || (UV4.y <= 1e-4 && rIn > 0.0) ? 1.0 : UV4.y > 1e-4 ? 1.0 - smoothstep(rOut, 3.0 * rOut, abs(rS)) : 0.0;
float river = max(still, inChan);
// Do not cross the mapped banks. Break the uniform edge with
// narrow exposed shallows only where an individual stem is resolved.
float bankDetail = (1.0 - smoothstep(0.08, 0.55, rPx)) * saturate(UV4.y * 8.0);
// A scalloped wet margin on the slow side, bounded inside the mapped bed.
float shoalSide = saturate(0.48 + sign(rS) * (2.05 * weathered + 0.94 * (cn - 0.5)));
float bankInset = clamp(0.024 + 0.065 * fb0 + shoalSide * shoalSide * (0.16 + 0.09 * fb0), 0.0, 0.24) * bankDetail;
float bankCov = saturate(0.5 + (1.0 - bankInset - abs(rS)) / rPx);
#if !defined(SLONK_TERRAIN_DRY) && !defined(SLONK_TERRAIN_WATER)
if (wD <= 0.0 && UV4.y > 1e-4) { water = lerp(water, bankCov, bankDetail); }
#endif
// (Up a wide estuary its water turns to the sea's as it grows salt, so no line lies across its mouth: UV6.y, one and how salt
// it is at a point in such a channel's water, and never over one on its banks nor in a delta's narrow arms.)
float own = max(still, inChan * (1.0 - saturate(UV6.y - 1.0)));
float3 fresh = FreshColor; float murk = 0.2; float plume = 0.0;
[branch] if (LiquidN > 0.5 && water > 0.001)
{
    float3 aL = abs(U); float2 st; float2 lf;
    if (aL.x >= aL.y && aL.x >= aL.z) { lf = float2(U.x > 0.0 ? 0.0 : 1.0, 0.0); st = float2(U.y / U.x, U.z / aL.x); }
    else if (aL.y >= aL.z) { lf = U.y > 0.0 ? float2(2.0, 0.0) : float2(0.0, 1.0); st = float2(-U.x / U.y, U.z / aL.y); }
    else { lf = float2(U.z > 0.0 ? 1.0 : 2.0, 1.0); st = float2(U.y / aL.z, -U.x / U.z); }
    float2 lt = 1.0 + clamp((atan(st) * 1.2732395447 + 1.0) * 0.5 * LiquidN, 0.0, LiquidN);
    float4 lq = LiquidMap.SampleLevel(View.MaterialTextureBilinearClampedSampler, (lf * (LiquidN + 2.0) + lt) / ((LiquidN + 2.0) * float2(3.0, 2.0)), 0.0);
    fresh = lq.rgb * lq.rgb;
    // (No clearer than the purest lake: past a coast the map falls to 0, for the sea.)
    murk = max(lq.a, 0.1);
    plume = smoothstep(0.3, 0.9, lq.a) * (1.0 - own);
}
sea = lerp(sea, fresh, plume);
sea = lerp(sea, fresh * (0.9 + 0.3 * (fb0 + 0.5)), own);
// Vary the shallow margin within the mapped channel. Broader
// sediment shelves gather on one bank, alternating down the reach.
float pointBar = saturate(0.5 + 1.7 * weathered + 1.3 * (cn - 0.5) + 0.18 * fb0);
float3 sand = LandColor2 * 0.85 * lerp(float3(1.0, 1.0, 1.0), StainColor, DarkWash);
// Bars on the sheltered land side of a fan. The same sediment
// extends into the shallows. Inland brine pans keep their salt crust.
float shelterMask = saturate(UV6.x) * (1.0 - smoothstep(100.0, 1600.0, abs(hCm)));
float floodMud = shelterMask * (1.0 - smoothstep(0.004, 0.05, slope)) * (1.0 - snowy) * (1.0 - salt);
float3 deposit = lerp(sand * float3(0.81, 0.72, 0.57), land * float3(0.67, 0.77, 0.75), saturate(wet + 0.3 * weathered));
land = lerp(land, deposit, 0.58 * floodMud * exp(-2.0 * reedD));
float channel = saturate(UV4.y * 12.0) * inChan * (1.0 - smoothstep(0.6, 2.0, rPx));
float shelf = saturate(0.52 + (pointBar - 0.5) * sign(rS));
// Exposed gravel tapers off towards the vegetated floodplain. Use
// the same signed channel distance as the water and preserve dry bars.
float barIslands = smoothstep(-0.18, 0.19, weathered + 0.59 * fb0 + 0.15 * dipWave);
float bankWidth = max(0.07, 0.13 + (0.51 + 0.96 * barIslands) * shoalSide + 0.36 * fb0);
float margin = bankDetail * (1.0 - smoothstep(0.94, 1.0 + bankWidth, abs(rS))) * (1.0 - snowy) * (1.0 - salt);
float barPatch = smoothstep(0.13, 0.81, shelf + 0.25 * fb0 + 0.14 * dipWave);
float3 gravel = sand * lerp(float3(0.29, 0.25, 0.21), float3(1.24, 1.16, 0.97), barPatch);
float strand = abs(rS) + bankInset - 1.0;
float wetLip = 1.0 - smoothstep(0.0, 0.092 + 0.07 * shoalSide, abs(strand + 0.024 * fb0));
float scrollPhase = 4.3 * strand + 2.7 * weathered + 0.18 * fb0 + 0.49 * dipWave;
float scrollMark = (0.5 + 0.5 * cos(6.283185 * scrollPhase)) * (1.0 - smoothstep(0.06, 0.5, fwidth(scrollPhase)));
gravel *= (1.0 - 0.42 * wetLip - 0.28 * scrollMark * shoalSide * barIslands) * (1.01 + 0.56 * fb0);
// Salt marsh, exposed tidal mud and low levees interleave on the delta plain.
float marshPatch = smoothstep(-0.20, 0.18, 1.26 * weathered + 0.82 * (cn - 0.5) + 0.38 * fb0);
float3 tidalFlat = lerp(sand * float3(0.60, 0.47, 0.32), land * float3(0.18, 0.45, 0.21), marshPatch);
float intertidal = smoothstep(0.12, 0.93, UV6.x) * (1.0 - smoothstep(32.0, 320.0, abs(hCm)));
tidalFlat *= lerp(1.0, 0.59 + 0.39 * barIslands, intertidal);
float barApron = (1.0 - smoothstep(0.0, 1.15, abs(strand))) * bankDetail * shoalSide;
tidalFlat = lerp(tidalFlat, gravel, 0.56 * barApron);
land = lerp(land, tidalFlat, saturate(floodMud * (0.81 + 0.18 * intertidal) * (1.0 - reedD)));
land = lerp(land, gravel, margin * saturate(0.51 + 0.52 * barPatch + 0.45 * wetLip));
// Brackish water uses the ordinary salinity range offshore and an
// offset range over the channel. Carry the silt through their join.
float brineMix = saturate(UV6.y - 1.0);
float tidalWater = smoothstep(0.23, 0.84, UV6.x) * smoothstep(0.12, 0.71, UV6.y);
float mixing = saturate(4.0 * brineMix * (1.0 - brineMix) + plume * (1.0 - plume) * 2.0);
float silt = saturate(mixing * (0.57 + 0.31 * weathered + 0.18 * fb0) + 0.38 * shelterMask * murk * (0.68 + 0.31 * pointBar));
// Suspended sediment persists beyond the mapped shoreline. Keep the
// thalweg darker, with mineral-green shoals over the shallow margins.
float3 siltColor = lerp(fresh, sand * float3(0.69, 0.55, 0.35), 0.72);
float bankHaze = saturate(0.51 + 0.76 * weathered + 0.17 * fb0);
float3 deepRun = lerp(OceanColor, ShallowColor, 0.19 + 0.24 * bankHaze);
float3 streamTint = lerp(deepRun, siltColor, saturate(0.08 + 0.57 * murk + 0.38 * silt));
float3 barBed = lerp(ShallowColor * float3(0.52, 0.89, 0.75), sand * float3(0.91, 0.82, 0.57), 0.23 + 0.47 * barPatch);
float shoalCover = smoothstep(0.88 - (0.31 + 0.41 * barIslands) * shoalSide, 1.02, abs(rS) + 0.16 * fb0);
streamTint = lerp(streamTint, barBed, shoalCover * (0.24 + 0.67 * shoalSide));
sea = lerp(sea, streamTint, 0.83 * channel * (1.0 - brineMix));
sea = lerp(sea, siltColor, saturate(0.62 * silt + 0.23 * mixing * bankHaze));
// Night on the ground: the side turned from the sun, with a little of the twilight.
float night = saturate(-dot(Nn, normalize(SunDirection)) * 6.0 + 0.1);
// ---- The sea surface. Wind waves from a baked normal (T_Water_NR: normal xy, foam in A) at two scales that
// scroll with time, laid down by a cube-face projection on the radial (one seam band per cube edge, lost in
// the chop). They fade out by twenty kilometres so the sun glint from orbit falls on the smooth macro
// surface, where any fine normal scattered it to nothing. The sand shows through the first metres of water,
// foam lines the shore and rides the crests, and rivers get smaller ripples. On a living world (PlanktonGlow,
// ShoalDensity) shoals swim under the surface and the plankton glow where the sea is stirred at night; a ship
// hovering low over it (ShipStir) stirs it. All three are 0 on every other world, which skips them.
// Reconstruct the tangent to the signed cross-section. Stop advection
// at junctions, in unresolved channels and on the open sea. Two moving
// normal layers trade places when their local offsets wrap.
float3 streamAxis = dpx * ddy(rS) - dpy * ddx(rS);
streamAxis *= sign(dot(cross(dpx,dpy), U)) * rsqrt(max(dot(streamAxis, streamAxis), 1.e-12));
float flowMask = bankDetail * channel * (1.0 - brineMix) * (1.0 - smoothstep(1.5e5, 6.e5, dist));
float3 waterN = 0; float foam = 0; float plankton = 0.0; float rBars = 0.0;
[branch] if (water > 0.001)
{
    float3 aU = abs(U);
    float2 pu, dux, duy; float3 Tw, Bw;
    if (aU.x >= aU.y && aU.x >= aU.z) { pu = p.yz; dux = dpx.yz; duy = dpy.yz; Tw = float3(0, 1, 0); Bw = float3(0, 0, 1); }
    else if (aU.y >= aU.z) { pu = p.xz; dux = dpx.xz; duy = dpy.xz; Tw = float3(1, 0, 0); Bw = float3(0, 0, 1); }
    else { pu = p.xy; dux = dpx.xy; duy = dpy.xy; Tw = float3(1, 0, 0); Bw = float3(0, 1, 0); }
    float waveFade = 1.0 - smoothstep(300000.0, 2000000.0, dist);
    float tile1 = lerp(600.0, 276.0, river), tile2 = lerp(3500.0, 1180.0, river);
    // The second scale is turned 37 degrees so the two lattices never line up into a grid of glints.
    const float2x2 Rot = float2x2(0.7986, -0.6018, 0.6018, 0.7986);
    float2 pu2 = mul(Rot, pu), dux2 = mul(Rot, dux), duy2 = mul(Rot, duy);
    float2 uv1 = pu / tile1 + Time * float2(0.030, 0.011);
    float2 uv2 = pu2 / tile2 - Time * float2(0.006, 0.014);
    float2 current = float2(dot(streamAxis, Tw), dot(streamAxis, Bw)) * (235.0 - 158.0 * shoalCover);
    // Warp the two ripple patterns independently with filtered noise.
    // Stagger their phases in space so the whole reach never shows the
    // same wave tile at once. Keep derivatives independent of time wrap.
    float4 eddy = (float4(val[0],val[1],val[2],val[3]) - 0.5) * float4(wgt[0],wgt[1],wgt[2],wgt[3]);
    float chop = max(river, saturate(ice)) * (1.0 - smoothstep(1.e5, 3.e5, dist));
    uv1 += chop * (1.23 * eddy.yz + 0.45 * eddy.zw + 0.21 * eddy.wx);
    uv2 += chop * mul(Rot, 0.81 * eddy.xy + 0.27 * eddy.yz + 0.19 * eddy.zw);
    float tFlow = frac(Time * 0.27 + 0.17 * weathered + 0.77 * eddy.x + 0.24 * eddy.y);
    float tOther = frac(tFlow + 0.5);
    uv1 -= flowMask * current * (tFlow - 0.5) / tile1;
    uv2 -= flowMask * mul(Rot, current) * (tOther - 0.5) / tile2;
    float4 w1 = Texture2DSampleGrad(WaterNR, WaterNRSampler, uv1, dux / tile1, duy / tile1);
    float4 w2 = Texture2DSampleGrad(WaterNR, WaterNRSampler, uv2, dux2 / tile2, duy2 / tile2);
    float2 n2 = mul(float2x2(0.7986, 0.6018, -0.6018, 0.7986), w2.rg * 2.0 - 1.0);
    float flowBlend = lerp(0.55, 1.0 - abs(tFlow * 2.0 - 1.0), saturate(flowMask * 10.0));
    float2 nxy = lerp(n2, w1.rg * 2.0 - 1.0, flowBlend);
    // (How far a sea is stirred at all, by its swell: whole from some 45 cm. One that hardly swells, as liquid methane lies, has next to no
    // ripples, and no surf.)
    float stirred = smoothstep(10.0, 45.0, SwellCm);
    waterN = (Tw * nxy.x + Bw * (SLONK_TEX_FLIPY * nxy.y)) * (0.3 * waveFade * lerp(0.08, 1.0, stirred));
    // The swell's own normal, from the same Gerstner sum that moves the vertices, within its fade.
    float3 gd, gn;
    // (A lake's a fifth of the sea's, as its vertices have it.)
    float swellHere = SwellCm * SlonkSwellShare(Col.g);
    float swellFade = 1.0 - smoothstep(80000.0, 250000.0, dist);
    gd = 0; gn = 0;
    [branch] if (swellFade > 0.0 && swellHere > 0.0)
    {
        SlonkGerstner(pu, Time, NoisePeriodCm, swellHere, gd, gn);
    }
    waterN += (Tw * gn.x + Bw * gn.y) * swellFade;
    // Rain on it (RainRate): rings where the drops land, within some 30 m (past that a ring is a pixel or less).
    if (RainRate > 0.0 && dist < 3000.0)
    {
        float2 rg = SlonkRainRings(pu, Time, RainRate);
        waterN -= (Tw * rg.x + Bw * rg.y) * (1.0 - smoothstep(1500.0, 3000.0, dist));
    }
    foam = 0.0;
    float depthCm = max(-hN * OceanDepthCm, 0.0);
    // Surf: foam over the first four metres of depth, broken up by the crest mask so it is a ragged line.
    // Shoaling waves dissipate over a sheltered fan or river plume.
    // Fade both sand and breaking surf together across the outlet.
    float outflow = saturate(max(smoothstep(0.03, 0.57, UV6.x), smoothstep(0.01, 0.42, brineMix)) + plume);
    float exposure = (1.0 - outflow) * (1.0 - river);
    float shoal = 1.0 - smoothstep(0.0, 90.0 + 160.0 * pointBar, depthCm);
    float shore = shoal * exposure * stirred * (0.18 + 0.54 * pointBar);
    foam = saturate(shore * (0.55 + 0.6 * w1.a + 0.3 * w2.a) + 0.35 * w1.a * w2.a * waveFade
        + 0.6 * smoothstep(0.55, 0.85, gd.z / max(swellHere * 1.2, 1.0)) * w1.a * swellFade * SlonkSwellShare(Col.g));
    // A ship's wake (ShipStir, APlanetBody::ShipStirOf: by its height over the sea's level, 1 at the water and 0 from
    // 200 m up, about 0.7 for a ship held 30 m up by its ground clearance; none from a craft set down, and given only on
    // a world whose seas live): rings of foam spreading from the point on the sea under it (ShipGroundPos, world space),
    // one every two seconds out to sixty metres, and the churn of its downwash below it, on the sea alone. Measured
    // across the sea's surface, so the swell's rise and fall does not move it (its sway does, by under a metre), and
    // only within a hundred metres of that point: the far side of the world lies square to the sea there too.
    float wake = 0.0;
    if (ShipStir > 0.0)
    {
        float3 toShip = WP - ShipGroundPos.xyz;
        float shipR = dot(toShip, toShip) < 1.0e8 ? length(toShip - Nn * dot(toShip, Nn)) : 1.0e9;
        [unroll] for (int kr = 0; kr < 2; kr++)
        {
            float age = frac(Time * 0.25 + 0.5 * (float)kr);
            float ringR = 600.0 + 5400.0 * age;
            wake += (1.0 - smoothstep(0.0, 120.0 + 380.0 * age, abs(shipR - ringR))) * (1.0 - age) * smoothstep(0.0, 0.08, age);
        }
        wake = (wake + 1.0 - smoothstep(300.0, 1500.0, shipR)) * ShipStir * (1.0 - river);
        foam = saturate(foam + wake * (0.35 + 0.65 * w1.a));
    }
    float sandyBed = (1.0 - smoothstep(0.0, 270.0 + 260.0 * pointBar, depthCm)) * exposure;
    sea = lerp(sea, sand, sandyBed * (0.14 + 0.33 * pointBar));
    float turbidity = outflow * (1.0 - smoothstep(190.0, 2350.0, depthCm)) * saturate(Col.g);
    // Most of the colour follows the deflected outlet. Local differences
    // in bed material should only break up the edge of the plume.
    float suspended = saturate(0.76 * brineMix + 0.40 * plume + 0.21 * mixing);
    turbidity *= saturate(0.85 + 0.24 * weathered + 0.15 * fb0);
    sea = lerp(sea, lerp(ShallowColor, siltColor, 0.22 + 0.57 * suspended + 0.14 * pointBar), 0.68 * turbidity);
    float wash = tidalWater * (1.0 - smoothstep(480.0, 2450.0, depthCm));
    float3 turbid = lerp(ShallowColor, siltColor, saturate(0.61 + 0.44 * weathered + 0.18 * fb0));
    sea = lerp(sea, turbid, 0.72 * wash);
    // Sand under shallow water on the lobes at a river mouth. Keep
    // deeper channels dark enough to see where they cross the shelf.
    // At the fresh-to-marine mesh boundary the sea flag changes over
    // one triangle. Keep the tint off that zero-depth line and off the
    // turbid plume. Show the bed on the submerged flanks of the outlet.
    float barDepth = smoothstep(18.0, 105.0, depthCm) * (1.0 - smoothstep(130.0, 460.0, depthCm));
    float clearShelf = 1.0 - smoothstep(0.18, 0.66, max(UV6.y, plume));
    float shoalSand = barDepth * clearShelf * saturate(UV6.x) * saturate(Col.g) * (1.0 - channel);
    sea = lerp(sea, lerp(ShallowColor, sand, 0.36 + 0.28 * pointBar), 0.66 * shoalSand);
    // A river narrower than a pixel or two, with the bars of dry sand along it in the same pixel: what shows a small river
    // from orbit, whose water may be as dark as the ground (rPx: a pixel, in its half-widths). None from nearer, where its
    // water is seen and its banks are the land's; nor on a lake, nor where rivers meet, which only great ones are drawn at
    // from so far.
    rBars = UV4.y > 1e-4 ? 0.7 * inChan * smoothstep(1.0, 3.0, rPx) : 0.0;
    sea = lerp(sea, sand * 1.3, rBars);
    // A lake's bed through its water, as far down as one sees in it (UV7.y its depth there), tinted by the water over it.
    if (LiquidN > 0.5 && still > 0.0)
    {
        float down = wD * 1.0e5 / (300.0 * (1.0 / murk - 1.0) + 1.0);
        float tint = 1.0 - exp(-2.0 * down);
        float3 bed = sand * 0.8 * lerp(float3(1.0, 1.0, 1.0), fresh / max(max(fresh.r, fresh.g), max(fresh.b, 0.02)), tint);
        sea = lerp(sea, bed, still * exp(-3.0 * down));
    }
    // Shoals (ShoalDensity, the share of cells holding one): fish swimming 3 to 40 m down, dark shapes on the sea that
    // fade the deeper they swim, the sun glinting off a flank here and there by day, gone by three kilometres. One in a
    // cell of a lattice on the projection above (52 cells to the noise period, about 200 m), each swimming a loop round
    // a point near the middle of its cell, so it never leaves it and only its own cell is looked at. SlonkFauna::ShoalAt
    // (FaunaHabitat.cpp) mirrors this for the game: a change to the cells, the hash, the gate or the loop goes there too,
    // and to the test Slonk.Fauna.ShoalMirror's float copy of this block, which fails until its copy is brought in line
    // and its CRC of the block (from the "if (ShoalDensity" line to the "if (se < 1.3)" line) is set anew.
    // Nothing of them shows in the dark of the night side, where they are left out.
    float shoalFade = (1.0 - smoothstep(150000.0, 300000.0, dist)) * (1.0 - river) * (1.0 - SeaIce * smoothstep(0.4, 0.7, ice));
    [branch] if (ShoalDensity > 0.0 && shoalFade > 0.0 && night < 1.0)
    {
        float scs = NoisePeriodCm / 52.0;
        float2 sq = pu / scs; float2 sfl = floor(sq); float2 sfr = sq - sfl;
        int2 sc = ((int2)sfl % 52 + 52) % 52;
        uint sax = (aU.x >= aU.y && aU.x >= aU.z) ? 0u : (aU.y >= aU.z ? 1u : 2u);
        uint sh = ((uint)sc.x * 73856093u) ^ ((uint)sc.y * 19349663u) ^ ((41u + sax) * 2654435761u);
        sh = (sh ^ (sh >> 13)) * 0x5bd1e995u; sh ^= sh >> 15;
        if ((float)(sh & 0xffu) / 255.0 < ShoalDensity)
        {
            uint sh2 = (sh ^ 0x9e3779b9u) * 0x85ebca6bu; sh2 ^= sh2 >> 13; sh2 *= 0xc2b2ae35u; sh2 ^= sh2 >> 16;
            float2 sctr = 0.4 + 0.2 * float2((float)((sh >> 8) & 0xffu), (float)((sh >> 16) & 0xffu)) / 255.0;
            float loopR = 0.08 + 0.07 * (float)((sh >> 24) & 0xffu) / 255.0;
            float sdepth = 300.0 + 3700.0 * (float)(sh2 & 0xffu) / 255.0;
            float sphase = 6.2831853 * (float)((sh2 >> 8) & 0xffu) / 255.0;
            float sspeed = 60.0 + 90.0 * (float)((sh2 >> 16) & 0xffu) / 255.0;
            float shalf = 0.06 + 0.09 * (float)((sh2 >> 24) & 0x7fu) / 127.0;
            float sturn = (sh2 >> 31) != 0u ? -1.0 : 1.0;
            float ssn, scn; sincos(sphase + sturn * sspeed / (loopR * scs) * Time, ssn, scn);
            float2 sdir = sturn * float2(-ssn, scn);
            float2 sd = sfr - (sctr + loopR * float2(scn, ssn));
            float along = dot(sd, sdir), across = sd.y * sdir.x - sd.x * sdir.y;
            float se = length(float2(along, across / 0.45)) / shalf;
            if (se < 1.3)
            {
                // A school's edge wavers as its fish shift about.
                se += 0.1 * sin(3.0 * atan2(across, along + 1e-6) + sphase + 0.7 * Time);
                float scov = (1.0 - smoothstep(0.55, 1.0, se)) * shoalFade * (1.0 - 0.7 * smoothstep(300.0, 4000.0, sdepth))
                    * smoothstep(sdepth + 50.0, sdepth + 300.0, depthCm);
                sea *= 1.0 - 0.7 * scov;
                // The glints: a speck in one in fourteen of the 120 cm cells of the school's own frame, each lit a quarter
                // of a second at a time, by day, while a speck is still about a pixel across.
                float2 gq = float2(along, across) * (scs / 120.0);
                float2 gfl = floor(gq);
                uint gh = ((uint)(int)gfl.x * 73856093u) ^ ((uint)(int)gfl.y * 19349663u) ^ ((uint)(int)floor(Time * 4.0) * 83492791u) ^ sh2;
                gh = (gh ^ (gh >> 13)) * 0x5bd1e995u; gh ^= gh >> 15;
                float glint = (gh & 0xffu) < 18u ? 1.0 - smoothstep(0.12, 0.35, length(gq - gfl - 0.5)) : 0.0;
                sea = lerp(sea, float3(0.9, 0.93, 0.95), glint * scov * (1.0 - night) * saturate(120.0 / (dist * 0.0045) - 0.35));
            }
        }
    }
    sea = lerp(sea, float3(0.88, 0.9, 0.92), foam);
    // Plankton (PlanktonGlow): where a bloom drifts on the current (value noise of 26 cells to the noise period, about
    // 400 m, its lattice bent by slow waves of whole cycles to the period, or its blooms were boxes with their sides along the
    // lattice; moving through the sea with Time) the sea glows where it is stirred: in the foam (the swell's breaking
    // crests, broken up by the water's own texture, so the glow never lines up with the swell's regular crests), all
    // along the surf, and in a ship's wake. Given off at night only (Emis, at the end), in PlanktonColor, so
    // left out by day; and the bloom is left out where nothing it shapes shows: where nothing stirs the sea (the open
    // sea past the waves' twenty kilometres) beyond the milky sea's sixty.
    bool bGlowNight = PlanktonGlow > 0.0 && night > 0.0;
    float stir = bGlowNight ? foam + shore * (0.3 + 0.7 * w1.a) + 4.0 * wake : 0.0;
    // The bloom's 400 m cells even out to their mean once they are under a pixel, as the noise octaves do, so a night
    // coast seen from high up glows steadily instead of in a crawling speckle.
    float bloomFade = saturate((NoisePeriodCm / 26.0) / (dist * 0.0045) - 0.35);
    float bloomV = 0.0;
    [branch] if (bGlowNight && bloomFade > 0.0 && (stir > 0.0 || dist < 6000000.0))
    {
        float3 pq = (p + Time * float3(23.0, -17.0, 11.0)) / (NoisePeriodCm / 26.0);
        pq += 0.55 * sin(1.2083049 * pq.yzx + float3(0.0, 2.1, 4.2)) + 0.3 * sin(2.6582707 * pq.zxy + float3(1.3, 3.4, 5.5));
        float3 pfl = floor(pq); float3 pfr = pq - pfl; pfr = pfr * pfr * (3.0 - 2.0 * pfr);
        int3 pc0 = (int3)pfl;
        float bh[8];
        [unroll] for (int ib = 0; ib < 8; ib++)
        {
            int3 pc = ((pc0 + int3(ib & 1, (ib >> 1) & 1, (ib >> 2) & 1)) % 26 + 26) % 26;
            uint hb = ((uint)pc.x * 73856093u) ^ ((uint)pc.y * 19349663u) ^ ((uint)pc.z * 83492791u) ^ (47u * 2654435761u);
            hb = (hb ^ (hb >> 13)) * 0x5bd1e995u; hb ^= hb >> 15;
            bh[ib] = (float)(hb & 0xffffu) / 65535.0;
        }
        bloomV = lerp(lerp(lerp(bh[0], bh[1], pfr.x), lerp(bh[2], bh[3], pfr.x), pfr.y), lerp(lerp(bh[4], bh[5], pfr.x), lerp(bh[6], bh[7], pfr.x), pfr.y), pfr.z);
    }
    if (bGlowNight)
    {
        // 0.35 and 0.1: about the means of the bloom's two smoothsteps over this value noise. Where a bloom is thickest
        // the sea glows faintly of itself as well, unstirred (a milky sea), in drifting patches: in full within twenty
        // kilometres, fading out by sixty, gone before the night side is seen from orbit.
        float stirred = lerp(0.35, smoothstep(0.35, 0.8, bloomV), bloomFade) * stir;
        float milky = 0.35 * lerp(0.1, smoothstep(0.65, 0.95, bloomV), bloomFade) * (1.0 - smoothstep(2000000.0, 6000000.0, dist));
        // The milky glow comes up from within the water, through its surface, which lets less of it out the flatter the sea
        // is seen (it mirrors the black night sky instead: Schlick's Fresnel for water, 1 seen from straight over it). Only
        // where the bloom's cells are squashed under a pixel or so along the view, though: their 400 m foreshortened by the
        // slant, against the footprint bloomFade weighs them by, the Fresnel weight in full under 0.35 of it and gone by 0.85.
        // So the far sea seen edge-on, kilometres of its blooms evened into a few rows at the horizon, no longer glows as a
        // bright line over a dark near sea, and a sea whose blooms still show shows them exactly as before. The stirred glow
        // is the foam's, at the surface, and shows as before (SlonkFauna::MilkySeenThrough copies this).
        float cosV = saturate(dot(Nn, normalize(Cam - WP)));
        float bloomSeen = saturate(2.0 * ((NoisePeriodCm / 26.0) * cosV / (dist * 0.0045) - 0.35));
        float milkyOut = 1.0 - (1.0 - bloomSeen) * pow(1.0 - cosV, 5.0);
        plankton = PlanktonGlow * (stirred + milky * milkyOut) * water * (1.0 - river) * (1.0 - SeaIce * smoothstep(0.4, 0.7, ice));
    }
}
// Texture sets (see FUNCS): cliff on the steep ground, talus on rocky slopes, scrub where it is wet and flat,
// soil elsewhere; the two or so layers present are blended by their heights. Each set modulates the colour
// decided above (its albedo over its mean), perturbs the normal, and brings roughness and occlusion up close.
float nearFade = (1.0 - 0.5 * smoothstep(10000.0, 60000.0, dist)) * (1.0 - smoothstep(100000.0, 250000.0, dist));
// The sets repeat in 5 m. As a pixel covers most of a tile, or
// powder buries the rock, fade to the filtered procedural material.
// Avoid running the triplanar texture projections past that point.
float footprintSq = max(dot(dpx, dpx), dot(dpy, dpy));
// Deflect the baked laminae by a few centimetres. Include the warp in the
// mip footprint and take derivatives before any divergent texture branches.
// The interpolated vertex normal can point straight up at the lip of
// a steep triangle. In that case the top projection stretches over the
// whole wall. Use the triangle plane for projection only where they
// diverge, leaving the lighting normal and consistent slopes alone.
float3 planeR = cross(dpx, dpy);
planeR *= rsqrt(max(dot(planeR, planeR), 1.e-12));
planeR *= dot(planeR, Nn) < 0.0 ? -1.0 : 1.0;
float uprightR = 1.0 - smoothstep(0.37, 0.81, abs(dot(planeR, U)));
float correctR = uprightR * strataRock * (1.0 - smoothstep(0.49, 0.92, dot(planeR, Nn)));
float3 projectR = normalize(lerp(Nn, planeR, 0.86 * correctR));
float3 driftR = U * (sandstone * (24.0 * fb0 + 18.0 * weathered + 13.0 * dipWave));
float3 driftX = ddx(driftR), driftY = ddy(driftR);
// Once the five-metre texture repeats span only a few pixels,
// continue with the coarser procedural color and slope normal.
nearFade *= (1.0 - smoothstep(22500.0, 122500.0, footprintSq))
            * (1.0 - smoothstep(40000.0, 115000.0, dist))
            * (1.0 - smoothstep(0.82, 0.995, snowy * alpineMask));
float3 texMod = 1.0, texN = 0.0, texOrm = float3(1.0, 0.85, 0.5);
#if defined(SLONK_TERRAIN_FAR)
nearFade = 0.0;
#endif
[branch] if (nearFade > 0.001 && water < 0.5)
{
    float rockyT = smoothstep(0.01, 0.94, rocky) * (1.0 - 0.25 * slopeDust);
    float wC = lerp(cliff, smoothstep(0.16, 0.57, slope + ragged), strataRock);
    wC = max(wC, correctR * (1.0 - sediment));
    float wT = (1.0 - wC) * rockyT * (1.0 - sediment);
    float wS = (1.0 - wC) * (1.0 - rockyT) * saturate(scrubzone * 1.5);
    float wG = max(1.0 - wC - wT - wS, 0.0);
    float3 mAcc = 0, nAcc = 0, oAcc = 0; float wAcc = 0;
#define SLONK_LAYER(W, SET, MEAN, SALT) [branch] if (W > 0.1) { float3 m_, n_, o_; SlonkLayer(SET##BC, SET##BCSampler, SET##NR, SET##NRSampler, MEAN, p, dpx, dpy, U, Nn, NoisePeriodCm, nearFade, SALT, m_, n_, o_); float w_ = W * smoothstep(0.10, 0.24, W) * pow(0.25 + o_.b, 4.0); mAcc += w_ * m_; nAcc += w_ * n_; oAcc += w_ * o_; wAcc += w_; }
    [branch] if (wC > 0.1)
    {
        float3 cliffBC, cliffN, cliffOrm;
        SlonkLayer(CliffBC, CliffBCSampler, CliffNR, CliffNRSampler, float3(0.571, 0.528, 0.485),
            p + driftR, dpx + driftX, dpy + driftY, U, projectR, NoisePeriodCm, nearFade, 1u, cliffBC, cliffN, cliffOrm);
        // Keep the joint network in patches of resistant stone. Break up
        // continuous dark seams with a finer, independent grain elsewhere.
        float friable = smoothstep(0.14, 0.83, 0.54 + 1.1 * fb0 - weathered + 0.18 * dipWave);
        // The cliff atlas encodes a continuous crack in colour, height,
        // occlusion and normal. Interrupt it in all four channels together.
        float wornR = max(sandstone, correctR);
        float scouredR = wornR * smoothstep(0.18, 0.54, max(slope, uprightR));
        float infillR = scouredR * (0.68 + 0.31 * smoothstep(-0.21, 0.18, fb0 + 0.4 * weathered));
        float dust = max(sandstone * friable, 0.86 * infillR) * (1.0 - smoothstep(3200.0, 14000.0, dist))
            * (1.0 - smoothstep(225.0, 3600.0, footprintSq));
        cliffBC = lerp(cliffBC, 1.0, wornR * (0.35 + 0.27 * friable + 0.26 * uprightR));
        cliffBC = lerp(cliffBC, clamp(cliffBC, 0.945, 1.08), infillR);
        cliffOrm.r = lerp(cliffOrm.r, 1.0, max(0.57 * sandstone, infillR));
        cliffOrm.b = lerp(cliffOrm.b, 0.56, infillR);
        // The projected normal carries part of the projection axis. Keep
        // only its tangent component so it can't turn the rock away from the sun.
        float3 detailN = cliffN - Nn * dot(Nn, cliffN);
        cliffN = lerp(cliffN, detailN * (0.39 - 0.25 * friable), wornR) * (1.0 - 0.91 * infillR);
        [branch] if (dust > 0.001)
        {
            float3 dustBC, dustN, dustOrm;
            SlonkLayer(TalusBC, TalusBCSampler, TalusNR, TalusNRSampler, float3(0.462, 0.409, 0.363),
                p * 5.0, dpx * 5.0, dpy * 5.0, U, projectR, NoisePeriodCm, nearFade, 43u, dustBC, dustN, dustOrm);
            cliffBC *= lerp(1.0, clamp(dustBC, 0.58, 1.36), 0.48 * dust);
            cliffN += (dustN - Nn * dot(Nn, dustN)) * (0.18 * dust);
            cliffOrm.g = lerp(cliffOrm.g, dustOrm.g, 0.5 * dust);
        }
        float mixC = wC * smoothstep(0.10, 0.24, wC) * pow(0.25 + cliffOrm.b, 4.0);
        mAcc += mixC * cliffBC; nAcc += mixC * cliffN; oAcc += mixC * cliffOrm; wAcc += mixC;
    }
    SLONK_LAYER(wT, Talus, float3(0.462, 0.409, 0.363), 2u)
    SLONK_LAYER(wG, Soil, float3(0.666, 0.564, 0.429), 3u)
    SLONK_LAYER(wS, Scrub, float3(0.318, 0.275, 0.171), 4u)
    if (wAcc > 0.0) { texMod = mAcc / wAcc; texN = nAcc / wAcc; texOrm = oAcc / wAcc; }
    // Regolith, fresh flows and ice crust use the same weights as surface debris.
    // Use integer multiples of the planet period to preserve texture wrapping.
    float powderR = saturate(GroundRegime.x);
    float flowR = saturate(GroundRegime.y);
    float frostR = saturate(GroundRegime.z);
    float looseR = saturate(0.46 + 0.55 * fb0 + 0.21 * weathered + 0.38 * powderR);
    float brokenR = saturate(1.0 - (0.85 * salt + 0.80 * sediment + 0.66 * wet));
    float rubbleMix = (1.0 - snowy) * (1.0 - cliff) * brokenR * nearFade
        * (1.0 - smoothstep(4200.0, 16500.0, dist));
    [branch] if (rubbleMix > 0.001)
    {
        float3 fineBC, fineN, fineOrm;
        float scaleR = 4.0 + round(9.0 * powderR + 3.0 * frostR);
        SlonkLayer(TalusBC, TalusBCSampler, TalusNR, TalusNRSampler, float3(0.462, 0.409, 0.363),
            p * scaleR, dpx * scaleR, dpy * scaleR, U, Nn, NoisePeriodCm, nearFade, 29u, fineBC, fineN, fineOrm);
        float fillR = saturate(0.34 + 0.69 * looseR + 0.45 * frostR - 0.18 * flowR);
        float reliefR = lerp(0.51, 0.20, powderR) + 0.46 * flowR;
        float3 grainsR = lerp(1.0, fineBC, 0.74 - 0.32 * powderR + 0.22 * flowR);
        texMod = lerp(texMod, grainsR, fillR * rubbleMix);
        texN = lerp(texN, fineN * reliefR, fillR * rubbleMix);
        texOrm = lerp(texOrm, fineOrm, fillR * rubbleMix);
        // A porous clinker rind in fresh lava fields, soft dust in impact basins.
        texMod *= 1.0 - rubbleMix * flowR * (0.14 + 0.28 * saturate(1.0 - fineOrm.x));
        texN *= 1.0 - rubbleMix * (0.58 * powderR + 0.63 * frostR);
        texOrm.y = lerp(texOrm.y, 0.94 - 0.48 * frostR, rubbleMix * saturate(powderR + frostR));
    }
    texMod = lerp(texMod, 1.0, snowy); texN *= 1.0 - snowy;
}
// Lineae on an icy crust: the band between the ridges is stained brown (hydrated salts and sulphur) and a
// little rougher than the ice around it. And a dune's sand, which is laid in the same place (SlonkTerrain's Dunes).
// (Which goes under nought in UV3.y where UV3.x says how the ground lies.)
float linea = GeoKind > 0.5 ? 0.0 : max(max(UV3.x, 0.0), saturate(-UV3.y));
// And what the rain has washed down off the heights (DarkWash): over the valleys' floors, and in patches over the plains between; none on
// the slopes and the ribs, which it has washed bare.
float washed = 0.0;
if (DarkWash > 0.0)
{
    // (A valley's by how the ground lies alone: its slope and its rock change from point to point where a stream cuts it, narrower than
    // the cells, and drew a comb of dark teeth along the stream.)
    float inValley = smoothstep(0.0, 0.45, lie + 0.2 * fb0);
    float onPlain = saturate(1.0 - rock * 2.0) * smoothstep(0.3, 0.6, cn + 0.35 * fb0) * (1.0 - smoothstep(0.03, 0.12, slope + 0.5 * ragged)) * (1.0 - smoothstep(0.0, 0.3, -lie));
    washed = DarkWash * max(inValley, onPlain) * (1.0 - water) * (1.0 - saturate(UV5.x));
}
land = lerp(land, land * StainColor, max(linea * 0.85, washed));
land *= texMod;
// A strange world's own geology, where the vertex carries its mark in the lineae's place (GeoKind says which kind):
// drawn over the land in the world's two geology colours, clear of the water and, but for a frozen pan's troughs, of
// the snow.
float geoAll = GeoKind > 0.5 ? smoothstep(0.1, 0.5, UV3.x) * (1.0 - water) : 0.0;
float geo = geoAll * (1.0 - snowy);
float geoGloss = 0.0;
// Where no one builds: the mark itself, snow or no snow, gone by the tenth of it at which SlonkCities founds no town
// and takes no lot (its LandFactor and Buildable), so no street is paved or lit where nothing is built.
float geoBuilt = GeoKind > 0.5 ? smoothstep(0.02, 0.1, UV3.x) : 0.0;
[branch] if (geoAll > 0.001)
{
    // The cells of a jittered lattice in the ground's own space (a whole number to the period, so they carry across a
    // wrap): a crystal field's facets, ten metres across; a pan's polygons and a terrace's pools, twenty; a glass
    // plain's plates, and a spire forest's spires seen from too far for the mesh to carry them, forty. A line is drawn
    // where the pixel is as near the next cell's point as its own (crack), each cell has a shade of its own (cellv),
    // and gd1 is how far the pixel is from its cell's point, squared.
    int gn = GeoKind < 1.5 ? 1024 : (GeoKind < 3.5 ? 512 : 256);
    float3 gq = p / (NoisePeriodCm / (float)gn);
    float3 gqi = floor(gq); float3 gqf = gq - gqi;
    float gd1 = 9.0, gd2 = 9.0;
    uint gbest = 0u;
    for (int gz = -1; gz <= 1; gz++) { for (int gy = -1; gy <= 1; gy++) { for (int gx = -1; gx <= 1; gx++)
    {
        float3 gc = float3(gx, gy, gz);
        int3 gi = int3(gqi + gc);
        gi = ((gi % gn) + gn) % gn;
        uint gh = ((uint)gi.x * 73856093u) ^ ((uint)gi.y * 19349663u) ^ ((uint)gi.z * 83492791u) ^ (77u * 2654435761u);
        gh = (gh ^ (gh >> 13)) * 0x5bd1e995u; gh ^= gh >> 15;
        float3 gr = gc + float3((float)(gh & 0xffu), (float)((gh >> 8) & 0xffu), (float)((gh >> 16) & 0xffu)) / 255.0 - gqf;
        float gd = dot(gr, gr);
        if (gd < gd1) { gd2 = gd1; gd1 = gd; gbest = gh; } else if (gd < gd2) { gd2 = gd; }
    } } }
    // The line thinner than a pixel far off is faded rather than left to sparkle, and what each cell has of its own
    // evens out to the mean as the cells go under a pixel.
    float gedge = sqrt(gd2) - sqrt(gd1);
    float gpix = dist * 0.0012 / (NoisePeriodCm / (float)gn);
    float crack = (1.0 - smoothstep(0.03 + gpix, 0.08 + gpix * 2.0, gedge)) * saturate(0.06 / max(gpix, 0.06));
    float gseen = saturate(0.3 / max(gpix, 0.3));
    float cellv = lerp(0.5, (float)((gbest >> 24) & 0xffu) / 255.0, gseen);
    if (GeoKind < 1.5)
    {
        // Crystal: clear on the faces that look up, deep on its walls, each facet a depth of its own, and glassy.
        float3 cry = lerp(GeoColor2, GeoColor, saturate(1.0 - slope * 2.2) * 0.8 + 0.2 * saturate(fb0 + 0.5)) * (0.7 + 0.6 * cellv);
        land = lerp(land, lerp(cry, GeoColor2, crack * 0.6), geo * 0.92);
        geoGloss = geo * 0.85;
    }
    else if (GeoKind < 2.5)
    {
        // A pan: salt cracked into polygons; on frozen ground the snow's own, its troughs drawn darker.
        land = lerp(land, lerp(GeoColor, GeoColor2, crack * 0.8) * (0.92 + 0.16 * saturate(fb0 + 0.5)), geo * 0.9);
        land *= 1.0 - 0.4 * crack * geoAll * snowy;
    }
    else if (GeoKind < 3.5)
    {
        // Terraces: pale stone on the risers, and on the level treads a mosaic of pools, a rim of the stone between
        // one and the next; each pool pale over the stone where it shallows to its rim, its liquid's own colour
        // where it deepens toward its middle.
        float tread = 1.0 - smoothstep(0.03, 0.12, slope);
        float pool = tread * (1.0 - crack);
        float3 poolC = lerp(lerp(GeoColor, GeoColor2, 0.5), GeoColor2 * (0.75 + 0.35 * cellv), saturate(gedge * 2.5));
        land = lerp(land, lerp(GeoColor, poolC, pool), geo * 0.9);
        geoGloss = geo * pool * 0.9;
    }
    else if (GeoKind < 4.5)
    {
        // Spires: banded rock, a darker bed every few metres of height, clearest on the steep; the floor between them
        // the same stone, bare. On chunks too coarse for their mesh to carry them (PlanetTerrain.cpp's Refine fades
        // the hoodoos out between 80 and 200 m of wavelength, two of the chunk's cells) the forest is stippled dark
        // instead, a spire and its shadow to a cell, evening out to their mean shade as the cells go under a pixel.
        float bed = 0.5 + 0.5 * sin(hN * ReliefCm / 350.0 + fb0 * 3.0);
        land = lerp(land, lerp(GeoColor, GeoColor2, bed * 0.6 * saturate(0.3 + slope * 2.0)), geo * (0.65 + 0.25 * saturate(slope * 2.0)));
        float spot = lerp(0.35, 1.0 - smoothstep(0.04, 0.2, gd1), gseen);
        land *= 1.0 - 0.45 * spot * geo * smoothstep(8000.0, 20000.0, Cell * 2.0);
    }
    else
    {
        // Glass: dark and mirror-smooth, crazed with pale hairlines, each plate a shade of its own.
        float craze = crack * crack;
        land = lerp(land, lerp(GeoColor, GeoColor2, craze * 0.6) * (0.85 + 0.3 * cellv), geo * 0.95);
        geoGloss = geo * (1.0 - craze) * 0.95;
    }
}
float3 base = lerp(land, sea, water);
// Broken pack on cold open water. Coherent patches form floes and
// narrow leads. Locked worlds retain their continuous permanent ice.
float solidCap = step(0.9, SeaIce);
float packMask = (1.0 - solidCap) * saturate(2.0 * SeaIce) * saturate(Col.g) * smoothstep(0.3, 0.88, ice);
// A skewed polar lattice in planet space. Integer repeats keep the
// fracture field continuous where a chunk's noise origin wraps.
float packDetail = 1.0 - smoothstep(4.e5, 2.4e6, dist);
float packField = 0.0;
[branch] if (packMask > 0.0 && packDetail > 0.0)
{
    float2 plateP = float2(foldUV.x + foldUV.y, foldUV.y - foldUV.x) * 37.0;
    plateP += float2(3.1 * cn + 0.84 * weathered, 0.67 * weathered - 2.6 * cn) + 0.139 * fb0;
    float2 originP = floor(plateP);
    float2 innerP = plateP - originP;
    float nearestP = 9.0, secondP = 9.0, chosenP = 0.0;
    [unroll] for (int ip = 0; ip < 9; ++ip)
    {
        float2 offP = float2(ip % 3 - 1, ip / 3 - 1);
        int2 cellP = (((int2)(originP + offP) % 37) + 37) % 37;
        uint idP = (uint)cellP.x * 73856093u ^ (uint)cellP.y * 19349663u ^ 0x9e3779b9u;
        idP = (idP ^ (idP >> 13)) * 0x5bd1e995u; idP ^= idP >> 15;
        float2 jitterP = float2(idP & 1023u, (idP >> 10) & 1023u) / 1023.0;
        float2 diffP = offP + 0.09 + 0.82 * jitterP - innerP;
        float dP = dot(diffP, diffP);
        if (dP < nearestP) { chosenP = (float)(idP >> 20) / 4095.0; }
        secondP = min(secondP, max(nearestP, dP));
        nearestP = min(nearestP, dP);
    }
    float gapP = sqrt(secondP) - sqrt(nearestP);
    // Stress fractures only cut some plates. Vary the scale of the
    // leads with local ice cover so the cellular partition disappears.
    float cracksP = 0.022 + 0.12 * (1.0 - ice) + 0.14 * fb0;
    float jointP = smoothstep(0.09, 0.31, weathered + 0.27 * fb0 + 0.11 * chosenP);
    float breakupP = 0.93 * weathered + 1.1 * (cn - 0.5) + 0.51 * (ice - 0.66) + 0.28 * fb0;
    float floeP = breakupP + (chosenP - 0.51) * smoothstep(0.0, 0.34, gapP) * 0.34;
    packField = min(floeP, gapP - cracksP + 0.29 * jointP + 0.64 * max(breakupP - 0.14, 0.0));
}
float floeEdge = clamp(fwidth(packField), 0.009, 0.22);
float floeCover = packMask * lerp(0.53, smoothstep(-floeEdge, floeEdge, packField), packDetail);
float seaIce = saturate(solidCap * smoothstep(0.4, 0.7, ice) + floeCover) * water;
float3 packTint = lerp(float3(0.47, 0.74, 0.82), float3(0.97, 0.99, 1.0), smoothstep(0.0, 0.082, packField));
float slush = (1.0 - smoothstep(0.0, 0.19, abs(packField))) * packMask * packDetail;
base = lerp(base, ShallowColor * float3(0.48, 0.88, 0.95), 0.54 * slush * water);
packTint *= saturate(0.94 + 0.20 * fb0 + 0.22 * weathered);
base = lerp(base, IceColor * lerp(lerp(0.82, 1.0, smoothstep(0.7, 1.0, ice)).xxx, packTint, packMask * packDetail), seaIce);

// Detail bump from the analytic gradient, scaled by a height that grows with rockiness, plus the texture normals.
float bumpCm = (25.0 + 320.0 * rocky) * (1.0 - water) * (1.0 - snowy * 0.6) * (1.0 - geoGloss);
bumpCm *= 1.0 + 0.46 * outcropMask * (1.0 - snowy) - 0.47 * alpineMask * snowy;
bumpCm *= (1.0 + 0.37 * crackShade - 0.29 * slopeDust) * (1.0 - 0.56 * sandstone);
float dh1 = dot(gfb, T1) * bumpCm;
float dh2 = dot(gfb, T2) * bumpCm;
// A geology's glassy faces (crystal, a pool, a plate of glass) carry none of the soil's or the rock's texture.
texN *= 1.0 - geoGloss;
Nrm = normalize(Nn - T1 * dh1 - T2 * dh2 + texN * (1.0 - water) + waterN * water * (1.0 - seaIce));
float seaRough = lerp(OceanRoughness, 0.12, river);
seaRough = lerp(lerp(seaRough, 0.09, 0.5 * (1.0 - smoothstep(300000.0, 2000000.0, dist))), 0.7, max(foam, rBars));
// Rain still falling on it dimples it past where its rings are seen, so it mirrors less sharply (as far as the wet ground
// is drawn about the camera).
float rainDimple = saturate(RainRate / 6.0) * (1.0 - smoothstep(WetReach * 0.7, WetReach * 1.3, dist));
seaRough = max(seaRough, 0.22 * rainDimple);
float snowRough = lerp(0.35, 0.58 + 0.26 * powder, alpineMask);
float stoneRough = 0.11 * slopeDust + 0.08 * crackShade + LandRoughness * (0.8 + 0.2 * rocky) - 0.12 * outcropMask * (1.0 - fissure);
Rough = lerp(lerp(saturate(stoneRough), snowRough, snowy), seaRough, water);
Rough = lerp(Rough, texOrm.g, 0.6 * nearFade * (1.0 - water) * (1.0 - snowy));
Rough = lerp(Rough, 0.8, linea * 0.5);
Rough = lerp(Rough, 0.07, geoGloss);
Rough = lerp(Rough, 0.35, seaIce);
Rough = lerp(Rough, 0.30 + 0.13 * powder, glacial * (1.0 - water));
Rough = lerp(Rough, 0.46, floodMud * (1.0 - water) * 0.54);
Rough = lerp(Rough, 0.23, margin * wetLip * (1.0 - water));
AO = lerp(1.0, texOrm.r, nearFade * (1.0 - water) * (1.0 - geoGloss));

float lowland = 1.0 - saturate(hN * ReliefCm / 250000.0);
// The settlement points were found above the forest, which their clearings thin.
// SettleWet is the driest ground the world's people settle (Civilization.h: 0.3, or none at all for a desert people), as
// SlonkCities gates its towns.
// No one builds on a strange world's own geology (SlonkCities founds no town and takes no lot there).
float city = settled * (1.0 - water) * saturate((wet - SettleWet + 0.05) * 4.0) * (1.0 - saturate(slope * 12.0)) * lowland * saturate(fb0 * 4.0 + 0.6) * (1.0 - geoBuilt);
// Built-up ground by day: paving and roofs grey the land where the lights are at night, where the people pave
// (StreetGrid: an industrial or later people that builds on a grid; not a village's, nor a grown town's).
// (Charred, a gone people's, and half grown over.)
base = lerp(base, Glassed > 0.5 ? float3(0.12, 0.112, 0.1) : float3(0.30, 0.29, 0.28), saturate(city * 1.5) * (Glassed > 0.5 ? 0.45 : 0.7) * StreetGrid);
float3 bareGround = base, bareNrm = Nrm; float bareRough = Rough;
// Streets and ways: a city at a cluster point or a town at a town point lays out its ground as its people do
// (WayStyle, Civilization.h's EWayStyle). A grid-building people's blocks on a grid (bearing and pitch from its seed,
// as the buildings are laid), its streets and avenues, its squares and its gardens; a grown town's ring ways and spiral spokes and its plaza in pale stone, their edges aglow at
// night; a village's dirt lanes, a hamlet's trodden paths. Not at a point the people would sooner have built into a
// cliff (CliffAffinity: whether they found one is not known here), where the grid-builders' streets are all the same,
// as they try the open land first.
[branch] if (water < 0.5 && lit > 0.0)
{
    // Which settlement's ground this is, as SlonkCities chooses (its PaintAt mirrors this): the weights at the points
    // themselves, as EnumerateTowns measures them, not at the pixel (the cluster point's region, a city's weight; the
    // town point's region and cluster, a town's), the points themselves found among those near the surface.
    float regionC = SlonkWeightNear(regionP, nRegionP, clusterRel / 2560000.0, 0.05, 0.7);
    float regionT = SlonkWeightNear(regionP, nRegionP, townRel / 2560000.0, 0.05, 0.7);
    float clusterT = SlonkWeightNear(clusterP, nClusterP, townRel / 640000.0, 0.02, 0.5);
    bool nearC = dc1 < 99.0, nearT = dt1 < 99.0;
    float cityR = 640000.0 * (0.25 + 0.2 * regionC);
    // (A point too weak for a town as good as none: the road by it is cut as short as by the least.)
    float townS = regionT * clusterT;
    townS = townS >= 0.3 ? townS : 0.0;
    float townR = 160000.0 * (0.2 + 0.3 * townS);
    // The footprints are round the sites SlonkCities builds on: each Worley point taken down onto the sphere (it lies
    // off the surface by up to half its cell, kilometres), the pixel's offset from it measured across the ground.
    float3 upC = normalize(U * PlanetRadiusCm - clusterRel), upW = normalize(U * PlanetRadiusCm - townRel);
    float3 relC = clusterRel - upC * dot(clusterRel, upC);
    float3 relW = townRel - upW * dot(townRel, upW);
    // A city's ground, lived at or not (no road crosses it); a town's, where no city has claimed it.
    bool cityClaim = nearC && regionC >= 0.35;
    bool inCity = cityClaim && length(relC) < cityR * 1.05;
    float3 relCU = clusterRel - U * dot(clusterRel, U), relTU = townRel - U * dot(townRel, U);
    bool claimed = cityClaim && length(relCU - relTU) < cityR + townR + 30000.0;
    bool inTownSite = !inCity && nearT && townS >= 0.3 && !claimed && length(relW) < townR * 1.05;
    // The roads' gate is the settlement weight at the pixel.
    float townSp = region * cluster;
    float3 rel = inCity ? relC : relW;
    uint H = inCity ? clusterH : townH;
    float kept = inCity ? keptC : keptT;
    float Rr = inCity ? cityR : townR;
    // The same land gating the lights and the builder use: level, wet, low ground only.
    float landOk = saturate((wet - SettleWet + 0.05) * 4.0) * (1.0 - saturate(slope * 12.0)) * lowland * (1.0 - geoBuilt);
    // The settlement's own up, at its site, and its frame (FTownFrame).
    float3 upT = inCity ? upC : upW;
    float3 eT = normalize(cross(float3(0, 0, 1), upT)); float3 nT = cross(upT, eT);
    float ang = SlonkU(SlonkMix(H, 11u)) * 3.14159265;
    float3 gX = eT * cos(ang) + nT * sin(ang); float3 gY = cross(upT, gX);
    float lx = dot(rel, gX), ly = dot(rel, gY);
    bool inSite = inCity || inTownSite;
    // A way fades out as it narrows to under a pixel on the screen, before it shimmers (a telephoto view shows it from
    // far off, a wide one loses it near); a grown way's glow widens to a pixel and a half instead, dimmed to match.
    float pixCm = max(max(length(dpx), length(dpy)), 1.0);
    float hwWay = WayStyle > 2.5 ? 300.0 : (WayStyle > 1.5 ? 75.0 : 175.0);
    float wayFade = smoothstep(0.3, 0.8, hwWay / pixCm);
    float gw = max(40.0, pixCm * 1.5);
    float glowFade = min(1.0, 80.0 / gw) * (1.0 - smoothstep(1500000.0, 4000000.0, dist));
    // A settlement's ways are at full strength where the builder laid it out (TownMap, by the towns' numbers), which is all
    // there is within TownsNear of the view, wherever the ground will take a building; further off, before any is built, by the
    // land it would be founded on. (By that alone a city on a gentle slope a kilometre up had buildings and hardly a street, a
    // village there no lanes.)
    float2 built = inSite && TownsNear > 0.0 ? SlonkTownBuilt(TownMap, H) : float2(0.0, 0.0);
    float byMap = inSite && TownsNear > 0.0 ? 1.0 - smoothstep(0.65 * TownsNear, TownsNear, dist) : 0.0;
    if (StreetGrid > 0.0 && inSite)
    {
        // Their streets and the ground of their lots (Shaders/Streets.ush).
        float strong = byMap > 0.0 ? built.y : (inCity ? min(1.0, 0.5 + 0.6 * regionC) : 0.6 * townS);
        float onGround = (1.0 - smoothstep(0.07, 0.13, slope)) * (1.0 - geoBuilt) * (1.0 - smoothstep(0.3, 0.6, SlonkParkOf(float2(lx, ly), Rr, H)));
        float ofLand = (1.0 - smoothstep(0.97, 1.0, length(rel) / Rr)) * lerp(landOk * kept, built.x, byMap);
        // (A gone people's whole wherever the land has any: the burned ground they are drawn into is weighed by it below.)
        float cover = onGround * (Glassed > 0.5 ? (ofLand > 0.0 ? 1.0 : 0.0) : ofLand);
        // (None under what is glass whatever its edge does: SlonkBurnedGround.)
        float4 blast = SlonkBlast(H, inCity, Rr);
        bool underGlass = Glassed > 0.5 && blast.w > 0.5 && length(float2(lx, ly) - blast.xy) < 0.7 * blast.z;
        [branch] if (cover > 0.0 && !underGlass)
        {
            float pitch = 3600.0 + 1400.0 * SlonkU(SlonkMix(H, 17u));
            float2 wid = float2(abs(dot(dpx, gX)) + abs(dot(dpy, gX)), abs(dot(dpx, gY)) + abs(dot(dpy, gY)));
            FSlonkStreets St = SlonkTownStreets(TownFigure, float2(lx, ly) / TownScale, pitch, Rr / TownScale, H, inCity, strong, TownLawns, StreetAge, wid / TownScale, Glassed > 0.5 ? 0.0 : night, NightLightColor, Glassed > 0.5 ? 0.0 : Time, base, lerp(LandColor, LandColor2, 0.1), saturate((wet - 0.2) * 3.0) * (1.0 - ice));
            base = lerp(base, St.Col, cover);
            Rough = lerp(Rough, St.Rough, cover);
            Nrm = normalize(lerp(Nrm, Nn, 0.9 * St.Hard * cover));
            paved = St.Hard * cover;
            // (Lit lamp by lamp as far as a lamp can be told; from further off as the town's glow below, which it gives way to.)
            streetNear = cover * (1.0 - smoothstep(600.0, 3000.0, max(wid.x, wid.y)));
            streetGlow = St.Emis * streetNear;
        }
        // A gone people's (Civilization.h's bGlassed): their streets under the dust, their traffic where it stopped, and the glass
        // the fire left to one side of its heart, over parks and all.
        [branch] if (Glassed > 0.5)
        {
            float burned = ofLand * (1.0 - geoBuilt);
            [branch] if (burned > 0.0)
            {
                // (Gone under the ground toward the town's edge, and toward where the next one's ground begins, which cut it in a line.)
                float within = min((1.0 - length(rel) / Rr) / 0.4, (inCity ? sqrt(dc2) - sqrt(dc1) : sqrt(dt2) - sqrt(dt1)) / 0.12);
                float3 burnCol = base; float burnRough = Rough, left;
                float glassy = SlonkBurnedGround(float2(lx, ly), blast, H, pixCm, within, bareGround, bareRough, burnCol, burnRough, left);
                // (From the bare ground, not from the streets on it: they showed again in a ring at the rim, where both fade. And they are
                // as flat and as hard as they show.)
                base = lerp(bareGround, burnCol, burned); Rough = lerp(bareRough, burnRough, burned);
                Nrm = lerp(bareNrm, Nrm, left * burned); paved *= left * burned;
                Nrm = normalize(lerp(Nrm, Nn, 0.88 * glassy * burned));
                geoGloss = max(geoGloss, glassy * burned);
            }
        }
    }
    else if (WayStyle > 0.5 && inSite && kept > 0.0 && SlonkU(SlonkMix(H, 0xC1u)) >= CliffAffinity)
    {
        float plaza;
        float clr = SlonkTownWays(lx, ly, H, WayStyle, inCity, Rr, plaza);
        float inTown = (1.0 - smoothstep(1.0, 1.05, length(rel) / Rr)) * lerp(landOk, built.x * (1.0 - smoothstep(0.12, 0.25, slope)) * (1.0 - geoBuilt), byMap);
        wayCover = max((1.0 - smoothstep(-50.0, 30.0, clr)) * wayFade, WayStyle > 2.5 ? plaza : 0.0) * inTown;
        if (WayStyle > 2.5) { wayGlow = (1.0 - smoothstep(0.0, gw, abs(clr + 45.0))) * glowFade * inTown; }
        // (By night near by, what is lit there is its windows and its ways.)
        streetNear = built.x * byMap * (1.0 - smoothstep(1.0, 1.05, length(rel) / Rr)) * (1.0 - smoothstep(600.0, 3000.0, pixCm));
    }
    // A road between the two nearest settlement points (the pair this pixel lies between), out of the town at its near
    // end and off any city's ground, where both are lived at (and, for a people who do not pave, neither is one they
    // would sooner have built into a cliff) and the pixel's ground will take one.
    bool roadEnds = keptT * keptT2 > 0.0 && (WayStyle < 0.5 || (SlonkU(SlonkMix(townH, 0xC1u)) >= CliffAffinity && SlonkU(SlonkMix(town2H, 0xC1u)) >= CliffAffinity));
    if (dt2 < 99.0 && !inCity && townSp > 0.08 && roadEnds)
    {
        // From the nearest site to the second, across the ground: both points' offsets laid in the pixel's own
        // tangent plane, so their heights off the sphere do not hold the road off the ground.
        float3 ap = townRel - U * dot(townRel, U);
        float3 ab = ap - (town2Rel - U * dot(town2Rel, U));
        float clr = SlonkRoad(ap, ab, U, townH, town2H, WayStyle, townR);
        // (Nor down in a canyon: its walls take none, and a strip lay across its floor from one to the other, a road from nowhere.)
        float road = (1.0 - smoothstep(-100.0, 50.0, clr)) * (1.0 - saturate(slope * 8.0)) * saturate((wet - SettleWet + 0.1) * 5.0) * (1.0 - geoBuilt) * (1.0 - smoothstep(0.2, 0.5, canyon));
        if (WayStyle < 0.5) { paving = max(paving, road); }
        else
        {
            wayCover = max(wayCover, road * wayFade);
            if (WayStyle > 2.5) { wayGlow = max(wayGlow, (1.0 - smoothstep(0.0, gw, abs(clr + 45.0))) * glowFade * road); }
        }
    }
    // (Nobody has mended a gone people's roads: they come and go under the ground, by the middle of the two towns, which is one place
    // from end to end of a road.)
    if (Glassed > 0.5) { paving *= 0.75 * smoothstep(0.35, 0.6, SlonkBdNoise((townRel + town2Rel) / 13000.0)); }
    base = lerp(base, float3(0.11, 0.11, 0.12), paving * 0.9);
    paved = max(paved, paving);
    // Pale stone for the grown; for the early ages bare earth, darker and browner than any grass or scrub round it
    // (a dry world's ochre ground included), a village's lanes and tracks packed darker than a hamlet's trodden paths.
    float3 wayCol = WayStyle > 2.5 ? float3(0.66, 0.63, 0.56) : (WayStyle > 1.5 ? float3(0.31, 0.25, 0.18) : float3(0.24, 0.19, 0.14));
    base = lerp(base, wayCol, wayCover * (WayStyle > 1.5 && WayStyle < 2.5 ? 0.75 : 0.9));
}
// The ground wet after rain, and all that is laid on it, its streets too (Wetness: UPlanetPrecipComponent's, 0 dry to 1 soaked, about the camera out to some WetReach
// cm, fading past it): soil darkened as water fills it, rock, paving and what grows on it less so, all glossier; and standing water
// on the flat once it is soaked, mirror-smooth, the bump gone under it: puddles from a stride to some six metres across, by
// the 4 m and 2 m noise, gathered where the 16 m noise lies high, and gone as they come down to a pixel. (Drawn by the 16 m
// noise itself, near black and out to ten kilometres, they were pools thirty metres wide: camouflage, from the air.) None
// on the sea, on snow or on glass; at 0 the ground is exactly as it was.
// Standing water mirrors the sky over it (water's Fresnel, Schlick from 0.02; the sky as the sky light captures it, clouds and
// all, in the mirrored direction. The surface's own reflection has as much of it as the sky light is bright, half near a world:
// this is the rest. None under an unbroken deck, where the sky light is set brighter, ASlonkGameMode's SkyLightIntensityOvercast:
// a hazy moon's air dims the sky as it is seen from the ground, the capture has none of that, and its own share is right alone).
float3 wetSky = float3(0.0, 0.0, 0.0);
[branch] if (Wetness > 0.0 && water < 1.0 && dist < 1.3 * WetReach)
{
    float rainWet = Wetness * (1.0 - smoothstep(WetReach * 0.7, WetReach * 1.3, dist)) * (1.0 - water) * (1.0 - snowy) * (1.0 - geoGloss);
    base *= lerp(1.0, lerp(lerp(0.45, 0.78, saturate(wet * 1.5) * (1.0 - beach)), 0.7, max(rocky, paved)), rainWet);
    Rough = lerp(Rough, lerp(0.35, 0.25, rocky), rainWet);
    float puddle = smoothstep(0.6, 0.67, 0.6 * val[2] + 0.4 * lerp(0.5, val[3], wgt[3])) * smoothstep(0.42, 0.62, val[0]) * saturate(wgt[2] * 1.5) * (1.0 - smoothstep(0.015, 0.05, slope)) * rainWet * smoothstep(0.6, 1.0, Wetness);
    base = lerp(base, base * 0.5, puddle);
    Rough = lerp(Rough, 0.03 + 0.17 * saturate(RainRate / 6.0), puddle);
    Nrm = normalize(lerp(Nrm, Nn, puddle));
    // Rain still falling on it (RainRate): rings where the drops land, within some 30 m, on the axes the sea's are drawn on.
    if (RainRate > 0.0 && puddle > 0.0 && dist < 3000.0)
    {
        float3 aUq = abs(U);
        float2 pq; float3 Tq, Bq;
        if (aUq.x >= aUq.y && aUq.x >= aUq.z) { pq = p.yz; Tq = float3(0, 1, 0); Bq = float3(0, 0, 1); }
        else if (aUq.y >= aUq.z) { pq = p.xz; Tq = float3(1, 0, 0); Bq = float3(0, 0, 1); }
        else { pq = p.xy; Tq = float3(1, 0, 0); Bq = float3(0, 1, 0); }
        float2 rg = SlonkRainRings(pq, Time, RainRate);
        Nrm = normalize(Nrm - (Tq * rg.x + Bq * rg.y) * (puddle * (1.0 - smoothstep(1500.0, 3000.0, dist))));
    }
    if (puddle > 0.0)
    {
        float3 vw = normalize(CamVecWS);
        float3 nw = normalize(VNWS);
        float cosV = saturate(dot(vw, nw));
        float fres = 0.02 + 0.98 * pow(1.0 - cosV, 5.0);
        // (The sky light's color has the exposure its capture was taken at divided out of it: put back, it is how bright it is set.)
        float skyHad = max(View.SkyLightColor.r, max(View.SkyLightColor.g, View.SkyLightColor.b)) * View.RealTimeReflectionCapturePreExposure;
        wetSky = puddle * fres * saturate(1.0 / max(skyHad, 1.0e-3) - 1.0) * (1.0 - smoothstep(0.55, 0.75, skyHad)) * MaterialExpressionSkyLightEnvMapSample(reflect(-vw, nw), Rough);
    }
}
Emis = NightLightColor * (NightLightIntensity * city * night * (1.0 - streetNear) + LampsLit * (0.35 * paving * night + 1.5 * wayGlow * night)) + LampsLit * streetGlow + float3(1.0, 0.28, 0.05) * (LavaEmissive * water * (0.6 + 0.8 * (fb0 + 0.5)));
// The plankton's glow, stirred in the sea above, by night.
if (plankton > 0.0) { Emis += PlanktonColor.rgb * (plankton * night); }
Emis += wetSky;
[branch] if (berg > 0.5)
{
    float topIce = smoothstep(0.43, 0.88, UV2.y + fb0 * 0.11) * (1.0 - smoothstep(0.13, 0.57, slope));
    // Pale band where surf cuts the foot, with compressed blue laminae above it.
    float waveLine = 1.0 - smoothstep(0.012, 0.071, abs(UV2.y - 0.066 + fb0 * 0.071));
    // Two sets of shear planes cut into the flank. Integer directions
    // preserve the wrapped noise period. Break each plane into short
    // segments and feather the cuts as they become smaller than a pixel.
    float2 planesIce = float2(dot(foldUV, float3(607, -267, 123)), dot(foldUV, float3(193, 451, -74)));
    planesIce += float2(0.14, -0.22) * fb0 + float2(0.48, 0.27) * weathered;
    float2 grooveIce = abs(frac(planesIce + 0.5) - 0.5);
    float2 footprintIce = max(fwidth(planesIce), 0.003);
    float2 cutsIce = (1.0 - smoothstep(0.002, 0.012 + footprintIce, grooveIce)) * saturate(0.015 / footprintIce);
    float fracture = max(cutsIce.x * smoothstep(0.52, 0.84, val[1]), cutsIce.y * smoothstep(0.57, 0.88, val[0]));
    fracture *= 1.0 - 0.84 * topIce;
    float strata = smoothstep(0.30, 0.71, val[0] + 0.56 * fb0 + 0.19 * weathered);
    float3 flank = lerp(float3(0.055, 0.43, 0.62), float3(0.84, 0.96, 1.0),
                        saturate(0.17 + 0.79 * UV2.y + 0.37 * fb0 + 0.24 * weathered));
    flank *= 0.91 + 0.12 * strata;
    flank = lerp(flank, float3(0.73, 0.93, 1.0), 0.50 * waveLine);
    float3 frost = lerp(float3(0.74, 0.87, 0.94), float3(1.0, 0.99, 1.0), saturate(0.56 + 1.45 * fb0));
    base = IceColor * lerp(flank, frost, topIce) * lerp(float3(1,1,1), float3(0.43,0.71,0.81), fracture);
    Nrm = normalize(Nn - (70.0 + 45.0 * strata) * gfb);
    Rough = lerp(0.19 + 0.16 * strata, 0.69, topIce);
    AO = 1.0;
    Emis = float3(0, 0, 0);
}
return base;
"""

TEX_SETS = ["Cliff", "Talus", "Soil", "Scrub"]
TEX_KINDS = ["BC", "NR"]
TEX_FOLDER = "/Game/Slonk/Terrain"
TEX_INPUTS = [f"{s}{k}" for s in TEX_SETS for k in TEX_KINDS]

WPO_INPUTS = ["Fn", "LP", "UV7", "OX", "OY", "OZ", "ORX", "ORY", "ORZ", "Cam", "WP", "PlanetRadiusCm", "NoisePeriodCm", "Time", "SwellCm", "UV2", "SeaIce", "Col"]
INPUTS = ["Fn", "N", "LP", "UV0", "UV1", "UV2", "UV3", "UV4", "UV5", "UV6", "UV7", "Col", "ColA", "OX", "OY", "OZ", "Cell", "ORX", "ORY", "ORZ", "Cam", "WP", "PlanetRadiusCm", "WaterNR", "LiquidMap", "LiquidN", "TownMap", "TownsNear", "StreetAge", "TownScale", "TownFigure", "TownLawns", "Time", "SwellCm"] + TEX_INPUTS + [
          "OceanColor", "ShallowColor", "FreshColor", "StainColor", "CrustColor", "LandColor", "LandColor2", "MountainColor", "IceColor", "NightLightColor",
          "OceanRoughness", "LandRoughness", "NightLightIntensity", "LavaEmissive", "SunDirection",
          "NoisePeriodCm", "Glassed", "LampsLit", "ReliefCm", "OceanDepthCm", "TX", "TY", "TZ", "StreetGrid", "SettleWet", "SettleDensity", "WayStyle", "CliffAffinity", "CanopyShade", "CoverGain", "TreeLife", "Clearings", "Beds", "DarkWash", "SeaIce",
          "PlanktonGlow", "PlanktonColor", "ShoalDensity", "ShipGroundPos", "ShipStir", "GeoKind", "GeoColor", "GeoColor2", "Wetness", "WetReach", "RainRate", "CamVecWS", "VNWS", "GroundRegime"]


def terrain_code(variant):
    """Use the same graph, pin layout and wave displacement on adjoining tiles."""
    if not variant:
        return CODE
    if variant not in ("Dry", "Water", "Far"):
        raise ValueError(variant)
    flag = "SLONK_TERRAIN_" + variant.upper()
    return f"#define {flag} 1\n{CODE}\n#undef {flag}\n"


def build():
    # matgraph.check overrides NAME to build a single comparison asset.
    if NAME != BASE_NAME:
        variant = NAME.removesuffix("_Check").removeprefix(BASE_NAME)
        _build(NAME, terrain_code(variant))
        return
    for variant in ("", "Dry", "Water", "Far"):
        _build(NAME + variant, terrain_code(variant))


def _build(name, code):
    wipe(name)
    g = G(name, {"ShadingModel": "MSM_DefaultLit", "BlendMode": "BLEND_Opaque", "bTangentSpaceNormal": False, "TwoSided": False})
    # The code works in the world's own frame, the chunks' (they are not turned in it): its radial, its texture frames
    # and its gradients are made there. What comes in from the world (the normal, the camera, the pixel, the sun, the ship)
    # is brought into it, and the normal and the swell taken back out; with the world turned, mixing the two had tilted
    # the bump, the texture blend and the water against the ground (only at a world's own unturned start did they agree).
    def to_local_vec(src):
        t = g.node("Transform", {"TransformSourceType": "TRANSFORMSOURCE_World", "TransformType": "TRANSFORM_Local"}); g.c(src, t, ""); return t
    def to_world_vec(src, out=""):
        t = g.node("Transform", {"TransformSourceType": "TRANSFORMSOURCE_Local", "TransformType": "TRANSFORM_World"}); g.c(src, t, "", out); return t
    def to_local_pos(src):
        t = g.node("TransformPosition", {"TransformSourceType": "TRANSFORMPOSSOURCE_World", "TransformType": "TRANSFORMPOSSOURCE_Local"}); g.c(src, t, ""); return t
    n = to_local_vec(g.node("VertexNormalWS"))
    psp = g.node("PreSkinnedPosition")
    vi = g.node("VertexInterpolator"); g.c(psp, vi, "VS")
    uv0, uv1, uv2, uv3, uv4, uv5, uv6, uv7 = g.texcoord(0), g.texcoord(1), g.texcoord(2), g.texcoord(3), g.texcoord(4), g.texcoord(5), g.texcoord(6), g.texcoord(7)
    col = g.node("VertexColor")
    ox, oy, oz, cell = g.scalar("ChunkOX", 0.0, cpd=0), g.scalar("ChunkOY", 0.0, cpd=1), g.scalar("ChunkOZ", 0.0, cpd=2), g.scalar("ChunkCell", 100.0, cpd=3)
    orx, ory, orz = g.scalar("ChunkORX", 0.0, cpd=4), g.scalar("ChunkORY", 0.0, cpd=5), g.scalar("ChunkORZ", 1.0, cpd=6)
    # The chunk origin's tile of the noise period, whole periods per axis: with OX..OZ, planet space for the settlements.
    tx, ty, tz = g.scalar("ChunkTX", 0.0, cpd=7), g.scalar("ChunkTY", 0.0, cpd=8), g.scalar("ChunkTZ", 0.0, cpd=9)
    fn = g.custom(FUNCS, [], "CMOT_Float1", "texture set functions")
    cam = to_local_pos(g.node("CameraPositionWS"))
    wp = to_local_pos(g.node("WorldPosition"))
    vecs = {
        "GroundRegime": (0., 0., 0.),
        "OceanColor": (0.05, 0.17, 0.35), "ShallowColor": (0.1, 0.35, 0.5), "FreshColor": (0.06, 0.16, 0.17), "StainColor": (0.78, 0.5, 0.34), "CrustColor": (0.86, 0.85, 0.81), "LandColor": (0.30, 0.36, 0.18), "LandColor2": (0.55, 0.45, 0.28),
        "MountainColor": (0.55, 0.52, 0.50), "IceColor": (0.90, 0.93, 0.97), "NightLightColor": (1.0, 0.8, 0.5), "SunDirection": (1.0, 0.0, 0.0),
        # The sea's life (SlonkFauna::SeaLifeOf): the plankton's glow, blue-green as on an Earth; the point under a ship
        # stirring the sea, world space (APlanetBody::UpdateShipWake).
        "PlanktonColor": (0.08, 0.7, 0.85), "ShipGroundPos": (0.0, 0.0, 0.0),
        # A strange world's own geology (SlonkGenome::GeologyColors): its two colours.
        "GeoColor": (0.5, 0.5, 0.5), "GeoColor2": (0.2, 0.2, 0.2),
    }
    # (LampsLit: the share of its streets' lamps that burn; NightLightIntensity has that in it already.)
    scal = {"LampsLit": 1.0, "Glassed": 0.0, "Beds": 1.0, "DarkWash": 0.0, "OceanRoughness": 0.22, "LandRoughness": 0.9, "NightLightIntensity": 0.0, "LavaEmissive": 0.0, "NoisePeriodCm": 1048576.0, "ReliefCm": 3.8e6, "OceanDepthCm": 5.0e5, "PlanetRadiusCm": 6.371e8, "SwellCm": 120.0, "StreetGrid": 1.0, "SettleWet": 0.3, "SettleDensity": 1.0, "WayStyle": 0.0, "CliffAffinity": 0.0, "CanopyShade": 0.4, "CoverGain": 2.0, "TreeLife": 1.0, "Clearings": 1.0, "SeaIce": 0.0,
            # 0: no map of what its rivers and lakes carry (LiquidMap): all of them FreshColor.
            "LiquidN": 0.0,
            # 0: no map of the towns that are built (TownMap); else how far from the view it can be gone by, cm. And who paves: ETechAge.
            "TownsNear": 0.0, "StreetAge": 3.0, "TownScale": 1.0, "TownFigure": 0.0, "TownLawns": 0.0,
            # 0: a sea with no plankton, no shoals and no ship stirring it, left exactly as it was.
            "PlanktonGlow": 0.0, "ShoalDensity": 0.0, "ShipStir": 0.0,
            # 0: no geology of its own, and the vertex's mark is the lineae's, as on every world near home.
            "GeoKind": 0.0,
            # 0: dry ground, exactly as it was (rain wets it about the camera: UPlanetPrecipComponent).
            "Wetness": 0.0, "WetReach": 1.5e6, "RainRate": 0.0}
    e = g.custom(code, INPUTS, "CMOT_Float3", "terrain layers, textures, bump, lights", includes=["/Slonk/Streets.ush"], extra_outputs=(("Nrm", "CMOT_Float3"), ("Rough", "CMOT_Float1"), ("Emis", "CMOT_Float3"), ("AO", "CMOT_Float1")))
    for pin, src in [("Fn", fn), ("N", n), ("LP", vi), ("UV0", uv0), ("UV1", uv1), ("UV2", uv2), ("UV3", uv3), ("UV4", uv4), ("UV5", uv5), ("UV6", uv6), ("UV7", uv7), ("Col", col), ("OX", ox), ("OY", oy), ("OZ", oz), ("Cell", cell), ("ORX", orx), ("ORY", ory), ("ORZ", orz), ("Cam", cam), ("WP", wp), ("TX", tx), ("TY", ty), ("TZ", tz), ("CamVecWS", g.node("CameraVectorWS")), ("VNWS", g.node("VertexNormalWS"))]:
        g.c(src, e, pin)
    wn = g.node("TextureObjectParameter", {"ParameterName": "WaterNR", "Texture": {"refPath": f"{TEX_FOLDER}/T_Water_NR.T_Water_NR"}})
    g.c(wn, e, "WaterNR")
    # (Read by its own sampler, clamped and with no mips, whatever texture stands in for it here.)
    g.c(g.node("TextureObjectParameter", {"ParameterName": "LiquidMap", "Texture": {"refPath": f"{TEX_FOLDER}/T_Water_NR.T_Water_NR"}}), e, "LiquidMap")
    # (And this one read by the texel, by no sampler at all.)
    g.c(g.node("TextureObjectParameter", {"ParameterName": "TownMap", "Texture": {"refPath": f"{TEX_FOLDER}/T_Water_NR.T_Water_NR"}}), e, "TownMap")
    tm = g.node("Time"); g.c(tm, e, "Time")
    swell = g.scalar("SwellCm", 120.0); g.c(swell, e, "SwellCm")
    scalnodes = {}
    for set_ in TEX_SETS:
        for kind in TEX_KINDS:
            asset = f"T_{set_}_{kind}"
            t = g.node("TextureObjectParameter", {"ParameterName": f"{set_}{kind}", "Texture": {"refPath": f"{TEX_FOLDER}/{asset}.{asset}"}})
            g.c(t, e, f"{set_}{kind}")
    g.c(col, e, "ColA", "A")
    for name, rgb in vecs.items():
        v = g.vec(name, rgb)
        if name == "SunDirection":
            v = to_local_vec(mask(g, v, r=True, gg=True, b=True))
        elif name == "ShipGroundPos":
            v = to_local_pos(mask(g, v, r=True, gg=True, b=True))
        g.c(v, e, name)
    for name, v in scal.items():
        if name == "SwellCm": continue
        scalnodes[name] = g.scalar(name, v); g.c(scalnodes[name], e, name)
    # The swell as geometry: a second custom node on the world position offset, compiled in the vertex shader.
    # It takes the functions node as an input so the Gerstner function is emitted before it.
    wpo = g.custom(WPO_CODE, WPO_INPUTS, "CMOT_Float3", "swell geometry")
    for pin, src in [("Fn", fn), ("LP", psp), ("UV7", uv7), ("OX", ox), ("OY", oy), ("OZ", oz), ("ORX", orx), ("ORY", ory), ("ORZ", orz), ("Cam", cam), ("WP", wp),
                     ("PlanetRadiusCm", scalnodes["PlanetRadiusCm"]), ("NoisePeriodCm", scalnodes["NoisePeriodCm"]), ("Time", tm), ("SwellCm", swell),
                     ("UV2", uv2), ("SeaIce", scalnodes["SeaIce"]), ("Col", col)]:
        g.c(src, wpo, pin)
    g.out(to_world_vec(wpo), "MP_WorldPositionOffset")
    g.out(e, "MP_BaseColor")
    g.out(to_world_vec(e, "Nrm"), "MP_Normal")
    g.out(e, "MP_Roughness", "Rough")
    # A world seen through another world's sky: opaque aerial perspective stops at the sky LUT's range with its own
    # luminance factor, so from inside an atmosphere a far planet drew as a cut-out. SkyBehind (0 unless the game
    # mode sets it for a world beyond the atmosphere's planet) adds back the sky's own luminance less the aerial
    # in-scatter, over the transmittance, so the far world matches the sky round it.
    sb = g.custom("return K * (L - AP.rgb) / max(AP.a, 0.001);", ["L", "AP", "K"], "CMOT_Float3", "SkyBehind")
    g.c(g.node("SkyAtmosphereViewLuminance"), sb, "L")
    g.c(g.node("SkyAtmosphereAerialPerspective"), sb, "AP")
    g.c(g.scalar("SkyBehind", 0.0), sb, "K")
    emis = g.node("Add")
    g.c(e, emis, "A", "Emis")
    g.c(sb, emis, "B")
    g.out(emis, "MP_EmissiveColor")
    g.out(e, "MP_AmbientOcclusion", "AO")
    g.finish()


if __name__ == "__main__":
    build()
