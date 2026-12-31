#!/usr/bin/env python3
"""Run the Slonk automation tests headless (no window, no GPU), several editors side by side, and print what failed.

    python tools/run_tests.py                       every test there is
    python tools/run_tests.py --quick               those that take under a second or two, in one editor
    python tools/run_tests.py Slonk.Land Slonk.UI   those whose names begin so (A+B is the same as A B)
    python tools/run_tests.py Lab.Land.Atlas        a lab, which is run only when it is named
    python tools/run_tests.py --jobs 2              in so many editors (else as many as the machine has room for)
    python tools/run_tests.py --info "odds|kept"    and what the tests say of themselves that matches
    python tools/run_tests.py --save-times          keep how long each took (tools/test_times.json), for the sharing out

The tests are read out of the source and dealt out in lots by how long each took before, the longest lot first, a new editor for
the next lot when one has ended. Every test asked for must be reported on, by name, by the editor that had it: one that was not run, or an editor
that went down, is a failure here, and one that is still in the same test after an hour (--hang-minutes) is stopped. The editor's
module must have been built since the source was last changed (or --stale-ok; a file saved while a build is going on can slip past
this, so build again after it), and the saved games are looked at before and after: no test is to touch them.
"""
import argparse, collections, datetime, glob, hashlib, json, os, re, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
UNREAL = os.path.join(os.path.dirname(HERE), "unreal")
TIMES = os.path.join(HERE, "test_times.json")
WINDOWS, MAC = os.name == "nt", sys.platform == "darwin"
FIRST_PORT = 8100       # of the editor's MCP plugin, one for each (an open editor has 8000)
START_SECONDS = 12.0    # an editor's start, before its first test
LOT_SECONDS = 40.0      # of tests, about the least worth an editor of its own
EDITOR_GB, SPARE_GB = 8.0, 8.0     # (most have 3, the heaviest land tests 10 for a while; six editors were no quicker than four on 24 cores)
LAND_KEEP = 8           # times over what the game keeps of what its land is made from: tests look at many places at once


def engine():
    root = os.environ.get("UE_ROOT") or ("C:/Program Files/Epic Games/UE_5.8" if WINDOWS else "/Users/Shared/Epic Games/UE_5.8")
    exe = os.path.join(root, "Engine/Binaries", "Win64/UnrealEditor-Cmd.exe" if WINDOWS else "Mac/UnrealEditor-Cmd")
    if not os.path.exists(exe):
        sys.exit(f"No editor at {exe}: set UE_ROOT to where the engine is")
    return exe


def tests_in_source():
    """Every test's name, the labs' too (Lab.: they write pictures and tables, and are run only when asked for by name)."""
    names = []
    for e in ("*.cpp", "*.h"):
        for f in glob.glob(os.path.join(UNREAL, "Source", "**", e), recursive=True):
            with open(f, encoding="utf-8", errors="replace") as h:
                text = h.read()
            found = re.findall(r'IMPLEMENT_SIMPLE_AUTOMATION_TEST\(\s*\w+\s*,\s*"((?:Slonk|Lab)\.[^"]+)"', text)
            # (One set up in some other way would be left out, and nobody told.)
            if len(found) != len(re.findall(r"AUTOMATION_TEST\w*\(|DEFINE_SPEC\(", text)):
                sys.exit(f"NOT STARTED: {f} has a test whose name this cannot read: IMPLEMENT_SIMPLE_AUTOMATION_TEST(FClass, \"Slonk.System.Case\", ...) is what it knows")
            names += found
    return sorted(set(names))


def stale_source():
    """What has been changed since the module it goes into was built (Source/Slonk, Source/SlonkShaders: a module each)."""
    old = []
    for module in sorted(m for m in os.listdir(os.path.join(UNREAL, "Source")) if os.path.isdir(os.path.join(UNREAL, "Source", m))):
        built = glob.glob(os.path.join(UNREAL, "Binaries", "Win64" if WINDOWS else "Mac", f"*UnrealEditor-{module}." + ("dll" if WINDOWS else "dylib")))
        if not built:
            return [f"(there is no editor module {module} at all)"]
        when = max(os.path.getmtime(b) for b in built)
        old += [os.path.basename(f) for e in ("*.cpp", "*.h") for f in glob.glob(os.path.join(UNREAL, "Source", module, "**", e), recursive=True) if os.path.getmtime(f) > when]
    return old


def saves():
    out = {}
    for f in glob.glob(os.path.join(UNREAL, "Saved", "SaveGames", "*.sav")):
        with open(f, "rb") as h:
            out[os.path.basename(f)] = hashlib.md5(h.read()).hexdigest()
    return out


def free_gb():
    try:
        if WINDOWS:
            import ctypes
            class Status(ctypes.Structure):
                _fields_ = [("size", ctypes.c_ulong), ("load", ctypes.c_ulong)] + [(n, ctypes.c_ulonglong) for n in ("total", "free", "tp", "fp", "tv", "fv", "fx")]
            s = Status(); s.size = ctypes.sizeof(s)
            ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(s))
            return s.free / 2**30
        if MAC:
            v = subprocess.run(["vm_stat"], capture_output=True, text=True).stdout
            page = int(re.search(r"page size of (\d+)", v).group(1))
            return sum(int(re.search(k + r":\s+(\d+)", v).group(1)) for k in ("Pages free", "Pages inactive")) * page / 2**30
        return os.sysconf("SC_AVPHYS_PAGES") * os.sysconf("SC_PAGE_SIZE") / 2**30
    except Exception:
        return 16.0


def begin_logs(label):
    """The logs of the last run so called, gone before this one begins, as they are what it is told by. Returns the file that says this
    run is on, locked for as long as it is open: another so called is refused before it has touched anything."""
    logs = os.path.join(UNREAL, "Saved", "Logs")
    os.makedirs(logs, exist_ok=True)
    on = open(os.path.join(logs, label + ".running"), "w")
    try:
        if WINDOWS:
            import msvcrt
            msvcrt.locking(on.fileno(), msvcrt.LK_NBLCK, 1)
        else:
            import fcntl
            fcntl.flock(on, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        sys.exit(f"NOT STARTED: another run called {label} is going on (--label calls this one something else)")
    for f in os.listdir(logs):
        if re.fullmatch(re.escape(label) + r"_\d+\.log", f, re.IGNORECASE):    # (one file on most disks, whatever its capitals)
            try:
                os.remove(os.path.join(logs, f))
            except PermissionError:
                sys.exit(f"NOT STARTED: {f} is in use (--label calls this run's logs something else)")
    return on


def share_out(names, times, jobs, exactly):
    """The tests in lots, an editor for each, so many of them at a time: the longest test first, each to the lot with the least in it,
    and the longest lot first. Several lots to each place (an editor takes its tests in an order of its own, and one that has ended
    has given back its memory), but none so small that its editor's start is most of it. Returns the lots, how many at a time, and
    about how long it all takes, s."""
    known = sorted(times[n] for n in names if n in times)
    middle = known[len(known) // 2] if known else 1.0
    cost = {n: times.get(n, middle) for n in names}
    total = sum(cost.values())
    many = min(len(names), jobs if jobs == 1 else max(jobs, min(5 * jobs, round(total / LOT_SECONDS))))
    while True:
        lots = [[0.0, []] for _ in range(many)]
        for n in sorted(names, key=lambda n: (-cost[n], n)):
            least = min(lots, key=lambda s: (s[0], len(s[1])))    # (many take no time worth the name: none is to be left empty)
            least[0] += cost[n]
            least[1].append(n)
        lots.sort(key=lambda s: -s[0])
        # (One long test may be most of the work there is: fewer lots, till the least is worth its editor.)
        if many == 1 or (exactly and many <= jobs) or lots[-1][0] >= LOT_SECONDS / 2:
            break
        many -= 1
    jobs = min(jobs, many)
    places = [0.0] * jobs
    for s, _ in lots:
        places[places.index(min(places))] += s + START_SECONDS
    return lots, jobs, max(places)


class Editor:
    def __init__(self, exe, index, names, label):
        self.names, self.index = names, index
        self.log = os.path.join(UNREAL, "Saved", "Logs", f"{label}_{index}.log")
        run = "+".join(f"^{n}$" for n in names)
        # (EditorPerformance reads every old report in Saved/Crashes on a background thread at each start, and has brought editors down at it before the first test.)
        cmd = [exe, os.path.join(UNREAL, "Slonk.uproject"), f"-ExecCmds=slonk.Land.Keep {LAND_KEEP},Automation RunTests {run}; Quit", "-unattended", "-nopause", "-nullrhi", "-nosplash", "-DisablePlugins=EditorPerformance",
               "-nosound", "-NoAssetRegistryCacheWrite",    # (each writes that file anew as it starts, and two at once fail the test they are in)
               f"-ModelContextProtocolPort={FIRST_PORT + index}", f"-abslog={self.log}"]
        env = dict(os.environ)
        env.pop("SDKROOT", None)   # (a stale one breaks the editor's Metal toolchain lookups)
        self.process = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=env,
                                        creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS if WINDOWS else 0)
        self.read = 0
        self.ended = {}      # by the test's name: whether it passed
        self.started = {}
        self.took = {}
        self.said = collections.defaultdict(list)
        self.of = None
        self.since = time.time()    # when it last began or ended a test
        self.hung = False

    def now_in(self):
        """The test it is in, if any."""
        return next((n for n in self.started if n not in self.ended), None)

    def look(self):
        """What the log has had since the last look."""
        if not os.path.exists(self.log):
            return
        with open(self.log, "rb") as h:
            h.seek(self.read)
            new = h.read()
        new = new[:new.rfind(b"\n") + 1]
        self.read += len(new)
        for line in new.decode("utf-8", errors="replace").splitlines():
            m = re.match(r"\[([\d.\-:]+)\]\[[ \d]+\]LogAutomationController: (.*)", line)
            if not m:
                continue
            when, text = datetime.datetime.strptime(m.group(1), "%Y.%m.%d-%H.%M.%S:%f"), m.group(2)
            if e := re.search(r"Test Started\. Name=\{.*?\} Path=\{(.*?)\}", text):
                self.started[e.group(1)] = when
                self.since = time.time()
            elif e := re.search(r"Test Completed\. Result=\{(.*?)\} Name=\{.*?\} Path=\{(.*?)\}", text):
                self.ended[e.group(2)] = e.group(1) == "Success"
                self.since = time.time()
                self.took[e.group(2)] = (when - self.started.get(e.group(2), when)).total_seconds()
            elif text.startswith("BeginEvents: "):
                self.of = text[len("BeginEvents: "):]
            elif text.startswith("EndEvents: "):
                self.of = None
            elif self.of:
                self.said[self.of].append(text)


def short(name):
    return name[len("Slonk."):] if name.startswith("Slonk.") else name


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("filters", nargs="*", help="how the names of the tests begin (all of them)")
    a.add_argument("--jobs", type=int, default=0)
    a.add_argument("--quick", action="store_true")
    a.add_argument("--quick-seconds", type=float, default=1.5)
    a.add_argument("--list", action="store_true", help="only say what would be run, and by which editor")
    a.add_argument("--info", metavar="REGEX", help="print what the tests say of themselves that matches")
    a.add_argument("--save-times", action="store_true")
    a.add_argument("--stale-ok", action="store_true")
    a.add_argument("--hang-minutes", type=float, default=60.0, help="stop an editor that has been in one test for so long, or for a sixth of it, 2 at the least, without beginning any")
    a.add_argument("--label", default="Tests", help="what the logs are called (Saved/Logs/<label>_0.log and on)")
    o = a.parse_args()
    if o.info:
        try:
            re.compile(o.info)
        except re.error as e:
            sys.exit(f"--info: {o.info!r} is not a pattern ({e})")
    if o.jobs < 0 or o.hang_minutes <= 0:
        a.error("--jobs is 0 (as many as there is room for) or more, and --hang-minutes more than 0")
    if not re.fullmatch(r"[A-Za-z0-9-]+", o.label) or o.label.lower() == "slonk":
        a.error("--label is letters, digits and dashes, and not Slonk, as the editor calls its own logs")

    every = tests_in_source()
    begin = [f for each in o.filters for f in each.split("+") if f]
    names = [n for n in every if (any(n.startswith(f) for f in begin) if begin else n.startswith("Slonk."))]
    lost = [f for f in begin if not any(n.startswith(f) for n in every)]
    if lost or not names:
        sys.exit("No test begins with " + ", ".join(lost or begin))
    times = {}
    if os.path.exists(TIMES):
        with open(TIMES, encoding="utf-8") as h:
            times = json.load(h)
    if o.quick:
        left = [n for n in names if times.get(n, 0.0) > o.quick_seconds]
        names = [n for n in names if n not in left]
        print(f"{len(names)} quick tests; left out: {len(left)} that take longer than {o.quick_seconds:g} s")
        if not names:
            sys.exit("None of them is quick: run them without --quick")
    room = max(1, min(8, (os.cpu_count() or 4) // 4, int((free_gb() - SPARE_GB) / EDITOR_GB)))
    lots, jobs, about = share_out(names, times, o.jobs or (1 if o.quick else room), o.jobs > 0)
    if o.list:
        print(f"{jobs} at a time, about {about / 60:.1f} min")
        for k, (s, ns) in enumerate(lots):
            print(f"editor {k}: {s:.0f} s\n  " + "\n  ".join(ns))
        return 0
    if not o.stale_ok and (old := stale_source()):
        sys.exit("NOT STARTED: the editor was built before these were changed: " + ", ".join(old[:6]))

    exe, before, t0 = engine(), saves(), time.time()
    on = begin_logs(o.label)    # (kept, and with it the lock, till the end)
    print(f"{len(names)} tests in {len(lots)} lots, {jobs} at a time, about {about / 60:.1f} min" if len(lots) > 1 else f"{len(names)} test{'s' if len(names) > 1 else ''}, about {about / 60:.1f} min", flush=True)
    editors, failed, last = [], set(), time.time()
    try:
        while True:
            running = [e for e in editors if e.process.poll() is None]
            while len(running) < jobs and len(editors) < len(lots):
                editors.append(Editor(exe, len(editors), lots[len(editors)][1], o.label))
                running.append(editors[-1])
            for e in editors:
                e.look()
                for n, ok in e.ended.items():
                    if not ok and n not in failed:
                        failed.add(n)
                        print(f"FAIL {n}  ({e.took[n]:.1f} s)", flush=True)
            if not running:
                break
            for e in running:
                if time.time() - e.since > (o.hang_minutes if e.started else max(o.hang_minutes / 6, 2)) * 60 and not e.hung:
                    e.hung = True
                    e.process.kill()
            if time.time() - last > 60:
                last = time.time()
                print(f"  {(last - t0) / 60:4.1f} min: {sum(len(e.ended) for e in editors)} of {len(names)} done, {len(running)} editor{'s' if len(running) > 1 else ''} at work ("
                      + ", ".join(short(e.now_in() or "...") for e in running) + ")", flush=True)
            time.sleep(1)
    except BaseException as why:
        for e in editors:      # (only those that were started here)
            if e.process.poll() is None:
                e.process.kill()
        if isinstance(why, KeyboardInterrupt):
            sys.exit("stopped")
        raise

    took, bad = {}, len(failed)
    for e in editors:
        took.update(e.took)
        for n in e.names:
            if n in failed:
                print(f"\nFAIL {n}")
                for t in e.said[n]:
                    if t.startswith(("Error:", "Warning:")) or (o.info and re.search(o.info, t)):
                        print("    " + t[:400])
            elif n not in e.ended:
                bad += 1
                print(f"\nNOT RUN {n}: " + (f"editor {e.index} was stopped after {o.hang_minutes:g} min in it" if e.hung and n in e.started else f"editor {e.index} went down in it" if n in e.started else f"editor {e.index} never came to it" + (" and was stopped" if e.hung else "")) + f" (exit {e.process.returncode}, {e.log})")
            elif o.info:
                for t in e.said[n]:
                    if re.search(o.info, t):
                        print(f"  {n}: {t[:400]}")
        extra = set(e.ended) - set(e.names)
        if extra:
            bad += 1
            print(f"\nNOT ASKED FOR, and run by editor {e.index}: " + ", ".join(sorted(extra)))
        if e.process.returncode != 0:
            bad += 1
            print(f"\neditor {e.index} " + ("was stopped" if e.hung else f"ended with {e.process.returncode}") + f" ({e.log})")
    if (after := saves()) != before:
        bad += 1
        print("\nTHE SAVED GAMES WERE CHANGED: " + ", ".join(k for k in sorted(set(before) | set(after)) if before.get(k) != after.get(k)))
    print(f"\n{sum(1 for e in editors for n in e.names if e.ended.get(n))} passed, {len(failed)} failed, of {len(names)}; {(time.time() - t0) / 60:.1f} min ({sum(took.values()) / 60:.1f} min of tests); "
          + "the longest " + ", ".join(f"{short(n)} {s:.0f} s" for n, s in sorted(took.items(), key=lambda x: -x[1])[:4]))
    if o.save_times and not bad:
        times = {n: s for n, s in times.items() if n in every}
        times.update({n: round(s, 1) for n, s in took.items()})
        with open(TIMES, "w", encoding="utf-8", newline="\n") as h:
            json.dump(dict(sorted(times.items())), h, indent=0)
            h.write("\n")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
