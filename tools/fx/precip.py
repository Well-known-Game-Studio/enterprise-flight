"""Builds what falls from the clouds about the camera: NS_Precip, its rain drawn as streaks and its snow, sleet or ash as
flakes, and the two materials they are drawn with, M_PrecipRain and M_PrecipFlake. The game keeps one component of the
system at the camera on the world it is close to (UPlanetPrecipComponent), its z up from the ground, and sets its user
parameters each frame (Precipitation.h works out what falls); this script is the only place the assets are authored.

The user parameters (the contract with the game's C++, Precipitation.h):
    User.RainRate   float, drops a second born in the ball (0 none)
    User.RainLife   float, s: how long a drop lives (1.5)
    User.RainFall   float, cm/s: how fast a drop falls, down the component's -z (100 to 900)
    User.RainSize   float, cm: a drop's streak's width (0.12 to 0.45)
    User.RainColor  LinearColor: a drop's tint, as a share of the sky's light on it; its alpha the opacity
    User.FlakeRate, User.FlakeLife (4), User.FlakeFall (50 to 300), User.FlakeSize (a flake's size, cm, 1.2 to 4.8),
    User.FlakeColor: the same for the flakes
    User.Radius     float, cm: the ball's radius about the component's origin (2500)
    User.Inner      float, cm: how near the origin the nearest are born (250)
    User.Wind       Vector, world cm/s: the air near the ground, which drops and flakes drift with
    User.Carry      Vector, world cm/s: the ground's own world velocity from the planet's spin (0 while it is held), given
                    to each in full at its birth (the camera rides the turning ground, as the drops do)
    User.Lead       Vector, world cm: how far ahead of the origin the ball is, the camera's way over the ground in half a
                    drop's life (no more than half the radius)
    User.CamVel     Vector, world cm/s: the camera's velocity, which a drop's streak is drawn against
    User.Streak     float, s: how long a streak is drawn for (0.045)
    User.Swirl      float, cm/s: how much a flake wanders (30)

Two GPU emitters simulating in world space, with fixed bounds about the component (6000 cm either way).

Rain: User.RainRate drops a second, each born in a ball about the component's origin, User.Lead ahead of it: in a
direction at random, as far out from User.Inner toward User.Radius as the square root of a random share, so they crowd
about the camera (their number in a cubic metre falling as the distance). A cylinder of even density down to the ground,
the first way tried, put a twentieth of them where they could be seen; as many at each distance (the number in a cubic
metre falling as its square) made a steady rain a downpour of near streaks. Each lives User.RainLife, fading in over its first tenth and out over its
last seventh, falling at 0.85 to 1.15 of User.RainFall down the component's z, carried by User.Wind and User.Carry. Its
streak is aligned with its velocity against the camera's (User.CamVel) and as long as it goes against the camera in
User.Streak (four widths at least); a far drop's streak is kept two pixels wide at least (at 1.25 mrad a pixel) and made
fainter by the square root of as much: a sprite thinner than a pixel misses most pixels' middles and is drawn as dashes
or not at all. Its colour is User.RainColor each frame (the light changes under it). At most 48000 out.

Flakes: the same ball, living User.FlakeLife, falling at 0.8 to 1.2 of User.FlakeFall, 0.6 to 1.4 of User.FlakeSize (two
pixels at least and fainter by the square root of as much, as a drop's streak is: a flake of a few mm 5 m off is half a
pixel), turned at random and spinning slowly; curl noise of User.Swirl makes them wander, and a drag pulls each back
toward its own fall in the wind at 1.5 a second. At most 32000 out.

The materials are translucent, unlit and light themselves as M_HerdDust does (the sky atmosphere's sun where the drop is,
as luminance of a surface of its colour, so they sit at the ground's exposure; lit translucency drew the dust maroon).
A drop is a thin bar across the sprite, tapered at its ends, lit by the sun's light where it is (it shows the bright sky
it refracts, so the game dims it to two fifths under a deck, as it does a white flake, which the bright overcast lights
whole); a flake is a soft blotch lit like a small ball from the component's up (dynamic parameter 0, written at its
birth). Both fade where they near the ground or the hull behind them (depth fade 40 cm), and are drawn after motion blur, at the full resolution, and marked
responsive: the temporal upscaler averaged the thin, fast streaks away (they have no motion vectors of their own),
leaving only the nearest few.

Run with the editor open and no play session, and none of the three assets there (delete their .uasset files first, with
the editor closed):  python3 tools/fx/precip.py
It makes the three assets, checks the system's compile state and stack issues, and saves them. It will not build over
them: deleted and made again in one editor session, M_PrecipRain came out calling the editor's undo as it loaded (the
ensure 'CurrentTransaction' in the editor's test runner) and the game, which has none, crashed loading it.
"""
import json, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
import mcp
import uemat
from uemat import G, T, AS, MT

FOLDER = "/Game/Slonk/FX"
MAT_RAIN = "M_PrecipRain"
MAT_FLAKE = "M_PrecipFlake"
SYS = "NS_Precip"
RAIN = "Rain"
FLAKES = "Flakes"
SYS_REF = {"refPath": f"{FOLDER}/{SYS}.{SYS}"}
NS = "NiagaraToolsets.NiagaraToolset_System"
NI = "NiagaraToolsets.NiagaraToolset_Info"

# ----------------------------------------------------------------------------------------------------------------------
# The materials.

RAIN_CODE = r"""
// Across the sprite (u) a thin bar, soft at its sides; along it (v) tapered at both ends.
float x = (UV.x - 0.5) * 2.0;
float across = exp(-x * x * 4.0);
float along = smoothstep(0.0, 0.2, UV.y) * smoothstep(1.0, 0.8, UV.y);
Opacity = saturate(A * across * along);
// A drop shows the bright sky it refracts more than the sun on it: the sun's light where it is, the air's colour through
// it included (the game dims it by only half under a deck), as luminance of a surface of its tint. A light of 1 without a
// sky atmosphere's sun (the preview).
float3 e = max(E.r, max(E.g, E.b)) > 0.0 ? E : float3(1.0, 1.0, 1.0);
return Col * e * 0.31830989;
"""

FLAKE_CODE = r"""
// The sprite's middle at 0, its edges at 1: a soft blotch, a little ragged by the flake's own random.
float2 c = UV * 2.0 - 1.0;
float ang = atan2(c.y, c.x);
float ph = Rnd * 6.2831853;
float rim = 1.0 + 0.15 * sin(ang * 5.0 + ph) + 0.08 * sin(ang * 3.0 - ph * 1.7);
float r = length(c) * 1.2 / rim;
float m = saturate(1.0 - r);
m = m * m * (3.0 - 2.0 * m);
Opacity = saturate(A * m);
// Lit as a small ball would be from the ground's up (dynamic parameter 0: the component's z at its birth), by the sky
// atmosphere's sun on a soft wrap and a quarter of it from the sky, as M_HerdDust lights its puffs.
float3 tx = Parameters.TangentToWorld[0];
float3 ty = Parameters.TangentToWorld[1];
float3 up = dot(Up, Up) > 0.01 ? normalize(Up) : Parameters.TangentToWorld[2];
float3 n = normalize(up + (c.x * tx + c.y * ty) * 0.6);
float3 l = dot(L, L) > 1e-6 ? normalize(L) : up;
float3 e = max(E.r, max(E.g, E.b)) > 0.0 ? E : float3(1.0, 1.0, 1.0);
float lit = saturate(dot(n, l) * 0.6 + 0.4);
return Col * e * (0.25 + 0.75 * lit) * 0.31830989;
"""


def strict(ts, tool, args):
    """The material toolset's calls, failing the build on any error instead of printing it and going on."""
    r = mcp.unwrap(mcp.call_tool("call_tool", {"toolset_name": ts, "tool_name": tool, "arguments": args}))
    if not isinstance(r, dict) or r.get("isError") or "error" in r or r.get("returnValue") is False:
        raise RuntimeError(f"{tool} failed: {json.dumps(r, default=str)[:1200]}")
    return r


def build_material(name, code, flake):
    uemat.MATERIAL_FOLDER = FOLDER
    global T
    uemat.T = strict
    T = strict
    T(MT, "create_material", {"folder_path": FOLDER, "asset_name": name})
    # Drawn after motion blur, at the full resolution, and marked responsive: thin, fast streaks with no motion vectors
    # of their own are otherwise averaged away by the temporal upscaler's history.
    g = G(name, {"BlendMode": "BLEND_Translucent", "ShadingModel": "MSM_Unlit", "TwoSided": False,
                 "bUsedWithNiagaraSprites": True, "TranslucencyPass": "MTP_AfterMotionBlur", "bEnableResponsiveAA": True})
    pc = g.node("ParticleColor")
    uv = g.texcoord(0)
    sun_dir = g.node("SkyAtmosphereLightDirection")
    sun_lux = g.node("SkyAtmosphereLightIlluminance")
    if flake:
        rnd = g.node("ParticleRandom")
        up = g.node("DynamicParameter", {"DefaultValue": {"R": 0.0, "G": 0.0, "B": 0.0, "A": 0.0}})
        e = g.custom(code, ["Col", "A", "UV", "Rnd", "Up", "L", "E"], "CMOT_Float3", "precip flake",
                     extra_outputs=(("Opacity", "CMOT_Float1"),))
        g.c(rnd, e, "Rnd")
        g.c(up, e, "Up", "RGB")
        g.c(sun_dir, e, "L")
    else:
        e = g.custom(code, ["Col", "A", "UV", "E"], "CMOT_Float3", "precip rain",
                     extra_outputs=(("Opacity", "CMOT_Float1"),))
    g.c(pc, e, "Col")
    g.c(pc, e, "A", "A")
    g.c(uv, e, "UV")
    g.c(sun_lux, e, "E")
    fade = g.node("DepthFade", {"FadeDistanceDefault": 40.0})
    g.c(e, fade, "Opacity", "Opacity")
    g.out(e, "MP_EmissiveColor")
    g.out(fade, "MP_Opacity")
    r = T(MT, "recompile", {"material_or_function": g.mat})
    if isinstance(r, dict) and r.get("isError"):
        raise RuntimeError(f"{name} failed to compile")
    print(f"  {name} compiled")
    return g.mat


# ----------------------------------------------------------------------------------------------------------------------
# The system: helpers over the Niagara toolset (as tools/fx/herd_dust.py has them).

LINKED = "/Script/NiagaraEditor.NiagaraExt_StackInputData_Linked"
HLSL = "/Script/NiagaraEditor.NiagaraExt_StackInputData_HlslExpression"
DYNAMIC = "/Script/NiagaraEditor.NiagaraExt_StackInputData_DynamicInput"
ENUM = "/Script/NiagaraEditor.NiagaraExt_StackInputData_Enum"
FLOAT = "/Script/Niagara.NiagaraFloat"
BOOL = "/Script/Niagara.NiagaraBool"
VEC2 = "/Script/CoreUObject.Vector2f"
VEC3 = "/Script/CoreUObject.Vector3f"
VEC4 = "/Script/CoreUObject.Vector4f"
COLOR = "/Script/CoreUObject.LinearColor"


def call(ts, tool, args):
    r = mcp.tool(ts, tool, args)
    if not isinstance(r, dict) or r.get("isError"):
        raise RuntimeError(f"{tool} failed: {json.dumps(r, default=str)[:1200]}")
    return r.get("returnValue")


def at(emitter, script="", module="", stack=(), renderer=-1):
    return {"system": SYS_REF, "emitterName": emitter, "scriptName": script, "moduleName": module,
            "rendererIndex": renderer, "inputNameStack": list(stack)}


def f(v): return (FLOAT, {"value": float(v)})
def b(v): return (BOOL, {"value": -1 if v else 0})
def link(name, typ): return (LINKED, {"linkedVariable": {"name": name, "type": {"classStructOrEnum": {"refPath": typ}}}})
def hlsl(expr): return (HLSL, {"hlslExpression": expr})
def dyn(asset): return (DYNAMIC, {"dynamicInputAsset": {"refPath": asset}})


_ENUMS = {}
def enum(path, display):
    """An enum input by its display name, looked up in the enum itself."""
    if path not in _ENUMS:
        _ENUMS[path] = json.loads(call(NI, "UEnum_Info", {"enum": {"refPath": path}}))
    info = _ENUMS[path]
    for v in info["Values"]:
        if v["DisplayName"] == display:
            return (ENUM, {"enum": {"refPath": path}, "enumName": f"{info['Name']}::{v['Name']}", "displayName": display})
    raise KeyError(f"{display} not in {path}")


def put(emitter, script, module, stack, value):
    if isinstance(stack, str):
        stack = [stack]
    call(NS, "SetStackInputData", {"stackInputRef": at(emitter, script, module, stack),
                                   "inputData": {"struct": {"refPath": value[0]}, "value": value[1]}})


def add_module(emitter, script, asset):
    rv = call(NS, "AddModule", {"moduleLocationRef": at(emitter, script), "moduleAsset": {"refPath": asset}})
    return rv["moduleName"]


def set_params(emitter, script, assignments):
    """A Set Parameters module writing each (variable, type, hlsl expression) in turn."""
    rv = call(NS, "AddSetParametersModule", {"moduleLocationRef": at(emitter, script), "parameters": [
        {"variable": {"name": name, "type": {"classStructOrEnum": {"refPath": typ}}}} for name, typ, _ in assignments]})
    mod = rv["moduleName"] if isinstance(rv, dict) and "moduleName" in rv else rv
    for name, _, expr in assignments:
        put(emitter, script, mod, name, hlsl(expr))
    return mod


def user_var(name, typ, value, desc):
    return {"name": name, "type": {"classStructOrEnum": {"refPath": typ}},
            "defaultValue": {"struct": {"refPath": typ}, "value": value}, "description": desc}


# ----------------------------------------------------------------------------------------------------------------------
# The system.

PS = "ParticleSpawnScript"
PU = "ParticleUpdateScript"
EU = "EmitterUpdateScript"
UP = "Engine.Owner.SystemZAxis"
# Born in a ball about the camera: the shape below gives a point evenly through the ball (its distance out the cube root of
# a random share of the radius), moved along its own direction so its distance from the inner radius to the outer goes as
# the square root of a random share (as many in each shell as its distance: their number in a cubic metre falls as the
# distance), and led ahead of the camera.
OUT = "(Particles.Position - Engine.Owner.Position)"
SPREAD = f"pow(saturate(length({OUT}) / User.Radius), 1.5)"
PLACE = f"Engine.Owner.Position + User.Lead + normalize({OUT} + float3(0.0, 0.0, 1e-3)) * (User.Inner + (User.Radius - User.Inner) * {SPREAD})"


def emitter(name, rate, life, fall, size, color, count, spread, kind):
    """One of the two emitters: born in the ball about the camera, falling, fading in and out over its life (see the
    docstring)."""
    call(NS, "AddEmitter", {"system": SYS_REF, "emitterName": name,
                            "templateEmitter": {"refPath": "/Niagara/DefaultAssets/Templates/Emitters/Minimal.Minimal"}})
    call(NS, "SetEmitterData", {"emitter": at(name), "emitterData": {"propertyValues": json.dumps({
        "SimTarget": "GPUComputeSim", "bLocalSpace": False, "CalculateBoundsMode": "Fixed",
        "FixedBounds": {"Min": {"X": -6000.0, "Y": -6000.0, "Z": -6000.0}, "Max": {"X": 6000.0, "Y": 6000.0, "Z": 6000.0}, "IsValid": True},
        "AllocationMode": "FixedCount", "PreAllocationCount": count})}})
    spawn_rate = add_module(name, EU, "/Niagara/Modules/Emitter/SpawnRate.SpawnRate")
    put(name, EU, spawn_rate, "SpawnRate", link(rate, FLOAT))

    # Born: its colour, its size, its material random, its life, at a point of the ball, falling down the component's z
    # at a share of its fall, with the wind and the ground's own way.
    put(name, PS, "InitializeParticle", "Color Mode", enum("/Niagara/Enums/ENiagara_ColorInitializationMode.ENiagara_ColorInitializationMode", "Direct Set"))
    put(name, PS, "InitializeParticle", "Color", link(color, COLOR))
    put(name, PS, "InitializeParticle", "Write Material Random", b(True))
    put(name, PS, "InitializeParticle", "Lifetime Mode", enum("/Niagara/Enums/ENiagara_LifetimeMode.ENiagara_LifetimeMode", "Direct Set"))
    put(name, PS, "InitializeParticle", "Lifetime", link(life, FLOAT))
    if kind == "flake":
        put(name, PS, "InitializeParticle", "Sprite Size Mode", enum("/Niagara/Enums/ENiagara_SizeScaleMode.ENiagara_SizeScaleMode", "Random Uniform"))
        put(name, PS, "InitializeParticle", "Uniform Sprite Size Min", hlsl(f"{size} * 0.6"))
        put(name, PS, "InitializeParticle", "Uniform Sprite Size Max", hlsl(f"{size} * 1.4"))
        put(name, PS, "InitializeParticle", "Sprite Rotation Mode", enum("/Niagara/Enums/ENiagara_SpriteRotationMode.ENiagara_SpriteRotationMode", "Random"))
    shape = add_module(name, PS, "/Niagara/Modules/Spawn/Location/V2/ShapeLocation.ShapeLocation")
    put(name, PS, shape, "Shape Primitive", enum("/Niagara/Enums/Location/ENiagara_LocationShapes.ENiagara_LocationShapes", "Sphere"))
    put(name, PS, shape, "Sphere Radius", link("User.Radius", FLOAT))
    # Spread out from the camera evenly by distance; each one's own fall, 1 -/+ the spread of its emitter's, from a random
    # of its own.
    set_params(name, PS, [
        ("Particles.Position", "/Script/Niagara.NiagaraPosition", PLACE),
        ("Particles.Velocity", VEC3,
         f"User.Wind + User.Carry - {UP} * {fall} * (1.0 + {spread} * (frac(Particles.MaterialRandom * 7919.0) * 2.0 - 1.0))"),
    ])
    if kind == "flake":
        # Its up at its birth into dynamic material parameter 0, which the material lights it by.
        up = add_module(name, PS, "/Niagara/Modules/Update/Material/DynamicMaterialParameters.DynamicMaterialParameters")
        put(name, PS, up, "Write Parameter Index 0", enum("/Niagara/Enums/Utility/ENiagara_DynamicMaterialParametersInputMode.ENiagara_DynamicMaterialParametersInputMode", "Vector + Float"))
        put(name, PS, up, "Index 0 Vector 1", link(UP, VEC3))

    # Each frame: the current particle state (the template's is an older version), then the look.
    call(NS, "RemoveModule", {"moduleToRemove": at(name, PU, "ParticleState")})
    add_module(name, PU, "/Niagara/Modules/Update/Lifetime/ParticleState.ParticleState")
    fade = "saturate(Particles.NormalizedAge * 10.0) * saturate((1.0 - Particles.NormalizedAge) * 7.0)"
    if kind == "rain":
        # The streak: along the drop's way against the camera's, as long as it goes against it in User.Streak, a pixel
        # wide at least (two pixels: a sprite thinner than one misses most pixels' middles and is drawn as dashes, or not at
        # all) and fainter by the square root of as much; its colour as the light has it now.
        rel = "(Particles.Velocity - User.CamVel)"
        width = "max(User.RainSize, length(Particles.Position - Engine.Owner.Position) * 0.0025)"
        set_params(name, PU, [
            ("Particles.SpriteAlignment", VEC3, f"normalize({rel} + float3(0.0, 0.0, 1e-4))"),
            ("Particles.SpriteSize", VEC2, f"float2({width}, max(length({rel}) * User.Streak, {width} * 4.0))"),
            ("Particles.Color", COLOR, f"float4(User.RainColor.rgb, User.RainColor.a * {fade} * sqrt(User.RainSize / {width}))"),
        ])
    else:
        # A slow spin, wander (curl noise), and a drag back toward its own fall in the wind; its size its own (0.6 to 1.4
        # of User.FlakeSize, from a random of its own), two pixels at least and fainter by the square root of as much, as a
        # drop's streak is; its colour as the light has it now.
        spin = add_module(name, PU, "/Niagara/Modules/Update/Orientation/SpriteRotationRate.SpriteRotationRate")
        put(name, PU, spin, "Rotation Rate", hlsl("(Particles.MaterialRandom - 0.5) * 120.0"))
        curl = add_module(name, PU, "/Niagara/Modules/Update/Forces/V2/CurlNoiseForce.CurlNoiseForce")
        put(name, PU, curl, "Noise Strength", link("User.Swirl", FLOAT))
        put(name, PU, curl, "Noise Frequency", f(30.0))
        own = f"(User.Wind + User.Carry - {UP} * User.FlakeFall * (1.0 + 0.2 * (frac(Particles.MaterialRandom * 7919.0) * 2.0 - 1.0)))"
        mine = "(User.FlakeSize * (0.6 + 0.8 * frac(Particles.MaterialRandom * 104729.0)))"
        seen = f"max({mine}, length(Particles.Position - Engine.Owner.Position) * 0.0025)"
        set_params(name, PU, [
            ("Particles.Velocity", VEC3, f"{own} + (Particles.Velocity - {own}) * exp(-1.5 * Engine.DeltaTime)"),
            ("Particles.SpriteSize", VEC2, f"float2({seen}, {seen})"),
            ("Particles.Color", COLOR, f"float4(User.FlakeColor.rgb, User.FlakeColor.a * {fade} * sqrt({mine} / {seen}))"),
        ])
    add_module(name, PU, "/Niagara/Modules/Solvers/SolveForcesAndVelocity.SolveForcesAndVelocity")


def build_system(rain_mat, flake_mat):
    call(NS, "CreateNiagaraSystem", {"assetName": SYS, "assetPath": FOLDER,
                                     "templateSystem": {"refPath": "/Niagara/DefaultAssets/DefaultSystem.DefaultSystem"}})
    for em in call(NS, "GetSystemSummary", {"system": SYS_REF})["emitters"]:
        call(NS, "RemoveEmitter", {"emitterToRemove": at(em["emitterName"])})
    call(NS, "AddUserVariables", {"system": SYS_REF, "variablesToAdd": [
        user_var("User.RainRate", FLOAT, {"value": 0.0}, "Drops a second born in the ball; 0 none."),
        user_var("User.RainLife", FLOAT, {"value": 1.5}, "How long a drop lives, s."),
        user_var("User.RainFall", FLOAT, {"value": 460.0}, "How fast a drop falls, cm/s."),
        user_var("User.RainSize", FLOAT, {"value": 0.2}, "A drop's streak's width, cm."),
        user_var("User.RainColor", COLOR, {"r": 0.75, "g": 0.8, "b": 0.88, "a": 0.3}, "A drop's tint as a share of the sky's light; its alpha the opacity."),
        user_var("User.FlakeRate", FLOAT, {"value": 0.0}, "Flakes a second born in the ball; 0 none."),
        user_var("User.FlakeLife", FLOAT, {"value": 4.0}, "How long a flake lives, s."),
        user_var("User.FlakeFall", FLOAT, {"value": 100.0}, "How fast a flake falls, cm/s."),
        user_var("User.FlakeSize", FLOAT, {"value": 0.5}, "A flake's size, cm."),
        user_var("User.FlakeColor", COLOR, {"r": 0.92, "g": 0.94, "b": 0.97, "a": 0.85}, "A flake's tint; its alpha the opacity."),
        user_var("User.Radius", FLOAT, {"value": 2500.0}, "The ball's radius about the component's origin, cm."),
        user_var("User.Inner", FLOAT, {"value": 250.0}, "How near the origin the nearest are born, cm."),
        user_var("User.Wind", VEC3, {"x": 0.0, "y": 0.0, "z": 0.0}, "The air near the ground, world cm/s."),
        user_var("User.Carry", VEC3, {"x": 0.0, "y": 0.0, "z": 0.0}, "The ground's own world velocity from the planet's spin, cm/s."),
        user_var("User.Lead", VEC3, {"x": 0.0, "y": 0.0, "z": 0.0}, "How far ahead of the origin the ball is born, world cm."),
        user_var("User.CamVel", VEC3, {"x": 0.0, "y": 0.0, "z": 0.0}, "The camera's velocity, world cm/s."),
        user_var("User.Streak", FLOAT, {"value": 0.045}, "How long a drop's streak is drawn for, s."),
        user_var("User.Swirl", FLOAT, {"value": 30.0}, "How much a flake wanders, cm/s."),
    ]})
    emitter(RAIN, "User.RainRate", "User.RainLife", "User.RainFall", "User.RainSize", "User.RainColor", 48000, 0.15, "rain")
    emitter(FLAKES, "User.FlakeRate", "User.FlakeLife", "User.FlakeFall", "User.FlakeSize", "User.FlakeColor", 32000, 0.2, "flake")
    # The drops as streaks along their way against the camera (their alignment, written above), facing it; the flakes
    # facing it. Neither sorted nor casting shadows.
    for name, mat, align in ((RAIN, rain_mat, "CustomAlignment"), (FLAKES, flake_mat, "Unaligned")):
        call(NS, "SetRendererData", {"renderer": at(name, renderer=0), "rendererData": {"propertyValues": json.dumps({
            "Material": mat["refPath"], "Alignment": align, "FacingMode": "FaceCamera",
            "SortMode": "None", "bCastShadows": False})}})
        rd = json.loads(call(NS, "GetRendererData", {"rendererRef": at(name, renderer=0)})["propertyValues"])
        got = rd["Material"]["refPath"] if isinstance(rd.get("Material"), dict) else rd.get("Material")
        if got != mat["refPath"] or rd.get("Alignment") != align:
            raise RuntimeError(f"{name}'s renderer: material {got}, alignment {rd.get('Alignment')}")


# ----------------------------------------------------------------------------------------------------------------------
# Checks.

# Stack issues that are expected and why. None so far: any issue fails the build.
EXPLAINED = {}


def check():
    cs = call(NS, "GetSystemCompileState", {"system": SYS_REF})
    print(f"  compile state: {cs['aggregateStatus']} (errors {cs['bHasErrors']}, warnings {cs['bHasWarnings']})")
    for s in cs.get("scripts", []):
        for ev in s.get("compileEvents", []):
            print(f"    {s['emitterName']}/{s['scriptName']} {ev['severity']}: {ev['message'][:300]}")
    si = call(NS, "GetStackIssues", {"system": SYS_REF})
    print(f"  stack issues: {si['numErrors']} errors, {si['numWarnings']} warnings, {si['numInfos']} infos")
    bad = []
    for i in si.get("issues", []):
        loc = i.get("location", {})
        where = f"{loc.get('emitterName')}/{loc.get('scriptName')}/{loc.get('moduleName')}"
        why = EXPLAINED.get(i["shortDescription"])
        print(f"    {i['severity']} {where}: {i['shortDescription']} - {i['longDescription'][:300]}" + (f"  [expected: {why}]" if why else ""))
        if not why:
            bad.append(i)
    if cs["bHasErrors"] or cs["aggregateStatus"] not in ("UpToDate", "UpToDateWithWarnings") or bad:
        raise RuntimeError("NS_Precip does not compile cleanly")


def build():
    have = [name for name in (SYS, MAT_RAIN, MAT_FLAKE) if T(AS, "exists", {"path": f"{FOLDER}/{name}"}).get("returnValue")]
    if have:
        raise RuntimeError(f"{', '.join(have)} already there: close the editor, delete their .uasset files under "
                           f"unreal/Content/Slonk/FX and run this in a fresh one (see the docstring)")
    print("==", MAT_RAIN, MAT_FLAKE)
    rain_mat = build_material(MAT_RAIN, RAIN_CODE, False)
    flake_mat = build_material(MAT_FLAKE, FLAKE_CODE, True)
    print("==", SYS)
    build_system(rain_mat, flake_mat)
    check()
    r = T(AS, "save_assets", {"asset_paths": [f"{FOLDER}/{MAT_RAIN}", f"{FOLDER}/{MAT_FLAKE}", f"{FOLDER}/{SYS}"]})
    if not isinstance(r, dict) or not r.get("returnValue"):
        raise RuntimeError(f"saving failed: {json.dumps(r, default=str)[:600]}")
    print("  saved", r.get("returnValue"))


if __name__ == "__main__":
    build()
