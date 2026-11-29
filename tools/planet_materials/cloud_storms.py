"""The storms on M_PlanetClouds (the cloud shell, seen from orbit): reads the weather map's alpha (the world's storms,
of its kind; PlanetWeather.cpp) and draws them over the shell's own clouds, over its emissive and opacity:

  - the clouds tinted where the storm is (StormTint: dust the land's colour, ash near black) and the ground hidden
    under it as far as StormCover says (dust and ash: most of it);
  - an ion storm's own glow (StormGlow, bright against the night side), shimmering slowly;
  - lightning: storm cells LightningScale to a radius (about 200 km across), each flashing at its own times
    (LightningRate a second, a double stroke), lit LightningColor x LightningBrightness, where the storm is, more cells
    the stronger it is.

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
        ("LBright", "float"), ("LScale", "float"), ("CloudOp", "float")]

CODE = r"""
// The storm here (the map's alpha), faded in with the map; how much of the shell shows (its fade with the volumetric
// layer close in, 0.85 at full).
float s = saturate(A) * WS;
float fade = saturate(CloudOp / 0.85);
// The clouds tinted wherever the storm is (fully from a sixth of it, so its thin edges are not a paler rim), and the
// ground hidden under it as far as the storm covers.
float3 col = lerp(Base, Base * Tint, saturate(s * 6.0));
float op = max(Op, s * Cover * fade);
// Lightning: storm cells on a lattice LScale to the radius, each at a jittered point, flashing at its own rate and
// phase (a stroke and a second one just after); a cell flashes only where the storm is stronger than its own draw.
float3 p = normalize(Dir) * LScale;
float3 c0 = floor(p) - 1.0;
float flash = 0.0;
// The 27 cells about this one: every jittered point within a cell's width of here is among them, and each flash's
// light falls to nothing within a cell's width, so no seam shows between cells.
[loop] for (int i = 0; i < 27; i++)
{
    float3 c = c0 + float3(i % 3, (i / 3) % 3, i / 9);
    uint h = ((uint)(int)c.x * 73856093u) ^ ((uint)(int)c.y * 19349663u) ^ ((uint)(int)c.z * 83492791u);
    h = (h ^ (h >> 13)) * 0x5bd1e995u; h ^= h >> 15;
    float3 r = float3(h & 1023u, (h >> 10) & 1023u, (h >> 20) & 1023u) / 1023.0;
    uint h2 = h * 2654435761u + 0x9E3779B9u; h2 ^= h2 >> 16; h2 *= 0x85EBCA6Bu; h2 ^= h2 >> 13;
    float u1 = (float)(h2 & 0xffffu) / 65535.0;
    float u2 = (float)(h2 >> 16) / 65535.0;
    float d = length(p - (c + r));
    float ft = frac(T * LRate * (0.4 + u2) + u2 * 7.31);
    float on = (ft < 0.05 ? (0.55 + 0.45 * sin(ft * 900.0)) : 0.0) + (abs(ft - 0.08) < 0.015 ? 0.6 : 0.0);
    // The stroke lit through the cloud, and a soft halo of the cloud about it, both gone by a cell's width.
    float core = saturate(1.0 - d * d * 4.0); float halo = saturate(1.0 - d * d);
    flash = max(flash, on * (core * core + 0.8 * halo * halo * halo) * step(u1, s));
}
// An ion storm's glow of its own, drawn into wavering streaks that drift and shimmer across it.
float wav = sin(dot(p, float3(0.81, 0.12, 0.57)) * 0.9 + T * 0.13) * 2.0;
float streak = 0.5 + 0.5 * sin(dot(p, float3(0.21, 0.88, 0.42)) * 2.4 + wav - T * 0.35);
float shimmer = (0.35 + 0.65 * streak * streak) * (0.75 + 0.25 * sin(T * 1.7 + dot(p, float3(0.37, 0.71, 0.53)) * 0.6));
float3 glow = (LColor * (LBright * flash) + Glow * (s * shimmer)) * fade;
OutOpacity = saturate(max(op, flash * 0.7 * fade));
return col + glow;
"""

PARAMS = [  # (name, kind, default)
    ("StormTint", "vec", (1.0, 1.0, 1.0)), ("StormCover", "scalar", 0.0), ("StormGlow", "vec", (0.0, 0.0, 0.0)),
    ("LightningColor", "vec", (0.75, 0.82, 1.0)), ("LightningRate", "scalar", 0.0), ("LightningBrightness", "scalar", 0.0),
    ("LightningScale", "scalar", 53.0)]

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
                 "MaterialExpressionVectorParameter": ["ParameterName"], "MaterialExpressionTextureSampleParameter2D": ["ParameterName", "Texture", "SamplerType"]}.get(cls)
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
    # Take out what this script added before: the storm node, its parameters, its texture sample and time.
    removed = 0
    for ref, (e, cls, p) in info.items():
        mine = (cls == "MaterialExpressionCustom" and g(p, "Description") == DESC) or \
               (cls in ("MaterialExpressionScalarParameter", "MaterialExpressionVectorParameter") and g(p, "ParameterName") in OURS)
        if mine:
            T(MT + "delete_expression", {"material_or_function": MAT, "expression": e}); removed += 1
    # The weather map's sampler (its texture and sampler type) and the WeatherUV node, the parameters reused.
    uv = None; wmap = None; wstr = None; cop = None
    for ref, (e, cls, p) in info.items():
        if cls == "MaterialExpressionCustom" and g(p, "Description") == "WeatherUV": uv = e
        if cls == "MaterialExpressionTextureSampleParameter2D" and g(p, "ParameterName") == "WeatherMap": wmap = (e, p)
        if cls == "MaterialExpressionScalarParameter" and g(p, "ParameterName") == "WeatherStrength": wstr = e
        if cls == "MaterialExpressionScalarParameter" and g(p, "ParameterName") == "CloudOpacity": cop = e
    if uv is None or wmap is None or wstr is None or cop is None:
        return {"error": "missing WeatherUV, the WeatherMap sampler, WeatherStrength or CloudOpacity", "log": log}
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
    tm = add("MaterialExpressionTime", -1800, 2600)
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
    cu = add("MaterialExpressionCustom", -1200, 2400)
    def el(n): return {"inputName": n, "input": {"expression": "None", "outputIndex": 0, "inputName": "None", "mask": 0, "maskR": 0, "maskG": 0, "maskB": 0, "maskA": 0}}
    setp(cu, {"Inputs": [el("None") for _ in PINS]})
    setp(cu, {"Inputs": [el(n) for n, t in PINS], "Code": CODE, "OutputType": "CMOT_Float3", "Description": DESC,
              "AdditionalOutputs": [{"outputName": "OutOpacity", "outputType": "CMOT_Float1"}]})
    wires = {"Base": (base, baseo), "Op": (opac, opaco), "A": (smp, "A"), "WS": (wstr, ""), "Dir": dirsrc, "T": (tm, ""),
             "Tint": (pnodes["StormTint"], ""), "Cover": (pnodes["StormCover"], ""), "Glow": (pnodes["StormGlow"], ""),
             "LColor": (pnodes["LightningColor"], ""), "LRate": (pnodes["LightningRate"], ""), "LBright": (pnodes["LightningBrightness"], ""),
             "LScale": (pnodes["LightningScale"], ""), "CloudOp": (cop, "")}
    for pin, src in wires.items():
        conn(src[0], src[1], cu, pin)
    T(MT + "connect_to_output", {"expression": cu, "output_name": "", "material_property": "MP_EmissiveColor"})
    T(MT + "connect_to_output", {"expression": cu, "output_name": "OutOpacity", "material_property": "MP_Opacity"})
    T(MT + "recompile", {"material_or_function": MAT})
    T(AS + "save_assets", {"asset_paths": [MAT["refPath"].split(".")[0]]})
    log.append("removed %%d, added the storm node with %%d parameters" %% (removed, len(PARAMS)))
    return {"log": log, "outs": [str(output_of("MP_EmissiveColor")[0]), str(output_of("MP_Opacity"))]}
'''


def hlsl(path):
    args = ", ".join(f"{t} {n}" for n, t in PINS) + ", inout float OutOpacity"
    open(path, "w").write(f"float3 SlonkStorm({args})\n{{\n{CODE}\n}}\n\nfloat4 PS() : SV_Target {{ float o = 0; return float4(SlonkStorm(1,1,1,1,float3(0,0,1),1,1,1,1,1,1,1,1,1,o), o); }}\n")
    print("wrote", path)


def build():
    import mcp
    script = SCRIPT % {"name": NAME, "desc": DESC, "pins": PINS, "code": CODE, "params": PARAMS}
    r = mcp.tool("editor_toolset.toolsets.programmatic.ProgrammaticToolset", "execute_tool_script", {"script": script})
    print(json.dumps(r, default=str)[:3000])


if __name__ == "__main__":
    if len(sys.argv) > 2 and sys.argv[1] == "--hlsl":
        hlsl(sys.argv[2])
    else:
        build()
