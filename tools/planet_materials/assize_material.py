"""Builds M_AssizeStone: a stone of the old road's court (unreal/Source/Slonk/Assize.h, AAssizeBench). Its Custom node only
calls unreal/Shaders/Assize.ush, so the look is tuned in the .ush alone (it recompiles in -game); the builder is run again
only when the node's inputs change.

Lit and masked, on the engine's cube scaled to a box a little larger than the stone: the ray is walked to the stone inside
it. The star shines on it as on anything; its lamp and the signs cut in it are emissive (sunlit white is Radiance).

Parameters (AAssizeBench::Tick): Lamp 0..1 (0 out, 1 white, a little over 0 an ember), Seed; Radiance.

Run with the editor open and no play session:  python3 tools/planet_materials/assize_material.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

NAME = "M_AssizeStone"

CODE = r"""
const float3 X = normalize(Rx), Y = normalize(Ry), Z = normalize(Rz);
const float3 Dw = normalize(P - C), Pk = P / 100000.0;
const float3 O = float3(dot(Pk, X), dot(Pk, Y), dot(Pk, Z)), D = float3(dot(Dw, X), dot(Dw, Y), dot(Dw, Z));
const float Pix = max(length(ddx(Dw)), length(ddy(Dw))) * length(P - C) / 100000.0;
float3 Nl;
const float3 E = SlonkAssize(O, D, Pix, Seed, Lamp, Base, Rough, Nl, Mask);
Nrm = normalize(X * Nl.x + Y * Nl.y + Z * Nl.z);
return E * Radiance;
"""
SCALARS = (("Seed", 1.0), ("Lamp", 0.12), ("Radiance", 7.0))


def build():
    wipe(NAME)
    g = G(NAME, {"ShadingModel": "MSM_DefaultLit", "BlendMode": "BLEND_Masked", "bTangentSpaceNormal": False, "TwoSided": False, "OpacityMaskClipValue": 0.5})
    pins = ["P", "C", "Rx", "Ry", "Rz"] + [n for n, _ in SCALARS]
    e = g.custom(CODE, pins, "CMOT_Float3", "a stone of the assize", includes=["/Slonk/Assize.ush"],
                 extra_outputs=(("Base", "CMOT_Float3"), ("Rough", "CMOT_Float1"), ("Nrm", "CMOT_Float3"), ("Mask", "CMOT_Float1")))
    obj = g.node("ObjectPositionWS")
    g.c(g.sub(g.node("WorldPosition"), obj), e, "P")
    g.c(g.sub(g.node("CameraPositionWS"), obj), e, "C")
    for way, pin in (((1.0, 0.0, 0.0), "Rx"), ((0.0, 1.0, 0.0), "Ry"), ((0.0, 0.0, 1.0), "Rz")):
        c = g.node("Constant3Vector", {"Constant": {"R": way[0], "G": way[1], "B": way[2], "A": 0}})
        t = g.node("Transform", {"TransformSourceType": "TRANSFORMSOURCE_Local", "TransformType": "TRANSFORM_World"})
        g.c(c, t, ""); g.c(t, e, pin)
    for n, v in SCALARS:
        g.c(g.scalar(n, v), e, n)
    g.out(e, "MP_EmissiveColor")
    g.out(e, "MP_BaseColor", "Base")
    g.out(e, "MP_Roughness", "Rough")
    g.out(g.const(0.3), "MP_Specular")
    g.out(e, "MP_Normal", "Nrm")
    g.out(e, "MP_OpacityMask", "Mask")
    g.finish()


if __name__ == "__main__":
    build()
