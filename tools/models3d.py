# SPDX-License-Identifier: GPL-3.0-or-later
"""Every model in the game, built from soft solids. All of it is our own design. See render3d.py."""
import math
import numpy as np
from render3d import Model, mat, ramp, render, rx, ry, rz, ik, SP, CP, MAT, K, px, OUTLINE as OUTLINE_COLOUR

SCENERY = ('deck', 'wall', 'dark')              # takes the light of the room; everything else keeps its own

sin, cos, pi = math.sin, math.cos, math.pi

# ---------------------------------------------------------------- materials: each ramp runs dark to light
mat('suit',   ramp(10, '2a0f12', '7a2a12', 'd8641a', 'ffa53c', 'ffe09a'), 1.12, 0.25)
mat('steel',  ramp(10, '10141d', '38434f', '7d8b95', 'b9c6ca', 'f2f7f2'), 1.0, 0.45)
mat('rubber', ramp(6, '0c0d14', '262a36', '4c5462', '828c98'), 1.0, 0.25)
mat('visor',  ramp(7, '04303a', '0a7f86', '39d6c4', 'c8fff0'), 1.0, 0.9, 0.62)
mat('pale',   ramp(10, '2a1c26', '86706c', 'd8c8b0', 'fbf2da', 'ffffff'), 1.25, 0.2)
mat('hide',   ramp(9, '1c1420', '6e5a5c', 'bca894', 'ecdcc0', 'fffcec'), 1.22, 0.15)
mat('maw',    ramp(6, '3a040c', 'a01018', 'ff4a30', 'ffc080'), 1.0, 0.0, 0.62)
mat('claw',   ramp(5, '2a2024', '8a7868', 'fff4d8'), 1.2, 0.4)

SPRITES = {}
FACE = {'s': 0, 'e': 90, 'n': 180}


def add(name, fn, *a, **k): SPRITES[name] = lambda: fn(*a, **k)


# ---------------------------------------------------------------- the diver

def diver(face='s', ph=None, breath=0.0, push=0.0, hit=0.0, aim=0.0, fall=0.0, tilt=0, size=0):
    m = Model()
    if tilt: m.push(rx(tilt))                   # seen from lower down, and larger: for the title
    w = 0 if ph is None else 1
    a = 2 * pi * (ph or 0) / 8
    bob = w * abs(cos(a)) * 1.3 - fall * 0
    lean = 9 * push - 22 * hit + 5 * w
    m.push(rz(FACE[face]))
    if fall:                                    # over onto the side, helmet to the left
        m.push(ry(-88 * fall), (17 * fall, 3 * fall, 4.5 * fall), (0, 0, 4))
    twist = 7 * w * sin(a)
    for s in (-1, 1):
        sw = s * sin(a) * w
        foot = np.array([s * 3.7, -sw * 5.6 + (2.5 * s if push else 0) - 1.5 * s * fall * 2, 2.2 + max(0, s * cos(a)) * 3.4 * w])
        hip = (s * 3.3, 0.6, 10.5 + bob)
        kn = ik(hip, foot, 5.0, 5.2, (0, -1, 0.1))
        m.limb([hip, kn, foot], [3.7, 3.4, 3.1], 'suit', 1.0, 'leg%d' % s)
        m.ell(foot + (0, -1.0, -0.2), (3.1, 4.5, 2.5), 'rubber')
        m.ell(kn + (0, -1.6, 0), (2.4, 2.0, 2.2), 'steel')
    m.push(rx(-lean) @ rz(twist), (0, 0, bob), (0, 0, 10))
    z = breath
    m.box((0, 0, 15.6 + z * .4), (6.7 + z * .3, 5.0 + z * .3, 6.6), 'suit', 4.2, g='body')
    m.ell((0, 0, 11), (6.4, 5.0, 3.6), 'suit', g='body')
    m.cyl((0, 0, 11.2), 6.6, 1.3, 'rubber', 0.6)
    m.box((0, -4.9, 16.2 + z * .4), (3.0, 1.4, 2.4), 'steel', 0.6)
    m.box((-1.0, -6.2, 16.6 + z * .4), (1.1, 0.6, 1.0), 'l_amber', 0.3)
    for s in (-1, 1):                           # tanks
        m.cyl((s * 3.0, 6.2, 17), 3.1, 6.4, 'steel', 2.2)
        m.cyl((s * 3.0, 6.2, 18.5), 3.25, 1.1, 'hazard', 0.3)
    m.cyl((0, 6.0, 24.2), 1.2, 1.4, 'rubber')
    m.tor((0, -0.3, 21.6 + z * .7), 5.2, 1.5, 'steel')
    with m.push(rx(4 - 14 * hit), (0, 0, z * .8), (0, 0, 21)):
        m.ell((0, -0.2, 27), (7.2, 7.2, 7.0), 'suit', g='hel')
        with m.push(rx(-20), (0, 0, 0), (0, 0, 27)):
            m.ell((0, -3.0, 27), (6.9, 5.5, 5.6), 'steel', g='rimv')
            m.ell((0, -3.7, 27.1), (6.3, 5.5, 4.6), 'visor')
            m.box((0, 2.6, 33.3), (1.1, 3.8, 0.8), 'steel', 0.4)
        m.box((6.9, 1.4, 27.6), (1.2, 2.0, 2.0), 'steel', 0.6)
        m.ell((6.9, -0.9, 28.6), (1.2, 0.9, 1.3), 'l_amber')
    for s in (-1, 1):
        sw = -s * sin(a) * w
        sh = np.array([s * 7.3, 0.3, 19.8 + z * .5])
        hand = np.array([s * 9.0, -1.5 - sw * 5.5, 10.4 + abs(sw) * 1.2])
        hand = hand * (1 - push) + np.array([s * 5.0, -11.5, 16.5]) * push
        hand = hand * (1 - hit) + np.array([s * 13.0, -4.0, 22.0]) * hit
        if aim and s == 1: hand = np.array([4.2, -12.0, 19.0])
        el = ik(sh, hand, 5.6, 5.6, (s * 0.8, 1, -0.6))
        m.ell(sh, (3.3, 3.5, 3.3), 'suit', g='arm%d' % s)
        m.limb([sh, el, hand], [3.0, 2.8, 2.6], 'suit', 1.0, 'arm%d' % s)
        m.ell(hand, 2.8, 'rubber')
        if aim and s == 1:
            m.box(hand + (0, -3.6, 1.4), (1.2, 4.4, 1.5), 'steel', 0.4)
            m.box(hand + (0, -1.0, 3.0), (0.6, 1.0, 0.6), 'visor', 0.2)
    m.pop()
    if fall: m.pop()
    m.pop()
    if size: return render(m, int(30 * size), int(38 * size), int(15 * size), int(34 * size), ground=False, zoom=size, light=.46)
    return render(m, 40, 44, 20, 33), (4, 11)


mat('hazard', ramp(8, '1e1608', '7a5410', 'e0a41c', 'ffe45a', 'fff8b8'), 1.1, 0.2)

for f in 'sen':
    for i in range(8): add('diver_%s_%d' % (f, i), diver, f, i)
    for i in range(4): add('diver_idle_%s_%d' % (f, i), diver, f, None, (0, .6, 1, .6)[i])
    add('diver_push_' + f, diver, f, push=1.0)
    add('diver_hit_' + f, diver, f, hit=1.0)
    add('diver_aim_' + f, diver, f, aim=1.0)
for i in range(4): add('diver_dead_%d' % i, diver, 's', fall=(.25, .6, .92, 1)[i], hit=(1, .8, .5, .4)[i])


# ---------------------------------------------------------------- the stalker: gaunt, long arms, a head that opens

def stalker(face='s', ph=None, breath=0.0, wind=0.0, slash=None, stun=None, die=0.0, split=0.16):
    m = Model()
    w = 0 if ph is None else 1
    a = 2 * pi * (ph or 0) / 8
    bob = w * abs(cos(a)) * 1.6
    m.push(rz(FACE[face]))
    sink = 13 * die
    hz = 18.5 + bob - sink - 1.5 * wind
    m_ = 'hide'
    for s in (-1, 1):
        sw = s * sin(a) * w
        hip = np.array([s * 2.8, 1.5, hz])
        foot = np.array([s * (4.0 + 3 * die + 1.2 * wind), -sw * 8.0 + 1 + 3 * s * wind, 1.0 + max(0, s * cos(a)) * 5 * w])
        ankle = foot + (0, 3.6, 4.2)
        kn = ik(hip, ankle, 8.6, 8.8, (s * .35, -1, .25))
        m.limb([hip, kn], [2.5, 1.5], m_, 1.5, 'leg%d' % s)
        m.limb([kn, ankle, foot], [1.6, 1.0, 1.0], m_, 1.0, 'leg%d' % s)
        for d in (-1, 0, 1): m.cap(foot, foot + (d * 1.8, -3.6, -0.5), 0.9, 0.35, 'claw')
    lean = 8 + 6 * w - 12 * wind + (26 * sin(min(slash, 1) * pi / 2) if slash is not None else 0) + 34 * die
    roll = 6 * w * sin(a) + (14 * sin(stun * 2 * pi) if stun is not None else 0)
    m.push(rx(lean) @ ry(roll * .5), (0, 0, 0), (0, 1.5, hz))
    m.ell((0, 1.5, hz + 0.5), (4.0, 3.2, 3.4), m_, k=3, g='t')
    m.cap((0, 1.5, hz + 2), (0, 0.5, hz + 7), 2.4, 2.8, m_, 3, 't')
    cz = hz + 12 + breath * .5
    m.ell((0, -0.6, cz), (6.1 + breath * .4, 4.6, 5.6), m_, k=3, g='t')
    for i in range(4):                          # the spine stands out
        m.ell((0, 4.4 - i * .35, hz + 4 + i * 4), (1.0, 1.4, 1.2), 'claw')
    m.shade(lambda p: np.where((np.abs(p[:, 2] - cz + 1) < 5) & (np.sin(p[:, 2] * 2.4 - np.abs(p[:, 0]) * .5) > .45) & (np.abs(p[:, 0]) > 1) & (np.abs(p[:, 0]) < 6.4) & (p[:, 1] < -1), .5, 1.0))
    head = np.array([0, -4.6, cz + 12.0])
    m.cap((0, -1, cz + 3), head + (0, 2, -2), 2.4, 1.9, m_, 2, 't')
    # the head: two smooth halves on a hinge at the back
    op = max(split, wind * 1.0, (0.9 if slash is not None else 0), 0.35 if stun is not None else 0)
    with m.push(rx(-lean - 24 + 10 * wind + 16 * (slash is not None) + 50 * die), (0, 0, 0), head):
        for s in (-1, 1):
            with m.push(ry(s * 12 * op) @ rz(s * 44 * op), (s * 0.4, 0, 0), head + (0, 4.0, -3)):
                m.ell(head + (s * 1.6, 0, 1.2), (3.4, 5.0, 7.4), 'pale', g='h%d' % s)
                m.box(head + (-s * 4.0, 0, 1), (3.8, 9, 12), 'pale', 0.1, g='h%d' % s, op='cut')
                if op > .3:
                    for q in range(4): m.cap(head + (s * .6, -3.4 + q * .1, -3.4 + q * 2.7), head + (-s * 1.6, -5.2, -3.2 + q * 2.6), 0.75, 0.2, 'claw')
        m.ell(head + (0, 0.4, 0.8), (1.2 + 2.3 * op, 4.85, 6.3), 'maw')
    for s in (-1, 1):
        sw = -s * sin(a) * w
        sh = np.array([s * 6.4, -1.0, cz + 3.2])
        hand = np.array([s * 10.6, -5.0 - sw * 7 + (1 - w) * s * 5.5, cz - 21 + abs(sw) * 1.0 + 3 * breath * .3])
        up = np.array([s * 13.0, -3.0, cz + 15])
        hand = hand * (1 - wind) + up * wind
        if slash is not None:                   # both arms rake down and across
            t = min(slash, 1.0)
            path = [np.array([s * 13, -4, cz + 14]), np.array([s * 8, -17, cz + 5]), np.array([s * 3.0, -20, cz - 7]), np.array([s * 1.5, -15, cz - 14])]
            f = t * 3; i = min(int(f), 2)
            hand = path[i] + (path[i + 1] - path[i]) * (f - i)
        if stun is not None: hand = np.array([s * (9 + 2 * sin(stun * 2 * pi)), -5, cz + 6 + s * 2 * cos(stun * 2 * pi)])
        if die: hand = hand * (1 - die) + np.array([s * (12 + 3 * die), -11, cz - 11]) * die
        el = ik(sh, hand, 11.5, 12, (s * 1.0, .9, -.1 if not wind else -.5))
        m.limb([sh, el, hand], [2.4, 1.7, 1.5], m_, 1.2, 'arm%d' % s)
        fwd = hand - el
        fwd = fwd / max(np.linalg.norm(fwd), 1e-6)
        for d in (-1, 0, 1):
            tip = hand + fwd * 7.0 + np.array([d * 3.6, -1.6, 0])
            m.limb([hand, (hand + tip) / 2 + (d * 1.2, -.8, .6), tip], [.9, .75, .45], 'claw', .4, 'c%d%d' % (s, d))
    m.pop(); m.pop()
    return render(m, 60, 64, 30, 47), (14, 25)


for f in 'sen':
    for i in range(8): add('stalker_%s_%d' % (f, i), stalker, f, i)
    for i in range(4): add('stalker_idle_%s_%d' % (f, i), stalker, f, None, (0, .6, 1, .6)[i])
    for i in range(2): add('stalker_wind_%s_%d' % (f, i), stalker, f, wind=(.55, 1)[i])
    for i in range(4): add('stalker_slash_%s_%d' % (f, i), stalker, f, slash=(.12, .45, .72, 1)[i])
for f in 'sen': add('stalker_crouch_' + f, stalker, f, die=.40, split=.75, breath=-1)
for i in range(4): add('stalker_stun_%d' % i, stalker, 's', stun=i / 4)
for i in range(5): add('stalker_die_%d' % i, stalker, 's', die=(.2, .45, .7, .9, 1)[i])


# ---------------------------------------------------------------- the crawler: low, wide, all plates and legs
mat('shell',  ramp(10, '0a1614', '1a3c2c', '3f7c40', '8cba50', 'e8f8a4'), 1.1, 0.35)
mat('chitin', ramp(7, '14130f', '4a4a26', '94903e', 'dcd884'), 1.05, 0.3)


def crawler(face='s', ph=None, breath=0.0, wind=0.0, slash=None, stun=None, die=0.0):
    m = Model()
    w = 0 if ph is None else 1
    a = 2 * pi * (ph or 0) / 8
    if stun is not None: w, a = .5, 2 * pi * stun
    m.push(rz(FACE[face]))
    if die:                                     # over on its back, legs drawn in
        m.push(ry(178 * min(1, die * 1.25)), (0, 0, 9 * sin(min(1, die * 1.25) * pi) + 1.5 * die), (0, 0, 6.5))
    rear = 30 * wind - (6 if slash is not None else 0) + (6 * sin(a) if stun is not None else 0)
    lunge = 0 if slash is None else -5 * sin(slash * pi)
    m.push(rx(-rear), (0, lunge, 0), (0, 9, 3))
    # plates, tail to head, each over the next
    yaw = 5 * w * sin(a)
    for i, (y, r, z, l) in enumerate(((12.5, 6.2, 5.2, 5.2), (6.8, 9.2, 6.2, 6.4), (0, 10.6, 7.0, 6.8), (-6.6, 9.4, 6.4, 6.0))):
        with m.push(rz(yaw * (i - 1.5) * .7), (0, 0, breath * (.6 if i in (1, 2) else .3))):
            m.ell((0, y, 4.6), (r, l, z), 'shell', rx(-8), g='sh%d' % i)
            m.ell((0, y + 1, 2.6), (r * .92, l * .9, 3.0), 'chitin')
            m.ell((0, y + l * .35, 4.6 + z * .86), (1.3, 2.6, 1.6), 'chitin')
    m.shade(lambda p: np.where((np.abs(np.abs(p[:, 0]) - 5.4) < .55) & (p[:, 2] > 5), .62, 1.0))
    head = np.array([0, -12.4, 5.2])
    m.ell(head, (5.6, 4.2, 4.0), 'shell', g='head')
    for x, dz in ((-3.6, 1.0), (-1.5, 2.0), (1.5, 2.0), (3.6, 1.0)): m.ell(head + (x, -2.6, dz + .3), 1.15, 'l_amber')
    jaw = 1.0 if wind or stun is not None else (.9 if slash is not None and slash < .6 else .25)
    for s in (-1, 1):
        m.limb([head + (s * 2.6, -3, -1), head + (s * (4 + 3.4 * jaw), -6.2, -1.6), head + (s * (1 + 3.6 * jaw), -9.6, -1.6)], [1.5, 1.2, .5], 'claw', .6, 'j%d' % s)
        # the scythes
        sh = np.array([s * 6.0, -9.5, 6.0])
        el, tip = np.array([s * 11.5, -12.5, 12.0]), np.array([s * 8.0, -17.5, 3.2 + .5 * breath])
        if wind: el, tip = np.array([s * 13.5, -9, 6 + 11 * wind]), np.array([s * 12.0, -17, 10 + 13 * wind])
        if slash is not None:
            t = slash
            el = np.array([s * (13 - 4 * t), -13 - 3 * sin(t * pi), 15 - 7 * t]); tip = np.array([s * (12 - 9 * t), -19 - 7 * sin(min(1, t * 1.3) * pi * .6), 20 - 18 * t])
        m.limb([sh, el], [1.9, 1.7], 'chitin', 1, 'a%d' % s)
        m.limb([el, (el + tip) / 2 + (s * 1.2, -1.0, .8), tip], [1.7, 1.4, .45], 'claw', .8, 'b%d' % s)
        for i in range(4):
            q = a + pi * ((i + (s > 0)) % 2)
            y = -5.5 + i * 5.6
            fan = (i - 1.2) * 2.6
            rise = max(0, cos(q)) * 3.4 * w
            foot = np.array([s * (17.4 - .5 * i), y + fan + sin(q) * -4.2 * w, .5 + rise])
            if stun is not None: foot = foot + (0, 0, 2.5 * abs(sin(a + i * 2)))
            if die: foot = foot * (1 - die) + np.array([s * (6 + i % 2 * 2), y + fan * .4, -7.5]) * die
            hip, kn = np.array([s * 7.5, y, 4.8]), np.array([s * (12.6 - .3 * i), y + fan * .6 + sin(q) * -2 * w, 10.2 + rise * .7])
            if die: kn = kn * (1 - die) + np.array([s * 13, y, -3]) * die
            m.limb([hip, kn], [1.7, 1.5], 'chitin', .8, 'l%d%d' % (s, i))
            m.limb([kn, foot], [1.45, .55], 'chitin', .8, 'l%d%d' % (s, i))
    m.pop()
    if die: m.pop()
    m.pop()
    return render(m, 60, 56, 30, 33), (14, 11)


# ---------------------------------------------------------------- the shade: it hates light. Black, thin, too many joints, two dull eyes
mat('soot',  ramp(6, '010206', '04060c', '090d16', '121927', '202c40'), 1.0, .10)
mat('soot_', ramp(5, '04060c', '0c121e', '1c283a', '3c526e'), 1.25, .15)          # hands and shins, a little less black, so that they stand before the rest
mat('ash',   ramp(5, '16181c', '3c3e42', '74767a', 'b0b0ae'), .85, 0)
RIME = ((16, 23, 36), (70, 98, 134), (168, 200, 226))      # the thin cold light along its edges
EYES = (222, 226, 212)
mat('rime', list(RIME) + [EYES], 1.0, 0)                 # only drawn over the picture


def shade(face='s', pose=0, ph=None, wind=0.0, slash=None, stun=None, die=None):
    """pose 0..2: the three ways it stands frozen. ph 0..7: it scuttles. The rest as for the others."""
    m = Model(); W, H, ox, oy = 88, 86, 40, 62; near_ = {'s': 5.8, 'e': 0, 'n': -3}[face]
    run = ph is not None
    a = 2 * pi * (ph or 0) / 8
    t = 0 if slash is None else min(slash, 1.0)
    m.push(rz(FACE[face]))
    P = {0: dict(hz=29, lean=9, turn=0, tilt=0), 1: dict(hz=28, lean=-9, turn=16, tilt=16), 2: dict(hz=23, lean=24, turn=-12, tilt=-14)}[pose]
    hz, lean, turn, tilt = P['hz'], P['lean'], P['turn'], P['tilt']
    if run: hz, lean, turn, tilt = 13 + 1.5 * abs(sin(a)), 66, 9 * sin(a), 12 * sin(a + 1)
    if wind: hz, lean, turn, tilt = 27 + 2 * wind, 9 - 22 * wind, 0, 0
    if slash is not None: hz, lean, turn, tilt = 25 - 3 * t, -10 + 50 * sin(t * pi / 2), 0, 0
    if stun is not None: hz, lean, turn, tilt = 21, 20 + 5 * sin(stun * 2 * pi), 12 * cos(stun * 2 * pi), 24 * sin(stun * 2 * pi)
    if die: hz, lean = hz - 12 * die, lean + 18 * die
    for s in (-1, 1):                           # legs with a joint more than there should be
        hip = np.array([s * 1.7, 1.5, hz])
        foot = np.array([s * (3.2 + (2.0 if pose == 2 else 0)), (2.5 * s if pose == 1 else 1.0 * s), .8])
        if run: sw = s * sin(a); foot = np.array([s * 7.5, 6 - sw * 9, .8 + max(0, s * cos(a)) * 5])
        if slash is not None: foot[1] = -7 * t if s < 0 else 5
        one = hip * .64 + foot * .36 + np.array([s * (3.5 if run else 2.6 + .8 * s * (pose - 1)), 5.0 if not run else 3, 3 if run else 0]); two = hip * .30 + foot * .70 + np.array([s * (4 if run else -.9), -3.6, 4 if run else 0])
        m.limb([hip, one], [1.5, 1.05], 'soot', .8, 'l%d' % s); m.limb([one, two], [1.25, .95], 'soot', .8, 'l%d' % s); m.limb([two, foot], [1.15, .7], 'soot_', .8, 'l%d' % s)
        m.cap(foot, foot + (s * .6, -4.6, -.3), .9, .3, 'soot_')
    if face == 's' and not run and slash is None: lean -= 13          # towards us it would look short: it straightens up
    m.push(rx(lean) @ rz(turn), (0, 0, 0), (0, 1.5, hz))
    m.cap((0, 1.5, hz), (0, 1.2, hz + 9), 1.9, 1.5, 'soot', 2, 'b'); m.cap((0, 1.2, hz + 9), (0, .6, hz + 19), 1.6, 3.0, 'soot', 2, 'b')
    m.cap((-4.6, .6, hz + 20), (4.6, .6, hz + 20), 1.5, 1.5, 'soot', 2.5, 'b')
    for i in range(5): m.ell((0, 3.0 - i * .1, hz + 4 + i * 3.6), (.8, 1.1, .8), 'soot_')
    head = np.array([0, -2.6, hz + 29.0])
    m.cap((0, .4, hz + 20), head + (0, 1.4, -3), 1.3, 1.1, 'soot', 1.5, 'b')
    m.push(rx(-lean * .85 - (8 if wind else 0)) @ ry(tilt), (0, 0, 0), head)
    m.cap(head + (0, .8, 3.6), head + (0, -.6, -3.2), 3.0, 1.9, 'soot', 2, 'h')          # long and narrow, no mouth
    eyes = [m.at(head + (s * 1.75, -2.9, .9)) for s in (-1, 1)]
    m.pop()
    for s in (-1, 1):
        sh = np.array([s * 5.2, .6, hz + 20.0]); face_ = head + (0, -5.2, near_)
        fan, L = 1.25, 9.4
        if pose == 0: hand, point = face_ + (s * 4.3, -.6, -7.4), np.array([-s * .16, 0, 1.0])                    # a cage of fingers before the face
        elif pose == 1: hand, point = (face_ + (s * 1.2, -1.4, -4.6), np.array([s * .75, -.1, .75])) if s > 0 else (np.array([-9.5, 5.5, hz + 3.0]), np.array([-.5, .5, -1.0]))
        else: hand, point = head + (s * 7.4, -4.0, near_ * .8 + 2.0 + s), np.array([-s * .95, -.25, .30 - .25 * s])                        # both arms over its head
        if run:
            sw = -s * sin(a + .5); hand, point = np.array([s * 6.5, -1.0 - sw * 1.0, hz + 27 - sw * 9]), np.array([s * .2, -.95, .55]); L = 7.0
        if wind: hand, point = hand * (1 - wind) + (head + (s * 11.5, -6, 9)) * wind, np.array([s * .25, -.75, .9 - .2 * wind]); L = 8.6 + 2.4 * wind; fan = 1 + .7 * wind
        if slash is not None:
            path = [head + (s * 11, -6, 9), head + (s * 9, -17, 3), head + (s * 4, -23, -9), head + (s * 3, -18, -17)]
            f = t * 3; i = min(int(f), 2); hand = path[i] + (path[i + 1] - path[i]) * (f - i); point = np.array([-s * .1, -1.0, .5 - 1.5 * t]); L = 10.5; fan = 1.5
        if stun is not None: hand, point = head + (s * (7 + 2 * sin(stun * 2 * pi + s)), -3, -8 + 3 * s * cos(stun * 2 * pi)), np.array([s * .6, -.5, -.6]); fan = 1.4
        d = hand - sh                           # three bones to the arm
        e1 = sh + d * .33 + np.array([s * 4.2, 3.4, -4.6 if not wind else -1]); e2 = sh + d * .70 + np.array([s * 3.4, -1.2, -2.6])
        m.limb([sh, e1], [1.4, 1.0], 'soot', .8, 'a%d' % s); m.limb([e1, e2], [1.2, .9], 'soot', .8, 'a%d' % s); m.limb([e2, hand], [1.05, .95], 'soot_', .8, 'a%d' % s)
        point = point / np.linalg.norm(point); side = np.cross(point, (0, 1, 0)); side = side / max(np.linalg.norm(side), 1e-6)
        for q in range(4):
            k = (q - 1.5) * fan; mid = hand + point * L * .5 + side * k * 1.5; tip = hand + point * L * (1 - .05 * abs(k)) + side * k * 2.0 + (0, .5, 0)
            m.limb([hand, mid, tip], [.75, .66, .3], 'soot_', .2, 'f%d%d' % (s, q))
    m.pop(); m.pop()
    im = render(m, W, H, ox, oy)
    out = (im[..., :3] == OUTLINE_COLOUR).all(-1) & (im[..., 3] == 255)
    solid = (im[..., 3] == 255) & ~out
    body = solid
    near = lambda dy, dx: np.roll(np.roll(body, dy, 0), dx, 1)
    im[out & (near(0, 1) | near(0, -1) | near(1, 0) | near(-1, 0)), :3] = RIME[0]
    im[out & (near(-1, 0) | near(0, -1)), :3] = RIME[1]                 # lit from the upper left
    im[out & near(-1, 0) & near(0, -1), :3] = RIME[2]
    im[out & near(-1, 0) & ~near(0, 1) & (np.arange(im.shape[1]) % 3 != 1), :3] = RIME[2]
    from render3d import UP
    if face != 'n' and not (die and die > .5):
        for p in eyes:
            x, y = int(round(px(ox) + float(p[0]) * K - 1)), int(round(px(oy) - float(p @ UP) * K - 1))
            im[y:y + 2, x:x + 2] = (*EYES, 255)
    if face == 'n':                             # going away it looks back over its shoulder, or nobody would see it come from below
        p = (eyes[0] + eyes[1]) / 2; x, y = int(round(px(ox) + float(p[0]) * K)) - 4, int(round(px(oy) - float(p @ UP) * K)) - 1
        im[y:y + 2, x:x + 2] = (*EYES, 255); im[y:y + 2, x + 4:x + 5] = (*EYES, 255)
    if die:
        im = _crumble(im, body, die)
        heap = Model(); q = min(1, die * 1.1)
        heap.ell((0, 0, 0), (3 + 8 * q, 2 + 5 * q, .4 + 1.3 * q), 'ash', k=2, g='a'); heap.ell((2, -.5, 0), (1.5 + 3.5 * q, 1.5 + 2.5 * q, .4 + 3.4 * q), 'ash', k=3, g='a'); heap.ell((-4.5 * q, 1.5, 0), (1 + 3 * q, 1 + 2 * q, .3 + 2.2 * q), 'ash', k=3, g='a')
        heap.shade(lambda p: .55 + .9 * noise(p / 1.1, 9))
        if die < .3: heap.p = heap.p[2:]
        h_ = render(heap, W, H, ox, oy, outline=False); im[h_[..., 3] == 255] = h_[h_[..., 3] == 255]
    return im, (ox - 16, oy - 22)


def _crumble(im, body, die):
    """From the head down it turns to ash and drifts away."""
    H, W = body.shape; y, x = np.mgrid[0:H, 0:W]
    rng = np.random.default_rng(5); n = noise(np.stack([x / 4.2, y / 4.2, x * 0], -1), 44) * .7 + rng.random((H, W)) * .3
    ys = np.nonzero(body.any(1))[0]; top, end = ys.min(), px(62)
    level = 1.75 * die - .75 * (y - top) / max(end - top, 1)
    whole = (im[..., 3] == 255); grey = np.array(MAT['ash'][0], np.uint8)
    gone = whole & (n < level); edge = whole & ~gone & (n < level + .16)
    res = im.copy(); res[gone] = 0; res[edge, :3] = grey[np.clip((n[edge] * 6).astype(int), 1, len(grey) - 1)]
    sy, sx = np.nonzero(gone); pick = rng.random(len(sy)) < .16 * (1.25 - die)
    for a, b in zip(sy[pick], sx[pick]):
        r = rng.random(2); v, u = int(a + 3 + r[0] * 16 * die), int(b + (r[1] - .25) * 20 * die)
        if 0 <= v < H and 0 <= u < W and res[v, u, 3] != 255: res[v, u] = (*grey[2 + int(r[0] * 2.9) % (len(grey) - 2)], 255)
    return res


for f in 'sen':
    for i in range(8): SPRITES['shade_%s_%d' % (f, i)] = lambda f=f, i=i: shade(f, 0, i)
    for i in range(3): SPRITES['shade_still_%s_%d' % (f, i)] = lambda f=f, i=i: shade(f, i)
    for i in range(2): SPRITES['shade_wind_%s_%d' % (f, i)] = lambda f=f, i=i: shade(f, wind=(.5, 1)[i])
    for i in range(4): SPRITES['shade_slash_%s_%d' % (f, i)] = lambda f=f, i=i: shade(f, slash=(.12, .45, .72, 1)[i])
for i in range(4): SPRITES['shade_stun_%d' % i] = lambda i=i: shade('s', 0, stun=i / 4)
for i in range(5): SPRITES['shade_die_%d' % i] = lambda i=i: shade('s', 0, die=(.18, .4, .62, .84, 1)[i])


# ---------------------------------------------------------------- the sleeper: a hill of violet segments
mat('violet', ramp(11, '120c20', '38255a', '6e479a', 'a87fd0', 'ecd4f6'), 1.16, 0.2)
mat('flesh',  ramp(7, '2a1030', '8a3a78', 'd878a8', 'ffd0d8'), 1.05, 0.2)
mat('hot',    ramp(5, 'a01878', 'ff5cc0', 'ffe4f8'), 1.0, 0.0, 0.8)


def sleeper(face='s', ph=None, breath=0.0, wind=0.0, slash=None, stun=None, die=0.0):
    m = Model()
    w = 0 if ph is None else 1
    a = 2 * pi * (ph or 0) / 8
    if stun is not None: a = 2 * pi * stun
    m.push(rz(FACE[face]))
    bob = abs(cos(a)) * 1.2 * w - 12 * die
    strike = 0 if slash is None else sin(min(1, slash) * pi / 2)
    m.push(rx((-20 * wind + 14 * strike + 8 * die)) @ ry(5 * w * sin(a) + (9 * sin(a) if stun is not None else 0) + 24 * die), (0, -4 * strike, bob), (0, 6, 8))
    for i, (y, z, r, h) in enumerate(((10.5, 9.5, 7.6, 7.0), (6.2, 14.5, 10.4, 8.4), (0.8, 18.6, 12.4, 9.4), (-4.6, 19.8, 11.6, 8.6))):
        k = 1 + breath * (.05 if i in (1, 2) else .02)
        m.ell((0, y, z), (r * k, 5.8, h * k), 'violet', rx(28 - 12 * i), g='seg%d' % i)
        m.ell((0, y + 1.5, z - 1.5), (r * .9, 5.6, h * .9), 'flesh', rx(28 - 12 * i))
    for x, y, z in ((0, 5.5, 23.2), (0, 0, 28.0), (0, -5.0, 28.2)): m.ell((x, y, z), (1.6, 2.6, 2.0), 'claw')
    hd = np.array([0, -11.5, 16.2 + 2 * wind])
    m.ell(hd, (6.2, 5.0, 4.8), 'violet', g='hd')
    op = max(wind, strike, .55 if stun is not None else 0, .15 * breath)
    m.ell(hd + (0, -1.8, -2.8 - 2.6 * op), (6.6, 4.8, 2.8), 'violet', g='jw')
    m.ell(hd + (0, -2.6, -1.9 - 1.2 * op), (5.4, 4.0, 1.0 + 1.9 * op), 'flesh')
    for x in (-4.4, -1.6, 1.6, 4.4): m.cap(hd + (x, -5.4 + abs(x) * .28, -3.2 - 2.4 * op), hd + (x, -5.9 + abs(x) * .28, .4 - 1.2 * op + (abs(x) > 3)), .95, .35, 'claw')
    if die < .7 :
        for s in (-1, 1):
            m.ell(hd + (s * 3.0, -3.9, 2.0), (1.5, 1.1, 1.0), 'hot')
            m.ell(hd + (s * 5.2, -2.2, 2.6), (.9, .9, .9), 'hot')
    m.pop()
    for s in (-1, 1):
        sw = s * sin(a) * w
        foot = np.array([s * 6.8, 10 - sw * 5.5, 2.2 + max(0, s * cos(a)) * 3 * w])
        m.limb([(s * 5.5, 8.5, 9.5 + bob * .7), foot], [4.8, 3.8], 'violet', 1.5, 'lg%d' % s)
        m.ell(foot + (0, -1.8, -.4), (4.2, 5.0, 2.4), 'flesh')
        sw = -sw
        sh = np.array([s * 11.6, -3.5, 19.5 + bob])
        hand = np.array([s * 14.6, -9.5 - sw * 6.5, 4.4 + max(0, -s * cos(a)) * 3.6 * w])
        if wind: hand = hand * (1 - wind) + np.array([s * 13, -9.0, 38]) * wind
        if slash is not None:
            t = slash
            path = [np.array([s * 12, -13, 36]), np.array([s * 9, -23, 22]), np.array([s * 7.5, -22, 4.6])]
            f = min(t * 2, 1.999); i = int(f); hand = path[i] + (path[i + 1] - path[i]) * (f - i)
        if stun is not None: hand = hand + (0, 0, 5 + 3 * sin(a + s))
        if die: hand = hand * (1 - die) + np.array([s * 18, -13, 3.6]) * die
        el = ik(sh, hand, 9.4, 10.4, (s * 1.0, .35, .1))
        m.ell(sh, (5.4, 5.6, 5.4), 'violet', g='ar%d' % s)
        m.limb([sh, el], [4.8, 4.4], 'violet', 1.5, 'ar%d' % s)
        m.limb([el, hand], [4.6, 5.8], 'violet', 1.5, 'fa%d' % s)
        fw = np.array([0, -1.0, 0]) if not (wind or slash is not None) else (hand - el) / np.linalg.norm(hand - el)
        for d in (-1, 0, 1): m.cap(hand + fw * 3.6 + (d * 3.0, 0, -1.6), hand + fw * 6.6 + (d * 3.3, 0, -3.0), 1.6, .6, 'claw')
    m.pop()
    return render(m, 72, 72, 36, 50), (20, 28)


def asleep(b):
    m = Model()
    m.push(rz(-14))
    for i, (y, z, r, h) in enumerate(((10.0, 4.5, 8.0, 7.0), (5.6, 6.8, 11.2, 8.8), (.4, 8.2, 13.0, 9.8), (-5.0, 7.0, 12.0, 8.6))):
        q = 1 + b * (.075 if i in (1, 2) else .04)
        m.ell((0, y, z), (r * q, 5.6, h * q), 'violet', rx(20 - 14 * i), g='seg%d' % i)
        m.ell((0, y + 1.7, z - 1.2), (r * .92, 5.4, h * .93), 'flesh', rx(20 - 14 * i))
        m.ell((0, y - 1.2, z + h * q - .6), (1.6, 2.4, 1.8), 'claw')
    for s in (-1, 1):
        m.limb([(s * 12.0, -4.5, 5.6), (s * 12.5, -12.0, 4.2), (s * 4.2, -16.5 - s, 3.6)], [5.0, 4.6, 4.6], 'violet', 1.5, 'ar%d' % s)
        for d in (-1, 0, 1): m.cap((s * 1.6, -17 - s + d * 2.4, 3.2), (-s * 1.8, -17.6 - s + d * 2.4, 2.0), 1.4, .6, 'claw')
    m.ell((0, -12.6, 7.4 + b * .5), (6.4, 5.2, 4.4), 'violet')
    for s in (-1, 1): m.cap((s * 1.8, -16.9, 9.0 + b * .5), (s * 4.4, -15.8, 9.4 + b * .5), .5, .5, 'flesh')
    m.pop()
    return render(m, 56, 52, 28, 32), (12, 10)


for nm, fn in (('crawler', crawler), ('sleeper', sleeper)):
    for f in 'sen':
        for i in range(8): add('%s_%s_%d' % (nm, f, i), fn, f, i)
        for i in range(4): add('%s_idle_%s_%d' % (nm, f, i), fn, f, None, (0, .6, 1, .6)[i])
        for i in range(2): add('%s_wind_%s_%d' % (nm, f, i), fn, f, wind=(.55, 1)[i])
        for i in range(4): add('%s_slash_%s_%d' % (nm, f, i), fn, f, slash=(.12, .45, .72, 1)[i])
        add('%s_crouch_%s' % (nm, f), fn, f, **({'wind': .22, 'breath': -1} if nm == 'crawler' else {'die': .34, 'breath': 1}))
    for i in range(4): add('%s_stun_%d' % (nm, i), fn, 's', stun=i / 4)
    for i in range(5): add('%s_die_%d' % (nm, i), fn, 's', die=(.2, .45, .7, .9, 1)[i])
for i in range(4): add('sleep_%d' % i, asleep, (0, .55, 1, .55)[i])


# ---------------------------------------------------------------- the listener: blind. A heavy sack slung between four stilts, and one ear like a ship's horn
mat('wine',   ramp(8, '100a14', '2c1a30', '55304a', '8a5468', 'd09c98'), 1.0, 0.25)
mat('inner',  ramp(6, '4a1c26', 'a8605c', 'eab89a', 'fff0d6'), 1.2, 0.1)


def listener(face='s', ph=None, breath=0.0, turn=0.0, fan=0.0, wind=0.0, slash=None, stun=None, die=0.0, low=0.0):
    m = Model()
    w = 0 if ph is None else 1
    a = 2 * pi * (ph or 0) / 8
    m.push(rz(FACE[face]))
    reel = 0 if stun is None else sin(2 * pi * stun)
    strike = 0 if slash is None else sin(min(1, slash) * pi / 2)
    fan = max(fan, wind, 0 if slash is None else 1 - .5 * slash)
    bz = 18 + abs(cos(a)) * 1.2 * w - 10 * low - 12 * die + 1.5 * wind - 3 * strike
    by = 3 + 3 * wind - 5 * strike
    for s in (-1, 1):
        for j in (-1, 1):                       # it walks like a crane fly: one front and the other back leg together
            q = a + (pi if s * j > 0 else 0)
            foot = np.array([s * (15 + 2.5 * low), 1 + j * 11.5 - sin(q) * 4.5 * w, .9 + max(0, cos(q)) * 5 * w])
            if j < 0 and wind: foot = foot * (1 - wind) + np.array([s * 23, -13, 40]) * wind
            if j < 0 and slash is not None:     # both front stilts come down like spears
                path = [np.array([s * 23, -15, 39]), np.array([s * 16, -26, 25]), np.array([s * 7, -30, 1.5]), np.array([s * 8, -27, .9])]
                f = min(slash * 3, 2.999); i = int(f); foot = path[i] + (path[i + 1] - path[i]) * (f - i)
            if stun is not None: foot = foot + (reel * 2, 0, 2.5 * max(0, sin(2 * pi * stun + s + j)))
            if die: foot = foot * (1 - die) + np.array([s * (22 - 3 * (j > 0)), 2 + j * 12, .9]) * die
            hip = np.array([s * 5.5, by + j * 4.5, bz + 1.5])
            kn = ik(hip, foot, 14.5, 22.0, (s * .7, j * .35, 1.0 - .9 * die))
            m.limb([hip, kn], [2.5, 1.7], 'wine', 1, 'l%d%d' % (s, j)); m.limb([kn, foot], [1.6, .9], 'rubber', 1, 'k%d%d' % (s, j))
            m.ell(kn, 2.1, 'rubber')
            if not (j < 0 and (wind or slash is not None)): m.ell(foot, (2.9, 2.9, 1.0), 'rubber')        # a pad that feels the deck
    m.push(rx(5 * strike - 8 * wind) @ ry(9 * reel + 16 * die), (0, 0, 0), (0, by, bz))
    m.ell((0, by + 4.5, bz - .5), (8.2 + breath * .4, 8.0, 7.0 + breath * .4), 'wine', k=4, g='b'); m.ell((0, by - 3.5, bz + 1), (6.4, 6.0, 5.6), 'wine', k=4, g='b')
    m.shade(lambda p: np.where((np.sin(p[:, 1] * 1.9) > .72) & (p[:, 1] > by - 1) & (p[:, 2] < bz + 8), .62, 1.0))
    # the ear
    e = np.array([0, by - 5, bz + 4.5])
    m.push(rz(turn + 26 * reel) @ rx(44 - 14 * wind - 22 * strike + 14 * low + 52 * die), (0, 0, 0), e)
    L, rw, rh = 15.0, (7.4 + 6.6 * fan) * (1 - .45 * die), 11.5 + 2.6 * fan - 3 * die
    c = e + (0, 0, L + 2)
    m.cap(e, e + (0, 0, 6), 3.6, 3.4, 'wine', 2, 'ear'); m.ell(c, (rw, rh, L), 'wine', k=1.5, g='ear')
    m.box(c + (0, 0, 15), (30, 30, 15.01), 'wine', .1, k=.3, g='ear', op='cut'); m.ell(c + (0, 0, 1), (rw - 1.4, rh - 1.4, L - 3), 'wine', k=.3, g='ear', op='cut')
    def rad(p): return np.hypot((p[:, 0] - c[0]) / rw, (p[:, 1] - c[1]) / rh)
    def inside(p): return ((p[:, 0] - c[0]) / (rw - 1.0)) ** 2 + ((p[:, 1] - c[1]) / (rh - 1.0)) ** 2 + ((p[:, 2] - c[2] - 1) / (L - 2.6)) ** 2 < 1
    m.paint(inside, 'inner')
    m.shade(lambda p: np.where(inside(p), np.where(rad(p) < .30, .12, .62 + .5 * rad(p)) * np.where(np.sin(rad(p) * 21) > .45, .62, 1), np.where((p[:, 2] > e[2] + 5) & (np.sin((p[:, 2] - e[2]) * 1.7) > .5), .6, 1.0)))
    m.pop(); m.pop(); m.pop()
    return render(m, 84, 88, 36, 54), (20, 32)


for f in 'sen':
    for i in range(8): add('listener_%s_%d' % (f, i), listener, f, i, turn=(0, 5, 7, 5, 0, -5, -7, -5)[i])
    for i in range(4): add('listener_idle_%s_%d' % (f, i), listener, f, None, (0, .6, 1, .6)[i], turn=(0, 24, 4, -24)[i], fan=(.1, 0, .25, 0)[i])
    for i in range(2): add('listener_wind_%s_%d' % (f, i), listener, f, wind=(.5, 1)[i])
    for i in range(4): add('listener_slash_%s_%d' % (f, i), listener, f, slash=(.12, .45, .72, 1)[i])
    add('listener_crouch_' + f, listener, f, low=1, fan=.7)
for i in range(4): add('listener_stun_%d' % i, listener, 's', stun=i / 4)
for i in range(5): add('listener_die_%d' % i, listener, 's', die=(.2, .45, .7, .9, 1)[i])


# ---------------------------------------------------------------- the mimic: something that wears a crate as a crab wears a shell
mat('pearl',  MAT['steel'][0], 1.0, 0.0, 0.75)      # the palette is nearly full (253 colours for all sprites): old colours where they serve


def mimic(face='s', ph=None, breath=0.0, wind=0.0, slash=None, stun=None, die=0.0, out=1.0, lid=None):
    m = Model()
    w = 0 if ph is None else 1
    a = 2 * pi * (ph or 0) / 8
    m.push(rz(FACE[face]))
    reel = 0 if stun is None else sin(2 * pi * stun)
    strike = 0 if slash is None else sin(min(1, slash) * pi / 2)
    up = out * (8.5 + abs(cos(a)) * 1.4 * w + breath * .5 + 1.5 * wind) * (1 - die)
    if lid is None: lid = 15 * out + 3 * breath + 38 * wind + (34 * (1 - .6 * slash) if slash is not None else 0) + (14 + 12 * reel if stun is not None else 0) + 8 * w * abs(sin(a)) + 60 * die
    if out > 0:
        for s in (-1, 1):                       # three legs a side, folded under the box until it stands up
            for j in (-1, 0, 1):
                q = a + (pi if (j + (s > 0)) % 2 else 0)
                far = np.array([s * (18.5 - 1.5 * abs(j)), j * 10.5 - sin(q) * 4 * w, .8 + max(0, cos(q)) * 4 * w])
                foot = np.array([s * 9, j * 6, 1.0]) * (1 - out) + far * out
                if die: foot = foot * (1 - die) + np.array([s * (13 - 1.5 * abs(j)), j * 8, .8 + 1.5 * die]) * die
                if stun is not None: foot = foot + (0, 0, 2 * max(0, sin(2 * pi * stun + j * 2 + s)))
                hip = np.array([s * 8.0, j * 6.0, max(2.0, up + .8)])
                kn = ik(hip, foot, 8.0, 10.5, (s * .8, j * .25, 1.0))
                m.limb([hip, kn], [2.0, 1.7], 'rubber', .8, 'l%d%d' % (s, j)); m.limb([kn, foot], [1.7, .6], 'rubber', .8, 'l%d%d' % (s, j)); m.ell(kn, 2.1, 'rubber')
    # the box: our crate, piece by piece
    m.push(rx(6 * w - 13 * wind + 15 * strike + 5 * reel) @ ry(5 * w * sin(a) + 8 * reel - 13 * die), (0, 3 * wind - 5 * strike, up), (0, 0, 0))
    m.box((0, 0, 6), (11.4, 8.8, 6), 'door', 1.0, g='c')
    for x in (-10.4, 10.4): m.box((x, 0, 6), (1.6, 9.3, 6.3), 'steel', .5)
    m.box((0, -8.8, 3.0), (8.4, .7, 1.2), 'hazard', .2)
    m.box((0, 0, 11), (9.0, 6.9, 9), 'dark', .3, g='c', op='cut')
    if lid > 1: m.ell((0, .5, 8.2), (8.6, 6.4, 3.6), 'rubber')
    with m.push(rx(-lid), (0, 0, .4 * out), (0, 9, 11.4)):
        m.box((0, 0, 13.0), (12.0, 9.4, 1.8), 'door', .9); m.box((0, 0, 14.8), (7.0, 5.2, .7), 'steel', .4)
        m.box((0, -9.4, 11.2 + .9 * min(1, lid / 6)), (2.6, 1.2, 2.4), 'l_amber', .4); m.box((0, 0, 15.4), (5.2, .9, .5), 'l_amber', .2); m.box((0, 0, 15.4), (.9, 3.8, .5), 'l_amber', .2)
    if out > .3 and die < .6:                   # three eyes on stalks look out under the lid, as a crab's do. Never in a row: that reads as teeth
        for x, y, z, k in ((-7.4, -13.0, 14.5, 1.45), (-4.6, -11.5, 11.6, 1.0), (6.6, -13.5, 12.6, 1.2)):
            t = (out - .3) / .7 * (1 - .6 * abs(reel)); q = np.array([x * (1 + .1 * breath) + 2 * reel, -5 + (y + 5) * t, 11 + (z - 11 + 1.5 * breath * (x > 0) + 4 * wind) * t])
            m.cap((x * .8, -5, 10.8), q, 1.0, .8, 'rubber'); m.ell(q, k, 'pearl')
    elif lid > 6 and die < .6: m.ell((-6.2, -8.4, 12.2), (1.5, 1.0, .9), 'pearl')
    m.pop()
    # two arms of cable out of the gap, with hooks
    if out > .3:
        g_ = (out - .3) / .7
        for s in (-1, 1):
            z0 = up + 12
            sw = sin(a + s) * w
            rest = [np.array([s * 6.5, -7, z0]), np.array([s * 9.5, -13, z0 + 4 + breath]), np.array([s * 12, -18, z0 - 3 + sw]), np.array([s * 9.5 + 2 * breath * s, -21 - 2 * sw, z0 - 10 + 2 * sw])]
            high = [np.array([s * 7.5, -6, z0]), np.array([s * 17, -10, z0 - 2]), np.array([s * 25, -4, z0 + 14]), np.array([s * 22, -5, z0 + 32])]
            if face == 'e': high[2:] = [np.array([s * 22, -13, z0 + 17]), np.array([s * 15, -21, z0 + 19])]      # from the side they arch forward, or they are one bare stick
            pts = [p * (1 - wind) + q * wind for p, q in zip(rest, high)]
            if slash is not None:
                t = min(1, slash * 1.15)
                hit = [np.array([s * 5.5, -9, z0]), np.array([s * 9, -17, z0 + 5 - 6 * t]), np.array([s * 7.5, -25, z0 + 3 - 10 * t]), np.array([s * 2.5, -31, z0 - 2 - 11 * t])]
                pts = [p * (1 - t) + q * t for p, q in zip(high, hit)]
            if stun is not None: pts = [p + (3 * reel * k, 0, -2 * k + 2 * cos(2 * pi * stun + s) * k) for k, p in enumerate(pts)]
            if die: pts = [p * (1 - die) + q * die for p, q in zip(pts, [np.array([s * 6.5, -8, 10]), np.array([s * 9, -13, 3]), np.array([s * 14, -17, 1.4]), np.array([s * 9, -22 - s, 1.4])])]
            pts = [pts[0] + (p - pts[0]) * g_ for p in pts]
            fine = [(1 - t) ** 3 * pts[0] + 3 * t * (1 - t) ** 2 * pts[1] + 3 * t * t * (1 - t) * pts[2] + t ** 3 * pts[3] for t in np.linspace(0, 1, 8)]
            m.limb(fine, [2.0, 1.9, 1.8, 1.7, 1.6, 1.5, 1.4, 1.4], 'rubber', .8, 'arm%d' % s)
            d = fine[-1] - fine[-2]; d = d / max(np.linalg.norm(d), 1e-6)
            for x in (-1, 1): m.limb([fine[-1], fine[-1] + d * 2.6 + (x * 2.6, 0, 0), fine[-1] + d * 6 + (x * .9, 0, 0)], [1.3, 1.1, .4], 'claw', .5, 'h%d%d' % (s, x))
    m.pop()
    if not out: return prop(m)                  # on the crate's own grid, so that nothing but the lid moves
    return render(m, 88, 92, 38, 62), (22, 40)


def mimic_shut(i):                              # 0 is the crate itself. Then the lid lifts by a hair, and something looks out
    return mimic(out=0, lid=(0, 3.5, 7.5, 3.5)[i]) if i else crate(False)


for i in range(4): add('mimic_shut_%d' % i, mimic_shut, i)
for i in range(5): add('mimic_open_%d' % i, mimic, out=(.15, .4, .65, .85, 1)[i], lid=(10, 22, 34, 28, 18)[i])
for f in 'sen':
    for i in range(8): add('mimic_%s_%d' % (f, i), mimic, f, i)
    for i in range(4): add('mimic_idle_%s_%d' % (f, i), mimic, f, None, (0, .6, 1, .6)[i])
    for i in range(2): add('mimic_wind_%s_%d' % (f, i), mimic, f, wind=(.5, 1)[i])
    for i in range(4): add('mimic_slash_%s_%d' % (f, i), mimic, f, slash=(.12, .45, .72, 1)[i])
    add('mimic_crouch_' + f, mimic, f, out=.32, lid=12)
for i in range(4): add('mimic_stun_%d' % i, mimic, 's', stun=i / 4)
for i in range(5): add('mimic_die_%d' % i, mimic, 's', die=(.2, .45, .7, .9, 1)[i])


# ================================================================ the ship

mat('deck',   ramp(9, '090c12', '151b25', '222b38', '36424f'), 1.0, 0.0)
mat('wall',   ramp(10, '0b0f18', '1d2737', '36475d', '587090', '93b0c4'), 1.5, 0.15)
mat('dark',   ramp(4, '05070b', '161c26', '2c3644'), 0.9, 0.1)
mat('door',   ramp(10, '101722', '34506a', '6f94ac', 'b4d0d8', 'f4fbf8'), 1.35, 0.35)
mat('cargo',  ramp(7, '1f1410', '5f4128', 'a87a48', 'dcb478', 'fae6b4'), 1.15, 0.05)
mat('red',    ramp(9, '22080c', '741818', 'cc3a2a', 'ff7a58', 'ffd0b4'), 1.2, 0.45)
mat('white',  ramp(8, '1c222c', '6c7a86', 'b4c0c4', 'e4ebe6', 'ffffff'), .98, 0.25)
mat('olive',  ramp(7, '11160f', '3a4630', '6d7f50', 'a9b878', 'dfe6b0'), 1.15, 0.15)
mat('copper', ramp(8, '1c0e0c', '6a3420', 'b86a3c', 'eca868', 'ffe6b8'), 1.15, 0.5)
mat('iron',   ramp(8, '0c1017', '28313b', '4c5863', '76838d'), 1.15, 0.3)
mat('moss',   ramp(6, '0e120f', '2a312a', '49524a', '6c7668'), 1.15, 0.1)
mat('l_red',  ramp(4, 'a81410', 'ff4838', 'ffd8c0'), 1.0, 0.0, 0.8)
mat('l_green', ramp(4, '107838', '4cf07c', 'e0ffe4'), 1.0, 0.0, 0.8)
mat('l_blue', ramp(6, '103c98', '3c98ff', 'a8e4ff', 'ffffff'), 1.0, 0.0, 0.8)
mat('l_amber', ramp(4, 'a05808', 'ffb030', 'fff0c0'), 1.0, 0.0, 0.8)
mat('screen', ramp(5, '06281e', '0c6448', '3ce89c', 'd8ffe8'), 1.0, 0.0, 0.3)
mat('text',   ramp(3, '3ce89c', 'd8ffe8'), 1.0, 0.0, 0.8)
mat('core',   ramp(7, '0c5c78', '28c0d8', '9cf8f0', 'ffffff'), 1.0, 0.0, 0.8)
mat('stain',  ramp(4, '200a0e', '481018', '7c1a20', 'b03030'), 1.6, 0.35)


def tile(m, edges=True, light=1.0): return render(m, 32, 32, 16, 16, ground=False, outline=False, full=True, edges=edges, light=light)
def prop(m, w=44, h=52, oy=36, zoom=1.0): return render(m, w, h, w // 2, oy, zoom=zoom), (w // 2 - 16, oy - 22)
def flat(m, ss=5): return render(m, 32, 32, 16, 16, ground=False, ss=ss)
def icon(m, zoom=1.0): return render(m, 32, 32, 16, 16, ground=False, ss=6, zoom=zoom)


# ---------------------------------------------------------------- floors: calm, dark, a few details

def floor(k):
    m = Model()
    m.box((0, 0, -4), (60, 60, 4), 'deck', 0)
    def f(p):
        x, v = p[:, 0], p[:, 1] * SP
        s = np.full(len(p), 0.62)
        s = np.where((x > 15) | (v < -15), .30, s)                      # the seam
        s = np.where(((x < -15) | (v > 15)) & ~((x > 15) | (v < -15)), .80, s)
        if k == 0:
            for a in (-12, 12):
                for b in (-12, 12): s = np.where(np.hypot(x - a, v - b) < 1.1, .88, s)
        if k == 1:                              # a grating
            in_ = (np.abs(x) < 11.5) & (np.abs(v) < 9.5)
            s = np.where(in_, np.where(((v + 9) % 4.5 < 2.6) & (np.abs(x) > 1), .12, .70), s)
        if k == 2:                              # two plates
            s = np.where(np.abs(v - 1) < .6, .32, s); s = np.where(np.abs(v + .4) < .5, .80, s)
            for a in (-12, 12):
                for b in (-12, 12): s = np.where(np.hypot(x - a, v - b) < 1.1, .88, s)
        if k == 3:                              # worn: scratches and a patch
            s = np.where((np.abs(x + v * .6 - 4) < .6) & (np.abs(v) < 8), .80, s)
            s = np.where((np.abs(x + v * .5 + 6) < .5) & (np.abs(v + 3) < 5), .78, s)
            s = np.where((np.abs(x - 5) < 6) & (np.abs(v + 6) < 5) & ~((np.abs(x - 5) < 5) & (np.abs(v + 6) < 4)), .46, s)
        return s / .82
    m.shade(f)
    return tile(m, False)


WH, WF = 34.0, -16 / SP                         # how high the far wall stands, and where its face is
WT = (16 - WH * CP) / SP


def wall_light(p):                              # the top stays as dark as the other walls, the face catches the light
    return np.where(p[:, 2] > WH - .2, np.where(p[:, 1] < WF + 3.5, .62, .34), 1.0)


def wall_block(m):
    m.box((0, WF + 30, WH / 2 - 1), (40, 30, WH / 2 + 1), 'wall', .8, g='w')
    m.box((0, WF + 2, WH - 1.6), (40, 3.2, 1.9), 'wall', .8)            # a lip along the top
    m.box((0, WF + 1, 1.6), (40, 2.2, 1.9), 'dark', .6)                 # and a kick board
    m.shade(wall_light)


def wall_face(k):
    m = Model()
    wall_block(m)
    if k == 0:                                  # framed panels
        m.box((0, WF, 17), (12.4, 1.2, 11), 'wall', .8)
        m.shade(lambda p: np.where((np.abs(np.abs(p[:, 0]) - 15.4) < .8) & (p[:, 1] < WF + 1), .45, 1.0))
        for x in (-10, 10):
            for z in (9, 25): m.ell((x, WF - 1.2, z), 1.0, 'steel')
    if k == 1:                                  # pipes
        for z, r, c in ((24, 2.8, 'copper'), (16.6, 2.0, 'steel'), (11, 2.4, 'wall')):
            m.cyl((0, WF - 2.0, z), r, 40, c, .2, ry(90))
        for x in (-9, 9): m.box((x, WF - 2.6, 17.5), (1.6, 3.4, 11), 'wall', .5)
    if k == 2:                                  # a locker-like vent panel with a tell-tale
        m.box((-2, WF, 17), (11.0, 1.4, 10), 'steel', .8)
        m.shade(lambda p: np.where((np.abs(p[:, 0] + 2) < 8.6) & (np.abs(p[:, 2] - 17) < 7) & (np.sin(p[:, 2] * 1.75) > .1) & (p[:, 1] < WF), .35, 1.0))
        m.box((13, WF - .6, 22), (1.3, 1.2, 1.3), 'l_red', .3)
        m.box((13, WF - .6, 16), (1.3, 1.0, 1.8), 'dark', .3)
    return tile(m)


def wall_top():
    m = Model()
    m.box((0, 0, -4), (60, 60, 4), 'wall', 0)
    def f(p):
        x, v = p[:, 0], p[:, 1] * SP
        s = np.full(len(p), .40)
        s = np.where((np.abs(x) > 15) | (np.abs(v) > 15), .27, s)
        s = np.where((np.abs(np.abs(x) - 14.4) < .6) & (np.abs(v) < 14.9) | (np.abs(np.abs(v) - 14.4) < .6) & (np.abs(x) < 14.9), .47, s)
        return s / 1.18
    m.shade(f)
    return tile(m, False)


for i in range(4): add('floor_%d' % i, floor, i)
for i in range(3): add('wall_face_%d' % i, wall_face, i)
add('wall_top', wall_top)


# ---------------------------------------------------------------- doors

LAMP = {'open': 'l_green', 'shut': 'white', 'locked': 'l_amber', 'jammed': 'l_amber', 'sealed': 'l_red', 'bolted': 'l_blue', 'broken': 'dark'}


def door_front(kind, slide=0.0):
    m = Model()
    for s in (-1, 1):
        m.box((s * 14.6, WF + 14, WH / 2 - 1), (2.6, 16, WH / 2 + 1), 'wall', .8)
        m.box((s * 13.2, WF - .4, 14), (1.5, 1.4, 14), 'steel', .5)
    m.box((0, WF + 14, WH - 3), (18, 16, 4), 'wall', .8)
    m.box((0, WF - .8, WH - 5.2), (12.5, 1.6, 2.0), 'steel', .5)
    m.box((0, WF - 2.4, WH - 5.2), (5.0, 1.0, 1.1), LAMP[kind], .3)
    m.box((0, WF + 26, 14), (16, 10, 20), 'dark', 0)                    # the dark beyond
    m.box((0, WF, -3), (16, 30, 3), 'deck', 0)
    m.box((0, WF + 1, .2), (12, 1.6, .5), 'hazard', .2)
    bent = {'broken': 1, 'jammed': .35}.get(kind, 0)
    m.shade(wall_light)
    m.shade(lambda p: np.where((p[:, 1] < WF + 5) & (p[:, 2] < 29) & (np.abs(p[:, 0]) < 12), 1.55, 1.0))
    for s in (-1, 1):
        off = 5.6 + slide * 10.8 + (3.2 if kind == 'jammed' else 0)
        if kind == 'broken': off = 8.8
        with m.push(ry(s * 13 * bent + (4 if kind == 'jammed' else 0)) @ rz(-s * 34 * bent), (0, -1.5 * bent, 0), (s * off, WF + 3, 0)):
            m.box((s * off, WF + 3.0, 13.5), (5.6, 1.7, 14.5 if kind != 'broken' else 11.5), 'door', .7)
            m.box((s * off, WF + 1.4, 17.5), (3.2, .8, 6.0), 'dark' if kind == 'broken' else 'steel', .5)
            m.box((s * off, WF + 1.4, 6.0), (4.4, .7, 1.6), 'hazard', .4)
    y = WF - .4
    if kind == 'locked':                        # a plate with a keyhole across both leaves
        m.box((0, y, 15.5), (6.2, 1.6, 6.4), 'hazard', 1.2)
        m.cyl((0, y - 1.7, 17.4), 2.1, .5, 'dark', .1, rx(90)); m.box((0, y - 1.7, 14), (1.0, .5, 2.8), 'dark', .1)
    if kind == 'sealed':                        # welded over, red
        for r in (-1, 1): m.box((0, y - .4 - (r > 0), 15), (15.0, 1.1, 2.1), 'red', .4, ry(r * 42))
        m.ell((0, y - 2, 15), 2.4, 'steel')
    if kind == 'bolted':
        for z in (9, 20):
            m.box((0, y - .4, z), (12.0, 1.3, 2.5), 'steel', .8); m.box((0, y - 1.7, z), (9.0, .6, 1.1), 'l_blue', .3)
    if kind == 'jammed':
        m.box((1, y - 3, 6), (7.5, 1.4, 1.6), 'cargo', .5, ry(-28)); m.ell((-3, y - 1, 1.5), 2.2, 'steel')
    if kind == 'broken':
        m.box((-4, WF - 2, 1), (3.0, 3.0, 1.0), 'door', .4, rz(30) @ ry(12)); m.box((5, WF - 1, .8), (2.0, 1.6, .9), 'steel', .3, rz(-20))
    return tile(m)


def door_side(kind, slide=0.0):
    """In a wall that runs away from the viewer: a cut through it, seen from above. The deck is 17 below the wall's top."""
    m = Model()
    D = -17.0
    m.box((0, 0, D - 3), (60, 60, 3), 'deck', 0)
    lamp = LAMP[kind]
    N, S = 20.9, -20.9
    m.box((0, N + 6.0, D / 2 - .5), (17, 11.5, -D / 2 + .5), 'wall', .6)
    m.box((0, S - 6.6, D / 2 - .5), (17, 11.5, -D / 2 + .5), 'wall', .6)
    m.box((0, 13.6, D / 2), (14.4, 1.6, -D / 2 + 1), 'steel', .5)
    m.box((0, 12.0, -5), (6, .8, 1.3), lamp, .3)
    m.box((0, -16, -.4), (14.4, 1.8, 1.2), 'steel', .5)
    m.box((0, -16, .9), (5, 1.0, .5), lamp, .2)
    m.shade(lambda p: np.where((p[:, 2] < D + 1), .8, np.where((p[:, 2] > -1.4) & (np.abs(p[:, 1] + .6) > 17.4), .42, 1.0)))
    bent = {'broken': 1, 'jammed': .4}.get(kind, 0)
    lo, hi = -14.5, 12.5
    mid = (lo + hi) / 2
    for s in (-1, 1):
        half = (hi - lo) / 4
        off = half + slide * half * 2.05 + (2.6 if kind == 'jammed' else 0) + (3.4 if kind == 'broken' else 0)
        with m.push(rz(s * 26 * bent) @ rx(s * 8 * bent), (0, 0, -3 * bent), (0, mid + s * off, 0)):
            m.box((0, mid + s * off, -9), (4.6, half, 8.4), 'door', .7)
            m.box((0, mid + s * off, -.6), (2.2, half - 1.6, .7), 'steel' if kind != 'broken' else 'dark', .3)
            m.box((0, mid + s * (off - half + 1.6), -.4), (4.6, 1.0, .6), 'hazard', .2)
    if kind == 'locked':
        m.box((0, mid, .4), (6.6, 6.6, 1.2), 'hazard', 1.0)
        m.cyl((0, mid + 1.6, 1.6), 2.1, .5, 'dark', .1); m.box((0, mid - 2, 1.6), (1.0, 2.9, .5), 'dark', .1)
    if kind == 'sealed':
        for r in (-1, 1): m.box((0, mid, .8 + (r > 0) * .8), (13.5, 2.0, 1.0), 'red', .4, rz(r * 42))
        m.ell((0, mid, 2), 2.4, 'steel')
    if kind == 'bolted':
        for y in (-6.5, 4.5):
            m.box((0, y, .4), (11.0, 2.6, 1.3), 'steel', .8); m.box((0, y, 1.8), (8.0, 1.2, .5), 'l_blue', .2)
    if kind == 'jammed': m.box((1, mid, -1), (8.5, 1.6, 1.4), 'cargo', .5, rz(28))
    if kind == 'broken':
        m.box((8, -4, D + 2), (3, 3, 1), 'door', .4, rz(30) @ ry(20)); m.box((-9, 4, D + 1), (2, 2, .9), 'steel', .3, rz(10))
    return tile(m)


def door_near(kind, slide=0.0):
    """In the wall nearest to the viewer: cut through at its top, so the deck shows on both sides of the leaves."""
    m = Model()
    T = 17.0                                    # the cut is this deep
    yv = lambda v: (v - T * CP) / SP            # where the top's plane meets picture row v
    m.box((0, 0, -3), (60, 60, 3), 'deck', 0)
    for s in (-1, 1):
        m.box((s * 21.6, yv(0), T / 2), (8.4, 60, T / 2), 'wall', .6)
        m.box((s * 12.6, yv(0), T / 2 + .3), (1.3, 13 / SP, T / 2 + .3), 'steel', .5)
        m.box((s * 14.4, yv(1), T + .7), (1.2, 4.2, .7), LAMP[kind], .2)
    m.shade(lambda p: np.where((p[:, 2] > T - .3) & (np.abs(p[:, 0]) > 13.9) & ((np.abs(p[:, 0]) > 15.9) | (np.abs(p[:, 1] - yv(1)) > 4.4)), .42, np.where(p[:, 2] < .4, .85, 1.0)))
    m.box((0, yv(3), .2), (12, 2.4, .5), 'hazard', .2)
    bent = {'broken': 1, 'jammed': .35}.get(kind, 0)
    yl = yv(4)
    for s in (-1, 1):
        off = 5.6 + slide * 10.6 + (3.0 if kind == 'jammed' else 0) + (3.4 if kind == 'broken' else 0)
        with m.push(ry(s * 13 * bent) @ rz(-s * 34 * bent), (0, -1.5 * bent, 0), (s * off, yl, 0)):
            m.box((s * off, yl, 8.4), (5.6, 3.2, 8.4), 'door', .7); m.box((s * off, yl, 17.0), (4.2, 1.6, .6), 'dark' if kind == 'broken' else 'steel', .3)
            m.box((s * off, yl - 3.3, 4.6), (4.6, .6, 1.8), 'hazard', .4)
    m.shade(lambda p: np.where((np.abs(p[:, 1] - yl) < 7) & (np.abs(p[:, 0]) < 11.3) & (p[:, 2] > 1) & (p[:, 2] < 16.6), 1.4, 1.0))
    y = yl - 3.6
    if kind == 'locked':
        m.box((0, yl - 1, 14.6), (6.4, 4.6, 4.6), 'hazard', 1.0); m.cyl((0, y - 2.2, 15.4), 2.0, .5, 'dark', .1, rx(90)); m.box((0, y - 2.2, 12.6), (.9, .5, 2.2), 'dark', .1)
    if kind == 'sealed':
        for r in (-1, 1): m.box((0, y - .6, 9.5), (13.4, 1.2, 1.9), 'red', .4, ry(r * 33))
        m.ell((0, y - 2, 9.5), 2.2, 'steel')
    if kind == 'bolted':
        for z in (5.6, 13):
            m.box((0, y - .4, z), (12.0, 1.3, 2.3), 'steel', .8); m.box((0, y - 1.8, z), (9.0, .6, 1.0), 'l_blue', .3)
    if kind == 'jammed': m.box((1, y - 1, 5), (7.5, 1.4, 1.6), 'cargo', .5, ry(-26))
    if kind == 'broken': m.box((-3, yl - 7, 1), (3.0, 3.0, 1.0), 'door', .4, rz(30) @ ry(12)); m.box((5, yl - 5, .8), (2.0, 1.6, .9), 'steel', .3, rz(-20))
    return tile(m)


mat('gleam', MAT['l_blue'][0][3:], 1.0, 0, .9)             # what shines through a crack; colours of another


def _split(u, v):                               # how far a point is from a crack that runs up v, with three branches
    lines = (((-4, -4), (2, 5), (-2.5, 12), (4, 19), (-.5, 26), (3, 38)), ((2, 5), (8, 9), (13, 8)), ((-2.5, 12), (-9, 15), (-12, 22)), ((4, 19), (10, 25)))
    d = np.full(len(u), 99.0)
    for l in lines:
        for (a, b), (c, e) in zip(l, l[1:]):
            t = np.clip(((u - a) * (c - a) + (v - b) * (e - b)) / ((c - a) ** 2 + (e - b) ** 2), 0, 1)
            d = np.minimum(d, np.hypot(u - a - t * (c - a), v - b - t * (e - b)) + (.55 if l is not lines[0] else 0))
    return d


def weak_wall(side):
    """Outer wall with a crack through it and light behind: something strong enough could open this. side: far, side or near."""
    m = Model()
    if side == 'far':
        m.box((0, WF + 14, WH / 2 - 1), (30, 14, WH / 2 + 1), 'wall', .8); m.box((0, WF, -3), (16, 30, 3), 'deck', 0)
        at = lambda p: _split(p[:, 0], np.where(p[:, 2] > WH - .5, WH + (p[:, 1] - WF) * .6, p[:, 2]))
        for x, z, a in ((-8, 24, 9), (9, 15, -12), (-7, 7, -8)): m.box((x, WF - .7, z), (4.6, .9, 4.2), 'wall', .5, ry(a) @ rz(a))     # plates that have sprung
        rub = lambda x, y: (x, WF - 3 - y, 1.0)
        m.shade(wall_light)
    elif side == 'side':
        D = -17.0
        m.box((0, 0, D / 2 - .5), (17, 60, -D / 2 + .5), 'wall', .6)
        at = lambda p: _split(p[:, 1] * .9, p[:, 0] + 17)
        for x, y, a in ((-7, 9, 14), (8, -8, -10)): m.box((x, y, .4), (5, 4.4, .8), 'wall', .5, rz(a) @ rx(5))
        rub = None
        m.shade(lambda p: np.where(p[:, 2] > -1.2, .52, 1.0))
    else:
        T = 17.0
        m.box((0, (0 - T * CP) / SP, T / 2), (60, 60 + 14 / SP - 8, T / 2), 'wall', .6)
        m.p[-1].c = m.p[-1].c + np.array([0, -60 + 12, 0], np.float32)
        at = lambda p: _split(p[:, 0], (p[:, 1] - p[:, 1].max()) * .8 + 22 + p[:, 2] * .7)
        rub = lambda x, y: (x, 14 + y, .8)
        m.box((0, 0, -3), (60, 60, 3), 'deck', 0)
        m.shade(lambda p: np.where(p[:, 2] > T - .4, .5, 1.0))
    if rub:
        for i, (x, y) in enumerate(((-6, 0), (-1, 2), (4, .6), (8, 2.4), (-10, 2))): m.ell(rub(x, y), (1.8 + i % 2, 1.5, 1.4), 'wall' if i % 2 else 'steel')
    solid_ = lambda p: p[:, 2] > (-17 if side == 'side' else 1.6)
    wide = lambda p: 1.25 + 1.5 * (noise(p / 3.1, 12) - .5)                # it gapes here and closes there
    m.paint(lambda p: solid_(p) & (at(p) < wide(p) + .75), 'dark')
    m.paint(lambda p: solid_(p) & (at(p) < wide(p) - .62), 'blue_')
    m.paint(lambda p: solid_(p) & (at(p) < wide(p) - 1.05), 'gleam')
    m.shade(lambda p: 1 + .5 * np.clip(1 - np.abs(at(p) - 2.6) / 1.2, 0, 1) * (at(p) > 1.9))          # its lips catch the light
    return tile(m)


for nm, k in (('door_weak', 'far'), ('door_side_weak', 'side'), ('door_near_weak', 'near')): add(nm, weak_wall, k)


def fuse(out):
    """A round-shouldered cabinet with a glass fuse as thick as an arm. Nothing like a breaker: no handle, no red. out: pulled."""
    m = Model()
    m.cap((0, 2.5, 1), (0, 2.5, 22), 8.8, 7.6, 'door'); m.cyl((0, 2.5, 1.2), 10.4, 1.4, 'steel', .6)
    m.box((0, -6, 15), (6.4, 4.6, 11.6), 'dark', 1.6, g='c')
    for z in (5.4, 25): m.cyl((0, -6.6, z), 5.6, 1.7, 'steel', .5)
    if not out:
        m.cyl((0, -8.4, 15.2), 5.2, 8.6, 'l_blue', 1.2)
        for z in (7.4, 23): m.cyl((0, -8.4, z), 5.6, 1.5, 'steel', .4)
        m.box((0, -13.7, 15.2), (1.0, .5, 6), 'gleam', .2)
    else:
        for z in (8, 22.4): m.box((-2.6, -9.4, z), (.9, 2.2, 1.6), 'copper', .3, rz(16)); m.box((2.6, -9.4, z), (.9, 2.2, 1.6), 'copper', .3, rz(-16))
        with m.push(rz(24), (0, 0, 0), (0, 0, 0)): m.cyl((9, -11, 2.4), 2.4, 6.4, 'dark', .8, ry(90)); m.cyl((3.8, -11, 2.4), 2.7, 1.2, 'white', .3, ry(90)); m.cyl((14.2, -11, 2.4), 2.7, 1.2, 'white', .3, ry(90))
    m.ell((0, -3.4, 30), (2.6, 2, 1.4), 'gleam' if not out else 'dark')
    return prop(m)


def gangway(way):
    """What is left of the deck across a gap: it sags, and one plank has gone. way 0: from top to bottom, 1: from left to right."""
    m = Model()
    if way: m.push(rz(90))
    L = 16 / SP if not way else 16
    sag = lambda v: -3.4 * (1 - (v / L) ** 2)
    for s in (-1, 1):
        q = [(s * 8.6, v * L, sag(v * L) - .5) for v in np.linspace(-1.06, 1.06, 9)]
        m.limb(q, [1.5] * 9, 'steel', .4, 'r%d' % s)
    for i, v in enumerate(np.linspace(-.9, .9, 7)):
        if i == 4: m.box((-5.6, v * L, sag(v * L)), (3.4, 1.9, .7), 'iron', .3, rz(16) @ ry(14)); continue
        m.box((.5 * (-1) ** i, v * L, sag(v * L) + .3), (9.6, L / 7 - .5, .8), 'iron' if i % 3 else 'copper', .3, rz((-1) ** i * 3) @ ry((-1) ** i * 4))
    if way: m.pop()
    return flat(m)


def plug():
    """A box let into the gap: its top, level with the deck, and black all round."""
    m = Model()
    m.box((0, 1, -7.2), (12.6, 14.0, 5), 'cargo', .8)
    for s in (-1, 1): m.box((s * 10.8, 1, -2), (1.9, 14.0, .8), 'copper', .3); m.box((0, 1 + s * 12.2, -2), (12.6, 1.9, .8), 'copper', .3)
    m.shade(lambda p: np.where((np.abs(np.abs(p[:, 1]) - 4) < .6) & (np.abs(p[:, 0]) < 9), .3, .56))
    return flat(m)


for i in range(2): add('fuse_%d' % i, fuse, i); add('gangway_%d' % i, gangway, i)
add('plug', plug)


for nm, fn in (('door', door_front), ('door_side', door_side), ('door_near', door_near)):
    for i in range(7): add('%s_slide_%d' % (nm, i), fn, 'shut' if i < 5 else 'open', i / 6)
    for k in ('locked', 'jammed', 'sealed', 'bolted', 'broken'): add('%s_%s' % (nm, k), fn, k)


def airlock(f):
    m = Model()
    m.box((0, 0, -6), (40, 40, 6), 'wall', 0)
    m.shade(lambda p: np.where((p[:, 2] < .2) & (np.hypot(p[:, 0], p[:, 1] * SP) > 14), .45, 1.0))
    q = np.diag([1, 1 / SP, 1]).astype(np.float32)
    for i in range(8):                          # clamps round a hatch
        t = i * pi / 4 + pi / 8
        m.box((13.6 * cos(t), 13.6 * sin(t) / SP, .6), (2.2, 2.0, 1.6), 'steel', .4, rz(math.degrees(t)))
    m.ell((0, 0, 0), (13.4, 13.4 / SP, 2.4), 'hazard'); m.ell((0, 0, .6), (11.6, 11.6 / SP, 2.6), 'door'); m.ell((0, 0, 2.2), (7.4, 7.4 / SP, 1.8), 'steel')
    for i in range(3):
        t = i * pi / 3 + .3
        m.cap((-7 * cos(t), -7 * sin(t) / SP, 4.4), (7 * cos(t), 7 * sin(t) / SP, 4.4), .9, .9, 'white')
    m.ell((0, 0, 4.8), (3.0, 3.0 / SP, 1.4), ('l_green', 'text')[0] if f else 'olive')
    for x in (-13, 13): m.ell((x, 15.5, .4), (1.7, 1.9, 1.4), 'l_green' if f else 'olive')
    return tile(m)


for i in range(2): add('airlock_%d' % i, airlock, i)


# ---------------------------------------------------------------- things you use

def crate(opened):
    m = Model()
    m.box((0, 0, 6), (11.4, 8.8, 6), 'door', 1.0, g='c')
    for x in (-10.4, 10.4): m.box((x, 0, 6), (1.6, 9.3, 6.3), 'steel', .5)
    m.box((0, -8.8, 3.0), (8.4, .7, 1.2), 'hazard', .2)
    if opened:
        m.box((0, 0, 11), (9.0, 6.6, 9), 'dark', .3, g='c', op='cut')
        m.box((0, 0, 3.4), (9.2, 6.8, .5), 'dark', .1)
        with m.push(rx(-64), (0, 9, 12), (0, 0, 0)): m.box((0, 7, 1), (11.4, 7.6, 1.2), 'door', .6); m.box((0, 7, -.2), (8.6, 5.6, .6), 'dark', .3)
    else:
        m.box((0, 0, 13.0), (12.0, 9.4, 1.8), 'door', .9); m.box((0, 0, 14.8), (7.0, 5.2, .7), 'steel', .4)
        m.box((0, -9.4, 11.2), (2.6, 1.2, 2.4), 'l_amber', .4); m.box((0, 0, 15.4), (5.2, .9, .5), 'l_amber', .2); m.box((0, 0, 15.4), (.9, 3.8, .5), 'l_amber', .2)
    return prop(m)


def box_():
    m = Model()
    m.box((0, 0, 9), (11.4, 10.0, 9), 'cargo', .9)
    for x in (-9.6, 9.6):
        for y in (-8.2, 8.2): m.box((x, y, 9), (1.9, 1.9, 9.6), 'copper', .4)
    for z in (1.6, 16.6): m.box((0, -9.4, z), (11, .9, 1.7), 'copper', .3)
    m.box((0, -9.5, 9), (11.4, .8, 1.4), 'copper', .3, ry(36))
    for y in (-8.4, 8.4): m.box((0, y, 18.2), (9, 1.3, .7), 'copper', .3)
    m.shade(lambda p: np.where((p[:, 2] > 17) & (np.abs(p[:, 0]) < 8) & (np.abs(np.abs(p[:, 1]) - 2.6) < .55), .5, 1.0))
    return prop(m)


def barrel():
    m = Model()
    m.cyl((0, 0, 11), 9.4, 11, 'red', 1.2)
    for z in (2.2, 19.6): m.cyl((0, 0, z), 10.0, 1.1, 'red', .5)
    m.cyl((0, 0, 10.6), 9.7, 5.6, 'hazard', .3)
    q = -9.6                                    # a flame on the band
    m.cap((0, q, 7.4), (0, q, 9.6), 3.4, 2.4, 'dark', .5, 'fl'); m.cap((0, q, 9.6), (1.2, q + .3, 14.6), 2.6, .7, 'dark', .5, 'fl'); m.cap((-1.8, q + .2, 8.6), (-3.2, q + .7, 12.4), 1.6, .6, 'dark', .5, 'fl')
    m.cyl((0, 0, 21.8), 8.0, .7, 'red', .2); m.cyl((0, 0, 22.4), 6.6, .4, 'dark', .1); m.ell((0, 0, 22.8), (3.4, 3.4, 1.4), 'l_amber')
    return prop(m)


def locker(ajar):
    m = Model()
    m.box((0, 2, 17), (9.6, 7.0, 17), 'white', .9, g='l')
    if ajar:
        m.box((0, -5, 17), (7.6, 8, 14.6), 'dark', .3, g='l', op='cut'); m.box((0, 3, 17), (8, .6, 15), 'dark', .1)
        with m.push(rz(-62), (0, 0, 0), (-9, -5, 0)): m.box((0, -5.6, 17), (8.6, .9, 15.6), 'white', .5)
    else:
        m.box((0, -5.2, 17), (8.2, .9, 15.2), 'white', .5)
        for z in (24, 27, 30): m.box((0, -6.2, z), (5.0, .5, .8), 'dark', .1)
        m.box((5.4, -6.6, 15), (1.0, 1.0, 3.0), 'steel', .3); m.box((-1, -6.2, 8), (4.6, .4, 2.2), 'visor', .2)
    return prop(m)


def terminal(f):
    m = Model()
    m.box((0, 2, 6), (11.4, 7.4, 6), 'steel', 1.0); m.box((0, -3.6, 11.2), (11.8, 5.0, 1.4), 'steel', .6, rx(16))
    m.box((0, -4.2, 12.6), (9.0, 2.8, .7), 'dark', .2, rx(16))
    for i in range(6): m.box((-6.6 + i * 2.7, -4.4, 13.3), (.8, .9, .5), ('l_amber', 'white', 'white', 'l_red', 'white', 'white')[i], .1)
    with m.push(rx(-16), (0, 0, 0), (0, 4, 14)):
        m.box((0, 5, 22), (12.4, 2.0, 9.4), 'steel', 1.2); m.box((0, 2.9, 22), (10.6, .6, 7.6), 'screen', .5)
        lines = ((8, 3, 6, 9), (4, 8, 3, 6), (9, 5, 8, 2), (6, 9, 4, 7))[f]
        for i, n in enumerate(lines): m.box((-9 + n * .95, 2.1, 27 - i * 3.4), (n * .95, .4, .75), 'text', .1)
    m.cyl((9, 6, 32), .5, 3, 'steel', .1); m.ell((9, 6, 35), 1.1, 'l_red' if f & 1 else 'red')
    return prop(m)


def vent():
    m = Model()
    m.box((0, 0, .2), (13.4, 13.4 / SP, 1.0), 'steel', .7, g='v'); m.box((0, 0, 2), (10.6, 10.4 / SP, 4), 'dark', .2, g='v', op='cut')
    m.box((0, 0, -3), (12, 14, 1), 'dark', 0)
    for i in range(4): m.box((0, (-7.6 + i * 5.1) / SP, .3), (10.8, 1.7, .8), 'steel', .3, rx(24))
    for x in (-12, 12):
        for y in (-15.4, 15.4): m.ell((x, y, 1.2), 1.0, 'white')
    return flat(m)


def machine(k, f):
    m = Model()
    on = f & 1
    if k == 0:                                  # a generator with a turning fan
        m.box((0, 1, 9), (13.0, 9.0, 9), 'moss', 1.2); m.cyl((0, 0, 18.6), 8.4, 1.4, 'iron', .5); m.cyl((0, 0, 19.6), 7.0, .8, 'dark', .1)
        for i in range(4): m.box((0, 0, 20.4), (6.8, 1.3, .5), 'iron', .2, rz(45 * i / 2 + f * 22.5) @ rx(20)) if i % 2 == 0 else None
        m.box((0, 0, 20.4), (6.8, 1.3, .5), 'iron', .2, rz(90 + f * 22.5) @ rx(20)); m.cyl((0, 0, 21), 1.8, .8, 'moss', .3)
        for x in (-8, -3, 2): m.box((x, -8.4, 7), (1.2, .8, 4.6), 'dark', .2)
        m.box((8.6, -8.4, 10), (1.5, .8, 1.5), 'l_green' if on else 'dark', .3)
    if k == 1:                                  # a pressure tank
        m.cyl((-2.6, 1, 13), 9.6, 13, 'iron', 5.0); m.cyl((-2.6, 1, 8), 10.0, .8, 'iron', .2); m.cyl((-2.6, 1, 18), 10.0, .8, 'iron', .2)
        m.limb([(-2.6, 1, 25), (-2.6, 1, 29), (10, 1, 29), (10, 1, 2)], [1.9] * 4, 'iron', .4, 'p')
        m.cyl((-4.6, -8.8, 14), 3.6, .8, 'iron', .3, rx(80)); m.cap((-4.6, -9.9, 14), (-4.6 + 2.4 * sin(f * .5 - .6), -9.9, 14 + 2.4 * cos(f * .5 - .6)), .55, .4, 'iron')
        m.box((9.8, -2.2, 12), (1.8, 1.2, 1.8), 'l_red' if f == 2 else 'moss', .3)
    if k == 2:                                  # racks of electronics
        m.box((0, 2, 15), (12.4, 7.6, 15), 'dark', .8); m.box((0, 2, 30), (13.0, 8.2, .9), 'dark', .4); m.box((0, 2, 30.8), (9, 5, .5), 'wall', .4)
        for x in (-11.8, 11.8): m.box((x, -5.4, 15), (1.0, 1.0, 14.6), 'iron', .3)
        for r in range(4):
            m.box((0, -5.6, 5 + r * 7), (10.2, .7, 2.5), 'iron', .3)
            for c in range(5):
                h = (r * 7 + c * 3 + f * (r + 2 * c + 1)) % 5
                m.box((-7.6 + c * 3.8, -6.6, 5 + r * 7), (1.0, .4, 1.0), ('l_green', 'dark', 'l_green', 'l_amber', 'dark')[h], .2)
    if k == 3:                                  # a pump block
        m.box((0, 2, 4.5), (13.0, 9.0, 4.5), 'iron', 1.0); m.cyl((-5, 1, 12.5), 5.4, 8, 'moss', 1.6); m.cyl((6, 1, 11), 5.0, 6.4, 'moss', 1.6)
        lift = 1.6 * abs(sin(f * pi / 4))
        m.cyl((-5, 1, 20.5 + lift), 3.0, 1.6, 'iron', .6); m.cyl((6, 1, 17.5 + 1.6 - lift), 2.8, 1.6, 'iron', .6)
        m.limb([(-13, -6, 5), (-6, -8.6, 5), (6, -8.6, 5), (13, -6, 5)], [1.8] * 4, 'iron', .5, 'p'); m.ell((0, -9.6, 6), 1.5, 'l_amber' if on else 'dark')
    return prop(m)


def table():
    m = Model()
    m.box((0, 0, 11), (13.6, 9.4, 1.3), 'iron', .6)
    for x in (-11.6, 11.6):
        for y in (-7.2, 7.2): m.cyl((x, y, 5), 1.2, 5.5, 'iron', .2)
    m.cyl((-7, 2, 14), 2.0, 2.0, 'iron', .3); m.box((3.6, -1.6, 12.8), (4.6, 3.4, .5), 'moss', .2, rz(14)); m.box((8.4, 4, 13), (2.2, 1.8, .9), 'moss', .3, rz(-20))
    return prop(m)


def stand(what, f=0):
    m = Model()
    m.cyl((0, 0, 1.6), 9.6, 1.8, 'steel', .7); m.cyl((0, 0, 6), 5.4, 5, 'door', 1.0); m.cyl((0, 0, 11.4), 8.4, 1.6, 'steel', .6)
    if what == 'core':
        g = (0, .5, 1, .5)[f]
        for i in range(3):
            t = i * 2 * pi / 3 + pi / 2
            m.limb([(7.4 * cos(t), 7.4 * sin(t), 12), (9.4 * cos(t), 9.4 * sin(t), 21), (5.4 * cos(t), 5.4 * sin(t), 29)], [1.3, 1.2, .7], 'hazard', .4, 'p%d' % i)
        m.ell((0, 0, 21), (6.0 + .5 * g, 6.0 + .5 * g, 7.4 + .6 * g), 'core'); m.tor((0, 0, 21), 7.4, .9, 'steel', rx(14) @ rz(f * 40))
    elif what == 'card':
        with m.push(rx(-30) @ rz(6), (0, 0, 20 + (0, .6, 1.2, .6)[f]), (0, 0, 0)):
            m.box((0, 0, 0), (8.6, 1.3, 5.6), 'hazard', .9); m.box((0, -1.2, 2.4), (8.6, .4, 1.4), 'dark', .1)
            m.box((-4.4, -1.4, -2), (2.0, .4, 1.8), 'l_blue', .2); m.box((3.4, -1.4, -2), (3.0, .3, .7), 'white', .1)
        m.ell((0, 0, 13), (5.4, 5.4, .7), 'l_amber')
    else:
        m.cyl((0, 0, 12.8), 5.6, .6, 'dark', .1)
        for i in range(3):
            t = i * 2 * pi / 3 + pi / 2
            m.limb([(7.4 * cos(t), 7.4 * sin(t), 12), (10.6 * cos(t), 10.6 * sin(t), 17), (13.2 * cos(t), 13.2 * sin(t), 21)], [1.3, 1.1, .7], 'hazard', .4, 'p%d' % i)
    return prop(m)


def valve(d, burst):
    m = Model()
    m.cyl((0, 1, 1.4), 7.6, 1.6, 'steel', .6)
    m.cyl((0, 1, 8), 4.0, 8, 'copper', .8, g='pipe')
    for z in (4, 12.4): m.cyl((0, 1, z), 5.0, 1.1, 'steel', .4)
    v = {'n': (0, 1), 'e': (1, 0), 's': (0, -1), 'w': (-1, 0)}[d]
    e = np.array([v[0] * 14.0, 1 + v[1] * 15.0, 8.0])
    m.cap((0, 1, 8), e, 3.3, 3.3, 'copper', .6, 'pipe')
    m.cyl(e, 4.6, 1.6, 'steel', .4, rz(90 if v[0] else 0) @ rx(90)); m.cyl(e + (v[0] * 1.6, v[1] * 1.6, 0), 3.0, .6, 'l_red' if burst else 'dark', .1, rz(90 if v[0] else 0) @ rx(90))
    m.cyl((0, 1, 18), 1.4, 3, 'steel', .2)
    with m.push(rz(40 if burst else 0) @ rx(10 if burst else 0), (0, 0, 0), (0, 1, 20.6)):
        m.tor((0, 1, 20.6), 7.4, 1.6, 'red')
        for i in range(2): m.box((0, 1, 20.6), (7, 1.0, .8), 'red', .3, rz(45 + 90 * i))
        m.ell((0, 1, 21), 2.0, 'hazard')
    return prop(m)


def switch(on):
    m = Model()
    m.cyl((0, 0, 1), 6.6, 1.2, 'steel', .5); m.box((0, 0, 8), (2.8, 2.4, 8), 'steel', .5); m.box((0, -.4, 19), (9.0, 4.0, 7.6), 'hazard', 1.1)
    m.box((0, -4.6, 19), (6.6, .7, 5.4), 'dark', .4)
    y = 1 if on else -1
    m.cap((-1.8, -5, 19), (-1.8, -9.5, 19 + y * 4.0), 1.2, 1.1, 'steel'); m.ell((-1.8, -9.8, 19 + y * 4.6), 2.3, 'red')
    m.ell((4.4, -5.4, 21.4), 1.5, 'l_blue' if on else 'dark'); m.ell((4.4, -5.4, 16.6), 1.5, 'dark' if on else 'l_red')
    if on: m.ell((0, 0, 28), (3.4, 2.4, 2.4), 'l_blue')
    else: m.ell((0, 0, 28), (3.4, 2.4, 2.4), 'steel')
    return prop(m)


def plate(f):                                   # f < 0: off
    m = Model()
    S = 1 / SP
    m.box((0, 0, -.6), (14.4, 14.4 * S, 1.2), 'dark', .5)
    for i in range(4): m.box((0, (-10.2 + i * 6.8) * S, .6), (12.6, 1.8 * S, .9), 'copper', .4)
    m.shade(lambda p: np.where((p[:, 2] < 1), .7, 1.0))
    if f >= 0:
        rng = np.random.default_rng(5 + f)
        for i in range(4):
            y = (-10.2 + i * 6.8) * S
            m.box((0, y, 1.4), (12.2, .7 * S, .4), 'l_blue', .1)
        for i in range(3):
            y = (-6.8 + i * 6.8) * S; x = rng.uniform(-10, 10)
            m.limb([(x, y - 4, 2), (x + rng.uniform(-3, 3), y - 1, 3), (x + rng.uniform(-3, 3), y + 1.5, 3), (x + rng.uniform(-3, 3), y + 4.4, 2)], [.8] * 4, 'l_blue', .2, 'z%d' % i)
    else:
        m.shade(lambda p: np.full(len(p), .72))
    return flat(m)


def weight(down):
    m = Model()
    S = 1 / SP
    h = .4 if down else 3.4
    m.box((0, 0, -.4), (14.6, 14.6 * S, 1.4), 'hazard', .6)
    m.shade(lambda p: np.where((p[:, 2] < 1.2) & (np.sin((p[:, 0] + p[:, 1] * SP) * .8) > .1), .25, 1.0))
    m.box((0, 0, h - 1), (11.6, 11.6 * S, 2), 'steel', .8)
    m.cyl((0, 0, h + 1.2), 6.0, .5, 'l_green' if down else 'l_amber', .2); m.cyl((0, 0, h + 1.7), 4.2, .5, 'steel', .2)
    m.box((0, -.6, h + 2), (3.4, 2.6, .5), 'dark', .4); m.box((0, 2.6, h + 2), (1.3, 1.4, .5), 'dark', .2)
    return flat(m)


def lever(pulled):
    m = Model()
    m.box((0, 0, 2), (10.6, 8.6, 2.2), 'hazard', .6)
    m.shade(lambda p: np.where((p[:, 2] < 4) & (np.sin((p[:, 0] + p[:, 2] * 1.2) * .85) > .1), .22, 1.0))
    m.box((0, 0, 8), (5.4, 4.4, 5), 'steel', 1.0); m.cyl((0, 0, 13), 4.0, 5.0, 'steel', .4, ry(90))
    a = 38 if pulled else -30
    with m.push(rx(a), (0, 0, 0), (0, 0, 13)):
        for x in (-4, 4): m.cap((x, 0, 13), (x, 0, 28), 1.5, 1.3, 'white')
        m.cap((-6.4, 0, 29), (6.4, 0, 29), 2.7, 2.7, 'red')
    m.ell((0, -4.8, 8), 1.7, 'l_red')
    return prop(m)


def breaker(on):
    m = Model()
    m.box((0, 2, 13.5), (10.4, 6.0, 13.5), 'olive', 1.0); m.box((0, -4.0, 14), (8.0, .8, 10.4), 'dark', .5)
    y = 1 if on else -1
    for x in (-3.8, 3.8): m.box((x, -5.0, 14 + y * 4.6), (1.4, .8, 2.4), 'copper', .3)
    m.cap((-3.8, -5.4, 14), (-3.8, -8.6, 14 + y * 5), 1.1, 1.0, 'steel'); m.cap((3.8, -5.4, 14), (3.8, -8.6, 14 + y * 5), 1.1, 1.0, 'steel')
    m.cap((-5.4, -9, 14 + y * 5.6), (5.4, -9, 14 + y * 5.6), 1.9, 1.9, 'red')
    m.box((0, 0, 28.6), (5, 3, 2.0), 'l_green' if on else 'l_red', .6)
    return prop(m)


def salvage(k):
    m = Model()
    if k == 0:                                  # a coil and a gear
        m.cyl((-3, 0, 4.5), 5.6, 1.2, 'hazard', .4, rx(62) @ rz(10)); m.cyl((-3, -.6, 4.8), 2.2, 1.6, 'dark', .2, rx(62))
        for i in range(8): m.box((-3 + 6 * cos(i * pi / 4), -5.6 * sin(i * pi / 4) * .47, 4.5 + 5.6 * sin(i * pi / 4) * .88), (1.2, 1.2, 1.2), 'hazard', .3, ry(-45 * i))
        m.cyl((6, -3, 3), 3.0, 4.4, 'copper', .6, ry(80) @ rz(0)); m.shade(lambda p: np.where((p[:, 0] > 2.4) & (np.sin(p[:, 0] * 3.4) > .3), .5, 1.0)); m.ell((7, 4, 1.6), (3, 2.2, 1.6), 'steel')
    if k == 1:                                  # a power cell
        m.cyl((0, 0, 4.2), 4.2, 8.0, 'steel', .8, ry(90) @ rx(0)); m.cyl((0, 0, 4.2), 4.5, 3.4, 'hazard', .3, ry(90)); m.cyl((8.6, 0, 4.2), 2.2, 1.0, 'copper', .3, ry(90))
        m.box((0, -3.4, 6.6), (2.6, .8, .9), 'l_amber', .2, rx(-40)); m.box((-6, 6, 1.4), (3, 2.2, 1.5), 'copper', .4, rz(24))
    if k == 2:                                  # circuit boards
        m.box((-2, 1, 1.4), (8.4, 6.6, .8), 'olive', .3, rz(16) @ rx(-10)); m.box((3, -3.4, 3.6), (6.6, 5.0, .8), 'olive', .3, rz(-14))
        for x, y in ((0, -5), (4, -2.2), (6.4, -5.6)): m.box((x, y, 5), (1.7, 1.3, .8), 'hazard', .2, rz(-14))
        m.box((-6.4, 3, 3), (1.6, 1.4, .8), 'hazard', .2, rz(16))
    return prop(m, zoom=1.35)


def mine(f):
    m = Model()
    m.cyl((0, 0, 1.8), 9.4, 2.0, 'olive', 1.0); m.cyl((0, 0, 4.0), 6.6, 1.4, 'steel', .7)
    for i in range(6):
        t = i * pi / 3
        m.ell((8.6 * cos(t), 8.6 * sin(t), 3.4), 1.6, 'hazard')
    m.ell((0, 0, 5.8), (3.2, 3.2, 2.4), 'l_red' if f else 'red')
    return prop(m)


def splat(k):
    m = Model()
    rng = np.random.default_rng(3 + k)
    m.ell((-1, 1, -.4), (5.6 - k, 4.0, 1.0), 'stain', g='s', k=3)
    for i in range(12):
        a, r = rng.uniform(0, 2 * pi), rng.uniform(4, 13)
        q = 3.0 - .17 * r + rng.uniform(-.3, .5)
        m.ell((r * cos(a), r * sin(a) * 1.1, -.3), (q, q * 1.1, .7), 'stain', g='s', k=2)
    m.shade(lambda p: .50 + .32 * np.clip(np.hypot(p[:, 0], p[:, 1]) / 11, 0, 1))
    return render(m, 32, 32, 16, 16, ground=False, outline=False)


for i in range(2): add('crate_%d' % i, crate, i)
add('box', box_); add('barrel', barrel); add('vent', vent); add('table', table)
for i in range(2):
    add('locker_%d' % i, locker, i); add('switch_%d' % i, switch, i); add('weight_%d' % i, weight, i); add('lever_%d' % i, lever, i)
    add('breaker_%d' % i, breaker, i); add('mine_%d' % i, mine, i); add('blood_%d' % i, splat, i)
for i in range(4):
    add('terminal_%d' % i, terminal, i); add('core_%d' % i, stand, 'core', i); add('card_%d' % i, stand, 'card', i); add('plate_live_%d' % i, plate, i)
    for k in range(4): add('machine%d_%d' % (k, i), machine, k, i)
add('stand', stand, ''); add('plate_off', plate, -1)
for d in 'nesw':
    for i in range(2): add('valve_%s_%d' % (d, i), valve, d, i)
for i in range(3): add('salvage_%d' % i, salvage, i)


# ================================================================ icons, 32 x 32, a little nearer to the camera

def ic_air():
    m = Model()
    with m.push(rx(-30) @ ry(16)):
        m.cyl((0, 0, -2), 7.0, 12, 'door', 4.0); m.cyl((0, 0, -3), 7.4, 2.4, 'l_blue', .4); m.cyl((0, 0, 11), 2.6, 2.4, 'steel', .5); m.box((0, 0, 14), (5.6, 1.6, 1.3), 'red', .6)
    return icon(m)
def ic_medkit():
    m = Model()
    with m.push(rx(-36) @ rz(12)):
        m.box((0, 0, 0), (13, 5.0, 9.4), 'white', 1.8); m.box((0, -5.2, 0), (2.2, .8, 6.4), 'l_red', .2); m.box((0, -5.2, 0), (6.4, .8, 2.2), 'l_red', .2)
        m.limb([(-5, 0, 9), (-4.4, 0, 13), (4.4, 0, 13), (5, 0, 9)], [1.5] * 4, 'red', .5, 'h')
    return icon(m)
def ic_noise():
    m = Model()
    m.cyl((0, 0, -4), 9, 6, 'olive', 2.0); m.cyl((0, 0, 2), 6.4, 2.0, 'steel', .6); m.ell((0, 0, 4.6), (4.6, 4.6, 3.4), 'l_amber')
    for i in range(3): m.box((-5 + 5 * i, -8.6, -4), (1.4, 1.0, 3.2), 'dark', .3)
    for s in (-1, 1):
        for r in (10, 14): m.limb([(s * r * cos(t), 0, 6 + r * sin(t)) for t in (.15, .55, .95)], [1.1] * 3, 'l_amber', .2, 'a%d%d' % (s, r))
    return icon(m)
def ic_round():
    m = Model()
    for x, z in ((-7.5, 0), (0, 2), (7.5, 0)):
        with m.push(rx(-32), (x, 0, z)): m.cyl((0, 0, -5), 3.1, 7.4, 'hazard', .5); m.cyl((0, 0, -12), 3.5, 1.1, 'copper', .3); m.ell((0, 0, 2.4), (2.8, 2.8, 7), 'copper')
    return icon(m)
def ic_keycard():
    m = Model()
    with m.push(rx(-46) @ ry(-10)):
        m.box((0, 0, 0), (13, 1.2, 9), 'hazard', 1.4); m.box((0, -1.2, 5), (13, .5, 1.9), 'dark', .1); m.box((-6.6, -1.3, -2.6), (3.4, .5, 3.2), 'l_blue', .3)
        for z in (-1, -4.4): m.box((5, -1.3, z), (5, .4, .9), 'dark', .1)
    return icon(m)
def ic_part(f=0):
    m = Model()
    for i in range(3):
        t = i * 2 * pi / 3 + pi / 2
        m.limb([(3 * cos(t), 3 * sin(t), -14), (11 * cos(t), 11 * sin(t), -5), (11.4 * cos(t), 11.4 * sin(t), 5), (4 * cos(t), 4 * sin(t), 14)], [1.8] * 4, 'hazard', .5, 'p%d' % i)
    m.ell((0, 0, 0), (7.6, 7.6, 10), 'core'); m.cyl((0, 0, -14), 5, 1.8, 'steel', .5); m.cyl((0, 0, 14), 4.4, 1.6, 'steel', .5)
    return icon(m)
def ic_mine():
    m = Model()
    m.cyl((0, 0, -2), 13, 3, 'olive', 1.4); m.cyl((0, 0, 1.6), 9, 2, 'steel', .9); m.ell((0, 0, 4), (4.6, 4.6, 3.6), 'l_red')
    for i in range(6):
        t = i * pi / 3; m.ell((12 * cos(t), 12 * sin(t), .6), 2.1, 'hazard')
    return icon(m)
def gear_wheel(m, c, r, mat_, n=8, hole='dark'):
    m.cyl(c, r, 1.8, mat_, .6, rx(90))
    for i in range(n):
        t = i * 2 * pi / n; m.box((c[0] + r * 1.05 * cos(t), c[1], c[2] + r * 1.05 * sin(t)), (1.9, 1.7, 1.7), mat_, .4, ry(-math.degrees(t)))
    m.cyl((c[0], c[1] - 1.4, c[2]), r * .4, 1.2, hole, .1, rx(90))
def ic_salvage():
    m = Model()
    with m.push(rx(-42)): gear_wheel(m, (-3, 0, 2), 9, 'hazard'); gear_wheel(m, (8, -3, -8), 5.2, 'copper', 7)
    return icon(m)
def ic_remote():
    m = Model()
    with m.push(rx(-40) @ ry(14)):
        m.box((0, 0, -3), (5.4, 2.6, 10), 'door', 1.6)
        for i in range(3):
            for j in (-1, 1): m.box((j * 2.3, -2.7, -9 + i * 4), (1.3, .8, 1.2), ('l_red', 'white', 'l_blue')[i], .3)
        m.box((0, -2.7, 3.4), (3.6, .6, 1.8), 'screen', .2)
    for r in (5, 9.4): m.limb([(r * cos(t) + 3, 0, 9 + r * sin(t)) for t in (.1, .8, 1.5)], [1.1] * 3, 'l_blue', .2, 'w%d' % r)
    return icon(m)
def ic_gloves():
    m = Model()
    with m.push(rx(-36)):                        # a horseshoe magnet in a fist's colours
        m.limb([(9, 0, -10), (9, 0, 1), (6.4, 0, 8), (0, 0, 11), (-6.4, 0, 8), (-9, 0, 1), (-9, 0, -10)], [4.2] * 7, 'red', .6, 'u')
        for s in (-1, 1): m.cyl((s * 9, 0, -10), 4.5, 3, 'white', .6)
    for s in (-1, 1): m.limb([(s * 13, -4, -11), (s * 10, -4, -13.6), (s * 13, -4, -16)], [.8] * 3, 'l_blue', .1, 'z%d' % s)
    return icon(m, .95)
def ic_torch():
    m = Model()
    with m.push(ry(48) @ rx(0)):
        m.cyl((0, 0, -7), 3.8, 8, 'steel', .8); m.cyl((0, 0, 3), 6.4, 3.4, 'olive', 1.0); m.cyl((0, 0, 7.2), 5.6, 1.2, 'l_amber', .5); m.box((0, -4, -6), (1.2, 1, 2), 'red', .3)
        for d in (-26, 0, 26):
            with m.push(ry(d), (0, 0, 0), (0, 0, 2)): m.cap((0, 0, 11.5), (0, 0, 15.5), 1.0, 1.0, 'l_amber')
    return icon(m)
def ic_rebreather():
    m = Model()
    m.ell((0, 0, 1), (9.4, 8, 9.4), 'rubber'); m.ell((0, -4.4, 4), (7.6, 5, 4.4), 'visor')
    for s in (-1, 1): m.cyl((s * 8, -6, -5), 5.0, 3.0, 'steel', .8, rx(70) @ ry(s * 30)); m.cyl((s * 9, -9, -6), 3.2, .8, 'l_blue', .2, rx(70) @ ry(s * 30))
    m.cyl((0, -8, -5), 3.4, 2, 'steel', .6, rx(80))
    return icon(m)
def ic_baton():
    m = Model()
    with m.push(ry(38)):
        m.cyl((0, 0, -8), 3.1, 7.5, 'rubber', .8); m.cyl((0, 0, 0), 4.6, 1.2, 'steel', .4); m.cyl((0, 0, 6), 2.2, 6, 'steel', .4)
        for s in (-1, 1): m.cap((s * 2.6, 0, 11), (s * 3.0, 0, 15), 1.1, .8, 'copper')
    m.limb([(5, -4, 14), (9, -4, 11), (7.6, -4, 8.4), (13.5, -4, 5)], [1.2, 1.1, 1.1, .6], 'l_blue', .1, 'z')
    m.limb([(12, -4, 18), (14.6, -4, 14), (12.6, -4, 12.5)], [.9, .9, .6], 'l_blue', .1, 'y')
    return icon(m, .95)
def ic_still():
    m = Model()
    with m.push(rx(-48)):
        for s in (-1, 1): m.cap((s * 5.6, 0, 5), (s * .6, 0, -9.0), 6.8, 2.0, 'violet', 1, 'h')
        for x in (-3.4, 3.4): m.box((x, -6.6, 1), (1.6, 1.4, 5), 'white', .4)
    return icon(m)
def ic_crowbar():
    m = Model()
    with m.push(ry(40)):
        m.limb([(0, 0, -15), (0, 0, 9), (2.4, 0, 13.6), (7, 0, 13.4), (9.4, 0, 10)], [2.0, 2.0, 2.0, 1.9, 1.0], 'red', .5, 'c'); m.limb([(0, 0, -12), (-1.6, 0, -16.5)], [2.0, 1.0], 'red', .5, 'c')
    return icon(m, .95)
def ic_cell():
    m = Model()
    with m.push(rx(-32)):
        m.cyl((0, 0, 0), 8.0, 11, 'olive', 1.4); m.cyl((0, 0, 12), 3.4, 1.6, 'steel', .4); m.cyl((0, 0, -9), 8.4, 1.4, 'steel', .4); m.cyl((0, 0, 9), 8.4, 1.4, 'steel', .4)
        bolt(m, (0, -8.6, 0), .8)
    return icon(m)
def bolt(m, c, z):
    c = np.array(c, float)
    m.limb([c + (3.4 * z, 0, 8.4 * z), c + (-2.8 * z, 0, .4 * z)], [1.7 * z, 1.7 * z], 'l_amber', .1, 'b'); m.limb([c + (-2.8 * z, 0, .6 * z), c + (3.2 * z, 0, .2 * z)], [1.6 * z, 1.6 * z], 'l_amber', .1, 'b'); m.limb([c + (3.2 * z, 0, 0), c + (-3.0 * z, 0, -8.8 * z)], [1.7 * z, .7 * z], 'l_amber', .1, 'b')
def ic_pack():
    m = Model()
    m.box((0, 0, -1), (10.4, 6.0, 11.4), 'olive', 3.6); m.box((0, -6, -5), (7.6, 2.4, 5), 'olive', 1.6); m.box((0, -8, -2.4), (7.8, 1.2, 1.2), 'cargo', .4); m.box((0, -8.6, -3.6), (1.4, .8, 1.8), 'hazard', .3)
    m.box((0, -3, 8.6), (9.6, 5, 2.4), 'cargo', 1.4)
    for s in (-1, 1): m.box((s * 11, -1, -4), (2.4, 3.6, 5), 'olive', 1.4)
    m.limb([(-3, 0, 11), (-2.6, 0, 14), (2.6, 0, 14), (3, 0, 11)], [1.2] * 4, 'rubber', .3, 'h')
    return icon(m)
def ic_blast():
    m = Model()
    for i in range(8):
        t = i * pi / 4 + .2; m.cap((5 * cos(t), 2, 5 * sin(t)), ((15 if i % 2 else 11.6) * cos(t), 2, (15 if i % 2 else 11.6) * sin(t)), 3.0, .5, 'l_amber', 1, 'x')
    with m.push(rx(-32)): m.cyl((0, -5, 0), 6.4, 5.4, 'olive', 1.6); m.cyl((0, -5, 6), 4.4, 1.6, 'steel', .5); m.ell((0, -5, 8), (2.6, 2.6, 2), 'l_red')
    return icon(m)
def ic_suit():
    m = Model()
    m.box((0, 2, -9), (11, 6, 7), 'suit', 4.4, g='b'); m.tor((0, 0, -3), 7, 1.8, 'steel'); m.ell((0, 0, 4), (9.6, 9.6, 9.2), 'suit'); m.ell((0, -4.6, 5.4), (7.6, 6.4, 5.4), 'visor', rx(-20))
    return icon(m)
def ic_plating():
    m = Model()
    with m.push(rx(-46)):
        m.box((0, 0, 3), (11, 2.2, 8), 'door', 1.6, g='s', k=3); m.cap((0, 0, -3), (0, 0, -10), 9.4, 2.0, 'door', 3, 's')
        m.box((0, -8, 2), (0, 0, 0), 'dark', 0)
        for s in (-1, 1): m.cap((s * 2.6, -8.0, 3.0), (0, -7.6, -3.6), 3.0, 1.2, 'red', 1, 'h')
    return icon(m)
def ic_bolt():
    m = Model()
    with m.push(rx(-50)): bolt(m, (0, 0, 0), 1.5)
    return icon(m)
def ic_turns():                                 # an hourglass
    m = Model()
    with m.push(rx(-36)):
        for s in (-1, 1): m.box((0, 0, s * 13), (9, 5, 1.6), 'hazard', .6); m.cap((0, 0, s * 8.6), (0, 0, s * .6), 6.2, 1.3, 'door', .5, 'g')
        m.ell((0, -3.6, -9), (4.6, 3, 3), 'l_amber'); m.cap((0, -3.4, 6), (0, -1.4, 0), 2.6, .5, 'l_amber')
    return icon(m)
def ic_dpad():
    m = Model()
    m.box((0, 0, 0), (14.6, 5.6 / SP, 3), 'rubber', 1.4); m.box((0, 0, 0), (5.6, 14.6 / SP, 3), 'rubber', 1.4)
    for x, y, r in ((0, 10, 0), (10, 0, -90), (0, -10, 180), (-10, 0, 90)):
        with m.push(rz(r), (x, y / SP, 3.0)):
            m.cap((-2.4, -1.4, 0), (0, 2, 0), .9, .9, 'white', .2, 't%d' % r); m.cap((2.4, -1.4, 0), (0, 2, 0), .9, .9, 'white', .2, 't%d' % r)
    return icon(m)
def ic_claw():                                  # danger: three claw marks
    m = Model()
    with m.push(rx(-50)):
        for i in range(3):
            x = -8.4 + i * 8; m.limb([(x + 4, 0, 12 - abs(i - 1) * 2), (x + 1.4, -1, 1), (x - 1.8, 0, -13 + abs(i - 1) * 2)], [1.0, 2.6, .6], 'red', 1, 'c%d' % i)
    return icon(m)
def ic_breaker():
    m = Model()
    with m.push(rx(-42)):
        m.box((0, 2, 0), (11, 3, 13), 'olive', 1.4); m.box((0, -1, 0), (8.2, 1, 10.4), 'dark', .5)
        for x in (-4, 4): m.cap((x, -2, -1), (x, -4.6, 5), 1.4, 1.3, 'steel')
        m.cap((-6, -5, 6), (6, -5, 6), 2.4, 2.4, 'red'); m.ell((0, -2.4, -7), 2.4, 'l_red')
    return icon(m)
def ic_weight():
    m = Model()
    m.box((0, 0, -8), (14, 12, 2.4), 'hazard', .8); m.shade(lambda p: np.where((p[:, 2] < -5.4) & (np.sin((p[:, 0] + p[:, 1]) * .7) > .1), .25, 1.0))
    m.box((0, 0, 1), (8.0, 7.0, 6.4), 'cargo', .9); m.box((0, -7, 1), (8.4, .8, 1.2), 'copper', .2, ry(36)); m.box((0, 0, 7.4), (8.2, 1.2, .6), 'copper', .2)
    return icon(m)
def ic_blip():
    m = Model()
    m.ell((0, 0, 0), (4.6, 5.8, 3), 'visor')
    m.tor((0, 0, 0), 9.6, 1.4, 'visor'); m.shade(lambda p: np.full(len(p), 1.0))
    return icon(m)


for k in ('air', 'medkit', 'noise', 'round', 'keycard', 'part', 'mine', 'salvage', 'remote', 'gloves', 'torch', 'rebreather', 'baton', 'still',
          'crowbar', 'cell', 'pack', 'blast', 'suit', 'plating', 'bolt', 'turns', 'dpad', 'claw', 'breaker', 'weight', 'blip'):
    add('ic_' + k, globals()['ic_' + k])
def small(fn, *a):                              # the same model at two thirds, for the top band
    def f():
        global icon
        keep = icon
        icon = lambda m, zoom=1.0: render(m, 22, 22, 11, 11, ground=False, ss=8, zoom=.66 * zoom)
        try: return fn(*a)
        finally: icon = keep
    return f
for k in ('air', 'keycard', 'part', 'round', 'bolt', 'claw', 'salvage', 'breaker', 'weight'): SPRITES['mini_' + k] = small(globals()['ic_' + k])


# ================================================================ effects: light and density, not solids. L = shade, A = cover

def noise(p, seed, octaves=3):                  # smooth value noise, about 0..1
    rng = np.random.default_rng(seed)
    out, amp, tot = 0, 1.0, 0
    for o in range(octaves):
        g = rng.random((9, 9, 9)).astype(np.float32)
        q = p * (2 ** o) + 1000
        i = np.floor(q).astype(int); f = q - i; f = f * f * (3 - 2 * f)
        v = 0
        for a in (0, 1):
            for b in (0, 1):
                for c in (0, 1):
                    wt = (f[..., 0] if a else 1 - f[..., 0]) * (f[..., 1] if b else 1 - f[..., 1]) * (f[..., 2] if c else 1 - f[..., 2])
                    v = v + wt * g[(i[..., 0] + a) % 9, (i[..., 1] + b) % 9, (i[..., 2] + c) % 9]
        out = out + v * amp; tot += amp; amp *= .55
    return out / tot


def cloud(size, seed, radius, dense, hole=0.0, ss=2, turn=0.0, heat=None, octaves=3, soft=.35):
    size, radius, hole = px(size), radius * K, hole * K
    n, dz = size * ss, 22
    c = (np.arange(n) + .5) / ss - size / 2
    X, Y, Z = np.meshgrid(c, c, np.linspace(-size / 2, size / 2, dz), indexing='xy')
    P = np.stack([X, Y, Z], -1).astype(np.float32)
    R = np.sqrt((P ** 2).sum(-1))
    N = noise(P * (5.2 / size) + turn, seed, octaves)
    d = np.clip((radius * (.45 + 1.1 * N) - R) / (radius * soft), 0, 1) - np.clip((hole * (.5 + N) - R) / (radius * .3 + .1), 0, 1) * 1.2
    d = np.clip(d, 0, 1) * dense
    # light from the upper left: how much cloud lies that way
    lit = d - .5 * np.roll(d, (ss * 3, ss * 3), (0, 1)) - .35 * np.roll(d, (ss * 6, ss * 6), (0, 1))
    T = np.ones((n, n)); L = np.zeros((n, n))
    for z in range(dz):
        a = 1 - np.exp(-d[:, :, z] * 26 / dz * 1.6)
        e = np.clip(.55 + .5 * lit[:, :, z], 0, 1) if heat is None else np.clip(heat * (1.25 - .75 * R[:, :, z] / radius) * (.55 + .9 * N[:, :, z]), 0, 1)
        L += T * a * e; T *= 1 - a
    A = 1 - T
    L = L / np.maximum(A, 1e-3)
    A, L = (v.reshape(size, ss, size, ss).mean((1, 3)) for v in (A, L))
    return np.stack([np.clip(L * 255, 0, 255), np.clip(A * 255, 0, 255)], -1).astype(np.uint8)


def slash_fx(f):
    """Three claw marks raking down and to the left, seen from above: drawn from top to bottom, then fading from the top."""
    S, ss = px(44), 4
    y, x = np.mgrid[0:S * ss, 0:S * ss] / ss / K
    A = np.zeros_like(x); L = np.zeros_like(x)
    head, tail = ((.35, 0), (.8, 0), (1, .15), (1, .5), (1, .78))[f]
    for i in range(3):
        t = (y - 4 - abs(i - 1) * 3) / (36 - abs(i - 1) * 6)
        cx = 13 + i * 9.5 + 8 * np.cos(t * 2.0 - .1) - 5
        w = 4.6 * np.clip(np.sin(np.clip(t, 0, 1) * pi) ** .7, 0, 1) * (1 - .10 * f)
        on = (t > tail) & (t < head)
        d = np.abs(x - cx) / np.maximum(w, .01)
        a = np.where(on, np.clip(1.25 - d, 0, 1), 0)
        A = np.maximum(A, a); L = np.maximum(L, np.where(on, np.clip(1.3 - d * 1.1, 0, 1), 0))
    A, L = (v.reshape(S, ss, S, ss).mean((1, 3)) for v in (A, L))
    return np.stack([np.clip(L * 255, 0, 255), np.clip(A * 330, 0, 255)], -1).astype(np.uint8)


def muzzle(f):                                  # pointing right
    S, ss = px(40), 4
    y, x = (np.mgrid[0:S * ss, 0:S * ss] / ss - S / 2 + .5 / ss) / K
    x = x + 16
    v = np.zeros_like(x)
    for ang, ln, wd in ((0, 32, 4.6), (.55, 17, 3.0), (-.55, 17, 3.0), (1.1, 10, 2.4), (-1.1, 10, 2.4)):
        u, w = x * cos(ang) + y * sin(ang), -x * sin(ang) + y * cos(ang)
        ln = ln * (1 - .35 * f)
        v = np.maximum(v, np.where(u > -2, np.clip(1.35 - np.abs(w) / np.maximum(wd * np.clip(1 - u / ln, 0, 1) * np.clip((u + 3) / 6, .2, 1), .01), 0, 1), 0))
    v = np.maximum(v, np.clip(1.5 - np.hypot(x, y) / (6 - 2 * f), 0, 1))
    v = v.reshape(S, ss, S, ss).mean((1, 3)) * (1 - .3 * f)
    return np.stack([np.clip(v * 270, 0, 255), np.clip(v * 330, 0, 255)], -1).astype(np.uint8)


FX = lambda im, c: (im, (im.shape[1] // 2 - px(16), im.shape[0] // 2 - px(16)))
for k in range(2):
    for i in range(6):
        t = i / 5
        SPRITES['fx_puff%d_%d' % (k, i)] = lambda k=k, t=t: FX(cloud(40, 11 + k, 7 + 12 * t ** .6, .62 * (1 - t) ** .8 + .03, 6 * t * t, turn=t * .5, octaves=2, soft=.8), 0)
for i in range(4):
    t = i / 3
    SPRITES['fx_dust_%d' % i] = lambda t=t: FX(cloud(22, 23, 3 + 6 * t ** .6, .7 * (1 - t) + .06, 3 * t * t, turn=t * .4, octaves=2, soft=.7), 0)
for i in range(8):
    t = i / 7
    SPRITES['fx_blast_%d' % i] = lambda t=t, i=i: FX(cloud(88, 31, (15, 26, 32, 35, 36, 37, 38, 38)[i], (1, 1, 1, .8, .5, .32, .18, .08)[i], (0, 0, 0, 8, 16, 22, 28, 33)[i], turn=t * .55, heat=(1.5, 1.35, 1.1, .85, .62, .42, .3, .2)[i]), 0)
for i in range(5): SPRITES['fx_slash_%d' % i] = lambda i=i: FX(slash_fx(i), 0)
for i in range(2): SPRITES['fx_muzzle_%d' % i] = lambda i=i: FX(muzzle(i), 0)


# ================================================================ the wrecks

def greebles(m, rng, x0, x1, z, yf, n, mat_, big=1.0):
    for _ in range(n):
        x = rng.uniform(x0, x1); w, h, d = rng.uniform(1, 4) * big, rng.uniform(.5, 2.2) * big, rng.uniform(.6, 1.6) * big
        if rng.random() < .5: m.box((x, yf, z + rng.uniform(-3, 3) * big), (w, d, h), mat_, .2)
        else: m.box((x, yf + rng.uniform(3, 12), z + rng.uniform(4.5, 6) * big), (w, 2 * d, h), mat_, .2)


def windows(m, rng, x0, x1, z, y, step, p, name='l_amber'):
    x = x0
    while x < x1:
        if rng.random() < p: m.box((x, y, z), (.75, .6, .75), name, .1)
        x += step


def hull(m, kind):
    rng = np.random.default_rng(40 + kind)
    def engine(x, r=5.5, zs=(-4, 5), dead=True):
        for z in zs:
            for y in (-5, 6): m.cyl((x, y, z), r, 5, 'steel', 1.0, ry(90)); m.cyl((x + 4.8, y, z), r * .7, .6, 'dark', .1, ry(90))
    if kind == 0:                               # freighter: a spine hung with containers
        m.box((2, 2, -1), (52, 3.5, 2.6), 'steel', .5)
        for i in range(5):
            for j in range(2):
                if (i, j) in ((3, 1),): continue
                c = ('red', 'cargo', 'olive', 'door', 'copper', 'red', 'olive', 'cargo', 'door', 'cargo')[i * 2 + j]
                t = rng.uniform(-5, 5) if i == 3 else 0
                m.box((-20 + i * 13.6, -2 - (3 if i == 3 else 0), -7 + j * 12.6), (6.2, 7.5, 5.4), c, .6, ry(t))
                for q in (-3.4, 0, 3.4): m.box((-20 + i * 13.6 + q, -9.6 - (3 if i == 3 else 0), -7 + j * 12.6), (.55, .4, 4.6), c, .1, ry(t))
        m.box((-39, 0, 1), (9, 8, 9), 'white', 1.6); m.box((-42, 0, 11), (5, 6, 3.4), 'white', 1.0); m.box((-44.8, -3.2, 11.4), (2.4, 4, 1.2), 'dark', .2)
        windows(m, rng, -46, -31, 3, -8.2, 3, .6); windows(m, rng, -46, -31, -2, -8.2, 3, .3); engine(54); m.cap((-41, 0, 14), (-41, 0, 22), .6, .3, 'steel')
    if kind == 1:                               # tanker: great pressure spheres
        m.box((2, 2, -8), (50, 5, 3), 'steel', .6)
        for i in range(4):
            x = -20 + i * 18.4
            m.ell((x, 0, 2), 9.4, 'copper' if i % 2 else 'white'); m.tor((x, 0, 2), 9.4, .9, 'hazard', rx(0)); m.cyl((x, 0, 12), 1.8, 1.4, 'red', .3)
        m.limb([(-24, -7, -5), (40, -7, -5)], [1.3, 1.3], 'red', .1, 'p'); m.box((-41, 0, -1), (8, 7, 9), 'olive', 1.4); m.box((-43, 0, 9), (5, 5, 2.6), 'olive', .8)
        windows(m, rng, -47, -34, 2, -7.2, 3, .6); engine(55, 5, (-5, 4))
    if kind == 2:                               # liner: one long smooth hull, rows of dead windows
        m.ell((0, 0, 0), (56, 10, 9.6), 'white', g='h'); m.ell((4, 0, 7.4), (34, 7, 6), 'white', g='h', k=4); m.ell((6, 0, 12.6), (17, 4.6, 3.6), 'door')
        m.shade(lambda p: np.where((np.abs(p[:, 2] + 4.6) < .8), .45, 1.0))
        for z, y, a, b, q in ((2.4, -9.9, -40, 42, .45), (-1.6, -10, -44, 44, .3), (8, -7.2, -24, 30, .5)): windows(m, rng, a, b, z, y, 2.6, q)
        for x in (38, 45): m.box((x, 0, 9), (5.5, .9, 8), 'red', .4, ry(28))
        engine(54, 3.6, (-2, 4))
    if kind == 3:                               # warship: wedges and turrets
        m.box((6, 0, 0), (42, 9, 6), 'olive', 1.0); m.cap((-30, 0, -1), (-57, 0, -2), 7.5, 1.6, 'olive'); m.box((14, 0, 8), (17, 6, 4), 'olive', .8); m.box((20, 0, 14.5), (7, 4.4, 4), 'steel', .8)
        for x, z, y in ((-22, 7.6, 0), (-4, 7.6, 0), (38, 7.6, 0), (-12, -2, -9)):
            m.ell((x, y, z), (5.4, 4.6, 3.6), 'steel')
            for q in (-1.5, 1.5): m.cap((x - 3, y + q - 1, z + 1), (x - 15, y + q - 1, z + 2.6), 1.0, .8, 'steel')
        for x in (-40, 2, 30): m.box((x, -9.2 if x > -30 else -5.8, 0), (1.4, .8, 4.6), 'red', .1, ry(24))
        windows(m, rng, 14, 28, 15, -4.6, 2.6, .6, 'l_red'); engine(52, 5.6)
        m.cap((20, 0, 18), (20, 0, 26), .7, .3, 'steel')
    if kind == 4:                               # dark hulk: a broken carcass
        m.cap((-50, 0, 4), (50, 0, 2), 2.6, 2.2, 'dark', g='k')
        for i in range(11):
            x = -44 + i * 8.6; r = 13 - abs(i - 5) * 1.2
            a0 = rng.uniform(.0, .5); a1 = rng.uniform(1.2, 1.95)
            pts = [(x + rng.uniform(-1, 1), -r * .8 * sin(t), 3 - r * (1 - cos(t))) for t in np.linspace(0, a1 * 1.35, 5)]
            m.limb(pts, [1.5, 1.4, 1.2, 1.0, .5], 'wall', .3, 'r%d' % i)
            m.limb([(p[0], -p[1], p[2]) for p in pts], [1.5, 1.4, 1.2, 1.0, .5], 'dark', .3, 'q%d' % i)
        m.box((-40, -3, 0), (12, 8, 7), 'wall', 1.2, rz(6) @ ry(8)); m.box((26, -5, -4), (15, 4, 5), 'wall', 1.0, ry(-7)); m.box((44, 0, 0), (8, 8, 9), 'wall', 1.6, ry(9))
        greebles(m, rng, -50, -30, 0, -11, 10, 'wall'); greebles(m, rng, 14, 38, -4, -9, 8, 'wall')
        m.ell((-46, -11, 2), 1.1, 'l_red')


def wreck(kind):
    m = Model()
    m.push(rx(-22) @ rz(-9) @ ry((3, -3, 4, 2, -6)[kind]))
    hull(m, kind)
    return render(m, 144, 66, 72, 34, ground=False, ss=4, zoom=1.12, light=.70 if kind == 4 else .9)


for i, k in enumerate(('freighter', 'tanker', 'liner', 'warship', 'hulk')): add('wreck_%d' % i, wreck, i)


# ---------------------------------------------------------------- after a breach, and what a blast leaves

def tear(k):                                    # a hole in the hull and the stars behind it; laid over the wall
    m = Model()
    rng = np.random.default_rng(60 + k)
    n = 11
    m.ell((0, 0, -2), (17, 14, 2.4), 'dark')
    for i in range(n):
        t = i * 2 * pi / n + rng.uniform(-.2, .2); r = rng.uniform(.8, 1.1)
        a, b = np.array([19 * cos(t) * r, 15 * sin(t) * r, 0]), np.array([(12 + 3 * r) * cos(t + .1), (9 + 3 * r) * sin(t + .1), 4.5])
        m.limb([a, b * (1, 1, .4)], [3.6, .5], 'steel', .3, 'j%d' % i)
    im = render(m, 44, 36, 22, 18, ground=False)
    H, W = im.shape[:2]
    y, x = np.mgrid[0:H, 0:W]
    hole = (np.hypot((x - W / 2 + .5) / (14.0 * K), (y - H / 2 + .5) / (9.6 * K)) < 1) & np.isin(im[..., :3].reshape(-1, 3).view([('', np.uint8)] * 3).reshape(H, W), np.array(MAT['dark'][0] + [OUTLINE_COLOUR], np.uint8).view([('', np.uint8)] * 3).ravel())
    im[hole] = (*MAT['deck'][0][0], 255)
    for _ in range(26):
        a, b = int(rng.integers(H // 4, H * 3 // 4)), int(rng.integers(W // 5, W * 4 // 5))
        if hole[a, b]: im[a, b, :3] = MAT['white'][0][int(rng.integers(3, 8))]
    return im, (6, 2)


for i in range(2): add('tear_%d' % i, tear, i)


def frost(k):
    S = px(48)
    y, x = np.mgrid[0:S, 0:S].astype(np.float32)
    n = noise(np.stack([x / 17, y / 17, x * 0 + k * 3], -1), 90 + k)
    v = np.abs(np.sin((n * 15))) ** 10           # veins of ice
    f = np.clip(1.15 - np.hypot(x - S / 2 + .5, y - S / 2 + .5) / (S / 2), 0, 1) ** .8
    A = np.clip(f * (.62 + .22 * v) - .08, 0, 1); L = np.clip(.42 + .30 * v + .25 * (n - .5), 0, 1)
    return np.stack([L * 255, A * 230], -1).astype(np.uint8)


for i in range(2): SPRITES['fx_frost_%d' % i] = lambda i=i: FX(frost(i), 0)


# ---------------------------------------------------------------- what is wrong with the ship

def leak(d):                                    # a riser with a split sleeve, blowing one way
    m = Model()
    v = {'n': (0, 1), 'e': (1, 0), 's': (0, -1), 'w': (-1, 0)}[d]
    m.cyl((0, 1, 1.4), 7.4, 1.6, 'steel', .6); m.cyl((0, 1, 17), 4.6, 17, 'steel', .6, g='p')
    for z in (6, 27): m.cyl((0, 1, z), 6.2, 1.8, 'hazard', .5)
    m.cyl((0, 1, 34), 5.4, 1.6, 'steel', .5)
    c = np.array([v[0] * 4.4, 1 + v[1] * 4.4, 16.5])                # the split, its lips bent out
    m.ell(c, (3.4 if v[1] else 2.6, 2.6 if v[1] else 3.4, 6.4), 'dark', g='p', op='cut'); m.ell((0, 1, 16.5), (3.6, 3.6, 6), 'dark')
    for s in (-1, 1):
        for z in (12.5, 16.5, 20.5): m.cap(c + (s * 2.8 * abs(v[1]), s * 2.8 * abs(v[0]), z - 16.5), c + (v[0] * 3.4 + s * 4.4 * abs(v[1]), v[1] * 3.4 + s * 4.4 * abs(v[0]), z - 16.5), 1.5, .5, 'steel')
    m.limb([(-6.5, 1, 30), (-9.5, 1, 26), (-9.5, 1, 4)], [1.4] * 3, 'copper', .4, 'by')
    return prop(m)


def cable(f):                                   # a torn junction box and what hangs from it. f 2: dead, 3: always live
    m = Model()
    if f == 2:                                  # it hangs straight down, its ends burnt black
        m.box((0, 3, 17), (8.4, 4.2, 9.4), 'steel', 1.0, g='b'); m.box((1, -1, 17), (5.6, 3.4, 6.6), 'dark', .3, g='b', op='cut'); m.box((1, 1.6, 17), (5.6, .5, 6.6), 'dark', .1)
        m.cyl((0, 3, 4), 2.4, 5, 'steel', .4); m.cyl((0, 3, .8), 6.4, 1.0, 'steel', .4)
        m.limb([(3, 0, 18), (4.2, -4.4, 17), (4.6, -5.4, 9), (4.4, -5.6, 2.4)], [1.7, 1.7, 1.6, 1.5], 'rubber', .5, 'c1'); m.limb([(-1, 0, 14), (-2.6, -4.2, 12), (-3, -5, 6), (-3, -5.2, 3)], [1.4, 1.4, 1.3, 1.1], 'iron', .4, 'c2')
        for x, y, z in ((4.4, -5.7, 1.4), (-3, -5.3, 2)): m.ell((x, y, z), 1.6, 'dark')
        return prop(m)
    if f == 3:                                  # a bright coil in the box: this one never pauses
        m.cyl((1, -1.6, 17), 3.6, 6.2, 'l_blue', .6); m.box((0, 2, 27.6), (5.6, 3, 1.4), 'gleam', .4)
    m.box((0, 3, 17), (8.4, 4.2, 9.4), 'steel', 1.0, g='b'); m.box((1, -1, 17), (5.6, 3.4, 6.6), 'dark', .3, g='b', op='cut'); m.box((1, 1.6, 17), (5.6, .5, 6.6), 'dark', .1)
    with m.push(rz(38) @ ry(-8), (0, 0, 0), (-7, -1, 17)): m.box((-1.4, -5, 17), (.8, 5.4, 8.6), 'hazard', .4)
    m.cyl((0, 3, 4), 2.4, 5, 'steel', .4); m.cyl((0, 3, .8), 6.4, 1.0, 'steel', .4)
    m.limb([(3, 0, 17), (5.4, -5, 21), (8.6, -8, 13), (6.0, -9.5, 5), (8.5, -11.5, 6.5)], [1.7, 1.7, 1.7, 1.6, 1.4], 'rubber', .5, 'c1'); m.limb([(-1, 0, 14), (-3.4, -5, 15), (-5, -7.5, 8), (-3.4, -9, 4.5)], [1.4, 1.4, 1.4, 1.2], 'red', .4, 'c2')
    m.ell((9.6, -12.4, 7.4), 1.6 if not f else 2.8, 'copper' if not f else 'l_blue'); m.ell((-3.0, -9.6, 3.6), 1.2 if not f else 2.0, 'copper' if not f else 'l_blue')
    return prop(m)


for d in 'nesw': add('leak_' + d, leak, d)
for i in range(4): add('cable_%d' % i, cable, i)


def web(loose):
    """One web of cracks, three tiles across, that joins itself on every side: neighbouring weak tiles show one piece of it.
    Thin jagged gaps with a broken lighter edge below them, plates that sag, chips gone where cracks meet. loose: it opens."""
    S, ss, T = px(32) * 3, 3, 96.0
    rng = np.random.default_rng(77)
    y, x = np.mgrid[0:S * ss, 0:S * ss] / ss * (T / S)
    def wave(f, p): return np.sin(2 * pi * f * x / T + p) * np.cos(2 * pi * f * y / T + 1.7 * p)
    X = x + 1.5 * wave(5, .4) + .9 * wave(11, 1.1) + .6 * wave(19, 2.3); Y = y + 1.5 * wave(4, 2.0) + .9 * wave(13, .7) + .6 * wave(17, 3.1)       # jagged, but it still joins
    pts = [(rng.uniform(0, T), rng.uniform(0, T)) for _ in range(17)]
    def d_to(p):
        dx = np.abs(X - p[0]); dy = np.abs(Y - p[1]); return np.hypot(np.minimum(dx, T - dx), np.minimum(dy, T - dy))
    D = np.stack([d_to(p) for p in pts]); o = np.argsort(D, 0); sd = np.sort(D, 0)
    gap, three, who = (sd[1] - sd[0]) / 2, (sd[2] - sd[0]) / 2, o[0]
    wide = 1.5 if loose else .62
    hole = (gap < wide) | (three < (3.2 if loose else 1.9))
    sag = np.array([rng.choice([0, 0, 90]) for _ in pts])
    if loose: sag = np.array([90, 130, 0] * 9)[:len(pts)]
    out = np.zeros((S, S, 4), np.uint8)
    H = hole.reshape(S, ss, S, ss).mean((1, 3)) > .42
    dark, edge = MAT['deck'][0][0], MAT['steel'][0]
    for j in range(S):
        for i in range(S):
            c = int(who[j * ss + 1, i * ss + 1])
            if H[j, i]: out[j, i] = (*dark, 255)
            elif H[j - 1, i] or (loose and H[j - 2, i]): out[j, i] = (*edge[6 if H[j - 1, i] else 3], 255)
            elif H[j, i - 1] and not loose: out[j, i] = (*edge[4], 255)
            elif sag[c]: out[j, i] = (0, 0, 0, int(sag[c]))
    return out, (0, 0)


for i in range(2): SPRITES['web_%d' % i] = lambda i=i: web(i == 1)


def flame(shape, f):
    """One of eight frames of a loop, and one of four fires: tongues that lean and lick, soft at the tip."""
    H, W, ss = px(46), px(36), 3
    y, x = np.mgrid[0:H * ss, 0:W * ss] / ss / K
    up = (43 - y) / 42; t = f / 8
    tongues = (((14, 9, .80, .1), (22, 7, .62, .5), (8, 5, .36, .8)), ((18, 10, 1.0, .3), (26, 5, .44, .7), (11, 5, .52, 0)),
               ((10, 6, .5, .6), (17, 8, .60, .2), (25, 8, .84, .9)), ((18, 12, .58, .4), (9, 5, .34, .1), (27, 5, .42, .75)))[shape]
    v = np.zeros_like(x)
    for cx, w, h, ph in tongues:
        lean = (4.2 * np.sin(2 * pi * (t + ph) - up * 3.2) + 1.6 * np.sin(4 * pi * (t + ph) + up * 7)) * np.clip(up, 0, 1) ** 1.3
        tall = h * (.86 + .16 * sin(2 * pi * (t + ph * 2)))
        n = noise(np.stack([x / 9 + ph * 9 + shape, y / 11 + 1.2 * sin(2 * pi * t + ph), x * 0 + 1.2 * cos(2 * pi * t + ph)], -1).astype(np.float32), 81 + shape, 2)
        q = np.clip(up / tall, -.2, 1.2)
        wide = w * np.clip(1 - q, 0, 1) ** .62 * (.55 + .9 * n) * np.where(q < .16, .62 + 2.4 * np.clip(q, 0, 1), 1)          # narrow at the foot, then a belly
        r = np.abs(x - cx - lean) / np.maximum(wide, .05)
        v = np.maximum(v, np.where((q > -.04) & (q < 1), np.clip(1.15 - r, 0, 1) * (1.12 - .72 * np.clip(q, 0, 1)), 0))
    v = v * np.clip((up + .03) * 16, 0, 1)
    v = v.reshape(H, ss, W, ss).mean((1, 3))
    return np.stack([np.clip(v * 262, 0, 255), np.clip(v * 430, 0, 255)], -1).astype(np.uint8), (px(2), px(16))


for q in range(4):
    for i in range(8): SPRITES['fx_flame%d_%d' % (q, i)] = lambda q=q, i=i: flame(q, i)


# ---------------------------------------------------------------- what stands in for tables in some rooms

mat('blue_', MAT['l_blue'][0][:4], 1.0, .6, .42)        # the same colours as others: the palette is full


def pod(kind):
    """A sleeper's pod, upright, leaning back a little. kind 0, 1: somebody in it. 2: empty, its glass broken."""
    m = Model()
    m.box((0, 2, 2.4), (12.5, 9.5, 2.6), 'door', 1.4)
    m.push(rx(-9), (0, 0, 0), (0, 4, 4))
    m.box((0, 4.4, 20), (11.4, 4.6, 17), 'door', 3.6)
    m.ell((0, .8, 20.5), (8.6, 4.4, 14.4), 'blue_' if kind < 2 else 'dark')
    if kind < 2:
        s = 1 if kind else -1
        m.ell((s * 1.2, -4.0, 29.5), (3.0, 1.6, 3.6), 'dark'); m.cap((-3.4, -3.6, 22.6), (3.4, -3.6, 22.6), 2.2, 2.2, 'dark', 1.5, 'x'); m.cap((0, -3.6, 21), (0, -3.0, 11), 3.0, 2.0, 'dark', 1.5, 'x')
        m.cap((s * 4, -3.2, 23), (s * 3.2, -3.8, 14), 1.4, 1.1, 'dark')
    else:
        for x, z, a in ((-5, 28, 30), (4, 31, -20), (6, 14, 60), (-6, 13, -50)): m.box((x, -1.6, z), (2.6, .5, 1.6), 'door', .2, ry(a))
    m.cap((-6, 3, 37.5), (6, 3, 37.5), 1.6, 1.6, 'steel'); m.box((0, -1.6, 4.6), (4, 1, 1.2), 'l_blue' if kind < 2 else 'l_red', .3)
    m.pop()
    for x in (-9, 9): m.cap((x, 6, 34), (x * .9, 9, 3), 1.2, 1.2, 'steel')
    return render(m, 46, 66, 23, 47), (7, 25)


def bunk(half):
    """Half a bed: 0 with the pillow, 1 the foot of it."""
    m = Model(); s = -1 if half == 0 else 1
    m.box((0, 0, 4), (16, 10.5, 3), 'steel', .8)
    m.box((0, 0, 8), (16 if half else 15.4, 9.8, 2.4), 'white', 1.4)
    if half == 0: m.ell((-8.5, 0, 11), (4.8, 7.4, 2.4), 'white'); m.box((8, -.4, 10), (8.4, 10.2, 1.4), 'cargo', 1.0); m.cap((0, -8, 11), (1, 8, 11.4), 1.5, 1.3, 'white')
    else: m.box((-2, -.4, 10), (14, 10.2, 1.4), 'cargo', 1.0); m.cap((4, -9, 10), (9, 5, 11.4), 1.8, 1.0, 'cargo')
    m.box((s * 15, 0, 9), (1.1, 10.8, 7), 'steel', .5)
    return render(m, 44, 48, 22, 30), (6, 8)


for i in range(3): SPRITES['pod_%d' % i] = lambda i=i: pod(i)
for i in range(2): SPRITES['bunk_%d' % i] = lambda i=i: bunk(i)


# ---------------------------------------------------------------- large and turning: the goods on the workbench, the wrecks on the monitors

TURNS = (-30, -15, 0, 15, 30)


def upright(a): return rx(-40) @ rz(a) @ rx(40)            # about the axis that stands upright on the screen


def turning(fn, a, *args, size=None):
    def f():
        global icon
        keep = icon
        Model.turned = upright(a)
        if size: icon = lambda m, zoom=1.0: render(m, 72, 72, 36, 36, ground=False, ss=4, zoom=size * zoom)
        try: r = fn(*args)
        finally: icon = keep; Model.turned = None
        return r if isinstance(r, tuple) else (r, (0, 0))
    return f


for k in ('remote', 'gloves', 'torch', 'rebreather', 'baton', 'still', 'crowbar', 'cell', 'pack', 'blast', 'suit', 'plating'):
    for i, a in enumerate(TURNS): SPRITES['big_%s_%d' % (k, i)] = turning(globals()['ic_' + k], a, size=2.05)
for q in range(5):
    for i, a in enumerate(TURNS): SPRITES['spin_%d_%d' % (q, i)] = turning(wreck, a * .9, q)
