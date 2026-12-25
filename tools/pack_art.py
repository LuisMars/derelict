#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""art/*.png -> draw/sprites.c and draw/sprites.h. Needs Pillow; the output is committed.
Sprites keep their own size and are cut to what is drawn; x, y say where that lands from the tile's corner.
Pictures in LA are effects: one byte a pixel, cover in the high four bits and shade in the low four."""
import os, sys
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import render3d
from models3d import MAT, OUTLINE_COLOUR, SCENERY       # the ramps, so that the palette keeps their order

LEVELS = 16

SHADE = 253                                     # and up: a shadow, three strengths
pal = [None, OUTLINE_COLOUR]
scenery = {OUTLINE_COLOUR}
pictures = sorted(render3d.load(os.environ.get('ART', os.path.join(ROOT, 'art'))).items())
seen = set()                                    # only colours that some sprite has: there is room for 251
for name, (im, _) in pictures:
    if im.shape[2] == 4 and not name.startswith(('room_', 'title_')) and name != 'ground': seen |= set(map(tuple, np.unique(im[im[:, :, 3] == 255][:, :3], axis=0).tolist()))
for name, (colours, *_) in list(MAT.items()):
    for c in colours:
        if c not in pal and c in seen: pal.append(c)
        if name in SCENERY: scenery.add(c)
index = {c: i for i, c in enumerate(pal) if c}

KINDS = ('airlock', 'corridor', 'medbay', 'quarters', 'cargo', 'engine', 'lab', 'bridge', 'galley', 'cryo', 'core')     # as RoomKind, from 1

data, sprites, effects, rooms, scenes, large = bytearray(), [], [], {}, {}, []
used = set()
for name, (im, (ax, ay)) in pictures:
    h, w = im.shape[:2]
    if name.startswith('room_'):
        rooms[name[5:]] = im
        continue
    if name.startswith('title_') or name == 'ground':
        scenes[name] = im
        continue
    if name.startswith(('big_', 'spin_')):
        large.append((name, im))
        continue
    if im.shape[2] == 2:
        px = [(a >> 4) << 4 | l >> 4 if a >= 16 else 0 for l, a in im.reshape(-1, 2).tolist()]
    else:
        px = []
        for r, g, b, a in im.reshape(-1, 4).tolist():
            if a == 255:
                if (r, g, b) not in index:
                    pal.append((r, g, b)); index[(r, g, b)] = len(pal) - 1
                px.append(index[(r, g, b)])
                used.add(px[-1])
            else:
                px.append(0 if a == 0 else SHADE + (a > 100) + (a > 150))
    rows = [y for y in range(h) if any(px[y * w:y * w + w])]
    cols = [x for x in range(w) if any(px[x::w])]
    x0, x1, y0, y1 = cols[0], cols[-1] + 1, rows[0], rows[-1] + 1
    assert x1 - x0 < 256 and y1 - y0 < 256 and -128 <= x0 - ax < 128 and -128 <= y0 - ay < 128, name
    (effects if im.shape[2] == 2 else sprites).append((name, x1 - x0, y1 - y0, x0 - ax, y0 - ay, len(data)))
    for y in range(y0, y1): data += bytes(px[y * w + x0:y * w + x1])
assert len(pal) <= SHADE and scenes, len(pal)


def rgb565(r, g, b):
    r, g, b = (min(255, max(0, int(v + .5))) for v in (r, g, b))
    return (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)


def grey(c, k):                                 # k: how much of the colour is taken away
    y = 0.3 * c[0] + 0.55 * c[1] + 0.15 * c[2]
    return [v + (y - v) * k for v in c]


def mem(c):                                     # the room beyond the light: dim, cool, and still clear
    return rgb565(*(v * m for v, m in zip(grey(c, .45), (.50, .68, .94))))


rows = [lambda c, f=(k + 1) / 8: rgb565(*(v * f for v in c)) for k in range(8)]    # things with their own colours, fading
rows += [mem, lambda c: rgb565(c[0] * .64, c[1] * .71, c[2] * .80),                    # scenery out of the light; what you can use there
         lambda c: rgb565(*(v + (255 - v) * .78 for v in c))]                         # struck: nearly white

# The large turning pictures: 15 colours each at the most, the best of its own, and 4 bits a pixel. All frames of one thing share them.
large_pics, large_data = [], bytearray()
groups = {}
for name, im in large: groups.setdefault(name[:-2], []).append((name, im))
for g in sorted(groups):
    count = {}
    for name, im in groups[g]:
        for c in map(tuple, im[im[:, :, 3] == 255][:, :3].tolist()): count[c] = count.get(c, 0) + 1
    keep = sorted(count, key=count.get, reverse=True)
    lab = lambda c: np.cbrt(np.array(c) / 255 + .01) * 100
    while len(keep) > 15:                       # let the pair go that will be missed the least
        P = np.array([lab(c) for c in keep]); D = ((P[:, None] - P[None]) ** 2).sum(2); np.fill_diagonal(D, 1e9)
        n = np.array([count[c] for c in keep]); D = D * np.minimum(n[:, None], n[None]); i, j = np.unravel_index(D.argmin(), D.shape)
        a, b = (i, j) if count[keep[i]] >= count[keep[j]] else (j, i)
        count[keep[a]] += count[keep[b]]; keep.pop(b)
    to = {}
    for name, im in groups[g]:
        a = im[:, :, 3] == 255; ys, xs = np.nonzero(a); y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
        w = (x1 - x0 + 1) & ~1; px4 = []
        for y in range(y0, y1):
            for x in range(x0, x0 + w):
                if x >= im.shape[1] or not a[y, x]: px4.append(0); continue
                c = tuple(im[y, x, :3].tolist())
                if c not in to: to[c] = 1 + min(range(len(keep)), key=lambda i: ((lab(c) - lab(keep[i])) ** 2).sum())
                px4.append(to[c])
        large_pics.append((name, w, y1 - y0, int(x0) - im.shape[1] // 2, int(y0) - im.shape[0] // 2, len(large_data), [0] + [index[c] for c in keep] + [0] * (15 - len(keep))))
        large_data += bytes(p | q << 4 for p, q in zip(px4[::2], px4[1::2]))


# The rooms have 32 colours each and a byte a pixel: colour << 3 | the way it faces.
import rooms3d                                  # noqa: E402  its materials join MAT only now, after the sprites' palette
room_data, tiles, room_pal, T = bytearray(), [], [], render3d.TILE
for k in KINDS:
    colours, own = [], set()
    gain = {}                                   # walls and pipes may shine more than the deck, which must stay calm
    for n in ('wdapg'):
        for c in MAT[k + '_' + n][0]:
            if c not in colours: colours.append(c); gain[c] = {'w': 1.7, 'p': 1.4}.get(n, 1.0)
    own = set(MAT[k + '_g'][0])
    # every deck is equally bright under the torch, so that whatever stands on it is equally clear
    lum = max(float(np.median(((rooms[k][y * T:y * T + T, x * T:x * T + T, :3].reshape(-1, 3) / 255 * .80 * np.array([1.22, .97, .70])) ** 2.2) @ np.array([.2126, .7152, .0722])))
              for y in (2, 5, 8) for x in (2, 5, 8) if k != 'core' or (x, y) != (5, 5))         # not the hub under the core
    level = min(1.6, (.0205 / lum) ** (1 / 2.2))
    for c in MAT[k + '_d'][0]: gain[c] = level
    for c in MAT['top'][0]:
        if c not in colours: colours.append(c); gain[c] = 1.5
    sheet = rooms[k].copy()
    g = np.zeros(sheet.shape[:2], bool)
    for c in own: g |= (sheet[:, :, :3] == c).all(2)
    thin = g[1:-1, 1:-1] & ((~g[1:-1, :-2] & ~g[1:-1, 2:]) | (~g[:-2, 1:-1] & ~g[2:, 1:-1])) if k in ('engine', 'cryo') else np.zeros((1, 1), bool)
    if k in ('engine', 'cryo'): sheet[1:-1, 1:-1][thin] = (*MAT[k + '_d'][0][0], 248)           # light leaking through a seam one pixel wide
    im = sheet.reshape(-1, 4)
    seen = sorted(set(map(tuple, im[:, :3].tolist())))
    if k + '_i' in MAT:                         # what only one room has
        for c in MAT[k + '_i'][0]:
            if c not in colours: colours.append(c); gain[c] = level * .8
        colours = [c for c in colours if c in seen]
    assert len(colours) <= 32 and set(seen) <= set(colours), (k, len(colours), set(seen) - set(colours))
    at = {c: i for i, c in enumerate(colours)}
    whole = np.array([at[(r, g, b)] << 3 | (a & 7) for r, g, b, a in im.tolist()], np.uint8).reshape(rooms[k].shape[:2])
    for y in range(11):                         # tile by tile: with 16 different pixels or fewer, 4 bits do
        for x in range(11):
            cell = whole[y * T:y * T + T, x * T:x * T + T].reshape(-1)
            few = sorted(set(cell.tolist()))
            while 16 < len(few) <= 26:          # a few odd pixels too many: the rarest take the nearest other shade, if one is near
                many = np.bincount(cell, minlength=256); v = min(few, key=lambda q: many[q])
                rgb_ = lambda q: np.array(colours[q >> 3], float)
                w = min((q for q in few if q != v), key=lambda q: np.abs(rgb_(q) - rgb_(v)).sum() + (0 if (q & 7) == (v & 7) else 14))
                if many[v] > 14 or np.abs(rgb_(w) - rgb_(v)).sum() > 60: break
                cell = np.where(cell == v, w, cell); few.remove(v)
            if len(few) <= 16:
                n4 = [few.index(v) for v in cell.tolist()]
                tiles.append((len(room_data), 1, few + [0] * (16 - len(few))))
                room_data += bytes(a | b << 4 for a, b in zip(n4[::2], n4[1::2]))
            else:
                tiles.append((len(room_data), 0, [0] * 16))
                room_data += bytes(cell)
    room_pal.append((set(MAT[k + '_d'][0]), [(c, c in own, gain[c]) for c in colours]))


# The big pictures have a palette of their own: 0 is a hole. The metal of the menus fits in 4 bits.
import scenes3d                                 # noqa: E402
scene_pal = [None]
for n in ('t_hull', 't_in', 't_lamp', 't_void', 't_red', 't_rim', 't_haz'): scene_pal += [c for c in MAT[n][0] if c not in scene_pal]
SCENE_IN = (scene_pal.index(MAT['t_in'][0][0]), scene_pal.index(MAT['t_in'][0][-1]) + 1)
scene_at = {c: i for i, c in enumerate(scene_pal) if c}
near = {}
def scene_index(c):
    if c not in scene_at and c not in near: near[c] = min(range(1, len(scene_pal)), key=lambda i: sum((a - b) ** 2 for a, b in zip(c, scene_pal[i])))
    return scene_at.get(c) or near[c]
scene_px = {}
for n, im in scenes.items():
    if n == 'ground': continue
    if n == 'title_diver':                      # a few of its colours, added
        for c in sorted(set(map(tuple, im[im[:, :, 3] == 255][:, :3].tolist()))):
            if c not in scene_at: scene_pal.append(c); scene_at[c] = len(scene_pal) - 1
    scene_px[n] = bytes(scene_index((r, g, b)) if a == 255 else SHADE + a - 1 if 0 < a < 4 else 0 for r, g, b, a in im.reshape(-1, 4).tolist())
# The hatch is the largest of them, and all but a few of its pixels have one of 15 colours: two pixels a byte.
rim = np.frombuffer(scene_px['title_rim'], np.uint8).copy(); many = np.bincount(rim, minlength=256)
while len(set(rim.tolist())) > 16:
    v = min(set(rim.tolist()), key=lambda q: many[q]); w = min((q for q in set(rim.tolist()) if q not in (0, v)), key=lambda q: sum((a - b) ** 2 for a, b in zip(scene_pal[q], scene_pal[v])))
    rim[rim == v] = w; many[w] += many[v]
rim_key = [0] + sorted(set(rim.tolist()) - {0}); rim_key += [0] * (16 - len(rim_key))
at_ = np.zeros(256, np.uint8)
for i, v in enumerate(rim_key):
    if v: at_[v] = i
scene_px['title_rim'] = bytes(a | b << 4 for a, b in zip(at_[rim][::2].tolist(), at_[rim][1::2].tolist()))
assert len(scene_pal) <= SHADE              # the last three are shadow, as in the sprites
metal = MAT['u_steel'][0]
ground_px = [metal.index(tuple(c)) for c in scenes['ground'][:, :, :3].reshape(-1, 3).tolist()]
ground_px = bytes(a | b << 4 for a, b in zip(ground_px[::2], ground_px[1::2]))


LEVEL = '''#define LV_OWN 0        /* 8 steps, the last is the full colour */
#define LV_MEM 8
#define LV_DIM 9        /* like LV_MEM, for things of use: they keep their colours */
#define LV_STRUCK 10
#define LV_COUNT 11
#define LV_NONE 255
'''


def arr(values, fmt='%d', per=16):
    s = [fmt % v for v in values]
    return '\n'.join('    ' + ','.join(s[i:i + per]) + ',' for i in range(0, len(s), per))


def row(fn): return [0] + [fn(c) for c in pal[1:]] + [0] * (256 - len(pal))


head = '/* SPDX-License-Identifier: GPL-3.0-or-later */\n/* Generated by tools/pack_art.py from art/. Do not edit. */\n'
with open(os.path.join(ROOT, 'draw', 'sprites.h'), 'w') as h:
    h.write(head + '#pragma once\n#include <stdint.h>\n\n')
    for kind, items in (('Sprite', sprites), ('Effect', effects)):
        h.write('typedef enum {\n' + ''.join('    %s%s,\n' % ('SPR_' if kind == 'Sprite' else '', s[0].upper()) for s in items))
        h.write('    %s_COUNT\n} %s;\n\n' % ('SPR' if kind == 'Sprite' else 'FX', kind))
    h.write('/* w x h bytes at off; x, y from the top left of the tile it stands on. */\n')
    h.write('typedef struct { uint8_t w, h; int8_t x, y; uint32_t off; } Pic;\n\n')
    h.write('#define ART %d\n' % render3d.TILE + '#define SPR_SHADE %d    /* and up: darken what is there, three strengths */\n' % SHADE + LEVEL)
    h.write('\n')
    h.write('extern const Pic      spr[SPR_COUNT], fx_pic[FX_COUNT];\n')
    h.write('/* Large and turning, 4 bits a pixel with a palette of its own; x, y from the middle. */\ntypedef struct { uint8_t w, h; int8_t x, y; uint32_t off; uint8_t key[16]; } BigPic;\n')
    h.write('typedef enum {\n' + ''.join('    %s,\n' % n[0].upper() for n in large_pics) + '    BIG_COUNT\n} Big;\nextern const BigPic   big_pic[BIG_COUNT];\nextern const uint8_t  big_data[];\n')
    h.write('extern const uint8_t  spr_data[];                     /* palette indexes, 0 = transparent; effects: cover, shade */\n')
    h.write('/* The rooms, by RoomKind - 1, tile by tile. A pixel is colour << 3 | the way it faces. few: 4 bits a pixel, looked up in key. */\n')
    h.write('typedef struct { uint32_t off; uint8_t few, key[16]; } RoomTile;\n')
    h.write('extern const RoomTile room_tiles[%d][11 * 11];\nextern const uint8_t  room_data[];\n' % len(KINDS))
    h.write('extern const uint8_t  room_rgb[%d][32][4];              /* in plain white light; 1: it glows by itself */\n' % len(KINDS))
    h.write('/* The title in layers, 0 is a hole, and the metal behind the menus, two pixels a byte. */\n')
    for n in scene_px:
        hh, ww = scenes[n].shape[:2]
        h.write('#define %s_W %d\n#define %s_H %d\nextern const uint8_t  %s[%d];\n' % (n.upper(), ww, n.upper(), hh, n, len(scene_px[n])))
    h.write('#define SCENE_IN0 %d     /* the colours the lamp inside the wreck lights */\n#define SCENE_IN1 %d\n#define SCENE_COLOURS %d\n' % (*SCENE_IN, len(scene_pal)))
    h.write('extern const uint8_t  title_rim_key[16];             /* title_rim is two pixels a byte, looked up here */\n')
    h.write('extern const uint8_t  scene_rgb[SCENE_COLOURS][3];\nextern const uint8_t  ground_pixels[%d];\nextern const uint16_t ground_palette[16];\n' % len(ground_px))
    h.write('extern const uint8_t  spr_scenery[256];               /* colours of deck and walls, which take the light */\n')
    h.write('extern const uint16_t spr_palette[256];               /* RGB565 */\n')
    h.write('extern const uint16_t spr_light[LV_COUNT][256];\n')
with open(os.path.join(ROOT, 'draw', 'sprites.c'), 'w') as c:
    c.write(head + '#include "sprites.h"\n\nconst uint16_t spr_palette[256] = {\n' + arr(row(lambda c: rgb565(*c)), '0x%04x', 12) + '\n};\n\n')
    c.write('const uint8_t spr_scenery[256] = {\n' + arr([int(bool(p) and p in scenery) for p in pal] + [0] * (256 - len(pal)), '%d', 32) + '\n};\n\n')
    c.write('const uint16_t spr_light[LV_COUNT][256] = {\n')
    for r in rows: c.write('  {\n' + arr(row(r), '0x%04x', 12) + '\n  },\n')
    c.write('};\n\n')
    for name, items in (('spr[SPR_COUNT]', sprites), ('fx_pic[FX_COUNT]', effects)):
        c.write('const Pic %s = {\n' % name + ''.join('    {%d,%d,%d,%d,%d},\n' % s[1:] for s in items) + '};\n\n')
    c.write('const BigPic big_pic[BIG_COUNT] = {\n' + ''.join('    {%d,%d,%d,%d,%d,{%s}},\n' % (*n[1:6], ','.join(map(str, n[6]))) for n in large_pics) + '};\n\nconst uint8_t big_data[] = {\n' + arr(large_data, '%d', 64) + '\n};\n\n')
    c.write('const uint8_t spr_data[] = {\n' + arr(data, '%d', 48) + '\n};\n\n')
    c.write('const RoomTile room_tiles[%d][11 * 11] = {\n' % len(KINDS))
    for k in range(len(KINDS)):
        c.write('  {\n' + ''.join('    {%d,%d,{%s}},\n' % (o, few, ','.join(map(str, key))) for o, few, key in tiles[k * 121:k * 121 + 121]) + '  },\n')
    c.write('};\n\nconst uint8_t room_data[] = {\n' + arr(room_data, '%d', 64) + '\n};\n\n')
    c.write('const uint8_t room_rgb[%d][32][4] = {\n' % len(KINDS))
    for deck, colours in room_pal:
        c.write('  {' + ','.join('{%d,%d,%d,%d}' % (*(min(255, int(v * g)) for v in q), own) for q, own, g in colours) + '},\n')
    c.write('};\n\n')
    for n, p in scene_px.items(): c.write('const uint8_t %s[%d] = {\n' % (n, len(p)) + arr(p, '%d', 64) + '\n};\n\n')
    c.write('const uint8_t title_rim_key[16] = {' + ','.join(map(str, rim_key)) + '};\n')
    c.write('const uint8_t scene_rgb[SCENE_COLOURS][3] = {\n    {0,0,0},' + ''.join('{%d,%d,%d},' % c_ for c_ in scene_pal[1:]) + '\n};\n\n')
    c.write('const uint8_t ground_pixels[%d] = {\n' % len(ground_px) + arr(ground_px, '%d', 64) + '\n};\n\n')
    c.write('const uint16_t ground_palette[16] = {\n' + arr([rgb565(*c_) for c_ in metal] + [0] * (16 - len(metal)), '0x%04x', 16) + '\n};\n')
print(len(sprites), 'sprites,', len(effects), 'effects,', len(pal) - 1, 'colours (%d used),' % len(used), (len(data) + len(large_data) + sum(map(len, scene_px.values())) + len(ground_px) + len(room_data)) // 1024, 'KB')
