# Probe insertion sites

The probe **bodies** live in `src/recomp_manual.c` (committed). The probe **call sites**
live in `src/recomp/gen/*.c`, which is generated and gitignored -- so they are *not*
committed and are lost on regeneration.

After regenerating, re-insert the lines below. Each is a single statement marked
`THROWAWAY` or `DIAGNOSTIC` in the source; every callee is inert unless its env var is
set (see `docs/newgame-plan.md` for which flag does what).

Declarations go at the top of the file; calls go at the stated line, inside the
function that owns that address. Line numbers are for the current generation and will
shift -- locate by the surrounding instruction instead where possible.

recomp_0009.c:10  void dah_lock_probe_obj(uint32_t obj);   /* THROWAWAY */
recomp_0009.c:11  void dah_lock_probe_vt(uint32_t vt);     /* THROWAWAY */
recomp_0009.c:12  void dah_lock_probe_result(uint32_t r);  /* THROWAWAY */
recomp_0009.c:13  void dah_vt_result(uint32_t r);          /* THROWAWAY */
recomp_0009.c:16058  dah_lock_probe_obj(eax);   /* THROWAWAY */
recomp_0009.c:16061  dah_lock_probe_vt(MEM32(edx + 4));   /* THROWAWAY: real vtable target */
recomp_0009.c:16071  dah_vt_result(eax);   /* THROWAWAY: what the lock-and-allocate actually returned */
recomp_0020.c:10  int dah_skip_bad(uint32_t);          /* DIAGNOSTIC */
recomp_0020.c:11  void dah_str_probe(uint32_t, uint32_t, uint32_t);          /* THROWAWAY */
recomp_0020.c:9409  if (dah_skip_bad(edi)) {   /* DIAGNOSTIC: DAH_SKIPBAD=1 skips fills into unmapped space */
recomp_0020.c:9749  dah_str_probe(eax, edi, esp);   /* THROWAWAY: src, dst, real return address */
recomp_0021.c:10  void dah_lock_probe_obj(uint32_t obj);   /* THROWAWAY */
recomp_0021.c:11  void dah_lock_probe_result(uint32_t r);  /* THROWAWAY */
recomp_0021.c:12  void dah_tail_probe(const char *w, uint32_t v); /* THROWAWAY */
recomp_0021.c:1766  dah_lock_probe_result(eax);  /* THROWAWAY */
recomp_0021.c:1789  dah_tail_probe("D81A0", eax);   /* THROWAWAY */
recomp_0021.c:1803  dah_tail_probe("D81B0", eax);   /* THROWAWAY */
recomp_0021.c:1819  dah_tail_probe("DA3A0", eax);   /* THROWAWAY */
recomp_0021.c:1852  dah_tail_probe("ret_ebx", ebx); /* THROWAWAY */
recomp_0021.c:17608  dah_arena_base_probe(ebx);   /* DIAGNOSTIC: arena base at loc_000DE5BA */
recomp_0021.c:17662  dah_alloc_probe(ebx, MEM32(esi + 4), MEM32(esi + 0xC)); } /* THROWAWAY */
recomp_0021.c:18723  { extern uint32_t dah_rec_fix(uint32_t); eax = dah_rec_fix(eax); } /* THROWAWAY */
recomp_0023.c:10  void dah_lock_probe_obj(uint32_t obj);   /* THROWAWAY */
recomp_0023.c:11  void dah_lock_probe_result(uint32_t r);  /* THROWAWAY */
recomp_0023.c:12  void dah_fill_probe(uint32_t d, uint32_t o, uint32_t i); /* THROWAWAY */
recomp_0023.c:13  void dah_store_probe(uint32_t v, uint32_t b);           /* THROWAWAY */
recomp_0023.c:14  int dah_bad_layout(uint32_t, uint32_t, uint32_t);       /* DIAGNOSTIC */
recomp_0023.c:15  void dah_fix_tbl(uint32_t obj);                /* DIAGNOSTIC */
recomp_0023.c:16  void dah_loop_probe(uint32_t o, uint32_t n, uint32_t f);            /* THROWAWAY */
recomp_0023.c:17  void dah_res_probe(uint32_t r, uint32_t ra);           /* THROWAWAY */
recomp_0023.c:20065  dah_arr_probe(MEM32(ebp + 0x24), MEM32(ebp + 0x28), MEM32(esp + 0x10)); } /* THROWAWAY */
recomp_0023.c:20131  dah_loop_probe(esi, eax, ebp);          /* THROWAWAY */
recomp_0023.c:20132  dah_fix_tbl(esi);          /* DIAGNOSTIC: DAH_FIXTBL=1 installs a table pointer */
recomp_0023.c:20140  if (dah_bad_layout(MEM32(esi + 8), eax, esi)) goto loc_000F0A71;  /* DIAGNOSTIC */
recomp_0023.c:20159  dah_store_probe(eax, edx);         /* THROWAWAY */
recomp_0023.c:20162  dah_fill_probe(ecx, esi, edi);   /* THROWAWAY */
recomp_0023.c:20695  dah_res_probe(eax, MEM32(esp));    /* THROWAWAY */
recomp_0039.c:10  void dah_tbl_probe(uint32_t, uint32_t, uint32_t, uint32_t);          /* THROWAWAY */
recomp_0039.c:11  void dah_disp_probe(uint32_t, uint32_t, uint32_t);          /* THROWAWAY */
recomp_0039.c:12  void dah_gate_wr(uint32_t);          /* THROWAWAY */
recomp_0039.c:13  void dah_disp_gate(uint32_t *, uint32_t);          /* THROWAWAY */
recomp_0039.c:27533  dah_tbl_probe(edi + ebx, edx, esi, MEM32(esi + 4));   /* THROWAWAY */
recomp_0039.c:27765  dah_disp_gate(&eax, edx);   /* THROWAWAY: DAH_FORCEBASE=1 forces the base path */
recomp_0039.c:27767  dah_disp_probe(eax, edx, esi); } /* THROWAWAY */
recomp_0039.c:28049  dah_gate_wr(ebx);            /* THROWAWAY: logs only dest == consumer+0x10 */
recomp_0039.c:29703  dah_get_probe(ecx, edx, eax);          /* THROWAWAY */

## Known probe caps (traps)

- **`dah_alloc_probe` prints carves only while `n <= 12`.** `sub_000DE580` actually leaves its
  cursor at `0x8240C000`, ~6.36 MB above the `0x81DFA800` base, so there are **more than 12
  blocks**. Every "12 blocks" figure in `newgame-plan.md` / `HANDOFF.md` is this cap, not the
  allocator's geometry. Raise the cap before quoting block counts.
- `dah_lock_probe_result`'s per-result window was widened to the whole arena once (2026-12-01,
  the HANDOFF §5 test) and then reverted; the committed body is back to the 4 KiB
  `0x8207C000..0x8207D000` window.

## Removed 2026-12-01 — the arena double-booking probes

Seven measurement points added and removed in one session. **Bodies live in
`docs/arena-double-booking.md` §6; what each one established (and which hypotheses it killed) is
§2–§3 of that file.** Recorded here so they can be re-inserted after a regeneration without
re-deriving them. Line numbers are the pre-removal generation.

```
recomp_0021.c:17671  dah_carve_size(ebx, MEM32(edx + 8), ZX16(MEM16(edi)));  /* [CSZ]  carve loop */
recomp_0021.c:16004  dah_grant_probe(1, eax, esp);   /* [GRANT] site 1 (ret 0x000DDCC0) */
recomp_0021.c:17006  dah_grant_probe(2, eax, esp);   /* [GRANT] site 2 (ret 0x000DE263) */
recomp_0021.c:17605  dah_grant_probe(3, eax, esp);   /* [GRANT] site 3 (ret 0x000DE5AC, the carve) */
recomp_0039.c:29307  dah_arena_ctor(esi, MEM32(esp + 0xC), eax, esp);  /* [CTOR] after the +4 store */
recomp_0039.c:29439  dah_bitmap_entry(ecx, esp);     /* [BM]   loc_0019F310 entry */
recomp_0039.c:29523  dah_bitmap_exit(edi, esi);      /* [BM]   loc_0019F371 */
```

The `[WIN]` measurement was inline in `dah_lock_probe_result` and the `[CENSUS]` sample was hooked
into it as well; both are described in the same doc.

**A trap these probes exposed, worth remembering:** every probe in this list had to pass `esp`
explicitly, because `g_esp` is `RECOMP_TLS` and is not visible from `src/recomp_manual.c`.

**Second trap, which cost a run to false-negative:** the kernel shim's `xbox_MmAllocateContiguousMemory*`
and friends are *not* what the guest reaches. The thunks are dispatched through `kernel_bridge.c`
(ordinals 165/166), whose handlers call `xbox_ContiguousAlloc` / `xbox_HeapAlloc` instead. A probe
placed in the same-named shim function compiles, links and never fires — which reads exactly like
"the title never calls it". **Probe the bridge target, not the shim.** (`xbox_MmQueryStatistics` is
the exception: its bridge at ordinal 181 does call through, so a probe there is real.)

## Added 2026-12-02 — the second owner of `0x8207C800`

Bodies in `src/recomp_manual.c`; call sites below are in generated code and must be re-inserted
after regeneration. Findings in `docs/arena-double-booking.md` §4d.

```text
recomp_0021.c:1767   dah_desc_dump("lock", esi, eax) + dah_bitmap_dump("lock", 0x0025E7EC, eax)
                     gated on eax in [0x8207C7D0, 0x8207C820]; wrapped in an explicit
                     save/restore of eax/ebx/esi.
recomp_0021.c:17670  dah_desc_dump("carve"/"arena", ...) + dah_bitmap_dump("carve", ...)
                     gated on ebx == 0x8207C800 / 0x81DFA800 / 0x82027000; save/restore of
                     eax/ebx/ecx/edx/esi. Sits immediately before MEM32(edx+0x14) = ebx.
```

`dah_desc_dump(tag, desc, addr)` prints ten header words of an allocator descriptor. The farm
arena's layout is now confirmed exactly: `+00` granule `0x800`, `+04` units−1 `0x13FF`, `+08` base,
`+0C` shift 11, `+10` mask `0x7FF`, `+14` bitmap page, `+18` the FINISH-READY handover object.

`dah_bitmap_dump(tag, desc, addr)` reads that page. **Its output is not yet interpretable** — the
page reads all-ones before any grant, so it is not a plain granule bitmap; see the corrections in
§4d. Keep the probe, distrust the reading.

### The rule these probes established

**A probe inserted between flag computations must save and restore every live register.** The
generated code keeps guest registers in C locals and interleaves flag assignments
(`_fa`, `_fb`, `_cf`) between them, so a call placed mid-block goes through the ABI and destroys
caller-saved registers. The pre-existing `dah_alloc_probe` at the same site survives without
saving only because the compiler happens to reload — a probe that watches a specific write may not
depend on that.

Two false alarms came from ignoring this, and both looked like game behaviour:

- an unsigned `idx - 4u` at `idx = 0` wrapped inside `[BM]`, read unmapped memory and killed the
  process; the visible symptom was `[ALLOC]` dropping 172 → 1, i.e. "the carve stopped early"
- a probe placed at what looked like the per-block size site turned out to be the once-only arena
  size computation (`raw = 1228800`, exactly block #1's stride); the per-block strides are
  recoverable from consecutive `[ALLOC]` `start` values instead, so no probe is needed there

### Third trap: a probe whose filter silently discarded everything

`dah_tail_probe` opens with `if (v < 0xE0000000u) return;`. It was already wired to `sub_000D81B0`
— the call that returns the arena region at the centre of the farm crash — and printed nothing,
because every arena address is `0x8xxxxxxx`. The call therefore *looked* instrumented while
returning no data, and the silence was read as "nothing interesting comes out of here", which led
to a wrong conclusion that had to be retracted (`docs/arena-double-booking.md` §4d).

**When a probe prints nothing, check its filter against the value range you expect before
concluding anything about the game.**

Current sites for the region-grant work:

```text
recomp_0021.c:loc_000D9816  dah_stream_region(esi, edi)   [SREG] -- proved MEM32(esi+0x98) is a
                            request SIZE (0x1000), not an address
recomp_0021.c:loc_000D9836  dah_region_grant(esi, eax, edi) [RGN] -- the arena grant that returns
                            the 4 KB page; save/restore eax/edx/edi/esi
recomp_0039.c:loc_0019F250  dah_ctor_args(ecx, esp)          [CARGS] -- the arena ctor's real
                            arguments, read off the guest stack. Save ecx (live into `esi = ecx`).
                            +8 = base, +10 = bitmap, +C = size, +18 = handover object.
```

**Reading a ctor's arguments: dump the guest stack, do not trace registers.** The wrapper chain
`sub_000DC160 -> sub_000DDE30 -> sub_0019F250` forwards five values through a mix of `ecx` and
`PUSH32`, and one attempt to follow them statically produced a probe that logged the wrong register
(the call site pushes `edi` and *then* reassigns it). `[CARGS]` got the framing right in one run by
printing `esp+4 .. esp+18`.
