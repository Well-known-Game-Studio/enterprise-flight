"""What the packaged game needs of the hull's mesh and the editor does without: its points, read as the game starts (they
say where the floodlights, the windows and the thrusters go). A cooked mesh keeps them for the graphics card alone unless
it is told to. Run once, with the GUI editor closed; the mesh is saved only if it is changed:

    UnrealEditor-Cmd Slonk.uproject -ExecutePythonScript=tools/package/prepare_assets.py -unattended -nosplash -nullrhi
"""
import unreal

path = "/Game/Enterprise/1701-a"
mesh = unreal.load_asset(path)
# Read first, or the mesh is saved with the box Nanite's build puts round it, 3 % too long, and not its points' own.
mesh.get_static_mesh_description(0)
was = mesh.get_editor_property("allow_cpu_access")
if not was:
    mesh.set_editor_property("allow_cpu_access", True)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh, only_if_is_dirty=False)
box = mesh.get_bounding_box()
unreal.log(f"PREPARE {path}: allow_cpu_access {was} -> {mesh.get_editor_property('allow_cpu_access')}, "
           f"from {box.min.x:.1f} to {box.max.x:.1f} cm")
