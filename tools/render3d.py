#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Our own small 3D renderer: models built from soft solids (signed distance fields), ray-marched with numpy and
reduced to sprites. The models are in models3d.py. Needs numpy and Pillow.

    render3d.py [name...]     renders everything (or the sprites whose names start so) into art/
    render3d.py --sheet out.png [name...]     the same sprites, enlarged on the deck colour, to look at

Axes: x right, y away from the viewer, z up. The models count 32 units to a tile; a tile is TILE pixels. The camera looks north and
50 degrees down, without perspective, so a sprite fits any tile. The light comes from the upper left."""
import math, os, sys
os.environ.setdefault('OPENBLAS_NUM_THREADS', '1')
import numpy as np

F = np.float32
TILE = 38                                   # pixels a tile; every picture is rendered at this size, none is stretched
K = TILE / 32
px = lambda v: int(v * K + .5)
PITCH = math.radians(50)
SP, CP = math.sin(PITCH), math.cos(PITCH)
VIEW = np.array([0, CP, -SP], F)            # into the scene
UP = np.array([0, SP, CP], F)
SHADOWS = (90, 130, 170)                    # alpha of the baked ground shadow, three steps


def unit(*v):
    v = np.array(v, F)
    return v / np.linalg.norm(v)


KEY = unit(-0.62, -0.26, 0.74)
DROP = unit(-0.30, 0.10, 0.95)              # steeper, so shadows stay under their owners
FILL = unit(0.75, -0.55, 0.30)
BACK = unit(0.35, 0.90, 0.30)


def rx(d): a = math.radians(d); c, s = math.cos(a), math.sin(a); return np.array([[1, 0, 0], [0, c, -s], [0, s, c]], F)
def ry(d): a = math.radians(d); c, s = math.cos(a), math.sin(a); return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]], F)
def rz(d): a = math.radians(d); c, s = math.cos(a), math.sin(a); return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]], F)


# ---------------------------------------------------------------- colour

def _lin(c): c = np.asarray(c, float) / 255; return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
_A = np.array([[0.4122214708, 0.5363325363, 0.0514459929], [0.2119034982, 0.6806995451, 0.1073969566], [0.0883024619, 0.2817188376, 0.6299787005]])
_B = np.array([[0.2104542553, 0.7936177850, -0.0040720468], [1.9779984951, -2.4285922050, 0.4505937099], [0.0259040371, 0.4072456426, -0.4326608024]])


def ramp(n, *keys):
    """n colours evenly between hex keys, mixed in OKLab so the middle stays clean."""
    lab = [_B @ np.cbrt(_A @ _lin([int(k[i:i + 2], 16) for i in (0, 2, 4)])) for k in keys]
    out = []
    for t in np.linspace(0, len(keys) - 1, n):
        i = min(int(t), len(keys) - 2)
        v = lab[i] + (lab[i + 1] - lab[i]) * (t - i)
        c = np.linalg.inv(_A) @ (np.linalg.inv(_B) @ v) ** 3
        c = np.clip(np.where(c <= 0.0031308, 12.92 * c, 1.055 * np.clip(c, 0, 9) ** (1 / 2.4) - 0.055), 0, 1)
        out.append(tuple(int(round(x * 255)) for x in c))
    return out


# name: (colours dark to light, gain, shine, glow). glow > 0: shows this shade whatever the light.
MAT = {}
OUTLINE = (7, 8, 13)


def mat(name, colours, gain=1.0, shine=0.0, glow=0.0):
    MAT[name] = (colours, gain, shine, glow)


# ---------------------------------------------------------------- solids

class Part:
    __slots__ = ('kind', 'c', 'R', 'v', 'mat', 'k', 'g', 'op', 'bound')


class Model:
    """A list of solids. Parts with the same group g melt together over k units; others meet hard."""
    turned = None                               # every new model starts turned like this

    def __init__(s):
        s.p, s.paints, s.shades = [], [], []
        s.R, s.t = np.eye(3, dtype=F) if Model.turned is None else Model.turned, np.zeros(3, F)
        s.stack = []

    def push(s, R=None, t=(0, 0, 0), about=(0, 0, 0)):
        s.stack.append((s.R, s.t))
        R = np.eye(3, dtype=F) if R is None else R
        about = np.array(about, F)
        s.t = s.t + s.R @ (np.array(t, F) + about - R @ about)
        s.R = s.R @ R
        return s

    def pop(s):
        s.R, s.t = s.stack.pop()

    def __enter__(s): return s
    def __exit__(s, *_): s.pop()

    def at(s, p): return s.R @ np.array(p, F) + s.t

    def _add(s, kind, c, v, mat, rot, k, g, op, bound):
        q = Part()
        q.kind, q.v, q.mat, q.k, q.g, q.op, q.bound = kind, v, mat, k, g, op, bound
        q.c = s.at(c)
        q.R = s.R if rot is None else s.R @ rot
        if op == 'paint': s.paints.append(q)
        else: s.p.append(q)
        return s

    def ell(s, c, r, mat, rot=None, k=2.0, g=None, op='add'):
        r = (r, r, r) if np.isscalar(r) else r
        return s._add('ell', c, np.array(r, F), mat, rot, k, g, op, max(r))

    def box(s, c, h, mat, r=0.6, rot=None, k=2.0, g=None, op='add'):
        return s._add('box', c, (np.array(h, F) - r, r), mat, rot, k, g, op, float(np.linalg.norm(h)))

    def cyl(s, c, r, h, mat, e=0.4, rot=None, k=2.0, g=None, op='add'):      # along its own z, half height h
        return s._add('cyl', c, (r - e, h - e, e), mat, rot, k, g, op, math.hypot(r, h))

    def tor(s, c, r, w, mat, rot=None, k=2.0, g=None, op='add'):
        return s._add('tor', c, (r, w), mat, rot, k, g, op, r + w)

    def cap(s, a, b, ra, rb, mat, k=2.0, g=None, op='add'):
        a, b = np.array(a, F), np.array(b, F)
        m = (a + b) / 2
        s._add('cap', m, None, mat, None, k, g, op, float(np.linalg.norm(b - a)) / 2 + max(ra, rb))
        q = s.paints[-1] if op == 'paint' else s.p[-1]
        q.v = (s.at(a), s.at(b), ra, rb)
        return s

    def die(s, c, field, step, h, bevel, mat, rot=None, k=0, g=None, op='add'):
        """A plate cut out along any outline: field = distance to it on a grid (rows downwards), step units apart. x right, z up, y through it."""
        r, w = field.shape
        return s._add('die', c, (field, step, h, bevel), mat, rot, k, g, op, float(math.hypot(r * step / 2, w * step / 2, h)))

    def limb(s, pts, rs, mat, k=1.5, g=None):
        for i in range(len(pts) - 1):
            s.cap(pts[i], pts[i + 1], rs[i], rs[i + 1], mat, k, g)
        return s

    def paint(s, fn, mat):                      # fn(local points) -> mask
        R, t = s.R, s.t
        s.paints.append((lambda p: fn((p - t) @ R), mat))
        return s

    def shade(s, fn):                           # fn(local points) -> factor
        R, t = s.R, s.t
        s.shades.append(lambda p: fn((p - t) @ R))
        return s


def part_dist(q, p):
    if q.kind == 'cap':
        a, b, ra, rb = q.v
        ba = b - a
        pa = p - a
        h = np.clip((pa @ ba) / max(float(ba @ ba), 1e-6), 0, 1)
        d = pa - h[:, None] * ba
        return np.sqrt(np.einsum('ij,ij->i', d, d)) - (ra + (rb - ra) * h)
    l = (p - q.c) @ q.R
    if q.kind == 'ell':
        a = l / q.v
        k0 = np.sqrt(np.einsum('ij,ij->i', a, a))
        if q.op == 'cut': return (k0 - 1) * float(q.v.min())        # the usual estimate stalls in the middle of a hollow
        a /= q.v
        k1 = np.sqrt(np.einsum('ij,ij->i', a, a))
        return k0 * (k0 - 1) / np.maximum(k1, 1e-6)
    if q.kind == 'box':
        h, r = q.v
        d = np.abs(l) - h
        o = np.maximum(d, 0)
        return np.sqrt(np.einsum('ij,ij->i', o, o)) + np.minimum(d.max(1), 0) - r
    if q.kind == 'cyl':
        r, h, e = q.v
        dx = np.hypot(l[:, 0], l[:, 1]) - r
        dz = np.abs(l[:, 2]) - h
        return np.hypot(np.maximum(dx, 0), np.maximum(dz, 0)) + np.minimum(np.maximum(dx, dz), 0) - e
    if q.kind == 'die':
        f, st, h, b = q.v
        u, v = l[:, 0] / st + f.shape[1] / 2 - .5, f.shape[0] / 2 - .5 - l[:, 2] / st
        cu, cv = np.clip(u, 0, f.shape[1] - 1.001), np.clip(v, 0, f.shape[0] - 1.001)
        i, j = cu.astype(np.int32), cv.astype(np.int32)
        a, e = cu - i, cv - j
        d = (f[j, i] * (1 - a) + f[j, i + 1] * a) * (1 - e) + (f[j + 1, i] * (1 - a) + f[j + 1, i + 1] * a) * e + np.hypot(u - cu, v - cv) * st
        y = np.abs(l[:, 1]) - h
        return np.maximum(np.hypot(np.maximum(d, 0), np.maximum(y, 0)) + np.minimum(np.maximum(d, y), 0), (d + y + b) * .7071)
    r, w = q.v
    return np.hypot(np.hypot(l[:, 0], l[:, 1]) - r, l[:, 2]) - w


def dist(m, p, want_mat=False):
    groups, best, who = {}, None, None
    hollow = {}                                 # whose skin a point in a cut-out belongs to: not to what was cut away
    if want_mat:
        for q in m.p:
            if q.op == 'cut': hollow[q.g] = np.maximum(hollow[q.g], -part_dist(q, p)) if q.g in hollow else -part_dist(q, p)
    for i, q in enumerate(m.p):
        d = part_dist(q, p)
        key = q.g if q.g is not None else i
        if q.op == 'cut':
            groups[key] = np.maximum(groups[key], -d)
            continue
        if want_mat:
            e = np.maximum(d, hollow[key]) if key in hollow else d
            if best is None: best, who = e.copy(), np.full(len(p), i, np.int32)
            else:
                c = e < best
                best[c] = e[c]; who[c] = i
        if key in groups:
            k = q.k
            o = groups[key]
            if k > 0:
                h = np.maximum(k - np.abs(o - d), 0) / k
                groups[key] = np.minimum(o, d) - h * h * k * 0.25
            else: groups[key] = np.minimum(o, d)
        else: groups[key] = d
    it = iter(groups.values())
    out = next(it)
    for d in it: out = np.minimum(out, d)
    return (out, who) if want_mat else out


# ---------------------------------------------------------------- the picture

def march(m, o, near, far, steps=56):
    t = np.full(len(o), near, F) if np.isscalar(near) else near.copy()
    far = np.broadcast_to(far, len(o))
    live = np.arange(len(o))
    hit = np.zeros(len(o), bool)
    for _ in range(steps):
        d = dist(m, o[live] + t[live, None] * VIEW)
        t[live] += d * 0.9
        ok = d < 0.04
        hit[live[ok]] = True
        live = live[~ok & (t[live] < far[live])]
        if not len(live): break
    return t, hit


def soft(m, p, l, n=14, k=5.0, start=0.8):
    """How much of the light l reaches p, 0..1."""
    s = np.ones(len(p), F)
    t = np.full(len(p), start, F)
    for _ in range(n):
        d = dist(m, p + t[:, None] * l)
        s = np.minimum(s, np.clip(0.5 + 0.5 * k * d / t, 0, 1))
        t += np.clip(d, 0.7, 5)
    return s * s * (3 - 2 * s)


def render(m, w=32, h=32, ox=16, oy=23, ss=5, ground=True, outline=True, edges=True, full=False, light=1.0, ao_scale=1.0, zoom=1.0):
    """RGBA uint8 (h, w, 4). (ox, oy) is where the model's origin lands. full: covers every pixel (tiles)."""
    w, h, ox, oy, zoom = px(w), px(h), px(ox), px(oy), zoom * K        # asked for in units, drawn in pixels
    n = w * h * ss * ss
    j, i = np.divmod(np.arange(n), w * ss)
    X = (((i + 0.5) / ss - ox) / zoom).astype(F)
    Y = ((oy - (j + 0.5) / ss) / zoom).astype(F)
    o = np.zeros((n, 3), F)
    o[:, 0] = X
    o += Y[:, None] * UP
    keep = np.zeros(n, bool)
    lo, hi = 1e9, -1e9
    for q in m.p:
        cx, cy, cz = float(q.c[0]), float(q.c @ UP), float(q.c @ VIEW)
        b = q.bound + 1.5
        keep |= (X - cx) ** 2 + (Y - cy) ** 2 < b * b
        lo, hi = min(lo, cz - b), max(hi, cz + b)
    idx = np.nonzero(keep)[0]
    t, hit = march(m, o[idx], lo, hi)
    pt = o[idx] + t[:, None] * VIEW
    if ground:                                  # nothing below the deck
        hit &= pt[:, 2] > -0.6
    hi_i = idx[hit]
    p = pt[hit]
    depth = np.full(n, 1e6, F)
    depth[hi_i] = t[hit]
    mats = list(MAT)
    mid = np.full(n, -1, np.int32)
    val = np.zeros(n, F)
    if len(p):
        d0, who = dist(m, p, True)
        e = 0.12
        nrm = np.zeros_like(p)
        for sx, sy, sz in ((1, -1, -1), (-1, -1, 1), (-1, 1, -1), (1, 1, 1)):
            v = np.array([sx, sy, sz], F)
            nrm += v * dist(m, p + v * e)[:, None]
        nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-6)
        ao = np.ones(len(p), F)
        for step, wt in ((1.2, 0.34), (2.6, 0.24), (5.0, 0.14), (8.5, 0.07)):
            d = dist(m, p + nrm * step)
            if ground: d = np.minimum(d, p[:, 2] + nrm[:, 2] * step + 0.4)
            ao -= wt * ao_scale * np.clip((step - d) / step, 0, 1)
        ao = np.clip(ao, 0.12, 1)
        sh = soft(m, p + nrm * 0.3, KEY)
        nl = np.clip(nrm @ KEY, 0, 1) * sh
        fill = 0.5 + 0.5 * (nrm @ FILL)
        facing = np.clip(-(nrm @ VIEW), 0, 1)
        rim = (1 - facing) ** 2.2 * np.clip(nrm @ BACK + 0.25, 0, 1)
        half = unit(*(KEY - VIEW))
        spec = np.clip(nrm @ half, 0, 1) ** 26 * sh
        part_m = np.array([mats.index(q.mat) for q in m.p], np.int32)
        pm = part_m[who]
        for q in m.paints:
            if isinstance(q, tuple): c = q[0](p); name = q[1]
            else: c = part_dist(q, p) < 0; name = q.mat
            pm[c] = mats.index(name)
        gain = np.array([MAT[k][1] for k in mats], F)[pm]
        shine = np.array([MAT[k][2] for k in mats], F)[pm]
        glow = np.array([MAT[k][3] for k in mats], F)[pm]
        s = (ao * (0.13 + 0.17 * fill) + 0.56 * nl * (0.55 + 0.45 * ao) + 0.42 * rim * ao) * gain * light + shine * spec
        for f in m.shades: s = s * f(p)
        s = np.where(glow > 0, glow * (0.72 + 0.28 * facing) + 0.25 * spec, s)
        mid[hi_i] = pm
        val[hi_i] = s
    # Reduce: the commonest material wins the pixel and keeps its own mean shade, so edges stay crisp.
    def cells(a): return a.reshape(h, ss, w, ss).transpose(0, 2, 1, 3).reshape(h, w, ss * ss)
    cm, cv, cd = cells(mid), cells(val), cells(depth)
    cover = (cm >= 0).mean(2)
    rgb = np.zeros((h, w, 4), np.uint8)
    solid = cover >= (0.0001 if full else 0.42)
    weight = np.array([1.9 if MAT[k][3] > 0 else 1.0 for k in mats])
    zd = np.where(cm >= 0, cd, np.nan)
    with np.errstate(all='ignore'):
        import warnings
        with warnings.catch_warnings():
            warnings.simplefilter('ignore')
            z = np.nanmean(zd, axis=2)
    for y in range(h):
        for x in range(w):
            if not solid[y, x]: continue
            c = cm[y, x]
            cnt = np.bincount(c[c >= 0], minlength=len(mats)) * weight
            k = int(cnt.argmax())
            v = float(cv[y, x][c == k].mean())
            cols, _, _, glow = MAT[mats[k]]
            if edges and glow == 0:             # a line where something nearer passes in front
                for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
                    a, b = y + dy, x + dx
                    if 0 <= a < h and 0 <= b < w and solid[a, b] and z[y, x] - z[a, b] > 4.0 / zoom:
                        v *= 0.55
                        break
            rgb[y, x, :3] = cols[int(np.clip(v * len(cols), 0, len(cols) - 1))]
            rgb[y, x, 3] = 255
    if outline and not full:
        out = np.zeros((h, w), bool)
        out[1:] |= solid[:-1]; out[:-1] |= solid[1:]; out[:, 1:] |= solid[:, :-1]; out[:, :-1] |= solid[:, 1:]
        out &= ~solid
        rgb[out] = (*OUTLINE, 255)
    if ground and not full:                     # the shadow on the deck
        gs = 2
        gj, gi = np.divmod(np.arange(w * h * gs * gs), w * gs)
        g = np.zeros((len(gj), 3), F)
        g[:, 0] = ((gi + 0.5) / gs - ox) / zoom
        g[:, 1] = (oy - (gj + 0.5) / gs) / SP / zoom
        s = soft(m, g, DROP, 12, 3.0, 0.4)
        a = np.clip(dist(m, g + np.array([0, 0, 1.5], F)) / 4 + 0.35, 0, 1)
        dark = (1 - (0.35 + 0.65 * s) * a).reshape(h, gs, w, gs).mean((1, 3))
        free = rgb[:, :, 3] == 0
        for lim, al in zip((0.30, 0.55, 0.78), SHADOWS):
            c = free & (dark > lim)
            rgb[c] = (0, 0, 0, al)
    return rgb


# ---------------------------------------------------------------- rooms

# Which way a pixel faces, for the torch at run time: flat, E, N, W, S, NE, NW, and leaning south (the top of a pipe).
FACES = np.array([(0, 0, 1), (.88, 0, .47), (0, .88, .47), (-.88, 0, .47), (0, -.95, .30), (.64, .64, .42), (-.64, .64, .42), (0, -.62, .78)], F)


def _room_block(job):
    make, bx, by, W, H, ss = job
    m = make()
    n = TILE + 2                                # one pixel more on every side, for the lines
    # only what can be seen, or can shade what is seen, from here
    cx, cy, half = (bx + TILE / 2 - W / 2) / K, (H / 2 - by - TILE / 2) / K, 24 + 13
    m.p = [q for q in m.p if q.bound > 400 or (abs(float(q.c[0]) - cx) < half + q.bound and abs(float(q.c @ UP) - cy) < half + q.bound)]
    j, i = np.divmod(np.arange(n * n * ss * ss), n * ss)
    X = (((i + .5) / ss - 1 + bx - W / 2) / K).astype(F); Y = ((H / 2 - ((j + .5) / ss - 1 + by)) / K).astype(F)
    o = np.zeros((len(X), 3), F); o[:, 0] = X; o += Y[:, None] * UP
    # start on the plane 48 above the deck
    t0 = (48 - o[:, 2]) / VIEW[2]
    t, hit = march(m, o, t0, t0 + 140, 90)
    p = o + t[:, None] * VIEW
    d0, who = dist(m, p, True)
    e, nrm = .12, np.zeros_like(p)
    for sx, sy, sz in ((1, -1, -1), (-1, -1, 1), (-1, 1, -1), (1, 1, 1)):
        v = np.array([sx, sy, sz], F); nrm += v * dist(m, p + v * e)[:, None]
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-6)
    ao = np.ones(len(p), F)
    for step, wt in ((1.2, .30), (2.6, .22), (5.0, .16), (9.0, .12), (14.0, .08)):
        ao -= wt * np.clip((step - dist(m, p + nrm * step)) / step, 0, 1)
    ao = np.clip(ao, .10, 1)
    sh = soft(m, p + nrm * .3, unit(-.34, -.30, .90), 12, 3.0)
    s = ao * (.30 + .16 * (.5 + .5 * (nrm @ FILL)) + .30 * np.clip(nrm @ KEY, 0, 1) * (.35 + .65 * sh))
    mats = list(MAT)
    pm = np.array([mats.index(q.mat) for q in m.p], np.int32)[who]
    for fn, name in m.paints: pm[fn(p)] = mats.index(name)
    gain, shine, glow = (np.array([MAT[k][q] for k in mats], F)[pm] for q in (1, 2, 3))
    s = s * gain + shine * np.clip(nrm @ unit(*(KEY - VIEW)), 0, 1) ** 26 * sh
    for f in m.shades: s = s * f(p)
    s = np.where(glow > 0, glow * np.clip(.35 + ao, 0, 1), s)
    def cells(a): return a.reshape(n, ss, n, ss, *a.shape[1:]).swapaxes(1, 2).reshape(n, n, ss * ss, *a.shape[1:])
    cm, cv, cn, cd = cells(pm), cells(s), cells(nrm), cells(t - t0)
    z = cd.mean(2)
    out = np.zeros((TILE, TILE, 4), np.uint8)
    for y in range(TILE):
        for x in range(TILE):
            c = cm[y + 1, x + 1]
            cnt = np.bincount(c, minlength=len(mats)) * np.array([1.6 if MAT[k][3] > 0 else 1 for k in mats])
            k = int(cnt.argmax()); q = c == k
            v = float(cv[y + 1, x + 1][q].mean())
            cols = MAT[mats[k]][0]
            if MAT[mats[k]][3] == 0:
                for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
                    if z[y + 1, x + 1] - z[y + 1 + dy, x + 1 + dx] > 5: v *= .62; break
            u = cn[y + 1, x + 1][q].mean(0)
            out[y, x, :3] = cols[int(np.clip(v * len(cols), 0, len(cols) - 1))]
            out[y, x, 3] = 248 + int((FACES @ (u / max(np.linalg.norm(u), 1e-6))).argmax())
    return bx, by, out


def room_picture(make, pool, W=11 * TILE, H=11 * TILE, ss=3):
    """A whole room as one model, a tile at a time. Alpha is 248 + the face."""
    im = np.zeros((H, W, 4), np.uint8)
    for bx, by, a in pool.imap_unordered(_room_block, [(make, x, y, W, H, ss) for y in range(0, H, TILE) for x in range(0, W, TILE)]):
        im[by:by + TILE, bx:bx + TILE] = a
    return im


def ik(a, b, l1, l2, pole):
    """The middle joint of a two-bone limb from a to b, bent towards pole."""
    a, b, pole = (np.array(v, float) for v in (a, b, pole))
    d = b - a
    n = min(np.linalg.norm(d), (l1 + l2) * 0.999)
    u = d / max(np.linalg.norm(d), 1e-6)
    x = (l1 * l1 - l2 * l2 + n * n) / (2 * n)
    y = math.sqrt(max(l1 * l1 - x * x, 0))
    side = pole - u * (pole @ u)
    side /= max(np.linalg.norm(side), 1e-6)
    return a + u * x + side * y


# ---------------------------------------------------------------- running

def _job(name):
    import models3d
    a = models3d.SPRITES[name]()            # a picture, or a picture and how far its frame starts before the tile
    im, (ax, ay) = a if isinstance(a, tuple) else (a, (0, 0))
    return name, (im, (ax, ay) if im.shape[2] == 2 else (px(ax + 16) - px(16), px(ay + 22) - px(22)))


def store(art, pics):
    """A few sheets and an index, not a file for every frame. index: name -> sheet, x, y, w, h, anchor x, y, bands."""
    import json
    from PIL import Image
    sheets, index = {}, {}
    for n in sorted(pics):
        a, at = pics[n]
        key = n if n.startswith('room_') or n in ('title_wreck', 'title_rim', 'ground') else 'effects' if a.shape[2] == 2 else 'turning' if n.startswith(('big_', 'spin_')) else 'creatures' if n.split('_')[0] in ('diver', 'stalker', 'crawler', 'sleeper', 'sleep', 'shade', 'listener', 'mimic') else 'things'
        sheets.setdefault(key, []).append((n, a, at))
    for key, items in sheets.items():
        x = y = row = 0; W = 1216 if len(items) > 1 else items[0][1].shape[1]; spots = []
        for n, a, at in sorted(items, key=lambda q: (-q[1].shape[0], q[0])):
            h, w = a.shape[:2]
            if x + w > W: x, y, row = 0, y + row, 0
            spots.append((x, y, a)); index[n] = [key, x, y, w, h, int(at[0]), int(at[1]), a.shape[2]]
            x += w; row = max(row, h)
        im = np.zeros((y + row, W, 4), np.uint8)
        for x, y, a in spots:
            im[y:y + a.shape[0], x:x + a.shape[1]] = a if a.shape[2] == 4 else a[:, :, [0, 0, 0, 1]]
        Image.fromarray(im).save(os.path.join(art, key + '.png'), optimize=True)
    with open(os.path.join(art, 'index.json'), 'w') as f:
        f.write('{\n' + ',\n'.join('%s: %s' % (json.dumps(n), json.dumps(index[n])) for n in sorted(index)) + '\n}\n')


def load(art):
    import json
    from PIL import Image
    index = json.load(open(os.path.join(art, 'index.json'))); sheets = {}
    out = {}
    for n, (key, x, y, w, h, ax, ay, bands) in index.items():
        if not os.path.exists(os.path.join(art, key + '.png')): continue
        if key not in sheets: sheets[key] = np.asarray(Image.open(os.path.join(art, key + '.png')).convert('RGBA'))
        a = sheets[key][y:y + h, x:x + w]
        out[n] = (a[:, :, [0, 3]] if bands == 2 else a).copy(), (ax, ay)
    return out


def main():
    os.nice(15)                                 # somebody may be using this machine
    from multiprocessing import Pool
    from PIL import Image
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import models3d
    args = sys.argv[1:]
    sheet = None
    if args[:1] == ['--sheet']: sheet, args = args[1], args[2:]
    import rooms3d, scenes3d
    models3d.SPRITES.update({'room_' + k: None for k in rooms3d.ROOMS}); models3d.SPRITES.update({k: None for k in scenes3d.SCENES})
    names = [n for n in models3d.SPRITES if not args or any(n.startswith(a) for a in args)]
    skip = os.environ.get('SKIP', '').split()
    names = [n for n in names if not any(n.startswith(k) for k in skip)]
    if sheet: names.sort(key=lambda n: next((i for i, a in enumerate(args) if n.startswith(a)), 0))
    art = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'art')
    # Finished pictures go into the art folder's spare file as they come, so a stopped run goes on where it was (--fresh: do not).
    import pickle, time
    spare = os.path.join(art, 'spare.pkl')
    done = {}
    if not sheet and os.path.exists(spare) and 'FRESH' not in os.environ: done = {n: a for n, a in pickle.load(open(spare, 'rb')).items() if n in names}
    saved = time.time()
    def keep(force=False):
        nonlocal saved
        if sheet or not force and time.time() - saved < 30: return
        with open(spare + '.new', 'wb') as f: pickle.dump(done, f)
        os.replace(spare + '.new', spare); saved = time.time()
    with Pool(int(os.environ.get('JOBS', 3))) as pool:
        for n, a in pool.imap_unordered(_job, [n for n in names if not n.startswith('room_') and n not in done and n not in scenes3d.SCENES], chunksize=1):
            done[n] = a; keep()
        for n in names:
            if n.startswith('room_') and n not in done: done[n] = room_picture(rooms3d.ROOMS[n[5:]], pool), (0, 0); keep()
        if any(n in scenes3d.SCENES and n not in done for n in names): done.update({n: a for n, a in scenes3d.pictures(pool).items() if n in names}); keep()
    keep(True)
    if not sheet:
        old = load(art) if os.path.exists(os.path.join(art, 'index.json')) and set(models3d.SPRITES) - set(done) else {}
        old = {n: a for n, a in old.items() if n in models3d.SPRITES}
        store(art, {**old, **done})
        os.remove(spare)
        print(len(names), 'pictures')
        return
    done = {n: a[0] for n, a in done.items()}
    z = int(os.environ.get('ZOOM', 4))
    rows, row, x = [], [], 0
    prev = None
    for n in names:
        stem = n.rstrip('0123456789')
        if done[n].shape[1] == 11 * TILE and done[n].shape[2] == 4: done[n] = done[n][:, :, :3]     # [:2] == 352: a room's alpha is not cover
        if row and (x + done[n].shape[1] * z + 8 > 1560 or stem != prev and prev is not None and x > 900):
            rows.append(row); row, x = [], 0
        row.append((x, done[n])); x += done[n].shape[1] * z + 8
        prev = stem
    rows.append(row)
    H = sum(max(a.shape[0] for _, a in r) * z + 8 for r in rows)
    im = Image.new('RGB', (1560, H), (22, 24, 30))
    y = 0
    for r in rows:
        for x, a in r:
            s = Image.fromarray(a).convert('RGBA')
            s = s.resize((s.width * z, s.height * z), Image.NEAREST)
            im.paste(s, (x, y), s)
        y += max(a.shape[0] for _, a in r) * z + 8
    im.save(sheet)
    print(len(names), 'sprites,', im.size)


if __name__ == '__main__':
    sys.modules['render3d'] = sys.modules['__main__']
    main()
