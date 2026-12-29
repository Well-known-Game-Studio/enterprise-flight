"""Generate the expanding sensor wave and its short-lived hull echo with Unreal Python."""
import unreal as ue

folder = "/Game/Slonk/Materials/Plating"
name = "M_SensorSweep"
path = folder + "/" + name
graph = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary
mat = assets.load_asset(path) if assets.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(
    name, folder, ue.Material, ue.MaterialFactoryNew())
graph.delete_all_material_expressions(mat)
mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_ADDITIVE)
mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided", True)

def node(cls, x, y):
    return graph.create_material_expression(mat, cls, x, y)

sources = {"P": node(ue.MaterialExpressionLocalPosition, -1150, -530),
           "N": node(ue.MaterialExpressionPixelNormalWS, -1150, -300),
           "Eye": node(ue.MaterialExpressionCameraVectorWS, -1150, -100)}
for i, key in enumerate(("Progress", "EchoLength")):
    src = node(ue.MaterialExpressionScalarParameter, -1150, 100+180*i)
    src.set_editor_property("parameter_name", key)
    src.set_editor_property("default_value", 0.)
    sources[key] = src

custom = node(ue.MaterialExpressionCustom, -580, 0)
custom.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT3)
pins = []
for key in sources:
    pin = ue.CustomInput()
    pin.set_editor_property("input_name", key)
    pins.append(pin)
custom.set_editor_property("inputs", pins)
for key, src in sources.items():
    assert graph.connect_material_expressions(src, "", custom, key)
custom.set_editor_property("code", """
float t = saturate(Progress);
float incidence = saturate(abs(dot(N,Eye)));
float edge = pow(1.-incidence,3.);
if (EchoLength > 0.) {
    float3 q = P/EchoLength;
    float front = q.x - .64 + 1.45*t + .022*sin(48.*q.y+11.*t);
    float band = exp(-abs(front)*26.);
    float ribs = pow(.5+.5*cos(186.*q.z+7.*t),6.);
    float fade = smoothstep(0.,.13,t)*(1.-smoothstep(.47,1.,t));
    return float3(.13,.82,1.)*fade*(.038+.32*edge+.095*ribs+band*(.55+edge));
}
float3 v = normalize(P);
float a = atan2(v.y,v.x);
float z = abs(v.z);
float ring = exp(-z*120.)+.42*exp(-abs(z-.05)*170.);
float marks = smoothstep(.74,.87,cos(96.*a))*exp(-abs(z-.024)*74.);
float fans = pow(.5+.5*cos(6.*a-4.*t),6.);
float fade = smoothstep(.0,.075,t)*(1.-smoothstep(.66,1.,t));
return float3(.13,.69,1.)*fade*(ring*(1.1+fans)+.66*marks+edge*.58+.027*fans);
""")
assert graph.connect_material_property(custom, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)
opacity = node(ue.MaterialExpressionConstant, -470, 300)
opacity.set_editor_property("r", 1.)
assert graph.connect_material_property(opacity, "", ue.MaterialProperty.MP_OPACITY)
graph.recompile_material(mat)
assert assets.save_loaded_asset(mat, False)
ue.log("Built " + path)
