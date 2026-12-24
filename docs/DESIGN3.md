# Ship structure, third version: more cycles, puzzle rooms

Drawn from Foe (cycle patterns, solver), Lychfall (what went wrong), dungeongen and Mothership/Cuarentena. Replaces the single loop with one errand.

## The method: graph first, then rooms

The first draft laid puzzles over a loop of rooms that was already there. That is decoration, not cyclic generation. The structure comes first:

1. **Start with one cycle** from S (airlock) to G (core): two arcs, and a pattern that says what makes them different (length, danger, a lock and where its key is, one-way, hidden, seen but not reachable).
2. **Grow it by nesting.** Patterns mark insertion points on their arcs. An insertion point is replaced by a smaller cycle with its own start, goal and pattern: S -> s, g -> the old end. Its reward is what the outer cycle needs (the key, the fuse) or something worth a detour. Locks and keys come out of the cycles; they are never sprinkled in afterwards.
3. **Prove it on the graph** (search over node, keys, used-up bridges and boxes), before any tile exists. Cheap, so hundreds of tries cost nothing.
4. **Fit it on the 4 x 4 grid** by backtracking: neighbours in the graph are neighbours on the grid, and a door exists only where the graph has an edge. A grid has only even cycles, so a plain room is added to an arc when the count is odd. A node can also be a part of a room, cut off by a band.
5. **Dress it.** Each edge's requirement picks a band or a door that fits the room's theme; each node gets a kind whose rule suits its place.
6. **Prove the tiles again,** boxes pushed for real.

| Wreck | Cycles | Rooms |
|---|---|---|
| 1 | main | 8-9 |
| 2 | main + 1 | 9-11 |
| 3 | main + 1 or 2 | 10-12 |
| 4, 5 | main + 2, one inside the other | 12-14 |

Main patterns: lock and key, two keys, dangerous route, foreshadowing, pull the fuse. Nested ones: guarded key, burnt bridge, hidden way (vent or a wall that a barrel opens), short cut that opens from the far side, dangerous route. The way home is a cycle of its own: the power cut opens the sealed door, so you never walk back the way you came.

The walk is the budget, not the number of cycles: nested cycles share rooms with the outer one, and the route home must fit the air.

## Principles

1. **Nested cycles, but not all of them mandatory.** At most one nested cycle has to be done; others are a choice or a shortcut. In Foe two mandatory one-way loops became a walk (Ice Palace, 22 rooms).
2. **The short arc can't finish the job alone.** In Lychfall the short arc was a complete free route, so the loop was never needed. The answer to the lock is on the long arc; the short one is a dangerous way back.
3. **See it before you can have it.** The lock, and where possible the prize, is seen before its key.
4. **Announce one-way.** Anything that closes behind you says so before you step on it.
5. **Every obstacle has two answers,** one quiet and slow, one loud or risky. One of them never depends on a creature or on something that can be destroyed.
6. **Nothing strands you.** No reachable state, a wasted box or a burnt bridge included, may leave the core and the airlock out of reach. The generator proves it or throws the ship away.
7. **One new idea alone before it is combined.** Wreck 1 shows single pieces, wrecks 4 and 5 combine them.
8. **Structure must not make it easier.** Rerun the bots after every step.

## Bands

A band is a line of tiles right across a room, between two of its doors, so that the room can't be crossed without dealing with it.

| Band | Made of | Quiet answer | Loud or risky answer |
|---|---|---|---|
| Gap | T_HOLE, a box on the near side | push the box in | the other way round the loop |
| Bridge | T_HOLE with a path of T_CRACK | cross once; what follows you falls | the other way round |
| Live water | T_WATER two deep, T_CABLE in rhythm | time it | lure something in and walk behind it |
| Steam | T_LEAK lines across | time it | |
| Dead current | T_WATER with a steady T_CABLE, until a fuse elsewhere is pulled | pull the fuse (T_FUSE, new) | the other way round |
| Plates | T_PLATE band, live until its switch is used | the switch, seen from here, reached round the loop | |

## Structures, at most one main and two small ones a ship

| Name | From | What it is | From wreck |
|---|---|---|---|
| Two ways | Foe DangerousRoute | the short arc has a timed band, the long one is quiet | 1 |
| Seen across | Foe ForeshadowingLoop | the card or a salvage vault stands behind a gap, reached from another room or by box | 1 |
| Burnt bridge | Foe TinderBridge | a bridge on the short arc: a shortcut you can use once | 2 |
| Pull the fuse | Foe FloodedPassage | dead current before the core door; the fuse is on the long arc, two rooms or more away | 2 |
| Guarded key | Foe FrozenKey | the card or a breaker behind a gap or steam in its own room | 2 |
| Chain | Foe TwoKeys, Lychfall | the fuse or card itself sits behind a small band of another kind | 4 |
| Awake | Lychfall | taking the card wakes something on the way back | 3 |

## Proof

Search over (tile region reached, box used or not, bridge used or not, fuse, card, breakers, core taken). From every reachable state the airlock with the core must stay reachable without forcing doors. The box is checked by pushing it, not by assuming.

## Numbers to keep

- Route length within the present share of the air (ROUTE_PCT_MIN and MAX).
- Bots, 100 voyages: nobody above about 60% home, the trapper not below the runner, stuck 0.
- At most one wasted room a ship: every room holds a lock part, a band, a device worth using, or loot.

## Every room has its rule

One rule a kind, always the same, told once when you first enter. It limits what you can do there and decides which bands and devices fit.

| Room | Rule | Fits |
|---|---|---|
| Medbay | always lit until the power fails: nobody can hide in the dark | live water, medkits |
| Quarters | lockers hide you even if seen | lockers, crates |
| Cargo | no gravity: what you push slides until something stops it, and stuns a creature | gap, bridge, boxes |
| Engine room | noise is not heard, but your tracker is silent too | steam, barrels, valves |
| Lab | the floor can be made live | plates, switch |
| Bridge | a shot or blast breaks the windows: three turns, then open to space | console |
| Galley | gas: one spark burns the whole room once, but for the tiles beside you | crates |
| Cryo | creatures act every other turn, your air goes twice as fast | gap, bridge, sleepers |
| Core | your lamp fails | the drive core |
| Corridor, airlock | none | gap, steam |
