"""Holes in the ground: frames of a capture where the sky shows through the land.

Run in Blender (background), on the frames a capture saved with `r.DumpingMovie` (MovieFrame00000.png ...):

    blender -b --python-exit-code 1 -P tools/perf/ground_holes.py -- <frames dir> <first> <last> <out.csv>

or, on the counts a run wrote, with any Python 3 that has numpy (Blender's own will do):

    python tools/perf/ground_holes.py --counts <counts.csv>

For each frame it counts the sky-blue pixels in the image's lower half (every 4th pixel each way), where the ground is
in a view from a ship over the land. A hole is a run of frames whose counts are well over the frames' about it: the sky
comes and goes for a frame or a few where a chunk was culled that should have been drawn. Each frame is held against
the median of the frames 4 to 10 before it and after it (only those there are, at the take's ends), so a run of up to 4
frames is held against ground of its own, and a longer one mostly so. Water and the sky over a low horizon stay from
frame to frame, so they are not counted.
Writes each frame's count (frame,count) and prints the holes, "HOLES <n> of <frames> frames: frame(count) ...", a run
as first-last(its most). Frames missing between first and last are named ("GAPS ..."): their neighbours are not each
other's. Exit code 0 either way; the count is the result.
"""
import os
import sys

import numpy as np

NEAR, FAR = 4, 10            # the frames each is held against: from NEAR to FAR before it and after it
MIN_SKY, OVER = 60, 3.0      # a hole's frame: at least MIN_SKY sky pixels, and OVER times the frames' about it


def count_frames(frames_dir, first, last):
    import bpy

    counts = {}
    for n in range(first, last + 1):
        path = os.path.join(frames_dir, "MovieFrame%05d.png" % n)
        if not os.path.exists(path):
            continue
        img = bpy.data.images.load(path, check_existing=False)
        w, h = img.size
        px = np.empty(w * h * 4, dtype=np.float32)
        img.pixels.foreach_get(px)
        bpy.data.images.remove(img)
        # (Blender's rows run bottom up: the first half of them is the image's lower half.)
        px = px.reshape(h, w, 4)[: h // 2: 4, ::4, :3]
        r, g, b = px[..., 0], px[..., 1], px[..., 2]
        sky = (b > 0.35) & (b > r * 1.8) & (b > g * 1.25)
        counts[n] = int(sky.sum())
    return counts


def find_holes(counts):
    """Runs of hole frames, as (first, last, most), and the frames missing between the first and the last."""
    frames = sorted(counts)
    gaps = sorted(set(range(frames[0], frames[-1] + 1)) - set(frames)) if frames else []
    is_hole = []
    for n in frames:
        about = [counts[m] for d in range(NEAR, FAR + 1) for m in (n - d, n + d) if m in counts]
        if len(about) < 3:
            is_hole.append(False)
            continue
        base = float(np.median(about))
        is_hole.append(counts[n] >= MIN_SKY and counts[n] > OVER * max(base, 10.0))
    runs = []
    for i, n in enumerate(frames):
        if not is_hole[i]:
            continue
        if runs and runs[-1][1] == n - 1:
            first, _, most = runs[-1]
            runs[-1] = (first, n, max(most, counts[n]))
        else:
            runs.append((n, n, counts[n]))
    return runs, gaps


def report(counts):
    runs, gaps = find_holes(counts)
    text = " ".join("%d(%d)" % (a, m) if a == b else "%d-%d(%d)" % (a, b, m) for a, b, m in runs)
    print("HOLES %d of %d frames: %s" % (len(runs), len(counts), text))
    if gaps:
        print("GAPS %d frames missing: %s" % (len(gaps), " ".join(str(g) for g in gaps[:40]) + (" ..." if len(gaps) > 40 else "")))


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    if args and args[0] == "--counts":
        counts = {}
        with open(args[1], encoding="utf-8") as f:
            for line in f:
                if line.strip():
                    n, c = line.split(",")
                    counts[int(n)] = int(c)
        report(counts)
        return
    frames_dir, first, last, out_path = args[0], int(args[1]), int(args[2]), args[3]
    counts = count_frames(frames_dir, first, last)
    with open(out_path, "w", encoding="utf-8") as f:
        for n in sorted(counts):
            f.write("%d,%d\n" % (n, counts[n]))
    report(counts)


main()
