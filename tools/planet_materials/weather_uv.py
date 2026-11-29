"""The ray-marched cloud layer's weather map carried on between its makings (M_SlonkVolumetricCloud).

The weather moves (PlanetWeather.h): each world's map is made again every so often for the game's time then, and
between its makings the materials carry it on round each latitude by the patterns' drift there (WeatherDrift: a
column of the drift by latitude, sixteen bits of 0.5 + drift / 8 over R and G) for WeatherAdvect radians of the wind's
travel since it was made (APlanetBody::GetWeatherAdvect; ASlonkGameMode sets both on the layer). This patches the
layer's WeatherUV node, which works out where its global pattern (the map) is read: its inputs set to D (kept as it
was wired), Drift and Adv, and its code to the cloud shell's (cloud_storms.py's UV_CODE, so the two carry the map
alike and agree at the hand-over). Safe to run again. Run with the Slonk editor open and no play session:

  python tools/planet_materials/weather_uv.py
"""
import json, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cloud_storms import UV_CODE

NAME = "M_SlonkVolumetricCloud"

SCRIPT = r'''
import json
MT = "editor_toolset.toolsets.material.MaterialTools."
OB = "editor_toolset.toolsets.object.ObjectTools."
AS = "editor_toolset.toolsets.asset.AssetTools."
MAT = {"refPath": "/Game/Slonk/Materials/%(name)s.%(name)s"}
UV_CODE = %(uvcode)r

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

def run():
    log = []
    uv = None; pattern = None; removed = 0
    for e in T(MT + "get_expressions", {"material_or_function": MAT}):
        cls = e["refPath"].split(":")[-1].rsplit("_", 1)[0]
        if cls == "MaterialExpressionCustom" and g(props(e, ["Description"]), "Description") == "WeatherUV": uv = e
        if cls == "MaterialExpressionTextureObjectParameter":
            p = props(e, ["ParameterName", "Texture", "SamplerType"])
            if g(p, "ParameterName") == "Layout_CloudGlobalPattern": pattern = p
            if g(p, "ParameterName") == "WeatherDrift":
                T(MT + "delete_expression", {"material_or_function": MAT, "expression": e}); removed += 1
        if cls == "MaterialExpressionScalarParameter" and g(props(e, ["ParameterName"]), "ParameterName") == "WeatherAdvect":
            T(MT + "delete_expression", {"material_or_function": MAT, "expression": e}); removed += 1
    if uv is None or pattern is None:
        return {"error": "no WeatherUV node or Layout_CloudGlobalPattern parameter", "log": log}
    dsrc = inputs(uv).get("D")
    if dsrc is None:
        return {"error": "WeatherUV has no direction wired to its D", "log": log}
    drift = add("MaterialExpressionTextureObjectParameter", -3000, 1400)
    setp(drift, {"ParameterName": "WeatherDrift", "Texture": g(pattern, "Texture"), "SamplerType": g(pattern, "SamplerType")})
    adv = add("MaterialExpressionScalarParameter", -3000, 1600)
    setp(adv, {"ParameterName": "WeatherAdvect", "DefaultValue": 0.0})
    def el(n): return {"inputName": n, "input": {"expression": "None", "outputIndex": 0, "inputName": "None", "mask": 0, "maskR": 0, "maskG": 0, "maskB": 0, "maskA": 0}}
    # (The editor sets an array's size or its elements in one call, not both: grown first, its D kept as it reads.)
    cur = g(props(uv, ["Inputs"]), "Inputs")
    if not cur:
        return {"error": "could not read WeatherUV's inputs", "log": log}
    first = cur[0]
    if len(cur) != 3:
        setp(uv, {"Inputs": [first] + [el("None") for _ in range(2)]})
    setp(uv, {"Inputs": [first, el("Drift"), el("Adv")], "Code": UV_CODE})
    conn(dsrc[0], dsrc[1], uv, "D")
    wired = {}
    for attempt in range(3):
        wired = inputs(uv)
        if "Drift" not in wired: log.append("Drift: " + str(conn(drift, "", uv, "Drift")))
        if "Adv" not in wired: log.append("Adv: " + str(conn(adv, "", uv, "Adv")))
        wired = inputs(uv)
        if "D" in wired and "Drift" in wired and "Adv" in wired: break
    log.append("WeatherUV inputs: " + ", ".join(sorted(wired.keys())) + "; as set: " + str(g(props(uv, ["Inputs"]), "Inputs"))[:600])
    if not ("D" in wired and "Drift" in wired and "Adv" in wired):
        return {"error": "WeatherUV's inputs would not wire", "log": log}
    T(MT + "recompile", {"material_or_function": MAT})
    T(AS + "save_assets", {"asset_paths": [MAT["refPath"].split(".")[0]]})
    log.append("removed %%d; WeatherUV carried by the drift" %% removed)
    return {"log": log}
'''


def build():
    import mcp
    script = SCRIPT % {"name": NAME, "uvcode": UV_CODE}
    r = mcp.tool("editor_toolset.toolsets.programmatic.ProgrammaticToolset", "execute_tool_script", {"script": script})
    print(json.dumps(r, default=str)[:3000])


if __name__ == "__main__":
    build()
