#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Every sound in the game, made here from nothing and packed into draw/sounds.c as 4-bit ADPCM. Needs numpy.
WAVs to listen to go to build-sounds/. The Dot's speaker is silent below 400 Hz, so each sound carries its
character above 500 Hz; the weight underneath is for headphones and PC speakers."""
import os, sys, wave
import numpy as np

R = 24000
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
rng = np.random.default_rng(28)


def n(sec): return int(sec * R)
def t(sec): return np.arange(n(sec)) / R
def noise(sec): return rng.standard_normal(n(sec))
def pad(x, sec): return np.concatenate([x, np.zeros(max(0, n(sec) - len(x)))])
def norm(x, peak=1.0): return x * (peak / (np.max(np.abs(x)) + 1e-9))
def sat(x, k): return np.tanh(x * k) / np.tanh(k)


def env(sec, attack, decay, hold=0.0):
    s = t(sec)
    return np.minimum(1, s / max(attack, 1e-4)) * np.exp(-np.maximum(0, s - attack - hold) / decay)


def band(x, lo, hi, soft=0.25):
    """Band-pass with smooth edges, soft in octaves."""
    f = np.fft.rfftfreq(len(x), 1 / R) + 1e-6
    g = 1 / (1 + np.exp(-(np.log2(f / lo)) / soft * 2)) / (1 + np.exp((np.log2(f / hi)) / soft * 2))
    return np.fft.irfft(np.fft.rfft(x) * g, len(x))


def sweep_band(x, lo0, lo1, width, frame=512):
    """A band that glides from lo0 to lo1 Hz, width in octaves."""
    out, win, hop = np.zeros(len(x) + frame), np.hanning(frame), frame // 4
    f = np.fft.rfftfreq(frame, 1 / R) + 1e-6
    for i in range(0, len(x) - frame, hop):
        c = lo0 * (lo1 / lo0) ** (i / max(1, len(x) - frame))
        out[i:i + frame] += np.fft.irfft(np.fft.rfft(x[i:i + frame] * win) * np.exp(-(np.log2(f / c) / width) ** 2 * 3)) * win
    return out[:len(x)]


def tone(f0, f1, sec, shape='sine', vib=0, rate=6):
    s = t(sec)
    f = f0 * (f1 / f0) ** (s / sec) * (1 + vib * np.sin(2 * np.pi * rate * s))
    p = np.cumsum(f) / R
    return np.sin(2 * np.pi * p) if shape == 'sine' else sum(np.sin(2 * np.pi * p * k) / k for k in range(1, 9))


def metal(f, sec, decay, bright=0.6, count=11, detune=0.0):
    """A struck steel plate: inharmonic partials, the high ones dying first."""
    s, out = t(sec), np.zeros(n(sec))
    for k in range(count):
        fk = f * (1 + 0.62 * k + 0.095 * k * k) * (1 + rng.uniform(-.02, .02) + detune)
        if fk > R * 0.45: break
        out += bright ** k * np.sin(2 * np.pi * fk * s + rng.uniform(0, 6.28)) * np.exp(-s / (decay / (1 + 0.45 * k)))
    return out * np.minimum(1, s / 0.0008)


def room(x, tail=0.7, wet=0.35, dark=3500, pre=0.012):
    """A steel corridor: early slaps, then a dense tail with a little ring of its own."""
    ir = noise(tail) * np.exp(-t(tail) / (tail / 5.5))
    ir = band(ir, 260, dark, 0.5) + 0.25 * band(ir, 780, 1150, 0.12)
    for d, g in ((0.011, .8), (0.019, -.6), (0.031, .5), (0.047, -.35)): ir[n(d)] += g * 9
    y = np.concatenate([x, np.zeros(n(tail + pre))])
    k = len(y) + len(ir)
    w = np.fft.irfft(np.fft.rfft(np.concatenate([np.zeros(n(pre)), x]), k) * np.fft.rfft(ir, k), k)[:len(y)]
    return y + norm(w, wet * np.max(np.abs(x)))


def mix(*parts):
    """(start seconds, gain, samples)..."""
    out = np.zeros(max(n(a) + len(x) for a, _, x in parts))
    for a, g, x in parts: out[n(a):n(a) + len(x)] += g * x
    return out


def boom(sec, f=70, k=3): return sat(tone(f * 2.6, f * .7, sec) * env(sec, .002, sec / 4), k)


def voice(f0, f1, sec, rough=.5, formants=((620, .22), (1250, .2), (2500, .25)), breath=.4):
    """Something alive: a torn throat through three resonances."""
    s = t(sec)
    knots = np.arange(0, n(sec) + 400, 400)
    jit = np.interp(np.arange(n(sec)), knots, rng.uniform(1 - .18 * rough, 1 + .18 * rough, len(knots)))
    p = np.cumsum(f0 * (f1 / f0) ** (s / sec) * jit) / R
    src = 2 * (p % 1) - 1 + .7 * (2 * ((p * 1.48) % 1) - 1)
    src = src * (1 + rough * np.sign(np.sin(2 * np.pi * (31 + 9 * np.sin(s * 5)) * s))) + breath * noise(sec) * 2
    return norm(sum(band(src, f * 2 ** -w, f * 2 ** w, .12) * g for (f, w), g in zip(formants, (1, .8, .5))))


def loop(x, fade):
    k = n(fade)
    r = np.linspace(0, 1, k)
    y = x[:-k].copy()
    y[:k] = y[:k] * np.sqrt(r) + x[-k:] * np.sqrt(1 - r)
    return y


S = {}
for i in range(4):
    b = 1 + .08 * i
    S['step%d' % i] = room(mix((0, .8, band(noise(.05), 700 * b, 2600) * env(.05, .001, .012)), (0, .5, metal(410 * b, .12, .03, .5)),
                               (.045, .35, band(noise(.05), 1500, 4200) * env(.05, .004, .012)), (0, .5, boom(.08, 90, 1))), .3, .25)
S['bump'] = room(mix((0, 1, metal(330, .2, .05, .55)), (0, .7, boom(.12, 80))), .3, .25)
S['door_open'] = room(mix((0, .9, sweep_band(noise(.34), 900, 2600, .8) * env(.34, .03, .14)), (0, .6, metal(520, .12, .04)),
                          (.26, 1, metal(360, .3, .08, .6)), (.26, .8, boom(.16, 75))), .5, .3)
S['door_shut'] = room(mix((0, .7, sweep_band(noise(.2), 2400, 900, .8) * env(.2, .02, .1)), (.17, 1.2, metal(290, .5, .14, .66)),
                          (.17, 1.2, boom(.25, 62, 4)), (.17, .8, band(noise(.08), 900, 3800) * env(.08, .001, .02))), .8, .45)
S['search'] = room(mix(*[(a, g, band(noise(.09), 900, 3400) * env(.09, .008, .025)) for a, g in ((0, .6), (.11, .9), (.2, .5), (.31, .8))],
                       (0, .5, metal(610, .1, .03)), (.36, .9, metal(450, .25, .06))), .35, .25)
S['pickup'] = room(mix((0, .8, metal(1180, .3, .09, .35, 4)), (.07, 1, metal(1770, .4, .13, .3, 4)), (0, .3, band(noise(.03), 2000, 6000) * env(.03, .001, .01))), .4, .22)
S['hide'] = room(mix((0, .7, sweep_band(noise(.22), 1400, 700, .7) * env(.22, .03, .1)), (.2, 1, metal(480, .25, .05, .5)),
                     (.42, .35, band(noise(.5), 700, 2300) * env(.5, .16, .12))), .25, .15)
S['use'] = mix((0, 1, sweep_band(noise(.4), 3200, 900, .7) * env(.4, .02, .13)), (.3, .5, metal(990, .3, .09, .3, 3)))
S['terminal'] = room(mix(*[(.07 * i, .7, band(tone(f, f, .06, 'saw'), 500, 3600) * env(.06, .002, .03)) for i, f in enumerate((990, 1485, 1320, 1980))],
                         (0, .25, band(noise(.4), 1800, 5000) * env(.4, .05, .1))), .25, .15)
for i, (f, c) in enumerate(((1040, 1), (1180, 2), (1390, 3))):          # the tracker: sonar, closer is higher and tighter
    S['ping%d' % (i + 1)] = room(mix(*[(.105 * k, 1 - .12 * k, (tone(f, f * .985, .16) + .35 * tone(f * 2.01, f * 2, .16)) * env(.16, .002, .04)) for k in range(c)]),
                                 .9 - .2 * i, .5 - .1 * i, 4200)
S['force'] = room(mix((0, 1, sweep_band(noise(.5), 700, 1500, .35) * env(.5, .1, .16) * (1 + .8 * np.sign(np.sin(2 * np.pi * 47 * t(.5))))),
                      (.1, .8, metal(260, .5, .16, .7, detune=.04)), (.4, .9, boom(.15, 70))), .6, .35)
S['break'] = room(mix((0, 1.3, boom(.3, 58, 5)), (0, 1.1, metal(235, .7, .2, .72)), (0, 1, band(noise(.14), 600, 3600) * env(.14, .001, .035)),
                      (.09, .5, metal(410, .4, .1, .7))), 1.0, .5)
S['notice'] = room(mix((0, 1, voice(210, 520, .55, .9)), (.1, .6, voice(420, 900, .5, .6)), (0, .5, boom(.4, 55))), .9, .5)
S['windup'] = room(mix((0, .8, voice(150, 330, .5, .8) * np.linspace(.2, 1, n(.5))), (0, .6, sweep_band(noise(.5), 700, 3000, .4) * np.linspace(0, 1, n(.5)) ** 2)), .3, .2)
S['miss'] = room(mix((0, 1, sweep_band(noise(.24), 3200, 900, .5) * env(.24, .03, .06)), (.1, .5, metal(700, .25, .06, .6))), .4, .3)
S['hit'] = room(mix((0, 1.4, boom(.3, 66, 5)), (0, 1.1, band(noise(.12), 700, 4200) * env(.12, .001, .03)), (.03, .8, voice(330, 190, .4, 1)),
                    (0, .6, metal(380, .4, .1, .6))), .6, .3)
S['shot'] = room(mix((0, 1.6, sat(band(noise(.2), 500, 6500) * env(.2, .0008, .03), 4)), (0, 1.5, boom(.35, 60, 6)), (.05, .3, metal(900, .3, .07))), 1.6, .55)
S['stun'] = room(mix((0, .9, voice(520, 240, .45, .8)), (0, .7, metal(640, .4, .12, .6)), (0, .7, boom(.2, 80))), .5, .3)
S['noisemaker'] = room(mix((0, .7, metal(870, .1, .03)), (.09, .6, metal(980, .1, .03)), *[(.16 + .13 * i, 1, band(tone(f, f * .97, .1, 'saw'), 500, 3600) * env(.1, .002, .06))
                           for i, f in enumerate((1560, 1180, 1560, 1180, 1560))]), .8, .4)
S['vent'] = room(mix(*[(a, g, metal(f, .16, .045, .62)) for a, g, f in ((0, .8, 520), (.09, .6, 610), (.15, .7, 480), (.27, .9, 550), (.33, .5, 640))],
                     (.1, .4, sweep_band(noise(.5), 1200, 2300, .6) * env(.5, .1, .12))), .9, .55, 2600)
S['wake'] = room(mix((0, .7, voice(95, 140, .9, .4, breath=1.2) * env(.9, .3, .25)), (.55, 1, voice(170, 280, .5, .9))), .8, .4)
S['power_cut'] = room(mix((0, 1, tone(1250, 95, 1.1, 'saw') * env(1.1, .01, .42) * .6), (0, 1, boom(.4, 55)), (.75, .9, metal(210, .9, .3, .7)), (1.0, .8, boom(.4, 45))), 1.3, .5)
S['alarm'] = room(mix((0, 1, band(tone(760, 990, .42, 'saw'), 600, 3400) * env(.42, .02, 9)), (.46, 1, band(tone(990, 740, .42, 'saw'), 600, 3400) * env(.42, .02, 9))), 1.4, .7, 2400)
S['air_low'] = mix(*[(a, 1, (tone(1320, 1310, .13) + .3 * tone(2640, 2630, .13)) * env(.13, .003, .06)) for a in (0, .17)], (.42, .5, band(noise(.5), 800, 2600) * env(.5, .18, .1)))
S['death'] = room(mix((0, 1.4, boom(.5, 52, 5)), (0, 1, voice(420, 120, 1.1, 1) * env(1.1, .02, .5)), (.4, .6, tone(620, 130, 1.4, 'saw') * env(1.4, .2, .4) * .5)), 1.8, .6)
S['win'] = room(mix(*[(.13 * i, .8, (tone(f, f, 1.3 - .13 * i) + .4 * tone(f * 2, f * 2, 1.3 - .13 * i)) * env(1.3 - .13 * i, .01, .38)) for i, f in enumerate((440, 660, 880, 1320))],
                    (.5, .4, sweep_band(noise(.7), 900, 3000, .6) * env(.7, .2, .2))), 1.2, .45)
S['menu'] = (metal(1500, .05, .012, .3, 3) + .4 * band(noise(.05), 2000, 6000) * env(.05, .001, .006))
S['steam'] = room(mix((0, 1.3, metal(420, .2, .05)), (0, 1.2, sweep_band(noise(1.5), 3600, 1700, 1.1) * env(1.5, .008, .5)), (0, .7, tone(1900, 1500, .8, vib=.01, rate=17) * env(.8, .05, .2) * .35),
                      (0, .9, boom(.25, 70))), .6, .25)
hum = sum(np.sin(2 * np.pi * 100 * k * t(.7)) / k for k in (1, 2, 3, 5, 7, 9, 11, 14))
S['switch'] = room(mix((0, 1, metal(560, .1, .03)), (.04, 1, boom(.12, 80)), (.06, .5, norm(sat(hum, 2)) * env(.7, .03, .22))), .3, .2)
crackle = noise(.6) * (rng.random(n(.6)) > .985)
S['shock'] = room(mix((0, 1, norm(band(np.convolve(crackle, np.exp(-np.arange(90) / 14))[:n(.6)], 900, 7000)) * env(.6, .001, .2)),
                      (0, .7, sat(band(hum[:n(.4)], 300, 5000), 6) * env(.4, .002, .13)), (0, .6, boom(.2, 90))), .4, .25)
S['push'] = room(mix((0, 1, sweep_band(noise(.3), 750, 1100, .35) * env(.3, .05, .1) * (1 + .6 * np.sin(2 * np.pi * 38 * t(.3)))), (.02, .5, metal(310, .25, .07, .6)), (0, .4, boom(.2, 60, 1))), .4, .25)
S['blast'] = room(mix((0, 2, boom(.9, 48, 8)), (0, 1.6, sat(band(noise(.7), 300, 5200) * env(.7, .001, .13), 3)), (.1, .8, sweep_band(noise(1.1), 2600, 500, 1) * env(1.1, .05, .3)),
                      *[(.25 + .11 * i + rng.uniform(0, .05), .35, metal(rng.uniform(600, 1500), .2, .05)) for i in range(6)]), 1.8, .5)
S['lever'] = room(mix((0, 1.1, metal(300, .3, .08, .65)), (0, .9, boom(.2, 70)), *[(.3 + .28 * i, .8, band(tone(1250, 1240, .17, 'saw'), 500, 3600) * env(.17, .004, 9)) for i in range(3)]), .7, .35)
S['breach'] = room(mix((0, 1.8, boom(.8, 45, 7)), (0, 1.1, metal(190, .9, .28, .75)), (.04, 1.4, sweep_band(noise(1.9), 700, 3600, 1.2) * env(1.9, .1, .55))), 1.0, .3)
S['crush'] = room(mix((0, 1.5, boom(.3, 60, 6)), (0, 1.2, metal(250, .5, .13, .7)), (.02, 1, band(noise(.16), 900, 3000) * env(.16, .001, .04)), (.08, .8, voice(480, 200, .45, 1))), .8, .4)
S['hurt'] = room(mix((0, 1, voice(560, 260, .42, 1)), (0, .6, band(noise(.09), 900, 4000) * env(.09, .001, .02))), .6, .35)
S['kill'] = room(mix((0, 1.1, voice(620, 90, 1.3, 1) * env(1.3, .01, .5)), (.1, .6, voice(900, 160, 1.0, 1) * env(1.0, .01, .35)), (.85, 1.2, boom(.4, 52, 4))), 1.4, .5)
S['mine'] = room(mix((0, .8, tone(2300, 2300, .04)), (.05, 1.7, boom(.5, 58, 7)), (.05, 1.4, sat(band(noise(.4), 500, 6000) * env(.4, .001, .07), 4))), 1.2, .45)
S['lure'] = room(mix(*[(.16 * i, 1, band(tone(f, f, .13, 'saw'), 700, 3200) * env(.13, .004, 9)) for i, f in enumerate((880, 1175, 880, 1175))]), 1.3, .65, 2600)
S['bolt'] = room(mix(*[(a, 1, metal(f, .3, .07, .66)) for a, f in ((0, 330), (.13, 310), (.3, 270))], *[(a, 1, boom(.12, 75)) for a in (0, .13, .3)]), .8, .45)
S['breaker'] = room(mix((0, 1.2, metal(280, .3, .08, .68)), (0, 1.1, boom(.2, 70, 4)), (.1, .6, norm(sat(hum, 2)) * np.minimum(1, t(.7) / .3) * env(.7, .3, .16)), (.35, .4, tone(660, 1320, .35) * env(.35, .15, .08))), .7, .35)
S['weight'] = room(mix((0, 1.1, metal(300, .3, .07, .6)), (0, 1, boom(.2, 65)), (.18, .7, metal(990, .4, .12, .3, 4)), (.28, .7, metal(1320, .4, .14, .3, 4))), .6, .35)
S['salvage'] = room(mix(*[(.045 * i, .9, metal(f, .22, .06, .4, 5)) for i, f in enumerate((1320, 1760, 2220, 2640))]), .35, .22)
S['baton'] = S['shock'][:n(.45)] * np.linspace(1, 0, n(.45)) ** .5
S['fire'] = room(mix((0, 1, sweep_band(noise(.9), 700, 1500, 1.2) * env(.9, .05, .3)), (0, .8, boom(.35, 60, 2)),
                     *[(.12 + rng.uniform(0, .7), rng.uniform(.4, 1), band(noise(.03), 1200, 5000) * env(.03, .0008, .006)) for _ in range(12)]), .7, .3)
S['crack'] = room(mix(*[(a, g, metal(f, .14, .03, .7) + .8 * band(noise(.14), 900, 3600) * env(.14, .001, .018)) for a, g, f in ((0, 1, 310), (.09, .7, 420), (.2, .9, 280))],
                      (.05, .7, voice(120, 90, .5, .7, ((560, .15), (940, .15), (1500, .2)), .3) * env(.5, .05, .2))), .7, .4)
S['fall'] = room(mix((0, 1.4, metal(210, .5, .14, .72)), (0, 1.2, boom(.4, 55, 5)), (.08, 1, sweep_band(noise(1.2), 2600, 600, .8) * env(1.2, .1, .4)),
                     *[(.3 + .13 * i, .5 - .06 * i, metal(700 - 60 * i, .2, .05)) for i in range(6)]), 1.6, .6, 2600)
# the ship itself
for i, (f, d) in enumerate(((170, 1.6), (240, 1.2), (130, 2.0))):       # hull creaks, far off
    c = voice(f * .55, f * .8, d, .5, ((520 + 80 * i, .1), (930, .1), (1490, .1)), .08) * np.sin(np.pi * t(d) / d) ** 2
    S['creak%d' % i] = room(c, 2.0, .9, 1900, .03)
S['drip'] = room(tone(1900, 2500, .05) * env(.05, .001, .012), 1.8, .8, 3000)
S['heart'] = mix((0, 1, boom(.16, 58, 2)), (0, .9, norm(band(noise(.07), 560, 950) * env(.07, .006, .018))), (.2, .75, boom(.16, 52, 2)), (.2, .65, norm(band(noise(.07), 540, 880) * env(.07, .006, .018))))
L = 6.0
s = t(L + 1)
air = band(noise(L + 1), 350, 900, .4) * .5 + band(noise(L + 1), 60, 200, .4) * .9
drone = sum(np.sin(2 * np.pi * f * s + 2 * np.sin(2 * np.pi * r * s)) * g for f, r, g in ((55, .11, .9), (82.4, .07, .6), (110.6, .13, .5), (523, .09, .07), (659, .17, .05), (784.7, .06, .05)))
S['loop_ship'] = loop(norm(air, .55) + norm(drone, .8), 1)
strings = sum(tone(f, f * (1 + rng.uniform(-.01, .01)), L + 1, vib=.006, rate=rng.uniform(4, 7)) * (1 + .5 * np.sin(2 * np.pi * rng.uniform(.2, .5) * s)) for f in (622, 659, 932, 988, 1245, 1319))
S['loop_dread'] = loop(norm(strings, .7) + norm(sweep_band(noise(L + 1), 900, 1300, .3), .4), 1)

# the listener on its stilts: dry timber takes the weight, then the tip knocks on the deck; new sounds go last, so that the dice fall as before for the others
for i, (f, k) in enumerate(((310, 1.0), (255, .86))):
    grain = band(tone(f * 2.2, f * 3.1, .34, 'saw', .05, 23) * (1 + .9 * np.sign(np.sin(2 * np.pi * (37 + 60 * t(.34)) * t(.34)))), 620 * k, 2300 * k)
    S['stilt%d' % i] = room(mix((0, .8, norm(grain) * np.sin(np.pi * t(.34) / .34) ** 1.5), (.3, 1.2, band(noise(.05), 700 * k, 2100 * k) * env(.05, .0008, .009)),
                                (.3, .8, metal(520 * k, .12, .02, .4, 4)), (.3, .5, boom(.1, 85, 2))), .6, .3)
# the mimic: a lid thrown open with something wet behind it; and the click it cannot keep in
S['lid'] = room(mix((0, 1.1, metal(430, .2, .04, .6)), (.03, .9, norm(sweep_band(noise(.22), 900, 2600, .4) * env(.22, .04, .08))), (.2, 1.3, metal(300, .4, .1, .68)), (.2, 1, boom(.2, 70, 4)),
                    (.24, .9, voice(300, 620, .45, .9))), .6, .35)
S['lid_click'] = room(mix((0, 1, metal(1250, .05, .008, .45, 5)), (.075, .6, metal(1080, .05, .008, .45, 5)), (0, .4, band(noise(.02), 1500, 5000) * env(.02, .0005, .004))), .25, .2)

LOUD = {'lid_click': .3, 'lid': .7, 'stilt': .5, 'step': .30, 'menu': .28, 'ping': .55, 'creak': .30, 'drip': .22, 'loop_ship': .30, 'loop_dread': .30, 'heart': .75, 'search': .5, 'push': .5,
        'bump': .45, 'pickup': .55, 'salvage': .5, 'door': .62, 'hide': .5, 'use': .5, 'terminal': .42, 'alarm': .32, 'miss': .55, 'vent': .6}
STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190,
        209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272,
        2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500,
        20350, 22385, 24623, 27086, 29794, 32767]
MOVE = [-1, -1, -1, -1, 2, 4, 6, 8]


def adpcm(x, p=0, k=0):
    out, back = [], np.zeros(len(x))
    for i, v in enumerate(x):
        d, st, c = int(v) - p, STEP[k], 0
        if d < 0: c, d = 8, -d
        if d >= st: c |= 4; d -= st
        if d >= st >> 1: c |= 2; d -= st >> 1
        if d >= st >> 2: c |= 1
        q = (st >> 3) + (st if c & 4 else 0) + (st >> 1 if c & 2 else 0) + (st >> 2 if c & 1 else 0)
        p = max(-32768, min(32767, p - q if c & 8 else p + q))
        k = max(0, min(88, k + MOVE[c & 7]))
        out.append(c)
        back[i] = p
    if len(out) & 1: out.append(0)
    return [out[i] | out[i + 1] << 4 for i in range(0, len(out), 2)], back, p, k


os.makedirs(os.path.join(ROOT, 'build-sounds'), exist_ok=True)
data, table, total = [], [], 0
for name, x in S.items():
    x = band(x, 28, 10500, .3)
    peak = next((v for k, v in LOUD.items() if name.startswith(k)), .85)
    if not name.startswith('loop'):
        quiet = np.nonzero(np.abs(x) > .004 * np.max(np.abs(x)))[0]
        x = x[:quiet[-1] + 1]
        f = min(len(x), n(.03))
        x[-f:] *= np.linspace(1, 0, f) ** 2
        x[:24] *= np.linspace(0, 1, 24)
    x = norm(x, peak) * 32000
    if len(x) & 1: x = x[:-1]
    if name.startswith('loop'):         # start where the end leaves off, so that the seam cannot be heard
        p, k = adpcm(x)[2:]
        for _ in range(2): first = p, k; p, k = adpcm(x, p, k)[2:]
    else:                               # the step size that follows the attack best
        first = 0, min(range(0, 89, 4), key=lambda k: np.sum((adpcm(x[:200], 0, k)[1] - x[:200]) ** 2))
    code, back = adpcm(x, *first)[:2]
    spec = np.abs(np.fft.rfft(back)) ** 2
    high = spec[np.fft.rfftfreq(len(back), 1 / R) > 480].sum() / spec.sum()
    table.append((name, total, len(x), high, first))
    data += code
    total += len(code)
    with wave.open(os.path.join(ROOT, 'build-sounds', name + '.wav'), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(R)
        w.writeframes(np.clip(back, -32768, 32767).astype('<i2').tobytes())
    print('%-12s %5.2f s  above 480 Hz: %3d%%  noise %5.1f dB' % (name, len(x) / R, high * 100, 10 * np.log10(np.mean((back - x) ** 2) / np.mean(x ** 2))))
head = '/* SPDX-License-Identifier: GPL-3.0-or-later */\n/* Generated by tools/render_sfx.py. Do not edit. */\n'
with open(os.path.join(ROOT, 'draw', 'sounds.h'), 'w') as f:
    f.write(head + '#pragma once\n#include <stdint.h>\n#define SOUND_RATE %d\n\ntypedef enum {\n' % R)
    f.write(''.join('    SND_%s,\n' % a[0].upper() for a in table) + '    SND_COUNT\n} Sound;\n\n')
    f.write('typedef struct { uint32_t at, len; int16_t pred; uint8_t step; } Clip;   /* bytes into sound_data; samples, two to a byte; ADPCM start */\n')
    f.write('extern const Clip sound_clip[SND_COUNT];\nextern const uint8_t sound_data[];\n')
with open(os.path.join(ROOT, 'draw', 'sounds.c'), 'w') as f:
    f.write(head + '#include "sounds.h"\n\nconst Clip sound_clip[SND_COUNT] = {\n')
    f.write(''.join('    { %d, %d, %d, %d },   /* %s */\n' % (a, l, *st, nm) for nm, a, l, _, st in table) + '};\n\nconst uint8_t sound_data[] = {\n')
    for i in range(0, len(data), 40): f.write(','.join(map(str, data[i:i + 40])) + ',\n')
    f.write('};\n')
print(len(table), 'sounds,', total // 1024, 'kB')
