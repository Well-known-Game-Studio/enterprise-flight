"""The storms on M_PlanetClouds (the cloud shell, seen from orbit): reads the weather map's alpha (the world's storms,
of its kind; PlanetWeather.cpp) and draws them over the shell's own clouds, over its emissive and opacity:

  - the clouds tinted where the storm is (StormTint: dust the land's colour, ash near black) and the ground hidden
    under it as far as StormCover says (dust and ash: most of it);
  - an ion storm's own glow (StormGlow, bright against the night side), shimmering slowly;
  - lightning: storm cells LightningScale to a radius (about 200 km apart), each flashing at its own times
    (LightningRate a second, a glow of half a second and a second stroke: Flash.ush, as the clouds in depth draw them),
    lighting the cloud LightningSize about it (60 km, in the planet's radii), lit LightningColor x LightningBrightness,
    where the storm is, more cells the stronger it is; on the night side alone (StormSun, the sun in the shell's frame).

The weather moves (PlanetWeather.h): the map is made again every so often for the game's time then, and between its
makings it is carried on round each latitude by the drift (WeatherDrift, a column of the drift by latitude, sixteen
bits over R and G) for WeatherAdvect radians of the wind's travel since it was made. That is done where the map's UV
is worked out (the WeatherUV node, patched here; tools/planet_materials/weather_uv.py does the volumetric layer's),
and the storm node fades from the map before (WeatherMapPrev, WeatherFlowPrev, carried WeatherAdvectPrev) to the new
one by WeatherBlend. What the ground holds in place (WeatherGround, and WeatherGroundPrev for the map before; on while
WeatherGroundOn) is taken off each map where it was carried from and laid back over its ground. The fine detail drawn
over the clouds drifts with them in two phases crossfaded (DetailAdvect:
each phase's travel and the second's weight; DetailSeed0/1 where in the detail's volume each was born).

M_PlanetClouds was built by hand and has no builder; this adds its storm nodes to it and is safe to run again (it
takes out the ones it added before). Run with the Slonk editor open and no play session:

  python tools/planet_materials/cloud_storms.py            adds the nodes (one round trip through the editor's
                                                           ProgrammaticToolset), recompiles and saves
  python tools/planet_materials/cloud_storms.py --hlsl F   writes the node's code wrapped as a function to F, to
                                                           compile offline (the Windows SDK's dxc -T ps_6_0 -E PS F)
"""
import json, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))

NAME = "M_PlanetClouds"
DESC = "SlonkStorm"

# Inputs of the custom node, in order: (pin, HLSL type for the offline check).
PINS = [("Base", "float3"), ("Op", "float"), ("A", "float"), ("WS", "float"), ("Dir", "float3"), ("T", "float"),
        ("Tint", "float3"), ("Cover", "float"), ("Glow", "float3"), ("LColor", "float3"), ("LRate", "float"),
        ("LBright", "float"), ("LScale", "float"), ("ShellFade", "float"),
        ("Map", "float4"), ("Flow", "float4"), ("Vol", "Texture3D"), ("Cov", "float"), ("Deck", "float"), ("FS", "float"),
        ("DScale", "float"), ("CirrusOn", "float"), ("OpBase", "float"),
        ("Dbg", "float4"), ("DbgOn", "float"), ("DbgBright", "float"),
        ("Prev", "Texture2D"), ("FlowPrev", "Texture2D"), ("DriftT", "Texture2D"), ("AdvPrev", "float"), ("Blend", "float"),
        ("DAdv", "float3"), ("DSeed0", "float3"), ("DSeed1", "float3"),
        ("Ground", "Texture2D"), ("GroundPrev", "Texture2D"), ("Adv", "float"), ("GroundOn", "float"), ("OpScale", "float"),
        ("CoverA", "float3"), ("CoverBias", "float3"), ("CoverShareH", "float3"), ("CoverShareS", "float3"), ("CoverDetail", "float3"),
        ("LSize", "float"), ("SunL", "float3"), ("DFace", "float3"), ("DWave", "float3"), ("DMode", "float3"), ("FullOp", "float")]
# The node includes the cover's cascade (unreal/Shaders/CloudCover.ush: SlonkCoverAt), the flashes (Flash.ush:
# SlonkVolumeFlash) and a deck world's face (DeckFace.ush: SlonkDeckFace), shared with the clouds in depth.
INCLUDES = ["/Slonk/CloudCover.ush", "/Slonk/Flash.ush", "/Slonk/DeckFace.ush"]

# The terminator's colour (unreal/Shaders/Terminator.ush, shared with the clouds in depth): a node of its own put where the
# hand-built graph scales the shell's lit term by the sky's light (the Lerp on SkyLit, read by the lit term's multiply),
# taking that ratio (Ratio) and the hand-built terminator's sun cosine (Mu, the SmoothStep on TerminatorStart's value):
# the sunlight reaching the tops through the air and haze over them at the sun's slant where TermOn, the ratio as it was
# where not. (The fixed sunset tint, CloudSunsetColor, is set to the cloud's own colour from C++ while it is on.)
TERM_DESC = "SlonkTerminator"
TERM_PINS = [("Ratio", "float3"), ("Mu", "float"), ("TermTau", "float3"), ("TermH", "float3"), ("TermR", "float3"), ("TermO3", "float3"), ("TermOn", "float")]
TERM_CODE = "return lerp(Ratio, SlonkTerminatorT(TermR.x, Mu, TermTau, TermH, TermR, TermO3), saturate(TermOn));"
TERM_INCLUDES = ["/Slonk/Terminator.ush"]

# The WeatherUV node's code (its inputs D, Drift, Adv): the map's UV at a direction, carried back along its latitude
# by the drift there for Adv radians of the wind's travel (what is here now was there when the map was made).
UV_CODE = r"""float3 d = normalize(D);
float2 uv = float2(atan2(d.y, d.x) / 6.28318530718 + 0.5, acos(clamp(d.z, -1.0, 1.0)) / 3.14159265359);
float4 dr = Drift.SampleLevel(DriftSampler, float2(0.5, uv.y), 0);
float drift = ((dr.r * 65280.0 + dr.g * 255.0) / 65535.0 - 0.5) * 8.0;
uv.x -= drift * Adv / 6.28318530718;
return uv;"""

CODE = r"""
// The shell's own clouds, drawn here once the flow map is in (FS), in place of the hand-built graph's: the map's
// masses and cells as the coverage, broken up by a Perlin-Worley detail averaged along the wind (a few cell widths
// up and down it), so its streaks bend with the wind and spiral into each storm; and over them thin cirrus, longer
// streaks along the jets and out of the storms' tops, where the flow map has it (its alpha).
float3 n = normalize(Dir);
// The map before, which the new one fades in over (Blend), carried on to now as WeatherUV carries the new one: round
// its latitude by the drift there (DriftT), AdvPrev radians of the wind's travel since it was made.
float2 uv0 = float2(atan2(n.y, n.x) / 6.28318530718 + 0.5, acos(clamp(n.z, -1.0, 1.0)) / 3.14159265359);
// These weather maps share default filtering, wrapping longitude and clamping latitude.
// Reuse PrevSampler for flow and ground to fit Metal SM5.
float4 drs = DriftT.SampleLevel(DriftTSampler, float2(0.5, uv0.y), 0);
float drift = ((drs.r * 65280.0 + drs.g * 255.0) / 65535.0 - 0.5) * 8.0;
float2 uvp = float2(uv0.x - drift * AdvPrev / 6.28318530718, uv0.y);
// Only a pixel shader has derivatives (the path tracer's hit shaders, among others, have none): the top mip elsewhere.
// (The UV's own, less the whole turn it jumps by at the map's seam.)
#if PIXELSHADER
float2 gx = ddx(uv0), gy = ddy(uv0);
gx.x -= round(gx.x); gy.x -= round(gy.x);
float4 mp = Prev.SampleGrad(PrevSampler, uvp, gx, gy);
float4 fp = FlowPrev.SampleGrad(PrevSampler, uvp, gx, gy);
float3 gpx = ddx(n) * DScale, gpy = ddy(n) * DScale;
#else
float4 mp = Prev.SampleLevel(PrevSampler, uvp, 0);
float4 fp = FlowPrev.SampleLevel(PrevSampler, uvp, 0);
float3 gpx = float3(0, 0, 0), gpy = float3(0, 0, 0);
#endif
// What the ground holds in place (a range's caps, a rain shadow, a desert, a cool sea's deck: the ground layer, R the
// masses' share and G the type's, about 0.5) goes with each map no further than where it was made: its share taken off
// where the map was carried from (the new one's by Adv, as WeatherUV carries it; the one before's by AdvPrev) and laid
// back here, over its ground.
// (Skipped where there is no ground layer, or the weather does not move: GroundOn 0.)
[branch] if (GroundOn > 0.0)
{
    float2 uvc = float2(uv0.x - drift * Adv / 6.28318530718, uv0.y);
#if PIXELSHADER
    float2 gh = Ground.SampleGrad(PrevSampler, uv0, gx, gy).rg, gc = Ground.SampleGrad(PrevSampler, uvc, gx, gy).rg;
    float2 qh = GroundPrev.SampleGrad(PrevSampler, uv0, gx, gy).rg, qc = GroundPrev.SampleGrad(PrevSampler, uvp, gx, gy).rg;
#else
    float2 gh = Ground.SampleLevel(PrevSampler, uv0, 0).rg, gc = Ground.SampleLevel(PrevSampler, uvc, 0).rg;
    float2 qh = GroundPrev.SampleLevel(PrevSampler, uv0, 0).rg, qc = GroundPrev.SampleLevel(PrevSampler, uvp, 0).rg;
#endif
    float gon = saturate(GroundOn);
    Map.rb = saturate(Map.rb + (gh - gc) * gon);
    mp.rb = saturate(mp.rb + (qh - qc) * gon);
}
float bl = saturate(Blend);
Map = lerp(mp, Map, bl);
Flow = lerp(fp, Flow, bl);
A = Map.a;
float3 Ew = cross(float3(0, 0, 1), n);
Ew = dot(Ew, Ew) > 1e-8 ? normalize(Ew) : float3(0, 1, 0);
float3 Nw = cross(n, Ew);
float2 fl = Flow.rg * 2.0 - 1.0;
float3 wt = Ew * fl.x + Nw * fl.y;
float3 tw = dot(wt, wt) > 1e-6 ? normalize(wt) : Ew;
float sp = saturate(Flow.b * 1.6);
float len = lerp(0.08, 0.32, sp);
// The detail's volume read with the gradients worked out above (so it may be read inside a branch), scaled as the
// coordinate is from n x DScale.
#ifndef SLONK_VOLS
#define SLONK_VOLS
#if PIXELSHADER
#define SLONK_VOL(q, s) Vol.SampleGrad(VolSampler, (q), gpx * (s), gpy * (s))
#else
#define SLONK_VOL(q, s) Vol.SampleLevel(VolSampler, (q), 0)
#endif
#endif
// The detail drifts with the clouds in two phases, each carried round its latitude by the drift for DAdv.x (DAdv.y)
// radians of the wind's travel and born again at a fresh place in the volume (DSeed0, DSeed1) as it fades out, the
// second weighed DAdv.z; summed to keep the detail's contrast through the crossfade (about its middle, 0.45; each octave
// about its own mean, as measured, where the cover's cascade is on: about 0.45, octave 1's sum rose some 0.035 midway
// through a crossfade and the field some 0.07 with it).
bool bCover = CoverA.x > 0.5;
float m1 = bCover ? CoverDetail.x : 0.45, m2 = bCover ? CoverDetail.y : 0.45;
// (The cirrus's noise reads the volume's R as octave 1 does, at another scale: the same mean.)
float mc = bCover ? CoverDetail.x : 0.45;
float d1 = 0.0, d2 = 0.0, ci = 0.0, wq = 0.0;
[unroll] for (int ph = 0; ph < 2; ph++)
{
    float wph = ph == 0 ? 1.0 - DAdv.z : DAdv.z;
    [branch] if (wph > 0.02)
    {
        float ang = -drift * (ph == 0 ? DAdv.x : DAdv.y);
        float ca = cos(ang), sa = sin(ang);
        float3 pq = float3(n.x * ca - n.y * sa, n.x * sa + n.y * ca, n.z) * DScale + (ph == 0 ? DSeed0 : DSeed1);
        float a1 = 0.0, a2 = 0.0, a3 = 0.0, ws = 0.0;
        [unroll] for (int k = -3; k <= 3; k++)
        {
            float wk = 1.0 - abs((float)k) / 4.0;
            float3 q = pq + tw * ((float)k * len);
            a1 += wk * SLONK_VOL(q * 0.25, 0.25).r;
            a2 += wk * SLONK_VOL(pq * 0.9 + tw * ((float)k * len * 0.4) + 0.37, 0.9).g;
            a3 += wk * SLONK_VOL((pq + tw * ((float)k * len * 3.0)) * 0.4 + 0.71, 0.4).r;
            ws += wk;
        }
        d1 += wph * (a1 / ws - m1); d2 += wph * (a2 / ws - m2); ci += wph * (a3 / ws - mc);
        wq += wph * wph;
    }
}
float nq = rsqrt(max(wq, 1e-4));
d1 = m1 + d1 * nq; d2 = m2 + d2 * nq; ci = mc + ci * nq;
// (Averaged along the wind the detail loses contrast: stretched back out.)
float detail = saturate((d1 * 0.6 + d2 * 0.4 - 0.45) * 3.5 + 0.5);
// The cover's cascade (CloudCover.ush, slonk.Clouds.Cover; WorldClouds.ush's map draws the same): the share of the sky's
// columns that are cloud, what the shell draws (its field and its detail) and the columns' spread folded in, so a gap
// the weather leaves is clear and the small clouds in it show as their share; that share dimmed as far as CoverA.z,
// the shell's fill, is under 1. Else the shell's own field, its opacity a smoothstep of it.
float cloudF = 0.0;
[branch] if (bCover)
{
    float4 cs = SlonkCoverAt(Map.r, Map.g, Map.b, saturate(Map.a) * WS, d1 * 0.6 + d2 * 0.4, sp, Deck, CoverA, CoverBias,
        CoverShareH, CoverShareS, CoverDetail);
    cloudF = CoverA.z < 0.999 ? pow(cs.x, 1.0 / max(CoverA.z, 0.05)) : cs.x;
    // (And how much each cloud hides, by how thick it is and how slanted the view: grey at its edges, white in its depth.)
    float muV = 1.0;
#if PIXELSHADER
    muV = abs(dot(Parameters.CameraVector, Parameters.TangentToWorld[2]));
#endif
    cloudF *= SlonkCloudHidesAt(SlonkCloudHides((SlonkCoverField(cs, CoverBias.z) - 0.43) / 0.21, Map.b, Deck), muV);
}
else
{
    float clr = 1.0 - Cov;
    float mass = smoothstep(clr - 0.25, clr + 0.1, Map.r);
    float cell = smoothstep(clr - 0.1, clr + 0.1, Map.g);
    float field = mass * 0.75 + cell * 0.25 + (detail - 0.5) * 0.9 + Deck * 0.35;
    cloudF = smoothstep(0.43, 0.64, field);
}
float cir = saturate(Flow.a * smoothstep(0.42, 0.62, ci) * 0.55) * CirrusOn;
float fsIn = saturate(FS);
// (OpScale: up to 1 / its full opacity as a world's own clouds in depth take over, which are opaque where the shell is at its
// fullest: so the shell beyond them is too, and nothing brightens across the hand-over.)
Op = lerp(Op, saturate(saturate(max(cloudF, cir)) * OpBase * OpScale), fsIn);
// A deck world's face from orbit (DeckFace.ush: where its deck is darker or brighter, as Venus's is in the ultraviolet),
// the streaks flattened under its polar hood; 1 on any other world.
float4 face = SlonkDeckFace(n, detail, ci - mc, DFace, DWave, DMode, SunL);
Base *= lerp(1.0, (lerp(0.925, 0.8 + 0.25 * detail, face.a) + 0.15 * cir) * face.rgb, fsIn);
// The storm here (the map's alpha), faded in with the map; how much of the shell shows: its fade with the volumetric
// layer close in (1 at full: CloudOpacity is that times the shell's own opacity, which is less on a giant), or beyond the
// layer's reach, where the shell's clouds are drawn whatever the height (OpBase, at most 0.85): the storms with them.
float s = saturate(A) * WS;
float fade = max(saturate(ShellFade), saturate(OpBase / max(FullOp, 0.01)));
// The clouds tinted wherever the storm is (fully from a sixth of it, so its thin edges are not a paler rim), and the
// ground hidden under it as far as the storm covers.
float3 col = lerp(Base, Base * Tint, saturate(s * 6.0));
float op = max(Op, s * Cover * fade);
// Lightning: storm cells on a lattice LScale to the radius, each flashing at its jittered point on its own clock as the
// clouds in depth's do (Flash.ush: a glow of some half a second and a second stroke after it), lighting the cloud within
// LSize of it (60 km on any world, slonk.Clouds.FlashKm, the clouds in depth's own: they were a cell, 200 km, across,
// and blinked for a frame), where the storm beats the cell's own draw; never under a pixel and a half across, a far one's
// light spread over that (a spark from afar, not a bright disc), nor over a cell, as wide as SlonkVolumeFlash draws a
// flash (dimmed for a spread wider than that, as they were once a pixel and a half spanned more than a cell, some 100
// pixels across an Earth, 60 to 180 by the world's size, a far world's flashes went out sooner than their light); its
// light spread from its own size or a cell's, the less, so a flash wider than a cell on a small world is not brightened;
// on the night side alone (by day the sunlit cloud outshines it, and it had drawn bright flecks along the terminator).
float3 p = normalize(Dir) * LScale;
float pxR = 0.0;
#if PIXELSHADER
pxR = length(fwidth(n));
#endif
float fcell = 0.999 / max(LScale, 1.0);
float fsz = min(max(LSize, 1.5 * pxR), fcell);
float night = 1.0 - smoothstep(-0.1, 0.1, dot(n, normalize(SunL)));
float flash = 0.0;
[branch] if (night > 0.0 && LRate > 0.0 && s > 0.0)
{
    float spread = min(LSize, fcell) / max(fsz, 1.0e-6);
    flash = SlonkVolumeFlash(n, T, LRate, LScale, fsz, s) * spread * spread * night;
}
// An ion storm's glow of its own, drawn into wavering streaks that drift and shimmer across it.
float wav = sin(dot(p, float3(0.81, 0.12, 0.57)) * 0.9 + T * 0.13) * 2.0;
float streak = 0.5 + 0.5 * sin(dot(p, float3(0.21, 0.88, 0.42)) * 2.4 + wav - T * 0.35);
float shimmer = (0.35 + 0.65 * streak * streak) * (0.75 + 0.25 * sin(T * 1.7 + dot(p, float3(0.37, 0.71, 0.53)) * 0.6));
float3 glow = (LColor * (LBright * flash) + Glow * (s * shimmer)) * fade;
OutOpacity = saturate(max(op, flash * 0.7 * fade));
// A debug view of the weather (ship weather show): its image over the world in place of the clouds, opaque, as bright
// as sunlit cloud by day or night.
if (DbgOn > 0.5)
{
    OutOpacity = 1.0;
    return Dbg.rgb * DbgBright;
}
return col + glow;
"""

PARAMS = [  # (name, kind, default)
    ("StormTint", "vec", (1.0, 1.0, 1.0)), ("StormCover", "scalar", 0.0), ("StormGlow", "vec", (0.0, 0.0, 0.0)),
    ("LightningColor", "vec", (0.75, 0.82, 1.0)), ("LightningRate", "scalar", 0.0), ("LightningBrightness", "scalar", 0.0),
    ("LightningScale", "scalar", 53.0), ("FlowStrength", "scalar", 0.0), ("DetailScale", "scalar", 25.0),
    ("CirrusOn", "scalar", 1.0), ("DebugView", "scalar", 0.0), ("DebugBrightness", "scalar", 10.0), ("ShellFade", "scalar", 1.0),
    ("WeatherAdvect", "scalar", 0.0), ("WeatherAdvectPrev", "scalar", 0.0), ("WeatherBlend", "scalar", 1.0),
    ("DetailAdvect", "vec", (0.0, 0.0, 0.0)), ("DetailSeed0", "vec", (0.0, 0.0, 0.0)), ("DetailSeed1", "vec", (0.0, 0.0, 0.0)),
    ("WeatherGroundOn", "scalar", 0.0), ("ShellOpacityScale", "scalar", 1.0),
    ("CoverA", "vec", (0.0, 1.0, 1.0)), ("CoverBias", "vec", (0.535, 0.5, 1.0)), ("CoverShareH", "vec", (0.12, 1.0, 0.0)),
    ("CoverShareS", "vec", (0.05, 1.0, 0.0)), ("CoverDetail", "vec", (0.535, 0.451, 0.088)),
    ("LightningSize", "scalar", 0.01), ("StormSun", "vec", (1.0, 0.0, 0.0)),
    ("DeckFace", "vec", (0.0, 1.0, 0.0)), ("DeckWave", "vec", (0.0, 0.0, 1.0)), ("DeckMode", "vec", (1.0, 1.0, 0.0)),
    ("ShellFullOpacity", "scalar", 0.85),
    ("TermTau", "vec", (0.0, 0.0, 0.0)), ("TermH", "vec", (8.5, 5.0, 0.0047)), ("TermR", "vec", (6380.0, 6371.0, 0.0)),
    ("TermO3", "vec", (0.0, 0.0, 0.0)), ("TermOn", "scalar", 0.0)]
# Texture objects of the maps, each with the WeatherMap sampler's default texture and sampler type.
TEXOBJ = ["WeatherMapPrev", "WeatherFlowPrev", "WeatherDrift", "WeatherGround", "WeatherGroundPrev"]
# The detail's volume: the engine's own cloud noise (Perlin-Worley, tiling).
DETAIL_VOLUME = "/Engine/EngineSky/VolumetricClouds/VT_PerlinWorley_Balanced.VT_PerlinWorley_Balanced"

SCRIPT = r'''
import json
MT = "editor_toolset.toolsets.material.MaterialTools."
OB = "editor_toolset.toolsets.object.ObjectTools."
AS = "editor_toolset.toolsets.asset.AssetTools."
MAT = {"refPath": "/Game/Slonk/Materials/%(name)s.%(name)s"}
DESC = %(desc)r
PINS = %(pins)r
CODE = %(code)r
PARAMS = %(params)r
INCLUDES = %(includes)r
TERM_DESC = %(term_desc)r
TERM_PINS = %(term_pins)r
TERM_CODE = %(term_code)r
TERM_INCLUDES = %(term_includes)r
VOLUME = %(volume)r
TEXOBJ = %(texobj)r
UV_CODE = %(uvcode)r
OURS = set(p[0] for p in PARAMS)

def T(name, args):
    return execute_tool(name, json.dumps(args))["returnValue"]

def g(d, k, dflt=None):
    try:
        return d[k] if k in d else dflt
    except Exception:
        return dflt

def props(obj, names):
    try:
        return json.loads(T(OB + "get_properties", {"instance": obj, "properties": names}))
    except Exception:
        return {}

def setp(obj, values):
    return T(OB + "set_properties", {"instance": obj, "values": json.dumps(values)})

def add(cls, x, y):
    return T(MT + "add_expression", {"material_or_function": MAT, "expression_class": {"refPath": "/Script/Engine." + cls}, "x": x, "y": y})

def conn(a, aout, b, bin):
    return T(MT + "connect_expressions", {"from_expression": a, "from_output_name": aout, "to_expression": b, "to_input_name": bin})

def inputs(e):
    out = {}
    for src in (T(MT + "get_expression_inputs", {"material_or_function": MAT, "expression": e}) or []):
        ex = g(src, "expression")
        if ex is not None and g(ex, "refPath"):
            out[g(src, "input_name", "")] = (ex, g(src, "output_name", ""))
    return out

def output_of(prop):
    r = T(MT + "get_property_input", {"material": MAT, "material_property": prop})
    ex = g(r, "expression") if r else None
    return (ex, g(r, "output_name", "")) if ex is not None and g(ex, "refPath") else (None, "")

def run():
    log = []
    exprs = T(MT + "get_expressions", {"material_or_function": MAT})
    info = {}
    for e in exprs:
        cls = e["refPath"].split(":")[-1].rsplit("_", 1)[0]
        names = {"MaterialExpressionCustom": ["Description"], "MaterialExpressionScalarParameter": ["ParameterName"],
                 "MaterialExpressionVectorParameter": ["ParameterName"], "MaterialExpressionTextureSampleParameter2D": ["ParameterName", "Texture", "SamplerType"],
                 "MaterialExpressionTextureObject": ["Texture"], "MaterialExpressionTextureObjectParameter": ["ParameterName"]}.get(cls)
        info[e["refPath"]] = (e, cls, props(e, names) if names else {})
    # What feeds the outputs now: the shell's own emissive and opacity, or (run before) the storm node's inputs.
    em, emo = output_of("MP_EmissiveColor")
    opn, opo = output_of("MP_Opacity")
    base, baseo, opac, opaco = em, emo, opn, opo
    if em is not None and g(info.get(em["refPath"], (None, "", {}))[2], "Description") == DESC:
        ins = inputs(em)
        base, baseo = ins["Base"]
        opac, opaco = ins["Op"]
        log.append("storm node found: rebuilding it")
    # The terminator node's place (TERM_DESC): its sky-light ratio, its sun cosine and what reads it, from the node itself
    # where this script put one before, else from the hand-built graph (the Lerp on SkyLit, read once; the SmoothStep on
    # TerminatorStart's value).
    def param_named(src, name):
        if src is None: return False
        e3 = info.get(src[0]["refPath"])
        return e3 is not None and e3[1] == "MaterialExpressionScalarParameter" and g(e3[2], "ParameterName") == name
    def readers_of(ref):
        out = []
        for e2 in T(MT + "get_expressions", {"material_or_function": MAT}):
            for pin, src in inputs(e2).items():
                if src[0]["refPath"] == ref: out.append((e2, pin))
        return out
    term_ratio = term_mu = term_reader = None
    for ref, (e, cls, p) in info.items():
        if cls == "MaterialExpressionCustom" and g(p, "Description") == TERM_DESC:
            ins = inputs(e)
            term_ratio, term_mu = ins.get("Ratio"), ins.get("Mu")
            rd = readers_of(ref)
            term_reader = rd[0] if len(rd) == 1 else None
    if term_ratio is None:
        for ref, (e, cls, p) in info.items():
            if cls == "MaterialExpressionLinearInterpolate" and param_named(inputs(e).get("Alpha"), "SkyLit"):
                term_ratio = (e, "")
                rd = readers_of(ref)
                term_reader = rd[0] if len(rd) == 1 else None
            if cls == "MaterialExpressionSmoothStep" and param_named(inputs(e).get("Min"), "TerminatorStart"):
                term_mu = inputs(e).get("Value")
    if term_ratio is None or term_mu is None or term_reader is None:
        return {"error": "could not find the terminator's place (the Lerp on SkyLit read once, the SmoothStep on TerminatorStart)", "log": log}
    # Take out what this script added before: the storm node, its parameters, its texture sample and time.
    removed = 0
    for ref, (e, cls, p) in info.items():
        tex = g(p, "Texture")
        mine = (cls == "MaterialExpressionCustom" and g(p, "Description") in (DESC, TERM_DESC)) or \
               (cls in ("MaterialExpressionScalarParameter", "MaterialExpressionVectorParameter") and g(p, "ParameterName") in OURS) or \
               (cls == "MaterialExpressionTextureSampleParameter2D" and g(p, "ParameterName") in ("WeatherFlow", "WeatherDebug")) or \
               (cls == "MaterialExpressionTextureObjectParameter" and g(p, "ParameterName") in TEXOBJ) or \
               (cls == "MaterialExpressionTextureObject" and tex is not None and g(tex, "refPath") == VOLUME)
        if mine:
            T(MT + "delete_expression", {"material_or_function": MAT, "expression": e}); removed += 1
    # The weather map's sampler (its texture and sampler type) and the WeatherUV node, the parameters reused.
    uv = None; wmap = None; wstr = None; cop = None; cov = None; deck = None
    for ref, (e, cls, p) in info.items():
        if cls == "MaterialExpressionScalarParameter" and g(p, "ParameterName") == "Coverage": cov = e
        if cls == "MaterialExpressionScalarParameter" and g(p, "ParameterName") == "CloudDeck": deck = e
        if cls == "MaterialExpressionCustom" and g(p, "Description") == "WeatherUV": uv = e
        if cls == "MaterialExpressionTextureSampleParameter2D" and g(p, "ParameterName") == "WeatherMap": wmap = (e, p)
        if cls == "MaterialExpressionScalarParameter" and g(p, "ParameterName") == "WeatherStrength": wstr = e
        if cls == "MaterialExpressionScalarParameter" and g(p, "ParameterName") == "CloudOpacity": cop = e
    if uv is None or wmap is None or wstr is None or cop is None or cov is None or deck is None:
        return {"error": "missing WeatherUV, the WeatherMap sampler, WeatherStrength, CloudOpacity, Coverage or CloudDeck", "log": log}
    # The shell's own opacity is its cloud field times what shows of the shell (CloudOpacity, and its reach beyond the
    # volumetric layer): that second factor is kept for the clouds drawn here.
    first = list(inputs(opac).values())
    mul = first[0][0] if first else None
    opbase = g(inputs(mul), "B") if mul is not None else None
    if opbase is None:
        return {"error": "could not find the shell's opacity factor (the multiply under its saturate)", "log": log}
    uvin = inputs(uv)
    dirsrc = uvin.get("D")
    # A sampler of its own for the alpha: the same parameter (name, texture, sampler type), at WeatherUV.
    # Reusing the shell's samplers would tie the storm to whichever UVs they are read at.
    smp = None
    for ref, (e, cls, p) in info.items():
        if cls == "MaterialExpressionTextureSampleParameter2D" and g(p, "ParameterName") == "WeatherMap":
            ins = inputs(e)
            src = g(ins, "UVs")
            if src is not None and src[0]["refPath"] == uv["refPath"]:
                smp = e
    if smp is None:
        smp = add("MaterialExpressionTextureSampleParameter2D", -1800, 2400)
        setp(smp, {"ParameterName": "WeatherMap", "Texture": g(wmap[1], "Texture"), "SamplerType": g(wmap[1], "SamplerType")})
        conn(uv, "", smp, "UVs")
        log.append("added a WeatherMap sampler at WeatherUV")
    # Time nodes nothing reads (each earlier run of this script left its own behind when it took out the storm node).
    refd = set()
    for e2 in T(MT + "get_expressions", {"material_or_function": MAT}):
        for src in inputs(e2).values():
            refd.add(src[0]["refPath"])
    for prop in ("MP_EmissiveColor", "MP_Opacity"):
        ex, _ = output_of(prop)
        if ex is not None: refd.add(ex["refPath"])
    for e2 in T(MT + "get_expressions", {"material_or_function": MAT}):
        if e2["refPath"].split(":")[-1].startswith("MaterialExpressionTime") and e2["refPath"] not in refd:
            T(MT + "delete_expression", {"material_or_function": MAT, "expression": e2}); removed += 1
    tm = add("MaterialExpressionTime", -1800, 2600)
    flow = add("MaterialExpressionTextureSampleParameter2D", -1800, 2200)
    setp(flow, {"ParameterName": "WeatherFlow", "Texture": g(wmap[1], "Texture"), "SamplerType": g(wmap[1], "SamplerType")})
    conn(uv, "", flow, "UVs")
    dbg = add("MaterialExpressionTextureSampleParameter2D", -1800, 1800)
    setp(dbg, {"ParameterName": "WeatherDebug", "Texture": g(wmap[1], "Texture"), "SamplerType": g(wmap[1], "SamplerType")})
    conn(uv, "", dbg, "UVs")
    vol = add("MaterialExpressionTextureObject", -1800, 2000)
    setp(vol, {"Texture": {"refPath": VOLUME}})
    pnodes = {}
    y = 2700
    for n, kind, d in PARAMS:
        if kind == "vec":
            e = add("MaterialExpressionVectorParameter", -1800, y)
            setp(e, {"ParameterName": n, "DefaultValue": {"R": d[0], "G": d[1], "B": d[2], "A": 1}})
        else:
            e = add("MaterialExpressionScalarParameter", -1800, y)
            setp(e, {"ParameterName": n, "DefaultValue": d})
        pnodes[n] = e; y += 120
    for n in TEXOBJ:
        e = add("MaterialExpressionTextureObjectParameter", -1800, y)
        setp(e, {"ParameterName": n, "Texture": g(wmap[1], "Texture"), "SamplerType": g(wmap[1], "SamplerType")})
        pnodes[n] = e; y += 120
    def el(n): return {"inputName": n, "input": {"expression": "None", "outputIndex": 0, "inputName": "None", "mask": 0, "maskR": 0, "maskG": 0, "maskB": 0, "maskA": 0}}
    # The map's UV carried on by the drift: WeatherUV's inputs set again (D kept as it was wired), its code replaced.
    if dirsrc is None:
        return {"error": "WeatherUV has no direction wired to its D", "log": log}
    # (The editor sets an array's size or its elements in one call, not both: grown first, its D kept as it reads.)
    cur = g(props(uv, ["Inputs"]), "Inputs")
    if not cur:
        return {"error": "could not read WeatherUV's inputs", "log": log}
    first = cur[0]
    if len(cur) != 3:
        setp(uv, {"Inputs": [first] + [el("None") for _ in range(2)]})
    setp(uv, {"Inputs": [first, el("Drift"), el("Adv")], "Code": UV_CODE})
    conn(dirsrc[0], dirsrc[1], uv, "D")
    conn(pnodes["WeatherDrift"], "", uv, "Drift")
    conn(pnodes["WeatherAdvect"], "", uv, "Adv")
    log.append("WeatherUV carried by the drift")
    cu = add("MaterialExpressionCustom", -1200, 2400)
    setp(cu, {"Inputs": [el("None") for _ in PINS]})
    setp(cu, {"Inputs": [el(n) for n, t in PINS], "Code": CODE, "OutputType": "CMOT_Float3", "Description": DESC,
              "AdditionalOutputs": [{"outputName": "OutOpacity", "outputType": "CMOT_Float1"}], "IncludeFilePaths": INCLUDES})
    wires = {"Base": (base, baseo), "Op": (opac, opaco), "A": (smp, "A"), "WS": (wstr, ""), "Dir": dirsrc, "T": (tm, ""),
             "Tint": (pnodes["StormTint"], ""), "Cover": (pnodes["StormCover"], ""), "Glow": (pnodes["StormGlow"], ""),
             "LColor": (pnodes["LightningColor"], ""), "LRate": (pnodes["LightningRate"], ""), "LBright": (pnodes["LightningBrightness"], ""),
             "LScale": (pnodes["LightningScale"], ""), "ShellFade": (pnodes["ShellFade"], ""),
             "Map": (smp, "RGBA"), "Flow": (flow, "RGBA"), "Vol": (vol, ""), "Cov": (cov, ""), "Deck": (deck, ""),
             "FS": (pnodes["FlowStrength"], ""), "DScale": (pnodes["DetailScale"], ""), "CirrusOn": (pnodes["CirrusOn"], ""),
             "OpBase": opbase, "Dbg": (dbg, "RGBA"), "DbgOn": (pnodes["DebugView"], ""), "DbgBright": (pnodes["DebugBrightness"], ""),
             "Prev": (pnodes["WeatherMapPrev"], ""), "FlowPrev": (pnodes["WeatherFlowPrev"], ""), "DriftT": (pnodes["WeatherDrift"], ""),
             "AdvPrev": (pnodes["WeatherAdvectPrev"], ""), "Blend": (pnodes["WeatherBlend"], ""), "DAdv": (pnodes["DetailAdvect"], ""),
             "DSeed0": (pnodes["DetailSeed0"], ""), "DSeed1": (pnodes["DetailSeed1"], ""),
             "Ground": (pnodes["WeatherGround"], ""), "GroundPrev": (pnodes["WeatherGroundPrev"], ""), "Adv": (pnodes["WeatherAdvect"], ""),
             "GroundOn": (pnodes["WeatherGroundOn"], ""), "OpScale": (pnodes["ShellOpacityScale"], ""),
             "CoverA": (pnodes["CoverA"], ""), "CoverBias": (pnodes["CoverBias"], ""), "CoverShareH": (pnodes["CoverShareH"], ""),
             "CoverShareS": (pnodes["CoverShareS"], ""), "CoverDetail": (pnodes["CoverDetail"], ""),
             "LSize": (pnodes["LightningSize"], ""), "SunL": (pnodes["StormSun"], ""),
             "DFace": (pnodes["DeckFace"], ""), "DWave": (pnodes["DeckWave"], ""), "DMode": (pnodes["DeckMode"], ""),
             "FullOp": (pnodes["ShellFullOpacity"], "")}
    for pin, src in wires.items():
        conn(src[0], src[1], cu, pin)
    tn = add("MaterialExpressionCustom", -1200, 3400)
    setp(tn, {"Inputs": [el("None") for _ in TERM_PINS]})
    setp(tn, {"Inputs": [el(n) for n, t in TERM_PINS], "Code": TERM_CODE, "OutputType": "CMOT_Float3", "Description": TERM_DESC,
              "IncludeFilePaths": TERM_INCLUDES})
    conn(term_ratio[0], term_ratio[1], tn, "Ratio")
    conn(term_mu[0], term_mu[1], tn, "Mu")
    for pin in ("TermTau", "TermH", "TermR", "TermO3", "TermOn"):
        conn(pnodes[pin], "", tn, pin)
    conn(tn, "", term_reader[0], term_reader[1])
    log.append("the terminator node in the lit term's %%s" %% term_reader[1])
    T(MT + "connect_to_output", {"expression": cu, "output_name": "", "material_property": "MP_EmissiveColor"})
    T(MT + "connect_to_output", {"expression": cu, "output_name": "OutOpacity", "material_property": "MP_Opacity"})
    T(MT + "recompile", {"material_or_function": MAT})
    T(AS + "save_assets", {"asset_paths": [MAT["refPath"].split(".")[0]]})
    log.append("removed %%d, added the storm node with %%d parameters" %% (removed, len(PARAMS)))
    return {"log": log, "outs": [str(output_of("MP_EmissiveColor")[0]), str(output_of("MP_Opacity"))]}
'''


def hlsl(path):
    # A texture input is a global with its sampler beside it, as the material compiler declares it.
    globs = "".join(f"{t} {n}; SamplerState {n}Sampler;\n" for n, t in PINS if t.startswith("Texture"))
    pins = [(n, t) for n, t in PINS if not t.startswith("Texture")]
    args = ", ".join(f"{t} {n}" for n, t in pins) + ", inout float OutOpacity"
    call = ", ".join({"float": "1", "float3": "float3(0,0,1)", "float4": "float4(1,1,1,1)"}[t] for n, t in pins)
    # (The node's includes, as the material compiler puts them before it: unreal/Shaders.)
    shaders = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "unreal", "Shaders")
    inc = "".join(open(os.path.join(shaders, i.split("/")[-1]), encoding="utf-8").read() + "\n" for i in INCLUDES)
    open(path, "w").write(f"{inc}{globs}float3 SlonkStorm({args})\n{{\n{CODE}\n}}\n\nfloat4 PS() : SV_Target {{ float o = 0; return float4(SlonkStorm({call}, o), o); }}\n")
    print("wrote", path)


def build():
    import mcp
    script = SCRIPT % {"name": NAME, "desc": DESC, "pins": PINS, "code": CODE, "params": PARAMS, "volume": DETAIL_VOLUME, "texobj": TEXOBJ, "uvcode": UV_CODE, "includes": INCLUDES,
              "term_desc": TERM_DESC, "term_pins": TERM_PINS, "term_code": TERM_CODE, "term_includes": TERM_INCLUDES}
    r = mcp.tool("editor_toolset.toolsets.programmatic.ProgrammaticToolset", "execute_tool_script", {"script": script})
    print(json.dumps(r, default=str)[:3000])


if __name__ == "__main__":
    if len(sys.argv) > 2 and sys.argv[1] == "--hlsl":
        hlsl(sys.argv[2])
    else:
        build()
