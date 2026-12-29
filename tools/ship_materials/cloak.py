"""Build the Romulan transition materials after generating M_Hull_Plated with aztec.py."""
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
float d = .51 - .76*q.x + .16*q.z + .036*wave - 1.36*(t-.115)
          + .019*bend + .012*filaments;
float gate = smoothstep(.10,.24,t)*(1.-smoothstep(.78,1.,t));
float edge = exp(-abs(d)*13.)*gate;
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
    code = wave + ("""
float rim = pow(1.-saturate(abs(dot(PixelNormalWS,CameraVectorWS))),2.);
float trail = smoothstep(.0,.026,-d)*(1.-smoothstep(.12,.82,-d));
float2 uv = ScreenPosition.xy;
float2 ripple = float2(sin(117.*uv.y+21.*t+wave), cos(82.*uv.x-19.*t+wave));
float2 offset = ripple*(.003+.008*edge+.004*rim)*gate;
float3 bg = DecodeSceneColorForMaterialNode(ViewportUVToBufferUV(saturate(uv+offset)));
float glint = (.055+.29*rim+.78*edge)*(.84+.21*wave+.12*filaments);
float alpha = gate*trail*(.46+.35*rim);
return float4(lerp(SceneColor.rgb,bg,.91)+float3(.36,.85,1.)*glint,alpha);
""" if field else """
float3 tint = lerp(float3(.16,.62,1.),float3(.64,1.,.82),edge);
return float4(tint*edge*(2.45+.49*wave+.24*filaments), step(0.,d));
""")
    custom.set_editor_property("code",code)
    graph.recompile_material(mat)
    assert assets.save_loaded_asset(mat,False)
    ue.log("Built "+path)

build(False)
build(True)
