# SPDX-License-Identifier: GPL-3.0-or-later
"""The rooms: bulkheads and deck of each RoomKind, as one model of 352 x 352 pixels. See render3d.py.

The deck is z = 0 and the wall behind it stands 34 high, so its face covers the lower 22 pixels of the top row.
The side walls lean out a little, or their inner face could not be seen from the south. The near wall is cut
at its top, so it hides nothing. Doors are separate tiles, laid over the wall."""
import math
import numpy as np
from render3d import Model, mat, ramp, rx, ry, rz, SP, CP, MAT
import models3d                                 # its materials: the wall's top is the doors' top

sin, cos, pi = math.sin, math.cos, math.pi
H = 34.0
YF = 144 / SP                                   # the face of the far wall
YN = (-144 - H * CP) / SP                       # the edge of the near wall
Y = lambda py: (176 - py) / SP                  # deck position of a picture row
mat('top', MAT['wall'][0][1:6], 1.0, 0.0)

#            wall, dark to light                         deck                                    accent                        pipes
STYLE = {
    'airlock':  (('0b0f16', '222c38', '45525e', '8795a0'), ('06080d', '181e27', '28313c', '465260'), ('3a2806', 'b8861c', 'e8c050'), ('14181f', '3a444e', '7a8890')),
    'corridor': (('0a0f18', '1d2a3a', '3a5068', '7f9cb4'), ('06090e', '161d28', '252f3d', '43505f'), ('3a1c06', 'b0601c', 'e89a48'), ('12161c', '3c4650', '7c8a92')),
    'medbay':   (('10181a', '34464a', '6d8486', 'b4c8c4'), ('080c0e', '1c2628', '2f3c3e', '52625f'), ('08302a', '2a8a74', '78d0b4'), ('141c1e', '46565a', '8fa0a0')),
    'quarters': (('140e10', '3a2a28', '6a4e42', 'a88a70'), ('0a0809', '221b1c', '342a2a', '55473f'), ('3c1e08', 'b87830', 'f0c078'), ('181214', '463a38', '867468')),
    'cargo':    (('0e100c', '2c3024', '505440', '8c8c6c'), ('080907', '1c1e18', '2d3027', '4c4e40'), ('3a2404', 'b07a14', 'e8b848'), ('14140f', '403e34', '80786a')),
    'engine':   (('120c0b', '32241f', '5a4238', '947264'), ('080607', '1c1615', '2e2422', '4e4039'), ('541404', 'd04c10', 'ff9a3c'), ('1a100c', '5a3a28', 'a07050')),
    'lab':      (('0c1220', '28364e', '54688a', 'a0b4cc'), ('070a11', '19212f', '2a3547', '4a5a70'), ('0a2c48', '2c80b8', '80d0f0'), ('121826', '3c4a62', '8496b0')),
    'bridge':   (('080a14', '181c30', '30385a', '6c78a0'), ('05060c', '11141f', '1e2333', '3a4258'), ('10205c', '3c64d8', '9cc0ff'), ('0e101c', '2c3248', '666e8c')),
    'galley':   (('0e1310', '2a362e', '506254', '92a48c'), ('070a08', '1a211c', '2b352d', '4b584a'), ('1c340c', '6a9430', 'b4d070'), ('141814', '42504a', '84948a')),
    'cryo':     (('0c151b', '2c4654', '6c94a8', 'd0e8f0'), ('080c11', '1c2933', '32454f', '6a8894'), ('0a2c50', '3aa4e8', 'b8f0ff'), ('131c22', '486470', '9cc0cc')),
    'core':     (('0d0a12', '2a2333', '51445e', '8c7a98'), ('080609', '1a151f', '2b2432', '4c4254'), ('3c0626', 'c42470', 'ff7cb4'), ('150f16', '443848', '88748a')),
}
for k, (w, d, a, p) in STYLE.items():
    mat(k + '_w', ramp(8, *w), 1.45, .12)
    mat(k + '_d', ramp(8, *d), 1.0, .06)
    mat(k + '_a', ramp(3, *a), 1.1, .1)
    mat(k + '_g', [(r, g, min(255, b + 1)) for r, g, b in ramp(3, *a)], 1.0, 0, .5)     # the accent as a light
    mat(k + '_p', ramp(5, *p), 1.3, .3)
    mat(k + '_k', ramp(8, *d)[:2], .5, 0)       # the dark under the deck


class Room:
    def __init__(s, kind):
        s.k, s.m = kind, Model()
        s.rng = np.random.default_rng(sum(map(ord, kind)))
        s.w, s.d, s.a, s.g, s.p, s.dk = (kind + '_' + c for c in 'wdagpk')
        s.stains, s.tones = [], []

    # ------------------------------------------------ the deck
    def plate(s, x0, y0, x1, y1, bolts=True, mat_=None, r=1.2, drop=0.0):
        m, w, h = s.m, (x1 - x0) / 2, (y1 - y0) / 2
        cx, cy = (x0 + x1) / 2 - 176, (y0 + y1) / 2
        s.tones.append((x0 - 176, x1 - 176, Y(y1), Y(y0), s.rng.uniform(.88, 1.10)))
        m.box((cx, Y(cy), -6 - drop), (w - .5, (h - .5) / SP, 6), mat_ or s.d, r)
        if bolts and w > 9 and h > 9:
            for a in (-1, 1):
                for b in (-1, 1): m.ell((cx + a * (w - 4.5), Y(cy + b * (h - 4.5)), 0), (1.3, 1.5, .7), s.d)

    def grate(s, x0, y0, x1, y1, glow=False, step=5.0, along='x'):
        m, w, h = s.m, (x1 - x0) / 2, (y1 - y0) / 2
        cx, cy = (x0 + x1) / 2 - 176, (y0 + y1) / 2
        for a in (-1, 1):
            m.box((cx + a * (w - 1.7), Y(cy), -2), (1.4, h / SP - .5, 2), s.d, .5); m.box((cx, Y(cy + a * (h - 1.7)), -2), (w - .5, 1.6, 2), s.d, .5)
        n = int((2 * (h if along == 'x' else w) - 6) / step)
        for i in range(n):
            q = -(n - 1) / 2 * step + i * step
            if along == 'x': m.box((cx, Y(cy + q), -1.6), (w - 3, 1.35, 1.2), s.d, .5)
            else: m.box((cx + q, Y(cy), -1.6), (1.1, h / SP - 3, 1.2), s.d, .5)
        if glow: m.box((cx, Y(cy), -12), (w - 5, h / SP - 5, 1), s.g, .3)
        else: m.cap((cx - w + 4, Y(cy) - 3, -9), (cx + w - 4, Y(cy) + 2, -9), 2.2, 2.2, s.p)

    def drain(s, x, y, r=7):
        m = s.m; c = (x - 176, Y(y), 0)
        m.tor((c[0], c[1], -.2), r, 1.2, s.p); m.cyl((c[0], c[1], -.5), r - .6, .9, s.dk, .2)
        for q in (-1, 0, 1): m.box((c[0] + q * r * .55, c[1], .3), (.8, r * .8, .5), s.p, .2)

    def split(s, x0, y0, x1, y1, big, small, out):
        w, h = x1 - x0, y1 - y0
        if (w <= big and h <= big and (s.rng.random() < .55 or max(w, h) < 2 * small)) or max(w, h) < 2 * small:
            out.append((x0, y0, x1, y1)); return
        if w >= 2 * small and (h < 2 * small or w * s.rng.uniform(.75, 1.3) > h):
            c = x0 + round(s.rng.uniform(small, w - small) / 8) * 8
            s.split(x0, y0, c, y1, big, small, out); s.split(c, y0, x1, y1, big, small, out)
        else:
            c = y0 + round(s.rng.uniform(small, h - small) / 8) * 8
            s.split(x0, y0, x1, c, big, small, out); s.split(x0, c, x1, y1, big, small, out)

    def plates(s, big, small, grates=0, bolts=True, glow=False):
        out = []
        s.split(26, 28, 326, 324, big, small, out)
        inner = [r for r in out if r[0] > 40 and r[1] > 50 and r[2] < 312 and r[3] < 306 and r[2] - r[0] < 80 and r[3] - r[1] < 72]
        s.rng.shuffle(inner)
        special = set(tuple(int(v) for v in r) for r in inner[:grates])
        for r in out:
            if tuple(int(v) for v in r) in special: s.grate(*r, glow=glow, along='x' if r[2] - r[0] > r[3] - r[1] else 'y')
            else: s.plate(*r, bolts=bolts and s.rng.random() < .8)

    def cable(s, pts, r=1.5, mat_=None):
        q = [(x - 176, Y(y), r * .8) for x, y in curve(pts)]
        s.m.limb(q, [r] * len(q), mat_ or s.p, .4, 'c%d' % len(s.m.p))

    def channel(s, y0, x0=26, x1=326, n=2):     # a cable run let into the deck, left to right
        m = s.m
        for i in range(n): m.cap((x0 - 176, Y(y0 + i * 4 - n * 2 + 2), -.2), (x1 - 176, Y(y0 + i * 4 - n * 2 + 2), -.2), 1.5, 1.5, s.p)
        for x in range(x0 + 18, x1, 52): m.box((x - 176, Y(y0), .6), (3, (n * 2 + 3) / SP, 1.2), s.d, .6)

    def stain(s, x, y, a, b, k=.6): s.stains.append((x - 176, Y(y), a, b, k))

    def scatter(s, n=7):                        # what fell and nobody picked up
        for _ in range(n):
            x, y = s.rng.uniform(44, 308), s.rng.uniform(50, 300)
            t = s.rng.integers(3)
            if t == 0: s.m.cyl((x - 176, Y(y), .7), 1.7, .9, s.p, .2)
            elif t == 1: s.m.cap((x - 176, Y(y), .8), (x - 176 + s.rng.uniform(-6, 6), Y(y) + s.rng.uniform(-5, 5), .8), 1.0, .8, s.p)
            else: s.m.ell((x - 176, Y(y), .5), (1.6, 1.4, 1.1), s.d)

    # ------------------------------------------------ the walls
    def face(s, x, z, w, h, mat_, out=1.0, r=.7):               # a panel on the far wall
        s.m.box((x - 176, YF - out + .2, z), (w, out + .4, h), mat_, r)

    def walls(s, ribs=(30, 92, 140, 212, 262, 322), rib=4.0):
        m = s.m
        m.box((0, YF + 40, H / 2 - 1), (240, 40, H / 2 + 1), s.w, .8)
        m.box((0, YF - .6, 1.7), (240, 1.6, 2.1), s.p, .7); m.box((0, YF - .2, H - 1.8), (240, 1.4, 1.7), s.w, .7)
        tilt = math.degrees(math.atan2(6, H))
        for q in (-1, 1):
            m.box((q * 192, 0, H / 2 - 1), (40, 420, H / 2 + 1), s.w, .8)
            m.box((q * 149.3, 0, H / 2 - 1), (1.2, 420, H / 2 + 1.4), s.w, .5, ry(-q * tilt))
            m.box((q * 146.4, 0, 1.4), (1.2, 420, 1.8), s.p, .6)
        m.box((0, YN - 40, H / 2 - 1), (240, 40, H / 2 + 1), s.w, .8)
        m.box((0, YN - 1.6, H + .3), (150, 1.6, .9), s.w, .6)
        # tops: plates with bevelled edges, all round
        for q in (-1, 1):
            y = -240
            while y < 230:
                n = s.rng.uniform(44, 78); m.box((q * 164.5, y + n / 2, H + .4), (11.2, n / 2 - .7, .9), 'top', .8); y += n
        x = -178
        while x < 178:
            n = s.rng.uniform(40, 72)
            m.box((x + n / 2, YN - 24, H + .4), (n / 2 - .7, 19.5, .9), 'top', .8); m.box((x + n / 2, YF + 18, H + .4), (n / 2 - .7, 15.5, .9), 'top', .8); x += n
        m.cap((-170, YN - 30, H + 2), (170, YN - 30, H + 2), 1.5, 1.5, 'top')
        for x in (-120, -30, 50, 130): m.box((x, YN - 30, H + 1.6), (2.4, 3.4, 2), 'top', .5)
        for x in ribs:
            m.box((x - 176, YF - 1.0, H / 2), (rib, 3.0, H / 2 + .6), s.w, .9); m.box((x - 176, YF - 3.4, 3), (rib - 1, 1.4, 3), s.p, .5)
        for q in (-1, 1):
            for y in (-150, -84, 24, 92, 158):
                m.box((q * 148.6, y, H / 2), (2.2, 4.4, H / 2 + .8), s.w, .8, ry(-q * tilt))

    def pipe(s, z, r=2.4, out=2.6, mat_=None, flange=(60, 150, 236, 300)):
        m = s.m
        m.cyl((0, YF - out, z), r, 150, mat_ or s.p, .2, ry(90))
        for x in flange: m.cyl((x - 176, YF - out, z), r + 1.2, 1.5, s.w, .4, ry(90))

    def side_pipe(s, z=22, r=1.7, mat_=None):
        for q in (-1, 1): s.m.cap((q * 146.6, -230, z), (q * 146.6, 190, z), r, r, mat_ or s.p)

    def finish(s):
        lo = s.rng.uniform(0, 9, 3)
        st = s.stains
        def f(p):
            k = np.where(p[:, 2] < 1.2, 1.0 + .035 * np.sin(p[:, 0] * .021 + lo[0]) * np.sin(p[:, 1] * .017 + lo[1]), 1.0)
            for x0, x1, y0, y1, q in s.tones: k = np.where((p[:, 0] > x0) & (p[:, 0] < x1) & (p[:, 1] > y0) & (p[:, 1] < y1) & (p[:, 2] < 1.2), k * q, k)
            for x, y, a, b, q in st:
                d = np.hypot((p[:, 0] - x) / a, (p[:, 1] - y) / b) + .13 * np.sin(p[:, 0] * .21 + x) * np.sin(p[:, 1] * .17 + y) + .07 * np.sin(p[:, 0] * .43 + p[:, 1] * .31)
                k = np.where(p[:, 2] < 3, k * (1 - (1 - q) * np.clip((1.1 - d) * 1.8, 0, 1)), k)
            # what lies on the deck stays quieter than the walls: nothing there may look like a mark
            k = np.where((p[:, 2] > .35) & (p[:, 2] < 4) & (np.abs(p[:, 0]) < 145) & (p[:, 1] < YF - 6) & (p[:, 1] > YN + 40), k * .58, k)
            return np.where(p[:, 2] > H - .6, k * .52, k)
        s.m.shade(f)
        return s.m


def curve(pts, n=5):                            # a soft line through the points
    p = np.array([pts[0]] + list(pts) + [pts[-1]], float); out = []
    for i in range(1, len(p) - 2):
        for t in np.linspace(0, 1, n, endpoint=False):
            out.append(.5 * ((2 * p[i]) + (p[i + 1] - p[i - 1]) * t + (2 * p[i - 1] - 5 * p[i] + 4 * p[i + 1] - p[i + 2]) * t * t + (-p[i - 1] + 3 * p[i] - 3 * p[i + 1] + p[i + 2]) * t ** 3))
    return out + [p[-1]]


def stripes(x0, x1, z0, z1):                    # hazard paint on the far wall
    return lambda p: (p[:, 0] > x0 - 176) & (p[:, 0] < x1 - 176) & (p[:, 2] > z0) & (p[:, 2] < z1) & (p[:, 1] < YF + 1) & (p[:, 1] > YF - 9) & (np.sin((p[:, 0] + p[:, 2]) * .62) > 0)


def deck_line(m, name, x0, y0, x1, y1, dash=0):
    m.shade(lambda p: np.where((np.abs(p[:, 2]) < .8) & (p[:, 0] > x0 - 176) & (p[:, 0] < x1 - 176) & (p[:, 1] < Y(y0)) & (p[:, 1] > Y(y1)), .44 + .16 * np.sin(p[:, 0] * .19 + p[:, 1] * .13), 1.0))
    m.paint(lambda p: (np.abs(p[:, 2]) < .8) & (p[:, 0] > x0 - 176) & (p[:, 0] < x1 - 176) & (p[:, 1] < Y(y0)) & (p[:, 1] > Y(y1)) & ((np.sin((p[:, 0] + p[:, 1] * SP) * .45) > 0) if dash else True), name)


def airlock():
    s = Room('airlock'); m = s.m
    s.plates(76, 32, 1); s.walls(ribs=(30, 84, 146, 206, 268, 322))
    m.paint(stripes(30, 322, 3.6, 9), s.a)
    s.pipe(28.5, 1.9)
    for x in (56, 116, 236, 296):               # hooks, and the suits nobody came back for
        m.box((x - 176, YF - 1, 26), (7, 1.4, 1.2), s.p, .4)
        if x in (56, 296):
            m.ell((x - 176, YF - 3.4, 23), (4.0, 3, 3.6), s.p); m.box((x - 176, YF - 2.6, 15), (4.6, 2.0, 5.6), s.w, 1.6)
            for q in (-1, 1): m.cap((x - 176 + q * 4.6, YF - 2.6, 18.6), (x - 176 + q * 5.6, YF - 3, 11), 1.6, 1.3, s.w)
        else: m.tor((x - 176, YF - 2.4, 20), 4.2, 1.1, s.p, rx(90))
    for a in (112, 236): deck_line(m, s.a, a, 112, a + 4, 240, 1)
    deck_line(m, s.a, 112, 112, 240, 116, 1); deck_line(m, s.a, 112, 236, 240, 240, 1)
    s.cable([(40, 290), (80, 270), (96, 292), (150, 284)]); s.stain(230, 270, 26, 18); s.stain(90, 150, 16, 20, .7); s.scatter(5)
    return s.finish()


def corridor():
    s = Room('corridor'); m = s.m
    s.plates(96, 32, 3); s.walls(ribs=(30, 70, 112, 154, 198, 240, 282, 322), rib=3.2)
    m.cyl((0, YF - 4.4, 13), 1.5, 150, s.p, .2, ry(90))
    for x in range(50, 322, 42): m.box((x - 176, YF - 2, 13), (1.4, 3, 1.6), s.p, .4)
    m.box((0, YF - 2.4, 27.6), (150, 2.4, 1.4), s.p, .4)         # a cable tray
    for i in range(3): m.cyl((0, YF - 1.4 - i * 1.5, 29.4), .9, 150, s.w if i % 2 else s.a, .1, ry(90))
    s.side_pipe(14, 1.4)
    for a in (60, 288): deck_line(m, s.a, a, 44, a + 3, 312)
    s.channel(178); s.stain(200, 110, 22, 30); s.stain(120, 260, 30, 16, .7); s.scatter(6)
    return s.finish()


def medbay():
    s = Room('medbay'); m = s.m
    s.plates(64, 40, 0, bolts=False); s.walls(ribs=(30, 322))
    x = 38
    while x < 300:
        w = 19 if (x // 40) % 3 else 13
        s.face(x + w, 17, w - 1, 11, s.w, 1.6, 1.6); x += 2 * w + 1
    m.paint(lambda p: (np.abs(p[:, 2] - 11) < 1.1) & (p[:, 1] < YF + .5) & (p[:, 1] > YF - 9) & (np.abs(p[:, 0]) < 146), s.a)
    for x in (74, 244): s.face(x, 22, 9, 5.4, s.w, 4.0, 1.0); m.box((x - 176, YF - 4.6, 22), (1, .5, 3), s.a, .1); m.box((x - 176, YF - 4.6, 22), (3, .5, 1), s.a, .1)
    s.drain(176, 200, 9); s.drain(80, 100, 6); s.drain(272, 262, 6)
    s.stain(176, 206, 34, 26, .74); s.stain(262, 120, 20, 14, .66); s.cable([(290, 60), (276, 92), (296, 120)], 1.2); s.scatter(4)
    return s.finish()


def quarters():
    s = Room('quarters'); m = s.m
    s.plates(112, 56, 0, bolts=False); s.walls(ribs=(30, 66, 126, 226, 286, 322))
    for x in (44, 56, 140, 212, 298, 310):              # quilted panels
        for z in (10, 20.5): m.ell((x - 176, YF + .6, z), (8.2, 3.0, 5.2), s.w)
    for x in (96, 256):                        # bunks let into the wall, beside the door
        m.box((x - 176, YF - .4, 16), (21, 1.0, 13), s.p, 1.2); m.box((x - 176, YF - 1.0, 16.5), (18.6, 1.0, 10.8), s.dk, .8)
        m.box((x - 176, YF - 2.4, 9), (18.4, 2.4, 2.2), s.w, 1.2); m.ell((x - 190, YF - 3.2, 12), (4.4, 2, 1.8), s.w); m.box((x - 162, YF - 2, 23), (1.6, .6, 1.2), s.g, .2)
    for x, n in ((76, 4), (238, 6)):            # curtains, half drawn
        for i in range(n): m.cap((x + i * 5 - 176, YF - 5.2 - (i % 2) * 1.1, 27), (x + i * 5 - 176, YF - 5.2 - (i % 2) * 1.1, 6), 2.4, 2.8, s.a, .8, 'k%d' % x)
        m.cap((x - 6 - 176, YF - 5, 29), (x + 44 - 176, YF - 5, 29), .8, .8, s.p)
    for x, z, w, h in ((140, 22, 5, 4), (149, 12, 3.4, 4.4), (212, 20, 4, 5), (306, 14, 5, 3.6)): s.face(x, z, w, h, s.p, 3.4, .3); s.face(x, z, w - 1.2, h - 1.2, s.a if x == 212 else s.w, 3.9, .2)       # pictures of somewhere else
    for x, y, t in ((66, 92, 20), (77, 90, -10), (270, 262, 60)): m.push(rz(t), (x - 176, Y(y), 0)); m.cap((0, -2.5, 1.2), (0, 3, 1.4), 2.2, 1.8, s.p); m.pop()                                     # shoes
    m.box((0, Y(180), .1), (70, 52 / SP, .8), s.w, .8); m.box((0, Y(180), .6), (63, 45 / SP, .8), s.p, .8); m.box((0, Y(180), .9), (56, 38 / SP, .8), s.w, .8)     # a rug
    def rug(p):
        on = (np.abs(p[:, 0]) < 71) & (np.abs(p[:, 1] - Y(180)) < 53 / SP) & (p[:, 2] > .3) & (p[:, 2] < 2.2)
        diamond = np.abs((np.abs(p[:, 0]) / 56 + np.abs(p[:, 1] - Y(180)) / 50) - .62) < .07
        return np.where(on, np.where(diamond, .46, .30), 1.0)
    m.shade(rug)
    s.stain(210, 190, 20, 14, .6); s.stain(70, 270, 22, 16, .7); s.scatter(8)
    return s.finish()


def cargo():
    s = Room('cargo'); m = s.m
    s.plates(104, 48, 2); s.walls(ribs=(30, 128, 224, 322), rib=5.5)
    for x in range(38, 316, 7): m.cyl((x - 176, YF + .4, 17), 2.5, 13, s.w, .6)         # corrugated
    s.face(78, 18, 15, 8, s.w, 3.4); m.paint(stripes(64, 92, 20, 25.5), s.a); s.face(272, 18, 12, 7, s.w, 3.4); m.box((272 - 176, YF - 4, 18), (6, .5, 2.4), s.a, .2)
    for x in (100, 252):                        # tie-down rails
        for q in (-3, 3): m.cap((x + q - 176, Y(40), .4), (x + q - 176, Y(316), .4), 1.3, 1.3, s.p)
        for y in range(58, 316, 26): m.box((x - 176, Y(y), .2), (4, 2, 1), s.p, .5)
    for y in (76, 280): deck_line(m, s.a, 116, y, 236, y + 4, 1)
    s.stain(176, 150, 34, 22, .62); s.stain(60, 230, 16, 26, .7); s.stain(290, 90, 18, 18, .7); s.scatter(9)
    return s.finish()


def engine():
    s = Room('engine'); m = s.m
    s.plates(80, 32, 4, glow=True); s.walls(ribs=(30, 322))
    s.pipe(8, 4.2, 4.0); s.pipe(18.5, 4.8, 4.4, flange=(84, 180, 270)); s.pipe(28, 2.6, 3.0, s.w)
    for x in (60, 150, 212, 292): m.box((x - 176, YF - 4, 17), (2.6, 6, 16.4), s.w, .8)
    for x in (108, 246): m.cyl((x - 176, YF - 10, 18.5), 4.4, 1.0, s.w, .4, rx(90)); m.cyl((x - 176, YF - 11, 18.5), 3.2, .5, s.g, .2, rx(90))
    s.side_pipe(20, 3.0); s.side_pipe(9, 2.0)
    s.cable([(36, 210), (90, 222), (120, 196), (190, 214), (240, 200)], 1.8); s.stain(200, 260, 34, 22, .5); s.stain(110, 110, 24, 18, .55); s.stain(280, 150, 18, 26, .6); s.scatter(8)
    return s.finish()


def lab():
    s = Room('lab'); m = s.m
    s.plates(72, 48, 1, bolts=False); s.walls(ribs=(30, 106, 176, 246, 322), rib=2.6)
    for x in (68, 141, 211, 284):               # glass, and what is kept behind it
        s.face(x, 18, 31, 11, s.p, 1.4, .8); m.box((x - 176, YF - 1.4, 18.6), (28.6, .8, 8.8), s.dk, .3)
        for i in range(5): m.cyl((x - 176 - 21 + i * 10.4, YF - 2.4, 14.6), 2.6, 4 + 1.2 * (i * 7 % 3), s.g if (i + x) % 4 == 0 else s.p, 1.0)
        m.box((x - 176, YF - 2.4, 10.4), (28.6, 1.8, .9), s.w, .3)
        m.shade(lambda p, x=x: np.where((np.abs(p[:, 0] - (x - 176) - (p[:, 2] - 18) * .8 + 12) < 4) & (np.abs(p[:, 2] - 18.6) < 8.8) & (p[:, 1] < YF) & (p[:, 1] > YF - 9), 1.9, 1.0))
    for y in (102, 250): deck_line(m, s.a, 34, y, 318, y + 2)
    s.drain(110, 176, 6); s.stain(240, 200, 20, 16, .66); s.cable([(60, 300), (100, 286), (130, 306)], 1.2); s.scatter(4)
    return s.finish()


def bridge():
    s = Room('bridge'); m = s.m
    s.plates(120, 72, 0, bolts=False); s.walls(ribs=(30, 322), rib=5)
    for x in (91, 261):                         # the windows, one on each side of the door. The stars in them are drawn by the game
        s.face(x, 18.5, 56, 13.5, s.p, 1.6, 1.0); m.box((x - 176, YF - 3.0, 18.8), (53, .7, 11.4), s.dk, .3)
        for q in (-18, 18): m.box((x + q - 176, YF - 3.8, 18.8), (1.1, .8, 11.6), s.w, .3)
    m.box((0, YF - .8, 5.4), (146, 1.0, .9), s.g, .3)
    for y in (96, 256): m.box((0, Y(y), -.4), (110, 2.2, .9), s.p, .3)                 # a dull inlay
    s.stain(150, 220, 30, 18, .66); s.stain(250, 130, 18, 22, .7); s.cable([(200, 60), (214, 84), (190, 110), (206, 132)], 1.4); s.scatter(5)
    return s.finish()


def galley():
    s = Room('galley'); m = s.m
    tone = s.rng.uniform(.74, 1.08, (32, 32)); tone[s.rng.random((32, 32)) < .03] = .4
    for i in range(19):
        for j in range(19): m.box((26 + i * 16 + 8 - 176, Y(28 + j * 16 + 8), -4), (7.5, 7.5 / SP, 4), s.d, 1.0)
    m.shade(lambda p: np.where(p[:, 2] < 1, tone[np.clip(((p[:, 0] + 150) / 16).astype(int), 0, 31), np.clip(((148 - p[:, 1] * SP) / 16).astype(int), 0, 31)], 1.0))
    s.walls(ribs=(30, 130, 222, 322), rib=3)
    for x in range(40, 318, 9):
        for z in (7.5, 14): m.box((x - 176, YF - .2, z), (4.0, .8, 2.8), s.w, .7)
    for x, w in ((58, 18), (100, 20), (248, 18), (290, 20)):    # cupboards
        s.face(x, 25, w, 6, s.w, 4.6, 1.0); m.box((x - 176 + w - 5, YF - 5.6, 22), (1.6, .8, .8), s.p, .2)
        m.shade(lambda p, x=x: np.where((np.abs(p[:, 0] - (x - 176)) < .6) & (p[:, 1] < YF - 3) & (p[:, 1] > YF - 9) & (p[:, 2] > 19), .4, 1.0))
    m.box((0, YF - 4, 27), (26, 5, 4), s.p, 1.6); m.box((0, YF - 7, 22.4), (22, 2, .8), s.a, .3)
    for x in (160, 176, 190): m.cyl((x - 176, YF - 4, 17), 3.4, 2.2, s.p, .6); m.cap((x - 176, YF - 7, 17.5), (x - 171, YF - 9, 18), .8, .8, s.p)
    s.drain(200, 176, 7); s.stain(200, 180, 30, 22, .7); s.stain(90, 250, 24, 16, .6); s.stain(270, 90, 18, 14, .66); s.scatter(8)
    return s.finish()


def cryo():
    s = Room('cryo'); m = s.m
    s.plates(72, 40, 2); s.walls(ribs=(30, 150, 202, 322), rib=3.4)
    for x in (50, 78, 106, 134, 218, 246, 274, 302):            # sleepers in the wall, behind frosted glass
        m.box((x - 176, YF - 1.4, 16), (12.4, 2.6, 15), s.w, 3.0); m.ell((x - 176, YF - 3.2, 16.5), (9.0, 2.6, 13), s.g)
        m.ell((x - 176, YF - 5.2, 22.4), (3.0, 1.6, 3.4), s.dk); m.cap((x - 176, YF - 5.0, 17), (x - 176, YF - 4.8, 7), 3.9, 2.6, s.dk)
        m.tor((x - 176, YF - 4.2, 30), 4, 1.0, s.p, rx(90)); m.box((x - 170, YF - 4.4, 3.4), (1.6, .8, .9), s.g, .2)
    for x in np.arange(34, 320, 7.3):                             # icicles
        h = s.rng.uniform(2, 7); m.cap((x - 176, YF - 4.5, H - 1), (x - 176, YF - 4.8, H - 1 - h), 1.3, .3, 'cryo_i')
    s.pipe(32.5, 1.6, 4.6); s.side_pipe(24, 2.2); s.side_pipe(8, 1.5)
    spots = ((70, 218, 34, 15), (246, 116, 40, 14), (190, 292, 46, 12), (150, 84, 22, 9), (302, 250, 15, 22), (60, 100, 16, 20), (236, 226, 18, 9))
    def ice(p):                                                   # thin ice, grown along the seams
        on = np.zeros(len(p), bool)
        for x, y, a, b in spots:
            d = np.hypot((p[:, 0] - x + 176) / a, (p[:, 1] - Y(y)) * SP / b); on |= d + .55 * (models3d.noise(np.stack([p[:, 0] / 7, p[:, 1] / 7, p[:, 0] * 0], -1), 21) - .5) < .82
        return on & (np.abs(p[:, 2]) < 1.0)
    m.paint(ice, 'cryo_i')
    m.shade(lambda p: np.where(ice(p), 1.12 + .8 * (models3d.noise(np.stack([p[:, 0] / 2 + p[:, 1] / 3, p[:, 1] / 9, p[:, 0] * 0], -1), 8) - .5), 1.0))
    s.channel(176)
    s.cable([(40, 60), (56, 92), (44, 128)], 1.6); s.cable([(312, 180), (290, 200), (306, 236)], 1.6); s.scatter(4)
    return s.finish()


def core():
    s = Room('core'); m = s.m; o = (0, Y(176))
    s.plates(88, 40, 0); s.walls(ribs=(30, 62, 98, 134, 218, 254, 290, 322), rib=7)
    for x in (46, 80, 116, 236, 272, 306):                        # slabs of shielding, a seam of light between them
        s.face(x, 17, 11, 14, s.w, 3.6, 2.0); m.box((x - 176, YF - 4.4, 17), (.9, .8, 9), s.g, .2)
    s.pipe(29, 2.6, 5.4); s.side_pipe(20, 3.6); s.side_pipe(9, 2.6)
    m.cyl((*o, -1.2), 66, 2.0, s.w, 1.0)                          # the ring in the deck
    m.cyl((*o, .1), 57, 1.2, s.dk, .4)
    m.tor((*o, .9), 40, 3.0, s.g); m.tor((*o, .9), 24, 2.0, s.g)
    for i in range(24):                                            # bars over it, like spokes: it carries you
        a = i * pi / 12; q = np.array([cos(a), sin(a)])
        m.cap((*(np.array(o) + q * 20), 1.6), (*(np.array(o) + q * 57), 1.6), 1.7, 2.2, s.d)
    for r in (31, 48): m.tor((*o, 1.7), r, 1.5, s.d)
    m.cyl((*o, 1.2), 17, 1.4, s.w, .8)
    for i in range(12):
        a = (i + .5) * pi / 6; m.ell((66 * cos(a) * .955, o[1] + 66 * sin(a) * .955, .9), (2.4, 2.4, 1.4), s.p)
    for q in (-1, 1):                                              # thick cables from the ring to the walls
        for v in (-1, 1):
            for n in range(3):
                a = [(176 + q * (48 + n * 5), 176 + v * (44 - n * 6)), (176 + q * (84 + n * 3), 176 + v * (72 - n * 8)), (176 + q * 118, 176 + v * (96 - n * 9)), (176 + q * 152, 176 + v * (104 - n * 9))]
                s.cable(a, 2.7, s.p if n != 1 else s.d)
    s.stain(100, 280, 26, 14, .6); s.stain(262, 70, 22, 12, .6); s.scatter(4)
    return s.finish()


mat('cryo_i', ramp(5, '1a2c38', '3a5664', '5e7e8c', '8cacb8'), 1.0, .2)


ROOMS = {f.__name__: f for f in (airlock, corridor, medbay, quarters, cargo, engine, lab, bridge, galley, cryo, core)}
