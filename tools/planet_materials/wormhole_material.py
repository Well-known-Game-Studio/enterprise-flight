"""Builds the wormhole's two materials (docs/research/wormholes.md), both from unreal/Shaders/Wormhole.ush:

M_Wormhole: a mouth as it would be seen from outside (AWormholeMouth's Lens, a unit sphere LensRadius throat radii
across; stage 1). Each pixel's ray, from the camera's true place about the mouth (RelCam, in throat radii: the sphere
may be drawn shrunk toward the camera, which changes no angle), keeps its impact parameter B = r sin chi. Whether it
went through is B against the throat's radius; how far round the wormhole it swept on its way out to the sky is read
from the tables (Wormhole.h, FWormholeTables: G and H by B in two rows of GHTable, F by sin chi and 1 / r in FTable),
the same arithmetic as the CPU's, which Slonk.Wormhole.Tables holds to a tenth of an arcminute.

M_PP_Wormhole: the view from inside a mouth or the throat (stage 3), a post-process drawn after the temporal upscaler
(lensed images move fast and carry no motion vectors), the camera at proper distance CamL along the wormhole (+ on
mouth A's side, - on B's; inside the cylinder its light runs out of either end), its own direction about the mouths
CamRadial; the ship's hull and bridge, near the camera by depth, kept as drawn. At the camera's true place outside the
mouth it draws what the lens draws: the hand-over between them shows nothing.

In both:
  - This side's sky (mouth A's for mouth A's materials): the sky drawn here (unreal/Shaders/StarField.ush,
    SlonkSkyHome), this side's bright sprites (NearBrightTable) and the worlds about the mouth from NearCube
    (AWormholeMouth's capture from its centre, the ship and its sky left out). The lens, while no near cube is caught,
    looks this side's bent light up on the screen where it comes from instead (the screen behind a translucent lens
    holds the opaque scene alone).
  - The far side's sky, about the other mouth (FarRow0-2: a direction here as there): its sky as it is from there
    (SlonkSky, the galaxy's centre where that mouth sees it, FarCentre, its bulge FarBulge bright, its stars' seed
    FarSeed), its stars, nebulae and planets as the distant-star sprites would draw them from there (BrightTable), and its
    worlds from FarCube (AWormholeMouth's staging area).
  - Each sky is looked up over the pixel's footprint where its light comes from (how fast the direction it leaves in
    turns across the screen); a pixel where two ways meet (the disc's edge, the band at 90 degrees inside the throat)
    holds both in proportion.
  - TestSky 1: the wormhole lab's two test skies instead (Tests/SlonkWormholeLab.cpp, times TestGain), so a frame can be
    compared with the lab's picture of the same view (Lab.Wormhole.Pose).

Run with the editor open and no play session:  python3 tools/planet_materials/wormhole_material.py [lens] [pp]
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

DEFAULT_TEX = "/Engine/EngineResources/DefaultTexture.DefaultTexture"
DEFAULT_CUBE = "/Engine/EngineResources/DefaultTextureCube.DefaultTextureCube"
INCLUDES = ["/Slonk/StarField.ush", "/Slonk/Wormhole.ush"]

# The two ways' skies, for the code below: col1 and col2 from E1, E2 over their footprints fp1, fp2.
SKIES = r"""
float3 col1 = float3(0.0, 0.0, 0.0), col2 = float3(0.0, 0.0, 0.0);
if (w2 < 0.999)
{
    col1 = SlonkWhSideSky(s1, E1, fp1, NearCube, NearCubeSampler, NearCubeOn, NearCubeTexel, NearBrightTable, NearBrightTableSampler, NearBrightCount,
        FarCube, FarCubeSampler, FarCubeOn, FarCubeTexel, BrightTable, BrightTableSampler, BrightCount,
        FarRow0, FarRow1, FarRow2, FarCentre, FarBulge, FarSeed, StarFade, NearStarFade, TestSky, TestGain, NearDebug);
    LENS_SCREEN
}
if (w2 > 0.001)
{
    col2 = SlonkWhSideSky(s2, E2, fp2, NearCube, NearCubeSampler, NearCubeOn, NearCubeTexel, NearBrightTable, NearBrightTableSampler, NearBrightCount,
        FarCube, FarCubeSampler, FarCubeOn, FarCubeTexel, BrightTable, BrightTableSampler, BrightCount,
        FarRow0, FarRow1, FarRow2, FarCentre, FarBulge, FarSeed, StarFade, NearStarFade, TestSky, TestGain, NearDebug);
}
float3 col = lerp(col1, col2, w2);
"""

FRAME = r"""
float cosChi = dot(rd, nh);
float3 perp = rd - cosChi * nh;
float sinChi = length(perp);
float3 t = sinChi > 1.0e-7 ? perp / sinChi : normalize(cross(nh, abs(nh.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0)));
float fpPix = max(length(ddx(rd)), length(ddy(rd)));
float psi1, s1, psi2, s2, w2;
"""

LENS_CODE = r"""
float keep = SC.r * 0.0;   // (the scene colour node, so the material is given that texture)
Opacity = 0.0;
// Drawn without the depth test (its sphere is a proxy, drawn shrunk toward the camera when far, and the camera may be
// inside it): the scene nearer the camera along the pixel's own ray than the mouth's throat (MouthDist, cm from the
// camera, the mouth's true place) is kept as drawn, whichever way the camera looks; what lies further, the mouth draws
// over and bends. (Tested against the sphere, an object inside the sphere behind the mouth hid the lens and stood
// unbent, and one between the shrunk sphere and the mouth was drawn over; by depth along the view, looking away from a
// mouth kept nothing, and its sky was drawn over the ship.)
float3 rdv = normalize(-CamVec);
if (SD / max(dot(rdv, ResolvedView.ViewForward), 1.0e-3) < MouthDist) { return float3(0.0, 0.0, 0.0); }
float3 ro = RelCam;
float r0 = length(ro);
float Rl = LensRadius;
float rc = max(r0, 1.0001);
float3 nh = r0 > 1.0e-6 ? ro / r0 : float3(0.0, 0.0, 1.0);
float3 rd = normalize(-CamVec);
""" + FRAME + r"""
// (The camera outside the mouth on its side: past any cylinder.)
SlonkWhFates(GHTable, GHTableSampler, FTable, FTableSampler, 1.0e9, rc, HalfA, HTailPow, cosChi, sinChi, fpPix, psi1, s1, psi2, s2, w2);
float B = rc * sinChi;
float w = smoothstep(Rl * 0.97, Rl * 0.55, B);
// This side's light eased back to its own toward the rim; how much sky each way's pixel spans where its light comes from.
float3 E1 = normalize(lerp(rd, cos(psi1) * nh + sin(psi1) * t, w));
float3 E2 = cos(psi2) * nh + sin(psi2) * t;
// (And how fast each way's sweep runs across the pixel, unwrapped: where rays wind round the throat many times a pixel,
// their directions repeat while the sky they span is all of it, so the pixel takes its mean.)
float fp1 = max(fpPix, max(max(length(ddx(E1)), length(ddy(E1))), w * max(abs(ddx(psi1)), abs(ddy(psi1)))));
float fp2 = max(fpPix, max(max(length(ddx(E2)), length(ddy(E2))), max(abs(ddx(psi2)), abs(ddy(psi2)))));
""" + SKIES.replace("LENS_SCREEN", r"""// (Without a near cube, this side's light from the screen where it comes from, unless something nearer than the
    // mouth is drawn there.)
    if (TestSky < 0.5 && NearCubeOn < 0.5 && NearDebug < 0.5)
    {
        float4 clip = mul(float4(ResolvedView.TranslatedWorldCameraOrigin + E1 * 1.0e5, 1.0), ResolvedView.TranslatedWorldToClip);
        if (clip.w > 0.0)
        {
            float2 vuv = clip.xy / clip.w * float2(0.5, -0.5) + 0.5;
            float2 m = min(vuv, 1.0 - vuv);
            float onScreen = saturate(min(m.x, m.y) * 40.0);
            float2 buv = ViewportUVToBufferUV(saturate(vuv));
            float nearer = step(CalcSceneDepth(buv) / max(dot(E1, ResolvedView.ViewForward), 1.0e-3), MouthDist);
            col1 = lerp(col1, DecodeSceneColorForMaterialNode(buv), onScreen * (1.0 - nearer));
        }
    }""") + r"""
Opacity = saturate(w * 1.4);
// The sphere is two-sided, so the lens draws with the camera inside it; outside, only its near face.
if (r0 > Rl && dot(WP - Centre, Cam - WP) < 0.0) { Opacity = 0.0; return float3(0.0, 0.0, 0.0); }
return col + keep;
"""

PP_CODE = r"""
float3 rd = normalize(-CamVec);
float3 nh = normalize(CamRadial);
float L = CamL;
float rc = SlonkWhR(L, HalfA, LensM);
""" + FRAME + r"""
SlonkWhFates(GHTable, GHTableSampler, FTable, FTableSampler, L, rc, HalfA, HTailPow, cosChi, sinChi, fpPix, psi1, s1, psi2, s2, w2);
float3 E1 = cos(psi1) * nh + sin(psi1) * t;
float3 E2 = cos(psi2) * nh + sin(psi2) * t;
// (And how fast each way's sweep runs across the pixel, unwrapped: in the band at 90 degrees inside the cylinder the rays
// wind round it many times a pixel, their directions repeating while the sky they span is all of it.)
float fp1 = max(fpPix, max(max(length(ddx(E1)), length(ddy(E1))), max(abs(ddx(psi1)), abs(ddy(psi1)))));
float fp2 = max(fpPix, max(max(length(ddx(E2)), length(ddy(E2))), max(abs(ddx(psi2)), abs(ddy(psi2)))));
// (Inside the cylinder, a pixel whose quad lies across the band at 90 degrees: |cos chi| alike either side of it, so the
// sweeps' rates read 0, while the pixel spans every winding between. Bounded by the sweep over the pixel's own interval of
// cos chi, out to its edge nearer the band (the cylinder's sweep, the length to its far end times tan chi): where the
// interval reaches the band, the sky's mean.)
if (abs(L) <= HalfA)
{
    float dc = max(abs(ddx(cosChi)), abs(ddy(cosChi)));
    float ca = max(abs(cosChi), 1.0e-6), ci = max(ca - dc, 1.0e-6);
    // (Each way by its own length to its end: the first out of A's end, the second out of B's.)
    float winds = sinChi * (1.0 / ci - 1.0 / ca);
    fp1 = max(fp1, (HalfA - L) * winds); fp2 = max(fp2, (HalfA + L) * winds);
}
""" + SKIES.replace("LENS_SCREEN", "") + r"""
// The ship's own hull and bridge, near the camera, stay as drawn.
float hull = 1.0 - smoothstep(HullNear, HullFar, SD);
return lerp(col, SC, hull);
"""

SKY_INPUTS = ["GHTable", "FTable", "BrightTable", "BrightCount", "FarRow0", "FarRow1", "FarRow2", "FarSeed", "FarCentre", "FarBulge", "StarFade", "NearStarFade",
              "TestSky", "TestGain", "NearCube", "NearCubeOn", "NearCubeTexel", "NearBrightTable", "NearBrightCount", "NearDebug",
              "FarCube", "FarCubeOn", "FarCubeTexel", "HalfA", "HTailPow"]
LENS_INPUTS = ["SC", "SD", "Cam", "WP", "Centre", "CamVec", "RelCam", "LensRadius", "MouthDist"] + SKY_INPUTS
PP_INPUTS = ["SC", "SD", "CamVec", "CamRadial", "CamL", "LensM", "HullNear", "HullFar"] + SKY_INPUTS


def wire_sky(g, e):
    """The tables, the two skies' textures and their parameters, shared by both materials (AWormholeMouth sets them on
    both alike)."""
    for name in ("GHTable", "FTable", "BrightTable", "NearBrightTable"):
        t = g.node("TextureObjectParameter", {"ParameterName": name, "Texture": {"refPath": DEFAULT_TEX}, "SamplerType": "SAMPLERTYPE_Color"})
        g.c(t, e, name)
    for name in ("NearCube", "FarCube"):
        cube = g.node("TextureObjectParameter", {"ParameterName": name, "Texture": {"refPath": DEFAULT_CUBE}, "SamplerType": "SAMPLERTYPE_Color"})
        g.c(cube, e, name)
    for name, v in (("BrightCount", 0.0), ("FarSeed", 0.0), ("FarBulge", 1.0), ("StarFade", 1.0), ("NearStarFade", 1.0), ("TestSky", 0.0), ("TestGain", 40.0),
                    ("NearCubeOn", 0.0), ("NearCubeTexel", 0.003), ("NearBrightCount", 0.0), ("NearDebug", 0.0), ("FarCubeOn", 0.0), ("FarCubeTexel", 0.003),
                    ("HalfA", 0.005), ("HTailPow", 1.0)):
        g.c(g.scalar(name, v), e, name)
    for name, v in (("FarRow0", (1.0, 0.0, 0.0)), ("FarRow1", (0.0, 1.0, 0.0)), ("FarRow2", (0.0, 0.0, 1.0)), ("FarCentre", (-0.054878, -0.873438, -0.48387))):
        p = g.vec(name, v)
        g.c(mask(g, p, r=True, gg=True, b=True), e, name)


def lens():
    wipe("M_Wormhole")
    g = G("M_Wormhole", {"ShadingModel": "MSM_Unlit", "BlendMode": "BLEND_Translucent", "TwoSided": True, "bDisableDepthTest": True})
    e = g.custom(LENS_CODE, LENS_INPUTS, "CMOT_Float3", "wormhole lens", extra_outputs=(("Opacity", "CMOT_Float1"),), includes=INCLUDES)
    for pin, src in [("SC", g.node("SceneColor")), ("SD", g.node("SceneDepth")), ("Cam", g.node("CameraPositionWS")),
                     ("WP", g.node("WorldPosition")), ("Centre", g.node("ObjectPositionWS")), ("CamVec", g.node("CameraVectorWS"))]:
        g.c(src, e, pin)
    g.c(g.scalar("LensRadius", 60.0), e, "LensRadius")
    g.c(g.scalar("MouthDist", 0.0), e, "MouthDist")
    rel = g.vec("RelCam", (0.0, 0.0, 10.0))
    g.c(mask(g, rel, r=True, gg=True, b=True), e, "RelCam")
    wire_sky(g, e)
    g.out(e, "MP_EmissiveColor")
    g.out(e, "MP_Opacity", "Opacity")
    g.finish()


def pp():
    wipe("M_PP_Wormhole")
    # After the temporal upscaler: lensed images move fast and carry no motion vectors.
    g = G("M_PP_Wormhole", {"MaterialDomain": "MD_PostProcess", "BlendableLocation": "BL_SceneColorBeforeBloom", "BlendablePriority": 1})
    e = g.custom(PP_CODE, PP_INPUTS, "CMOT_Float3", "wormhole from inside", includes=INCLUDES)
    sc = g.node("SceneTexture", {"SceneTextureId": "PPI_PostProcessInput0"})
    sd = g.node("SceneTexture", {"SceneTextureId": "PPI_SceneDepth"})
    g.c(mask(g, sc, r=True, gg=True, b=True), e, "SC")
    g.c(mask(g, sd, r=True), e, "SD")
    g.c(g.node("CameraVectorWS"), e, "CamVec")
    for name, v in (("CamL", 0.0), ("LensM", 0.05 / 1.429527), ("HullNear", 150000.0), ("HullFar", 400000.0)):
        g.c(g.scalar(name, v), e, name)
    rad = g.vec("CamRadial", (0.0, 0.0, 1.0))
    g.c(mask(g, rad, r=True, gg=True, b=True), e, "CamRadial")
    wire_sky(g, e)
    g.out(e, "MP_EmissiveColor")
    g.finish()


if __name__ == "__main__":
    which = sys.argv[1:] or ["lens", "pp"]
    if "lens" in which: lens()
    if "pp" in which: pp()
