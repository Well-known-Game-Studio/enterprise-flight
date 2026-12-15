"""Builds an Earth-like world's clouds in depth (unreal/Shaders/WorldClouds.ush and CloudOrg.ush over Giant.ush and
GiantDecks.ush). Each
material's Custom node only calls the .ush's function (SlonkWorldCloudMapTexel, SlonkWorldCloudsAt), so the look is tuned
in the .ush alone (it recompiles in -game); the builder is run again only when the nodes' inputs change.

M_WorldCloudMap: drawn into the cloud map round the camera every few frames (APlanetBody::UpdateWorldClouds): at each
  texel the cloud shell's clouds at the place under it, as its storm node draws them (the field its opacity comes of, the
  cirrus and the map's type: SlonkWorldFieldAt), its detail no finer than the texel. The map lies on the plane tangent to
  the ground under the camera (DeckN0, its east DeckE1, north DeckE2, in the cloud frame), out to DeckW of the planet's
  radius (SlonkDeckDir). Unlit, opaque.
M_WorldFlashMap: the shell's lightning on the same map (SlonkWorldFlashMapTexel: its cells, rates and draws), in its R.
M_WorldOrgMap: the clouds' organisation on the same map (CloudOrg.ush's SlonkWorldOrgMapTexel: closed cells, open cells,
  streets by regime; the pattern's rank, its weight, the closed cells' share), drawn just after the cloud map from it.
M_WorldClouds: the engine's volumetric cloud layer's material over a world with weather of its own and no face (Volume
  domain, additive, used with the volumetric cloud): the clouds at each sample as the cloud map lays them out, in depth
  by their type, the storms' towers, anvils and veils, the cirrus: its albedo (base colour), its extinction per metre
  (subsurface colour), the light within (emissive: a flash close by, the storms' lightning and glow); its shadows marched toward the sun from each sample, the samples of those marches (CloudSampleAttribute's
  ShadowSampleDistance over 0) taking only the density.

Parameters shared with the cloud shell (M_PlanetClouds; APlanetBody copies them from it): WeatherMap, WeatherMapPrev,
WeatherFlow, WeatherFlowPrev, WeatherDrift, WeatherGround, WeatherGroundPrev, WeatherAdvect, WeatherAdvectPrev,
WeatherBlend, WeatherGroundOn, WeatherStrength, Coverage, CloudDeck, DetailScale, DetailAdvect, DetailSeed0, DetailSeed1,
CloudColor, StormTint, StormGlow, StormCover, LightningColor, LightningBrightness, LightningRate, LightningScale. Their own:
CloudMap, CloudFlashMap, CloudOrgMap (textures), CloudsOrg, CloudsOrgShape (the organisation as the layer reads it),
CoverA, CoverBias, CoverShareH, CoverShareS, CoverDetail (the cover's cascade, on M_WorldCloudMap: CloudCover.ush),
CloudsLightGain, DeckN0, DeckE1, DeckE2, DeckW, PlanetCenter, PlanetRadiusKm, CloudX, CloudY,
CloudZ, LayerBottomCm, LayerTopCm (over the ground), CloudsTopCm (the style's own clouds' top over the layer's bottom),
CloudsDensity, CloudsAlbedo, CloudsFade, CloudsNoiseCm, CloudsTune, CloudsShape, CloudsDeck (a deck world's deck in
layers: how far, its top's fall toward the poles, its polar collar), DeckCamera, NearFlashPos (from the
planet's centre), NearFlashLight, NearFlashKm, CloudsTraceKm (how far the layer's rays are marched inside it; 0 none),
and as the shell has them RingInner, RingOuter, RingOpacity, RingProfile and BodyUp (the rings' shadow). M_WorldOrgMap's
own: OrgSun, OrgKm, OrgView, OrgMisc, OrgGroundKnown.

Run with the editor open and no play session:  python tools/planet_materials/world_clouds_material.py [map] [flash] [org] [clouds]
"""
import json, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

INCLUDES = ["/Slonk/Giant.ush", "/Slonk/GiantDecks.ush", "/Slonk/CloudOrg.ush", "/Slonk/CloudCover.ush", "/Slonk/DeckFace.ush", "/Slonk/WorldClouds.ush"]
VOLUME = "/Engine/EngineSky/VolumetricClouds/VT_PerlinWorley_Balanced.VT_PerlinWorley_Balanced"

MAP_CODE = r"""
return SlonkWorldCloudMapTexel(UV, DTex, DTexSampler, Map, MapSampler, Prev, PrevSampler, Flow, FlowSampler, FlowPrev, FlowPrevSampler, Drift, DriftSampler, Ground, GroundSampler, GroundPrev, GroundPrevSampler, Vol, VolSampler, Adv, AdvPrev, Blend, GroundOn, WS, Cov, Deck, DScale, W, Pass, DAdv, DSeed0, DSeed1, N0, E1, E2, CoverA, CoverBias, CoverShareH, CoverShareS, CoverDetail);
"""

FLASH_CODE = r"""
return SlonkWorldFlashMapTexel(UV, T, Map, MapSampler, MapPrev, MapPrevSampler, Drift, DriftSampler, Adv, AdvPrev, Blend, WS, LRate, LScale, W, Size, N0, E1, E2);
"""

ORG_CODE = r"""
return SlonkWorldOrgMapTexel(UV, CTex, CTexSampler, DTex, DTexSampler, Flow, FlowSampler, FlowPrev, FlowPrevSampler, Drift, DriftSampler, Ground, GroundSampler, Vol, VolSampler, Adv, AdvPrev, Blend, GroundKnown, Rkm, W, NoiseCm, Zb, DAdv, DSeed0, DSeed1, N0, E1, E2, OrgSun, OrgKm, OrgView, OrgMisc);
"""

CLOUDS_CODE = r"""
return SlonkWorldCloudsAt(P, Sh, CMap, CMapSampler, DMap, DMapSampler, FMap, FMapSampler, RingP, RingPSampler, OMap, OMapSampler, Map, MapSampler, MapPrev, MapPrevSampler, Flow, FlowSampler, Drift, DriftSampler, Vol, VolSampler, Adv, AdvPrev, Blend, WS, Carry, DCarry, Rkm, W, Zb, Zt, Zc, Density, Albedo, Fade, NoiseCm, NearKm, TraceKm, SCover, LBright, LGain, RefKm, RingIn, RingOut, RingOp, CX, CY, CZ, DAdv, DSeed0, DSeed1, Cloud, N0, E1, E2, NearPos, NearLight, Tune, Shape, CamP, STint, SGlow, LColor, SunW, AtmoR, AtmoM, AtmoH, BodyUp, Org, OrgShape, DeckL, DFace, DWave, DMode, TermTau, TermH, TermR, TermO3, TermOn, LtHere, LtOut, Ext, Emis);
"""

# The storms' lightning drawn after the cloud renderer has rebuilt the clouds (M_PP_CloudFlash: WorldClouds.ush's
# SlonkWorldFlashPP), a post-process before depth of field, before the fog's (priority -1): the flashes smooth at every
# pixel, where the layer's own showed its tracing pattern as a grid.
PP_CODE = r"""
return SlonkWorldFlashPP(SC, SD, -CamVec, View.ViewForward, CamP, CMap, CMapSampler, FMap, FMapSampler, Rkm, Zb, Zc, Density, Fade, LBright, LGain, LColor, CX, CY, CZ, N0, E1, E2, W, NearPos, NearLight, NearKm, Tune, SunW);
"""
# The sun's share past the clouds in depth at a lit point (M_LF_CloudShadow, the sun's light function): their optical depth
# along the ray toward the sun through the layer, in GS.y samples jittered per pixel and frame, read by the shadow path
# of SlonkWorldCloudsAt (the cloud renderer's own shadow rays' density), times GS.z, faded in by GS.x; no less than GF,
# the share of the light a shadowed place still has from the clear sky round it (the sky light, faded out from high up
# where its capture sees space, leaves a shadow from orbit otherwise black). (In the light
# function atlas, which lays a directional light's function out by its own UVs for the volumetric fog and translucency,
# there is no lit point: all of the sun.)
LF_CODE = r"""
#if LIGHT_FUNCTION_ATLAS
return 1.0;
#else
float Rb = Rkm * 1.0e5 + Zb, Rt = Rkm * 1.0e5 + Zt;
float r0 = length(P);
[branch] if (GS.x <= 0.0 || r0 >= Rt || Fade <= 0.0) { return 1.0; }
float3 L = normalize(SunW);
float b = dot(P, L);
// Along P + L t, out to the layer's top, in from its bottom if under it (the stable forms of the spheres' roots).
float tTop = -b + sqrt(max((Rt - r0) * (Rt + r0) + b * b, 0.0));
float tIn = r0 < Rb ? -b + sqrt(max((Rb - r0) * (Rb + r0) + b * b, 0.0)) : 0.0;
float len = tTop - tIn;
[branch] if (len <= 0.0) { return 1.0; }
float N = clamp(GS.y, 1.0, 8.0);
float2 px = (Parameters.ScreenPosition.xy / max(Parameters.ScreenPosition.w, 1.0e-6) * float2(0.5, -0.5) + 0.5) * View.ViewSizeAndInvSize.xy;
float j = frac(52.9829189 * frac(dot(px + 5.588238 * float(View.StateFrameIndexMod8), float2(0.06711056, 0.00583715))));
float od = 0.0;
[loop] for (int I = 0; I < 8; ++I)
{
    if ((float)I >= N) { break; }
    float3 ext, emis;
    SlonkWorldCloudsAt(P + L * (tIn + ((float)I + j) / N * len), 1.0, CMap, CMapSampler, DMap, DMapSampler, FMap, FMapSampler, RingP, RingPSampler, OMap, OMapSampler, Map, MapSampler, MapPrev, MapPrevSampler, Flow, FlowSampler, Drift, DriftSampler, Vol, VolSampler, Adv, AdvPrev, Blend, WS, Carry, DCarry, Rkm, W, Zb, Zt, Zc, Density, Albedo, Fade, NoiseCm, NearKm, TraceKm, SCover, LBright, LGain, RefKm, RingIn, RingOut, RingOp, CX, CY, CZ, DAdv, DSeed0, DSeed1, Cloud, N0, E1, E2, NearPos, NearLight, Tune, Shape, CamP, STint, SGlow, LColor, SunW, AtmoR, AtmoM, AtmoH, BodyUp, Org, OrgShape, DeckL, DFace, DWave, DMode, TermTau, TermH, TermR, TermO3, TermOn, float3(1.0, 1.0, 1.0), float3(1.0, 1.0, 1.0), ext, emis);
    od += ext.x;
}
return lerp(1.0, max(exp(-od * len / N * 0.01 * GS.z), saturate(GF)), saturate(GS.x));
#endif
"""

PP_SCALARS = (("PlanetRadiusKm", 6371.0, "Rkm"), ("LayerBottomCm", 2.0e5, "Zb"), ("CloudsTopCm", 6.0e5, "Zc"), ("CloudsDensity", 1.0, "Density"),
              ("CloudsFade", 0.0, "Fade"), ("LightningBrightness", 0.0, "LBright"), ("CloudsLightGain", 1.0, "LGain"), ("DeckW", 0.05, "W"),
              ("NearFlashKm", 4.0, "NearKm"))
PP_VECTORS = (("DeckCamera", (0.0, 0.0, 0.0), "CamP"), ("LightningColor", (0.75, 0.82, 1.0), "LColor"), ("CloudX", (1.0, 0.0, 0.0), "CX"),
              ("CloudY", (0.0, 1.0, 0.0), "CY"), ("CloudZ", (0.0, 0.0, 1.0), "CZ"), ("DeckN0", (0.0, 0.0, 1.0), "N0"), ("DeckE1", (1.0, 0.0, 0.0), "E1"),
              ("DeckE2", (0.0, 1.0, 0.0), "E2"), ("NearFlashPos", (0.0, 0.0, 0.0), "NearPos"), ("NearFlashLight", (0.0, 0.0, 0.0), "NearLight"),
              ("CloudsTune", (1.0, 1.0, 0.0), "Tune"), ("CloudsSunDir", (0.0, 0.0, 1.0), "SunW"))
INPUTS_PP_CODE = ["SC", "SD", "CamVec", "CMap", "FMap"] + [x[2] for x in PP_SCALARS] + [x[2] for x in PP_VECTORS]

MAYBE_CODE = r"""
return SlonkWorldCloudsMayBe(P, CMap, CMapSampler, DMap, DMapSampler, Map, MapSampler, MapPrev, MapPrevSampler, Drift, DriftSampler, Rkm, W, Zb, Zt, Zc, Fade, Adv, AdvPrev, Blend, WS, Carry, DCarry, CX, CY, CZ, N0, E1, E2, Shape, DeckL);
"""

FRAME_VECTORS = (("DeckN0", (0.0, 0.0, 1.0), "N0"), ("DeckE1", (1.0, 0.0, 0.0), "E1"), ("DeckE2", (0.0, 1.0, 0.0), "E2"))
DETAIL_VECTORS = (("DetailAdvect", (0.0, 0.0, 0.0), "DAdv"), ("DetailSeed0", (0.0, 0.0, 0.0), "DSeed0"), ("DetailSeed1", (0.0, 0.0, 0.0), "DSeed1"))
MAP_TEXTURES = (("WeatherMap", "Map"), ("WeatherMapPrev", "Prev"), ("WeatherFlow", "Flow"), ("WeatherFlowPrev", "FlowPrev"),
                ("WeatherDrift", "Drift"), ("WeatherGround", "Ground"), ("WeatherGroundPrev", "GroundPrev"))
MAP_SCALARS = (("WeatherAdvect", 0.0, "Adv"), ("WeatherAdvectPrev", 0.0, "AdvPrev"), ("WeatherBlend", 1.0, "Blend"),
               ("WeatherGroundOn", 0.0, "GroundOn"), ("WeatherStrength", 0.0, "WS"), ("Coverage", 0.5, "Cov"),
               ("CloudDeck", 0.0, "Deck"), ("DetailScale", 25.0, "DScale"), ("DeckW", 0.05, "W"), ("CloudMapPass", 0.0, "Pass"))
# (The cover's cascade, CloudCover.ush: off, CoverA.x 0, until slonk.Clouds.Cover; APlanetBody sets them on the shell's
# instance and copies them here.)
COVER_VECTORS = (("CoverA", (0.0, 1.0, 1.0), "CoverA"), ("CoverBias", (0.535, 0.5, 1.0), "CoverBias"),
                 ("CoverShareH", (0.12, 1.0, 0.0), "CoverShareH"), ("CoverShareS", (0.05, 1.0, 0.0), "CoverShareS"),
                 ("CoverDetail", (0.535, 0.451, 0.088), "CoverDetail"))
MAP_VECTORS = DETAIL_VECTORS + FRAME_VECTORS + COVER_VECTORS

FLASH_TEXTURES = (("WeatherMap", "Map"), ("WeatherMapPrev", "MapPrev"), ("WeatherDrift", "Drift"))
FLASH_SCALARS = (("WeatherAdvect", 0.0, "Adv"), ("WeatherAdvectPrev", 0.0, "AdvPrev"), ("WeatherBlend", 1.0, "Blend"),
                 ("WeatherStrength", 0.0, "WS"), ("LightningRate", 0.0, "LRate"), ("LightningScale", 53.0, "LScale"), ("DeckW", 0.05, "W"),
                 ("FlashSize", 0.003, "Size"))
FLASH_VECTORS = FRAME_VECTORS

CLOUDS_TEXTURES = (("WeatherMap", "Map"), ("WeatherMapPrev", "MapPrev"), ("WeatherFlow", "Flow"), ("WeatherDrift", "Drift"))
CLOUDS_SCALARS = (("WeatherAdvect", 0.0, "Adv"), ("WeatherAdvectPrev", 0.0, "AdvPrev"), ("WeatherBlend", 1.0, "Blend"),
                  ("WeatherStrength", 0.0, "WS"), ("MapCarry", 0.0, "Carry"), ("DetailCarry", 0.0, "DCarry"), ("PlanetRadiusKm", 6371.0, "Rkm"), ("DeckW", 0.05, "W"),
                  ("LayerBottomCm", 2.0e5, "Zb"), ("LayerTopCm", 1.4e6, "Zt"), ("CloudsTopCm", 6.0e5, "Zc"),
                  ("CloudsDensity", 1.0, "Density"), ("CloudsAlbedo", 0.9, "Albedo"), ("CloudsFade", 0.0, "Fade"),
                  ("CloudsNoiseCm", 2.0e6, "NoiseCm"), ("NearFlashKm", 4.0, "NearKm"), ("CloudsTraceKm", 300.0, "TraceKm"),
                  ("StormCover", 0.0, "SCover"), ("LightningBrightness", 0.0, "LBright"), ("CloudsLightGain", 1.0, "LGain"),
                  ("CloudsRefKm", 8.0, "RefKm"), ("TermOn", 0.0, "TermOn"), ("RingInner", 0.0, "RingIn"), ("RingOuter", 0.0, "RingOut"),
                  ("RingOpacity", 0.0, "RingOp"))
CLOUDS_VECTORS = (("CloudX", (1.0, 0.0, 0.0), "CX"), ("CloudY", (0.0, 1.0, 0.0), "CY"), ("CloudZ", (0.0, 0.0, 1.0), "CZ")) + DETAIL_VECTORS + \
                 (("CloudColor", (1.0, 1.0, 1.0), "Cloud"),) + FRAME_VECTORS + \
                 (("NearFlashPos", (0.0, 0.0, 0.0), "NearPos"), ("NearFlashLight", (0.0, 0.0, 0.0), "NearLight"),
                  ("CloudsTune", (1.0, 1.0, 0.0), "Tune"), ("CloudsShape", (1.0, 1.0, 1.0), "Shape"), ("DeckCamera", (0.0, 0.0, 0.0), "CamP"),
                  ("StormTint", (1.0, 1.0, 1.0), "STint"), ("StormGlow", (0.0, 0.0, 0.0), "SGlow"), ("LightningColor", (0.75, 0.82, 1.0), "LColor"),
                  ("CloudsSunDir", (0.0, 0.0, 1.0), "SunW"), ("AtmoRayleigh", (0.0, 0.0, 0.0), "AtmoR"), ("AtmoMie", (0.0, 0.0, 0.0), "AtmoM"),
                  ("AtmoHeights", (8.0, 2.0, 3.0), "AtmoH"), ("BodyUp", (0.0, 0.0, 1.0), "BodyUp"),
                  ("CloudsOrg", (0.0, 0.0, 0.6), "Org"), ("CloudsOrgShape", (0.9, 0.25, 0.0), "OrgShape"),
                  ("CloudsDeck", (0.0, 0.0, 0.0), "DeckL"), ("DeckFace", (0.0, 1.0, 0.0), "DFace"),
                  ("DeckWave", (0.0, 0.0, 1.0), "DWave"), ("DeckMode", (1.0, 1.0, 0.0), "DMode"),
                  ("TermTau", (0.0, 0.0, 0.0), "TermTau"), ("TermH", (8.5, 5.0, 0.0047), "TermH"), ("TermR", (6380.0, 6371.0, 0.0), "TermR"),
                  ("TermO3", (0.0, 0.0, 0.0), "TermO3"))

ORG_TEXTURES = (("WeatherFlow", "Flow"), ("WeatherFlowPrev", "FlowPrev"), ("WeatherDrift", "Drift"), ("WeatherGround", "Ground"))
ORG_SCALARS = (("WeatherAdvect", 0.0, "Adv"), ("WeatherAdvectPrev", 0.0, "AdvPrev"), ("WeatherBlend", 1.0, "Blend"),
               ("OrgGroundKnown", 0.0, "GroundKnown"), ("PlanetRadiusKm", 6371.0, "Rkm"), ("DeckW", 0.05, "W"),
               ("CloudsNoiseCm", 2.0e6, "NoiseCm"), ("LayerBottomCm", 2.0e5, "Zb"))
ORG_VECTORS = DETAIL_VECTORS + FRAME_VECTORS + (("OrgSun", (0.0, 0.0, 1.0), "OrgSun"), ("OrgKm", (25.0, 45.0, 6.0), "OrgKm"),
                                                ("OrgView", (500.0, 0.0015, 0.0), "OrgView"), ("OrgMisc", (0.0, 0.0, 1.0), "OrgMisc"))

MAYBE_TEXTURES = (("WeatherMap", "Map"), ("WeatherMapPrev", "MapPrev"), ("WeatherDrift", "Drift"))
MAYBE_SCALARS = (("PlanetRadiusKm", 6371.0, "Rkm"), ("DeckW", 0.05, "W"), ("LayerBottomCm", 2.0e5, "Zb"), ("LayerTopCm", 1.4e6, "Zt"),
                 ("CloudsTopCm", 6.0e5, "Zc"), ("CloudsFade", 0.0, "Fade"), ("WeatherAdvect", 0.0, "Adv"),
                 ("WeatherAdvectPrev", 0.0, "AdvPrev"), ("WeatherBlend", 1.0, "Blend"), ("WeatherStrength", 0.0, "WS"),
                 ("MapCarry", 0.0, "Carry"), ("DetailCarry", 0.0, "DCarry"))
MAYBE_VECTORS = (("CloudX", (1.0, 0.0, 0.0), "CX"), ("CloudY", (0.0, 1.0, 0.0), "CY"), ("CloudZ", (0.0, 0.0, 1.0), "CZ")) + FRAME_VECTORS + \
                (("CloudsShape", (1.0, 1.0, 1.0), "Shape"), ("CloudsDeck", (0.0, 0.0, 0.0), "DeckL"))

INPUTS_MAP_CODE = ["UV", "DTex"] + [x[1] for x in MAP_TEXTURES] + ["Vol"] + [x[2] for x in MAP_SCALARS] + [x[2] for x in MAP_VECTORS]
INPUTS_FLASH_CODE = ["UV", "T"] + [x[1] for x in FLASH_TEXTURES] + [x[2] for x in FLASH_SCALARS] + [x[2] for x in FLASH_VECTORS]
INPUTS_MAYBE_CODE = ["P", "CMap", "DMap"] + [x[1] for x in MAYBE_TEXTURES] + [x[2] for x in MAYBE_SCALARS] + [x[2] for x in MAYBE_VECTORS]
INPUTS_ORG_CODE = ["UV", "CTex", "DTex"] + [x[1] for x in ORG_TEXTURES] + ["Vol"] + [x[2] for x in ORG_SCALARS] + [x[2] for x in ORG_VECTORS]
INPUTS_CLOUDS_CODE = ["P", "Sh", "CMap", "DMap", "FMap", "RingP", "OMap"] + [x[1] for x in CLOUDS_TEXTURES] + ["Vol"] + [x[2] for x in CLOUDS_SCALARS] + [x[2] for x in CLOUDS_VECTORS] + ["LtHere", "LtOut"]
INPUTS_LF_CODE = ["P", "GS", "GF", "CMap", "DMap", "FMap", "RingP", "OMap"] + [x[1] for x in CLOUDS_TEXTURES] + ["Vol"] + [x[2] for x in CLOUDS_SCALARS] + [x[2] for x in CLOUDS_VECTORS]
# (What the offline compile checks of the nodes' code type their inputs by: the scratchpad's harness.)
TEXTURES = MAP_TEXTURES + FLASH_TEXTURES + CLOUDS_TEXTURES + MAYBE_TEXTURES + (("CloudMap", "CMap"), ("CloudDetailMap", "DMap"), ("CloudFlashMap", "FMap"),
                                                                  ("CloudDetailMap", "DTex"), ("RingProfile", "RingP"),
                                                                  ("CloudOrgMap", "OMap"), ("CloudMap", "CTex")) + ORG_TEXTURES
VECTORS = MAP_VECTORS + FLASH_VECTORS + CLOUDS_VECTORS + MAYBE_VECTORS + ORG_VECTORS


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
    wipe("M_WorldCloudMap")
    g = G("M_WorldCloudMap", {"MaterialDomain": "MD_Surface", "ShadingModel": "MSM_Unlit", "BlendMode": "BLEND_Opaque"})
    e = g.custom(MAP_CODE, INPUTS_MAP_CODE, "CMOT_Float3", "world cloud map", includes=INCLUDES)
    g.c(mask(g, g.texcoord(0), r=True, gg=True), e, "UV")
    # (The detail map drawn first, read by the cloud map's pass: unset on the detail map's own instance, which never reads it.)
    g.c(rt_param(g, "CloudDetailMap"), e, "DTex")
    g.c(g.node("TextureObject", {"Texture": {"refPath": VOLUME}}), e, "Vol")
    wire(g, e, MAP_SCALARS, MAP_VECTORS, MAP_TEXTURES, tex, sampler)
    g.out(e, "MP_EmissiveColor")
    g.finish()


def build_flash(tex, sampler):
    wipe("M_WorldFlashMap")
    g = G("M_WorldFlashMap", {"MaterialDomain": "MD_Surface", "ShadingModel": "MSM_Unlit", "BlendMode": "BLEND_Opaque"})
    e = g.custom(FLASH_CODE, INPUTS_FLASH_CODE, "CMOT_Float3", "world flash map", includes=INCLUDES)
    g.c(mask(g, g.texcoord(0), r=True, gg=True), e, "UV")
    g.c(g.node("Time"), e, "T")
    wire(g, e, FLASH_SCALARS, FLASH_VECTORS, FLASH_TEXTURES, tex, sampler)
    g.out(e, "MP_EmissiveColor")
    g.finish()


def build_org(tex, sampler):
    """M_WorldOrgMap: the clouds' organisation round the camera (CloudOrg.ush's SlonkWorldOrgMapTexel), in the cloud map's
    layout, drawn just after it from it and the detail map."""
    wipe("M_WorldOrgMap")
    g = G("M_WorldOrgMap", {"MaterialDomain": "MD_Surface", "ShadingModel": "MSM_Unlit", "BlendMode": "BLEND_Opaque"})
    e = g.custom(ORG_CODE, INPUTS_ORG_CODE, "CMOT_Float3", "world org map", includes=INCLUDES)
    g.c(mask(g, g.texcoord(0), r=True, gg=True), e, "UV")
    g.c(rt_param(g, "CloudMap"), e, "CTex")
    g.c(rt_param(g, "CloudDetailMap"), e, "DTex")
    g.c(g.node("TextureObject", {"Texture": {"refPath": VOLUME}}), e, "Vol")
    wire(g, e, ORG_SCALARS, ORG_VECTORS, ORG_TEXTURES, tex, sampler)
    g.out(e, "MP_EmissiveColor")
    g.finish()


def build_clouds(tex, sampler):
    wipe("M_WorldClouds")
    g = G("M_WorldClouds", {"MaterialDomain": "MD_Volume", "BlendMode": "BLEND_Additive", "ShadingModel": "MSM_DefaultLit", "bUsedWithVolumetricCloud": True})
    e = g.custom(CLOUDS_CODE, INPUTS_CLOUDS_CODE, "CMOT_Float3", "world clouds", extra_outputs=(("Ext", "CMOT_Float3"), ("Emis", "CMOT_Float3")), includes=INCLUDES)
    pos = g.sub(g.node("WorldPosition"), mask(g, g.vec("PlanetCenter", (0.0, 0.0, 0.0)), r=True, gg=True, b=True))
    cmap = rt_param(g, "CloudMap")
    dmap = rt_param(g, "CloudDetailMap")
    g.c(pos, e, "P")
    g.c(g.node("CloudSampleAttribute"), e, "Sh", "ShadowSampleDistance")
    g.c(cmap, e, "CMap")
    g.c(dmap, e, "DMap")
    g.c(rt_param(g, "CloudFlashMap"), e, "FMap")
    g.c(rt_param(g, "CloudOrgMap"), e, "OMap")
    # (The rings' profile, as the shell has it: their shadow on the clouds.)
    g.c(g.node("TextureObjectParameter", {"ParameterName": "RingProfile", "Texture": tex, "SamplerType": sampler}), e, "RingP")
    g.c(g.node("TextureObject", {"Texture": {"refPath": VOLUME}}), e, "Vol")
    wire(g, e, CLOUDS_SCALARS, CLOUDS_VECTORS, CLOUDS_TEXTURES, tex, sampler)
    # The sun's light through the engine's own air at the sample (LtHere) and outside it (LtOut: over the sub-solar point at four
    # radii), so the terminator's colour (Terminator.ush) can take the engine's transmittance back out.
    g.c(g.node("SkyAtmosphereLightIlluminance"), e, "LtHere")
    e1 = g.node("SkyAtmosphereLightIlluminance")
    far = g.add_(mask(g, g.vec("PlanetCenter", (0.0, 0.0, 0.0)), r=True, gg=True, b=True),
                g.mul(mask(g, g.vec("CloudsSunDir", (0.0, 0.0, 1.0)), r=True, gg=True, b=True), g.mul(g.scalar("PlanetRadiusKm", 6371.0), g.const(4.0e5))))
    g.c(far, e1, "World Position")
    g.c(e1, e, "LtOut")
    g.out(e, "MP_BaseColor")
    g.out(e, "MP_SubsurfaceColor", "Ext")
    g.out(e, "MP_EmissiveColor", "Emis")
    # Phase: a cloud's strong forward lobe with some back (CloudsPhase: G, G2, their blend); the multiple scattering's
    # octaves (CloudsScatter: contribution, occlusion, eccentricity), so a heap's sunlit side is bright and its inside
    # lit; shadows marched toward the sun from each sample. (As parameters, tuned live: APlanetBody sets them.)
    vo = g.node("VolumetricAdvancedMaterialOutput", {"ConstPhaseG": 0.7, "ConstPhaseG2": -0.25, "ConstPhaseBlend": 0.3,
                                                     "MultiScatteringApproximationOctaveCount": 3, "ConstMultiScatteringContribution": 0.7,
                                                     "ConstMultiScatteringOcclusion": 0.4, "ConstMultiScatteringEccentricity": 0.6,
                                                     "bRayMarchVolumeShadow": True, "bGroundContribution": False})
    ph = g.vec("CloudsPhase", (0.7, -0.25, 0.3))
    ms = g.vec("CloudsScatter", (0.7, 0.4, 0.6))
    g.c(mask(g, ph, r=True), vo, "PhaseG")
    g.c(mask(g, ph, gg=True), vo, "PhaseG2")
    g.c(mask(g, ph, b=True), vo, "PhaseBlend")
    g.c(mask(g, ms, r=True), vo, "MultiScatteringContribution")
    g.c(mask(g, ms, gg=True), vo, "MultiScatteringOcclusion")
    g.c(mask(g, ms, b=True), vo, "MultiScatteringEccentricity")
    # Where there may be cloud at all (its conservative density): the cloud renderer skips the rest of a sample where
    # there can be none, the empty air over the clouds most of all, seen from high up.
    mb = g.custom(MAYBE_CODE, INPUTS_MAYBE_CODE, "CMOT_Float1", "world clouds may be", includes=INCLUDES)
    g.c(pos, mb, "P")
    g.c(cmap, mb, "CMap")
    g.c(dmap, mb, "DMap")
    wire(g, mb, MAYBE_SCALARS, MAYBE_VECTORS, MAYBE_TEXTURES, tex, sampler)
    g.c(mb, vo, "ConservativeDensity")
    g.finish()


def build_flash_pp(tex, sampler):
    """M_PP_CloudFlash: the storms' lightning in the clouds in depth, drawn after the cloud renderer has rebuilt them."""
    wipe("M_PP_CloudFlash")
    g = G("M_PP_CloudFlash", {"MaterialDomain": "MD_PostProcess", "BlendableLocation": "BL_SceneColorBeforeDOF", "BlendablePriority": -1})
    e = g.custom(PP_CODE, INPUTS_PP_CODE, "CMOT_Float3", "world cloud flashes", includes=INCLUDES)
    sc = g.node("SceneTexture", {"SceneTextureId": "PPI_PostProcessInput0"})
    sd = g.node("SceneTexture", {"SceneTextureId": "PPI_SceneDepth"})
    g.c(mask(g, sc, r=True, gg=True, b=True), e, "SC")
    g.c(mask(g, sd, r=True), e, "SD")
    g.c(g.node("CameraVectorWS"), e, "CamVec")
    g.c(rt_param(g, "CloudMap"), e, "CMap")
    g.c(rt_param(g, "CloudFlashMap"), e, "FMap")
    wire(g, e, PP_SCALARS, PP_VECTORS, (), tex, sampler)
    g.out(e, "MP_EmissiveColor")
    g.finish()


def build_shadow_lf(tex, sampler):
    """M_LF_CloudShadow: the sun's light function, its share past the clouds in depth at each lit point (from high up, where
    the cloud shadow map does not reach: APlanetBody::GetCloudShadowLF)."""
    wipe("M_LF_CloudShadow")
    g = G("M_LF_CloudShadow", {"MaterialDomain": "MD_LightFunction"})
    e = g.custom(LF_CODE, INPUTS_LF_CODE, "CMOT_Float1", "the sun's share past the clouds", includes=INCLUDES)
    g.c(g.sub(g.node("WorldPosition"), mask(g, g.vec("PlanetCenter", (0.0, 0.0, 0.0)), r=True, gg=True, b=True)), e, "P")
    g.c(mask(g, g.vec("CloudShadowLF", (0.0, 4.0, 1.0)), r=True, gg=True, b=True), e, "GS")
    g.c(g.scalar("CloudShadowLFFloor", 0.2), e, "GF")
    g.c(rt_param(g, "CloudMap"), e, "CMap")
    g.c(rt_param(g, "CloudDetailMap"), e, "DMap")
    g.c(rt_param(g, "CloudFlashMap"), e, "FMap")
    g.c(rt_param(g, "CloudOrgMap"), e, "OMap")
    g.c(g.node("TextureObjectParameter", {"ParameterName": "RingProfile", "Texture": tex, "SamplerType": sampler}), e, "RingP")
    g.c(g.node("TextureObject", {"Texture": {"refPath": VOLUME}}), e, "Vol")
    wire(g, e, CLOUDS_SCALARS, CLOUDS_VECTORS, CLOUDS_TEXTURES, tex, sampler)
    g.out(e, "MP_EmissiveColor")
    g.finish()


def build(only=None):
    tex, sampler = map_texture()
    print("  map texture", tex, sampler)
    for name, fn in (("map", build_map), ("flash", build_flash), ("org", build_org), ("clouds", build_clouds), ("flashpp", build_flash_pp),
                     ("lfshadow", build_shadow_lf)):
        if only is None or name in only:
            fn(tex, sampler)


if __name__ == "__main__":
    # (python world_clouds_material.py [map] [flash] [org] [clouds] [flashpp] [lfshadow]: those only; all six with none named.)
    build(sys.argv[1:] or None)
