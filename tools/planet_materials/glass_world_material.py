"""Builds M_GlassWorld: a world under glass (unreal/Source/Slonk/GlassWorld.h, AGlassWorld), a small world seen through the
shell it is shut in. Its Custom node only calls unreal/Shaders/GlassWorld.ush, so the look is tuned in the .ush alone (it
recompiles in -game); the builder is run again only when the node's inputs change.

Lit and masked: the star shines on the glass as on any surface, and what is seen through it, lit by the lamp under the shell
and by its towns, is emissive (sunlit white is Radiance). The mesh is any sphere of 50 cm, scaled; the shell drawn is round to
the pixel, a little inside it.

Parameters (AGlassWorld::Tick): Learning 0..5, Concord 0..4, Awe 0..3, Lamp 0..1, Year 0..1, Fire 0..1 (a war's burning),
Opened 0..1, Cracks 0..1, Seed; Radiance.

Run with the editor open and no play session:  python3 tools/planet_materials/glass_world_material.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

NAME = "M_GlassWorld"
# (The engine's sphere is flat between its corners: the shell drawn is this share of its radius, inside every flat.)
INSIDE = 0.985

CODE = r"""
const float R = max(length(Rx), 1.0e-6) * 50.0 * INSIDE;
const float3 X = normalize(Rx), Y = normalize(Ry), Z = normalize(Rz);
const float3 Cw = C / R, Dw = normalize(P - C);
const float3 O = float3(dot(Cw, X), dot(Cw, Y), dot(Cw, Z)), D = float3(dot(Dw, X), dot(Dw, Y), dot(Dw, Z));
const float Pix = max(length(ddx(Dw)), length(ddy(Dw)));
float3 Nl;
const float3 E = SlonkGlassWorld(O, D, Pix, Time, Seed, Learning, Concord, Awe, Lamp, Year, Fire, Opened, Cracks, Base, Rough, Nl, Mask, Spec);
Nrm = normalize(X * Nl.x + Y * Nl.y + Z * Nl.z);
return E * Radiance;
""".replace("INSIDE", str(INSIDE))
SCALARS = (("Seed", 1.0), ("Learning", 2.0), ("Concord", 2.0), ("Awe", 2.0), ("Lamp", 1.0), ("Year", 0.0), ("Fire", 0.0), ("Opened", 0.0), ("Cracks", 0.0), ("Radiance", 1.0))


def build():
    wipe(NAME)
    g = G(NAME, {"ShadingModel": "MSM_DefaultLit", "BlendMode": "BLEND_Masked", "bTangentSpaceNormal": False, "TwoSided": False, "OpacityMaskClipValue": 0.5})
    pins = ["P", "C", "Rx", "Ry", "Rz", "Time"] + [n for n, _ in SCALARS]
    e = g.custom(CODE, pins, "CMOT_Float3", "world under glass", includes=["/Slonk/GlassWorld.ush"],
                 extra_outputs=(("Base", "CMOT_Float3"), ("Rough", "CMOT_Float1"), ("Nrm", "CMOT_Float3"), ("Mask", "CMOT_Float1"), ("Spec", "CMOT_Float1")))
    obj = g.node("ObjectPositionWS")
    g.c(g.sub(g.node("WorldPosition"), obj), e, "P")
    g.c(g.sub(g.node("CameraPositionWS"), obj), e, "C")
    for way, pin in (((1.0, 0.0, 0.0), "Rx"), ((0.0, 1.0, 0.0), "Ry"), ((0.0, 0.0, 1.0), "Rz")):
        c = g.node("Constant3Vector", {"Constant": {"R": way[0], "G": way[1], "B": way[2], "A": 0}})
        t = g.node("Transform", {"TransformSourceType": "TRANSFORMSOURCE_Local", "TransformType": "TRANSFORM_World"})
        g.c(c, t, ""); g.c(t, e, pin)
    g.c(g.node("Time"), e, "Time")
    for n, v in SCALARS:
        g.c(g.scalar(n, v), e, n)
    g.out(e, "MP_EmissiveColor")
    g.out(e, "MP_BaseColor", "Base")
    g.out(e, "MP_Roughness", "Rough")
    g.out(e, "MP_Specular", "Spec")
    g.out(e, "MP_Normal", "Nrm")
    g.out(e, "MP_OpacityMask", "Mask")
    g.finish()


if __name__ == "__main__":
    build()
