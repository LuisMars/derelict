# Ship structure

`generate()` builds from a graph of nested cycles (`core/cycle.c`); `GRAPH_GEN = 0` in `core/gen.c` brings the old ring back.
Arc lengths, where the arcs part, where the core door hangs and where side cycles go are all drawn at random. A side
cycle is a way round one edge (two rooms), a way round two (one room) or a cycle of its own put into an edge.
Every ship passes the graph check and the tile proof, and every idea of its graph is on its tiles: what does not fit is
drawn again, never dropped. `test/test_core.c` checks that, the variety limits and "two things to do" from wreck 2.

## What an edge becomes

| Edge | Tiles |
|---|---|
| card, breakers, weight | the locked core door |
| fused | dead current in the room before it, a fuse on the long arc |
| danger | steam (corridor, engine) or live water (medbay) across one end room |
| once | a bridge over a drop (cargo, cryo) |
| hidden | a cracked wall with a barrel beside it |
| oneway | a jammed door (there is no one-way door tile: it opens from both sides, slowly and loudly) |
| power | the sealed door |
| seen | no door; instead a gap with a box in a room with a prize, the prize on the far side |

`seen` is no edge any more: the foreshadowing pattern lays the gap before a prize.

## Numbers

| Wreck | Rooms | Layouts in 400 (commonest) | Airlock cells (top) | ms (worst) | Things to do: 2 / 3 / 4 |
|---|---|---|---|---|---|
| 1 | 10.6 | 238 (9) | 16 (15%) | 1.6 (9) | 0: 49%, 1: 30%, 2: 20% |
| 2 | 12.7 | 282 (11) | 16 (16%) | 2.0 (14) | 77 / 23 / 0 % |
| 3 | 12.6 | 312 (6) | 16 (15%) | 2.0 (8) | 73 / 24 / 3 % |
| 4 | 13.9 | 327 (8) | 16 (14%) | 2.9 (10) | 65 / 23 / 12 % |
| 5 | 13.9 | 332 (8) | 16 (16%) | 2.8 (10) | 66 / 23 / 11 % |

Wanted / built is equal for every pattern (timed, bridge, fuse, seen, hidden, shortcut, weight), 450 ships a wreck.

Bots, 100 voyages, home: walker 47%, runner 23%, trapper 35%, sneak 53%, stuck 0; salvage found 18-22 a ship.
Changed for balance: `ROUTE_PCT` 55 -> 68 (less air), `REST` 4 -> 6 (hunters rest less often), richer salvage.

## Weak

- The jammed door stands in for a one-way shortcut.
- Awake happens in about one ship in eight from wreck 3 (card lock and a sleeper are needed).
- Bots cross bridges like floor; the proof is what says nobody is stranded.
- Fitting a graph to the grid fails often (20-55% succeed a try), which favours the graphs that fit.

## Five ships, drawn at random

`#` wall, `+ '` door shut and open, `K` locked, `S` sealed, `J` jammed, `%` cracked wall, `A` airlock, `@` you, `*` core, `C` card,
`R` breaker, `F` fuse, `B` box, `O` barrel, `x` hole, `=` cracked floor, `~` water, `z` cable, `!` leak, `$` salvage, `c` crate,
`,` oil, `m` furniture or device; `S K Z H` on floor: stalker, crawler, sleeper, shade.

### Wreck 1 (seed 778051252, Warship, breaker lock)

Patterns: two keys, built: vault, air 160, route 85.

```
 0 (3,1 AIRLOCK) start -> 2 3
 1 (1,1 CORRIDOR) ->
 2 (2,1 ENGINE) breaker -> 1
 3 (3,2 CRYO) -> 4
 4 (3,3 CARGO) -> 5
 5 (2,3 GALLEY) -> 6
 6 (1,3 QUARTERS) -> 7
 7 (1,2 BRIDGE) breaker -> 1 8[breakers] 9
 8 (2,2 CORE) core -> 2[power]
 9 (0,2 LAB) vault ->

          ###############################
          #.........#mR..m...c#m.......c#
          #.........#.........#.........#
          #.........#.mm...m..'..m...m..#
          #.........#.m.....m.#.........#
          #mmm.m.m..'.........#m.......@A
          #.........#.m.....m.#.........#
          #..~~~....#.mm...mm.#..m...m..#
          #..~~~O...#.........#.........#
          #..~z....m#c......$.#........m#
#################'#######S#######'#######
#m..m.m...#m.......m#.........#m....m.mm#
#m..m.m...#.........#.........#.........#
#...m.m$..#..m...m..#..m...m..#mm.m.m.mm#
#.........#..m...m..K........m#$........#
#...m.m...#....m....#....*....#....m....#
#zO.......'.........#m.......m#.B.......#
#~~$m.m.B.#.........#..m...m..#mm.m.m.mm#
#~~~m.m...#..m......#.........#.........#
#m~~m.m$..#...mm...R#m..m.m..m#mm.mm...m#
#################+###################'###
          #mm..m...m#c.......m#.........#
          #.........#..$......#.mc....m.#
          #$==mmm...'.=mm.mm..'..m...mm.#
          #===m.m...#.=mm.mm..#........m#
          #===......#m==.m...m#........m#
          #c..m.m..$#m=mm.mm..#......O..#
          #...mmmS..#==mm.mm..#.mm.B.mm.#
          #....m....#==.......#.m..B..m.#
          #mm..m.!mm#m........#........m#
          ###############################
```

### Wreck 2 (seed 377293273, Tanker, weight lock)

Patterns: lock and key, guarded key, built: timed, vault, air 167, route 114.

```
 0 (1,0 AIRLOCK) start -> 7 3
 1 (1,2 MEDBAY) -> 6[weight]
 2 (2,2 LAB) -> 1
 3 (0,0 CORRIDOR) box -> 4
 4 (0,1 ENGINE) -> 5
 5 (1,1 CRYO) -> 1
 6 (0,2 CORE) core -> 4[power]
 7 (2,0 ENGINE) -> 9[danger] 8
 8 (3,0 QUARTERS) -> 10
 9 (2,1 BRIDGE) vault -> 2
10 (3,1 MEDBAY) -> 9

###############A#########################
#....m....#c...@...m#........c#m..mmc..m#
#_.B.O....#.........#.$.......#....m...m#
#.m.m.m.m.#..m...m..'..m...m..'.......mm#
#.........#.........#.........#.........#
#.........+.........#!...m...!#....m....#
#.........#.........#.........#...,,,...#
#.m.m.m.m.#..m...m..#.mm...mm.#mm,,,,.mm#
#.........#.........#.........#m,,,m...m#
#m........#m...m....#m...m....#m...m...m#
######'#################+########'#######
#..m......#m.m...m.m#m......!m#......m..#
#m....O...#m.m...m.m#.........#......m,.#
#..m.O.m..#.........#..m...m..#..m...m,,#
#m.m...m..#..m...m.m#..m...m..#......=,,#
#....m,,,.'....m...m#....m..$.'..B...,,m#
#m.m...m,.#..m...m.m#.........#.==....,.#
#..m...m,,#.B.......#.....$...#..m==.m,.#
#......,,,#m.m...m.m#$.....m..#..m==.m..#
#c.m....,,#m.....m.m#....mm...#m.m==.m$.#
######S#######'########'#################
#c..m.....#......m..#....mm..m#
#.........#..m...m..#....,,B..#
#..m...m..#..m...m..#m.mmm,m.m#
#m.......m#..$......#m.$..,,,.#
#....*....#m.....,,.#m..,.,,,m#
#m........#..,...,,.'...,.,,..#
#..m...m..K..m,,,mS.#..mmm,m.m#
#.........#..m,,,m$.#.....O...#
#m..m.m..m#..m,..m.m#c.mmm...m#
###############################
```

### Wreck 3 (seed 584365524, Liner, card lock)

Patterns: dangerous route, guarded key, built: timed, vault, awake, air 160, route 102.

```
 0 (1,0 AIRLOCK) start -> 2[danger] 3
 1 (2,1 LAB) ->
 2 (2,0 MEDBAY) -> 1 11[danger]
 3 (0,0 ENGINE) -> 4
 4 (0,1 CRYO) -> 5 10[card]
 5 (1,1 CARGO) card -> 6
 6 (1,2 GALLEY) -> 7
 7 (1,3 QUARTERS) -> 8
 8 (2,3 BRIDGE) -> 9
 9 (2,2 MEDBAY) -> 1
10 (0,2 CORE) core -> 6[power]
11 (3,0 CORRIDOR) vault -> 12
12 (3,1 ENGINE) -> 1

###############A#########################
#..m.m.m..#m...@....#.z~......#.$.!.....#
#.........#.........#.~~......#$........#
#..m...m..#..m...m..#.~~...mm.#......$..#
#m.m~..m.m#.........#.~~....$.'.........#
#mB~~m....#.........#.~~...m..#.m.m..mmm#
#m.m$~~m..'.........#.~~......#.........#
#..m.~~m..#..m...m..'.~~...mm.#.........#
#....~....#.........#.~~......#.........#
#....z.m..#c.......m#.~~.....m#m..!....c#
###'#######################'#########'###
#m.....m.m#...~~zmmc#...m....m#~~m.m...c#
#m.....m.m#.mm~~~mm.#...m.m...#z~~......#
#.........#..m~~~m..#m~.m.m...#~~m...m..#
#m.m...m..#......B..#z~.......#m.m...m.m#
#m...m....'....C....#~~~m.m==.#....m....#
#m.m...m..#.........#.O~...=..#..m...m.m#
#.........#..m...m..#~..m.m==.'..m...m..#
#m.....m.m#.m....mm.#~....m==m#.........#
#m.....m.m#m...m.$..#.....m==m#..m...m..#
###K#########'##########'################
#....$m..c#....mm..m#......m.c#
#.........#.........#.Bm...m..#
#..m...m..#..mm.mm..#..m...m..#
#m..$....m#..mm.mm..#.........#
#....*....#....m....#m........#
#m........#..mm.mm..#.........#
#..m...m..S..mm.mm..#..m...m..#
#.........#.........#..m...m..#
#m..m.m..m#m...m....#..m.....m#
#############'############'####
          #m.....mmm#...m.....#
          #......m..#..m...m..#
          #Z........'.........#
          #m.....S..#........c#
          #mm..m..mm#....m....#
          #z~~~.....#..m...m..#
          #.~~~.....#..m...m..#
          #..m~~.m..#...~~....#
          #mmm~..mmm#m..z~~~.m#
          #####################
```

### Wreck 4 (seed 600218361, Warship, card lock)

Patterns: pull the fuse, shortcut, dangerous route (nested), built: timed, fuse, vault, shortcut, two nested, air 264, route 180.

```
 0 (2,0 AIRLOCK) start -> 2 11
 1 (3,2 MEDBAY) -> 8[card][fused]
 2 (2,1 LAB) -> 3
 3 (3,1 CORRIDOR) -> 1
 4 (1,2 ENGINE) -> 5
 5 (1,3 CRYO) fuse -> 6
 6 (2,3 CARGO) -> 7
 7 (3,3 GALLEY) -> 1
 8 (2,2 CORE) core -> 2[power]
 9 (0,2 BRIDGE) vault -> 4[oneway] 10
10 (0,3 MEDBAY) -> 5
11 (1,0 CORRIDOR) -> 13[danger] 12
12 (0,0 CORRIDOR) -> 14
13 (1,1 ENGINE) card -> 4
14 (0,1 CRYO) -> 13

###############################
#m...m..$m#........c#m.......c#
#.B..m....#.........#.........#
#.O.$m.~..'.........'..m...m..#
#......~~.#.........#.........#
#....m.~~z#mmm.m.mmm#m.......@A
#.........#.........#.........#
#....m....#!...m...!#..m...m..#
#...Om....#.........#.........#
#....m..$.#........m#........m#
###'############'######'#################
#m.....m.m#..m......#....m.m..#.......!.#
#m...B.m.m#.........#.........#......~..#
#........$#..m...m..#m.m...m.m#....~~~~z#
#m.m..$m..#..m.C.m.m#m.m...m.m#......~..#
#c...m....+....m....#m.m...m..#.mm.m.mmm#
#m.m...m..#..m...m.m#.........'.........#
#........$#K.m...m..#.~m...m..#.......B.#
#m.m...m.m#.........#.~~~...B.#m........#
#m.m...m.m#..m.m....#m~mz....m#........m#
#################'########S##########'###
#m.$......#m...,....#...m.....#.z~......#
#.........#..mm.m,,.#.........#.~~......#
#..mm...m.#..m...m,,#..m...m..#.~~...m..#
#.........#.B.,.,,,,#m........K.~~......#
#.~..m....Jm.....,,!#....*....#.~~......#
#~~.......#.........#m.......m#.~~......#
#~~mm...m.#..m...m..#..m...m..#.~~...m..#
#~~$.....$#..mm.m...#.........#.~~......#
#mz.......#........c#m..m.m..m#.~~.....m#
#####'###########'###################'###
#m.z...c..#mm.m....m#.....m...#..mmm...m#
#.~~m.....#.........#~.mmmm...#.........#
#~~~m..mm.#mm.m.m.mm#~~~......#..mm.mm..#
#.........#F........#z~~......'..mm.mm..#
#......m..#.~..m....#mm.....m.#....m....#
#.........'.~~......#.m..O....#..mm.mm..#
#.$.mS.mm.#.m~m.m...'.........#..mm.mm..#
#...m.....#z~~~~....#...mmmm..#.........#
#...m....m#mm.mmm.mm#mm.mmmm!.#m.mmm...c#
#########################################
```

### Wreck 5 (seed 603553307, Freighter, card lock)

Patterns: lock and key, shortcut, built: timed, vault, shortcut, awake, air 238, route 160.

```
 0 (0,1 AIRLOCK) start -> 2 4[danger]
 1 (1,3 CORRIDOR) -> 8[card]
 2 (0,2 ENGINE) -> 3
 3 (0,3 CRYO) -> 1
 4 (0,0 MEDBAY) -> 5[danger]
 5 (1,0 ENGINE) -> 6
 6 (1,1 QUARTERS) card -> 9
 7 (2,3 BRIDGE) -> 1 13
 8 (1,2 CORE) core -> 6[power]
 9 (2,1 LAB) -> 10
10 (3,1 CORRIDOR) -> 12
11 (2,2 ENGINE) vault -> 7 9[oneway]
12 (3,2 CRYO) -> 11
13 (3,3 CARGO) vault ->

#####################
#c..m..z~.#....m...m#
#...m..~~.#...$.....#
#...m..~~.+..m...mm.#
#......~~.#.m.....m.#
#......~~.#$........#
#......~~.#.m.....m.#
#...m..~~.#.........#
#...m..~~.#!...m...!#
#m.....~~.#.........#
#####'###########'#######################
#m.......c#mmm.....m#.$mmm.c.m#.........#
#.........#..m......#$........#..m...m..#
#..m...m..#......,,.#m.mmm.m..'.........#
#.........#....C.=,.#....B....#..m...m..#
A@........#mm..m==,.'m....O..m#mB...B..!#
#.........#m...===,.#......B..#..m...m..#
#..m...m..#.....==,.#m.mmm.m.m#.........#
#.........#..m,,,,,,#.........#......m.Z#
#........m#mmm,,...m#m.mm....m#........m#
####'############S########J######'#######
#......m..#m..m....m#m,,,m...c#m.....mSm#
#.........#.........#,,,,,,$..#m.....m.m#
#..m...mB.#..m...m..#,mm,,.mm.#.........#
#m.m..Om.m#m.......m#.m.,.$...'..m...m.m#
#....m....#....*....#...$B....#K...m...m#
#m.m..$m.m#m.......m#.m.,...m.#m.m...m.m#
#..m...m..#..m...m..#.mm..Bmm.#...B.....#
#.........#.........#.O.......#m.m...m.m#
#..m.m....#c..m.....#.........#m.m...m.m#
#######'#########K#########'#############
#mmm.m...m#m........#m.......m#c..$...z~#
#mmm.....m#.........#....==...#.m.$...m~#
#mB..B....#.m.m.m...'..m.==m..#$mm...mm~#
#m.m...m.m#...B.....#..m..=m..#..$B...~~#
#m.m.m.m..#.........#....m....'m......~~#
#.........+.........#c........#.......~.#
#m.m...m..#.m.m.m.m.#!........#.mm...mm.#
#m.m...m.m#.........#..m...m..#.m...O.m.#
#....c....#....m....#...mmm...#m........#
#########################################
```
