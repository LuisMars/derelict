# Where things stand

25 December 2026. Keep this current: whoever continues starts here.

What happened so far, and what went wrong, is in [HISTORY.md](HISTORY.md).

## Works

PC, browser (https://derelict.luismars.com) and Kode Dot. The Dot still has the build of 24 December, 23:26: none of the later changes were built for it or tried on it. Run `dot/check.sh` first, for size and memory.

Six creatures, drawn at random from the ship's seed (`creatures_of()` in `core/gen.c`): any on any wreck, one to three aboard; the sleeper and the mimic only wait, so alone they bring another. Saves are version 8 and version 7 still loads. The stalker is felt to be close to a known film monster; the idea for a redesign is a lost crew member in a bleached, too tall suit.

Checked last on 25 December 2026, at commit b2a788c: all five test programs on Linux; two bots under the address and undefined-behaviour sanitizers; the Dot's packed tables; the Dot build (3,075,280 bytes, 185,284 bytes of fast memory left, never run on a device); the browser version; and the Windows and Linux packages (GitHub run 51698523467, public commit 72aabb5: 5 of 5 tests on both, the test picture equal to this computer's). Nobody has yet played the Windows version in a real window with sound.

The listener's stilts creak at every step up to two rooms away (`EV_STILT`), and a waiting mimic clicks every third turn while you are within three tiles or so (`EV_CLICK`); nobody has heard either on the Dot's speaker.

The way on is shown by amber chevrons in the doorway itself, and what moves behind a door by teal rings coming out of it (chosen by the owner on 25 December 2026 from four drawn alternatives; not tried on a Dot).

## Unfinished, in order

**Release 0.9.1.** The 0.9.0 download still has the broken locks; the packages of that run are ready to be released. Wait for the owner's word.

**How hard is it really?** Measured on 25 December 2026 with players that know only what they have seen: `test/bots.c`, fifth argument 0 knows the whole ship, 1 sees and follows the arrow, 2 sees and has no arrow. A hundred voyages of the walker, 20 slips in 100 turns: home 57, 52 and 10 of 100; the first wreck alone 91, 96 and 62. Without the arrow nearly all of them run out of air (87 of 90 deaths). With more air (`AIR_MAX` 700, `ROUTE_PCT_MIN` 25; 60 voyages each, so some 6 either way), home with and without the arrow: `ROUTE_PCT` 60: 51 and 13; 50: 56 and 16; 42: 61 and 25; 35: 68 and 51. More air hardly helps those with the arrow, so the owner chose one amount for each: `ROUTE_PCT` 60 with, `ROUTE_PCT_FREE` 35 without. Switching the arrows on in the middle of a ship takes the extra away (`game_guided()`), switching them off gives nothing until the next ship. Now 52 of 100 get home with arrows, 53 without (60 voyages; without arrows: runner 8, trapper 20, sneak 51). These players don't read consoles, never hesitate and search little, so people do worse.

1. **Tip the deck, hold your breath** (branch `sense`, 28 commits behind main; merging it conflicts in `test/test_core.c` only, and `T_TILT` has to stay after the tiles main has). Rules and tests are written: in a cargo bay everything loose slides the way you tilt, or by a control on the wall; hiding in a locker, a sound you make is heard, if you allowed the microphone. Missing: the control's picture (`T_TILT`), the slide's animation, sounds (`EV_TILT`, `EV_HEARD` in `draw/fx.c`), the bots' check of the balance, and the microphone in `dot/`: `app_listening()` says when to listen, `app_heard()` reports a sound; the listener should then come too, see `footsteps()` in `core/game.c`. Check first whether the Dot can record while it plays; the plan is to keep the game silent while listening. Nothing may be stored or sent.
2. **Saves on the SD card** (branch `dot6`, merges into main without conflicts). Written, tested on the PC (`dot/test/run.sh`), not reviewed, merged or tried on a Dot. The run now in the Dot's `/storage` must survive: look at the title only, never press Continue or New run on somebody's saved run. Its test mode loads and saves nothing, see `dot/README.md` there.
3. **On the Dot, still to try**: a burning room, the core's pulse, tilt, the damaged-app screen, how long the start takes.
4. **Store page**: checklist in [appdata/README.md](../appdata/README.md). Ask before publishing anything.
5. **To hear from players**: is the lamp worth having on, are the puzzles good, does the sound still clip, is the vibration right, does the page work on a real phone.

6. **itch.io?** Asked by the owner for the next session. Probably the least work: a zip of `build-web/www/` (without the `.gz` files) plays in the page, and the Windows and Linux packages can be offered beside it. Needs the owner's account, a cover, screenshots with a creature in them and the text from `appdata/store.md`. To check: how the page looks inside itch.io's frame, on a phone too, and whether saves survive there. Release 0.9.1 and the difficulty come first.
7. **Android?** Also asked. SDL brings a project to start from (`third_party/SDL3-3.4.22/android-project`), and touch, tilt and vibration exist in the game already. Needs the Android SDK and NDK (disk space), a layout for the touch buttons, which today belong to the web page and not to the game, pausing and saving when the app is left, an icon and a signing key that only the owner keeps. First step: an APK on GitHub and itch.io; Google Play needs a paid account and has rules for new developers, to be looked up then. Already possible today: opening the browser version on the phone and adding it to the home screen.

8. **What to do with the space left?** Asked by the owner for the next session. The Dot build is 3.08 MB and the store takes about 4.19 MB, so some 1.1 MB is free. A creature costs about 40 kB packed (the listener and the mimic: 76 kB together), a second of sound 12 kB. In the order suggested: (a) sound, because it frightens most and there is least of it: a voice for each creature, a hum for each kind of room, a slow piece for the title and one for the chase; about 40 seconds are 480 kB; (b) an ending: the fifth core, the drive starting, home, about 100 kB; (c) more to see in the rooms: traces of the crews, two or three looks for each room; (d) two more creatures and the stalker redesigned, which costs next to nothing as its pictures are replaced; sprites share 252 colours and 238 are taken. Keep 200 kB free for fixes. Text and rules cost almost nothing: ship's logs that tell what happened to the crews would be nearly free.

9. **Ship shapes, better cycles, replayability?** Asked by the owner for the next session; the three belong together. They cost hardly any space: rules and text. Nothing here is decided.
   - **Shapes.** Today the kind of ship changes its devices, loot and wreckage, but not its plan: `core/cycle.c` doesn't know the kind, and every ship fills the same 4 x 4 grid. Let each kind have a mask of cells and its own favourite cycles: a tanker long and narrow with two parallel ways, a liner broad with cabins on a spine, a warship compact and full of locks, a freighter with large holds, a hulk broken in two with one bridge across the gap. The map then shows the silhouette, and choosing a route means something. Checked on 25 December 2026 (3,000 graphs for each wreck): a mask alone can't do it. Ships have 9 to 11 rooms on the first wreck and 11 to 16 later, and the grid has 16 squares, so later ships nearly fill it: on 3 x 4 squares 13% of the graphs fit on the first wreck and none on the last two (20% on the whole grid), and 'broken in two' fits none on the first. Real silhouettes need a larger grid, about 6 x 4 (`GRID` is square and sizes the map, the saves and the memory on the Dot), or fewer rooms.
   - **Cycles.** Measure before adding: how often do players use the second arc, and which patterns do they never notice? The blind players of the first item can tell. Candidates: a creature that patrols the loop, so that its direction matters; a loop that changes once the core is out (power back, doors open, lights gone), so that the way home is a different ship; a key seen early and reached late.
   - **Replayability.** A daily run with the same seed for everybody, and a seed to share. Something new unlocked by reaching further, as choices and not as power: starting kits, ship kinds, creatures. Ship's logs that are collected over many runs and complete the story. A twist for a whole ship, said on the route screen: no gravity, no light, twice the creatures and the salvage. An ending, then a harder voyage.
   - Suggested order: shapes, then the twist for a ship, then the daily run and the logs. Not before the difficulty is measured.

Ideas for later: an ending for wreck 5, other goals (rescue, a timer), a daily run, picking a lock by feeling its clicks, pumping air by shaking, finding north with the compass. Each needs a way to do it with buttons.

## Publish the browser version

`./build.sh web`, look at it with `tools/serve.py`, then upload what is in `build-web/www/` to the site `derelict`, `index.html` at the top level: as a preview first, activated once it plays. Older versions stay there to go back to.

## Release a PC version

`gh workflow run build.yml` builds and tests on Linux and Windows and leaves a package for each. Look at them (the `shot-` pictures should equal `--seed 42 --shot x.bmp bx` here), then `gh release create vX.Y.Z --target COMMIT` with both and `SHA256SUMS.txt`. 0.9.0 was the first, on 25 December 2026. 1.0.0 is kept for the version that goes to the Kode store.

## The public repository

https://github.com/LuisMars/derelict gets main's files with `tools/publish.sh "What changed"`, one commit each time, in LuisMars's name only. Never push another branch there: the working history holds old generated pictures. That history, and the branches named above, are still only on one computer.
