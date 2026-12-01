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
