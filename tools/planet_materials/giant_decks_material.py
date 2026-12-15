"""Builds a giant's decks inside (step 5c of the weather; unreal/Shaders/GiantDecks.ush over Giant.ush). Each material's
Custom node only calls the .ush's function (SlonkDeckMapTexel, SlonkGiantFlash, SlonkGiantDecksAt), so the look is tuned
in the .ush alone (it recompiles in -game); the builder is run again only when the nodes' inputs change.

M_GiantDeckMap: drawn into the deck map round the camera every few frames (APlanetBody::UpdateGiantDecks): at each texel
  the face's detail at the place under it (the low warp, the turbulence and the filaments, both its phases blended as
  the face blends them: SlonkGiantDetailAt; none finer than DeckMapMinKm), as (W1 + 0.5, Turb + 0.5, Fil). The map lies
  on the plane tangent to the deck under the camera (DeckN0, its east DeckE1, north DeckE2, in the cloud frame), out to
  DeckW of the planet's radius (SlonkDeckDir). Unlit, opaque.
M_GiantFlashMap: the storms' lightning on the same map (SlonkGiantFlash at each texel's place), in its R.
M_GiantDecks: the engine's volumetric cloud layer's material while a giant wears its face (Volume domain, additive, used
  with the volumetric cloud): the decks by depth at each sample: its albedo (base colour), its extinction per metre
  (subsurface colour), the lightning's light within (emissive); its shadows marched toward the sun from each sample
  (the cloud shadow map's one front depth and mean extinction would make one slab of the three decks), the samples of
  those marches (CloudSampleAttribute's ShadowSampleDistance over 0) taking only the decks' density.

Parameters shared with M_GiantFace (set alike from APlanetBody): WeatherMap, WeatherMapPrev, WeatherDrift, WeatherAdvect,
WeatherAdvectPrev, WeatherBlend, GiantRadiusKm, GiantBands, GiantSeed, CloudX, CloudY, CloudZ, DetailAdvect, DetailSeed0,
DetailSeed1, GiantTune, GiantFilaments, GiantBelt, GiantEdge, GiantDark, GiantDark2, GiantZone, GiantCloud, LightningColor,
LightningRate, LightningScale, LightningBrightness. Their own: DeckMap, FlashMap (textures), DeckN0, DeckE1, DeckE2, DeckW,
DeckMapMinKm, PlanetCenter, DeckBottomCm, DeckTopCm (over the deck's datum), DeckDensity, DeckFade, DeckAlbedo,
DeckNoiseCm, DeckLight, DeckLightGain, NearFlashPos (from the planet's centre), NearFlashLight, NearFlashKm, DeckTune,
DeckShape, DeckCamera (from the planet's centre), DeckTraceKm (how far the layer's rays are marched inside it); and as the
face has them, RingInner, RingOuter, RingOpacity, RingProfile, SunDirection and BodyUp (the rings' shadow).

M_PP_GiantFlash: the storms' lightning in the decks drawn after the cloud renderer has rebuilt them (a post-process before
  depth of field: SlonkGiantFlashPP), with the decks' whole parameter set, which the planet copies to it from the layer's
  instance each frame a flash may be lit (the layer's own flashes then dark).

Run with the editor open and no play session:  python tools/planet_materials/giant_decks_material.py [map] [flash] [decks] [flashpp]
"""
import json, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

INCLUDES = ["/Slonk/Giant.ush", "/Slonk/GiantDecks.ush"]
VOLUME = "/Engine/EngineSky/VolumetricClouds/VT_PerlinWorley_Balanced.VT_PerlinWorley_Balanced"

MAP_CODE = r"""
return SlonkDeckMapTexel(UV, Vol, VolSampler, Drift, DriftSampler, Rkm, TuneF, W, MinKm, DAdv, DSeed0, DSeed1, DAdvS, DSeedS0, DSeedS1, TuneV, N0, E1, E2);
"""

FLASH_CODE = r"""
return SlonkFlashMapTexel(UV, T, Map, MapSampler, MapPrev, MapPrevSampler, Drift, DriftSampler, Adv, AdvPrev, Blend, WS, LRate, LScale, W, Size, N0, E1, E2);
"""

DECKS_CODE = r"""
return SlonkGiantDecksAt(P, Sh, Deck, DeckSampler, Flash, FlashSampler, RingP, RingPSampler, Map, MapSampler, MapPrev, MapPrevSampler, Drift, DriftSampler, Vol, VolSampler, Adv, AdvPrev, Blend, Rkm, Bands, Seed, TuneF, W, Zb, Zt, DeckDensity, DeckAlbedo, Fade, NoiseCm, LBright0, DeckLight, LGain, NearKm, TraceKm, RingIn, RingOut, RingOp, CX, CY, CZ, DAdv, DSeed0, DSeed1, Belt, Edge, Dark, Dark2, Zone, Cloud, TuneV, LColor, N0, E1, E2, NearPos, NearLight, DTune, DShape, CamP, SunW, BodyUp, Ext, Emis);
"""

# The storms' lightning drawn after the cloud renderer has rebuilt the decks (M_PP_GiantFlash: GiantDecks.ush's
# SlonkGiantFlashPP), a post-process before depth of field (priority -1, as M_PP_CloudFlash): the flashes smooth at every
# pixel, where the layer's own showed its tracing pattern in blocks.
# (Each step read at a place of its own for each pixel and frame, interleaved gradient noise, which the temporal upscaling
# after the pass averages.)
PP_CODE = r"""
float Jit = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy + 5.588238 * (float)View.StateFrameIndexMod8, float2(0.06711056, 0.00583715))));
return SlonkGiantFlashPP(SC, SD, -CamVec, View.ViewForward, Jit, SLONK_GIANT_DECKS_ARGS);
"""

COMMON_SCALARS = (("WeatherAdvect", 0.0, "Adv"), ("WeatherAdvectPrev", 0.0, "AdvPrev"), ("WeatherBlend", 1.0, "Blend"),
                  ("GiantRadiusKm", 60000.0, "Rkm"), ("GiantBands", 30.0, "Bands"), ("GiantSeed", 1.3, "Seed"),
                  ("GiantFilaments", 1.0, "TuneF"))
COMMON_VECTORS = (("CloudX", (1.0, 0.0, 0.0), "CX"), ("CloudY", (0.0, 1.0, 0.0), "CY"), ("CloudZ", (0.0, 0.0, 1.0), "CZ"),
                  ("DetailAdvect", (0.0, 0.0, 0.0), "DAdv"), ("DetailSeed0", (0.0, 0.0, 0.0), "DSeed0"), ("DetailSeed1", (0.0, 0.0, 0.0), "DSeed1"),
                  ("GiantBelt", (0.88, 0.76, 0.52), "Belt"), ("GiantEdge", (0.96, 0.90, 0.74), "Edge"), ("GiantDark", (0.58, 0.32, 0.18), "Dark"),
                  ("GiantDark2", (0.84, 0.50, 0.26), "Dark2"), ("GiantZone", (0.96, 0.94, 0.88), "Zone"), ("GiantCloud", (0.98, 0.95, 0.88), "Cloud"),
                  ("GiantTune", (4.0, 2.5, 1.0), "TuneV"), ("LightningColor", (0.75, 0.82, 1.0), "LColor"),
                  ("DeckN0", (0.0, 0.0, 1.0), "N0"), ("DeckE1", (1.0, 0.0, 0.0), "E1"), ("DeckE2", (0.0, 1.0, 0.0), "E2"))

MAP_SCALARS = (("GiantRadiusKm", 60000.0, "Rkm"), ("GiantFilaments", 1.0, "TuneF"), ("DeckW", 0.05, "W"), ("DeckMapMinKm", 3.0, "MinKm"))
MAP_VECTORS = (("DetailAdvect", (0.0, 0.0, 0.0), "DAdv"), ("DetailSeed0", (0.0, 0.0, 0.0), "DSeed0"), ("DetailSeed1", (0.0, 0.0, 0.0), "DSeed1"),
               ("WarpAdvect", (0.0, 0.0, 0.0), "DAdvS"), ("WarpSeed0", (0.0, 0.0, 0.0), "DSeedS0"), ("WarpSeed1", (0.0, 0.0, 0.0), "DSeedS1"),
               ("GiantTune", (4.0, 2.5, 1.0), "TuneV"), ("DeckN0", (0.0, 0.0, 1.0), "N0"), ("DeckE1", (1.0, 0.0, 0.0), "E1"), ("DeckE2", (0.0, 1.0, 0.0), "E2"))
FLASH_SCALARS = (("WeatherAdvect", 0.0, "Adv"), ("WeatherAdvectPrev", 0.0, "AdvPrev"), ("WeatherBlend", 1.0, "Blend"), ("WeatherStrength", 0.0, "WS"),
                 ("LightningRate", 0.0, "LRate"), ("LightningScale", 53.0, "LScale"), ("DeckW", 0.05, "W"),
                 ("FlashSize", 0.001, "Size"))
FLASH_VECTORS = (("DeckN0", (0.0, 0.0, 1.0), "N0"), ("DeckE1", (1.0, 0.0, 0.0), "E1"), ("DeckE2", (0.0, 1.0, 0.0), "E2"))
DECKS_SCALARS = COMMON_SCALARS + (("DeckW", 0.05, "W"), ("DeckBottomCm", 1.0e6, "Zb"), ("DeckTopCm", 9.0e6, "Zt"),
                                  ("DeckDensity", 1.0, "DeckDensity"), ("DeckAlbedo", 0.9, "DeckAlbedo"), ("DeckFade", 0.0, "Fade"),
                                  ("DeckNoiseCm", 3.0e6, "NoiseCm"), ("LightningBrightness", 0.0, "LBright0"), ("DeckLight", 1.0, "DeckLight"),
                                  ("DeckLightGain", 0.002, "LGain"), ("NearFlashKm", 4.0, "NearKm"),
                                  ("DeckTraceKm", 400.0, "TraceKm"), ("RingInner", 0.0, "RingIn"), ("RingOuter", 0.0, "RingOut"),
                                  ("RingOpacity", 0.0, "RingOp"))
DECKS_VECTORS = COMMON_VECTORS + (("NearFlashPos", (0.0, 0.0, 0.0), "NearPos"), ("NearFlashLight", (0.0, 0.0, 0.0), "NearLight"),
                                  ("DeckTune", (0.55, 1.0, 1.0), "DTune"), ("DeckShape", (1.0, 1.0, 1.0), "DShape"),
                                  ("DeckCamera", (0.0, 0.0, 0.0), "CamP"), ("SunDirection", (0.0, 0.0, 1.0), "SunW"),
                                  ("BodyUp", (0.0, 0.0, 1.0), "BodyUp"))

INPUTS_MAP_CODE = ["UV", "Vol", "Drift"] + [x[2] for x in MAP_SCALARS] + [x[2] for x in MAP_VECTORS]
INPUTS_FLASH_CODE = ["UV", "T", "Map", "MapPrev", "Drift"] + [x[2] for x in FLASH_SCALARS] + [x[2] for x in FLASH_VECTORS]
INPUTS_DECKS_CODE = ["P", "Sh", "Deck", "Flash", "RingP", "Map", "MapPrev", "Drift", "Vol"] + [x[2] for x in DECKS_SCALARS] + [x[2] for x in DECKS_VECTORS]
INPUTS_PP_CODE = ["SC", "SD", "CamVec", "Deck", "Flash", "RingP", "Map", "MapPrev", "Drift", "Vol"] + [x[2] for x in DECKS_SCALARS] + [x[2] for x in DECKS_VECTORS]
TEXTURES = (("WeatherMap", "Map"), ("WeatherMapPrev", "MapPrev"), ("WeatherDrift", "Drift"), ("RingProfile", "RingP"))
# (Every vector the materials take: what the offline compile checks of the nodes' code type their inputs by.)
VECTORS = COMMON_VECTORS + MAP_VECTORS + FLASH_VECTORS


def map_texture():
    """The WeatherMap parameter's default texture and sampler type on M_GiantFace, so the runtime maps bind alike."""
    m = M("M_GiantFace")
    for e in T(MT, "get_expressions", {"material_or_function": m}).get("returnValue", []):
        if "TextureObjectParameter" not in e.get("refPath", ""):
            continue
        p = getp(e, ["ParameterName", "Texture", "SamplerType"])
        if p.get("ParameterName") == "WeatherMap" and p.get("Texture"):
            return p["Texture"], p.get("SamplerType")
    raise SystemExit("M_GiantFace has no WeatherMap parameter to copy the texture and sampler type of")


def wire(g, e, scalars, vectors, textures, tex, sampler):
    for name, pin in textures:
        g.c(g.node("TextureObjectParameter", {"ParameterName": name, "Texture": tex, "SamplerType": sampler}), e, pin)
    for name, v, pin in scalars:
        g.c(g.scalar(name, v), e, pin)
    for name, rgb, pin in vectors:
        # (Vectors as float3s: a vector parameter's float4 output is not reliably reachable over the MCP.)
        g.c(mask(g, g.vec(name, rgb), r=True, gg=True, b=True), e, pin)


def rt_param(g, name):
    """A render target's texture object parameter (its default a black texture; the planet sets the map)."""
    return g.node("TextureObjectParameter", {"ParameterName": name, "SamplerType": "SAMPLERTYPE_LinearColor"})


def build_map(tex, sampler):
    wipe("M_GiantDeckMap")
    g = G("M_GiantDeckMap", {"MaterialDomain": "MD_Surface", "ShadingModel": "MSM_Unlit", "BlendMode": "BLEND_Opaque"})
    e = g.custom(MAP_CODE, INPUTS_MAP_CODE, "CMOT_Float3", "giant deck map", includes=INCLUDES)
    g.c(mask(g, g.texcoord(0), r=True, gg=True), e, "UV")
    g.c(g.node("TextureObject", {"Texture": {"refPath": VOLUME}}), e, "Vol")
    wire(g, e, MAP_SCALARS, MAP_VECTORS, (("WeatherDrift", "Drift"),), tex, sampler)
    g.out(e, "MP_EmissiveColor")
    g.finish()


def build_flash(tex, sampler):
    wipe("M_GiantFlashMap")
    g = G("M_GiantFlashMap", {"MaterialDomain": "MD_Surface", "ShadingModel": "MSM_Unlit", "BlendMode": "BLEND_Opaque"})
    e = g.custom(FLASH_CODE, INPUTS_FLASH_CODE, "CMOT_Float3", "giant flash map", includes=INCLUDES)
    g.c(mask(g, g.texcoord(0), r=True, gg=True), e, "UV")
    g.c(g.node("Time"), e, "T")
    wire(g, e, FLASH_SCALARS, FLASH_VECTORS, (("WeatherMap", "Map"), ("WeatherMapPrev", "MapPrev"), ("WeatherDrift", "Drift")), tex, sampler)
    g.out(e, "MP_EmissiveColor")
    g.finish()


def build_decks(tex, sampler):
    wipe("M_GiantDecks")
    g = G("M_GiantDecks", {"MaterialDomain": "MD_Volume", "BlendMode": "BLEND_Additive", "ShadingModel": "MSM_DefaultLit", "bUsedWithVolumetricCloud": True})
    e = g.custom(DECKS_CODE, INPUTS_DECKS_CODE, "CMOT_Float3", "giant decks", extra_outputs=(("Ext", "CMOT_Float3"), ("Emis", "CMOT_Float3")), includes=INCLUDES)
    g.c(g.sub(g.node("WorldPosition"), mask(g, g.vec("PlanetCenter", (0.0, 0.0, 0.0)), r=True, gg=True, b=True)), e, "P")
    g.c(g.node("CloudSampleAttribute"), e, "Sh", "ShadowSampleDistance")
    g.c(rt_param(g, "DeckMap"), e, "Deck")
    g.c(rt_param(g, "FlashMap"), e, "Flash")
    g.c(g.node("TextureObject", {"Texture": {"refPath": VOLUME}}), e, "Vol")
    wire(g, e, DECKS_SCALARS, DECKS_VECTORS, TEXTURES, tex, sampler)
    g.out(e, "MP_BaseColor")
    g.out(e, "MP_SubsurfaceColor", "Ext")
    g.out(e, "MP_EmissiveColor", "Emis")
    # Phase: forward scattering with a little back; the multiple scattering's octaves (thick decks are bright inside);
    # shadows marched toward the sun from each sample (the cloud shadow map's front depth and mean extinction make one
    # slab of three decks, shadowing all under the first top: the decks went black from a few hundred km down).
    g.node("VolumetricAdvancedMaterialOutput", {"ConstPhaseG": 0.6, "ConstPhaseG2": -0.25, "ConstPhaseBlend": 0.35,
                                                "MultiScatteringApproximationOctaveCount": 2, "ConstMultiScatteringContribution": 0.8,
                                                "ConstMultiScatteringOcclusion": 0.35, "ConstMultiScatteringEccentricity": 0.6,
                                                "bRayMarchVolumeShadow": True, "bGroundContribution": False})
    g.finish()


def build_flash_pp(tex, sampler):
    """M_PP_GiantFlash: the storms' lightning in a giant's decks, drawn after the cloud renderer has rebuilt them."""
    wipe("M_PP_GiantFlash")
    g = G("M_PP_GiantFlash", {"MaterialDomain": "MD_PostProcess", "BlendableLocation": "BL_SceneColorBeforeDOF", "BlendablePriority": -1})
    e = g.custom(PP_CODE, INPUTS_PP_CODE, "CMOT_Float3", "giant deck flashes", includes=INCLUDES)
    sc = g.node("SceneTexture", {"SceneTextureId": "PPI_PostProcessInput0"})
    sd = g.node("SceneTexture", {"SceneTextureId": "PPI_SceneDepth"})
    g.c(mask(g, sc, r=True, gg=True, b=True), e, "SC")
    g.c(mask(g, sd, r=True), e, "SD")
    g.c(g.node("CameraVectorWS"), e, "CamVec")
    # (The decks' whole parameters, as the layer has them (the planet copies the layer's to it): where a flash lights a
    # step it reads their own density.)
    g.c(rt_param(g, "DeckMap"), e, "Deck")
    g.c(rt_param(g, "FlashMap"), e, "Flash")
    g.c(g.node("TextureObject", {"Texture": {"refPath": VOLUME}}), e, "Vol")
    wire(g, e, DECKS_SCALARS, DECKS_VECTORS, TEXTURES, tex, sampler)
    g.out(e, "MP_EmissiveColor")
    g.finish()


def build(only=None):
    tex, sampler = map_texture()
    print("  map texture", tex, sampler)
    for name, fn in (("map", build_map), ("flash", build_flash), ("decks", build_decks), ("flashpp", build_flash_pp)):
        if only is None or name in only:
            fn(tex, sampler)


if __name__ == "__main__":
    # (python giant_decks_material.py [map] [flash] [decks] [flashpp]: those only; all four with none named.)
    build(sys.argv[1:] or None)
