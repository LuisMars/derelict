# Assets

Everything in the game that is a picture, sound or font, and everything we fetched from others. Add a line here in the same commit as any new asset, with its source and licence.

## Made for this game (GPL-3.0-or-later)

| Asset | Files | Made with |
|---|---|---|
| Creatures, diver, devices, icons, effects | `art/creatures.png`, `art/things.png`, `art/effects.png`, `art/ground.png`, `art/turning.png` | models in `tools/models3d.py` and `tools/scenes3d.py`, rendered by `tools/render3d.py` |
| The shade, a fourth creature: 60 pictures `shade_*` | `art/creatures.png` | `shade()` in `tools/models3d.py`, same renderer |
| The listener and the mimic: 66 pictures `listener_*`, 75 `mimic_*` | `art/creatures.png` | `listener()` and `mimic()` in `tools/models3d.py`, same renderer; `mimic_shut_0` is the crate's own picture |
| Eleven rooms, one for each kind | `art/room_*.png` | models in `tools/rooms3d.py`, same renderer |
| Fuse box, dead and steady cable, cracked walls, gangway, plug: `fuse_*`, `cable_*`, `door*_weak`, `gangway_*`, `plug` | `art/things.png` | `tools/models3d.py`, same renderer |
| Cryo pods and bunks: `pod_*`, `bunk_*` | `art/things.png` | `pod()` and `bunk()` in `tools/models3d.py`, same renderer |
| App icon, chosen for now: the helmet | `appdata/icon.png` (1024 x 1024), `appdata/icon_128.png` | `tools/icon3d.py`, same renderer |
| Three candidates for the icon: helmet, hatch, shade | `art/icon/a`, `b`, `c`, each `.png` and `_128.png` | `tools/icon3d.py`, same renderer |
| The airlock bay behind the game in the browser | `sdl/web/back.png` | `bay()` in `tools/web3d.py`, same renderer with lamps that throw shadows |
| The steel round the game in the browser, its touch pad and keys | `sdl/web/frame.png`, `pad.png`, `key.png`, `key_blue.png`, `key_red.png` | `tools/web3d.py`, same renderer |
| Title scene | `art/title_wreck.png`, `art/title_rim.png`; the floating debris and the diver from behind are in `art/things.png` | `tools/scenes3d.py`, same renderer |
| Title logo | `title_logo` in `art/things.png` | a model of torn hull plate in `tools/scenes3d.py`; its letters are the outlines of the font Anton, see below |
| 63 sounds | `draw/sounds.c`, `draw/sounds.h` | synthesised by `tools/render_sfx.py`: no recordings, no samples |
| Vibration patterns | `draw/fx.c` | by hand |
| Screenshot | `docs/play.png` | the game itself |

`art/SOURCES.md` explains how to change and render them.

## From others, in the game

| Asset | Author | Licence | Source | Used for |
|---|---|---|---|---|
| Rajdhani Bold | Indian Type Foundry | SIL OFL 1.1, `licenses/OFL-Rajdhani.txt` | github.com/google/fonts, `ofl/rajdhani` | all text |
| Saira Stencil One | The Saira Stencil Project Authors | SIL OFL 1.1, `licenses/OFL-SairaStencilOne.txt` | github.com/google/fonts, `ofl/sairastencilone` | headings (and the first title logo, gone since) |
| Anton | Vernon Adams and The Anton Project Authors | SIL OFL 1.1, `licenses/OFL-Anton.txt` | github.com/google/fonts, `ofl/anton` | the letters of the title logo |

The fonts are drawn into `draw/font.c` and the title picture. The font files are not in the repository; they belong in `third_party/fonts/`.

## Code from others

| What | Licence | Where it is used |
|---|---|---|
| SDL 3.4.22 | zlib | PC and web |
| Emscripten | MIT, and University of Illinois/NCSA | builds the web version |
| Kode SDK, with LVGL, QP/C and Espressif components | GPL-3.0-or-later for the SDK; each part has its own, see the SDK's `NOTICE.md` | Kode Dot |
| ESP-IDF | Apache-2.0 | Kode Dot |
| Kode app template | GPL-3.0-or-later | four files, see `dot/NOTICE.md` |

ST's NFC code (SLA0051) is left out of the Dot build on purpose.

## Fetched, but nothing of it is in the game

| What | Author | Licence | First 16 digits of the SHA-256 |
|---|---|---|---|
| Space Station Kit 1.0 | Kenney, kenney.nl | CC0 1.0 | `215e79bd5415cff9` |
| Modular SciFi MegaKit, free version | Quaternius, quaternius.com | CC0 1.0 | `4ca9acbc7a13e7ba` |

If a model from them is ever used, move its line up and credit the author, though CC0 doesn't ask for it.

## No longer used

- Pictures generated with PixelLab: in early commits only. None is in the game, and none may come back.
- The font Outfit (SIL OFL 1.1): replaced by Rajdhani.
