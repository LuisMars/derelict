<p align="center"><img src="appdata/icon.png" width="160" alt="An orange diving helmet. In its visor, a pale face with a red slit"></p>

# Derelict

A pocket horror roguelike for the [Kode Dot](https://kode.diy), PC and the browser. Board a dead ship, find its drive core and get out before your air ends. You are not alone, and you cannot win a fight.

**[Play it in the browser](https://derelict.luismars.com)**, on a computer or a phone, or [download it for Windows or Linux](https://github.com/LuisMars/derelict/releases/latest).

<p align="center">
  <img src="appdata/screenshots/1-title.png" width="24%" alt="The title: a torn ship seen through an airlock hatch">
  <img src="appdata/screenshots/2-lamp.png" width="24%" alt="An engine room, the lamp on">
  <img src="appdata/screenshots/3-dark.png" width="24%" alt="The same room with the lamp off: black, but for a few points of light">
  <img src="appdata/screenshots/4-pack.png" width="24%" alt="The pack">
</p>

Taken on a Kode Dot.

## Play

| Button | Dot | Keyboard |
|---|---|---|
| Move, push, open doors | D-pad | arrows or WASD |
| Use what you face | blue | Enter, Space or Z |
| Pack, or back | red | Backspace, Esc or X |

A gamepad works too, and so does touch or the mouse: tap a tile to go there, a device to use it, the top band for your pack.

- **The ship is your weapon.** Steam, live water, fire, falling floors, slamming doors and open space hurt them as they hurt you.
- **Red, then blue switches your lamp.** Without it they only notice you from two tiles off, but you have no tracker, no arrow and see no further.
- **Every room has a rule** and every ship has more than one way round. Tips explain a thing where you first meet it.

Contains flashing lights and scares. Settings can turn off flashes, shaking, sound, vibration and tilt.

## Build

You need a C compiler, CMake, Ninja, curl and, on Linux, the X11 or Wayland and audio headers [SDL asks for](https://wiki.libsdl.org/SDL3/README-linux).

```bash
tools/fetch.sh sdl          # SDL 3.4.22, checked against its checksum
./build.sh run              # PC
./build.sh test             # rules, pictures, sound
tools/fetch.sh web && ./build.sh web && tools/serve.py
```

For the Kode Dot see [dot/README.md](dot/README.md). Installing replaces the active test app.

## How it fits together

- `core/` the rules, ship generator, menus and saves. Plain C with no platform calls. **Every number worth tuning is at the top of [core/internal.h](core/internal.h).**
- `draw/` the picture (410 x 502, RGB565), sound and vibration, shared by all platforms
- `sdl/` PC and browser · `dot/` KodeOS app
- `test/` tests, and bots that play whole voyages: `tools/tune.sh 100` prints how often each gets home
- `tools/` the renderer that makes every picture from 3D models, and the synthesiser that makes every sound
- [How ships are built from nested cycles](docs/DESIGN3.md) · [what a generated ship looks like](docs/STRUCTURE.md) · [art](art/SOURCES.md) · [making pictures and sounds](docs/MAKING_ASSETS.md) · [where things stand](docs/STATUS.md)

## Licence

GPL-3.0-or-later, as the Kode SDK requires. [ASSETS.md](ASSETS.md) lists every picture, sound and font with its source and licence. An independent project, not made by Kode.
