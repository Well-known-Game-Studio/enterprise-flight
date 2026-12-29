"""Puts what is see-through and far off in the sky under this world's weather: the cloud shells, air and rings of other worlds, the
auroras, the nebulae and the glow, disks and thrown-off gas of stars.

The engine draws what is see-through in one of several places in the frame, and by default (after the depth of field) that is
later than M_PP_Fog, the clouds' flashes (M_PP_CloudFlash, M_PP_GiantFlash) and the rest of what this project lays over the
scene before it. So a moon behind an overcast was hidden, but its clouds, whose material does lay the overcast back over
them, showed as a pale pattern where fog and the haze of rain lie over that overcast and not over them. Drawn before it (Before
DOF) they are fogged as the sky behind them is. All of them, or none: what is drawn before is under what is drawn after,
whichever is the nearer. What hangs in the air near by (steam, dust, rain, shields, engines) stays after, and a wormhole's mouth,
which replaces what is behind it.

The builders of those that have one ask for it too; the rest were built by hand. Safe to run again. Run with the Slonk
editor open and no play session:

  python tools/planet_materials/sky_pass.py [--off]
"""
import json, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

SKY = ["M_PlanetClouds", "M_PlanetAtmosphere", "M_PlanetRings", "M_PlanetAurora", "M_PlanetAuroraSky", "M_IcePlume", "M_Nebula",
       "M_StarGlow", "M_StarCorona", "M_StarDisk", "M_StarJet", "M_AccretionDisk", "M_BlackHole", "/Game/Slonk/FX/M_StarEjecta"]
FOGGED = {"bUseTranslucencyVertexFog": True, "bComputeFogPerPixel": True, "bApplyCloudFogging": True}


def ref(name):
    return {"refPath": f"{name}.{name.rsplit('/', 1)[1]}"} if name.startswith("/") else M(name)


def build(on=True):
    want = "MTP_BeforeDOF" if on else "MTP_AfterDOF"
    for name in SKY:
        was = getp(ref(name), ["TranslucencyPass", "bApplyCloudFogging"])
        print(name, "log was", json.dumps(was))
        if was.get("TranslucencyPass") != want or not was.get("bApplyCloudFogging"):
            setp(ref(name), {"TranslucencyPass": want, **FOGGED})
            print(name, "log now", json.dumps(getp(ref(name), ["TranslucencyPass", "bApplyCloudFogging"])))
            finish(ref(name))


if __name__ == "__main__":
    build("--off" not in sys.argv[1:])
