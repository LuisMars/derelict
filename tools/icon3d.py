#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The app's icon, three ways, from the game's own models: 128 x 128 pixels, opaque, and enlarged 8 times for the store.
Nothing that matters lies outside the circle the launcher cuts.  icon3d.py [a|b|c ...]  writes art/icon/"""
import math, os, sys
os.environ.setdefault('OPENBLAS_NUM_THREADS', '1')
import numpy as np
from multiprocessing import Pool
from PIL import Image
import render3d
from render3d import Model, mat, ramp, rx, ry, rz, K, F, MAT
import models3d, scenes3d
from scenes3d import scene, cam

N = 128
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sin, cos, pi = math.sin, math.cos, math.pi
Y, X = np.mgrid[0:N, 0:N].astype(float) + .5
LIGHT = dict(key=cam(-.55, .62, .56), fill=cam(-.3, .3, .9), back=cam(.8, .5, -.3), amb=.05, fw=.24, kw=.86, rw=.55, dither=False)

mat('i_suit',  ramp(8, '2a0d10', '74260f', 'c4500f', 'ee741c', 'ffa53c', 'ffd890'), .84, .25)
mat('i_steel', ramp(7, '0a1018', '2c3a48', '6c8294', 'b8ccd8', 'f4fafc'), 1.0, .3)
mat('i_glass', ramp(6, '020407', '050a10', '0a151e', '12303a', '2a7c7c'), .62, .34)
mat('i_pale',  ramp(5, '3c3034', '9c8a84', 'e8dcc6', 'fffaec'), 1.5, 0)
mat('i_dim',   ramp(4, '14141a', '4a4042', '8c7c76'), 2.2, 0)
mat('i_slit',  ramp(3, 'c01418', 'ff3a28', 'ff8a60'), 1.0, 0, .55)
mat('i_lamp',  ramp(3, 'ffd070', 'fff6d8'), 1.0, 0, .9)
mat('i_black', ramp(6, '010204', '04070c', '0a1018', '16222f', '3a566c'), 1.0, .1)
mat('i_hand',  ramp(6, '05080e', '101a26', '26384a', '587890', 'b8d8ea'), 1.25, .15)


def ground(c): return np.ones((N, N, 3)) * c


def put(img, layer):
    on = layer[:, :, 3] == 255; img[on] = layer[on][:, :3]; return img


def glow(img, x, y, r, c, k, steps=5):          # light in a few clean rings
    q = np.clip(1 - np.hypot(X - x, Y - y) / r, 0, 1); q = np.ceil(q * steps) / steps
    return np.clip(img + np.array(c, float) * (q ** 1.6 * k)[..., None], 0, 255)


def shot(make, pool, **o): return scene(make, pool, N, N, 4, **{**LIGHT, 'zoom': 1 / K, 'near': 200, 'far': 200, **o})


# ---------------------------------------------------------------- a: the helmet, and what it sees

def _near(x, z, a, b):                          # how far from a line between two points
    dx, dz = b[0] - a[0], b[1] - a[1]; t = np.clip(((x - a[0]) * dx + (z - a[1]) * dz) / (dx * dx + dz * dz), 0, 1)
    return np.hypot(x - a[0] - t * dx, z - a[1] - t * dz)


def helmet():
    m = Model(); m.push(rx(-50))
    for s in (-1, 1): m.ell((s * 45, 14, -58), (34, 26, 26), 'i_suit', k=6, g='b')
    m.box((0, 12, -66), (46, 22, 22), 'i_suit', 12, k=6, g='b'); m.tor((0, 2, -44), 31, 6.5, 'i_steel'); m.tor((0, 2, -51), 33, 4.5, 'i_steel')
    m.ell((0, 4, 2), (47, 46, 47), 'i_suit', g='h')
    m.ell((0, -17, 0), (42, 33, 33), 'i_steel', g='r'); m.ell((0, -24, 0), (37.5, 30, 28.5), 'i_glass', g='g')
    m.box((0, 4, 48), (7, 24, 4), 'i_steel', 2.4)
    m.cyl((41, -14, 27), 10, 13, 'i_steel', 2, rx(90)); m.cyl((41, -27, 27), 7.4, 2, 'i_lamp', 1, rx(90))
    m.ell((-48, 0, 0), (5, 10, 12), 'i_steel')
    # the reflection: a split head on a thin neck, wide bony shoulders and two arms that hang too far down
    hx, hz = -1, 7
    glass = lambda p: (p[:, 1] < -28) & ((p[:, 0] / 37.5) ** 2 + (p[:, 2] / 28.5) ** 2 < .90)
    seg = lambda p, a, b, w: _near(p[:, 0] - hx, p[:, 2] - hz, a, b) < w
    for s in (-1, 1):
        m.paint(lambda p, s=s: glass(p) & (seg(p, (0, -17), (s * 15, -18), 3.2) | seg(p, (s * 15, -18), (s * 21, -28), 2.4) | seg(p, (s * 21, -28), (s * 18, -44), 2.0)), 'i_dim')
    m.paint(lambda p: glass(p) & (seg(p, (0, -8), (0, -40), 4.4)), 'i_dim')
    m.paint(lambda p: glass(p) & (((p[:, 0] - hx) / (10.2 + np.clip(p[:, 2] - hz, -16, 16) * .20)) ** 2 + ((p[:, 2] - hz) / 16) ** 2 < 1), 'i_pale')
    m.paint(lambda p: glass(p) & (np.abs(p[:, 0] - hx) < 1.4 + 1.8 * np.clip(1 - np.abs(p[:, 2] - hz + 3) / 12, 0, 1) + .8 * (np.sin(p[:, 2] * 1.9) > .2)) & (p[:, 2] < hz + 12) & (p[:, 2] > hz - 16), 'i_slit')
    m.pop(); return m


def icon_a(pool):
    im = ground((27, 56, 70)); im = put(im, shot(helmet, pool))
    # a cold glint along the upper left of the glass
    e = np.hypot((X - 64) / 37.5, (Y - 64) / 28.5); g = (e > .80) & (e < .90) & (X < 58) & (Y < 57) & (X - 64 + (Y - 64) * .2 < -9); im[g] = (120, 226, 214)
    return glow(im, 105, 37, 25, (255, 190, 90), .5, 4)


# ---------------------------------------------------------------- b: the hatch, the wreck, and you

def ring():
    m = Model(); m.push(rx(-50))
    m.box((0, 14, 0), (90, 6, 90), 'i_steel', 1, g='w'); m.cyl((0, 14, 0), 49, 30, 'i_steel', 1, rx(90), g='w', op='cut')
    m.tor((0, 2, 0), 54, 6.5, 'i_steel', rx(90)); m.tor((0, 4, 0), 47.6, 2.2, 'i_suit', rx(90))
    for i in range(8):
        t = i * pi / 4 + pi / 8; m.box((56 * cos(t), -4, 56 * sin(t)), (6, 6, 7), 'i_steel', 1.6, ry(-math.degrees(t)))
    m.shade(lambda p: np.where(np.hypot(p[:, 0], p[:, 2]) > 63, .16, .55))
    m.pop(); return m


def icon_b(pool):
    im = ground((3, 5, 10)); rng = np.random.default_rng(4)
    for _ in range(26): x, y = rng.integers(18, 110, 2); im[y, x] = (170, 190, 214) if rng.random() < .4 else (84, 98, 120)
    w = scene(scenes3d.wreck_model, pool, N, N, 4, **{**scenes3d.COLD, 'near': 230, 'far': 330, 'zoom': .56, 'dither': False, 'kw': 1.25, 'fw': .22, 'lamps': ((10, -9, 6, 13, 2.4, ('t_in',)), (10, -20, 6, 13, .7, ('t_hull',)))})
    put(im, np.roll(w, (-6, 3), (0, 1))); im = glow(im, 69, 53, 21, (255, 140, 40), .7, 4); im[51:56, 66:72] = (255, 240, 190)
    d = models3d.diver('n', tilt=-34, size=.98); d = d[0] if isinstance(d, tuple) else d; ys, xs = np.nonzero(d[:, :, 3] == 255)
    d = d[ys.min():ys.max() + 1, xs.min():xs.max() + 1]; h, v = d.shape[:2]; y0, x0 = 110 - h, 62 - v // 2
    on = d[:, :, 3] == 255; q = np.clip(d[:, :, :3].astype(float) * 1.35, 0, 255); im[y0:y0 + h, x0:x0 + v][on] = q[on]
    return put(im, shot(ring, pool))


# ---------------------------------------------------------------- c: at the edge of the light

def shade_():
    m = Model(); m.push(rx(-50))
    m.cap((20, 6, 34), (15, 2, 8), 17, 9, 'i_black', 8, 'h'); m.cap((22, 10, 2), (34, 20, -70), 7, 12, 'i_black', 6, 'h')
    m.limb([(60, 20, -34), (58, 0, -22), (39, -16, -30)], [7, 6, 6], 'i_black', 3, 'a')
    for i, (x, z, bx, bz) in enumerate(((-22, -6, 0, -2), (-33, -18, -6, -13), (-30, -33, -6, -26), (-14, -48, 4, -38))):       # fingers with a joint too many
        a = np.array([32 - i * .8, -18, -25 - i * 5.5]); b = np.array([bx + 8, -28, bz + 6]); c = np.array([(bx + x) / 2, -31, (bz + z) / 2 + 5]); e = np.array([x, -26, z - 2])
        m.limb([a, b, c, e], [4.6, 4.0, 3.4, 1.2], 'i_hand', 1.2, 'f%d' % i)
    m.pop(); return m


def icon_c(pool):
    im = ground((7, 11, 18))
    # the beam comes from the lower left: a cone in a few clean steps
    dx, dy = X - 34, 104 - Y; a = np.degrees(np.arctan2(dy, dx)); far = np.hypot(dx, dy)
    k = np.where(np.abs(a - 17) < 23, 1.0, np.where(np.abs(a - 17) < 28, .45, 0)) * np.ceil(np.clip(1.12 - far / 100, 0, 1) * 5) / 5
    im = np.clip(im + k[..., None] * np.array((206, 176, 112)), 0, 255)
    s = shot(shade_, pool, key=cam(-.75, -.25, .6), back=cam(.5, .8, -.2), kw=1.0, fw=.10); put(im, s)
    for x in (72, 86): im[34:40, x:x + 6] = (226, 230, 216); im[35:39, x + 1:x + 5] = (255, 255, 248)
    im = put(im, shot(shoulder, pool)); return glow(im, 35, 104, 14, (255, 214, 140), .6, 4)


def shoulder():                                 # you, from behind: the helmet with its lamp, and one shoulder
    m = Model(); m.push(rx(-50))
    m.push(None, (-7, 0, -13)); m.ell((-42, -20, -38), (25, 25, 24), 'i_suit', g='h'); m.box((-42, -22, -13.6), (4, 14, 2.6), 'i_steel', 1.6); m.tor((-42, -20, -60), 18, 4, 'i_steel')
    m.ell((-24, -18, -76), (26, 20, 15), 'i_suit', g='s'); m.cyl((-22, -26, -27), 6, 7, 'i_steel', 1.5, ry(80)); m.cyl((-15, -27, -25.8), 4.4, 1.6, 'i_lamp', .6, ry(80)); m.pop()
    m.pop(); return m


ICONS = {'a': icon_a, 'b': icon_b, 'c': icon_c}


def main():
    os.nice(15); out = os.path.join(ROOT, 'art', 'icon'); os.makedirs(out, exist_ok=True)
    with Pool(int(os.environ.get('JOBS', 3))) as pool:
        for n in sys.argv[1:] or 'abc':
            im = Image.fromarray(np.clip(ICONS[n](pool), 0, 255).astype(np.uint8), 'RGB')
            im.save(os.path.join(out, n + '_128.png')); im.resize((1024, 1024), 0).save(os.path.join(out, n + '.png'))
            print(n, len(im.getcolors(99999)), 'colours')


if __name__ == '__main__': main()
