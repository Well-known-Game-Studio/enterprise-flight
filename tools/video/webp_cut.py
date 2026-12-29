"""Cuts frames filmed in the game into an animated WebP. Needs Blender (for reading, scaling and saving pictures) and nothing else.

    blender -b --factory-startup -P webp_cut.py -- <cut list> <out.webp> [--size 960x540] [--fps 12] [--quality 80] [--jobs i/n]

The cut list is a text file, a line each, in the order they are seen:

    <folder of frames> <first> <last> <every> [fade <n>]
    <folder of frames> <first> <last> pace <frame>:<every> <frame>:<every> ... [fade <n>]

takes every so many frames of a folder (a game filmed at 24 a second and shown at 12 is real time at 2, ten times as fast at 20),
and with fade lets the last n frames of what came before run into the first n of it. With pace it goes from one speed to the next
without a step, for a long flight shown fast in the middle and slowly at its ends; each picture is then what a shutter open half the
time would have caught, so that things passing quickly are drawn out and not seen to jump. Blank lines and lines from # are passed over.

Each frame is saved once as a still beside the output (<out>.frames), so that a cut changed at one end is quick to make again.
With --jobs i/n only every n-th still is made, for running several at once; run it once more without, to put them together.
"""
import glob, hashlib, os, struct, sys
import bpy
import numpy as np


def options(argv):
    o = {"size": "960x540", "fps": "12", "quality": "80", "jobs": ""}
    rest = []
    it = iter(argv)
    for a in it:
        if a.startswith("--"):
            o[a[2:]] = next(it)
        else:
            rest.append(a)
    return rest, o


def speed(pace, x):
    """How many frames on from frame x the next picture is: by its logarithm, smoothly from each point of the pace to the next."""
    f, e = zip(*pace)
    i = min(max(sum(x >= a for a in f) - 1, 0), len(f) - 1)
    if x <= f[0] or i == len(f) - 1:
        return e[i]
    s = (x - f[i]) / (f[i + 1] - f[i])
    return e[i] * (e[i + 1] / e[i]) ** (s * s * (3 - 2 * s))


def shutter(x, wide, last, most=8):
    """The frames a shutter open from x for that many frames sees, and each one's share (of a wide one, a number of them evenly over it)."""
    if wide > most:
        return [(min(int(x + wide * (i + 0.5) / most), last), 1 / most) for i in range(most)]
    wide = max(wide, 1.0)
    seen = {}
    for n in range(int(x), int(np.ceil(x + wide))):
        part = min(x + wide, n + 1) - max(x, n)
        if part > 1e-3:
            seen[min(n, last)] = seen.get(min(n, last), 0.0) + part / wide
    return sorted(seen.items())


def frames_of(cut):
    """The frames of the cut in order: each a list of (file, share)."""
    out = []
    here = os.path.dirname(os.path.abspath(cut))
    for line in open(cut, encoding="utf-8"):
        w = line.split("#")[0].split()
        if not w:
            continue
        folder = w[0] if os.path.isabs(w[0]) else os.path.join(here, w[0])
        first, last = int(w[1]), int(w[2])
        fade = int(w[w.index("fade") + 1]) if "fade" in w else 0
        pace = [tuple(map(float, x.split(":"))) for x in w[4:] if ":" in x] if w[3] == "pace" else []
        have = {int("".join(c for c in os.path.basename(f) if c.isdigit())): f for f in glob.glob(os.path.join(folder, "*.png"))}
        take, x = [], float(first)
        while x <= last:
            every = speed(pace, x) if pace else float(w[3])
            shown = shutter(x, every / 2, last) if pace else [(int(round(x)), 1.0)]
            for n, _ in shown:
                if n not in have:
                    raise SystemExit(f"{folder}: no frame {n}")
            take.append([(have[n], share) for n, share in shown])
            x += every
        fade = min(fade, len(out), len(take))
        for i in range(fade):
            s = (i + 1) / (fade + 1)
            take[i] = [(f, w0 * (1 - s)) for f, w0 in out[len(out) - fade + i]] + [(f, w0 * s) for f, w0 in take[i]]
        out = out[: len(out) - fade] + take
    return out


def picture(path, w, h):
    """A picture's pixels at w by h, averaged down from whatever it was."""
    im = bpy.data.images.load(path)
    im.colorspace_settings.name = "Non-Color"
    a = np.empty(im.size[0] * im.size[1] * 4, dtype=np.float32)
    im.pixels.foreach_get(a)
    a = a.reshape(im.size[1], im.size[0], 4)
    bpy.data.images.remove(im)
    return resize(resize(a, h, 0), w, 1)


def resize(a, n, axis):
    """Area averaging along one axis: no shimmer where the picture is made smaller."""
    m = a.shape[axis]
    if m == n:
        return a
    a = np.moveaxis(a, axis, 0)
    c = np.concatenate([np.zeros((1,) + a.shape[1:], np.float64), np.cumsum(a, axis=0, dtype=np.float64)])
    e = np.linspace(0, m, n + 1)
    i = np.minimum(e.astype(int), m - 1)
    f = (e - i).reshape((-1,) + (1,) * (a.ndim - 1))
    at = c[i] + f * a[i]
    return np.moveaxis(((at[1:] - at[:-1]) * (n / m)).astype(np.float32), 0, axis)


def still(parts, path, w, h, quality):
    a = sum(picture(f, w, h) * s for f, s in parts)
    a[..., 3] = 1.0
    im = bpy.data.images.new("still", w, h, alpha=False)
    im.colorspace_settings.name = "Non-Color"
    im.pixels.foreach_set(np.clip(a, 0, 1).astype(np.float32).ravel())
    im.file_format = "WEBP"
    im.save(filepath=path + ".part", quality=quality)
    bpy.data.images.remove(im)
    os.replace(path + ".part", path)


def chunk(tag, body):
    return tag + struct.pack("<I", len(body)) + body + (b"\0" if len(body) & 1 else b"")


def image_chunks(path):
    """The picture itself out of a still's file (its VP8 or VP8L part, without the wrapping)."""
    b = open(path, "rb").read()
    i, out = 12, b""
    while i + 8 <= len(b):
        tag, n = b[i:i + 4], struct.unpack("<I", b[i + 4:i + 8])[0]
        if tag in (b"VP8 ", b"VP8L", b"ALPH"):
            out += chunk(tag, b[i + 8:i + 8 + n])
        i += 8 + n + (n & 1)
    return out


def u24(n):
    return struct.pack("<I", n)[:3]


def main():
    rest, o = options(sys.argv[sys.argv.index("--") + 1:])
    cut, out = rest
    w, h = map(int, o["size"].split("x"))
    fps, quality = float(o["fps"]), int(o["quality"])
    store = out + ".frames"
    os.makedirs(store, exist_ok=True)
    seq = frames_of(cut)
    names = [os.path.join(store, hashlib.sha1(repr((p, w, h, quality)).encode()).hexdigest()[:20] + ".webp") for p in seq]
    i, n = map(int, o["jobs"].split("/")) if o["jobs"] else (0, 1)
    for k, (p, f) in enumerate(zip(seq, names)):
        if k % n == i and not os.path.exists(f):
            still(p, f, w, h, quality)
    if o["jobs"]:
        return
    body = chunk(b"VP8X", bytes([2, 0, 0, 0]) + u24(w - 1) + u24(h - 1)) + chunk(b"ANIM", struct.pack("<IH", 0xFF000000, 0))
    at = 0.0
    for f in names:
        ms = round(at + 1000 / fps) - round(at)
        at += 1000 / fps
        # (Each covers the whole of the one before it: nothing blended, nothing cleared.)
        body += chunk(b"ANMF", u24(0) + u24(0) + u24(w - 1) + u24(h - 1) + u24(ms) + bytes([2]) + image_chunks(f))
    with open(out, "wb") as g:
        g.write(b"RIFF" + struct.pack("<I", 4 + len(body)) + b"WEBP" + body)
    print(f"{out}: {len(seq)} frames, {len(seq) / fps:.1f} s, {os.path.getsize(out) / 1e6:.1f} MB, {os.path.getsize(out) / len(seq) / 1000:.0f} KB a frame")


main()
