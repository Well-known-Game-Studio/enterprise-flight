"""Builds M_GiantFace: a gas or ice giant's face, its zones and belts, their jets' turbulence and its storms, worn by the
deck (APlanetBody's far and detail spheres) in place of M_PlanetSurface while slonk.Giant.Face is on. Lit (the sun's
light and the sky atmosphere's as on any surface), rough, from unreal/Shaders/Giant.ush.

The weather map is read as the cloud shell reads it (cloud_storms.py's UV_CODE: carried round its latitude by the drift
for WeatherAdvect radians of the wind's travel, the map before by WeatherAdvectPrev, crossfaded by WeatherBlend), in the
shell's frame (CloudX, CloudY, CloudZ: its axes in the world's, set each tick); its detail drifts in the shell's two
phases (DetailAdvect, DetailSeed0, DetailSeed1), drawn from the engine's Perlin-Worley cloud volume. The rings' shadow
(RingInner, RingOuter in the planet's radii, RingOpacity, RingProfile's R, over the plane square to BodyUp). The storms'
lightning on the night side, emissive, on the shell's lattice of cells but each cell flashing whole where its own point
lies in a storm (LightningColor, LightningRate, LightningBrightness, LightningScale; the shell is hidden while the face
is worn). The decks by depth (GiantRelief km from the deck's datum to the highest tops): the normal tilted by the
height's slope (world-space normal out), the storms' towers casting shadows where the sun is low. SkyBehind as every
surface has it (seen through another world's sky).

Parameters: WeatherMap, WeatherMapPrev, WeatherDrift, RingProfile (textures); WeatherAdvect, WeatherAdvectPrev,
WeatherBlend, GiantRadiusKm, GiantBands, GiantSeed, RingInner, RingOuter, RingOpacity; CloudX, CloudY, CloudZ, BodyUp,
SunDirection, DetailAdvect, DetailSeed0, DetailSeed1, GiantTune (stretch, warp, contrast), GiantFilaments, GiantAlbedo, GiantBelt,
GiantEdge, GiantDark, GiantDark2, GiantZone, GiantCloud, GiantRelief, GiantDebug, GiantDebugBright, SkyBehind.

Run with the editor open and no play session:  python tools/planet_materials/giant_face_material.py
"""
import json, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

NAME = "M_GiantFace"
INCLUDES = ["/Slonk/Giant.ush"]
VOLUME = "/Engine/EngineSky/VolumetricClouds/VT_PerlinWorley_Balanced.VT_PerlinWorley_Balanced"

CODE = r"""
float4 Tune = float4(TuneV, TuneF);
float3 dw = normalize(P);
// The shell's frame, where the map lies.
float3 d = normalize(float3(dot(dw, CX), dot(dw, CY), dot(dw, CZ)));
#if PIXELSHADER
float3 gdx = ddx(d), gdy = ddy(d);
#else
float3 gdx = float3(0, 0, 0), gdy = float3(0, 0, 0);
#endif
// The map here as the shell has it: carried round its latitude by the drift, the one before by its own travel, faded
// from that one to this.
float2 uv0 = float2(atan2(d.y, d.x) / 6.28318530718 + 0.5, acos(clamp(d.z, -1.0, 1.0)) / 3.14159265359);
float4 dr = Drift.SampleLevel(DriftSampler, float2(0.5, uv0.y), 0);
float drift = ((dr.r * 65280.0 + dr.g * 255.0) / 65535.0 - 0.5) * 8.0;
// (The uv's slope over the screen, the seam's wrap taken out, so a far disc reads the map's mips.)
#if PIXELSHADER
float2 guvx = ddx(uv0), guvy = ddy(uv0);
guvx.x -= round(guvx.x); guvy.x -= round(guvy.x);
#else
float2 guvx = float2(0, 0), guvy = float2(0, 0);
#endif
// The detail in the shell's two phases, each carried round its latitude its own way (the second weighed DAdv.z).
float wt = saturate(DAdv.z);
FSlonkGiantDetail D0 = (FSlonkGiantDetail)0, D1 = (FSlonkGiantDetail)0;
[branch] if (wt < 0.98) { D0 = SlonkGiantPhase(Vol, VolSampler, d, gdx, gdy, -drift * DAdv.x, DSeed0, Rkm, Tune); }
[branch] if (wt > 0.02) { D1 = SlonkGiantPhase(Vol, VolSampler, d, gdx, gdy, -drift * DAdv.y, DSeed1, Rkm, Tune); }
FSlonkGiantDetail Dt;
Dt.W1 = lerp(D0.W1, D1.W1, wt);
Dt.Turb = lerp(D0.Turb, D1.Turb, wt) / max(sqrt(wt * wt + (1.0 - wt) * (1.0 - wt)), 0.5);
Dt.Fil = lerp(D0.Fil, D1.Fil, wt);
Dt.TurbC = lerp(D0.TurbC, D1.TurbC, wt) / max(sqrt(wt * wt + (1.0 - wt) * (1.0 - wt)), 0.5);
// The map's ovals and storms read at a place jittered by the detail (two texels of the map at most), so they show no
// texels: for their colours by all of it; for the decks' heights by its coarse part, and smoothly (a cubic B-spline
// where a texel is larger than a pixel), since the normal is taken from their slope.
float2 jitC = float2(Dt.W1, Dt.Turb) * (4.0 / 2048.0);
float2 jitH = float2(Dt.W1, Dt.TurbC) * (4.0 / 2048.0);
float4 mc = SlonkGiantMapAt(d, jitC, guvx, guvy, Map, MapSampler, MapPrev, MapPrevSampler, Drift, DriftSampler, Adv, AdvPrev, Blend);
float4 mh = SlonkGiantMapSmooth(d, jitH, guvx, guvy, Map, MapSampler, MapPrev, MapPrevSampler, Drift, DriftSampler, Adv, AdvPrev, Blend);
float H = 0.0;
float3 col = SlonkGiantColor(d, mc, mh, Dt, Bands, Seed, Belt, Edge, Dark, Dark2, Zone, Cloud, Tune, Albedo, H);
// The decks by depth: their relief (Relief km from the deck's datum to the highest tops, Hr in the planet's radii) lit
// by the sun as it slopes, the normal tilted by the slope of their height over the screen (its derivatives over the
// surface's, in the world's axes; only a pixel shader has them), the height taken without detail finer than a few
// pixels (D.TurbC) so the slope does not sparkle; and the storms' towers shadowing them where the sun is low.
float3 sunC = normalize(float3(dot(Sun, CX), dot(Sun, CY), dot(Sun, CZ)));
float3 N = dw;
[branch] if (Relief > 0.0)
{
#if PIXELSHADER
    float hcm = H * Relief * 1.0e5;
    float3 dpdx = ddx(P), dpdy = ddy(P);
    float hx = ddx(hcm), hy = ddy(hcm);
    float3 r1 = cross(dpdy, dw), r2 = cross(dw, dpdx);
    float det = dot(dpdx, r1);
    if (abs(det) > 1.0e-6) { N = normalize(dw - (hx * r1 + hy * r2) / det); }
#endif
    col *= SlonkGiantShadow(d, H, Relief / Rkm, sunC, jitH, guvx, guvy, Map, MapSampler, MapPrev, MapPrevSampler, Drift, DriftSampler, Adv, AdvPrev, Blend);
}
Nrm = N;
// The rings' shadow (in the world's axes, the planet's radii).
col *= SlonkGiantRingShadow(dw, normalize(Sun), normalize(Up), RInner, ROuter, ROpacity, Profile, ProfileSampler);
// Lightning in its storms, on the night side only (lost by day against the sunlit cloud): the shell's own, drawn here
// while the face is worn (the shell's then dark).
Emis = float3(0.0, 0.0, 0.0);
float dark = smoothstep(0.1, -0.1, dot(dw, normalize(Sun)));
[branch] if (dark > 0.0 && LBright > 0.0)
{
    // (The flash lights the cloud it is in: textured by its turbulence, tinted by its colour.)
    float3 lit = lerp(float3(1.0, 1.0, 1.0), col / max(Albedo * 0.7, 1.0e-3), 0.6);
    Emis = LColor * lit * (0.5 * LBright * dark * saturate(0.4 + 1.2 * (0.5 + Dt.Turb)) * SlonkGiantFlash(d, T, LRate, LScale, Map, MapSampler, Drift, DriftSampler, Adv));
}
// A debug view (slonk.Giant.Debug): 1 the decks' height (black the datum, white the highest tops), 2 the shadow's
// factor (red) over the height, 3 the normal's tilt off the sphere's (exaggerated, as RGB).
[branch] if (Dbg > 0.5)
{
    float3 v = Dbg < 1.5 ? H.xxx : (Dbg < 2.5 ? float3(SlonkGiantShadow(d, H, Relief / Rkm, sunC, jitH, guvx, guvy, Map, MapSampler, MapPrev, MapPrevSampler, Drift, DriftSampler, Adv, AdvPrev, Blend), H, H)
        : saturate(0.5 + (N - dw) * 20.0));
    Emis = v * DbgBright;
    col = float3(0.0, 0.0, 0.0);
}
return col;
"""

SCALARS = (("WeatherAdvect", 0.0, "Adv"), ("WeatherAdvectPrev", 0.0, "AdvPrev"), ("WeatherBlend", 1.0, "Blend"),
           ("GiantRadiusKm", 60000.0, "Rkm"), ("GiantBands", 30.0, "Bands"), ("GiantSeed", 1.3, "Seed"),
           ("RingInner", 0.0, "RInner"), ("RingOuter", 0.0, "ROuter"), ("RingOpacity", 0.0, "ROpacity"), ("GiantFilaments", 1.0, "TuneF"),
           ("GiantAlbedo", 0.3, "Albedo"), ("LightningRate", 0.0, "LRate"), ("LightningBrightness", 0.0, "LBright"),
           ("LightningScale", 53.0, "LScale"), ("GiantRelief", 40.0, "Relief"), ("GiantDebug", 0.0, "Dbg"), ("GiantDebugBright", 10.0, "DbgBright"))
VECTORS = (("CloudX", (1.0, 0.0, 0.0), "CX"), ("CloudY", (0.0, 1.0, 0.0), "CY"), ("CloudZ", (0.0, 0.0, 1.0), "CZ"),
           ("BodyUp", (0.0, 0.0, 1.0), "Up"), ("SunDirection", (1.0, 0.0, 0.0), "Sun"),
           ("DetailAdvect", (0.0, 0.0, 0.0), "DAdv"), ("DetailSeed0", (0.0, 0.0, 0.0), "DSeed0"), ("DetailSeed1", (0.0, 0.0, 0.0), "DSeed1"),
           ("GiantBelt", (0.88, 0.76, 0.52), "Belt"), ("GiantEdge", (0.96, 0.90, 0.74), "Edge"), ("GiantDark", (0.58, 0.32, 0.18), "Dark"),
           ("GiantDark2", (0.84, 0.50, 0.26), "Dark2"), ("GiantZone", (0.96, 0.94, 0.88), "Zone"), ("GiantCloud", (0.98, 0.95, 0.88), "Cloud"),
           ("GiantTune", (4.0, 2.5, 1.0), "TuneV"), ("LightningColor", (0.75, 0.82, 1.0), "LColor"))
TEXTURES = (("WeatherMap", "Map"), ("WeatherMapPrev", "MapPrev"), ("WeatherDrift", "Drift"), ("RingProfile", "Profile"))
INPUTS = ["P", "Vol", "T"] + [t[1] for t in TEXTURES] + [s[2] for s in SCALARS] + [v[2] for v in VECTORS]


def map_texture():
    """The WeatherMap parameter's default texture and sampler type on M_PlanetClouds, so the runtime maps bind alike."""
    m = M("M_PlanetClouds")
    for e in T(MT, "get_expressions", {"material_or_function": m}).get("returnValue", []):
        p = getp(e, ["ParameterName", "Texture", "SamplerType"])
        if p.get("ParameterName") == "WeatherMap" and p.get("Texture"):
            return p["Texture"], p.get("SamplerType")
    raise SystemExit("M_PlanetClouds has no WeatherMap parameter to copy the texture and sampler type of")


def build():
    tex, sampler = map_texture()
    print("  map texture", tex, sampler)
    wipe(NAME)
    g = G(NAME, {"ShadingModel": "MSM_DefaultLit", "BlendMode": "BLEND_Opaque", "TwoSided": False, "bTangentSpaceNormal": False})
    e = g.custom(CODE, INPUTS, "CMOT_Float3", "giant face", extra_outputs=(("Emis", "CMOT_Float3"), ("Nrm", "CMOT_Float3")), includes=INCLUDES)
    g.c(g.sub(g.node("WorldPosition"), g.node("ObjectPositionWS")), e, "P")
    g.c(g.node("TextureObject", {"Texture": {"refPath": VOLUME}}), e, "Vol")
    g.c(g.node("Time"), e, "T")
    for name, pin in TEXTURES:
        g.c(g.node("TextureObjectParameter", {"ParameterName": name, "Texture": tex, "SamplerType": sampler}), e, pin)
    for name, v, pin in SCALARS:
        g.c(g.scalar(name, v), e, pin)
    for name, rgb, pin in VECTORS:
        # (Vectors as float3s: a vector parameter's float4 output is not reliably reachable over the MCP.)
        g.c(mask(g, g.vec(name, rgb), r=True, gg=True, b=True), e, pin)
    g.out(e, "MP_BaseColor")
    # A world seen through another world's sky (from a moon with air near the giant) adds back the sky's own luminance
    # less the aerial in-scatter, over the transmittance, as every surface does (terrain_material.py's SkyBehind):
    # without it the giant drew as a dark cut-out in that sky.
    sb = g.custom("return K * (L - AP.rgb) / max(AP.a, 0.001);", ["L", "AP", "K"], "CMOT_Float3", "SkyBehind")
    g.c(g.node("SkyAtmosphereViewLuminance"), sb, "L")
    g.c(g.node("SkyAtmosphereAerialPerspective"), sb, "AP")
    g.c(g.scalar("SkyBehind", 0.0), sb, "K")
    emis = g.node("Add")
    g.c(e, emis, "A", "Emis")
    g.c(sb, emis, "B")
    g.out(emis, "MP_EmissiveColor")
    g.out(e, "MP_Normal", "Nrm")
    g.out(g.const(0.92), "MP_Roughness")
    g.out(g.const(0.15), "MP_Specular")
    g.finish()


if __name__ == "__main__":
    build()
