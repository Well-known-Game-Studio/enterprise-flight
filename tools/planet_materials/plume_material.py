"""Builds M_IcePlume: a jet of an icy moon's plumes (unreal/Source/Slonk/IcePlumes.h, UPlanetPlumesComponent), and the thin
veil they make together, from unreal/Shaders/Plume.ush.

Unlit and additive, drawn over a box about each (its far faces alone, the depth test off, ended at the scene's depth), so
one is seen from outside, from the ground at its foot and from inside. Each box gives its own jet in its custom primitive
data: 0 its height, cm; 1 how it opens, rise over run; 2 its vent's half width, cm; 3 how strong it is; 4 a number of its own;
5 the sine of how far it leans from upright, toward its box's x; 6 the moon's radius, cm. Radiance is a sunlit cloud's, times
how strong the plumes are now; SunDirection the way to the star.

Run with the editor open and no play session:  python3 tools/planet_materials/plume_material.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

CODE = r"""
// (The far faces alone: there is always one, outside the box or in it.)
if (Parameters.TwoSidedSign > 0.0) { return float3(0.0, 0.0, 0.0); }
float3 D = normalize(P - C);
float Dist = SD / max(dot(D, ResolvedView.ViewForward), 1.0e-3);
float Pix = max(length(ddx(D)), length(ddy(D)));
float Jit = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy + 5.588238 * (float)View.StateFrameIndexMod8, float2(0.06711056, 0.00583715))));
return Tint * (Radiance * Strength * SlonkIceJet(P, C, Ax, Side, Lean, Height, Rad, W0, Spread, Seed, Dist, Sun, Pix, Time, Jit));
"""
DATA = (("Height", 1.0e7), ("Spread", 0.1), ("W0", 1.0e4), ("Strength", 1.0), ("Seed", 0.0), ("Lean", 0.0), ("Rad", 1.561e8))


def build():
    wipe("M_IcePlume")
    g = G("M_IcePlume", {"ShadingModel": "MSM_Unlit", "BlendMode": "BLEND_Additive", "TranslucencyPass": "MTP_BeforeDOF", "TwoSided": True, "bDisableDepthTest": True})
    pins = ["P", "C", "Ax", "Side", "SD", "Sun", "Tint", "Radiance", "Time"] + [n for n, _ in DATA]
    e = g.custom(CODE, pins, "CMOT_Float3", "ice jet", includes=["/Slonk/Plume.ush"])
    obj = g.node("ObjectPositionWS")
    g.c(g.sub(g.node("WorldPosition"), obj), e, "P")
    g.c(g.sub(g.node("CameraPositionWS"), obj), e, "C")
    for way, pin in (((0.0, 0.0, 1.0), "Ax"), ((1.0, 0.0, 0.0), "Side")):
        c = g.node("Constant3Vector", {"Constant": {"R": way[0], "G": way[1], "B": way[2], "A": 0}})
        t = g.node("Transform", {"TransformSourceType": "TRANSFORMSOURCE_Local", "TransformType": "TRANSFORM_World"})
        g.c(c, t, ""); g.c(t, e, pin)
    g.c(g.node("SceneDepth"), e, "SD")
    g.c(mask(g, g.vec("SunDirection", (1.0, 0.0, 0.0)), r=True, gg=True, b=True), e, "Sun")
    g.c(mask(g, g.vec("PlumeColor", (0.86, 0.94, 1.0)), r=True, gg=True, b=True), e, "Tint")
    g.c(g.scalar("Radiance", 0.0), e, "Radiance")
    g.c(g.node("Time"), e, "Time")
    for i, (n, v) in enumerate(DATA):
        g.c(g.scalar("Jet" + n, v, cpd=i), e, n)
    g.out(e, "MP_EmissiveColor")
    g.finish()


if __name__ == "__main__":
    build()
