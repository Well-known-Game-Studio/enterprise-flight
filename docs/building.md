# Building it, testing it, packaging it

[Back to the README](../README.md) · [All the docs](README.md)

## Opening the project

1. Install Unreal Engine 5.8 and a C++ toolchain for it.
2. Open `unreal/Slonk.uproject`, and build the `SlonkEditor` target when asked.
3. Open the `SpaceTest` map and press Play.

The Unreal project and module keep their first working name, Slonk.

| Where | What |
|---|---|
| `unreal/Source/Slonk` | the game's C++, and its tests in `Tests` |
| `unreal/Content/Slonk` | materials and the map, made by scripts |
| `tools/planet_materials` | the scripts that build the materials, one for each |
| `tools/land_bench`, `tools/perf` | the land on its own, outside the engine, and the terrain benchmark |
| `blender` | the scripts that build the bridge, the rooms and the ship's parts |
| `docs` | these pages, and the design of each system |

Nearly everything you see is made by code or by a script in this repository. The exceptions are in the [credits](../README.md#credits).

## Tests

There are about three hundred headless automation tests in `unreal/Source/Slonk/Tests`, for the crew, the missions, the fleet, the land, the weather, the animals, the cities and the panels. On a Mac `tools/run_tests.sh` runs them with no window, or one system of them (`tools/run_tests.sh Slonk.Fleet`). On Windows, from PowerShell in the repository's folder:

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\unreal\Slonk.uproject" -unattended -nullrhi -nosplash -ExecCmds="Automation RunTests Slonk.Fleet; Quit" -TestExit="Automation Test Queue Empty" -log
```

One system takes a minute; all of them (`Slonk`) take about an hour, most of it spent making land.

What each covers, and how to look at a thing in the game, is in [testing.md](testing.md).

## Packaging

Packaged builds for Windows are on the [releases page](https://github.com/Well-known-Game-Studio/enterprise-flight/releases): unpack one and run `Slonk.exe`.

`tools/package/package_windows.sh 0.1.0` cooks, builds and zips the game for Windows into `unreal/Saved/Package`, with the licence and the credits beside it, and refuses if a save, a log or a name got into it. It is a Development build, because only those have the console. Everything in `unreal/Content` is cooked: nearly all of it is loaded by its path, from code, where the cooker cannot see it. Engine content loaded that way is listed by folder in `unreal/Config/DefaultGame.ini`.

A packaged game is not quite the editor's: its actors come out of the level in another order, objects are named by counting down, and the engine mends less for itself. So nothing may be rolled from an object's name or from the order actors are met in, and a mesh made in code has to be whole (`ProcMeshBuild.h`). To find such a difference, run the same `-SlonkScript` in both and compare the logs line by line.

## How each system was designed

The design documents were written before the code, and are kept up with it: [missions](missions-design.md), [crew](crew-design.md), [exploration](exploration-design.md), [fleet](fleet-design.md), [frontier](frontier-design.md), [interiors](interiors-design.md), [time](time-design.md), [panels](ui-design.md).
