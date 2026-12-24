#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""What the browser page puts round the game, in the game's own steel and light: sdl/web/frame.png, pad.png and key*.png.

frame.png is made at the size of the picture, one pixel to one: B pixels of steel round 410 x 502. The page uses it as a
border-image with slice B round the whole window; the plates between the corners repeat there.   web3d.py [frame|pad|key ...]"""
import functools, math, os, sys
os.environ.setdefault('OPENBLAS_NUM_THREADS', '1')
import numpy as np
from multiprocessing import Pool
from PIL import Image
import render3d
from render3d import Model, mat, ramp, rx, ry, rz, K, F, MAT
from models3d import noise
import scenes3d
from scenes3d import scene, cam

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, H, B = 410, 502, 28                          # the picture, and the frame round it
KEY = 48                                        # one key of the direction pad
KNOB = 72
sin, cos, pi = math.sin, math.cos, math.pi
LIGHT = dict(key=cam(-.60, .66, .46), fill=cam(-.3, .4, .8), back=cam(-.5, .8, -.2), amb=.05, fw=.22, kw=.85, rw=.30, zoom=1 / K, near=200, far=200)

mat('w_steel', ramp(9, '030506', '0a1013', '141c20', '202b30', '304046', '4c6066', '7c9094'), .80, .10)
mat('w_dark',  ramp(4, '010202', '05080a', '0b1114', '141d21'), .7, 0)
mat('w_worn',  ramp(4, '2a3538', '48585c', '6c7c7e'), .95, .1)
mat('w_mark',  ramp(4, '39474b', '6f8287', 'a9b8b8'), 1.1, .2)
mat('w_blue',  ramp(6, '0a1a36', '16407e', '2260b8', '4688dc', '9cc8ff'), .92, .3)
mat('w_red',   ramp(6, '330c0a', '74201a', 'a83529', 'd2604e', 'ffb0a0'), .92, .3)


def bolt(m, x, z, r=2.6, y=-7.0):
    m.cyl((x, y, z), r, 1.3, 'w_steel', .8, rx(90)); m.cyl((x, y - 1.2, z), r * .45, .4, 'w_dark', .1, rx(90))


def frame():
    """Four long plates over a base, bevelled towards the glass; bolts only where two plates meet."""
    m = Model(); m.push(rx(-50)); X, Z = W / 2 + B, H / 2 + B
    for s in (-1, 1):                           # the base, a dark seal, and the lip that holds the glass
        m.box((s * (W / 2 + B / 2), 6, 0), (B / 2, 6, Z), 'w_dark', .5); m.box((0, 6, s * (H / 2 + B / 2)), (X, 6, B / 2), 'w_dark', .5)
        m.box((s * (W / 2 + 2.6), -1, 0), (2.4, 3, H / 2 + 5), 'w_steel', 1.6); m.box((0, -1, s * (H / 2 + 2.6)), (W / 2 + 5, 3, 2.4), 'w_steel', 1.6)
    c, w = W / 2 + 17.2, 10.2                   # where the plates lie, and half their width
    cz = H / 2 + 17.2
    def plate(x0, x1, z0, z1): m.box(((x0 + x1) / 2, -2, (z0 + z1) / 2), ((x1 - x0) / 2 - .6, 5, (z1 - z0) / 2 - .6), 'w_steel', 3.4)
    for s in (-1, 1):
        cuts = (-c - w, -92 if s > 0 else 34, c + w) if s > 0 else (-c - w, 34, c + w)
        for a, b in zip(cuts, cuts[1:]): plate(a, b, s * cz - w, s * cz + w)
        for q in cuts[1:-1]:
            for d in (-7, 7): bolt(m, q + d, s * cz)
        cuts = (-cz + w, 70 * s, cz - w)
        for a, b in zip(cuts, cuts[1:]): plate(s * c - w, s * c + w, a, b)
        for d in (-7, 7): bolt(m, s * c, cuts[1] + d)
        for t in (-1, 1): bolt(m, s * c, t * cz, 3.2); 
    # where gloves have pulled themselves past it for years: the paint is gone on one corner, down to bright metal
    def rubbed(p):
        d = np.hypot((p[:, 0] - c + 5) / 9, (p[:, 2] + 92) / 46)
        n = noise(np.stack([p[:, 0] / 3.0, p[:, 2] / 11, p[:, 0] * 0], -1), 31); f = noise(np.stack([p[:, 0] / 1.1, p[:, 2] / 4, p[:, 0] * 0], -1), 32)
        return (p[:, 1] < -4) & (d + 1.5 * (n - .5) + .9 * (f - .5) < .50)
    m.paint(rubbed, 'w_worn')
    m.shade(lambda p: .90 + .20 * noise(np.stack([p[:, 0] / 46, p[:, 2] / 46, p[:, 0] * 0], -1), 5) - .10 * (noise(np.stack([p[:, 0] / 5, p[:, 2] / 5, p[:, 0] * 0], -1), 6) > .74))
    m.pop(); return m


def cross(down):
    """The four keys and the cap between them. down: all four pressed; the page shows only the one that is."""
    m = Model(); m.push(rx(-50)); k = KEY; y = 6.5 if down else 0; h = k / 2 - 1.2
    m.box((0, 13, 0), (k * 1.5, 5, k / 2), 'w_dark', 4); m.box((0, 13, 0), (k / 2, 5, k * 1.5), 'w_dark', 4)
    m.box((0, 4, 0), (h, 8, h), 'w_steel', 3); m.cyl((0, -4.2, 0), 9, 1.2, 'w_dark', .8, rx(90))
    for i, (x, z) in enumerate(((0, 1), (1, 0), (0, -1), (-1, 0))):
        m.box((x * k, 2 + y, z * k), (h, 8, h), 'w_steel', 3.4)
        for q in range(6):                      # an arrow raised on the key
            half = 10.5 - q * 1.9; u = q * 2.0 - 5
            m.box((x * k + x * u, -6.4 + y, z * k + z * u), (abs(z) * half + abs(x) * 1.15, 1.4, abs(x) * half + abs(z) * 1.15), 'w_mark', .3, g='a%d' % i)
    if down: m.shade(lambda p: np.where((p[:, 1] < 12) & (np.maximum(np.abs(p[:, 0]), np.abs(p[:, 2])) > k / 2), 1.5, 1.0))
    m.pop(); return m


def knob(colour, down):
    m = Model(); m.push(rx(-50)); y = 7 if down else 0
    m.cyl((0, 10, 0), 35, 5, 'w_dark', 2, rx(90)); m.tor((0, 4, 0), 32.4, 2.6, 'w_steel', rx(90))
    m.cyl((0, 2 + y, 0), 28.5, 8, colour, 3.6, rx(90))
    if down: m.shade(lambda p: np.where(np.hypot(p[:, 0], p[:, 2]) < 29, 1.35, 1.0))
    m.pop(); return m


def cap(colour):
    m = Model(); m.push(rx(-50)); m.box((0, 4, -1), (12, 5, 12), 'w_dark', 2); m.box((0, -1, 1), (11, 5, 10.6), colour, 2.4)
    m.pop(); return m


# ---------------------------------------------------------------- the airlock bay behind the window

BW, BH = 1320, 620                              # the wall; the picture hangs in its middle
STUFF = {                                       # colour in white light, shine, glows by itself
    'b_wall': ((84, 104, 110), .10, 0), 'b_plate': ((104, 124, 130), .16, 0), 'b_rib': ((74, 92, 98), .12, 0), 'b_deep': ((34, 44, 50), 0, 0), 'b_dark': ((30, 34, 38), .10, 0),
    'b_steel': ((150, 168, 174), .35, 0), 'b_pipe': ((112, 122, 118), .30, 0), 'b_rust': ((140, 88, 58), .10, 0), 'b_cable': ((44, 46, 50), .25, 0), 'b_red': ((150, 52, 40), .2, 0),
    'b_suit': ((226, 112, 38), .12, 0), 'b_glass': ((26, 52, 60), .9, 0), 'b_lamp': ((255, 214, 138), 0, 1), 'b_hull': ((120, 142, 164), .1, 0), 'b_space': ((5, 8, 16), 0, 1), 'b_far': ((150, 176, 206), 0, 2), 'b_sign': ((27, 34, 38), .05, 0),
}
for n_ in STUFF: mat(n_, [STUFF[n_][0]])
LAMPS = ((-282, 92, -186), (300, 92, -186))   # x, towards us, height


def bay():
    m = Model(); m.push(rx(-50)); rng = np.random.default_rng(11)
    B_, P, C = m.box, m.cap, m.cyl
    B_((0, 60, 0), (700, 10, 330), 'b_deep', .5)
    # hull plates, each a little different, set back between the ribs. On the right two of them are torn away
    for col, (x0, x1) in enumerate(((-660, -490), (-478, -346), (-334, -206), (206, 334), (346, 478), (490, 660), (-206, 206))):
        z = -310
        for h in ((128, 176, 150, 166), (170, 140, 190, 120), (150, 150, 180, 140), (190, 130, 160, 140), (142, 0, 0, 96), (150, 186, 134, 150), (62, 496, 62))[col]:
            if h == 0: z += 191; continue
            if not (col == 6 and h > 400): B_(((x0 + x1) / 2, 34 + rng.uniform(-2, 2), z + h / 2), ((x1 - x0) / 2 - 1.5, 8, h / 2 - 1.5), 'b_wall', 3)
            for a in (-1, 1):
                for b in (-1, 1):
                    if col < 6: C(((x0 + x1) / 2 + a * ((x1 - x0) / 2 - 9), 25, z + h / 2 + b * (h / 2 - 9)), 2.6, 1.6, 'b_plate', .8, rx(90))
            z += h
    # ribs from floor to ceiling, with lightening holes, and stringers across
    for x in (-484, -340, 340, 484, -650, 650):
        B_((x, 6, 0), (8, 30, 330), 'b_rib', 2.5); B_((x, -22, 0), (13, 4, 330), 'b_plate', 2)
        for z in range(-270, 300, 90): C((x, -27, z), 3.2, 1.6, 'b_steel', .8, rx(90))
    for z in (262, -262): B_((0, 10, z), (700, 16, 9), 'b_rib', 2.5)
    # thick pipes, running on behind the picture
    for z, r, y, k in ((214, 15, -2, 'b_pipe'), (184, 7, 2, 'b_rust'), (-232, 11, 0, 'b_pipe')):
        C((0, y, z), r, 700, k, .5, ry(90))
        for x in (-590, -418, -270, 262, 410, 560): C((x, y, z), r + 3.4, 5, 'b_steel', 1.2, ry(90))
    for x, r, k in ((-216, 9, 'b_pipe'), (-456, 8, 'b_rust'), (464, 10, 'b_pipe'), (-560, 13, 'b_pipe'), (590, 12, 'b_rust')):
        C((x, 12, 0), r, 330, k, .5)
        for z in (-140, 40, 150): C((x, 12, z), r + 3, 5, 'b_steel', 1.2)
    C((-456, -8, 96), 17, 2.4, 'b_red', 1.4, rx(90)); C((-456, -4, 96), 4, 8, 'b_steel', 1, rx(90))      # a valve on it
    for a in range(5): t = a * 2 * pi / 5; P((-456, -8, 96), (-456 + 16 * cos(t), -8, 96 + 16 * sin(t)), 1.6, 1.6, 'b_red')
    # cables that hang from pipe to pipe and go in behind the picture
    def cable(a, b, sag, r, k, y=-14):
        q = [(a[0] + (b[0] - a[0]) * t, y - 6 * sin(t * pi), a[1] + (b[1] - a[1]) * t - sag * 4 * t * (1 - t)) for t in np.linspace(0, 1, 13)]
        m.limb(q, [r] * 13, k, .4, 'c%d' % len(m.p))
    cable((-190, 232), (-342, 226), 46, 3.4, 'b_cable'); cable((-190, 206), (-342, 246), 66, 2.4, 'b_red'); cable((-338, 240), (-486, 232), 34, 3.4, 'b_cable'); cable((-486, 236), (-655, 226), 52, 3.0, 'b_cable')
    cable((190, 226), (342, 240), 58, 3.4, 'b_cable'); cable((342, 238), (484, 214), 40, 2.6, 'b_cable'); cable((484, 236), (655, 240), 60, 3.4, 'b_red'); cable((190, 240), (342, 228), 34, 2.2, 'b_cable')
    # the mount round the picture: it sits in the wall, clamped
    for s in (-1, 1):
        B_((s * (W / 2 + 6), -6, 0), (6, 30, H / 2 + 12), 'b_plate', 3); B_((0, -6, s * (H / 2 + 6)), (W / 2 + 12, 30, 6), 'b_plate', 3)
        for z in (-190, -118, 118, 190): B_((s * (W / 2 + 13), -16, z), (7, 14, 11), 'b_steel', 2.5); C((s * (W / 2 + 14), -31, z), 3.4, 2, 'b_dark', .8, rx(90))
    # a plate for the instructions on each side, bolted on stand-offs
    for x0, x1, h in ((-326, -227, 98), (227, 367, 98)):
        B_(((x0 + x1) / 2, -30, 0), ((x1 - x0) / 2, 4, h), 'b_sign', 3)
        for a in (x0 + 7, x1 - 7):
            for z in (-h + 7, h - 7): C((a, -35, z), 3.2, 1.8, 'b_steel', .8, rx(90))
    # the lamps: low, in a cage
    for x, _, z in LAMPS:                       # each on an arm, so that it reaches past the ribs
        B_((x, 6, z - 24), (16, 22, 7), 'b_dark', 3); P((x, -8, z - 24), (x, -52, z - 14), 4, 4, 'b_steel'); C((x, -54, z - 11), 11, 4, 'b_dark', 1.4)
        m.ell((x, -54, z + 3), (9.5, 9.5, 11), 'b_lamp')
        for a in range(3): t = a * pi / 3; m.tor((x, -54, z + 3), 14, 1.2, 'b_steel', rz(math.degrees(t)) @ rx(90))
        C((x, -54, z + 18), 8, 2, 'b_dark', 1)
    # left: a suit on its hook. Nobody is in it
    sx, y = -410, -22
    B_((sx, 10, 176), (12, 20, 5), 'b_steel', 2); P((sx, -14, 176), (sx, -20, 160), 2.6, 2.6, 'b_steel'); P((sx - 30, y, 138), (sx, y, 156), 3, 3, 'b_steel'); P((sx + 30, y, 138), (sx, y, 156), 3, 3, 'b_steel')
    m.ell((sx, y, 92), (31, 17, 46), 'b_suit', k=10, g='suit'); m.ell((sx, y + 2, 34), (28, 16, 26), 'b_suit', k=10, g='suit'); m.ell((sx, y, 128), (30, 15, 14), 'b_suit', k=8, g='suit')
    for s, lean in ((-1, -5), (1, 7)):
        m.limb([(sx + s * 29, y, 124), (sx + s * 38, y - 2, 82), (sx + s * 40 + lean * .3, y - 4, 38)], [12, 10.5, 9], 'b_suit', 6, 'suit'); C((sx + s * 40 + lean * .3, y - 4, 29), 9.6, 3, 'b_steel', 1); m.ell((sx + s * 40.5, y - 5, 15), (7.5, 7, 13), 'b_dark')
        m.limb([(sx + s * 14, y, 20), (sx + s * 15 + lean * .4, y - 3, -34), (sx + s * 16 + lean, y, -84)], [15, 12.5, 11], 'b_suit', 6, 'suit'); C((sx + s * 16 + lean, y, -92), 12, 3.4, 'b_steel', 1); m.ell((sx + s * 17 + lean, y - 7, -104), (11.5, 17, 9), 'b_dark')
    B_((sx, y - 17, 84), (15, 5, 13), 'b_steel', 3); B_((sx - 5, y - 23, 88), (4, 2, 4), 'b_red', 1); C((sx, y, 40), 29, 4, 'b_dark', 1.6)
    m.tor((sx, y - 2, 142), 17, 4.4, 'b_steel', rx(12))
    # its helmet on a peg beside the lamp
    m.ell((-392, -30, -196), (31, 28, 30), 'b_suit', g='hel'); m.ell((-392, -44, -196), (26, 21, 20), 'b_steel'); m.ell((-392, -48, -196), (22.5, 20, 17), 'b_glass'); m.tor((-392, -26, -226), 20, 4.6, 'b_steel')
    B_((-392, 4, -236), (46, 34, 4.5), 'b_plate', 1.5)
    # right: the wall is torn open, plates bent out, and beyond it lies the wreck
    ox, oz = 419, 74
    B_((ox, 58, oz), (72, 3, 106), 'b_space', .2)
    for i in range(46): m.ell((ox + rng.uniform(-64, 64), 54, oz + rng.uniform(-96, 96)), (1.0 if i % 4 else 1.7,) * 3, 'b_lamp' if i % 9 == 0 else 'b_far')
    with m.push(ry(-24), (0, 0, 0), (ox, 46, oz)):                      # a piece of its hull, far off: engines, tower, windows
        B_((ox - 2, 46, oz - 14), (66, 5, 19), 'b_far', 3); B_((ox + 14, 45, oz + 12), (17, 4, 10), 'b_far', 1.5); B_((ox + 17, 45, oz + 28), (10, 4, 7), 'b_far', 1); P((ox + 20, 45, oz + 32), (ox + 20, 45, oz + 56), 1.2, .7, 'b_far')
        for x in (-34, 6, 36): B_((ox + x, 40, oz - 14), (.8, 2, 19), 'b_space', .1)
        for i in range(10): B_((ox - 52 + i * 10.5, 40, oz - 8), (1.9, 1, 1.9), 'b_space' if i not in (2, 6, 7) else 'b_lamp', .1)
    for i in range(26):                         # shreds round the hole
        t = i * 2 * pi / 26 + rng.uniform(-.1, .1); ex, ez = 66 * np.clip(1.35 * cos(t), -1, 1), 97 * np.clip(1.35 * sin(t), -1, 1); d_ = rng.uniform(6, 22)
        P((ox + ex * 1.03, 30, oz + ez * 1.03), (ox + ex - d_ * cos(t), rng.uniform(-14, 34), oz + ez - d_ * sin(t)), rng.uniform(7, 12), 1.2, 'b_plate' if i % 3 else 'b_wall')
    for x, z, a in ((372, -14, 14), (452, -8, -20), (366, 150, -9)): B_((x, 2, z), (17, 2.4, 24), 'b_plate', 1.2, rz(a) @ rx(24) @ ry(a))
    cable((352, 168), (430, 20), 6, 2.0, 'b_red', 4); cable((470, 158), (398, 44), 10, 2.0, 'b_cable', 0)
    # what stands on the floor
    for x in (-618, -594): m.cap((x, -14, -300), (x, -14, -196), 11.5, 11.5, 'b_steel'); C((x, -14, -180), 4, 5, 'b_dark', 1)
    B_((420, -10, -196), (38, 24, 20), 'b_rust', 3); B_((420, -10, -174), (39, 25, 3), 'b_plate', 1.4); B_((420, -36, -190), (10, 2, 5), 'b_steel', 1); B_((420, 4, -222), (52, 34, 5), 'b_plate', 1.5)
    for x, r_, k in ((374, 4, 'b_pipe'), (386, 3, 'b_rust'), (398, 4.5, 'b_pipe'), (440, 5, 'b_cable'), (452, 3, 'b_red')): C((x, 40, -110), r_, 82, k, .4)      # what ran behind the lost plate
    for z in (-60, -120): B_((412, 46, z), (52, 5, 5), 'b_rib', 1)
    B_((428, 10, -112), (30, 3, 46), 'b_wall', 1.4, rz(-6) @ ry(13))                       # the plate, or half of it, leaning there
    B_((545, 2, 40), (26, 16, 44), 'b_plate', 3); B_((545, -15, 40), (21, 2, 39), 'b_wall', 1.5); B_((562, -19, 40), (2, 3, 9), 'b_steel', .8); P((545, 8, 84), (545, 8, 184), 3.4, 3.4, 'b_cable')     # a switch box, shut
    m.pop(); return m


def _wall_block(job):
    x0, y0, w, h, ss, scale = job
    m = bay(); names = list(MAT); cx, cz = (x0 + w / 2) / scale - BW / 2, BH / 2 - (y0 + h / 2) / scale; half = max(w, h) / 2 / scale
    pos = [(float(q.c[0]), float(q.c @ render3d.UP), float(q.c @ render3d.VIEW)) for q in m.p]
    def near(p, q):
        a, b = p[0] - cx, p[1] - cz
        if abs(a) < half + q.bound + 60 and abs(b) < half + q.bound + 60: return True
        for lx, _, lz in LAMPS:                 # whatever may stand between this block and a lamp
            dx, dz = lx - cx, lz - cz; n2 = dx * dx + dz * dz
            if n2 > 430 ** 2: continue
            t = min(1, max(0, (a * dx + b * dz) / max(n2, 1)))
            if math.hypot(a - t * dx, b - t * dz) < q.bound + half + 6: return True
        return False
    m.p = [q for p, q in zip(pos, m.p) if near(p, q)]
    j, i = np.divmod(np.arange(w * h * ss * ss), w * ss)
    X = (((i + .5) / ss + x0) / scale - BW / 2).astype(F); Z = (BH / 2 - ((j + .5) / ss + y0) / scale).astype(F)
    o = np.zeros((len(X), 3), F); o[:, 0] = X; o += Z[:, None] * render3d.UP
    t, hit = render3d.march(m, o, np.full(len(o), -90, F), 100, 90)
    rgb = np.zeros((len(o), 3), F); p = (o + t[:, None] * render3d.VIEW)[hit]
    if len(p):
        _, who = render3d.dist(m, p, True); n = np.zeros_like(p)
        for a, b, c in ((1, -1, -1), (-1, -1, 1), (-1, 1, -1), (1, 1, 1)):
            v = np.array([a, b, c], F); n += v * render3d.dist(m, p + v * .25)[:, None]
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-6)
        ao = np.ones(len(p), F)
        for step, k in ((3, .22), (8, .22), (20, .20)): ao -= k * np.clip((step - render3d.dist(m, p + n * step)) / step, 0, 1)
        stuff = [STUFF[q.mat] for q in m.p]; alb = np.array([q[0] for q in stuff], F)[who]; shine = np.array([q[1] for q in stuff], F)[who]; glow = np.array([q[2] for q in stuff], F)[who]
        grain = 1 + .16 * (noise(np.stack([X[hit] / 60, Z[hit] / 34, X[hit] * 0], -1), 3) - .5) - .22 * np.clip(noise(np.stack([X[hit] / 9, Z[hit] / 44, X[hit] * 0], -1), 4) - .60, 0, 1) * 4      # worn, and streaked by water
        key = cam(-.56, .62, .55); sh = render3d.soft(m, p + n * .8, key, 22, 5.0, 1.5)
        spec = np.clip(n @ render3d.unit(*(key - render3d.VIEW)), 0, 1) ** 22
        cold = ao * (.27 + .16 * np.clip(n @ cam(.2, .5, .8), 0, 1)) + .66 * np.clip(n @ key, 0, 1) * sh * (.45 + .55 * ao)
        c = alb * grain[:, None] * cold[:, None] * np.array([.74, .94, 1.08], F) + (shine * spec * sh * 90)[:, None] * np.array([.8, .95, 1.05], F)
        for lx, ly, lz in LAMPS:
            q = lx * scenes3d.RIGHT + lz * render3d.UP - ly * render3d.VIEW - p; d = np.linalg.norm(q, axis=1); u = q / np.maximum(d, 1)[:, None]
            on = (d < 430) & (d > 14); f = np.zeros(len(p), F)
            if on.any():
                s = np.ones(on.sum(), F); tt = np.full(on.sum(), 3.0, F); pp = p[on] + n[on] * 1.0; uu = u[on]; dd = d[on]
                for _ in range(26):
                    g = render3d.dist(m, pp + tt[:, None] * uu); live = tt < dd - 30; s = np.where(live, np.minimum(s, np.clip(.5 + 7 * g / tt, 0, 1)), s); tt = tt + np.clip(g, 1.5, 26)
                f[on] = s * s * (3 - 2 * s)
            fall = 2.5 / (1 + (d / 120) ** 2) * np.clip(1 - d / 430, 0, 1)
            half_ = u - render3d.VIEW; half_ /= np.maximum(np.linalg.norm(half_, axis=1, keepdims=True), 1e-6)
            c = c + alb * (fall * f * np.clip(np.einsum('ij,ij->i', n, u) * .85 + .15, 0, 1))[:, None] * np.array([1.80, .88, .30], F) + (shine * 130 * fall * f * np.clip(np.einsum('ij,ij->i', n, half_), 0, 1) ** 20)[:, None] * np.array([1.0, .72, .38], F)
        far = alb * (.16 + .95 * np.clip(n @ cam(-.5, .75, .42), 0, 1))[:, None]          # out there only the star shines
        rgb[hit] = np.where(glow[:, None] == 1, alb, np.where(glow[:, None] == 2, far, c / (1 + c / 460)))
    return x0, y0, rgb.reshape(h, ss, w, ss, 3).mean((1, 3))


def wall(pool, scale=1.0, ss=2):
    """The bay as an opaque picture; the part the game covers stays flat."""
    w, h, n = int(BW * scale), int(BH * scale), 40; im = np.zeros((h, w, 3), F)
    ix0, ix1, iy0, iy1 = [int(v * scale) for v in (BW / 2 - W / 2 + 2, BW / 2 + W / 2 - 2, BH / 2 - H / 2 + 2, BH / 2 + H / 2 - 2)]
    jobs = [(x, y, min(n, w - x), min(n, h - y), ss, scale) for y in range(0, h, n) for x in range(0, w, n) if not (x >= ix0 and x + n <= ix1 and y >= iy0 and y + n <= iy1)]
    for x, y, a in pool.imap_unordered(_wall_block, jobs): im[y:y + a.shape[0], x:x + a.shape[1]] = a
    im[iy0:iy1, ix0:ix1] = (10, 14, 17)
    bay4 = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16 - .47
    yy, xx = np.mgrid[0:h, 0:w]; im = np.clip(im + bay4[yy & 3, xx & 3][..., None] * 10, 0, 255).astype(np.uint8)
    q = Image.fromarray(im).quantize(COLOURS, method=Image.Quantize.MEDIANCUT, dither=0)
    return Image.fromarray(im).quantize(COLOURS, kmeans=3, dither=0) if q else q


COLOURS = 112


def save(name, im):
    im = im.copy(); im[im[:, :, 3] == 0] = 0
    colours, at = np.unique(im.reshape(-1, 4), axis=0, return_inverse=True); assert len(colours) <= 256 and (colours[0] == 0).all(), name       # 0 is the hole
    q = Image.fromarray(at.reshape(im.shape[:2]).astype(np.uint8), 'P'); q.putpalette(colours[:, :3].tobytes())
    path = os.path.join(ROOT, 'sdl', 'web', name + '.png'); q.save(path, optimize=True, transparency=0); print(name, im.shape[1], 'x', im.shape[0], os.path.getsize(path), 'bytes')


def main():
    os.nice(15); want = sys.argv[1:] or ('frame', 'pad', 'key', 'back')
    with Pool(int(os.environ.get('JOBS', 3))) as pool:
        if 'frame' in want:
            im = scene(frame, pool, W + 2 * B, H + 2 * B, 3, **LIGHT); im[B:-B, B:-B] = 0; save('frame', im)
        if 'pad' in want:
            k = 3 * KEY; sheet = np.zeros((k + KNOB, 2 * k, 4), np.uint8)
            for i in range(2): sheet[:k, i * k:i * k + k] = scene(functools.partial(cross, i), pool, k, k, 4, **{**LIGHT, 'dither': False})
            for i, (c, d) in enumerate((('w_red', 0), ('w_red', 1), ('w_blue', 0), ('w_blue', 1))): sheet[k:, i * KNOB:i * KNOB + KNOB] = scene(functools.partial(knob, c, d), pool, KNOB, KNOB, 4, **{**LIGHT, 'dither': False})
            save('pad', sheet)
        if 'draft' in want: wall(pool, .5, 1).convert('RGB').save(os.path.join(ROOT, 'build-look', 'back.png'))
        if 'back' in want:
            path = os.path.join(ROOT, 'sdl', 'web', 'back.png'); wall(pool).save(path, optimize=True); print('back', os.path.getsize(path), 'bytes')
        if 'key' in want:
            for n, c in (('key', 'w_steel'), ('key_blue', 'w_blue'), ('key_red', 'w_red')): save(n, scene(functools.partial(cap, c), pool, 26, 26, 4, **{**LIGHT, 'dither': False}))


if __name__ == '__main__': main()
