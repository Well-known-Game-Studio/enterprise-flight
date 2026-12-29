"""Check selected Slonk translation units on Mac using a built editor's module flags.

Example from repo root (after building SlonkEditor):
    python3 tools/check_slonk_cpp.py VesselDesign.cpp SpaceTraffic.cpp Tests/SlonkStationTests.cpp

This catches narrowing and some shadowing hidden by normal Mac builds. The native
Windows check is tools/check_windows_build.bat. MSVC diagnoses additional cases.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

PROJECT = Path(__file__).resolve().parents[1] / "unreal"
MODULE = PROJECT / "Source/Slonk"
ENGINE = Path(os.getenv("UE_ROOT", "/Users/Shared/Epic Games/UE_5.8")) / "Engine/Source"


def editor_flags():
    directory = PROJECT / "Intermediate/Build/Mac/arm64/UnrealEditor/Development/Slonk"
    # Use a C++ compile action with the module definitions and shared precompiled header.
    for rsp in sorted(directory.glob("*.cpp.o.rsp"), key=lambda f: f.stat().st_mtime, reverse=True):
        lines = rsp.read_text().splitlines()
        if not any("Definitions.Slonk.h" in line for line in lines):
            continue
        if not any(line.startswith("-include-pch ") for line in lines):
            continue
        # Never write the editor's .o, .d or time trace files during this pass.
        return [line for line in lines if line != "-c" and not line.startswith(
            ('"', "-MD", "-MF", "-o ", "-ftime-trace", "-serialize-diagnostics"))]
    raise SystemExit("Build SlonkEditor Mac Development first to generate compiler flags.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sources", nargs="+", type=Path, help="C++ files relative to unreal/Source/Slonk")
    args = parser.parse_args()
    sources = [(MODULE / path).resolve() for path in args.sources]
    for path in sources:
        if MODULE not in path.parents or path.suffix != ".cpp" or not path.is_file():
            parser.error(f"Expected a Slonk .cpp file, got {path}")
    failed = False
    with tempfile.TemporaryDirectory() as temp:
        flags = Path(temp) / "syntax.rsp"
        flags.write_text("\n".join(editor_flags()))
        for path in sources:
            result = subprocess.run(["clang++", "@" + str(flags), "-fsyntax-only",
                                     "-fno-color-diagnostics", "-Wno-error", "-Wshadow-all",
                                     "-Wc++11-narrowing", str(path)], cwd=ENGINE,
                                    stderr=subprocess.PIPE, text=True)
            if result.returncode:
                print(result.stderr)
                failed = True
                continue
            # Engine and other modules also generate diagnostics with these stricter flags.
            for line in result.stderr.splitlines():
                if str(MODULE) + "/" in line and re.search(r"warning: .*\[-W(shadow.*|c\+\+11-narrowing)\]", line):
                    print(line)
                    failed = True
    print(f"Checked {len(sources)} translation units")
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
