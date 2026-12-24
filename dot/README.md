# Derelict on the Kode Dot

The KodeOS app around the game in `../core` and `../draw`.

## What it uses on the Kode Dot

| Feature | Use |
|---|---|
| AMOLED screen | The game, up to 30 frames a second while things move; its pixels are halved after 30 seconds without input |
| D-pad, blue and red buttons | All of the game; held directions repeat where that is safe |
| Touch | Tap to walk, use, choose a menu line; hold to ask what is on a tile. The buttons do all of it too |
| Accelerometer and gyroscope | Lean the torch, turn to sweep the tracker, hold still in lockers; can be turned off |
| Speaker | Effects and the ship's noises; closed when muted, asleep or left alone for 30 seconds |
| Vibration | What happens and how near it is; can be turned off |
| Status LED | Air; blinks red while something hunts you (steady with calm motion) |
| Storage | Two save slots in `/storage/.kode/appsdata/derelict`; while the card fails, a packed copy in the SDK's settings store (NVS), and the card is tried once a minute |

The compass, microphone, radios and NFC are not used.

## Build

ESP-IDF 6.1. The Kode SDK is pinned in `main/idf_component.yml` and downloaded by the first build.

```bash
source ~/esp/esp-idf-v6.1.1/export.sh
idf.py build
```

The store takes apps up to 4 MB, so the build deflates the pictures, sounds and letters (`tools/squeeze.py`) and the app unpacks them into external RAM at start. `python3 tools/test_squeeze.py` checks that every table comes out as it went in; `dot/check.sh` is for before an install.

GPL-3.0-or-later: see `LICENSE` and `NOTICE.md`.
