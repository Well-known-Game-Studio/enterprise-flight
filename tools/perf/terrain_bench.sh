#!/bin/bash
# The terrain benchmark (docs/research/terrain-rendering.md, section 6): flies tools/perf/terrain_flight.txt in the game
# and summarizes what it measured, phase by phase, with tools/perf/summarize.py.
#
#   tools/perf/terrain_bench.sh <tag> [fixed|real] [runs]
#
#   fixed  (the default) -benchmark -fps=60: every frame is a 60th of a second of the game's time however long it takes,
#          so each run flies the same frames; for the cost of a frame and of a chunk.
#   real   the game's own clock: for how long the ground takes to catch up (latency, queue, detail debt) as a player sees.
#   runs   how many times to fly it (3 by default); the summary takes the median of the runs' medians.
#
# Environment:
#   EXEC="slonk.Planet.HoldSpin 1;r.Shadow.Virtual.Cache 0"  console commands run before the flight (an A/B)
#   TRACE=0   no Unreal Insights trace (nor its export);  CSV=0  no CSV profiler capture
#   BASELINE=<a tag's directory>  the summary compares against that run's
#   RES=1920x1080  the offscreen resolution
#
# Writes Saved/PerfBench/<tag>/run<N>/ (report.json, game.log, flight.utrace, timers_<phase>.csv, the CSV capture) and
# Saved/PerfBench/<tag>/summary.md. Windows (Git Bash); the game is the editor's -game, as the captures are.
#
# The game writes the player's save slots as it runs: they are copied aside first and put back after (any slot the run
# made is removed), and each run starts with none, so every run flies the same new game (a frontier's stations, a
# mission's impactors, or what the run before saved, would each change the scene). The run refuses to start while a
# Slonk editor or game is up (it locks the module's DLL). Only the CSV captures a run makes are taken into its folder.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
U="$ROOT/unreal"
PROJ="$U/Slonk.uproject"
UE="${UE_ROOT:-C:/Program Files/Epic Games/UE_5.8}"
EDITOR="$UE/Engine/Binaries/Win64/UnrealEditor.exe"
INSIGHTS="$UE/Engine/Binaries/Win64/UnrealInsights.exe"
PY="$UE/Engine/Binaries/ThirdParty/Python3/Win64/python.exe"
TAG=${1:?usage: terrain_bench.sh <tag> [fixed|real] [runs]}
MODE=${2:-fixed}
RUNS=${3:-3}
RES=${RES:-1920x1080}
TRACE=${TRACE:-1}
CSV=${CSV:-1}
OUT="$U/Saved/PerfBench/$TAG"
SG="$U/Saved/SaveGames"
PHASES="Arrive,Orbit,Descent,LowFlight,FastFlight,Ground"
win() { cygpath -w "$1"; }

# A run's trace, its timers by phase exported headless: every thread, the game thread and the render thread. (The
# export's file names take forward slashes: Insights reads a backslash in them as an escape.)
export_timers() {
  local RD=$1 M
  [ -f "$RD/flight.utrace" ] || return 0
  M=$(cygpath -m "$RD")
  : > "$RD/insights.txt"
  for spec in "timers *" "game GameThread" "render RenderThread*"; do
    read -r name threads <<< "$spec"
    printf 'TimingInsights.ExportTimerStatistics "%s/%s_{region}.csv" -threads=%s -timers=* -region=%s -sortBy=TotalInclusiveTime\n' "$M" "$name" "$threads" "$PHASES" >> "$RD/insights.txt"
  done
  timeout 900 "$INSIGHTS" "-OpenTraceFile=$(win "$RD/flight.utrace")" -NoUI -AutoQuit "-ABSLOG=$(win "$RD/insights.log")" "-ExecOnAnalysisCompleteCmd=@=$(win "$RD/insights.txt")" > /dev/null 2>&1
  echo "$TAG $(basename "$RD"): $(ls "$RD"/timers_*.csv 2>/dev/null | wc -l) phases' timers exported"
}
# (EXPORT_ONLY=1: export the existing runs' traces again and summarize, flying nothing.)
if [ "${EXPORT_ONLY:-0}" = 1 ]; then
  for RD in "$OUT"/run*; do export_timers "$RD"; done
  "$PY" -I "$HERE/summarize.py" "$OUT" ${BASELINE:+--baseline "$BASELINE"} > "$OUT/summary.md"
  RC=$?; [ "$RC" = 0 ] && echo "$TAG: summary in $OUT/summary.md" || echo "$TAG: the summary failed ($RC)"
  exit "$RC"
fi

# One benchmark at a time (two would share the save slots): a lock taken before anything is looked at, held to the end.
mkdir -p "$U/Saved/PerfBench"
LOCK="$U/Saved/PerfBench/.lock"
mkdir "$LOCK" 2> /dev/null || { echo "$TAG: another benchmark holds $LOCK (or one that did not finish left it: remove it once none runs)"; exit 7; }
trap 'rmdir "$LOCK" 2> /dev/null' EXIT
if powershell -NoProfile -Command "if (Get-CimInstance Win32_Process -Filter \"Name = 'UnrealEditor.exe'\" | Where-Object { \$_.CommandLine -like '*Slonk.uproject*' }) { exit 1 }"; then :; else
  echo "$TAG: a Slonk editor or game is running; close it first"; exit 3; fi
# (A backup a run that did not finish left behind may hold the player's only copies: never overwritten.)
LEFT=$(ls -d "$U/Saved/PerfBench"/*/saves_backup 2> /dev/null | head -1)
[ -z "$LEFT" ] || { echo "$TAG: a backup of the save slots is still in $LEFT, from a run that did not finish: check the slots against it, put back any that need it, and remove it before running again"; exit 4; }
mkdir -p "$OUT"
printf 'mode %s, %s runs, %s, EXEC="%s", %s\n' "$MODE" "$RUNS" "$RES" "${EXEC:-}" "$(git -C "$ROOT" rev-parse --short HEAD)" > "$OUT/settings.txt"

# The save slots, aside: every one copied and checked against itself before anything runs (a backup that fails would
# otherwise let the restore below delete the slots it did not hold).
BK="$OUT/saves_backup"
mkdir -p "$BK" "$SG" || { echo "$TAG: no backup folder at $BK: not started"; exit 4; }
ORIG=$(cd "$SG" && md5sum *.sav 2>/dev/null)
if ls "$SG"/*.sav > /dev/null 2>&1; then cp "$SG"/*.sav "$BK/" || { echo "$TAG: the save slots could not be copied to $BK: not started"; exit 4; }; fi
SUMS=$(cd "$BK" && md5sum *.sav 2>/dev/null)
[ "$SUMS" = "$ORIG" ] || { echo "$TAG: the backup in $BK does not match the save slots: not started"; exit 4; }
# (Put back and checked on the way out, however it ends; the backup let go of only once the slots match it, and a run
# whose slots do not fails, exit 8, whatever else it did.)
restore_saves() {
  local RC=$?
  for f in "$SG"/*.sav; do [ -e "$f" ] || continue; [ -f "$BK/$(basename "$f")" ] || rm -f "$f"; done
  cp "$BK"/*.sav "$SG/" 2>/dev/null
  if [ "$(cd "$SG" && md5sum *.sav 2>/dev/null)" = "$SUMS" ]; then echo "$TAG: save slots restored and verified"; rm -rf "$BK"
  else echo "$TAG: SAVE SLOTS NOT RESTORED CLEANLY: the copies are in $BK"; RC=8; fi
  rmdir "$LOCK" 2> /dev/null
  exit $RC
}
trap restore_saves EXIT

W=${RES%x*}; H=${RES#*x}
# (A tag run again with fewer runs: the old runs' folders let go of, so the summary reads this set alone.)
rm -rf "$OUT"/run*
MISSING=0
for ((r = 1; r <= RUNS; r++)); do
  RD="$OUT/run$r"; rm -rf "$RD"; mkdir -p "$RD"
  # (No save slots: a new game each run. The player's are in $BK, put back on the way out.)
  rm -f "$SG"/*.sav
  # The flight, with the A/B's commands first, the report into the run's directory and, without CSV, no capture.
  {
    echo "wait 2"
    # (The ground detail as the game's default, whatever the player's saved setting: the A/B's own commands after it.)
    echo "exec slonk.Scatter.FarLevels 3"
    IFS=';' read -ra CMDS <<< "${EXEC:-}"
    for c in "${CMDS[@]}"; do [ -n "${c// }" ] && echo "exec $c"; done
    while IFS= read -r l; do
      l=${l%$'\r'}
      if [ "$l" = "perf report" ]; then echo "perf report $(win "$RD/report.json")"
      elif [ "$CSV" = 0 ] && [[ $l == "exec csvprofile"* ]]; then :
      else echo "$l"; fi
    done < "$HERE/terrain_flight.txt"
  } > "$RD/flight.txt"
  ARGS=(-game -RenderOffscreen "-ResX=$W" "-ResY=$H" -ForceRes -NoSound -unattended -ModelContextProtocolPort=8097 "-log=PerfBench_${TAG}_$r.log" "-SlonkScript=$(win "$RD/flight.txt")")
  [ "$MODE" = fixed ] && ARGS+=(-benchmark -fps=60)
  # (No gpu channel: Insights 5.8's analysis crashed on this flight's GPU timestamps. The CSV capture has every GPU pass.)
  [ "$TRACE" != 0 ] && ARGS+=(-trace=cpu,frame,region,counters "-tracefile=$(win "$RD/flight.utrace")")
  [ "$CSV" != 0 ] && ARGS+=(-csvGpuStats)
  # (The CSV captures already there, left where they are: only those this run makes are taken.)
  CSVDIR="$U/Saved/Profiling/CSV"; mkdir -p "$CSVDIR"
  BEFORE=$(ls "$CSVDIR"/*.csv 2>/dev/null)
  echo "$TAG run $r: flying ($MODE)"
  START=$(date +%s)
  timeout 1500 "$EDITOR" "$(win "$PROJ")" "${ARGS[@]}" > /dev/null 2>&1
  echo "$TAG run $r: game exit $? after $(( $(date +%s) - START )) s"
  cp "$U/Saved/Logs/PerfBench_${TAG}_$r.log" "$RD/game.log" 2>/dev/null
  for f in "$CSVDIR"/*.csv; do [ -e "$f" ] || continue; grep -qxF "$f" <<< "$BEFORE" || mv "$f" "$RD/"; done
  [ -f "$RD/report.json" ] || { echo "$TAG run $r: NO REPORT (see $RD/game.log)"; MISSING=$((MISSING + 1)); }
  [ "$TRACE" != 0 ] && export_timers "$RD"
done

"$PY" -I "$HERE/summarize.py" "$OUT" ${BASELINE:+--baseline "$BASELINE"} > "$OUT/summary.md"
SUMRC=$?
[ "$SUMRC" = 0 ] && echo "$TAG: summary in $OUT/summary.md" || echo "$TAG: the summary failed ($SUMRC)"
# (A run that wrote no report fails the whole: its flight crashed or ran out of time. So does a summary that failed.)
[ "$MISSING" = 0 ] || { echo "$TAG: $MISSING of $RUNS runs wrote no report"; exit 5; }
[ "$SUMRC" = 0 ] || exit 6
