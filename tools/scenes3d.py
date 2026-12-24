# SPDX-License-Identifier: GPL-3.0-or-later
"""The big pictures: the title, in layers that drift against each other, and the metal the menus are made of.
These look straight at the scene: inside view() x is right, z is up and y is away from the viewer. See render3d.py."""
import functools, math, os
import numpy as np
from render3d import Model, mat, ramp, render, dist, march, soft, part_dist, rx, ry, rz, unit, UP, VIEW, K, F, MAT, px
import models3d
from models3d import noise, noise as _n

sin, cos, pi = math.sin, math.cos, math.pi
RIGHT = np.array([1, 0, 0], F)
cam = lambda x, y, z: unit(*(x * RIGHT + y * UP - z * VIEW))       # a direction as seen: right, up, towards the viewer

mat('t_hull', ramp(14, '020308', '0a1018', '1c2a3a', '3e5872', '86a6c0', 'e2f0fa'), 1.0, .12)       # under a cold star
mat('t_in',   ramp(8, '0a0404', '38160a', '8a3c12', 'e08a30', 'ffd890'), 1.0, .05)                  # by the last lamp
mat('t_lamp', ramp(3, 'ffb850', 'fff4d0'), 1.0, 0, .9)
mat('t_void', ramp(2, '020308', '04060c'), .3, 0)
mat('t_rim',  ramp(14, '020305', '070b0e', '0f171b', '1c2a2f', '34474c', '6b858a'), 1.0, .22)       # the airlock you stand in
mat('t_haz',  ramp(7, '080502', '2a1c08', '6a4a12', 'a87c24'), .9, .1)
mat('t_red',  ramp(3, '5a0c08', 'd83020', 'ff9070'), 1.0, 0, .8)


def view(m): return m.push(rx(-50))


def _scene_block(job):
    make, bx, by, W, H, ss, opt = job
    m = make()
    n, Z = 38, K * opt.get('zoom', 1.0)
    cx, cy, half = (bx + 18 - W / 2) / Z, (H / 2 - by - 18) / Z, 40
    m.p = [q for q in m.p if q.bound > 400 or (abs(float(q.c[0]) - cx) < half + q.bound and abs(float(q.c @ UP) - cy) < half + q.bound)]
    out = np.zeros((36, 36, 4), np.uint8)
    if not any(q.op != 'cut' for q in m.p): return bx, by, out
    # a group must not begin with a cut
    first = {q.g for q in m.p if q.op != 'cut'}
    m.p = [q for q in m.p if q.op != 'cut' or q.g in first]
    j, i = np.divmod(np.arange(n * n * ss * ss), n * ss)
    X = (((i + .5) / ss - 1 + bx - W / 2) / Z).astype(F); Y = ((H / 2 - ((j + .5) / ss - 1 + by)) / Z).astype(F)
    o = np.zeros((len(X), 3), F); o[:, 0] = X; o += Y[:, None] * UP
    t, hit = march(m, o, np.full(len(o), -opt.get('near', 160), F), opt.get('far', 260), 110)
    mats = list(MAT)
    pm = np.full(len(o), -1, np.int32); s = np.zeros(len(o), F)
    p = (o + t[:, None] * VIEW)[hit]
    if len(p):
        d0, who = dist(m, p, True)
        e, nrm = .12, np.zeros_like(p)
        for a, b, c in ((1, -1, -1), (-1, -1, 1), (-1, 1, -1), (1, 1, 1)):
            v = np.array([a, b, c], F); nrm += v * dist(m, p + v * e)[:, None]
        nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-6)
        ao = np.ones(len(p), F)
        for step, wt in ((1.4, .28), (3, .2), (6, .15), (12, .12)): ao -= wt * np.clip((step - dist(m, p + nrm * step)) / step, 0, 1)
        ao = np.clip(ao, .08, 1)
        key, fill = opt['key'], opt['fill']
        sh = soft(m, p + nrm * .3, key, 18, 4.0)
        nl = np.clip(nrm @ key, 0, 1) * sh
        facing = np.clip(-(nrm @ VIEW), 0, 1)
        rim = (1 - facing) ** 2 * np.clip(nrm @ opt['back'] + .2, 0, 1)
        half_ = unit(*(key - VIEW))
        k = np.array([mats.index(q.mat) for q in m.p], np.int32)[who]
        for fn, name in m.paints: k[fn(p)] = mats.index(name)
        gain, shine, glow = (np.array([MAT[a][q] for a in mats], F)[k] for q in (1, 2, 3))
        v = (ao * (opt['amb'] + opt['fw'] * (.5 + .5 * (nrm @ fill))) + opt['kw'] * nl + opt['rw'] * rim * ao) * gain + shine * np.clip(nrm @ half_, 0, 1) ** 24 * sh
        for x, y, z, r, w, only in opt.get('lamps', ()):            # small lamps: where, reach, strength, the materials they light
            q = np.array(m.lamp_at((x, y, z)), F) - p; dd = np.linalg.norm(q, axis=1)
            on = np.array([a in only for a in mats])[k]
            v += on * w * np.clip(nrm @ RIGHT * 0 + np.einsum('ij,ij->i', nrm, q) / np.maximum(dd, .1), 0, 1) / (1 + (dd / r) ** 2)
        for f in m.shades: v = v * f(p)
        pm[hit] = k; s[hit] = np.where(glow > 0, glow, v)
    def cells(a): return a.reshape(n, ss, n, ss).swapaxes(1, 2).reshape(n, n, ss * ss)
    cm, cv, cd = cells(pm), cells(s), cells(np.where(hit, t, 1e4))
    z = cd.min(2)
    for y in range(36):
        for x in range(36):
            c = cm[y + 1, x + 1]
            if (c >= 0).mean() < .5: continue
            k = int(np.bincount(c[c >= 0], minlength=len(mats)).argmax()); v = float(cv[y + 1, x + 1][c == k].mean())
            cols = MAT[mats[k]][0]
            if MAT[mats[k]][3] == 0:
                for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
                    if z[y + 1, x + 1] - z[y + 1 + dy, x + 1 + dx] > 6: v *= .6; break
                if opt.get('dither', True): v += (((by + y) % 2 * 2 + (bx + x) % 2 * 3) % 4 - 1.5) / 4 * .5 / len(cols)          # the least dither
            out[y, x, :3] = cols[int(np.clip(v * len(cols), 0, len(cols) - 1))]
            out[y, x, 3] = 255
    return bx, by, out


def scene(make, pool, W, H, ss=3, **opt):
    im = np.zeros((H + 36, W + 36, 4), np.uint8)
    for bx, by, a in pool.imap_unordered(_scene_block, [(make, x, y, W, H, ss, opt) for y in range(0, H, 36) for x in range(0, W, 36)]):
        im[by:by + 36, bx:bx + 36] = a
    return im[:H, :W]


# ---------------------------------------------------------------- the wreck, huge and close

WRECK = 326                                     # pixels square: the hatch and some to drift in


def wreck_model():
    """A ship you could walk about in for days, from the engines far down on the left to the bow above on the right.
    Torn open behind the bridge, and one lamp still burns in there."""
    m = Model(); rng = np.random.default_rng(12)
    m.push(rx(-50))
    m.push(ry(-27) @ rz(12), (-6, 0, -4))
    m.lamp_at = lambda p, R=m.R, t=m.t: R @ np.array(p, F) + t
    # engines: a block and four bells
    m.box((-128, 4, 0), (17, 27, 27), 't_hull', 2.0)
    for z in (-14, 14):
        for y in (-13, 17): m.cap((-142, y, z), (-158, y, z), 7.5, 12.5, 't_hull'); m.cyl((-170, y, z), 10.6, 2.2, 't_void', .3, ry(90)); m.tor((-168, y, z), 12, 1.4, 't_hull', ry(90))
    for z in (-28, 28): m.box((-124, 0, z), (15, 20, 2.4), 't_hull', .6)
    # the long hull, hollow, with a keel below and a spine above
    m.box((-24, 6, 0), (90, 26, 24), 't_hull', 3.0, g='h'); m.box((-24, 6, 0), (86, 22, 20), 't_hull', 1, g='h', op='cut')
    m.box((-34, 6, -27), (76, 14, 5), 't_hull', 1.2); m.box((-14, 8, 26), (60, 12, 3.6), 't_hull', 1.0)
    # the bow: it narrows to a blunt prow with a chin
    for i, (x, y, z, w) in enumerate(((66, 25, 23, 9), (80, 22.5, 20, 9), (95, 19, 16.5, 9), (110, 15, 13, 9), (124, 11, 9.6, 8), (136, 7, 6.6, 7))): m.box((x, 6, .6 * i), (w, y, z), 't_hull', 2.4, ry(-3 - i), k=9, g='bow')
    m.cap((78, 0, -18), (122, 4, -9), 6, 3, 't_hull', 6, 'bow'); m.cap((140, 6, 4), (172, 6, 8), 1.4, .5, 't_hull'); m.box((104, -11.5, 2), (9, 2.4, 3.6), 't_hull', .5, ry(-6) @ rz(12))
    # the bridge: a tower in three steps, its wings, a dish and masts
    m.box((-62, 4, 36), (22, 15, 13), 't_hull', 1.6); m.box((-66, 3, 54), (15, 12, 9), 't_hull', 1.4); m.box((-62, 2, 67), (12, 14, 5), 't_hull', 1.0); m.box((-62, -5, 67), (17, 5, 2.4), 't_hull', .8)
    for i in range(6): m.box((-71 + i * 3.7, -12.4, 67.4), (1.35, .8, 1.5), 't_void', .1)
    for z in (50, 56): m.box((-66, -9.2, z), (12.6, .8, 1.0), 't_void', .1)
    m.cap((-72, 6, 72), (-74, 6, 106), 1.1, .5, 't_hull'); m.box((-73, 6, 92), (7, .5, .5), 't_hull', .1); m.box((-73, 6, 99), (4, .4, .4), 't_hull', .1); m.ell((-74, 5.4, 107), 1.5, 't_red')
    m.cap((-52, 6, 71), (-50, 5, 84), .9, .7, 't_hull'); m.ell((-49, 3, 87), (7, 2.4, 6), 't_hull', ry(24)); m.ell((-48.4, 0.6, 87.4), (5.6, 1.6, 4.6), 't_void', ry(24))
    # plates, and rows of dead windows
    for i in range(12):
        for j, z in enumerate((-15.5, 0, 15.5)):
            x = -106 + i * 14.4 + (6 if j == 1 else 0)
            if rng.random() < .16 or x > 60: continue
            m.box((x, -20.2 - rng.uniform(0, .8), z), (6.7, 1.2, 7.2), 't_hull', .5, ry(rng.uniform(-1, 1)))
    for z in (-7.8, 7.8):
        for i in range(40):
            x = -108 + i * 4.3
            if x < 58 and rng.random() < .9: m.box((x, -20.6, z), (1.15, 1.4, 1.05), 't_void', .1)
    for i in range(20): m.box((rng.uniform(-104, 52), -21, rng.uniform(-21, 21)), (rng.uniform(1, 4), 1.2, rng.uniform(.8, 2.4)), 't_hull', .3)
    for i in range(16): m.box((rng.uniform(-70, 40), rng.uniform(-6, 18), 30), (rng.uniform(1.5, 5), 2.5, rng.uniform(1, 3)), 't_hull', .3)
    # the wound: a long ragged tear, from under the spine down to the keel
    tears = [(6, -20, 1, 9.5, 36, 26), (17, -20, 13, 10.5, 17, -16), (-3, -20, -14, 8.0, 17, 54), (24, -20, -2, 6.5, 17, -48), (-8, -20, 6, 5.5, 15, 70), (30, -20, 8, 4.0, 13, 62)]
    for x, y, z, w, h, t in tears: m.box((x, y, z), (w, 14, h), 't_hull', .2, ry(t), g='h', op='cut')
    for q in list(m.p):                         # what stood where it tore is gone
        if q.g is None and q.kind == 'box' and q.op == 'add':
            c = (np.linalg.inv(m.R) @ (q.c - m.t)) if True else 0
            if c[1] < -18 and any(abs((ry(t).T @ np.array([c[0] - x, 0, c[2] - z], F))[0]) < w + 3 and abs((ry(t).T @ np.array([c[0] - x, 0, c[2] - z], F))[2]) < h + 1 for x, y, z, w, h, t in tears): m.p.remove(q)
    for x, y, z, w, h, t in tears:          # its plates bent out along the edges
        for k in np.linspace(-.92, .92, 6):
            for sgn in (-1, 1):
                if rng.random() < .3: continue
                e = ry(t) @ np.array([sgn * (w + .5), 0, k * h], F) + np.array([x, 0, z], F); o = ry(t) @ np.array([sgn * rng.uniform(2, 6), 0, rng.uniform(-3, 3)], F)
                if abs(e[2]) > 22: continue
                if any(abs((ry(t2).T @ np.array([e[0] - x2, 0, e[2] - z2], F))[0]) < w2 - 1 and abs((ry(t2).T @ np.array([e[0] - x2, 0, e[2] - z2], F))[2]) < h2 - 1 for x2, y2, z2, w2, h2, t2 in tears if t2 != t): continue
                m.cap((e[0], -19.5, e[2]), (e[0] + o[0], -19.5 - rng.uniform(4, 10), e[2] + o[2]), 2.3, .4, 't_hull')
    # cut decks and a lamp inside
    for z in (-14, -1, 12): m.box((8, 6, z), (46, 20, .9), 't_in', .2)
    for x in (-18, 30): m.box((x, 8, 0), (.9, 18, 20), 't_in', .2)
    for x, z in ((-6, -9), (20, 3), (1, 15), (14, -10)): m.box((x, 0, z), (3.2, 3, 3.4), 't_in', .4, rz(rng.uniform(-30, 30)))
    m.ell((10, -8, 6.5), 1.9, 't_lamp'); m.cap((10, -8, 8), (10, -6, 11), .4, .4, 't_in')
    for i in range(5):                          # cables hang out of it
        x, z = rng.uniform(-6, 22), rng.uniform(-14, 14)
        m.limb([(x, -14, z), (x + rng.uniform(-3, 3), -26, z - 5), (x + rng.uniform(-7, 7), -30, z - rng.uniform(12, 22))], [.8, .6, .4], 't_hull', .3, 'w%d' % i)
    m.pop(); m.pop()
    return m


# ---------------------------------------------------------------- the airlock you stand in

RW, RH = 422, 514                               # the screen and six pixels all round, to drift in
HX, HY, HR = 0, 38, 125                         # the hatch: middle and radius, in units from the middle of the picture


def rim_model():
    m = Model(); rng = np.random.default_rng(8)
    m.push(rx(-50))
    m.lamp_at = lambda p, R=m.R, t=m.t: R @ np.array(p, F) + t
    m.box((0, 0, 0), (260, 14, 260), 't_rim', 1, g='wall'); m.cyl((HX, 0, HY), HR + 7, 40, 't_rim', 1, rx(90), g='wall', op='cut')
    # the hatch: a heavy ring with clamps and a painted edge
    m.tor((HX, -15, HY), HR + 9, 6.5, 't_rim', rx(90)); m.tor((HX, -9, HY), HR + 1.5, 3.4, 't_haz', rx(90)); m.tor((HX, 6, HY), HR + 3, 4, 't_rim', rx(90))
    m.shade(lambda p: np.ones(len(p), F))
    for i in range(16):
        t = i * pi / 8 + pi / 16
        m.box((HX + (HR + 15) * cos(t), -17, HY + (HR + 15) * sin(t)), (6.0, 5, 4.4), 't_rim', 1.0, ry(-math.degrees(t)))
        m.ell((HX + (HR + 18) * cos(t), -22, HY + (HR + 18) * sin(t)), 1.7, 't_rim')
    # plates on the wall, a pipe on each side, a hand wheel, cables
    for x in (-150, 150):
        for z in (-60, 10, 84, 158): m.box((x, -14.6, z), (27, 1.6, 32), 't_rim', 1.2)
        m.cap((x * .955, -17, -230), (x * .955, -17, 230), 3.6, 3.6, 't_rim'); m.cap((x * .955 + 9, -16, -230), (x * .955 + 9, -16, 230), 1.8, 1.8, 't_rim')
        for z in (-90, -10, 60, 140): m.box((x * .955 + 3, -18, z), (9, 4.4, 3), 't_rim', .8)
    m.box((0, -14.4, 184), (150, 1.8, 24), 't_rim', 1.4)            # the plate the name is sprayed on
    for x in (-143, 143):
        for z in (166, 202): m.ell((x, -16.6, z), 1.8, 't_rim')
    # the deck before the hatch, and a step
    m.box((0, -60, -84), (260, 60, 14), 't_rim', 1.5); m.box((0, -40, -64), (74, 26, 7), 't_rim', 1.2); m.box((0, -66.5, -64), (74, .8, 4.6), 't_haz', .3)
    m.paint(lambda p: False * p[:, 0] > 0, 't_haz')
    for i in range(9): m.box((-120 + i * 30, -121, -100), (13.2, 1.8, 26), 't_rim', 1.0)
    m.box((0, -118, -170), (260, 6, 40), 't_rim', 1.0)
    m.pop()
    return m


def debris_model(k):                            # what drifts between
    m = Model(); rng = np.random.default_rng(50 + k)
    m.push(rx(-50)); m.lamp_at = lambda p, R=m.R, t=m.t: R @ np.array(p, F) + t
    q = (1.0, .7, .5)[k]
    m.push(rz(30 + 50 * k) @ rx(20 + 60 * k))
    m.box((0, 0, 0), (11 * q, 1.6, 8 * q), 't_hull', .4); m.cap((-9 * q, 0, -4 * q), (8 * q, 3, 9 * q), 1.4, .8, 't_hull')
    for _ in range(4): m.box((rng.uniform(-8, 8) * q, -2, rng.uniform(-6, 6) * q), (rng.uniform(1, 3.5), 1, rng.uniform(1, 3)), 't_hull', .2)
    m.pop(); m.pop()
    return m


COLD = dict(key=cam(-.66, .70, .24), fill=cam(-.75, .35, .6), back=cam(-.5, .8, -.3), amb=.03, fw=.15, kw=.95, rw=.5)


def pictures(pool):
    """Everything here, by name: (picture, anchor)."""
    out = {}
    out['title_wreck'] = scene(wreck_model, pool, WRECK, WRECK, 3, near=230, far=330, zoom=1.22, lamps=((10, -9, 6, 13, 1.7, ('t_in',)), (10, -20, 6, 13, .45, ('t_hull',))), **COLD)
    out['title_rim'] = scene(rim_model, pool, RW, RH, 3, key=cam(.05, .25, -.45), fill=cam(-.3, .6, .7), back=cam(0, .3, -.8), amb=.17, fw=.30, kw=.6, rw=.5, near=320, far=420,
                             lamps=((0, -34, 38, 125, .7, ('t_rim', 't_haz')),))
    for k in range(3): out['title_bit_%d' % k] = scene(globals()['_bit%d' % k], pool, 40, 40, 4, near=60, far=140, **COLD)
    out['title_logo'] = logo(pool)
    out['ground'] = ground()
    d = models3d.diver('n', tilt=-34, size=1.62)
    out['title_diver'] = d[0] if isinstance(d, tuple) else d
    return {n: (im, (0, 0)) for n, im in out.items()}


def _bit0(): return debris_model(0)
def _bit1(): return debris_model(1)
def _bit2(): return debris_model(2)


SCENES = ('title_wreck', 'title_rim', 'title_bit_0', 'title_bit_1', 'title_bit_2', 'title_diver', 'title_logo', 'ground')


# ---------------------------------------------------------------- the name

LW, LH = 362, 104                               # pixels; one unit of this model is one pixel
_FINE = 3                                       # points of the outline to a pixel
TEAR = ((42, 52), (31, 36), (24, 25), (25, 20), (12, 12), (14, 6), (0, -4), (-3, -14), (-2, -20), (-15, -28), (-13, -35), (-25, -52))      # from its middle: x, up


def _far_from(a):
    """Signed distance to the edge of a mask, in pixels: negative inside. Exact up to 14 px."""
    n = 14 * _FINE
    def d(on):
        big = 1e6
        row = np.where(on, 0, big).astype(F)
        for k in range(1, n):
            for sh in (k, -k):
                m = np.zeros_like(on); m[:, max(sh, 0):on.shape[1] + min(sh, 0)] = on[:, max(-sh, 0):on.shape[1] - max(sh, 0)]
                row = np.where(m, np.minimum(row, k * k), row)
        out = row.copy()
        for k in range(1, n):
            out[k:] = np.minimum(out[k:], row[:-k] + k * k); out[:-k] = np.minimum(out[:-k], row[k:] + k * k)
        return np.sqrt(np.minimum(out, n * n))
    return ((d(a) - .5 * a.astype(F)) - (d(~a) - .5)).astype(F) / _FINE


@functools.lru_cache(None)
def _word():
    """The outlines of both halves of DERELICT, torn between L and I; where the tear is; where rivets go."""
    from PIL import Image, ImageDraw, ImageFont
    path = os.path.join(os.environ.get('FONTS', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'third_party', 'fonts')), 'Anton-Regular.ttf')
    tall, wide = 70, 1.20               # wider than the font
    size = 60
    while -ImageFont.truetype(path, size).getbbox('E', anchor='ls')[1] < tall * _FINE * 1.0: size += 1
    font = ImageFont.truetype(path, size)
    adv = [font.getlength(c) * wide for c in 'DERELICT']; gap = (328 * _FINE - sum(adv)) / 7
    W, H = LW * _FINE, LH * _FINE
    im = Image.new('L', (W, H)); x = (W - 328 * _FINE) / 2; at = []
    for c, w in zip('DERELICT', adv):
        g = Image.new('L', (int(w / wide) + 20, H)); ImageDraw.Draw(g).text((10, (H + tall * _FINE) / 2), c, font=font, fill=255, anchor='ls')
        g = g.resize((int(g.width * wide), H), Image.LANCZOS); im.paste(255, (int(x - 10 * wide), 0), g); at.append((x, w)); x += w + gap
    word = np.asarray(im) > 127
    mid = (at[4][0] + at[4][1] * .74 + at[5][0] + at[5][1] * .5) / 2 / _FINE - LW / 2
    y, xx = np.mgrid[0:H, 0:W]; up = LH / 2 - (y + .5) / _FINE; X = (xx + .5) / _FINE - LW / 2
    px_, pz = np.array(TEAR, float).T
    line = mid + np.interp(-up, -pz, px_)
    f0 = _far_from(word)
    rivets = []
    for x0, w in at:                            # near the upper left and lower left corner of each letter, in the middle of the stroke
        for z in (26, -26):
            r = int((LH / 2 - z) * _FINE); c = range(int(x0), int(x0 + w * .5))
            best = min(c, key=lambda q: f0[r, q])
            if f0[r, best] < -4: rivets.append(((best + .5) / _FINE - LW / 2, z))
    return _far_from(word & (X < line - 1.6)), _far_from(word & (X > line + 1.6)), mid, rivets


def _torn(p, slack):                            # how near a point is to the tear, across it
    px_, pz = np.array(TEAR, float).T
    return np.abs(p[:, 0] - _word()[2] - np.interp(-p[:, 2], -pz, px_)) < slack


def logo_model():
    """DERELICT, cut out of hull plate, hanging in the light of the same cold star."""
    m = Model(); left, right, mid, rivets = _word()
    m.push(rx(-50)); m.push(rx(7) @ rz(-5))
    m.lamp_at = lambda p, R=m.R, t=m.t: R @ np.array(p, F) + t
    rng = np.random.default_rng(3)
    for side, f in enumerate((left, right)):
        if side: m.push(ry(1.1), (2.0, 1.5, -2.0), (mid, 0, 0))
        m.die((0, 0, 0), f, 1 / _FINE, 6.0, 1.7, 't_hull', g='s%d' % side)
        for x, z in rivets:
            if (x > mid) == bool(side) and abs(x - mid) > 14: m.ell((x, -6.0, z), (1.7, 1.1, 1.7), 't_hull')
        for _ in range(5):                      # dents
            x = rng.uniform(-160, mid - 16) if not side else rng.uniform(mid + 16, 160)
            m.ell((x, -11.2, rng.uniform(-30, 30)), (rng.uniform(5, 9), 6.0, rng.uniform(4, 8)), 't_hull', g='s%d' % side, op='cut')
        if side: m.pop()
    m.paint(lambda p: (p[:, 1] > -5.0) & _torn(p, 5.5), 't_in')             # the torn faces take the light from inside
    def worn(p):
        x, z = p[:, 0], p[:, 2]
        a = noise(np.stack([x / 26 + z / 8, z / 1.1 - x / 7, x * 0], -1), 7); b = noise(np.stack([x / 1.2 + z / 9, z / 22 - x / 30, x * 0], -1), 9); c = noise(np.stack([x / 14, z / 14, x * 0], -1), 5)
        return np.clip(1.02 + z / 130, .72, 1.3) * (.94 + .12 * c) * np.where(a > .74, 1.35, 1) * np.where(b > .79, .8, 1)
    m.shade(worn)
    m.pop(); m.pop()
    return m


STAR = dict(key=cam(-.58, .62, .52), fill=cam(-.4, .4, .8), back=cam(-.6, .8, -.2), amb=.03, fw=.20, kw=.90, rw=.45)
SHADOW = (253, 254, 255)                        # alpha 1..3 in the picture, these indexes when packed


def logo(pool):
    _word()                                     # once, before the workers copy it
    im = scene(logo_model, pool, LW, LH, 4, zoom=1 / K, near=90, far=110, lamps=((_word()[2] + 2, 6, -4, 22, 1.8, ('t_in',)),), **STAR)
    on = (im[:, :, 3] == 255).astype(F)
    s = np.zeros_like(on); s[6:, 4:] = on[:-6, :-4]
    for _ in range(10): s[1:-1, 1:-1] = (s[1:-1, 1:-1] * 2 + s[:-2, 1:-1] + s[2:, 1:-1] + s[1:-1, :-2] + s[1:-1, 2:]) / 6
    s = np.maximum(s, 0)
    y, x = np.mgrid[0:LH, 0:LW]; dith = np.array([[0, 2], [3, 1]])[y & 1, x & 1] / 4 - .375
    step = np.clip(np.round(s * 3.4 + dith * .9), 0, 3).astype(np.uint8)
    im[on == 0] = 0
    im[:, :, 3] = np.where(on > 0, 255, step)
    return im


# ---------------------------------------------------------------- the metal of the menus

mat('u_steel', ramp(12, '020506', '060d0f', '0a1518', '0f1e22', '162a2f', '22393f', '3a565c'), 1.0, 0)


def ground():
    """410 x 502 of dark brushed steel with a thin frame that follows the glass, cut corners, rivets and register marks."""
    W, H = 410, 502
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    v = .36 + .05 * (noise(np.stack([x / 150, y / 2.0, x * 0], -1), 31) - .5) + .10 * (noise(np.stack([x / 60, y / 50, x * 0], -1), 32) - .5)
    r = np.hypot((x - 205) / 205, (y - 251) / 251)
    v *= 1.12 - .62 * np.clip(r - .35, 0, 1) ** 1.3
    line = np.zeros((H, W), np.float32)
    def d_round(inset, rad):                    # distance to a rounded box
        qx, qy = np.abs(x - 204.5) - (205 - inset - rad), np.abs(y - 250.5) - (251 - inset - rad)
        return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - rad
    d = d_round(5, 108)
    v = np.where(d > 0, .06, v); v = np.where((d <= 0) & (d > -1.4), .74, v); v = np.where((d <= -1.4) & (d > -3), .14, v)
    v = np.where((d <= -6) & (d > -7), .52, v); v = np.where((d <= -7) & (d > -8), .20, v)
    for a, b in ((8, 251), (401, 251), (205, 9), (205, 492)):       # register marks on the frame
        m_ = (np.abs(x - a) < 3.2) & (np.abs(y - b) < 3.2); v = np.where(m_, .12, v); v = np.where((np.abs(x - a) < 1.6) & (np.abs(y - b) < 1.6), .85, v)
    for t in (45, 135, 225, 315):               # rivets where the corners turn
        a, b = 204.5 + math.copysign(88, cos(math.radians(t))) + 91 * cos(math.radians(t)), 250.5 + math.copysign(134, sin(math.radians(t))) + 91 * sin(math.radians(t))
        q = np.hypot(x - a, y - b); v = np.where(q < 3.4, .14, v); v = np.where(q < 2.6, .66 - .16 * (x - a + y - b) / 2.6, v)
    cols = MAT['u_steel'][0]
    bay = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], np.float32)[(y.astype(int) & 3), (x.astype(int) & 3)] / 16 - .5
    im = np.zeros((H, W, 4), np.uint8); im[..., 3] = 255
    im[..., :3] = np.array(cols)[np.clip(v * len(cols) + bay * .55, 0, len(cols) - 1).astype(int)]
    return im
