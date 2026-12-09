"""Builds M_LightningBolt: a lightning bolt's channel close by (unreal/Source/Slonk/LightningComponent.h), drawn over
cylinders, one a segment of its path.

Unlit and additive, drawn after motion blur, at the full resolution and marked responsive (a bolt lasts a few frames and
carries no motion of its own: the temporal upscaler would average it away), both sides. Its glow brightest across the
channel's middle as seen and fading to its edges. Color is the storm's lightning colour, Brightness its radiance now (the
game sets it as the strokes flash, veiled by the rain or fog between).

Run with the editor open and no play session:  python3 tools/planet_materials/lightning_material.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

CODE = r"""
float f = saturate(abs(dot(normalize(N), normalize(V))));
return Col * B * (0.2 + 0.8 * f * f);
"""


def build():
    wipe("M_LightningBolt")
    g = G("M_LightningBolt", {"ShadingModel": "MSM_Unlit", "BlendMode": "BLEND_Additive", "TwoSided": True,
                              "TranslucencyPass": "MTP_AfterMotionBlur", "bEnableResponsiveAA": True,
                              "bUsedWithInstancedStaticMeshes": True})
    e = g.custom(CODE, ["Col", "B", "N", "V"], "CMOT_Float3", "lightning channel")
    g.c(mask(g, g.vec("Color", (0.75, 0.82, 1.0)), r=True, gg=True, b=True), e, "Col")
    g.c(g.scalar("Brightness", 0.0), e, "B")
    g.c(g.node("VertexNormalWS"), e, "N")
    g.c(g.node("CameraVectorWS"), e, "V")
    g.out(e, "MP_EmissiveColor")
    g.finish()


if __name__ == "__main__":
    build()
