"""Generate the opaque Borg surface with UnrealEditor-Cmd -run=pythonscript."""
from pathlib import Path
import sys
import unreal as ue

here = Path(__file__).resolve().parent
sys.path.insert(0, str(here))
import combat


def build():
    name = 'M_BorgStructure'
    path = combat.ROOT + '/' + name
    graph, assets, prop = combat.graph, combat.assets, combat.prop
    mat = assets.load_asset(path) if assets.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(
        name, combat.ROOT, ue.Material, ue.MaterialFactoryNew())
    assert mat
    graph.delete_all_material_expressions(mat)

    def node(kind, x, y, **attrs):
        obj = graph.create_material_expression(mat, getattr(ue, 'MaterialExpression' + kind), x, y)
        for key, value in attrs.items():
            obj.set_editor_property(key, value)
        return obj

    shader = node('Custom', -990, 0, description='Borg structural layers',
                  code=combat.NOISE + (here / 'borg.hlsl').read_text(),
                  output_type=ue.CustomMaterialOutputType.CMOT_FLOAT4)
    sources = dict(P=node('LocalPosition', -1360, -200),
                   PanelScale=node('ScalarParameter', -1360, 0, parameter_name='PanelScale', default_value=400./300000.),
                   HullColor=node('VectorParameter', -1360, 160, parameter_name='HullColor',
                                  default_value=ue.LinearColor(.055, .068, .063, 1.)))
    # One hull-local power source per face, ordered -X, +X, -Y, +Y, -Z, +Z.
    for i in range(6):
        key = f'Feed{i}'
        sources[key] = node('VectorParameter', -1360, 360 + 170*i, parameter_name=key,
                            default_value=ue.LinearColor(0., 0., 0., 1.))
    pins = []
    for key in sources:
        pin = ue.CustomInput()
        pin.set_editor_property('input_name', key)
        pins.append(pin)
    shader.set_editor_property('inputs', pins)
    for key, src in sources.items():
        assert graph.connect_material_expressions(src, '', shader, key)
    for alpha in (False, True):
        mask = node('ComponentMask', -755, 210*alpha, r=not alpha, g=not alpha, b=not alpha, a=alpha)
        assert graph.connect_material_expressions(shader, '', mask, '')
        if alpha:
            tint = node('Constant3Vector', -710, 390, constant=ue.LinearColor(.074, 1., .24, 1.))
            light = node('Multiply', -500, 220)
            assert graph.connect_material_expressions(mask, '', light, 'A')
            assert graph.connect_material_expressions(tint, '', light, 'B')
            assert graph.connect_material_property(light, '', prop.MP_EMISSIVE_COLOR)
        else:
            assert graph.connect_material_property(mask, '', prop.MP_BASE_COLOR)
    for i, (key, value) in enumerate([('Roughness', .62), ('Metallic', .48), ('Specular', .36)]):
        param = node('ScalarParameter', -430, -540+160*i, parameter_name=key, default_value=value)
        assert graph.connect_material_property(param, '', getattr(prop, 'MP_' + key.upper()))
    combat.circuit_mask(name)


if __name__ == '__main__':
    build()
