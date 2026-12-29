"""Build the Starfleet dish and grille materials in the Unreal Python commandlet with the Slonk project."""
import unreal as ue

FOLDER = "/Game/Slonk/Materials/Starfleet"
# Local Y and Z in centimetres. Attenuate the radial grooves as they become
# subpixel so the bowl remains steady during an approach.
DISH = """
float2 q = float2(P.y / max(WidthCm,1.), (P.z - CenterZ) / max(HeightCm,1.));
float r = length(q);
float falloff = 1.0 - smoothstep(0.04,1.03,r);
float pixel = max(length(ddx(q)),length(ddy(q)));
float grooves = cos(36.0 * atan2(q.y,q.x+0.00001));
float fade = (1.0-smoothstep(0.02,0.07,pixel))*smoothstep(0.32,0.89,r);
float3 light = lerp(float3(0.024,0.094,0.23),float3(0.058,0.53,1.0),falloff);
light += float3(0.126,0.15,0.14) * exp(-10.0*r*r);
return light * (1.0+0.14*fade*grooves) * Intensity;
"""


# The grille stays at its mean intensity when one row is too small to resolve.
GRILLE = """
float2 uv = abs(2.0 * P - 1.0);
float phase = (P.y-0.5)*Rows;
float footprint = fwidth(phase);
float wave = 0.5+0.5*cos(6.2831853*phase);
float stripe = smoothstep(0.51,0.91,wave);
float glow = lerp(stripe,0.35,smoothstep(0.18,0.72,footprint));
float edge = uv.x + 0.075*uv.y*uv.y;
float aa = max(0.008,fwidth(edge));
float taper = 1.0-smoothstep(0.976-aa,0.976+aa,edge);
return float3(0.022,0.29,0.74)*Intensity*glow*taper + float3(0.015,0.026,0.045);
"""


def build(name, code, coordinates, params):
    assets = ue.EditorAssetLibrary
    graph = ue.MaterialEditingLibrary
    mat = assets.load_asset(FOLDER + "/" + name) if assets.does_asset_exist(FOLDER + "/" + name) else None
    if mat:
        graph.delete_all_material_expressions(mat)
    else:
        mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(
            name, FOLDER, ue.Material, ue.MaterialFactoryNew())
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    node = graph.create_material_expression(mat, ue.MaterialExpressionCustom, -430, 0)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT3)
    sources = {"P": graph.create_material_expression(mat, coordinates, -850, -180)}
    for i, (label, default) in enumerate(params):
        param = graph.create_material_expression(mat, ue.MaterialExpressionScalarParameter, -850, i*170)
        param.set_editor_property("parameter_name", label)
        param.set_editor_property("default_value", default)
        sources[label] = param
    pins = []
    for label in sources:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", label)
        pins.append(pin)
    node.set_editor_property("inputs", pins)
    for label, source in sources.items():
        assert graph.connect_material_expressions(source, "", node, label)
    assert graph.connect_material_property(node, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)
    graph.recompile_material(mat)
    assert assets.save_loaded_asset(mat, False)
    ue.log("Built Starfleet " + name)


build("M_Deflector", DISH, ue.MaterialExpressionLocalPosition,
      [("WidthCm", 793.), ("HeightCm", 793.), ("CenterZ", -1586.), ("Intensity", 12.)])
build("M_NacelleGrille", GRILLE, ue.MaterialExpressionTextureCoordinate,
      [("Rows", 5.), ("Intensity", 26.)])
