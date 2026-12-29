"""Generate new plated materials from the clean hull graphs using Unreal's Python commandlet."""
from pathlib import Path
import unreal as ue

SOURCE = "/Game/Slonk/Materials/"
OUTPUT = SOURCE + "Plating/"
GRAPH = ue.MaterialEditingLibrary
ASSETS = ue.EditorAssetLibrary
CODE = Path(__file__).with_suffix(".hlsl").read_text()
PROPS = ue.MaterialProperty
DEFAULTS = dict(PlateOrigin=(0, 0, 0), PlateForward=(1, 0, 0), PlateSide=(0, 1, 0),
                PlateUp=(0, 0, 1), PlateRadius=7100., PlateStrength=1., PlateContrast=.165,
                PlateGloss=.17, PlateTint=(.70, .93, 1.36), PlatePearl=.14, PlateCourses=10.,
                PlateSectors=48., PlateSeed=1., PlateRadial=1., PlateStyle=0., PlateShear=0.)


def build(source):
    dest = OUTPUT + source + "_Plated"
    if ASSETS.does_asset_exist(dest):
        mat = ASSETS.load_asset(dest)
        mask = GRAPH.get_material_property_input_node(mat, PROPS.MP_BASE_COLOR)
        custom, = GRAPH.get_inputs_for_material_expression(mat, mask)
        assert isinstance(custom, ue.MaterialExpressionCustom)
        custom.set_editor_property("code", CODE)
        GRAPH.recompile_material(mat)
        assert ASSETS.save_loaded_asset(mat, False)
        return mat
    mat = ASSETS.duplicate_asset(SOURCE + source, dest)
    assert mat
    def node(cls, x, y):
        return GRAPH.create_material_expression(mat, cls, x, y)
    sources = {"Original": GRAPH.get_material_property_input_node(mat, PROPS.MP_BASE_COLOR),
               "Rough": GRAPH.get_material_property_input_node(mat, PROPS.MP_ROUGHNESS),
               "P": node(ue.MaterialExpressionLocalPosition, -1640, -2640)}
    for i, (key, value) in enumerate(DEFAULTS.items()):
        vector = isinstance(value, tuple)
        cls = ue.MaterialExpressionVectorParameter if vector else ue.MaterialExpressionScalarParameter
        param = node(cls, -1680-(i//8)*350, -2440+(i%8)*195)
        param.set_editor_property("parameter_name", key)
        param.set_editor_property("group", "Hull plating")
        param.set_editor_property("default_value", ue.LinearColor(*value, 1.) if vector else value)
        sources[key] = param
    custom = node(ue.MaterialExpressionCustom, -1080, -1920)
    custom.set_editor_property("code", CODE)
    custom.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT4)
    pins = []
    for key in sources:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    custom.set_editor_property("inputs", pins)
    for key, src in sources.items():
        assert GRAPH.connect_material_expressions(src, "", custom, key), key
    for alpha, prop in [(False, PROPS.MP_BASE_COLOR), (True, PROPS.MP_ROUGHNESS)]:
        mask = node(ue.MaterialExpressionComponentMask, -440, -1800+int(alpha)*170)
        for ch in "rgba":
            mask.set_editor_property(ch, (ch == "a") == alpha)
        assert GRAPH.connect_material_expressions(custom, "", mask, "")
        assert GRAPH.connect_material_property(mask, "", prop)
    GRAPH.recompile_material(mat)
    assert ASSETS.save_loaded_asset(mat, False)
    ue.log("Plated " + dest)
    return mat


def preset(parent, name, values):
    dest = OUTPUT + "MI_" + name
    mat = ASSETS.load_asset(dest) if ASSETS.does_asset_exist(dest) else ue.AssetToolsHelpers.get_asset_tools().create_asset(
        "MI_" + name, OUTPUT.rstrip("/"), ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    GRAPH.set_material_instance_parent(mat, parent)
    for key, value in values.items():
        if isinstance(value, tuple):
            GRAPH.set_material_instance_vector_parameter_value(mat, key, ue.LinearColor(*value, 1.))
            color = GRAPH.get_material_instance_vector_parameter_value(mat, key)
            assert all(abs(a-b)<.0001 for a,b in zip(value,(color.r,color.g,color.b))), key
        else:
            # UE 5.8 returns false even after writing. Verify the stored value.
            GRAPH.set_material_instance_scalar_parameter_value(mat, key, value)
            assert abs(GRAPH.get_material_instance_scalar_parameter_value(mat, key)-value)<.0001, key
    GRAPH.update_material_instance(mat)
    assert ASSETS.save_loaded_asset(mat, False)


hull = build("M_Hull")
build("M_Constitution")
build("M_ConstitutionMasked")
preset(hull, "SweptArmour", dict(PlateStyle=1., PlateRadial=0., PlateCourses=14., PlateShear=.28,
                               PlateContrast=.30, PlateGloss=.23, PlateTint=(1.5, 1.1, .45),
                               HullColor=(.19, .31, .21), PlateSeed=19.))
preset(hull, "OverlappingScales", dict(PlateStyle=2., PlateRadial=.95, PlateCourses=8., PlateSectors=36.,
                                     PlateContrast=.26, PlateGloss=.22, PlateTint=(.44, 1.3, 1.4),
                                     HullColor=(.19, .34, .39), PlateSeed=7.))
