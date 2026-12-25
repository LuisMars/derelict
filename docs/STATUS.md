# Where things stand

25 December 2026. Keep this current: whoever continues starts here.

## Works

PC, browser (https://derelict.luismars.com) and Kode Dot. The Dot still has the build of 24 December, 23:26: none of the later changes were built for it or tried on it. Run `dot/check.sh` first, for size and memory.

Six creatures, drawn at random from the ship's seed (`creatures_of()` in `core/gen.c`): any on any wreck, one to three aboard; the sleeper and the mimic only wait, so alone they bring another. Saves are version 8 and version 7 still loads. The stalker is felt to be close to a known film monster; the idea for a redesign is a lost crew member in a bleached, too tall suit.

## Unfinished, in order

**First: how hard is it really?** The owner finds it too easy with the arrows, and expects that without them the exploring alone eats the air. The bots in `test/bots.c` can't tell: they know the way (`game_goal()`, `path_to()` over the whole ship). Write players that know only what they have seen (`F_SEEN`, `P_KNOWN`), look for doors and rooms, and remember the map; one that follows the arrow, one without. Then set the air (`ROUTE_PCT` and its limits in `core/internal.h`) and the creatures by them, perhaps one amount with arrows and one without. Until 25 December 2026 solving the breakers or the weight didn't open the door on 97 of 100 ships, and every measurement before that is of players who broke in. Since then the old bots get home from a voyage less often (about 200 turns a ship instead of 157). With `ROUTE_PCT` 50 they reached 58, 18, 40 and 70 of 100 (walker, runner, trapper, sneak).

0. **Sounds for the listener and the mimic.** They borrow the others'. The listener's stilts should creak, so that it is heard before it is seen; the mimic's lid should click.
1. **Tip the deck, hold your breath** (branch `sense`). Rules and tests are written: in a cargo bay everything loose slides the way you tilt, or by a control on the wall; hiding in a locker, a sound you make is heard, if you allowed the microphone. Missing: the control's picture (`T_TILT`), the slide's animation, sounds (`EV_TILT`, `EV_HEARD` in `draw/fx.c`), the bots' check of the balance, and the microphone in `dot/`: `app_listening()` says when to listen, `app_heard()` reports a sound; the listener should then come too, see `footsteps()` in `core/game.c`. Check first whether the Dot can record while it plays; the plan is to keep the game silent while listening. Nothing may be stored or sent.
2. **Saves on the SD card** (branch `dot6`). Written, tested on the PC (`dot/test/run.sh`), not reviewed, merged or tried on a Dot. The run now in the Dot's `/storage` must survive: look at the title only, never press Continue or New run on somebody's saved run. Its test mode loads and saves nothing, see `dot/README.md` there.
3. **On the Dot, still to try**: a burning room, the core's pulse, tilt, the damaged-app screen, how long the start takes.
4. **Store page**: checklist in [appdata/README.md](../appdata/README.md). Ask before publishing anything.
5. **To hear from players**: is the lamp worth having on, are the puzzles good, does the sound still clip, is the vibration right, does the page work on a real phone.

Ideas for later: an ending for wreck 5, other goals (rescue, a timer), a daily run, picking a lock by feeling its clicks, pumping air by shaking, finding north with the compass. Each needs a way to do it with buttons.

## Publish the browser version

`./build.sh web`, look at it with `tools/serve.py`, then upload what is in `build-web/www/` to the site `derelict`, `index.html` at the top level: as a preview first, activated once it plays. Older versions stay there to go back to.

## Release a PC version

`gh workflow run build.yml` builds and tests on Linux and Windows and leaves a package for each. Look at them (the `shot-` pictures should equal `--seed 42 --shot x.bmp bx` here), then `gh release create vX.Y.Z --target COMMIT` with both and `SHA256SUMS.txt`. 0.9.0 was the first, on 25 December 2026. 1.0.0 is kept for the version that goes to the Kode store.

## The public repository

https://github.com/LuisMars/derelict gets main's files with `tools/publish.sh "What changed"`, one commit each time, in LuisMars's name only. Never push another branch there: the working history holds old generated pictures. That history, and the branches named above, are still only on one computer.
