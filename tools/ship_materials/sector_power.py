"""Refresh only the generated ship power circuits via UnrealEditor-Cmd."""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import combat

for material in combat.SECTOR_MATERIALS:
    combat.circuit_mask(material)
