# The player's physics step: Havok's character proxy, and the cast under it

Issue 042. Everything that decides the player's velocity is ported (`docs/HANDOFF.md`);
this is what turns that velocity into a position. Measured 2026-12-17 on
`farm_jetpack_steer` with gdb and the dev build's indirect-call record
(`analysis/icall_sites.dump`).

## What it is

The physics is **Havok 2.x** (`havok_sdk\include\hkdynamics2` paths and `hkRigidBody`,
`hkPhantom`, `hkPairwiseCollisionFilter` strings in the XBE). The player moves by a
character proxy, not by rigid-body integration:

| VA | what it does (from the code; Havok's names are not in the binary) |
|---|---|
| `0x0012B2F0` | the game's per-frame body update: if the proxy is live (`[body+0xB1]`, `[body+8]`) pass `{dt, 1/dt}` to the proxy `[body+0x80]`; otherwise an idle path through `[body+0x18]` vt+0x20/+0x18 |
| `0x0018BAA0` | proxy integrate: cast the shape along velocity × dt (`[proxy+0x30]` vt+0x28 = `0x183DA0`), gather contacts, solve (`0x1A9580`), move, up to 10 passes; then set the position (`0x183590`) |
| `0x0018C390`, `0x0018AD60`, `0x0018A230` | the proxy's own virtuals +0x14/+0x18/+0x1C (manifold update, surface velocity, per-contact constraint) |
| `0x001A9580` / `0x001A9140` | the solver: 7 routines, 4.6 KB, no indirect calls |
| `0x0012BBB0` | the one listener on the player's proxy (`[proxy+0x94]`), the game's |
| `0x00183590` | set position: writes `[[o18+0x24]+0xB0]` (the live position `0x128B80` reads), then the broadphase |
| `0x00183DA0` | the linear cast against the world: agents `0x185910`/`0x163E20`, collectors `0x15CC50`/`0x15ED10`, the shapes under them |

State the proxy keeps (player, farm): velocity at `+0x10`, a displacement at `+0x20`,
up at `+0x40` (0,0,1), radius-like `0.25` at `+0x58`, contact count `+0x68`. The
owner's vt+0x20 (`0x52070`) writes the velocity through `0x12BB30 -> 0x18A4E0`, which
the gdb watch on `+0x10` caught.

## Size (direct calls from the lifted C, indirect from the site record)

| layer | routines | bytes | indirect sites the record never saw |
|---|---|---|---|
| all under `0x12B2F0` | 276 | 67 121 | 65 |
| proxy layer (not under the cast or set-position) | 55 | 17 009 | |
| the cast `0x183DA0` | 218 | 49 737 | 40 |
| set position `0x183590` | 155 | 19 432 | 20 |
| cast and set position together | 221 | 50 112 | |

For scale: all the movement and jetpack work so far is about 30 routines. The proxy
layer alone is twice that.

The site record is from 2026-12-07; a route that ends by finishing does not reach
`atexit`, so it is not rewritten by route runs. An unseen site is a hole in this
count, not proof the site is dead.

## Phases

Each phase is readable C verified by `DAH_READABLE=trace`, then TS checked against the
same recordings, as the movement routines were.

**A. The proxy layer, with the cast replayed (55 routines, 17 KB).** Trace verifies it
with the cast and set-position answered from the recording, so it needs nothing below
it. Order leaf-first: the solver (`0x1A9140`, `0x1A9580`, no indirect calls), the small
vector helpers, `0x18A1A0`..`0x18B960`, the three proxy virtuals, `0x12BBB0`,
`0x18BAA0`, `0x12B2F0`. After A, the page can run the ported proxy on **recorded cast
results** (rule 13: replaying the game's own answers), so the stick steers only along a
recorded path. That is a checkpoint, not a playable page.

**B. Where the level's collision shapes come from.** The cast reads shapes the game
built at level load. Before porting the cast, find the producer: which disc file and
which loader build the farm's Havok shapes (overlaps issue 010/011). Rule 13 forbids
porting the cast onto shapes the page invented.

**C. The cast (`0x183DA0`, 218 routines, 50 KB).** Leaf-first again: shape queries,
agents, collectors. Run the site census first with a route that exits through
`atexit` so the 40 unseen sites are either seen or shown dead on that route.

**D. Set position and the broadphase (`0x183590`).** Needed so the next frame's cast
sees the proxy where it now is; much of it is shared with C.

After D the page can move Crypto by the game's own step, live.

## Open questions

- Havok is licensed middleware compiled into the title. Porting its routines is the same
  act as porting the game's, but the user should decide whether it goes in the repo
  like the rest (compare `old-prototype-builds`: legal TBD, kept out of the repo).
- Whether other bodies the player touches (vehicles, crates, humans) need their own
  rigid-body step for the farm route to match, or only enter as static shapes.

## Order: the farm from the disc (2026-12-17)

The phases above are no longer the order. The world the cast reads is built by the
level load from the disc, and a RAM snapshot would skip that producer, so the work
starts at the load:

1. the level-load entry and its inputs; 2. the boot setup the load relies on; 3. what
the load builds, the collision world first (phase B above); 4. the decision: lifted
code compiled to wasm, or hand-ported; 5. the proxy step and cast (phases A, C, D);
6. Havok's world step for other bodies; 7. the farm's actors (spawning, AI, Lua);
8. the front end, plugged in above the load's entry.

Cut at the load's entry: the front end only hands the farm a level, a save slot and
the save's profile, which can be supplied as the game reads them until it is ported.
Tracked as the `farm` epic, issue 043 and children 044-050 (`issues/`, gitignored).
