"""Builds the two materials of a seam in the old road (unreal/Source/Slonk/LostBoat.h, ALostBoat), the place one of the ship's
own boats comes back through:

M_Seam, a slit of light standing in space, on a plane that keeps its face to the camera. Open 0..1 (how far it is open),
Flash 0..1, Gone 0..1, Seed.

M_SeamWave, what it throws out when it opens, on a sphere that grows from it. Wave 0..1 (how much is left of it), Seed.

Both only call unreal/Shaders/Seam.ush, are unlit and added to what is behind them; Radiance is what white is worth.

Run with the editor open and no play session:  python3 tools/planet_materials/seam_material.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

PROPS = {"ShadingModel": "MSM_Unlit", "BlendMode": "BLEND_Additive", "TwoSided": True}


def seam():
    wipe("M_Seam")
    g = G("M_Seam", PROPS)
    scalars = (("Seed", 1.0), ("Open", 0.1), ("Flash", 0.0), ("Gone", 0.0), ("Radiance", 7.0))
    e = g.custom("return SlonkSeam(UV, Time, frac(Seed * 0.137) * 60.0, Open, Flash, Gone) * Radiance;", ["UV", "Time"] + [n for n, _ in scalars], "CMOT_Float3", "a seam in the old road", includes=["/Slonk/Seam.ush"])
    g.c(g.texcoord(0), e, "UV"); g.c(g.node("Time"), e, "Time")
    for n, v in scalars:
        g.c(g.scalar(n, v), e, n)
    g.out(e, "MP_EmissiveColor")
    g.finish()


def wave():
    wipe("M_SeamWave")
    g = G("M_SeamWave", PROPS)
    scalars = (("Seed", 1.0), ("Wave", 1.0), ("Radiance", 7.0))
    e = g.custom("return SlonkSeamWave(normalize(N), normalize(V), normalize(X), Time, frac(Seed * 0.137) * 60.0, Wave) * Radiance;", ["N", "V", "X", "Time"] + [n for n, _ in scalars], "CMOT_Float3", "the wave from a seam", includes=["/Slonk/Seam.ush"])
    g.c(g.node("VertexNormalWS"), e, "N"); g.c(g.node("CameraVectorWS"), e, "V")
    g.c(g.sub(g.node("WorldPosition"), g.node("ObjectPositionWS")), e, "X"); g.c(g.node("Time"), e, "Time")
    for n, v in scalars:
        g.c(g.scalar(n, v), e, n)
    g.out(e, "MP_EmissiveColor")
    g.finish()


if __name__ == "__main__":
    seam()
    wave()
