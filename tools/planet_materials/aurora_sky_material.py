"""Builds M_PlanetAuroraSky: a world's auroras seen from inside the top of the layer they glow in, from the ground under
them or from a craft among them (APlanetBody's AuroraMesh wears it while the camera is inside that sphere; M_PlanetAurora,
from aurora_material.py, draws them from outside). Unlit, additive and two-sided (from inside, the sphere's far side is
what each pixel meets); fogged per pixel, and by the volumetric clouds as well, so the clouds in front hide them.

The work is in unreal/Shaders/Aurora.ush (SlonkAuroraSky): the same ovals as from orbit, traced along the field, their arcs
drawn as thin curtains carrying the arcs' power, folded, curled and combed into rays.

Parameters: M_PlanetAurora's (AuroraRadius, AuroraBottom, AuroraTop, AuroraAxis, AuroraOffset, SunDirection, AuroraOvalA,
AuroraOvalB, AuroraSubstormAge, AuroraPhaseA, AuroraPhaseB, AuroraPhaseC, AuroraLow, AuroraMain, AuroraHigh, AuroraStorm).

Run with the editor open and no play session:  python tools/planet_materials/aurora_sky_material.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

NAME = "M_PlanetAuroraSky"
INCLUDES = ["/Slonk/Aurora.ush"]

# The angle a pixel spans (radians), for fading detail finer than that; a ray-tracing hit shader has no view to ask.
CODE = r"""
#if RAYHITGROUPSHADER
float Pix = 1.0e-3;
#else
float Pix = 2.0 / max(View.ViewToClip[0][0] * View.ViewSizeAndInvSize.x, 1.0);
#endif
return SlonkAuroraSky(P, C, Rad, Bot, Top, Axis, Off, Sun, OvA, OvB, Age, PhA, PhB, PhC, Low, Main, High, Pix, Storm);
"""

INPUTS = ["P", "C", "Rad", "Bot", "Top", "Axis", "Off", "Sun", "OvA", "OvB", "Age", "PhA", "PhB", "PhC", "Low", "Main", "High", "Storm"]


def build():
    wipe(NAME)
    g = G(NAME, {"ShadingModel": "MSM_Unlit", "BlendMode": "BLEND_Additive", "TranslucencyPass": "MTP_BeforeDOF", "TwoSided": True,
                 "bUseTranslucencyVertexFog": True, "bComputeFogPerPixel": True, "bApplyCloudFogging": True})
    e = g.custom(CODE, INPUTS, "CMOT_Float3", "aurora from inside", includes=INCLUDES)
    obj = g.node("ObjectPositionWS")
    # Offsets from the planet's centre (the subtraction in the graph keeps the world's large coordinates exact).
    g.c(g.sub(g.node("WorldPosition"), obj), e, "P")
    g.c(g.sub(g.node("CameraPositionWS"), obj), e, "C")
    for name, v, pin in (("AuroraRadius", 6.371e8, "Rad"), ("AuroraBottom", 6.461e8, "Bot"), ("AuroraTop", 6.771e8, "Top")):
        g.c(g.scalar(name, v), e, pin)
    for name, rgb, pin in (("AuroraAxis", (0.0, 0.0, 1.0), "Axis"), ("AuroraOffset", (0.0, 0.0, 0.0), "Off"), ("SunDirection", (1.0, 0.0, 0.0), "Sun"),
                           ("AuroraLow", (0.75, 0.3, 1.0), "Low"), ("AuroraMain", (0.3, 1.0, 0.45), "Main"), ("AuroraHigh", (1.0, 0.2, 0.15), "High"),
                           ("AuroraOvalA", (0.24, 0.39, 0.026), "OvA"), ("AuroraOvalB", (0.064, 0.0, 0.0), "OvB"),
                           ("AuroraPhaseA", (0.0, 1.0, 2.0), "PhA"), ("AuroraPhaseB", (3.0, 0.5, 1.5), "PhB")):
        # (Vectors as float3s: a vector parameter's float4 output is not reliably reachable over the MCP.)
        g.c(mask(g, g.vec(name, rgb), r=True, gg=True, b=True), e, pin)
    for name, v, pin in (("AuroraSubstormAge", 1.0, "Age"), ("AuroraPhaseC", 2.5, "PhC"), ("AuroraStorm", 0.0, "Storm")):
        g.c(g.scalar(name, v), e, pin)
    g.out(e, "MP_EmissiveColor")
    g.finish()


if __name__ == "__main__":
    build()
