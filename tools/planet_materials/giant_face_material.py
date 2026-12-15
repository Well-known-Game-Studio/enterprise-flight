"""Builds M_GiantFace: a gas or ice giant's face, its zones and belts, their jets' turbulence and its storms, worn by the
deck (APlanetBody's far and detail spheres) in place of M_PlanetSurface while slonk.Giant.Face is on, before its weather
map is made as after. Lit (the sun's light and the sky atmosphere's as on any surface), rough. Its Custom node only
calls unreal/Shaders/Giant.ush's SlonkGiantFaceAt, so the face is tuned in the .ush alone (it recompiles in -game); the
builder is run again only when the node's inputs change.

The weather map is read as the cloud shell reads it (carried round its latitude by the drift for WeatherAdvect radians
of the wind's travel, the map before by WeatherAdvectPrev, crossfaded by WeatherBlend), in the shell's frame (CloudX,
CloudY, CloudZ: its axes in the world's, set each tick), its storms and ovals faded in with it (WeatherStrength); with no
map, a texel of none. Its detail drifts in the shell's two phases (DetailAdvect, DetailSeed0, DetailSeed1), its low warp
in two of its own ten times as long-lived (WarpAdvect, WarpSeed0, WarpSeed1), drawn from the engine's Perlin-Worley cloud
volume. The rings' shadow (RingInner, RingOuter in the planet's radii, RingOpacity, RingProfile's R, over the plane
square to BodyUp). The storms' lightning on the night side, emissive, on the shell's lattice of cells but each cell
flashing whole where its own point lies in a storm, as big and as long as the decks' (LightningColor, LightningRate,
LightningBrightness, LightningScale, LightningSize in the planet's radii; the shell is hidden while the face is worn). The decks by depth (GiantRelief km from the deck's datum to the highest
tops): the normal tilted by the height's slope (world-space normal out), the storms' towers casting shadows where the
sun is low, over the sun's sheen too (the specular's share out). SkyBehind as every surface has it (seen through another
world's sky).

Parameters: WeatherMap, WeatherMapPrev, WeatherDrift, RingProfile (textures); WeatherAdvect, WeatherAdvectPrev,
WeatherBlend, WeatherStrength, GiantRadiusKm, GiantBands, GiantSeed, RingInner, RingOuter, RingOpacity; CloudX, CloudY,
CloudZ, BodyUp, SunDirection, DetailAdvect, DetailSeed0, DetailSeed1, WarpAdvect, WarpSeed0, WarpSeed1, GiantTune
(stretch, warp, contrast), GiantFilaments, GiantAlbedo, GiantBelt, GiantEdge, GiantDark, GiantDark2, GiantZone,
GiantCloud, GiantRelief, GiantDebug, GiantDebugBright, SkyBehind.

Run with the editor open and no play session:  python tools/planet_materials/giant_face_material.py
"""
import json, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

NAME = "M_GiantFace"
INCLUDES = ["/Slonk/Giant.ush"]
VOLUME = "/Engine/EngineSky/VolumetricClouds/VT_PerlinWorley_Balanced.VT_PerlinWorley_Balanced"

CODE = r"""
return SlonkGiantFaceAt(P, Vol, VolSampler, T, Map, MapSampler, MapPrev, MapPrevSampler, Drift, DriftSampler, Profile, ProfileSampler, Adv, AdvPrev, Blend, Rkm, Bands, Seed, RInner, ROuter, ROpacity, TuneF, Albedo, LRate, LBright, LScale, LSize, Relief, Dbg, DbgBright, WS, CX, CY, CZ, Up, Sun, DAdv, DSeed0, DSeed1, DAdvS, DSeedS0, DSeedS1, Belt, Edge, Dark, Dark2, Zone, Cloud, TuneV, LColor, Emis, Nrm, Spec);
"""

SCALARS = (("WeatherAdvect", 0.0, "Adv"), ("WeatherAdvectPrev", 0.0, "AdvPrev"), ("WeatherBlend", 1.0, "Blend"),
           ("GiantRadiusKm", 60000.0, "Rkm"), ("GiantBands", 30.0, "Bands"), ("GiantSeed", 1.3, "Seed"),
           ("RingInner", 0.0, "RInner"), ("RingOuter", 0.0, "ROuter"), ("RingOpacity", 0.0, "ROpacity"), ("GiantFilaments", 1.0, "TuneF"),
           ("GiantAlbedo", 0.3, "Albedo"), ("LightningRate", 0.0, "LRate"), ("LightningBrightness", 0.0, "LBright"),
           ("LightningScale", 53.0, "LScale"), ("LightningSize", 0.002, "LSize"), ("GiantRelief", 40.0, "Relief"), ("GiantDebug", 0.0, "Dbg"), ("GiantDebugBright", 10.0, "DbgBright"),
           ("WeatherStrength", 0.0, "WS"))
VECTORS = (("CloudX", (1.0, 0.0, 0.0), "CX"), ("CloudY", (0.0, 1.0, 0.0), "CY"), ("CloudZ", (0.0, 0.0, 1.0), "CZ"),
           ("BodyUp", (0.0, 0.0, 1.0), "Up"), ("SunDirection", (1.0, 0.0, 0.0), "Sun"),
           ("DetailAdvect", (0.0, 0.0, 0.0), "DAdv"), ("DetailSeed0", (0.0, 0.0, 0.0), "DSeed0"), ("DetailSeed1", (0.0, 0.0, 0.0), "DSeed1"),
           ("WarpAdvect", (0.0, 0.0, 0.0), "DAdvS"), ("WarpSeed0", (0.0, 0.0, 0.0), "DSeedS0"), ("WarpSeed1", (0.0, 0.0, 0.0), "DSeedS1"),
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
    e = g.custom(CODE, INPUTS, "CMOT_Float3", "giant face", extra_outputs=(("Emis", "CMOT_Float3"), ("Nrm", "CMOT_Float3"), ("Spec", "CMOT_Float1")), includes=INCLUDES)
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
    g.out(e, "MP_Specular", "Spec")
    g.finish()


if __name__ == "__main__":
    build()
