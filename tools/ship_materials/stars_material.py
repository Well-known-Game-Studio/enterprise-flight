"""Builds M_Stars, the ship's star sphere: the sky by direction (unreal/Shaders/StarField.ush, SlonkSkyHome: four layers of
stars, uniform over the sky and crowding toward the galaxy's plane, and the Milky Way where it lies in the real sky),
each star a point spread over the pixel it falls in; times a Fade scalar the game mode drives from daylight, so the
stars dim into a daylit sky instead of switching off.

The sphere is opaque and stands behind everything, and the engine draws its atmosphere only where nothing does: so it is
flagged as the sky, and draws the air itself (SkyAtmosphereViewLuminance), over its stars. Without that a world seen from
space has no rim: its ground ends at black sky.

STAR_FN is the same sky for M_PP_Warp, which makes it up outside the frame: it sets scol from the direction d, given the
pixel's angular size in StarFootprint. Builders that use it add STAR_INCLUDES to their custom node.

Run with the editor open and no play session:  python3 tools/ship_materials/stars_material.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

STAR_INCLUDES = ["/Slonk/StarField.ush"]

STAR_FN = """
float3 scol = SlonkSkyHome(d, StarFootprint);
"""

CODE = """float3 d = normalize(-CamVec);
float StarFootprint = max(length(ddx(d)), length(ddy(d)));
""" + STAR_FN + "return scol * Fade;"


def build():
    wipe("M_Stars")
    g = G("M_Stars", {"ShadingModel": "MSM_Unlit", "BlendMode": "BLEND_Opaque", "TwoSided": True, "bIsSky": True})
    e = g.custom(CODE, ["CamVec", "Fade"], "CMOT_Float3", "the sky by direction, faded by daylight", includes=STAR_INCLUDES)
    g.c(g.node("CameraVectorWS"), e, "CamVec")
    g.c(g.scalar("Fade", 1.0), e, "Fade")
    g.out(g.add_(e, g.node("SkyAtmosphereViewLuminance")), "MP_EmissiveColor")
    g.finish()


if __name__ == "__main__":
    build()
