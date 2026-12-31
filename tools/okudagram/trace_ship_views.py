"""Trace the ship's plan and profile (ship_views/*.png, see render_ship_views.py) into outlines and lines that the game draws itself
(Source/Slonk/ShipViews.inl), so that they are sharp at any size.

    python3 tools/okudagram/trace_ship_views.py

Wants numpy, and nothing else. Every point is in ship lengths: along the ship, the bow at +0.5; and across, to starboard in the plan and
up in the profile, from the middle of her."""
import os, struct, sys, zlib
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', '..', 'unreal', 'Source', 'Slonk', 'ShipViews.inl')


def png(path):
    """A picture's first channel, 0 to 1."""
    b = open(path, 'rb').read(); assert b[:8] == b'\x89PNG\r\n\x1a\n', path
    at, data, head = 8, b'', None
    while at < len(b):
        n, kind = struct.unpack('>I4s', b[at:at + 8]); body = b[at + 8:at + 8 + n]; at += 12 + n
        if kind == b'IHDR': head = struct.unpack('>IIBBBBB', body)
        elif kind == b'IDAT': data += body
    w, h, depth, color, _, _, lace = head; assert lace == 0 and depth in (1, 2, 4, 8, 16), head
    ch = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color]; bpp = max(ch * depth // 8, 1); row = (w * ch * depth + 7) // 8
    raw = np.frombuffer(zlib.decompress(data), np.uint8).reshape(h, row + 1); out = np.zeros((h, row), np.uint8); last = np.zeros(row, np.uint8)
    for y in range(h):
        f, x = raw[y, 0], raw[y, 1:].copy()
        if f == 1:
            for i in range(bpp): x[i::bpp] = np.cumsum(x[i::bpp], dtype=np.uint64).astype(np.uint8)
        elif f == 2: x = x + last
        elif f in (3, 4):
            v = x.tolist(); up = last.tolist()
            for i in range(row):
                a = v[i - bpp] if i >= bpp else 0; c = up[i - bpp] if i >= bpp else 0; u = up[i]
                if f == 3: p = (a + u) // 2
                else:
                    e = a + u - c; pa, pb, pc = abs(e - a), abs(e - u), abs(e - c); p = a if pa <= pb and pa <= pc else u if pb <= pc else c
                v[i] = (v[i] + p) & 255
            x = np.array(v, np.uint8)
        out[y] = last = x
    if depth < 8:
        bits = np.unpackbits(out, axis=1)[:, :w * depth].reshape(h, w, depth); return (bits * (1 << np.arange(depth)[::-1])).sum(2) / (2 ** depth - 1)
    if depth == 16: return out.reshape(h, w, ch, 2)[:, :, 0, 0] / 255.0
    return out.reshape(h, w, ch)[:, :, 0] / 255.0


def smaller(a, k):
    h, w = a.shape[0] // k * k, a.shape[1] // k * k; return a[:h, :w].reshape(h // k, k, w // k, k).mean((1, 3))


def simple(p, tol):
    """Douglas and Peucker."""
    if len(p) < 3: return p
    a, b = p[0], p[-1]; d = b - a; n = np.hypot(*d)
    off = np.hypot(*(p - a).T) if n < 1e-9 else np.abs(d[0] * (p[:, 1] - a[1]) - d[1] * (p[:, 0] - a[0])) / n
    i = int(off.argmax())
    return np.vstack([a, b]) if off[i] <= tol else np.vstack([simple(p[:i + 1], tol)[:-1], simple(p[i:], tol)])


def closed(p, tol):
    """The same of a ring: it is cut at the two points that are farthest apart."""
    i = int(np.hypot(*(p - p[0]).T).argmax()); q = np.vstack([p[i:], p[:i + 1]]); j = int(np.hypot(*(q - q[0]).T).argmax())
    return np.vstack([simple(q[:j + 1], tol)[:-1], simple(q[j:], tol)[:-1]])


def rings(m):
    """Where the picture passes a half, as closed rings (marching squares, linear between the pixels)."""
    m = np.pad(m, 1); h, w = m.shape; seg = {}
    s = m > 0.5; code = s[:-1, :-1] * 8 + s[:-1, 1:] * 4 + s[1:, 1:] * 2 + s[1:, :-1] * 1
    def cut(y0, x0, y1, x1):
        a, b = m[y0, x0], m[y1, x1]; t = (0.5 - a) / (b - a); return (x0 + (x1 - x0) * t, y0 + (y1 - y0) * t)
    E = {'t': lambda y, x: ((y, x, 'h'), cut(y, x, y, x + 1)), 'b': lambda y, x: ((y + 1, x, 'h'), cut(y + 1, x, y + 1, x + 1)), 'l': lambda y, x: ((y, x, 'v'), cut(y, x, y + 1, x)), 'r': lambda y, x: ((y, x + 1, 'v'), cut(y, x + 1, y + 1, x + 1))}
    T = {1: 'bl', 2: 'rb', 3: 'rl', 4: 'tr', 5: 'trbl', 6: 'tb', 7: 'tl', 8: 'lt', 9: 'bt', 10: 'ltrb', 11: 'rt', 12: 'lr', 13: 'br', 14: 'lb'}
    where = {}
    for y, x in zip(*np.nonzero((code > 0) & (code < 15))):
        t = T[int(code[y, x])]
        for k in range(0, len(t), 2):
            a, pa = E[t[k]](y, x); b, pb = E[t[k + 1]](y, x); seg[a] = b; where[a] = pa; where[b] = pb
    out = []
    while seg:
        a = first = next(iter(seg)); ring = []
        while a in seg: ring.append(where[a]); a = seg.pop(a)
        if a == first and len(ring) > 8: out.append(np.array(ring) - 1.0 + 0.5)
    return out


def thin(m):
    """Zhang and Suen: a line down the middle of every stroke."""
    m = np.pad(m, 1).astype(np.uint8)
    while True:
        gone = 0
        for k in (0, 1):
            P = [np.roll(m, s, (0, 1)) for s in ((1, 0), (1, -1), (0, -1), (-1, -1), (-1, 0), (-1, 1), (0, 1), (1, 1))]
            n = sum(p.astype(int) for p in P); a = sum((P[i] == 0) & (P[(i + 1) % 8] == 1) for i in range(8))
            c = (P[0] * P[2] * P[4] == 0) & (P[2] * P[4] * P[6] == 0) if k == 0 else (P[0] * P[2] * P[6] == 0) & (P[0] * P[4] * P[6] == 0)
            d = (m == 1) & (n >= 2) & (n <= 6) & (a == 1) & c; m[d] = 0; gone += int(d.sum())
        if not gone: return m[1:-1, 1:-1]


def strokes(sk):
    """The thinned lines as chains, from end or crossing to end or crossing."""
    on = set(zip(*(v.tolist() for v in np.nonzero(sk)))); N = [(-1, 0), (0, 1), (1, 0), (0, -1), (-1, -1), (-1, 1), (1, 1), (1, -1)]
    def near(p):
        # (A corner's own two neighbours are neighbours of each other: the slanting one is then no way of its own.)
        four = [(p[0] + d[0], p[1] + d[1]) for d in N[:4] if (p[0] + d[0], p[1] + d[1]) in on]
        slant = [(p[0] + d[0], p[1] + d[1]) for d in N[4:] if (p[0] + d[0], p[1] + d[1]) in on and (p[0] + d[0], p[1]) not in on and (p[0], p[1] + d[1]) not in on]
        return four + slant
    ways = {p: near(p) for p in on}; knots = {p for p in on if len(ways[p]) != 2}; seen, out = set(), []
    def walk(a, b):
        chain = [a, b]; seen.add((a, b)); seen.add((b, a))
        while chain[-1] not in knots:
            on_ = [q for q in ways[chain[-1]] if q != chain[-2]]
            if not on_ or (chain[-1], on_[0]) in seen: break
            seen.add((chain[-1], on_[0])); seen.add((on_[0], chain[-1])); chain.append(on_[0])
        return chain
    for k in sorted(knots):
        for q in ways[k]:
            if (k, q) not in seen: out.append(walk(k, q))
    for p in sorted(on):
        for q in ways[p]:
            if (p, q) not in seen: out.append(walk(p, q))
    return [np.array(c, float)[:, ::-1] + 0.5 for c in out if len(c) > 1]


def even(p, step):
    """The same line in even steps."""
    d = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(p, axis=0).T))]); t = np.linspace(0, d[-1], max(int(d[-1] / step), 1) + 1); return np.column_stack([np.interp(t, d, p[:, 0]), np.interp(t, d, p[:, 1])])


def runs(p, keep, least):
    """What is left of a line where it is not to be kept."""
    out, now = [], []
    for q, k in zip(p, keep):
        if k: now.append(q)
        elif now: out.append(now); now = []
    if now: out.append(now)
    return [np.array(c) for c in out if len(c) > 1 and np.hypot(*np.diff(np.array(c), axis=0).T).sum() > least]


def within(lines, ring, both):
    """The lines that the outline does not have already. In the plan (both) those of the port side, and the same to starboard: she is
    the same on both, and the picture of her is whole on one."""
    edge = even(np.vstack([ring, ring[:1]]), 0.002); out = []
    for c in lines:
        q = even(c, 0.002); keep = np.array([np.hypot(*(edge - v).T).min() > 0.0045 for v in q])
        if both: keep &= q[:, 1] <= 0.0005
        for part in runs(q, keep, 0.008):
            part = simple(part, 0.0007); out.append(part)
            if both and part[:, 1].min() < -0.002: out.append(part * [1, -1])
    return out


def view(name, bow):
    sil, art = png(os.path.join(HERE, 'ship_views', f'ship_{name}_sil.png')), png(os.path.join(HERE, 'ship_views', f'ship_{name}_lines.png'))
    k = sil.shape[0] // 1024 or 1; sil = smaller(sil, k); art = smaller(art, art.shape[0] // 1024 or 1)
    ys, xs = np.nonzero(sil > 0.5); x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1; mid = np.array([(x0 + x1) / 2, (y0 + y1) / 2]); L = (y1 - y0) if bow == 'up' else (x1 - x0)
    # (The bow is up in the plan's picture and to the right in the profile's.)
    to = (lambda p: np.column_stack([-(p[:, 1] - mid[1]), p[:, 0] - mid[0]]) / L) if bow == 'up' else (lambda p: np.column_stack([p[:, 0] - mid[0], -(p[:, 1] - mid[1])]) / L)
    area = lambda r: abs(np.sum(r[:, 0] * np.roll(r[:, 1], 1) - r[:, 1] * np.roll(r[:, 0], 1))) / 2
    out = [closed(r, 0.6) for r in rings(sil) if area(r) > 60]
    ln = [simple(c, 0.8) for c in strokes(thin(art > 0.4))]; ln = [c for c in ln if np.hypot(*np.diff(c, axis=0).T).sum() > 5.0]
    out, ln = [to(r) for r in out], [to(c) for c in ln]
    return out, within(ln, out[0], bow == 'up'), ((y1 - y0) if bow != 'up' else (x1 - x0)) / L


def table(name, parts):
    rows = ',\n'.join('\t{ ' + ', '.join(f'{{ {x:.4f}f, {y:.4f}f }}' for x, y in p) + ' }' for p in parts)
    return f'const TArray<TArray<FVector2f>> {name} =\n{{\n{rows}\n}};\n'


if __name__ == '__main__':
    text = '// Made by tools/okudagram/trace_ship_views.py from the ship\'s own model: do not edit.\n'
    for name, bow, called in (('top', 'up', 'Plan'), ('side', 'right', 'Profile')):
        o, l, tall = view(name, bow); text += table(f'{called}Outline', o) + table(f'{called}Lines', l)
        print(f'{called}: {len(o)} rings of {sum(map(len, o))} points, {len(l)} lines of {sum(map(len, l))}, {tall:.3f} of her length across')
    open(OUT, 'w', newline='\n', encoding='utf-8').write(text); print(os.path.normpath(OUT), len(text) // 1024, 'KB')
