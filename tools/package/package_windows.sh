#!/bin/bash
# Package the game for Windows: cook, build, stage and archive it, put the licence and the credits beside it, look for
# what must not be in it, and zip it.
#
#   tools/package/package_windows.sh <version> [out dir]     # e.g. 0.1.0; out dir defaults to unreal/Saved/Package
#
# A Development build, not Shipping: the console, where every `ship` command is typed, is only in those. Close every
# editor and game of this project first. Needs the engine at UE_ROOT (default C:/Program Files/Epic Games/UE_5.8).
#
# The compiler writes the sources' full paths into the program, and with them the name of whoever's folder they are in. So
# the project is built under a drive letter of its own (DRIVE, default S:), which stands for the repository meanwhile.
set -euo pipefail
VERSION=${1:?usage: package_windows.sh <version> [out dir]}
HERE=$(cd "$(dirname "$0")" && pwd -W)
REPO=$(cd "$HERE/../.." && pwd -W)
mkdir -p "${2:-$REPO/unreal/Saved/Package}"
OUT=$(cd "${2:-$REPO/unreal/Saved/Package}" && pwd -W)
UE=${UE_ROOT:-C:/Program Files/Epic Games/UE_5.8}
DRIVE=${DRIVE:-S:}
NAME=enterprise-flight-v$VERSION-win64
LOG="$OUT/$NAME.log"
for d in "$OUT/$NAME" "$OUT/$NAME.staged"; do [ ! -e "$d" ] || { echo "$d is there already: move it away first"; exit 2; }; done
[ ! -e "$DRIVE/" ] || { echo "drive $DRIVE is in use: give another as DRIVE"; exit 2; }

MSYS_NO_PATHCONV=1 subst "$DRIVE" "$(cygpath -w "$REPO")"
trap 'MSYS_NO_PATHCONV=1 subst "$DRIVE" /D || true' EXIT
CODE=0
"$UE/Engine/Build/BatchFiles/RunUAT.bat" BuildCookRun -project="$DRIVE/unreal/Slonk.uproject" -noP4 -unattended -utf8output \
  -platform=Win64 -target=Slonk -clientconfig=Development -build -cook -stage -pak -iostore -compressed -prereqs -nodebuginfo \
  -archive -archivedirectory="$OUT/$NAME.staged" > "$LOG" 2>&1 || CODE=$?
{ grep -E "BUILD (SUCCESSFUL|FAILED)|AutomationTool exiting|Error:" "$LOG" || true; } | sort | uniq -c | sort -rn | awk 'NR <= 40'
[ $CODE -eq 0 ] || { echo "not packaged (exit $CODE), see $LOG"; exit $CODE; }
mv "$OUT/$NAME.staged/Windows" "$OUT/$NAME"
rmdir "$OUT/$NAME.staged"
[ -f "$OUT/$NAME/Slonk.exe" ] || { echo "no Slonk.exe in $OUT/$NAME"; exit 3; }

# What goes with it.
cp "$REPO/LICENSE" "$OUT/$NAME/LICENSE.txt"
cp "$REPO/unreal/Content/UI/Fonts/OFL.txt" "$OUT/$NAME/Antonio-OFL.txt"
sed "s/@VERSION@/$VERSION/g" "$HERE/README.txt" > "$OUT/$NAME/README.txt"
# (The programs the readme tells one to run: the engine has renamed its own before.)
for f in $(grep -oE '[A-Za-z0-9_.\-]+\.exe' "$OUT/$NAME/README.txt" | tr '\\' '/' | sort -u); do
  [ -f "$OUT/$NAME/$f" ] || { echo "the readme names $f, which is not in $OUT/$NAME"; exit 3; }
done

# What must not: anybody's saves, logs or settings, sources, symbols, the name of whoever packaged it (in one byte a letter
# or two; the paks are compressed, and are not looked into).
BAD=$(cd "$OUT/$NAME" && find . \( -name '*.sav' -o -name '*.log' -o -name '*.pdb' -o -name '*.cpp' -o -name '*.h' -o -path '*/Saved/*' \) | awk 'NR <= 10')
[ -z "$BAD" ] || { echo "these should not be in it:"; echo "$BAD"; exit 3; }
ME=$(whoami); WIDE=$(printf '%s' "$ME" | sed 's/./&\\x00/g')
CODE=0; NAMED=$(LC_ALL=C grep -rlaiP "$ME|$WIDE" "$OUT/$NAME") || CODE=$?   # (1: in none of them; more: it could not look)
[ $CODE -le 1 ] || { echo "could not look for the name of this account (grep: $CODE)"; exit 3; }
[ -z "$NAMED" ] || { echo "the name of this account is in:"; echo "$NAMED"; exit 3; }

(cd "$OUT" && rm -f "$NAME.zip" && /c/Windows/System32/tar.exe -a -cf "$NAME.zip" "$NAME")
(cd "$OUT" && sha256sum "$NAME.zip" > "$NAME.zip.sha256" && ls -la "$NAME.zip" && cat "$NAME.zip.sha256")
