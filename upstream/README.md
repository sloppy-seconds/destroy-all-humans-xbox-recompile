# Upstream patches for sp00nznet/xboxrecomp

Two independent fixes, each one commit, each verified to apply cleanly to a pristine
`v0.18.0` (`git apply --check`, both clean).

Durable refs live in the submodule under `refs/backup/upstream/*` so they survive
scratch cleanup. Regenerate the patch files with:

```sh
cd third_party/xboxrecomp
git format-patch v0.18.0..refs/backup/upstream/ac97-reset-bit -o ../../upstream/patches/
git format-patch v0.18.0..refs/backup/upstream/pushbuffer-header-mask -o ../../upstream/patches/
```

---

## 1. `ac97-reset-bit` — 29 lines, `src/kernel/xbox_memory_layout.c`

**Symptom.** Destroy All Humans! hangs during boot. The title polls a channel's
real-time (RR) register waiting for the reset bit to clear; under the recompiler the
reset bit is deposited and then observable, so the poll never ends and the audio thread
spins at 100% CPU forever.

**Fix.** Mask the reset bit at deposit time — the xemu approach — so the bit never
becomes observable at all, rather than depositing it and clearing it afterwards. POSIX
backend only.

**Verification.** Before: the freeze reproduced reliably. After: 12/12 runs clean at the
same point, and later runs log `read=0x00 ok` in places that previously spun. Zero
audio-spin freezes across every run since the fix.

**Scope.** This is the AC97 reset-bit spin specifically. It does not address the separate
visibility-report issue described in `docs/apu-list-corruption.md` in the game project.

---

## 2. `pushbuffer-header-mask` — 12 insertions, 2 deletions, `src/kernel/nv2a_pb_scan.c`

**Symptom.** The pushbuffer scanner rejects valid packet headers, so commands are
skipped and the walk desynchronises from the stream.

**Root cause.** The header mask is `0x00030003`, which is too narrow to match the
patterns the title actually emits. This is upstream's mask, unchanged since v0.7.0.

**Fix.** Match both the increasing and the non-increasing header patterns explicitly.
A bare narrowing of the mask would wrongly reject non-increasing headers, so both forms
are spelled out rather than derived from one mask.

**Verification — stated precisely, because an earlier draft of this claim was wrong.**
Measured on Destroy All Humans!, 6 runs each:

| | baseline | with mask fix |
|---|---|---|
| runs that crash | 6 of 6 | 1 of 6 |
| bad targets per surviving run | — | 10–17 |

An earlier version of the commit message claimed "144 → 0 bad targets, crash 5/6 → 0/6".
That figure was copied from a summary of measurements rather than read from the source
table, and it was wrong. The numbers above are the measurements.

---

## Suggested order

Send them separately. They are unrelated, and the AC97 one is the more clearly
generalisable — it fixes a hang class, not a title-specific desync.

## Not included

The Destroy All Humans! pushbuffer work (allocation-extent bound, modular PUT bound,
flow bound, learned arity) is **not** in these patches. It is title-specific, measured
as a large reduction rather than a fix, and would need discussion with upstream about
where such heuristics belong before it could be proposed.
