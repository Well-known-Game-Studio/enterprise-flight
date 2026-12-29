"""Build the Romulan transition materials after generating M_Hull_Plated with aztec.py."""
from pathlib import Path
import unreal as ue

root = "/Game/Slonk/Materials/Plating/"
assets, graph, prop = ue.EditorAssetLibrary, ue.MaterialEditingLibrary, ue.MaterialProperty

# Shared local wavefront. At phase zero the entire hull survives the cut.
wave = """
float3 q = P / max(HullLength,1.);
float t = CloakPhase;
float wave = sin(26.*q.y + 15.*q.z + 11.*t) + .55*sin(62.*q.z - 21.*q.x - 17.*t);
// Interference breaks up the leading edge without screen-door dithering.
float bend = sin(47.*q.x + 93.*q.z + 2.6*wave + 13.*t);
float filaments = sin(133.*q.y - 84.*q.z + 4.*bend - 29.*t);
// Reserve the end of the cycle for the wake, after even the stern has gone.
float d = .50 - .66*q.x + .13*q.z + .032*wave - 1.87*(t-.14)
          + .015*bend + .010*filaments;
float gate = smoothstep(.105,.23,t)*(1.-smoothstep(.67,1.,t));
float edge = exp(-abs(d)*11.)*gate;
float pulse = RevealWeight * exp(-pow(abs(t-.687)*9.,2.));
"""

def build(field):
    name = "M_Cloak_Field" if field else "M_Cloak_Hull"
    path = root + name
    if assets.does_asset_exist(path):
        mat = assets.load_asset(path)
        mask = graph.get_material_property_input_node(mat, prop.MP_EMISSIVE_COLOR)
        custom, = graph.get_inputs_for_material_expression(mat, mask)
        assert isinstance(custom, ue.MaterialExpressionCustom)
    else:
        if field:
            mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(
                name, root.rstrip("/"), ue.Material, ue.MaterialFactoryNew())
            mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
            mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
        else:
            mat = assets.duplicate_asset(root+"M_Hull_Plated", path)
            mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_MASKED)

        def node(cls, x, y):
            return graph.create_material_expression(mat, cls, x, y)
        inputs = {"P": node(ue.MaterialExpressionLocalPosition, -1540, 2000)}
        for i, (key, value) in enumerate([("HullLength",135300.), ("CloakPhase",0.)]):
            param = node(ue.MaterialExpressionScalarParameter, -1540, 2200+i*175)
            param.set_editor_property("parameter_name", key)
            param.set_editor_property("default_value", value)
            inputs[key] = param
        if field:
            for i, key in enumerate(["ScreenPosition", "SceneColor", "PixelNormalWS", "CameraVectorWS"]):
                inputs[key] = node(getattr(ue, "MaterialExpression"+key), -1540, 2600+i*175)
        custom = node(ue.MaterialExpressionCustom, -1020, 2090)
        custom.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT4)
        pins = []
        for key in inputs:
            pin = ue.CustomInput()
            pin.set_editor_property("input_name", key)
            pins.append(pin)
        custom.set_editor_property("inputs", pins)
        for key, src in inputs.items():
            assert graph.connect_material_expressions(src,"",custom,key), key
        opacity = prop.MP_OPACITY if field else prop.MP_OPACITY_MASK
        for alpha, target in [(False,prop.MP_EMISSIVE_COLOR),(True,opacity)]:
            mask = node(ue.MaterialExpressionComponentMask,-510,2090+175*alpha)
            for ch in "rgba":
                mask.set_editor_property(ch,(ch=="a")==alpha)
            assert graph.connect_material_expressions(custom,"",mask,"")
            assert graph.connect_material_property(mask,"",target)
    # Upgrade existing R67 graphs in place, keeping the plated input connections.
    pins = list(custom.get_editor_property("inputs"))
    if not any(str(pin.get_editor_property("input_name")) == "RevealWeight" for pin in pins):
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", "RevealWeight")
        custom.set_editor_property("inputs", pins + [pin])
        reveal = graph.create_material_expression(mat, ue.MaterialExpressionScalarParameter, -1540, 3490)
        reveal.set_editor_property("parameter_name", "RevealWeight")
        reveal.set_editor_property("default_value", 0.)
        assert graph.connect_material_expressions(reveal, "", custom, "RevealWeight")
    if not field:
        mat.set_editor_property("dither_opacity_mask", True)
    code = wave + ("""
float rim = pow(1.-saturate(abs(dot(PixelNormalWS,CameraVectorWS))),2.);
// A broad lens distortion with smaller waves tracking the curved hull.
float trail = smoothstep(-.035,.12,-d);
float2 uv = ScreenPosition.xy;
float2 flow = float2(sin(12.*q.z+17.*t+wave),cos(13.*q.x-16.*t+bend));
float2 ripple = float2(sin(93.*uv.y+24.*t+wave),cos(71.*uv.x-23.*t+wave));
float2 border = min(uv,1.-uv);
float2 offset = (flow+.31*ripple)*float2(.58,1.)*(.013+.022*edge+.014*rim+.012*pulse)
                * gate*saturate(min(border.x,border.y)*24.);
float3 bg = DecodeSceneColorForMaterialNode(ViewportUVToBufferUV(saturate(uv+offset)));
float gleam = .76+.16*wave+.17*filaments;
float3 ice = float3(.31,.80,1.)*(.085+.36*rim+.72*edge)*gleam;
float3 flare = float3(.42,1.,.79)*pulse*(.21+1.6*rim)*gleam;
float alpha = gate*trail*(.49+.37*rim);
return float4(lerp(SceneColor.rgb,bg,.95)+ice+flare,alpha);
""" if field else """
float3 tint = lerp(float3(.18,.57,1.),float3(.62,1.,.84),edge);
float crest = exp(-abs(d-.063)*32.);
float3 light = tint*edge*(1.65+.42*wave+.23*filaments);
light += RevealWeight*gate*float3(.43,1.,.81)*(3.5*crest+1.9*edge);
return float4(light,smoothstep(-.094,.11,d));
""")
    if not field:
        # The masked hull embeds a copy of the plating graph. Refresh it on rebuilds too.
        base = graph.get_material_property_input_node(mat, prop.MP_BASE_COLOR)
        plate, = graph.get_inputs_for_material_expression(mat, base)
        assert isinstance(plate, ue.MaterialExpressionCustom)
        plate.set_editor_property("code", Path(__file__).with_name("aztec.hlsl").read_text())
    custom.set_editor_property("code",code)
    graph.recompile_material(mat)
    assert assets.save_loaded_asset(mat,False)
    ue.log("Built "+path)

build(False)
build(True)
