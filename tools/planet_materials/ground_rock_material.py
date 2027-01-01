"""Builds M_GroundRock, the material of the rocks on the worlds' ground (GroundRocks.h, placed by TerrainScatter.h).

The rock meshes fill a unit box and are sized per instance, so the material lays the terrain's cliff texture set
triplanar in the rock's own frame in centimetres of rock (the unit-box position times the instance's size), the
same density on a pebble as on a boulder, offset per rock by its seed. Per-instance custom data, written by
SlonkScatter::ScatterChunk:
    0-2 tint (the terrain's rock colour where the rock lies: MountainColor, warmed in a canyon, varied per rock)
    3   snow cover (the ground's ice): white on the faces that look up
    4   seed
    5-7 size in metres along the mesh's x, y and z
    8   the canyon-wall bed the rock fell from (-1 for none), coloured with the terrain material's own hash so the
        two agree on the GPU
    9   how much of the bed's colour it wears
    10  the longest edge of a chunk that carries it, cm (SlonkScatter::CarriedEdge): it fades in over FadeInSec
        (slonk.Scatter.FadeInSec) from when its chunk was first drawn (ShownAt, its set's custom primitive data 0, on the
        hour's clock) if the chunk drawn there before was longer than that (FromEdge, its data 1) and so had none of it:
        a rock a finer chunk brings, or any where nothing was drawn, fades in; one carried on does not. Dithered as the
        plants are (M_Foliage), so the material is masked; a rock not fading is kept whole. The age is told within half an
        hour either way, so the terrain sets FromEdge to 0 again once the fade is done.
The normal is perturbed in the scaled rock frame and handed to an Instance to World transform divided by the scale, so
it comes out right on a squashed slab. (Instance, not Local: in a pixel shader Local to World is the whole instanced
set's transform, which knows nothing of how each rock is turned, and every rock and landmark was lit as if it lay
square to the planet's own axes.) IceColor is set per planet by the terrain component.

Run with the editor open and no play session:  python3 tools/planet_materials/ground_rock_material.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

NAME = "M_GroundRock"
TEX_FOLDER = "/Game/Slonk/Terrain"

CODE = r"""
float3 sz = max(float3(SX, SY, SZ), 0.01);
// Centimetres of rock in the rock's own frame (the unit box is a metre across at scale 1), shifted per rock.
float3 p = LP * sz + Seed * float3(371.0, 113.0, 257.0);
// The mesh normal in that scaled frame: the inverse transpose of a diagonal scale.
float3 n = normalize(LN / sz);
float3 w = pow(abs(n), 4.0); w /= (w.x + w.y + w.z);
// Layer is a bed index on canyon walls. Else negative codes identify the surface finish.
float impactR = 1.0 - step(0.5, abs(Layer + 2.0));
float basaltR = 1.0 - step(0.5, abs(Layer + 3.0));
float iceR = 1.0 - step(0.5, abs(Layer + 4.0));
float washR = 1.0 - step(0.5, abs(Layer + 5.0));
float bedsR = max(step(0.0, Layer), 1.0 - step(0.5, abs(Layer + 6.0)));
// Break up the long straight seams of a cliff sample on detached blocks.
// Keep the relief in physical units and reduce vein width on small chips.
float span = max(sz.x, max(sz.y, sz.z));
float tile = lerp(28.0, 148.0, smoothstep(0.0, 1.55, span)) * (0.81 + 0.38 * Seed);
tile *= 1.0 - 0.42 * impactR - 0.22 * basaltR;
float3 phaseR = p.yzx * (11.0 / tile) + Seed * 23.0;
p += tile * (0.027 * sin(phaseR + 0.7 * sin(phaseR.zxy * 2.34)) + 0.007 * sin(phaseR.zxy * 4.3));
float2 uvX = p.zy / tile, uvY = p.xz / tile, uvZ = p.xy / tile;
float4 cX = Texture2DSample(CliffBC, CliffBCSampler, uvX), cY = Texture2DSample(CliffBC, CliffBCSampler, uvY), cZ = Texture2DSample(CliffBC, CliffBCSampler, uvZ);
float4 nX = Texture2DSample(CliffNR, CliffNRSampler, uvX), nY = Texture2DSample(CliffNR, CliffNRSampler, uvY), nZ = Texture2DSample(CliffNR, CliffNRSampler, uvZ);
float3 bc = cX.rgb * w.x + cY.rgb * w.y + cZ.rgb * w.z;
float4 nr = nX * w.x + nY * w.y + nZ * w.z;
// Whiteout blend of the three tangent-space normals (+Y is +V as Blender bakes them, as on the terrain).
float3 tX = float3(nX.rg * 2.0 - 1.0, 0.0); tX.y = -tX.y; tX.z = sqrt(saturate(1.0 - dot(tX.xy, tX.xy)));
float3 tY = float3(nY.rg * 2.0 - 1.0, 0.0); tY.y = -tY.y; tY.z = sqrt(saturate(1.0 - dot(tY.xy, tY.xy)));
float3 tZ = float3(nZ.rg * 2.0 - 1.0, 0.0); tZ.y = -tZ.y; tZ.z = sqrt(saturate(1.0 - dot(tZ.xy, tZ.xy)));
tX = float3(tX.xy + n.zy, abs(tX.z) * n.x);
tY = float3(tY.xy + n.xz, abs(tY.z) * n.y);
tZ = float3(tZ.xy + n.xy, abs(tZ.z) * n.z);
float3 nl = normalize(tX.zyx * w.x + tY.xzy * w.y + tZ.xyz * w.z);
// The texture only modulates: the tint carries the colour, the set's own mean (its last mip) divided out.
float3 mean = max(Texture2DSampleLevel(CliffBC, CliffBCSampler, float2(0.5, 0.5), 11.0).rgb, 0.02);
float3 detail = clamp(bc / mean, 0.46, 1.60);
float3 grit = Texture2DSample(CliffBC, CliffBCSampler, uvX.yx * 4.7 + Seed).rgb * w.x
            + Texture2DSample(CliffBC, CliffBCSampler, uvY.yx * 4.7 + Seed).rgb * w.y
            + Texture2DSample(CliffBC, CliffBCSampler, uvZ.yx * 4.7 + Seed).rgb * w.z;
detail = lerp(detail, clamp(grit / mean, 0.42, 1.75), 0.48 + 0.28 * impactR + 0.20 * basaltR);
detail = lerp(detail, 1.0, 0.44 * washR + 0.47 * iceR + 0.18 * impactR);
detail *= 1.0 - 0.34 * basaltR * smoothstep(0.15, 0.58, 1.0 - nr.b);
float stratum = (p.z + 0.095 * p.x + 0.043 * p.y) * (0.24 + Seed * 0.14);
float bandR = (1.0 - smoothstep(0.38, 1.4, fwidth(stratum))) * (1.0 - abs(n.z));
detail *= 1.0 + 0.16 * bedsR * bandR * sin(stratum + 1.4 * sin(stratum * 0.34));
float foot = smoothstep(-36.0, 5.0, LP.z);
detail *= lerp(0.72, 1.0, foot);
float3 col = Tint;
// A rock off a canyon wall is a piece of a bed above it, coloured as the terrain material colours that bed.
if (Layer >= 0.0 && OnWall > 0.0)
{
    // Same eight mineral tones as terrain_material.py, independent of
    // platform differences in sin() at high multipliers.
    float lh = frac((Layer * (Layer * 47.0 + 83.0) + 37.0) / 251.0);
    float3 bed = lerp(float3(0.63, 0.52, 0.40), float3(0.47, 0.255, 0.16), smoothstep(0.14, 0.68, lh));
    bed = lerp(bed, float3(0.35, 0.315, 0.29), smoothstep(0.58, 0.95, lh));
    col = lerp(col, bed * (0.71 + 0.24 * frac(Seed * 7.77)), OnWall);
}
// The underside gathers fines. Interrupt the contact with the sampled
// rock grain so separate blocks do not share a horizontal tide mark.
float depositR = bedsR * (1.0 - smoothstep(-34.0, 3.0, LP.z + 17.0 * (detail.r - 1.0)));
col = lerp(col, Tint, depositR * 0.74);
col *= lerp(detail, 0.46 + 0.54 * detail, depositR);
// Snow lies on the faces that look up (the rock's z is near the ground's up), patchy with the texture.
float snow = Snow * smoothstep(0.35, 0.75, n.z + 0.15 * (bc.r / mean.r - 1.0));
col = lerp(col, IceColor, snow);
// Out in the scaled frame divided by the scale, for the Instance to World transform that follows to undo.
Nrm = normalize(lerp(nl, n, saturate(0.48 + snow * 0.44 + 0.33 * washR + 0.29 * iceR - 0.25 * basaltR))) / sz;
Rough = lerp(clamp(nr.a + 0.045 * Seed + 0.12 * depositR, 0.53, 0.96), 0.55, snow);
Rough = lerp(Rough, 0.36, 0.92 * iceR + 0.46 * washR);
AO = lerp(nr.b, 1.0, snow * 0.5);
return col;
"""

INPUTS = ["LP", "LN", "Tint", "Snow", "Seed", "SX", "SY", "SZ", "Layer", "OnWall", "IceColor", "CliffBC", "CliffNR"]

FADE_CODE = r"""
// Fading in as its chunk is first drawn where the chunk drawn before had none of it: dithered against interleaved
// gradient noise that moves each frame, which the temporal upscaler smooths into a fade (as M_Foliage's plants).
float keep = 1.0;
if (FadeInSec > 0.0 && FromEdge > CarriedEdge)
{
    float age = Clock - ShownAt;
    age += age < -1800.0 ? 3600.0 : (age > 1800.0 ? -3600.0 : 0.0);
    keep = saturate(age / FadeInSec);
}
if (keep >= 1.0) { return 1.0; }
float2 px = Parameters.SvPosition.xy + 5.588238 * (float)(View.StateFrameIndexMod8);
float ign = frac(52.9829189 * frac(dot(px, float2(0.06711056, 0.00583715))));
return keep > ign ? 1.0 : 0.0;
"""


def build():
    wipe(NAME)
    g = G(NAME, {"ShadingModel": "MSM_DefaultLit", "BlendMode": "BLEND_Masked", "OpacityMaskClipValue": 0.5, "bTangentSpaceNormal": False,
                 "TwoSided": False, "bUsedWithInstancedStaticMeshes": True})
    e = g.custom(CODE, INPUTS, "CMOT_Float3", "ground rock", extra_outputs=(("Nrm", "CMOT_Float3"), ("Rough", "CMOT_Float1"), ("AO", "CMOT_Float1")))
    # The mesh's own position and normal exist in the vertex shader only: interpolated across to the pixels.
    for cls, pin in (("PreSkinnedPosition", "LP"), ("PreSkinnedNormal", "LN")):
        vi = g.node("VertexInterpolator"); g.c(g.node(cls), vi, "VS"); g.c(vi, e, pin)
    g.c(g.node("PerInstanceCustomData3Vector", {"DataIndex": 0, "ConstDefaultValue": {"R": 0.42, "G": 0.40, "B": 0.38, "A": 1}}), e, "Tint")
    for pin, idx, default in [("Snow", 3, 0.0), ("Seed", 4, 0.0), ("SX", 5, 1.0), ("SY", 6, 1.0), ("SZ", 7, 1.0), ("Layer", 8, -1.0), ("OnWall", 9, 0.0)]:
        g.c(g.node("PerInstanceCustomData", {"DataIndex": idx, "ConstDefaultValue": default}), e, pin)
    g.c(g.vec("IceColor", (0.90, 0.93, 0.97)), e, "IceColor")
    for kind in ("BC", "NR"):
        asset = f"T_Cliff_{kind}"
        t = g.node("TextureObjectParameter", {"ParameterName": f"Cliff{kind}", "Texture": {"refPath": f"{TEX_FOLDER}/{asset}.{asset}"}})
        g.c(t, e, f"Cliff{kind}")
    # The normal from the rock's own frame (its instance's, not its set's) to the world's, then unit length again.
    tr = g.node("Transform", {"TransformSourceType": "TRANSFORMSOURCE_Instance", "TransformType": "TRANSFORM_World"})
    g.c(e, tr, "", "Nrm")
    nn = g.un("Normalize", tr)
    g.out(e, "MP_BaseColor")
    g.out(nn, "MP_Normal")
    g.out(e, "MP_Roughness", "Rough")
    g.out(e, "MP_AmbientOcclusion", "AO")
    # The fade in, apart from the colour's node so the depth passes run it alone.
    f = g.custom(FADE_CODE, ["Clock", "ShownAt", "FromEdge", "CarriedEdge", "FadeInSec"], "CMOT_Float1", "fade in")
    for pin, src in [("Clock", g.node("Time", {"bOverride_Period": True, "Period": 3600.0})), ("ShownAt", g.scalar("ShownAt", 0.0, cpd=0)),
                     ("FromEdge", g.scalar("FromEdge", 0.0, cpd=1)), ("CarriedEdge", g.node("PerInstanceCustomData", {"DataIndex": 10, "ConstDefaultValue": 0.0})),
                     ("FadeInSec", g.scalar("FadeInSec", 0.5))]:
        g.c(src, f, pin)
    g.out(f, "MP_OpacityMask")
    g.finish()


if __name__ == "__main__":
    build()
