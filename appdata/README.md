# Store page and launcher

Nothing here is published yet. Ask before submitting.

| File | For |
|---|---|
| `icon.png` | store cover, 1024 x 1024, opaque; also the launcher icon, converted by KodeOS `tools/kappdata.py` |
| `app.json` | name colour, one-line description and icon in the KodeOS launcher |
| `store.md` | the description, in the markdown the store accepts: bold, italics, code, lists |
| `screenshots/` | up to five, 410 x 502, taken on a real Dot and never drawn |

## Listing

Name Derelict, slug `derelict`, category `game`, tags roguelike, horror, puzzle, turn-based, offline. Needs: nothing else.

## Before submitting

- [ ] The app is under the store's limit (just under 4 MB): `dot/check.sh`
- [ ] Version 1.0.0 in `dot/CMakeLists.txt`, and a tag
- [x] Public source (GPL-3.0): https://github.com/LuisMars/derelict, updated with `tools/publish.sh`. It must hold exactly the build that is submitted
- [ ] Five screenshots from the Dot (four so far, all from one room)
- [ ] Icon looked at in the KodeOS launcher, on the Dot
- [ ] Played through on the Dot by a person: sound, vibration, readability
