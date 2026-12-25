# Making pictures and sounds

Every picture and sound is made by a script in `tools/`, and the results are committed. So nothing here is needed to build the game, only to change how it looks or sounds. What exists, and its licence, is in [ASSETS.md](../ASSETS.md): add a line there in the same commit as a new asset.

Tried on 25 December 2026 from a clean copy: letters, sprite tables, all 59 sounds, the browser's keys and six models (`fuse_`, `plug`, `pod_`) came out identical to the committed ones, byte for byte or pixel for pixel. The other pictures were not rendered again.

## What you need

- Python 3.11, numpy 2.4.2, Pillow 12.1.0. Others may work, but may differ in a pixel or a bit.
- The three fonts, only for letters, logo and headings: `tools/fetch.sh fonts` puts them in `third_party/fonts/`.
- `JOBS=2` limits the processes the renderer starts (3 by default). A full render keeps the computer busy for long; render by name instead.

## A picture

1. Models are functions in `tools/models3d.py` (creatures, devices, icons, effects), `rooms3d.py` (rooms), `scenes3d.py` (title, menus' steel, logo), `icon3d.py` (app icon), `web3d.py` (the browser page). A model is a `Model()` with solids added to it: `box`, `cyl`, `cap`, `ell`, `tor`, each with a centre, a size and a material. `push(...)`/`pop()` moves or turns what follows. The nearest thing to copy from is the best start.
2. Register it: `add('name', function, arguments)` in `models3d.py`. Moving things are several pictures: `name_0`, `name_1` and so on.
3. Look at it, enlarged, without changing anything: `tools/render3d.py --sheet /tmp/look.png name` (`ZOOM=8` for larger).
4. Keep it: `tools/render3d.py name` renders every picture whose name starts so into `art/`. A stopped run goes on where it was; `FRESH=1` starts again.
5. `tools/pack_art.py` writes `draw/sprites.c` and `sprites.h`. The picture is now `SPR_NAME` in `draw/`.
6. Look at it in the game, in the dark and in the light of the lamp, then run `./build.sh test`.

A creature needs a whole set, with these names, or `SET()` in `draw/room.h` can't draw it: `NAME_{s,e,n}_0..7` (a walk; west is east mirrored), `_idle_{s,e,n}_0..3`, `_wind_{s,e,n}_0..1` (about to strike), `_slash_{s,e,n}_0..3`, `_crouch_{s,e,n}` (before a leap), `_stun_0..3`, `_die_0..4`. Add its name to the list of creatures in `store()` in `render3d.py`, so that it lands in `creatures.png`. A set is 65 to 75 pictures, about 4 minutes, and 35 to 42 kB on the Dot. Put it beside the others, lit, dark and as a black outline, before rendering it all.

All sprites share one palette of 252 colours and 238 are taken. Use a material that exists before making a new one, and give a new one few steps; `pack_art.py` stops when the palette is full.

| Other output | Command |
|---|---|
| Letters, `draw/font.c` | `tools/pack_font.py third_party/fonts` |
| App icon, `art/icon/` | `tools/icon3d.py a` (also `b`, `c`); then copy the chosen one to `appdata/icon.png` and `icon_128.png` |
| Browser page, `sdl/web/` | `tools/web3d.py frame` (also `pad`, `key`, and `back`, the bay behind the game, about 4 minutes; see the top of the file) |
| `sdl/web/icon.png` | `appdata/icon.png` made 512 x 512 without smoothing, 64 colours |

Camera: north and 50 degrees down, no perspective, 32 units to a tile. Key light from the upper left. Scenes and the browser's parts are seen straight on, with the same light.

## A sound

1. `tools/render_sfx.py` holds them all: `S['name'] = ...`, built from `noise`, `tone`, `metal`, `boom`, `voice`, `sweep_band`, shaped by `env`, put together by `mix` as (start in seconds, loudness, sound), placed in a `room`. Names beginning with `loop` repeat without a seam. `LOUD` sets the peak.
2. Run it. It writes `draw/sounds.c` and `sounds.h`, and WAV files to `build-sounds/` to listen to.
3. Tie `SND_NAME` to an event in the table at the top of `draw/fx.c`, as { first sound, how many to choose from, how much the pitch varies }. Vibration patterns are in the same file.
4. `./build.sh test` checks loudness, seams and that nothing clips.

## Pictures of the game

`./build.sh run --seed 42 --shot out.bmp KEYS` for one, `--film DIR KEYS` for every step. KEYS are `u d l r`, `b` for blue and `x` for red: `bx` starts a run and opens the pack. Set `XDG_DATA_HOME` to an empty folder first, or your own saved run is used. Store screenshots come from a real Dot, never from here: see [appdata/README.md](../appdata/README.md).

## The style

Decided by playing, with reasons, so that nobody has to find it out again.

- **Everything is a modelled object**, in one light. No generated art, no PixelLab. Free models are allowed if they are CC0 or the licence fits, but none is used so far.
- **Dark, but readable.** The ship is almost black and the lamp shows it. Creatures, devices and the diver must be told apart by their outline alone, at the size of a tile.
- **Colour means something.** Orange is you and the way to go, red is danger or the red button, blue is the blue button and the current, green is a console. Don't use them as decoration.
- **Things move**: doors slide, creatures breathe and lean into a step. Several frames, few pixels.
- **Letters**: Rajdhani for text, Saira Stencil One for headings, Anton only as the torn steel of the logo.
- **Menus and the browser page are ship parts**: steel plates, bolts where plates meet, one worn spot. No gradients, glows, starfields, outlines inside outlines or rivets as ornament. Flat black beside the game was rejected too: there has to be a place there.
- **The Dot has round glass** (radius 114), so nothing important goes in its corners. PC and browser are square: `draw_corner()`.
- **Sound**: the Dot's speaker gives nothing below about 400 Hz and rattles when loud. The character sits above 500 Hz and peaks stay low. Quiet, with silence between; vibration and light only for events, never constant.
- **Size**: the store takes apps up to 4 MB. Sprites have palettes, sounds are 4-bit ADPCM, and `tools/squeeze.py` packs both for the Dot. `dot/check.sh` tells how much is left.
