"""Rebuild just the drive and repair materials with UnrealEditor-Cmd."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import combat

for material in combat.DRIVE_MATERIALS:
    combat.circuit_mask(material)
combat.plating()
