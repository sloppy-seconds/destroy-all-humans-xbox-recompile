# xboxrecomp submodule: rebase onto clean upstream

## Why

Two problems, one of which had silently come back.

**No ancestry with upstream.** On 2026-11-30 09:35 a `git filter-branch` was run
across the submodule. It rewrote the root commit, so every descendant got a new
hash and `git merge-base origin/main HEAD` returned nothing. Our `main` was
content-identical to upstream v0.18.0 but shared no history with it, which rules
out any fork -> branch -> pull-request flow.

**DAH reverse-engineering output committed inside the toolkit.** A 43 MB Ghidra
project database (`tools/ghidra_naming/work_xbe/.../db.1.gbf`), 8.4 MB of
`symbols.json`, 2.1 MB of `functions.json` and `ghidra_names_xbe.json`. The
filter-branch was evidently run to remove exactly these -- in the pre-rewrite
history the largest blob is 1.2 MB -- and then eight hours later commit
`18aea1c`, whose message is about SDL2 and the COM layer, re-added all of it.
Nothing was gitignored, so nothing stopped it.

That is data derived from the game's XBE sitting in a third-party public repo's
history. It should not be there, and it should not come back.

## What was done

1. Old submodule moved whole to `third_party/xboxrecomp.pre-strip-archive/` and
   gitignored. Its `.git` is a real directory, so the move is self-contained:
   every branch, tag and `refs/original/*` filter-branch backup came with it.
   A `git bundle --all` copy also exists (scratch, not durable).
2. Fresh clone of `https://github.com/sp00nznet/xboxrecomp.git` at tag `v0.18.0`
   into `third_party/xboxrecomp`. Upstream HEAD is still `37b61d5` = v0.18.0, so
   nothing was gained code-wise; the point is the ancestry.
3. Our 51 commits replayed with `git format-patch main..HEAD` + `git am
   --exclude='tools/ghidra_naming/*' --exclude='tools/abi_analysis/*'`. Only one
   commit touched those paths, so excluding them could not break a later patch.
   Branch: `dah-work`.

## Verification

- `git describe` now reports `v0.18.0-51-g655d080` -- real upstream tag, real
  distance.
- Working tree identical to the archive except the excluded artifact paths.
- Largest blob in the new history is upstream's own `abi_analysis` output
  (1.2 MB), which was in the clean pre-strip history too. Ours are gone.
  `.git` is 12 MB against the archive's 32 MB.
- Builds clean. 3 x 200 s parity run: 3/3 alive, flips 2252-2293 against
  2354/2371 before, bad targets 160-189 against 172-183, walks outside the ring
  352-387 against 355-381. Behaviourally indistinguishable.

## If something is missing

The archive is a complete repository, not a copy of files:

    git -C third_party/xboxrecomp.pre-strip-archive log --all --oneline

`refs/original/refs/heads/*` in there are the pre-filter-branch commits and do
share ancestry with upstream, which is how the 51-commit range was identified in
the first place. Do not delete it until the rebase has survived real work.

## Still open

The mask fix (`pb_hdr_kind`, upstream's `0x00030003` from v0.7.0) is a genuine
upstream bug and is now a clean, isolated commit on a branch with real ancestry.
It should be sent upstream rather than carried. See `apu-list-corruption.md`.
