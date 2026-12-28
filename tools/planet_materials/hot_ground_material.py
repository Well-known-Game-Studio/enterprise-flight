"""Builds the three materials of a world's hot springs (unreal/Source/Slonk/HotGround.h, UPlanetSpringsComponent):

M_HotSpring, a deferred decal on the ground about each vent: a pool's water, its colours by how hot it is from its middle out
(clear blue where it is hottest; and where something lives, the mats that grow in it as it cools: green, yellow, orange,
rust), its apron of pale sinter and the wet stains its water runs away over; a steam vent's crust, yellow with sulphur; a pot
of mud, rings going out where it bubbles; and the bleached ground of a whole basin. Each decal says which in its own colour
(DecalColor): R the kind (0 pool, 1 geyser, 2 steam, 3 mud, 4 a basin's ground) and a fraction of its own; G how hot; B how
acid; A its water's (or its mouth's, or its basin's) half width, m. It reaches SPAN of those out. Life 0..1: whether anything
lives in it. The mats' colours are MatHot, MatMid, MatCool.

M_HotGround, the same for what is ground and no water (the kinds 2 and 4): it keeps the ground's own way of facing the light,
where M_HotSpring's water lies level. Both come in and go by the decal's own fade.

M_Steam, steam and a geyser's water over a vent, walked through in a box over it (unreal/Shaders/Plume.ush, SlonkSteam): lit
by the sun through the air, and the sky. Each box's custom primitive data: 0 its height, cm; 1 how far out it reaches; 2 its
vent's half width; 3 how high its water stands now; 4 how much steam; 5 a number of its own. Lean (how far the wind carries it)
and Shade (how much of the sun's light the clouds keep off it) are the material's.

Run with the editor open and no play session:  python3 tools/planet_materials/hot_ground_material.py [HotSpring|HotGround|Steam]
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

SPAN = 2.8

GROUND = r"""
const float Kind = floor(Me.r + 0.001), Seed = frac(Me.r) * 61.0, Hot = Me.g, Acid = Me.b, R = max(Me.a, 0.05);
const float2 C = (UV - 0.5) * 2.0 * SPAN;       // in the water's half widths
const float2 M = C * R;                         // in metres
const float Fine = max(length(fwidth(M)), 1.0e-4);
float Rd = length(C);
float3 Col = float3(0.6, 0.58, 0.53);
Rough = 0.85; Opac = 0.0;
// (Grains and stains finer than a pixel fade out before they shimmer.)
const float G1 = SlonkPlumeNoise(float3(M * 0.9, Seed)), G2 = lerp(SlonkPlumeNoise(float3(M * 5.0, Seed + 3.0)), 0.5, saturate(Fine * 6.0));
if (Kind > 3.5)
{
    // A basin's ground: bare, pale and stained, in patches, thinning out to its edge.
    const float P1 = SlonkPlumeNoise(float3(M / 55.0, Seed)), P2 = SlonkPlumeNoise(float3(M / 17.0, Seed + 5.0)), P3 = SlonkPlumeNoise(float3(M / 4.0, Seed + 9.0));
    const float Bare = 0.5 * P1 + 0.32 * P2 + 0.18 * P3;
    const float Edge = 1.0 - smoothstep(0.35, 1.25, Rd * 1.3 / SPAN);
    Opac = 0.92 * smoothstep(0.52, 0.72, Bare + 0.34 * Edge - 0.16) * smoothstep(0.0, 0.25, Edge);
    const float3 Sinter = lerp(float3(0.52, 0.49, 0.43), float3(0.68, 0.66, 0.61), P2), Sour = lerp(float3(0.62, 0.52, 0.30), float3(0.58, 0.40, 0.26), P1);
    Col = lerp(Sinter, Sour, saturate(1.3 * Acid) * (0.4 + 0.6 * P3)) * (0.86 + 0.22 * G2);
    Rough = 0.9;
    return Col;
}
// Nothing is quite round.
const float2 Dir = C / max(Rd, 1.0e-3);
const float Wob = (SlonkPlumeNoise(float3(Dir * 1.4 + Seed, Seed)) - 0.5) * 0.42 + (SlonkPlumeNoise(float3(Dir * 4.2 - Seed, 2.0)) - 0.5) * 0.16 + (SlonkPlumeNoise(float3(M * 1.3, Seed + 1.0)) - 0.5) * 0.10;
const float Q = Rd * (1.0 + Wob);
const float Soft = clamp(0.12 / R + 0.5 * Fine / R, 0.01, 0.5);
const float Apron = 1.0 - smoothstep(1.5, 2.3 + 0.35 * (G1 - 0.5), Q + 0.35 * (SlonkPlumeNoise(float3(M * 0.35 + 9.0, Seed)) - 0.5));
// (Gone before the decal's own edge, which is square.)
const float Inside = 1.0 - smoothstep(0.80 * SPAN, 0.97 * SPAN, max(abs(C.x), abs(C.y)));
if (Kind > 2.5)
{
    // A pot of mud: grey, or pink and ochre where it is sour, rings going out from where it last bubbled.
    const float Pool = 1.0 - smoothstep(1.0 - Soft, 1.0 + Soft, Q);
    float Ring = 0.0;
    for (int K = 0; K < 3; ++K)
    {
        const float T = Time * 0.45 + K * 0.37 + Seed, N = floor(T), F = frac(T);
        const float2 At = (float2(SlonkPlumeHash(float3(N, K, Seed)), SlonkPlumeHash(float3(K, N, Seed + 4.0))) - 0.5) * 1.2;
        const float X = length(C - At) - 0.55 * F;
        Ring += exp(-X * X * 240.0) * (1.0 - F);
    }
    const float3 Mud = lerp(float3(0.36, 0.34, 0.32), float3(0.52, 0.38, 0.28), saturate(Acid * 1.2 - 0.2)) * (0.85 + 0.3 * G1);
    Col = lerp(lerp(Mud * 1.35, float3(0.62, 0.55, 0.42), Acid) * (0.85 + 0.25 * G2), Mud * (1.0 + 0.55 * Ring), Pool);
    Rough = lerp(0.8, 0.22, Pool);
    Opac = max(Pool, 0.9 * Apron) * Inside;
    return Col;
}
if (Kind > 1.5)
{
    // Where steam blows: a dark mouth, sulphur's yellow needles about it, ground bleached and rusted round that.
    const float Mouth = 1.0 - smoothstep(0.22, 0.42, Q), Yellow = (1.0 - smoothstep(0.7, 1.45, Q + 0.5 * (G1 - 0.5))) * saturate(0.35 + Acid);
    Col = lerp(float3(0.62, 0.56, 0.48), float3(0.50, 0.30, 0.18), saturate(G1 * 1.6 - 0.6));
    Col = lerp(Col, float3(0.80, 0.68, 0.16), Yellow) * (0.8 + 0.35 * G2);
    Col = lerp(Col, float3(0.05, 0.045, 0.04), Mouth);
    Opac = 0.92 * Apron * Inside;
    return Col;
}
// Water: a pool's, or a geyser's between its eruptions.
const float Pool = 1.0 - smoothstep(1.0 - Soft, 1.0 + Soft, Q);
// How warm the water is from its middle, where it comes up, to its rim: the wider the pool, the more it has cooled there.
const float Warm = Hot * (1.12 - 0.62 * pow(saturate(Q), 2.2) * saturate(0.55 + 0.12 * log2(R))) + 0.05 * (G1 - 0.5);
const float3 Deep = float3(0.008, 0.085, 0.21), Clear = float3(0.05, 0.33, 0.42), Shoal = lerp(float3(0.42, 0.52, 0.46), float3(0.34, 0.44, 0.22), Life);
float3 Water = lerp(Clear, Deep, smoothstep(0.25, 1.0, 1.0 - Q + 0.10 * (G1 - 0.5)));
Water = lerp(Shoal, Water, smoothstep(0.34, 0.62, Warm));
// Sour water is clouded, pale green or grey.
Water = lerp(Water, float3(0.42, 0.50, 0.40), saturate(Acid * 1.6 - 0.45));
// What lives in it, by how warm it is there: none in the hottest.
const float3 Mat = lerp(lerp(MatCool, MatMid, smoothstep(0.18, 0.34, Warm)), MatHot, smoothstep(0.34, 0.5, Warm));
const float Lives = Life * (1.0 - smoothstep(0.46, 0.60, Warm)) * (1.0 - 0.7 * saturate(Acid * 1.6 - 0.4));
Water = lerp(Water, Mat * (0.75 + 0.5 * G2), 0.9 * Lives);
// Outside: a rim of white sinter, the mats running out over the apron where its water flows away, in fans.
const float Fan = SlonkPlumeNoise(float3(Dir * 3.1 + Seed * 1.7, Seed + 8.0)), Run = smoothstep(0.45, 0.72, Fan) * (1.0 - smoothstep(1.05, 1.35 + 1.2 * Fan, Q));
const float Streak = SlonkPlumeNoise(float3(Dir * 17.0, Q * 1.5 + Seed));
float3 Sinter = lerp(float3(0.60, 0.57, 0.50), float3(0.78, 0.76, 0.71), G1) * (0.82 + 0.3 * G2);
Sinter = lerp(Sinter, float3(0.50, 0.33, 0.18), 0.35 * saturate(1.6 * G1 - 0.7));
const float Wet = max(Run, 1.0 - smoothstep(1.02, 1.22, Q));
float3 Land = lerp(Sinter, lerp(Sinter * 0.62, lerp(MatCool, MatMid, saturate(1.7 * Streak - 0.35)), 0.85 * Life), Wet * (0.55 + 0.45 * Streak));
Col = lerp(Land, Water, Pool);
Rough = lerp(lerp(0.88, 0.3, Wet), 0.05, Pool);
Opac = max(Pool, 0.94 * Apron) * Inside;
return Col;
"""

STEAM = r"""
Opac = 0.0;
if (Parameters.TwoSidedSign > 0.0) { return float3(0.0, 0.0, 0.0); }
float3 D = normalize(P - C);
float Dist = SD / max(dot(D, ResolvedView.ViewForward), 1.0e-3);
float3 Up = normalize(Ax);
float3 Sky = 0.5 * MaterialExpressionSkyAtmosphereViewLuminance(Parameters, Up) + 0.25 * MaterialExpressionSkyAtmosphereViewLuminance(Parameters, normalize(Up * 0.3 + normalize(Side)))
    + 0.25 * MaterialExpressionSkyAtmosphereViewLuminance(Parameters, normalize(Up * 0.3 - normalize(Side)));
float3 L = dot(SunDir, SunDir) > 1.0e-6 ? normalize(SunDir) : Up;
float Jit = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy + 5.588238 * (float)View.StateFrameIndexMod8, float2(0.06711056, 0.00583715))));
float4 S = SlonkSteam(P, C, Ax, Side, Tall, R0, Jet, Much, Lean, Seed, Dist, L, SunE, Shade, Sky + Floor, Time, Jit);
Opac = S.a;
return S.a > 0.0 ? S.rgb / S.a : float3(0.0, 0.0, 0.0);
"""
DATA = (("Tall", 5000.0), ("Reach", 3000.0), ("R0", 100.0), ("Jet", 0.0), ("Much", 1.0), ("Seed", 0.0))


def build_ground(name, water):
    wipe(name)
    g = G(name, {"MaterialDomain": "MD_DeferredDecal", "BlendMode": "BLEND_Translucent"})
    vecs = (("MatHot", (0.56, 0.44, 0.05)), ("MatMid", (0.50, 0.19, 0.03)), ("MatCool", (0.17, 0.075, 0.03)))
    e = g.custom(GROUND.replace("SPAN", str(SPAN)), ["Me", "UV", "Life", "Time"] + [n for n, _ in vecs], "CMOT_Float3", "hot ground",
                 extra_outputs=(("Rough", "CMOT_Float1"), ("Opac", "CMOT_Float1")), includes=["/Slonk/Plume.ush"])
    me = g.node("DecalColor")
    ap = g.node("AppendVector"); g.c(me, ap, "A", "RGB"); g.c(me, ap, "B", "A")
    g.c(ap, e, "Me")
    g.c(g.texcoord(0), e, "UV")
    g.c(g.scalar("Life", 1.0), e, "Life")
    g.c(g.node("Time"), e, "Time")
    for n, rgb in vecs:
        g.c(mask(g, g.vec(n, rgb), r=True, gg=True, b=True), e, n)
    g.out(e, "MP_BaseColor")
    g.out(e, "MP_Roughness", "Rough")
    seen = g.node("Multiply"); g.c(e, seen, "A", "Opac"); g.c(g.node("DecalLifetimeOpacity"), seen, "B")
    g.out(seen, "MP_Opacity")
    if water: g.out(g.node("Constant3Vector", {"Constant": {"R": 0, "G": 0, "B": 1, "A": 0}}), "MP_Normal")
    g.finish()


def build_steam():
    wipe("M_Steam")
    g = G("M_Steam", {"ShadingModel": "MSM_Unlit", "BlendMode": "BLEND_Translucent", "TwoSided": True, "bDisableDepthTest": True, "bEnableResponsiveAA": True,
                      "bComputeFogPerPixel": True, "bApplyCloudFogging": True})
    pins = ["P", "C", "Ax", "Side", "SD", "SunDir", "SunE", "Lean", "Shade", "Floor", "Time"] + [n for n, _ in DATA]
    e = g.custom(STEAM, pins, "CMOT_Float3", "steam", extra_outputs=(("Opac", "CMOT_Float1"),), includes=["/Slonk/Plume.ush"])
    obj = g.node("ObjectPositionWS")
    g.c(g.sub(g.node("WorldPosition"), obj), e, "P")
    g.c(g.sub(g.node("CameraPositionWS"), obj), e, "C")
    for way, pin in (((0.0, 0.0, 1.0), "Ax"), ((1.0, 0.0, 0.0), "Side")):
        c = g.node("Constant3Vector", {"Constant": {"R": way[0], "G": way[1], "B": way[2], "A": 0}})
        t = g.node("Transform", {"TransformSourceType": "TRANSFORMSOURCE_Local", "TransformType": "TRANSFORM_World"})
        g.c(c, t, ""); g.c(t, e, pin)
    g.c(g.node("SceneDepth"), e, "SD")
    g.c(g.node("SkyAtmosphereLightDirection"), e, "SunDir")
    sun = g.node("SkyAtmosphereLightIlluminance"); g.c(obj, sun, "World Position"); g.c(sun, e, "SunE")
    for n, v in (("Lean", 0.3), ("Shade", 0.0), ("Floor", 0.0)):
        g.c(g.scalar(n, v), e, n)
    g.c(g.node("Time"), e, "Time")
    for i, (n, v) in enumerate(DATA):
        g.c(g.scalar("Vent" + n, v, cpd=i), e, n)
    g.out(e, "MP_EmissiveColor")
    g.out(e, "MP_Opacity", "Opac")
    g.finish()


if __name__ == "__main__":
    want = sys.argv[1:]
    if not want or "HotSpring" in want: build_ground("M_HotSpring", True)
    if not want or "HotGround" in want: build_ground("M_HotGround", False)
    if not want or "Steam" in want: build_steam()
