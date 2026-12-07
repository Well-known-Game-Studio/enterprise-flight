"""Holes in the ground: frames of a capture where the sky shows through the land for a frame.

Run in Blender (background), on the frames a capture saved with `r.DumpingMovie` (MovieFrame00000.png ...):

    blender -b --python-exit-code 1 -P tools/perf/ground_holes.py -- <frames dir> <first> <last> <out.csv>

For each frame it counts the sky-blue pixels in the image's lower half (every 4th pixel each way), where the ground is
in a view from a ship over the land. A hole is a frame whose count is well over both its neighbours': the sky comes
and goes in one frame where a chunk was culled that should have been drawn. Water and the sky over a low horizon stay
from frame to frame, so they are not counted.
Writes each frame's count (frame,count) and prints the holes, "HOLES <n> of <frames> frames: frame(count) ...".
Exit code 0 either way; the count is the result.
"""
import os
import sys

import bpy
import numpy as np

args = sys.argv[sys.argv.index("--") + 1:]
frames_dir, first, last, out_path = args[0], int(args[1]), int(args[2]), args[3]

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

frames = sorted(counts)
with open(out_path, "w", encoding="utf-8") as f:
    for n in frames:
        f.write("%d,%d\n" % (n, counts[n]))
holes = []
for i, n in enumerate(frames):
    before = counts[frames[i - 1]] if i > 0 else counts[n]
    after = counts[frames[i + 1]] if i + 1 < len(frames) else counts[n]
    if counts[n] >= 60 and counts[n] > 3 * max(before, after, 10):
        holes.append((n, counts[n]))
print("HOLES %d of %d frames: %s" % (len(holes), len(frames), " ".join("%d(%d)" % h for h in holes)))
