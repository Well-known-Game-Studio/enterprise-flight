#!/usr/bin/env python3
"""Compare ways of wearing the land over several worlds (Lab.Land.Worlds's .csv files).

    python tools/land_worlds.py off drain [more ...]

The first is what the others are held against. Names are files of unreal/Saved/LandLab/worlds (or paths). For each kind of
fault: the share of the places looked at that have it, the worst of them, and in how many worlds it comes more or less often
than in the first. A world's places share its rivers, so the worlds, not the places, are what a difference is judged by: one
that is the same way in nearly all of them is real, one that a single world makes is that world's own.

    python tools/land_worlds.py --deep off [more ...]

For each name alone: each fault's share where the river cuts 200 m and more under the land on its way, its share where it
does not, and how much of the fault is found at such cuts.
"""
import csv
import os
import sys

HERE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "unreal", "Saved", "LandLab", "worlds")


def load(name):
    path = name if name.endswith(".csv") else os.path.join(HERE, name + ".csv")
    rows = {}
    with open(path, encoding="utf-8-sig", newline="") as f:
        for r in csv.DictReader(f):
            rows.setdefault(r["fault"], {})[r["world"]] = (int(r["places"]), int(r["at fault"]), float(r["worst m"]))
    return rows


def deep(name):
    path = name if name.endswith(".csv") else os.path.join(HERE, name + ".csv")
    sums = {}
    with open(path, encoding="utf-8-sig", newline="") as f:
        for r in csv.DictReader(f):
            t = sums.setdefault(r["fault"], [0, 0, 0, 0])
            for i, k in enumerate(("places", "at fault", "deep places", "deep at fault")):
                t[i] += int(r[k])
    print("%-58s%12s%12s%12s" % (os.path.basename(name), "cut deep", "elsewhere", "of them"))
    for f, (n, bad, dn, dbad) in sorted(sums.items()):
        if bad and dn:
            print("%-58s%11.3f%%%11.3f%%%11.0f%%" % (f[:57], 100.0 * dbad / dn, 100.0 * (bad - dbad) / max(n - dn, 1), 100.0 * dbad / bad))


def main(names):
    if not names:
        sys.exit(__doc__)
    if names[0] == "--deep":
        for n in names[1:]:
            deep(n)
        return
    arms = [(n, load(n)) for n in names]
    faults = []
    for _, a in arms:
        faults += [f for f in a if f not in faults]
    print("%-58s" % "fault (share of places, the worst)" + "".join("%30s" % os.path.basename(n) for n, _ in arms))
    for f in faults:
        line = "%-58s" % f[:57]
        first = arms[0][1].get(f, {})
        for i, (_, a) in enumerate(arms):
            by = a.get(f, {})
            places, bad = sum(v[0] for v in by.values()), sum(v[1] for v in by.values())
            worst = max([v[2] for v in by.values() if v[1]] or [0.0])
            cell = "%.3f%% %6.1f" % (100.0 * bad / max(places, 1), worst)
            if i > 0:
                more = less = 0
                for w in set(first) & set(by):
                    a0, a1 = first[w][1] / max(first[w][0], 1), by[w][1] / max(by[w][0], 1)
                    more += a1 > a0
                    less += a1 < a0
                cell += " (+%d -%d)" % (more, less)
            line += "%30s" % cell
        print(line)
    print("\n(+a -b: in a worlds more often than %s, in b less often)" % os.path.basename(names[0]))


if __name__ == "__main__":
    main(sys.argv[1:])
