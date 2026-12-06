"""Builds M_Wormhole: a wormhole's mouth as it would be seen from outside (AWormholeMouth's Lens, a unit sphere LensRadius
throat radii across; docs/research/wormholes.md, stage 1).

Each pixel's ray, from the camera's true place about the mouth (RelCam, in throat radii: the sphere may be drawn shrunk
toward the camera, which changes no angle), keeps its impact parameter B = r sin chi. Whether it went through is B
against the throat's radius; how far round the wormhole it swept on its way out to the sky is read from the tables
(Wormhole.h, FWormholeTables: G and H by B in two rows of GHTable, F by sin chi and 1 / r in FTable), F, G - F or H - F:
the same arithmetic as the CPU's, which Slonk.Wormhole.Tables holds to a tenth of an arcminute. The sky point it came
from lies that far round from the camera's own direction about the mouth, in the plane of that direction and the ray.
  - This side's light, bent, is looked up on the screen where it comes from (what is behind: the star sphere, the
    sprites, the planets) while no near cube is caught, unless something nearer than the mouth is drawn there; else, and
    off the screen, the sky itself
    (unreal/Shaders/StarField.ush, SlonkSkyHome), this side's bright sprites (NearBrightTable) and the bodies about the
    mouth from NearCube (AWormholeMouth's capture from its centre, the ship and its sky left out).
  - The far side's sky is drawn here, about the other mouth (FarRow0-2: a direction here as there): the sky as it is from
    there (StarField.ush's SlonkSky, the galaxy's centre where the far mouth sees it, FarCentre, its bulge FarBulge
    bright, and the stars' seed FarSeed, 0 within a thousand light-years: the same stars), and the far stars, nebulae and
    planets as the distant-star sprites would draw them from the far mouth (M_StarGlow's far look without its rays), from
    BrightTable: three texels each, BrightCount of them; and the worlds about the far mouth from FarCube, AWormholeMouth's
    staging area (set out about this mouth in their own looks, lit by their own star, seen only by its capture).
  - Each sky is looked up over the pixel's footprint where the light comes from (how fast the direction it leaves in
    turns across the screen): a far sky squeezed into the disc shows the stars' mean light, not a few of them. A pixel
    on the disc's edge holds both skies in proportion to how much of it lies within B < 1.
  - TestSky 1: the wormhole lab's two procedural skies instead (Tests/SlonkWormholeLab.cpp, times TestGain), so a frame
    can be compared with the lab's picture of the same view (Lab.Wormhole.Pose).
The bending fades out toward the sphere's rim as the black hole's does.

Run with the editor open and no play session:  python3 tools/planet_materials/wormhole_material.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

NAME = "M_Wormhole"
DEFAULT_TEX = "/Engine/EngineResources/DefaultTexture.DefaultTexture"
DEFAULT_CUBE = "/Engine/EngineResources/DefaultTextureCube.DefaultTextureCube"

FUNCS = r"""
return 0.0;
}
#ifndef SLONK_WH_FUNCS
#define SLONK_WH_FUNCS
// A table's texel coordinate of u in [0, 1] over n texels, their centres at the ends (as FWormholeTables interpolates).
float SlonkWhTexU(float u, float n) { return (saturate(u) * (n - 1.0) + 0.5) / n; }
// G, through the throat, by 1 - B (log-spaced to 1e-7 from the throat).
float SlonkWhG(Texture2D T, SamplerState S, float oneMinusB)
{
    float u = 1.0 - log(max(oneMinusB, 1.0e-12)) / -16.11809565;
    return Texture2DSampleLevel(T, S, float2(SlonkWhTexU(u, 1024.0), 0.25), 0).r;
}
// H, turned back, by B - 1 (log-spaced from 1e-7 to 80); past the table what is left of the bending falls as 1 / B.
float SlonkWhH(Texture2D T, SamplerState S, float bMinusOne, float b)
{
    if (b > 81.0)
    {
        float last = Texture2DSampleLevel(T, S, float2(SlonkWhTexU(1.0, 1024.0), 0.75), 0).r;
        return 3.14159265 + (last - 3.14159265) * 81.0 / b;
    }
    float u = (log(max(bMinusOne, 1.0e-12)) + 16.11809565) / (4.38202663 + 16.11809565);
    return Texture2DSampleLevel(T, S, float2(SlonkWhTexU(u, 1024.0), 0.75), 0).r;
}
// F, from the camera out, by sin chi (as sin(u pi / 2)) and 1 / r (as 1 - 0.999 (1 - u)^2).
float SlonkWhF(Texture2D T, SamplerState S, float sigma, float zeta)
{
    float us = asin(saturate(sigma)) / 1.57079633;
    float uz = 1.0 - sqrt(max(0.0, (1.0 - clamp(zeta, 0.001, 1.0)) / 0.999));
    return Texture2DSampleLevel(T, S, float2(SlonkWhTexU(us, 64.0), SlonkWhTexU(uz, 64.0)), 0).r;
}
// The far stars, nebulae and planets as the distant-star sprites draw them (M_StarGlow's far look, without its rays):
// a limb-darkened disc, and a halo out to the glow's radius.
float3 SlonkWhBright(Texture2D T, SamplerState S, float3 d, float count)
{
    float3 col = float3(0.0, 0.0, 0.0);
    [loop] for (int i = 0; i < 64; ++i)
    {
        if ((float)i >= count) { break; }
        float x0 = ((float)i + 0.5) / 64.0;
        float4 a = Texture2DSampleLevel(T, S, float2(x0, 0.5 / 3.0), 0);
        float4 b = Texture2DSampleLevel(T, S, float2(x0, 1.5 / 3.0), 0);
        float ang = 2.0 * asin(saturate(length(d - a.xyz) * 0.5));
        float disc = a.w, glow = b.w;
        if (ang >= glow) { continue; }
        if (ang < disc)
        {
            float k = ang / max(disc, 1.0e-9);
            float mu = sqrt(saturate(1.0 - k * k));
            col += b.rgb * (1.0 - 0.6 * (1.0 - mu));
        }
        else
        {
            float4 c = Texture2DSampleLevel(T, S, float2(x0, 2.5 / 3.0), 0);
            float x = saturate((ang - disc) / max(glow - disc, 1.0e-9));
            float halo = pow(1.0 - x, 3.0) * (0.35 + 0.65 * exp(-x * c.w * 2.0));
            col += c.rgb * halo;
        }
    }
    return col;
}
// The wormhole lab's test skies (Tests/SlonkWormholeLab.cpp, SkyA and SkyB), to compare a frame with its pictures.
float SlonkWhFromLine(float v, float s) { float f = fmod(abs(v), s); return min(f, s - f); }
float3 SlonkWhSkyStar(float3 d, float3 dir, float3 c, float rad, float3 col)
{
    float a = acos(clamp(dot(d, normalize(dir)), -1.0, 1.0)) / 0.01745329252;
    if (a < rad) { return c * 0.0 + col; }
    if (a < 3.0 * rad) { return c + col * (0.15 * (3.0 * rad - a) / (2.0 * rad)); }
    return c;
}
float3 SlonkWhSkyA(float3 d)
{
    const float deg = 0.01745329252;
    float lat = asin(clamp(d.z, -1.0, 1.0)), lon = atan2(d.y, d.x);
    float3 c = lerp(float3(0.01, 0.015, 0.06), float3(0.04, 0.07, 0.2), saturate(0.5 + 0.5 * d.z));
    float w = 0.22 * deg;
    if (SlonkWhFromLine(lat, 15.0 * deg) < w || SlonkWhFromLine(lon, 15.0 * deg) * cos(lat) < w) { c = lerp(c, float3(0.3, 0.45, 0.8), 0.8); }
    if (abs(lat) < 0.35 * deg) { c = float3(0.9, 0.7, 0.15); }
    if (abs(lon) * cos(lat) < 0.35 * deg) { c = float3(0.85, 0.12, 0.1); }
    c = SlonkWhSkyStar(d, float3(1.0, 0.0, 0.0), c, 0.7, float3(4.0, 4.0, 4.0));
    c = SlonkWhSkyStar(d, float3(0.9, 0.35, 0.25), c, 0.5, float3(3.0, 1.2, 0.4));
    c = SlonkWhSkyStar(d, float3(0.85, -0.4, -0.3), c, 0.5, float3(0.6, 1.4, 3.0));
    c = SlonkWhSkyStar(d, float3(-0.2, 0.7, 0.68), c, 0.6, float3(2.0, 2.0, 0.6));
    return c;
}
float3 SlonkWhSkyB(float3 d)
{
    const float deg = 0.01745329252;
    float lat = asin(clamp(d.z, -1.0, 1.0)), lon = atan2(d.y, d.x);
    int ci = (int)floor(lat / (10.0 * deg)) + (int)floor(lon / (10.0 * deg));
    float3 c = (ci & 1) ? float3(0.35, 0.12, 0.03) : float3(0.75, 0.38, 0.08);
    c = lerp(c, float3(0.95, 0.85, 0.6), saturate(0.15 + 0.1 * d.z));
    float3 p = normalize(float3(1.0, 0.0, 0.1));
    float3 u = normalize(cross(float3(0.0, 0.0, 1.0), p));
    float3 v = cross(p, u);
    float along = dot(d, p);
    if (along > 0.0)
    {
        float x = dot(d, u) / along / deg, y = dot(d, v) / along / deg;
        float ring = sqrt(x * x + (y / 0.32) * (y / 0.32));
        bool bRing = ring > 8.0 && ring < 12.5 && !(ring < 10.0 && ring > 9.4);
        float disc = sqrt(x * x + y * y);
        if (bRing && (y < 0.0 || disc > 6.0)) { return float3(0.85, 0.8, 0.65) * (0.6 + 0.4 * (ring - 8.0) / 4.5); }
        if (disc < 6.0)
        {
            float lit = 0.35 + 0.65 * saturate(0.5 + 0.5 * (x / 6.0 * 0.6 + y / 6.0 * 0.8));
            float band = 0.85 + 0.15 * sin(y * 1.7);
            return float3(0.95, 0.8, 0.5) * (lit * band);
        }
    }
    return c;
}
float SlonkWhFuncsEnd1(FMaterialPixelParameters Parameters)
{
#else
float SlonkWhFuncsEnd2(FMaterialPixelParameters Parameters)
{
#endif
    return 0.0;
"""

CODE = r"""
float keep = (SC.r + SD) * 0.0;   // (the scene colour and depth nodes, so the material is given those textures)
Opacity = 0.0;
float3 ro = RelCam;
float r0 = length(ro);
float Rl = LensRadius;
float rc = max(r0, 1.0001);
float3 nh = r0 > 1.0e-6 ? ro / r0 : float3(0.0, 0.0, 1.0);
float3 rd = normalize(-CamVec);
float cosChi = dot(rd, nh);
float3 perp = rd - cosChi * nh;
float sinChi = length(perp);
float3 t = sinChi > 1.0e-7 ? perp / sinChi : normalize(cross(nh, abs(nh.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0)));
float zeta = 1.0 / rc;
float B = rc * sinChi;
float Fo = SlonkWhF(FTable, FTableSampler, sinChi, zeta);
// Both fates, each as though it were the ray's: through the throat, and on this side (out, or turned back). Near the
// disc's edge a pixel holds some of each, in proportion to how much of it lies within B < 1.
float psiT = SlonkWhG(GHTable, GHTableSampler, max(1.0 - B, 1.0e-7)) - Fo;
float psiN = cosChi < 0.0 ? SlonkWhH(GHTable, GHTableSampler, max(B - 1.0, 1.0e-7), max(B, 1.0 + 1.0e-7)) - Fo : Fo;
float3 ET = cos(psiT) * nh + sin(psiT) * t;
float3 EN = cos(psiN) * nh + sin(psiN) * t;
float w = smoothstep(Rl * 0.97, Rl * 0.55, B);
float3 dirNear = normalize(lerp(rd, EN, w));
float3 dFar = float3(dot(FarRow0, ET), dot(FarRow1, ET), dot(FarRow2, ET));
// How much sky a pixel spans, here and where its light comes from: the lens's stretching taken from how fast the
// direction it leaves in turns across the screen (a far sky squeezed into the disc spans much: the star field's mean).
float fpPix = max(length(ddx(rd)), length(ddy(rd)));
float fpNear = max(fpPix, max(length(ddx(dirNear)), length(ddy(dirNear))));
float fpFar = max(fpPix, max(length(ddx(dFar)), length(ddy(dFar))));
float through = cosChi < 0.0 ? saturate(0.5 + (1.0 - B) / max(rc * abs(cosChi) * fpPix, 1.0e-7)) : 0.0;
float3 colN = float3(0.0, 0.0, 0.0), colF = float3(0.0, 0.0, 0.0);
if (TestSky > 0.5)
{
    colN = SlonkWhSkyA(EN) * TestGain;
    colF = SlonkWhSkyB(dFar) * TestGain;
}
else
{
    if (through < 0.999)
    {
        // This side's sky: where the ray leaves for, eased back to its own toward the rim; on the screen if it is there
        // and nothing nearer than the mouth is, else the sky itself.
        // (The sky drawn here, sharp: the stars, the Milky Way, this side's bright sprites; the bodies about the mouth from
        // the near cube, caught from its centre with the ship and its sky left out.)
        float3 sky = SlonkSkyHome(dirNear, fpNear) * StarFade + SlonkWhBright(NearBrightTable, NearBrightTableSampler, dirNear, NearBrightCount);
        float lod = log2(max(fpNear / max(NearCubeTexel, 1.0e-6), 1.0));
        float3 bodies = NearCubeOn * TextureCubeSampleLevel(NearCube, NearCubeSampler, dirNear, lod).rgb;
        float3 field = (NearDebug > 0.5 && NearDebug < 1.5 ? float3(0.0, 0.0, 0.0) : sky) + (NearDebug > 1.5 ? float3(0.0, 0.0, 0.0) : bodies);
        colN = field;
        float4 clip = mul(float4(ResolvedView.TranslatedWorldCameraOrigin + dirNear * 1.0e5, 1.0), ResolvedView.TranslatedWorldToClip);
        if (clip.w > 0.0)
        {
            float2 vuv = clip.xy / clip.w * float2(0.5, -0.5) + 0.5;
            float2 m = min(vuv, 1.0 - vuv);
            float onScreen = saturate(min(m.x, m.y) * 40.0);
            float2 buv = ViewportUVToBufferUV(saturate(vuv));
            float mouthDepth = dot(Centre - Cam, ResolvedView.ViewForward);
            float nearer = step(CalcSceneDepth(buv), mouthDepth * 0.98);
            // (While the near cube is caught, it is used everywhere: the screen behind a translucent lens holds the opaque
            // scene alone, without clouds, atmospheres, glows or nebulae, and the cube sees from the mouth, nearer where
            // bent light leaves from than the camera.)
            colN = lerp(field, DecodeSceneColorForMaterialNode(buv), onScreen * (1.0 - nearer) * (1.0 - NearCubeOn) * (NearDebug > 0.5 ? 0.0 : 1.0));
        }
    }
    if (through > 0.001)
    {
        // The far side's sky, about the other mouth, the galaxy seen from there.
        // (And the worlds about the far mouth, from the staging area's cube: AWormholeMouth sets them out about this mouth,
        // in their own looks and lit by their own star.)
        float lodF = log2(max(fpFar / max(FarCubeTexel, 1.0e-6), 1.0));
        colF = SlonkSky(dFar, fpFar, SlonkSkyHomePole, FarCentre, FarBulge, FarSeed) * StarFade + SlonkWhBright(BrightTable, BrightTableSampler, dFar, BrightCount)
             + FarCubeOn * TextureCubeSampleLevel(FarCube, FarCubeSampler, dFar, lodF).rgb;
    }
}
float3 col = lerp(colN, colF, through);
Opacity = saturate(w * 1.4);
// The sphere is two-sided, so the lens draws with the camera inside it; outside, only its near face.
if (r0 > Rl && dot(WP - Centre, Cam - WP) < 0.0) { Opacity = 0.0; return float3(0.0, 0.0, 0.0); }
return col + keep;
"""

INPUTS = ["Fn", "SC", "SD", "Cam", "WP", "Centre", "CamVec", "RelCam", "LensRadius", "GHTable", "FTable", "BrightTable", "BrightCount",
          "FarRow0", "FarRow1", "FarRow2", "FarSeed", "FarCentre", "FarBulge", "StarFade", "TestSky", "TestGain",
          "NearCube", "NearCubeOn", "NearCubeTexel", "NearBrightTable", "NearBrightCount", "NearDebug", "FarCube", "FarCubeOn", "FarCubeTexel"]


def build():
    wipe(NAME)
    g = G(NAME, {"ShadingModel": "MSM_Unlit", "BlendMode": "BLEND_Translucent", "TwoSided": True})
    fn = g.custom(FUNCS, [], "CMOT_Float1", "wormhole functions")
    e = g.custom(CODE, INPUTS, "CMOT_Float3", "wormhole lens", extra_outputs=(("Opacity", "CMOT_Float1"),), includes=["/Slonk/StarField.ush"])
    g.c(fn, e, "Fn")
    for pin, src in [("SC", g.node("SceneColor")), ("SD", g.node("SceneDepth")), ("Cam", g.node("CameraPositionWS")),
                     ("WP", g.node("WorldPosition")), ("Centre", g.node("ObjectPositionWS")), ("CamVec", g.node("CameraVectorWS"))]:
        g.c(src, e, pin)
    for name in ("GHTable", "FTable", "BrightTable", "NearBrightTable"):
        t = g.node("TextureObjectParameter", {"ParameterName": name, "Texture": {"refPath": DEFAULT_TEX}, "SamplerType": "SAMPLERTYPE_Color"})
        g.c(t, e, name)
    for name in ("NearCube", "FarCube"):
        cube = g.node("TextureObjectParameter", {"ParameterName": name, "Texture": {"refPath": DEFAULT_CUBE}, "SamplerType": "SAMPLERTYPE_Color"})
        g.c(cube, e, name)
    for name, v in (("LensRadius", 60.0), ("BrightCount", 0.0), ("FarSeed", 0.0), ("FarBulge", 1.0), ("StarFade", 1.0), ("TestSky", 0.0), ("TestGain", 40.0),
                    ("NearCubeOn", 0.0), ("NearCubeTexel", 0.003), ("NearBrightCount", 0.0), ("NearDebug", 0.0), ("FarCubeOn", 0.0), ("FarCubeTexel", 0.003)):
        g.c(g.scalar(name, v), e, name)
    for name, v in (("RelCam", (0.0, 0.0, 10.0)), ("FarRow0", (1.0, 0.0, 0.0)), ("FarRow1", (0.0, 1.0, 0.0)), ("FarRow2", (0.0, 0.0, 1.0)),
                    ("FarCentre", (-0.054878, -0.873438, -0.48387))):
        p = g.vec(name, v)
        g.c(mask(g, p, r=True, gg=True, b=True), e, name)
    g.out(e, "MP_EmissiveColor")
    g.out(e, "MP_Opacity", "Opacity")
    g.finish()


if __name__ == "__main__":
    build()
