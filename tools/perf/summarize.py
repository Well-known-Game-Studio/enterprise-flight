"""Summarizes a terrain benchmark (tools/perf/terrain_bench.sh) as markdown on stdout. It reads three things for each run:
- the recorder's report (report.json, SlonkPerf.h), phase by phase;
- the CSV capture (GPU passes, GPU memory, hitches), cut by the same phases' regions;
- the Insights trace's timers, if they were exported.

    python summarize.py <bench dir> [--baseline <bench dir>]

A packaged flight directory with its own report.json and Profile CSV is also accepted.
Each figure is the median over the runs of that run's figure: its median, 95th centile or max over the phase's frames
or builds. With a baseline, each row shows the baseline's figure, this one's and the change.
"""
import csv
import glob
import json
import os
import re
import statistics
import sys

PHASES = ["Spawn", "Arrive", "Orbit", "Descent", "LowFlight", "FastFlight", "Beam", "Ground"]

# (label, key, statistic, unit): the rows of each phase's table from the recorder.
ROWS = [
    ("Frame", "Frame.ms", "median", "ms"),
    ("Frame p95", "Frame.ms", "p95", "ms"),
    ("Frame max", "Frame.ms", "max", "ms"),
    ("Game thread", "Frame.Game.ms", "median", "ms"),
    ("Game thread p95", "Frame.Game.ms", "p95", "ms"),
    ("Game thread max", "Frame.Game.ms", "max", "ms"),
    ("Render thread", "Frame.Render.ms", "median", "ms"),
    ("Render thread p95", "Frame.Render.ms", "p95", "ms"),
    ("Render thread max", "Frame.Render.ms", "max", "ms"),
    ("RHI thread", "Frame.RHI.ms", "median", "ms"),
    ("GPU", "Frame.GPU.ms", "median", "ms"),
    ("GPU p95", "Frame.GPU.ms", "p95", "ms"),
    ("Process memory max", "Process.UsedMB", "max", "MB"),
    ("Cloud authored scale", "Cloud.AuthoredScale", "median", ""),
    ("Cloud view scale", "Cloud.ViewScale", "median", ""),
    ("Terrain update (game thread)", "Terrain.UpdateView.ms", "median", "ms"),
    ("Terrain update p95", "Terrain.UpdateView.ms", "p95", "ms"),
    ("Chunk applied (game thread, each)", "Terrain.Apply.ms", "median", "ms"),
    ("Chunk applied max", "Terrain.Apply.ms", "max", "ms"),
    ("Chunks built", "Terrain.Build.ms", "count", ""),
    ("Build (worker, each)", "Terrain.Build.ms", "median", "ms"),
    ("Build p95", "Terrain.Build.ms", "p95", "ms"),
    ("Asked to applied", "Terrain.Latency.ms", "median", "ms"),
    ("Asked to applied p95", "Terrain.Latency.ms", "p95", "ms"),
    ("Asked to applied max", "Terrain.Latency.ms", "max", "ms"),
    ("  waiting for a launch slot", "Terrain.QueueWait.ms", "median", "ms"),
    ("  waiting for a launch slot p95", "Terrain.QueueWait.ms", "p95", "ms"),
    ("  waiting for a worker", "Terrain.WorkerWait.ms", "median", "ms"),
    ("  built, waiting for an upload slot", "Terrain.UploadWait.ms", "median", "ms"),
    ("Uploads a frame (max)", "Terrain.Uploads", "max", ""),
    ("Upload batch p95", "Terrain.UploadBatch.ms", "p95", "ms"),
    ("Upload batch max", "Terrain.UploadBatch.ms", "max", "ms"),
    ("Concurrent build limit", "Terrain.BuildLimit", "median", ""),
    ("Upload count limit", "Terrain.UploadLimit", "median", ""),
    ("Parked chunk target", "Terrain.ParkedLimit", "median", ""),
    ("Resident mesh slots max", "Terrain.ResidentMeshes", "max", ""),
    ("Idle mesh buffers discarded", "Terrain.Trimmed", "sum", ""),
    ("Chunks shown", "Terrain.Visible", "median", ""),
    ("Chunks shown max", "Terrain.Visible", "max", ""),
    ("Chunks built and kept", "Terrain.Built", "median", ""),
    ("Chunks built and kept max", "Terrain.Built", "max", ""),
    ("Deepest level shown", "Terrain.Deepest", "max", ""),
    ("Builds wanted (queue)", "Terrain.Pending", "median", ""),
    ("Builds wanted max", "Terrain.Pending", "max", ""),
    ("Drawn coarser than wanted (detail debt)", "Terrain.DetailDebt", "median", ""),
    ("Detail debt max", "Terrain.DetailDebt", "max", ""),
    ("Chunk and set flips", "Terrain.Flips", "sum", ""),
    ("Terrain configured again (every chunk rebuilt)", "Terrain.Resets", "count", ""),
    ("Scatter-carrying chunks rebuilt (times)", "Terrain.Rebuilds", "count", ""),
]
STAGES = ["Structure", "Slope", "Refine", "Scatter", "Motes", "Cover", "Mesh"]
# The CSV capture's columns, per phase: (label, column, statistic, unit).
CSV_ROWS = [
    ("Frames over 33 ms", "FrameTime", "over33", ""),
    ("Frames over 100 ms", "FrameTime", "over100", ""),
    ("Frames over 250 ms", "FrameTime", "over250", ""),
    ("Frames over 1 s", "FrameTime", "over1000", ""),
    ("Graphics pipeline misses", "PSO/PSOMisses", "sum", ""),
    ("Compute pipeline misses", "PSO/PSOComputeMisses", "sum", ""),
    ("Graphics PSO creation hitches", "PSO/GraphicsPSOHitch", "sum", ""),
    ("Graphics PSO hitch time", "PSO/GraphicsPSOHitchTime", "sum", "ms"),
    ("Compute PSO creation hitches", "PSO/ComputePSOHitch", "sum", ""),
    ("Compute PSO hitch time", "PSO/ComputePSOHitchTime", "sum", "ms"),
    ("GPU memory in use max", "GPUMem/LocalUsedMB", "max", "MB"),
]


def run_dirs(bench):
    if os.path.isfile(os.path.join(bench, "report.json")):
        return [bench]
    return sorted(os.path.dirname(p) for p in glob.glob(os.path.join(bench, "run*", "report.json")))


_TILE_WORK = re.compile(
    r"Land work (\d+)m tiles=(\d+) prefetch=(\d+) shape=([\d.]+)s snow=([\d.]+)s queued=([\d.]+)s waited=([\d.]+)s")
_TILE_WAIT = re.compile(
    r"waitterrain: .*?after ([\d.]+) s .*?under the pawn after ([\d.]+) s, on the screen after ([\d.]+) s"
    r".*?fine tiles: (\d+) made in ([\d.]+) s")


def first_refinement(directory):
    """First camera stop only. Later stops share the same cumulative tile counters."""
    path = os.path.join(directory, "stdout.log")
    if not os.path.isfile(path):
        return None, {}
    grids = {}
    with open(path, encoding="utf-8", errors="replace") as log:
        for line in log:
            if "waitterrain:" in line:
                m = _TILE_WAIT.search(line)
                if not m or "gave up" in line:
                    return None, {}
                full, pawn, screen, tiles, work = m.groups()
                return dict(full=float(full), pawn=float(pawn), screen=float(screen),
                            tiles=int(tiles), work=float(work)), grids
            if "Land work " not in line:
                continue
            m = _TILE_WORK.search(line)
            if m:
                size, tiles, prefetch, shape, snow, queued, waited = m.groups()
                # Multiple workers can log out of order.
                if int(tiles) > grids.get(int(size), {}).get("tiles", 0):
                    grids[int(size)] = dict(tiles=int(tiles), prefetch=int(prefetch), shape=float(shape),
                                            snow=float(snow), queued=float(queued), waited=float(waited))
    return None, {}


def print_refinement(bench):
    for rd in run_dirs(bench):
        stop, grids = first_refinement(rd)
        if not stop:
            continue
        print(f"## First refinement ({os.path.basename(os.path.normpath(rd))})\n")
        print(f"Pawn {stop['pawn']} s, screen {stop['screen']} s, full view {stop['full']} s. "
              f"{stop['tiles']} fine tiles completed in {stop['work']} aggregate worker seconds.\n")
        if grids:
            print("Latest periodic grid samples before the stop. Worker times overlap. "
                  "Prefetch counts starts, queue measures prefetch delay and wait measures blocking reads.\n")
            print("| Grid | Completed | Prefetch | Shape s | Snow s | Queue s | Wait s |\n"
                  "| --- | ---: | ---: | ---: | ---: | ---: | ---: |")
            for size, row in sorted(grids.items()):
                print(f"| {size} m | {row['tiles']} | {row['prefetch']} | {row['shape']} | "
                      f"{row['snow']} | {row['queued']} | {row['waited']} |")
            print()


def phase_names(runs):
    # Preserve the usual benchmark order, then include custom routes in flight order.
    recorded = dict.fromkeys(name for run in runs for name in run)
    return [ph for ph in PHASES if ph in recorded] + [ph for ph in recorded if ph not in PHASES]


def load_runs(bench):
    runs = []
    for rd in run_dirs(bench):
        path = os.path.join(rd, "report.json")
        with open(path, encoding="utf-8") as f:
            rep = json.load(f)
        runs.append({p["name"]: p for p in rep["phases"]})
    return runs


def figure(runs, phase, key, stat):
    vals = []
    for r in runs:
        p = r.get(phase)
        if not p:
            continue
        if key == "@seconds":
            vals.append(p["seconds"])
        elif key == "@frames":
            vals.append(p["frames"])
        elif key in p["keys"]:
            vals.append(p["keys"][key][stat])
        # Trimmed is sampled even on frames with no trims. Older builds lack this gauge.
        elif stat in ("count", "sum") and key != "Terrain.Trimmed":
            vals.append(0.0)
    return statistics.median(vals) if vals else None


def mean_of(runs, phase, key):
    """The mean over a key's values (its sum over its count), the median over runs."""
    vals = []
    for r in runs:
        p = r.get(phase)
        if p and key in p["keys"] and p["keys"][key]["count"]:
            vals.append(p["keys"][key]["sum"] / p["keys"][key]["count"])
    return statistics.median(vals) if vals else None


def rate_of(runs, phase, key):
    """A key's sum over the phase's seconds in each run, the median over runs (not the median sum over the median time)."""
    vals = []
    for r in runs or []:
        p = r.get(phase)
        if p and p.get("seconds"):
            vals.append((p["keys"][key]["sum"] if key in p["keys"] else 0.0) / p["seconds"])
    return statistics.median(vals) if vals else None


def share_of(runs, phase, key, keys):
    """A key's sum as a share of the keys' in each run, the median over runs (each run's own shares, not a total made up
    of medians from different runs)."""
    vals = []
    for r in runs:
        p = r.get(phase)
        if not p:
            continue
        total = sum(p["keys"][k]["sum"] for k in keys if k in p["keys"])
        if total > 0:
            vals.append((p["keys"][key]["sum"] if key in p["keys"] else 0.0) / total)
    return statistics.median(vals) if vals else None


def fmt(v, unit=""):
    if v is None:
        return "-"
    if unit == "ms":
        return f"{v:.2f}" if v < 100 else f"{v:.0f}"
    return f"{v:.0f}" if abs(v) >= 10 or v == int(v) else f"{v:.2f}"


def change(a, b):
    if a is None or b is None or a == 0:
        return ""
    return f"{(b - a) / a * 100:+.0f}%"


def depths(runs, phase):
    ds = set()
    for r in runs:
        p = r.get(phase)
        if p:
            ds.update(k.rsplit(".D", 1)[1] for k in p["keys"] if k.startswith("Terrain.Build.ms.D"))
    return sorted(ds)


def load_csv(path):
    """A CSV capture's frames by phase: {phase: {column: [values]}}. The phases come from the regions' begin and end
    events; frames before a phase's first event with no begin before them are that phase's (the capture can start a
    frame after the region began)."""
    with open(path, encoding="utf-8", newline="") as f:
        rows = list(csv.reader(f))
    if not rows:
        return {}
    # Unreal may append stats during capture (e.g. the first cloud pass after
    # leaving space). The final header names those columns. Early frames
    # remain shorter and add_frame only reads the fields they contain.
    hdr = next((r for r in reversed(rows) if r and r[0] == "EVENTS"), rows[0])
    frames = [r for r in rows[1:] if r and not r[0].startswith("[") and r[0] != "EVENTS"]
    out = {}
    current, pending = None, []
    for r in frames:
        ev = r[0] if r else ""
        # The frame's events: a phase ending here takes this frame; one beginning here takes the next.
        ends = [e.split(" - ")[0][len("Region: "):] for e in ev.split(";") if e.startswith("Region: ") and " - End" in e]
        begins = [e.split(" - ")[0][len("Region: "):] for e in ev.split(";") if e.startswith("Region: ") and " - Begin" in e]
        owner = current
        if owner is None and ends:
            owner = ends[0]
            for pr in pending:
                add_frame(out, owner, hdr, pr)
            pending = []
        if owner is not None:
            add_frame(out, owner, hdr, r)
        elif not begins:
            pending.append(r)
        if ends:
            current = None
        if begins:
            current = begins[-1]
            pending = []
    return out


def add_frame(out, phase, hdr, r):
    cols = out.setdefault(phase, {})
    for c, v in enumerate(r[:len(hdr)]):
        if c == 0 or v == "":
            continue
        try:
            cols.setdefault(hdr[c], []).append(float(v))
        except ValueError:
            pass


def csv_figure(caps, phase, col, stat):
    vals = []
    for cap in caps:
        xs = cap.get(phase, {}).get(col)
        if not xs:
            continue
        if stat == "median":
            vals.append(statistics.median(xs))
        elif stat == "max":
            vals.append(max(xs))
        elif stat == "over33":
            vals.append(sum(1 for x in xs if x > 33.3))
        elif stat == "sum":
            vals.append(sum(xs))
        elif stat.startswith("over"):
            threshold = float(stat[4:])
            vals.append(sum(1 for x in xs if x > threshold))
    return statistics.median(vals) if vals else None


def load_caps(bench):
    caps = []
    for rd in run_dirs(bench):
        files = sorted(glob.glob(os.path.join(rd, "Profile*.csv")))
        if files:
            caps.append(load_csv(files[-1]))
    return caps


def timers(bench, prefix, phase, top):
    """The trace's timers in a phase, the median over runs of each one's total inclusive time (ms): the top ones. A timer
    a run's export lacks ran no time in it: counted as 0 there, so the median is over every run read."""
    per = {}
    nruns = 0
    for rd in run_dirs(bench):
        path = os.path.join(rd, f"{prefix}_{phase}.csv")
        if not os.path.isfile(path):
            continue
        with open(path, encoding="utf-8-sig", newline="") as f:
            rows = list(csv.DictReader(f))
        if not rows:
            continue
        cols = rows[0].keys()
        name = next((c for c in cols if c.lower() in ("name", "timer", "timername")), None)
        incl = next((c for c in cols if "inclusive" in c.lower() and "total" in c.lower()), None) or next((c for c in cols if c.lower() in ("incl", "inclusive")), None)
        count = next((c for c in cols if c.lower() in ("count", "instancecount")), None)
        if not name or not incl:
            continue
        nruns += 1
        for vs in per.values():
            vs.append(None)
        for row in rows:
            try:
                t = float(row[incl])
            except (TypeError, ValueError):
                continue
            # Insights writes seconds. (Each timer a slot a run: a run before that lacked it, 0.)
            vs = per.setdefault(row[name], [None] * nruns)
            vs[nruns - 1] = (t * 1000.0, float(row[count]) if count and row.get(count) else 0.0)
    if not per:
        return None
    per = {n: [v if v is not None else (0.0, 0.0) for v in vs] for n, vs in per.items()}
    out = [(n, statistics.median(v[0] for v in vs), statistics.median(v[1] for v in vs)) for n, vs in per.items()]
    out.sort(key=lambda x: -x[1])
    return out[:top], nruns


def row(label, b, v, unit, base):
    if base:
        print(f"| {label} | {fmt(b, unit)} | {fmt(v, unit)} | {change(b, v)} |")
    else:
        print(f"| {label} | {fmt(v, unit)} |")


def main():
    args = sys.argv[1:]
    bench = args[0]
    base = args[args.index("--baseline") + 1] if "--baseline" in args else None
    runs, caps = load_runs(bench), load_caps(bench)
    if not runs:
        sys.exit(f"no runs with a report in {bench}")
    bruns, bcaps = (load_runs(base), load_caps(base)) if base else (None, None)
    tag = os.path.basename(os.path.normpath(bench))
    print(f"# Terrain benchmark: {tag}\n")
    settings = os.path.join(bench, "settings.txt")
    if os.path.exists(settings):
        print(f"Settings: {open(settings, encoding='utf-8').read().strip()}. {len(runs)} runs; each figure the median of the runs'.\n")
    if base:
        print(f"Against the baseline `{os.path.basename(os.path.normpath(base))}` ({len(bruns)} runs).\n")
    print_refinement(bench)
    for ph in phase_names(runs):
        secs, frames = figure(runs, ph, "@seconds", None), figure(runs, ph, "@frames", None)
        print(f"## {ph}\n")
        print(f"{fmt(secs)} s of wall time, {fmt(frames)} frames.\n")
        print("| | baseline | this | change |\n|---|---|---|---|" if base else "| | |\n|---|---|")
        for label, key, stat, unit in ROWS:
            v = figure(runs, ph, key, stat)
            b = figure(bruns, ph, key, stat) if base else None
            if key == "Terrain.Flips":
                label = "Chunk and set flips a second"
                v = rate_of(runs, ph, key)
                b = rate_of(bruns, ph, key) if base else None
            if v is not None or b is not None:
                row(label, b, v, unit, base)
        for label, key, unit in (("Adopt land max", "Terrain.AdoptLand.ms", "ms"),
                                 ("Provisional chunks retired", "Terrain.HandoffChunks", "")):
            v = figure(runs, ph, key, "max")
            b = figure(bruns, ph, key, "max") if base else None
            if v is not None or b is not None:
                row(label, b, v, unit, base)
        for label, col, stat, unit in CSV_ROWS:
            row(label, csv_figure(bcaps, ph, col, stat) if base else None, csv_figure(caps, ph, col, stat), unit, base)
        # A build's stages: the mean build's time in each, and the stage's share of all the builds' time.
        stage_keys = [f"Terrain.Stage.{s}.ms" for s in STAGES]
        st = [(s, mean_of(runs, ph, k), share_of(runs, ph, k, stage_keys)) for s, k in zip(STAGES, stage_keys)]
        if any(x[2] for x in st):
            print("\nA build's stages (the mean build's time in each; its share of all the builds' time, each the median of the runs'):\n")
            print("| stage | mean ms | share |\n|---|---|---|")
            for s, mean, sh in st:
                print(f"| {s} | {fmt(mean, 'ms')} | {(sh or 0) * 100:.0f}% |")
        ds = depths(runs, ph)
        if ds:
            print("\nBuilds by depth (build and wait in ms; the stages' columns are the mean build's ms in each):\n")
            print("| depth | builds | build median | build p95 | asked to applied median | p95 | " + " | ".join(STAGES) + " |")
            print("|---" * (6 + len(STAGES)) + "|")
            for d in ds:
                cells = [str(int(d)), fmt(figure(runs, ph, "Terrain.Build.ms.D" + d, "count")),
                         fmt(figure(runs, ph, "Terrain.Build.ms.D" + d, "median"), "ms"), fmt(figure(runs, ph, "Terrain.Build.ms.D" + d, "p95"), "ms"),
                         fmt(figure(runs, ph, "Terrain.Latency.ms.D" + d, "median"), "ms"), fmt(figure(runs, ph, "Terrain.Latency.ms.D" + d, "p95"), "ms")]
                cells += [fmt(mean_of(runs, ph, f"Terrain.Stage.{s}.ms.D{d}"), "ms") for s in STAGES]
                print("| " + " | ".join(cells) + " |")
        # The GPU's passes, from the CSV capture: the median frame's ms in each, the heaviest first.
        passes = sorted({c for cap in caps for c in cap.get(ph, {}) if c.startswith("GPU/")})
        gp = [(c, csv_figure(caps, ph, c, "median")) for c in passes]
        gp = [x for x in gp if x[1] is not None and x[1] >= 0.05]
        gp.sort(key=lambda x: -x[1])
        if gp:
            print(f"\nThe GPU's passes (CSV capture; the median frame's ms):\n")
            print("| pass | baseline | this | change |\n|---|---|---|---|" if base else "| pass | ms |\n|---|---|")
            for c, v in gp[:14]:
                row(c[4:], csv_figure(bcaps, ph, c, "median") if base else None, v, "ms", base)
        for prefix, title, top in (("game", "The game thread's heaviest timers", 14), ("render", "The render thread's heaviest timers", 10)):
            t = timers(bench, prefix, ph, top)
            if t:
                rows, n = t
                print(f"\n{title} (Insights; total inclusive ms over the phase, median of {n} runs):\n")
                print("| timer | ms | count |\n|---|---|---|")
                for name, ms, cnt in rows:
                    print(f"| {name} | {ms:.0f} | {cnt:.0f} |")
        t = timers(bench, "timers", ph, 2000)
        if t:
            rows, n = t
            sl = [x for x in rows if x[0].startswith("Slonk_")]
            if sl:
                print(f"\nThe terrain's own timers, every thread (Insights; total inclusive ms over the phase, median of {n} runs):\n")
                print("| timer | ms | count |\n|---|---|---|")
                for name, ms, cnt in sl:
                    print(f"| {name} | {ms:.0f} | {cnt:.0f} |")
        print()


if __name__ == "__main__":
    main()
