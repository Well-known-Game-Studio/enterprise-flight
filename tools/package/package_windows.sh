#!/bin/bash
# Package the game for Windows: cook, build, stage and archive it, put the licence and the credits beside it, look for
# what must not be in it, and zip it.
#
#   tools/package/package_windows.sh <version> [out dir]     # e.g. 0.1.0; out dir defaults to unreal/Saved/Package
#
# A Development build, not Shipping: the console, where every `ship` command is typed, is only in those. Close every
# editor and game of this project first. Needs the engine at UE_ROOT (default C:/Program Files/Epic Games/UE_5.8).
set -u
VERSION=${1:?usage: package_windows.sh <version> [out dir]}
HERE=$(cd "$(dirname "$0")" && pwd -W)
REPO=$(cd "$HERE/../.." && pwd -W)
OUT=${2:-$REPO/unreal/Saved/Package}
UE=${UE_ROOT:-C:/Program Files/Epic Games/UE_5.8}
NAME=enterprise-flight-v$VERSION-win64
mkdir -p "$OUT"
[ -e "$OUT/$NAME" ] && { echo "$OUT/$NAME is there already: move it away first"; exit 2; }

"$UE/Engine/Build/BatchFiles/RunUAT.bat" BuildCookRun -project="$REPO/unreal/Slonk.uproject" -noP4 -unattended -utf8output \
  -platform=Win64 -target=Slonk -clientconfig=Development -build -cook -stage -pak -iostore -compressed -prereqs -nodebuginfo \
  -archive -archivedirectory="$OUT/$NAME.staged" > "$OUT/$NAME.log" 2>&1
CODE=$?
grep -E "BUILD (SUCCESSFUL|FAILED)|AutomationTool exiting|Cook Diagnostics|Error:" "$OUT/$NAME.log" | sort | uniq -c | sort -rn | head -40
[ $CODE -eq 0 ] || { echo "not packaged (exit $CODE), see $OUT/$NAME.log"; exit $CODE; }
mv "$OUT/$NAME.staged/Windows" "$OUT/$NAME" && rmdir "$OUT/$NAME.staged"

# What goes with it.
cp "$REPO/LICENSE" "$OUT/$NAME/LICENSE.txt"
cp "$REPO/unreal/Content/UI/Fonts/OFL.txt" "$OUT/$NAME/Antonio-OFL.txt"
sed "s/@VERSION@/$VERSION/g" "$HERE/README.txt" > "$OUT/$NAME/README.txt"

# What must not: anybody's saves, logs or settings, sources, symbols.
BAD=$(cd "$OUT/$NAME" && find . \( -name '*.sav' -o -name '*.log' -o -name '*.pdb' -o -name '*.cpp' -o -name '*.h' -o -name '*.uproject.user' -o -path '*/Saved/*' \) | head)
[ -z "$BAD" ] || { echo "these should not be in it:"; echo "$BAD"; exit 3; }
if grep -rlaiF "$(whoami)" "$OUT/$NAME" --include='*.txt' --include='*.json' --include='*.ini' | head -3 | grep .; then echo "somebody's name is in it (above)"; exit 3; fi

(cd "$OUT" && rm -f "$NAME.zip" && /c/Windows/System32/tar.exe -a -cf "$NAME.zip" "$NAME")
ls -la "$OUT/$NAME.zip"; (cd "$OUT" && sha256sum "$NAME.zip" | tee "$NAME.zip.sha256")
