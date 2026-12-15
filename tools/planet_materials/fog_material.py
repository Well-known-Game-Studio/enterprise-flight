"""Builds M_PP_Fog: the fog and the veil about the camera (unreal/Source/Slonk/Fog.h has the model and the contract), a
post-process drawn over the scene before depth of field, from unreal/Shaders/Fog.ush.

Each pixel's ray, from the camera to the scene's depth (the sky's held to 300 km), is passed through the two layers over
the sea-level sphere (the fog and the veil, each even up to near its top and thinning to nothing across it), round the
world's curve; what they take of the scene is put back as their own light: the sun at the camera through the air (the
sky atmosphere's SkyAtmosphereLightIlluminance there), a share of it thrown forward about the sun, and the clear sky's own
light about the camera (its sky view looked up overhead, and four ways at 20 and 3 degrees up), their glow, and a
lightning flash's light on the cloud's base about it and on the veil near it. Under a deck world's deck its deep air first
(SlonkDeckHaze: DeckAirTau, DeckAirH, DeckHazeLight), lit by the deck's diffuse light; from inside the deck's cloud too,
through what of it lies under the camera (DeckBelowTau).

Run with the editor open and no play session:  python3 tools/planet_materials/fog_material.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

INCLUDES = ["/Slonk/Fog.ush"]

# The sky's mean radiance about the camera from the sky atmosphere's sky view (as the sky is drawn from here): overhead,
# and four ways round at 20 and at 3 degrees up.
CODE = r"""
float3 U = normalize(Up);
float3 E = normalize(cross(U, abs(U.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0)));
float3 N = cross(U, E);
float3 Sky = MaterialExpressionSkyAtmosphereViewLuminance(Parameters, U);
[unroll]
for (int K = 0; K < 4; ++K)
{
    float A = K * 1.5707963;
    float3 H = cos(A) * E + sin(A) * N;
    Sky += MaterialExpressionSkyAtmosphereViewLuminance(Parameters, normalize(H + U * 0.364));
    Sky += MaterialExpressionSkyAtmosphereViewLuminance(Parameters, normalize(H + U * 0.052));
}
Sky /= 9.0;
return SlonkFogPP(SC, SD, -CamVec, View.ViewForward, Up, Alt, Radius, Start, Fade, FogExt, FogTop, FogSoft, VeilExt, VeilTop, VeilSoft,
    VeilReach, FogColor, VeilColor, SunE, SunDir, Sky, Shade, DeckTint, Glint, Glow, CamLocal, LocalX, LocalY, LocalZ,
    CloudBase, GlowPos, GlowLum, GlowReach, DeckAirTau, DeckAirH, DeckHazeLight, DeckBelowTau);
"""

SCALARS = (("Alt", 2.0), ("Radius", 6.371e6), ("Start", 0.0), ("Fade", 0.0),
           ("FogExt", 0.0), ("FogTop", 0.0), ("FogSoft", 10.0),
           ("VeilExt", 0.0), ("VeilTop", 0.0), ("VeilSoft", 200.0), ("VeilReach", 6.0e4),
           ("Shade", 0.0), ("Glint", 0.0), ("CloudBase", 2000.0), ("GlowReach", 2000.0), ("DeckAirH", 16000.0),
           ("DeckBelowTau", 0.0))
VECTORS = (("Up", (0.0, 0.0, 1.0)), ("FogColor", (1.0, 1.0, 1.0)), ("VeilColor", (1.0, 1.0, 1.0)), ("Glow", (0.0, 0.0, 0.0)), ("DeckTint", (1.0, 1.0, 1.0)),
           ("CamLocal", (0.0, 0.0, 6.371e6)), ("LocalX", (1.0, 0.0, 0.0)), ("LocalY", (0.0, 1.0, 0.0)), ("LocalZ", (0.0, 0.0, 1.0)),
           ("GlowPos", (0.0, 0.0, 2000.0)), ("GlowLum", (0.0, 0.0, 0.0)), ("DeckAirTau", (0.0, 0.0, 0.0)), ("DeckHazeLight", (0.0, 0.0, 0.0)))
INPUTS = ["SC", "SD", "CamVec", "SunE", "SunDir"] + [n for n, _ in SCALARS] + [n for n, _ in VECTORS]


def build():
    wipe("M_PP_Fog")
    g = G("M_PP_Fog", {"MaterialDomain": "MD_PostProcess", "BlendableLocation": "BL_SceneColorBeforeDOF", "BlendablePriority": 0})
    e = g.custom(CODE, INPUTS, "CMOT_Float3", "fog and veil", includes=INCLUDES)
    sc = g.node("SceneTexture", {"SceneTextureId": "PPI_PostProcessInput0"})
    sd = g.node("SceneTexture", {"SceneTextureId": "PPI_SceneDepth"})
    g.c(mask(g, sc, r=True, gg=True, b=True), e, "SC")
    g.c(mask(g, sd, r=True), e, "SD")
    g.c(g.node("CameraVectorWS"), e, "CamVec")
    for name, v in SCALARS:
        g.c(g.scalar(name, v), e, name)
    for name, v in VECTORS:
        g.c(mask(g, g.vec(name, v), r=True, gg=True, b=True), e, name)
    # The sun's light through the air at the camera.
    sun = g.node("SkyAtmosphereLightIlluminance")
    g.c(g.node("CameraPositionWS"), sun, "World Position")
    g.c(sun, e, "SunE")
    g.c(g.node("SkyAtmosphereLightDirection"), e, "SunDir")
    g.out(e, "MP_EmissiveColor")
    g.finish()


if __name__ == "__main__":
    build()
