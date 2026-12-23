# The land bench

Works a square of our land out as water would leave it, outside the engine, and compares it with the land as it is. See `docs/research/terrain-realism.md`.

1. Dump squares from the lab: a line such as `rmA dir:0.245081,0.847553,-0.470732 64 dump` in `unreal/Saved/LandLab/focus.txt`, then run `Lab.Land.Atlas`. They go to `unreal/Saved/LandLab/dumps`.
2. Build: `clang++ -O2 -std=c++17 -D_USE_MATH_DEFINES -D_CRT_SECURE_NO_WARNINGS -D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH range.cpp -o range.exe`
3. Run: `shape.exe <square>.bin <out prefix>`: the method the game uses (`LandShape.cpp`), a valley's ground at a time. It writes maps and views, and prints the measures. `shape.cpp` builds the same way. (Its settings are the bench's; the game's, tuned since, are in `FLandShapeTune`.)
4. `range.exe` is the first try, a whole square at a time, kept to compare: `range.exe <square>.bin <out prefix> creepn=2 creep=0.12`. It writes maps and views of both, and prints the measures.
5. `python seam.py creepn=2 creep=0.12` compares two windows made apart; `python skel.py creepn=2 creep=0.12 sig=2500 sigw=5000 sigl=1500` does the same with the main valleys laid first. `seam2.py` compares wider windows with `shape.exe`; `relief.py` the relief before and after (the squares as they were in `old/`).
