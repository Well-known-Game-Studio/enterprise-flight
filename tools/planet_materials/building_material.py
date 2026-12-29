"""Builds M_Building, the material of the settlements' buildings (BuildingMeshes.h, laid out by PlanetCities.h). Its Custom
node only calls unreal/Shaders/Building.ush, so the look is tuned in the .ush alone (the game compiles it as it loads); the
builder is run again only when the node's inputs change.

Every building is a unit mesh scaled to its lot, so what the shader needs to work in metres comes with the instance
(APlanetBody::UpdateCities): custom data 0-2 its size, 3 its kind (the index of EBuildingKind: a fire burns, a footing has no
windows), 4 how far its foot is under the ground, 5 a number of its own, 0..1, the same however often its town is built
again. And with the mesh: UV0 along its wall and UV1 half the wall's length (x a share of the width, y of the depth), UV2 the
heights the wall runs between, UV3 what the surface is of. Who lives on the world (Civilization.h) sets, per planet, through
the MID (APlanetBody::ApplyBuildingParams):
    ToneA, ToneB    the walls: each building takes a colour between the two (adobe, stone, brick, concrete, white)
    LeafColor       the living green of their world, which their trees and roof gardens wear
    LightColor      their night lights: firelight, lamps, sodium, warm white, cool white, a living teal or violet
    WindowLit       the share of windows lit at night
    WindowGlow      how bright
    Organic         1 grown rather than built: a ribbed shell, light in soft bands round it
    Age             ETechAge's index: what the walls are of and how their windows are cut
    BodyScale       how big its people are to us: their storeys, their bays and their doors
    Ruin            1 burned out, its people gone: no pane in a window nor a light behind it, soot and dust on what is left
    LampsLit        the share of the streets' lamps that burn: what falls of their light on the walls (WindowGlow has it in it)
SunDirectionLocal is the star's direction (APlanetBody::UpdateCities), so the windows light on the night side.

Run with the editor open and no play session:  python3 tools/planet_materials/building_material.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

NAME = "M_Building"

CODE = r"""
// The building's axes in the world (each the length of its scale: made unit), and all there is to know in them. A normal
// carried back into the instance's own frame is stretched by its scale: a roof came out as a wall, and had the windows.
const float3 X = normalize(Ax), Y = normalize(Ay), Z = normalize(Az);
const float3 Nw = normalize(N), Vw = normalize(V), Lw = normalize(Sun);
const FSlonkBdOut O = SlonkBuilding(LP / 100.0, max(Size, 0.01), Sink, Seed, Kind, float4(UV0, UV1), float4(UV2, UV3),
    float3(dot(Nw, X), dot(Nw, Y), dot(Nw, Z)), float3(dot(Vw, X), dot(Vw, Y), dot(Vw, Z)), float3(dot(Lw, X), dot(Lw, Y), dot(Lw, Z)),
    saturate(-dot(Z, Lw) * 5.0 + 0.3), Time, ToneA, ToneB, LightColor, WindowLit, WindowGlow, Organic, Age, BodyScale, Leaf, LampsLit, Ruin);
Base = O.Base; Rough = O.Rough; Spec = O.Spec; Metal = O.Metal;
Nrm = normalize(X * O.N.x + Y * O.N.y + Z * O.N.z);
return O.Emis;
"""
SCALARS = (("WindowLit", 0.55), ("WindowGlow", 12.0), ("Organic", 0.0), ("Age", 3.0), ("BodyScale", 1.0), ("LampsLit", 1.0), ("Ruin", 0.0))
VECTORS = (("SunDirectionLocal", "Sun", (1.0, 0.0, 0.0)), ("ToneA", "ToneA", (0.52, 0.48, 0.44)), ("ToneB", "ToneB", (0.78, 0.76, 0.72)), ("LightColor", "LightColor", (1.0, 0.8, 0.5)), ("LeafColor", "Leaf", (0.36, 0.46, 0.2)))


def build():
    wipe(NAME)
    g = G(NAME, {"bUsedWithInstancedStaticMeshes": True, "bTangentSpaceNormal": False})
    pins = ["LP", "Size", "Kind", "Sink", "Seed", "N", "V", "Ax", "Ay", "Az", "UV0", "UV1", "UV2", "UV3", "Time"] + [p for _, p, _ in VECTORS] + [n for n, _ in SCALARS]
    e = g.custom(CODE, pins, "CMOT_Float3", "building", includes=["/Slonk/Building.ush"],
                 extra_outputs=(("Base", "CMOT_Float3"), ("Rough", "CMOT_Float1"), ("Spec", "CMOT_Float1"), ("Metal", "CMOT_Float1"), ("Nrm", "CMOT_Float3")))
    g.c(g.node("LocalPosition"), e, "LP")
    g.c(g.node("PerInstanceCustomData3Vector", {"DataIndex": 0, "ConstDefaultValue": {"R": 0, "G": 0, "B": 0, "A": 0}}), e, "Size")
    for i, pin in ((3, "Kind"), (4, "Sink"), (5, "Seed")):
        g.c(g.node("PerInstanceCustomData", {"DataIndex": i, "ConstDefaultValue": 0.0}), e, pin)
    g.c(g.node("VertexNormalWS"), e, "N")
    g.c(g.node("CameraVectorWS"), e, "V")
    for way, pin in (((1.0, 0.0, 0.0), "Ax"), ((0.0, 1.0, 0.0), "Ay"), ((0.0, 0.0, 1.0), "Az")):
        c = g.node("Constant3Vector", {"Constant": {"R": way[0], "G": way[1], "B": way[2], "A": 0.0}})
        t = g.node("Transform", {"TransformSourceType": "TRANSFORMSOURCE_Instance", "TransformType": "TRANSFORM_World"})
        g.c(c, t, ""); g.c(t, e, pin)
    for i in range(4):
        g.c(g.texcoord(i), e, f"UV{i}")
    g.c(g.node("Time"), e, "Time")
    for n, pin, v in VECTORS:
        # (A vector parameter's float4 is not reliable over the MCP: its colour alone.)
        g.c(mask(g, g.vec(n, v), r=True, gg=True, b=True), e, pin)
    for n, v in SCALARS:
        g.c(g.scalar(n, v), e, n)
    g.out(e, "MP_EmissiveColor")
    g.out(e, "MP_BaseColor", "Base")
    g.out(e, "MP_Roughness", "Rough")
    g.out(e, "MP_Specular", "Spec")
    g.out(e, "MP_Metallic", "Metal")
    g.out(e, "MP_Normal", "Nrm")
    g.finish()


if __name__ == "__main__":
    build()
