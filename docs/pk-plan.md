# Psychokinesis (LT+Y): what is established, and the plan

The same method as `docs/targeting-plan.md`: probe, read, readable C verified against
the original, then TS from the C, with the game's data read from the disc.

## Established

- **Where it lives.** The lock ability (vtable `0x0022F478`) keeps four slot abilities at
  `+0x68` (stride 12: the ability, an enabled byte at `+4`); a button press while locked
  (`0x998414B8` with the button's index) hands over through `0x9A380` to that slot.
  Logged on `farm_pk_cows` (`DAH_POWERS_LOG=1`, `[POWERS] lock slot`):
  slot 0 the scan (`0x0022F9E0`), 1 `0x0022F600`, 2 `0x0022FE00` (built on the scan's
  base: the same begin and end), 3 **psychokinesis**, `0x0022FF50`.
- **Not the scan's base.** PK's vtable differs from `+0x40` on: `+0x5C` begin
  `0xA5FC0`, `+0x60` end `0xA6270`, message handler `+0x08` `0xA6610`, `+0xA0`
  `0xA5740` (passes a value to the character's vtable `+0x68`), `+0xA4` `0xA5760` (copies
  16 bytes from the character's `+0x18` object). It shares `+0x78` (`0x10D490`) and
  `+0x90` (`0x98F30`, set the target and begin) with the others.
- **The begin** (`0xA5FC0`) clears `+0x1C4`, sends the character message `0x378B09D7`
  (vtable `+0x140`), and needs a target (`+0x38`) of kind `0x883240FC`.
- **What the lock does around it** (`farm_pk_cows`, 140-200 s): Y while locked ends the
  lock (state `0xD08C8E0B`, loop 4289); the next Y press begins the lock again (4589);
  LT's release ends it (5189). No state machine of the `0x991A0` kind changes for PK
  itself, so its states, if it has any, are kept another way.
- **Already ported:** the steering while it holds an object (`0xA58A0`,
  `web/headless/src/psychokinesis.ts`, from `src/readable/abilities.c`).

## Steps

1. [ ] Read `0xA5FC0`, `0xA6270`, `0xA6610` in full: what PK keeps (`+0x1C4`, the held
   object), how a hold starts, what Y held vs tapped does, how it ends (drop, throw).
2. [ ] Probe them on `farm_pk_cows` (the same probe pattern as the scan: entry, from,
   the fields above) and write down the sequence, loop by loop.
3. [ ] Find the data: PK's config (a type record, as the lock's and the scan's), and
   what of the held object it reads (mass, the lift height, the throw speed).
4. [ ] Readable C, verified (predict or on-run against the probe's sequence), then TS,
   then the page.
