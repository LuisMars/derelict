# Art sources

Every picture is our own: modelled and rendered by `tools/render3d.py` from the models in `tools/models3d.py` and `tools/rooms3d.py`, with no outside art, textures or generators. The licence is the project's, GPL-3.0-or-later.

- `tools/render3d.py` is a small ray-marcher in numpy. One camera looks north and 50 degrees down, one key light comes from the upper left. Each material is a ramp of a few colours, so a pixel takes its material's shade and the edges stay crisp.
- `tools/pack_art.py` turns `art/*.png` into `draw/sprites.c`, with palettes and tables for the light. Both are committed, so building the game needs no Python.
- `fx_*` are density and light rather than solids: shade in the grey channel, cover in the alpha.
- `room_*` are whole rooms, walls and deck in one model. Their alpha holds which way each pixel faces, for the torch.

How to change or add anything, and the style to keep: [docs/MAKING_ASSETS.md](../docs/MAKING_ASSETS.md).
