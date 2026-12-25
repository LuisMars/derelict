# What happened

What was done, what went wrong and what it taught, newest first. What is still open is in [STATUS.md](STATUS.md).

## 24 and 25 December 2026

**Made**

- The browser version at https://derelict.luismars.com: a page for any screen, touch controls, J and K, a steel frame round the window, the wreck's airlock bay behind it, dark while you play.
- This public repository, and release 0.9.0 for Windows and Linux, built and tested by GitHub.
- Creatures drawn at random, any on any wreck, and two new ones: the listener and the mimic. Version 7 saves still load.
- A story that scrolls past in the hatch when the title is left alone, and a quiet mood for the title.
- A tap on a door leads into the next room.
- [How pictures and sounds are made](MAKING_ASSETS.md), tried from a clean copy.

**Went wrong**

- **Solving a lock opened nothing.** Since the ships are built from nested cycles, the locked door is often some rooms before the core room. The breakers and the weight still opened only the core room's own door, the goal never mentioned the keycard, and the arrow led into the locked door. That was so on about 97 of 100 ships, and in release 0.9.0. It was found because a player said that the arrows led to breaking doors.
- **Why no test saw it.** The proof of a ship checked that each part can be reached, taking for granted that a solved lock opens its door. The bots broke in, and were counted as getting home. Now a test solves all three locks with the real rules, and another walks 150 first wrecks by the arrow alone and fails at any door that has to be broken.
- **The balance was measured on players who broke in.** Honest play takes about 200 turns a ship, not 157, so the air has to be looked at again.
- The first wreck always had the same creature, by design. It felt like bad luck, and dull.
- A mimic was first compared with a crate before the lamp had settled, so the test blamed the wrong thing. Let both pictures settle, then compare every pixel.
- A commit went in with a failing test, because the commands didn't depend on each other. Chain them: test, then commit.

**To remember**

- A proof has to use the rules of the game, not a copy of what they should do.
- When a bot wins, look at how.
- What a player finds odd is worth following to its cause, even if it looks like a matter of taste.
