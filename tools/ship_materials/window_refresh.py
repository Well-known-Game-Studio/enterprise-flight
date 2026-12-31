"""Refresh the window nodes in place with UnrealEditor-Cmd -run=pythonscript.
Keeps the existing plating, deflector and local damage material connections.
"""
from pathlib import Path
import unreal as ue


def refresh():
    source = Path(__file__).with_name("windows.hlsl").read_text()
    graph = ue.MaterialEditingLibrary
    updates = []
    for name in ("M_Hull", "Plating/M_Hull_Plated", "M_HullWindows"):
        mat = ue.EditorAssetLibrary.load_asset("/Game/Slonk/Materials/" + name)
        nodes = [graph.get_material_property_input_node(mat, ue.MaterialProperty.MP_EMISSIVE_COLOR)]
        found, seen = [], set()
        while nodes:
            node = nodes.pop()
            if not node or node in seen:
                continue
            seen.add(node)
            if (isinstance(node, ue.MaterialExpressionCustom)
                    and node.get_editor_property("description") == "procedural windows"):
                found.append(node)
            nodes.extend(graph.get_inputs_for_material_expression(mat, node))
        if len(found) != 1:
            raise RuntimeError(f"{name} has {len(found)} procedural window nodes")
        updates.append((mat, found[0]))
    for mat, node in updates:
        node.set_editor_property("code", source)
        graph.recompile_material(mat)
        if not ue.EditorAssetLibrary.save_loaded_asset(mat, False):
            raise RuntimeError(f"Cannot save {mat.get_name()}")
        ue.log(f"Updated windows in {mat.get_name()}")


if __name__ == "__main__":
    refresh()
