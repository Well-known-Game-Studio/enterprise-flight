"""Rebuild the cabin and conduit material, then update projected windows in place."""
from pathlib import Path
import sys
import unreal as ue

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import combat
import window_refresh


def refresh():
    name = "M_CabinGlass"
    combat.build(name, (HERE / "cabin_glass.hlsl").read_text(),
                 dict(PanelUV="TextureCoordinate", Clock="Time", GlowColor=[1., .8, .5],
                      Intensity=14., LayoutSeed=0., Occupancy=.76, Cycle=105.))
    mat = ue.EditorAssetLibrary.load_asset(combat.ROOT + "/" + name)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", True)
    combat.circuit_mask(name)
    window_refresh.refresh()


if __name__ == "__main__":
    refresh()
