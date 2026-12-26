# Audit of 230 thinly tested verified routines, 2026-12-23

Raw findings of six read-only reviews (issue 058 holds the summary and what was confirmed).

---
# Audit batch 1: anim.c, arrays.c

**Totals: 24 compared, 6 matching with nothing to report, 18 with findings, 0 not finished.**
- BUG in 10: CF0B0, 363B0, 675D0, 8A730, 91600, 10E790 (reachable with valid input; 363B0's current callers avoid it), and 59C40, 5CA70, 37EA0, 8A970 (narrow or latent).
- Check gap or comment only in 8: 49BD0, 5AEA0, 89440, 9E0D0, 10E370, 10E520, 10E720, 11D560.
- Matching: 5FE50, 8A8E0, 96930, B9660, D9C00, E36C0.

Method: static comparison only, nothing was run. "arg0/arg1" are entry esp+4 / esp+8. "Callers" means direct `call`s in the generated C. All file:line are in src/readable/.
The live shadow always compares the 64 bytes from entry esp+4 (registry.c:4168, 4579), so a wrong or missing store in an argument slot is a mismatch as soon as that path runs.

## BUG: reachable with valid input

1. **0x91600 shift_records, arrays.c:2316-2318: divides by 3 instead of 24.** `imul 0x2AAAAAAB; sar edx,2` (91613-9161C, 91630-91637, 91643-9164A) is a signed /24. The C uses `/ 3` for removed count, tail count and first index, so all three are 8 times too large.
   - Input: any non-empty removal. Removing 1 record takes 8 off the count; one record after the gap copies 8 records from and to the wrong places.
   - Reached: the only call site (920AE, shared by 92060 and 92078) clears the whole array, so n records leave count = -7n instead of 0. Only an empty array passes.
   - Also not done: the loop counter parked in arg1 (91666, 916AE; ends 0).
   - The writes function repeats the /3 (2346-2348), and the comment says "signed /3 magic" (2303-2306).

2. **0x8A730 shift_records_72, arrays.c:2495 and 2511: writes the loop counter into the caller's frame.** After four pushes `mov [esp+0x18],ecx` (8A79B, 8A7BB) is entry esp+8 (arg1), counting down to 0. The C stores n at entry esp+**0xC**, beyond the arguments, and never touches arg1.
   - Input: any erase with a record after the gap (n > 0).
   - Reached: the call at 8B104 (in 8B090) erases one record. There entry esp+0xC holds 8B090's saved edi, so 8B090 returns with edi = n.
   - The writes function declares the same wrong slot (2525); the comment repeats it (2478-2479).

3. **0x10E790 map_insert_if_absent, arrays.c:3445 and 3452: does not preserve esi.** The original pushes and pops the caller's esi (10E791, 10E7BE, 10E7FC). The C sets `g_esi = self` and never restores it, on both the insert and the return-0 path.
   - Input: any caller whose esi differs from ecx. 6C6A0 has esi == ecx, which passes.
   - Reached: 724D5 (esi is then used as an object, 724EB), 71330 (esi is then passed as ecx, 7134A). At 64CEA and 11DF8A esi also differs, but it is reloaded before use, so only the shadow would notice.

4. **0x10E790, same routine, arrays.c:3474: wrong out pointer for 0x110270.** The original passes entry esp-4 (`lea ecx,[esp+0x10]` at 10E7ED with esp = entry-0x14), its own local. The C passes `e` = entry esp, so the entry address overwrites the return-address slot. Every insert does this. It is invisible to the shadow (comparison starts at esp+4) and to replay (below the final esp).

5. **0xCF0B0 curve_sample_next, anim.c:297-302: a whole branch is missing.** The original tests `[ecx+8]` (CF0B0-CF0B5). When it is 0 it does `[arg1+4] = [arg2+4]` and returns arg2 in eax (CF0D2-CF0E0). The C always tail-jumps to 0xCDF40.
   - Input: a track with sample count 0. The fallback value should be copied; the C interpolates from an empty sample array instead.
   - The comment (anim.c:291-294) and the manifest summary omit the branch.

6. **0x363B0 erase_record_gap, arrays.c:2832-2841: wrong loop condition and direction.** The original loops while the tail count is > 0 (`test edi,edi; jle`, 36409) and walks **up** (`add ecx,0x14; add esi,0x14`, 36451-36454). The C tests `idx > 0` and walks **down**.
   - Input: 5 records, erase index 0: original gives 1,2,3,4; C moves nothing. Erase index 2: C copies backwards over records 0-2. It is right only for a tail of 0, or a tail of 1 with idx > 0.
   - Reached: not today. Both callers (3711C, 371C0) clear the whole array.
   - Line 2844 gates the 0x29B30 calls on `count > 0`; the original gates on removed > 0 (`test ebp,ebp`, 3645E). Clearing everything skips the calls. No effect now, since 0x29B30 is a bare `ret`.
   - The writes function has the same wrong condition and range (2871-2873; correct: data + idx*20, tail*20). The comment describes the wrong range too (2787 onwards).

7. **0x675D0 insert_record_gap64, arrays.c:2936-2940: wrong eax.** The original chooses the exit on q - n1 (`test eax,eax; jle` on arg0's slot, 6774C-67753): > 0 returns self, otherwise the new count. The C chooses on `tail <= 0`.
   - Input A: 0 < q <= n1, e.g. inserting one record before the last one. Original returns the new count, C returns self.
   - Input B: n1 = 0, q > 0. Original returns self, C returns the count.
   - Memory is right in both. Both callers (681A4, 69B32) ignore eax, so this shows only as a shadow mismatch.
   - The comment "new count when no gap is opened, self otherwise" is wrong for the same reason.

## BUG: narrow or latent

8. **0x59C40 erase_range_76, arrays.c:3126.** (a) The loop counter is parked in arg1 (59CA4, 59CCB; ends 0); the C leaves arg1 alone, so any call with a tail mismatches. (b) `i < n_after` is unsigned but the original is signed (`jle`, 59C98): last beyond the end gives a loop of about 4 billion copies instead of none. The only caller (5A25A) clears all, so the tail is always 0 and neither has run.

9. **0x5CA70 erase_range_28, arrays.c:3170 and 3178.** The same two faults: arg1 counter not stored (5CADC, 5CB26); unsigned loops where the original has `jle` (5CACF for the tail, 5CB38 for removed). The only caller (5D3B7) clears all.

10. **0x37EA0 search_record, arrays.c:2456.** With a negative count the original still probes record 0 and may step to record 1 (37EBF to 37EF4); the C skips the probe and returns the base. Needs count < 0.

11. **0x8A970 insert_record_gap, arrays.c:2704, and 0x363B0, arrays.c:2809: division is wrong for negatives.** The original adds the sign bit (`shr reg,0x1f; add`). The C adds `q >> 31` on a signed int, which subtracts 1: -72/72 gives -3 instead of -1. `rec_div20` in the same file is correct. Needs reversed pointers (negative removed/inserted count); in 363B0, line 2847's `j != 0` loop then also runs about 4 billion times. With n1 < 0, 8A970 also starts its second copy at a different record (2747 vs 8A9D6, which skips the `sub edx,edi`).

## CHECK GAP

- **0x11D560 sorted_dword_insert, arrays.c:1952-1958.** Nothing the 0x10E520 grow path writes in the arena is declared: arena +0x2F30, +0x2F44, +0xCB8, +0xCCC, and the new block, which then also receives the insert. When count + 1 > 10 == capacity and a block is free, the live shadow runs the grow twice without restoring the arena, so it takes two blocks and corrupts live state.
  Also RET_INT should be RET_AL: the original sets only al (11D584, 11D5BC, 11D5E9) and the C returns 0/1. They agree only because the values left in eax stay below 256.
- **0x9E0D0 records_drop_between, arrays.c:2209-2215.** Data range is an invented 0x4000 bytes, so writes past record 819 are unseen. `REC_FREE_MARK_VA, 4` is declared but never written: 0x229C38 is the value stored, not an address. All 12 header bytes are declared; only the count is written.
- **0x10E720 dword_vector_insert, arrays.c:2035-2037, and 0x10E790, arrays.c:3518-3519.** Invented 0x4000 bytes of vector data (writes past element 4096 unseen), and the 4 KB "counter page" at 0x20A000, which lies in the DSOUND section and is written by none of these routines or their callees.
- **0x59C40 (3152) and 0x5CA70 (3199).** Range is (tail + removed) records; only tail records are written.
- **0x49BD0 (2256-2258) and 0x89440 (2300).** Over-wide but bounded: the whole array plus 8 bytes, where only elements after the erased one move. 49BD0 also declares +0xA0 and +0xA4, never written. RET_VOID is fine for both, and for 5CA70: every caller ignores eax.
- **0x5AEA0 array8_erase, arrays.c:821.** Always skipped above an invented limit of 384 tail elements (3 KB); the harness allows 96 KB.
- **0x10E520 grow_arena, arrays.c:3374.** An old count above 0x1000 silently drops the new block's range instead of returning -1 (not expected: this path needs capacity 10). Full ranges are also declared on the paths that write nothing.

## WRONG NAME/COMMENT

- **0x37EA0**, arrays.c:2418: "0x28-byte records"; the stride is 0x1C (28 decimal).
- **0x10E370**, arrays.c:3266: "or 0 when the vector is empty"; it returns arg0 there too (10E37A). The code is right.
- **0x10E790**, arrays.c:3385-3388: value stored is the node, not self; the entry address goes to a local, not the caller's argument slot; eax is the node, not self.
- **0x10E720**, arrays.c:1960-1967: there is no `hint` argument (the position comes from 0x10E370), +4 is the element count, and 0x40890 never reallocates. It inserts into a sorted vector only when the value is absent, and otherwise returns the existing element's address.
- **0x9E0D0**: "free marker 0x229C38" is a vtable address (named so in movement_owner.c:454); the loop is the inlined destructor of the removed records.
- **0x11D560** (arrays.c:1886 onwards) **and 0x10E720**: the callees do not read the caller's saved registers or frame, only their own arguments.

## UNSURE

None on behaviour. Not determined: whether anything reads the array count after the 0x91600 teardown (finding 1), so its visible effect in play is unknown.

---
# Findings, batch 2 (arrays.c .. leaves.c)

Totals: 40 routines compared; 35 match with nothing to report; 5 with findings (1 real bug; 3 small register differences with no effect on the game found; 1 coverage limit; 3 wrong comments, all on those same five routines); 0 not finished.
Method: disassembly read against the C by hand, plus callees 0xFACE0, 0x19E6E0, 0xD4E40, 0xD4160. Nothing was run.

## BUG

1. **0x001AA960 unit_orthogonal_check** - src/readable/geometry.c:2160-2178 (test at 2173-2176). Two separate errors:
   - **A whole check is missing.** After the a, b and a.b tests pass, the original goes on at 0x1AAA2F: `movaps xmm0,[ecx+0x60]` (0f 28 41 60), squares and sums x,y,z, subtracts 1.0, `fabs`, `fcomp [0x2287D4]`, `test ah,5`, `jp 0x1AAA26` (store 0); only then `mov byte [eax],1`. The C never reads +0x60 and VecPair1AA960 ends at +0x50.
     Shown by: +0x30 and +0x40 unit and orthogonal, vector at +0x60 not unit length. Original stores 0, C stores 1.
   - **NaN and equality are accepted.** Every test is `fcomp eps; fnstsw ax; test ah,5; jp fail` (0x1AA9A2, 0x1AA9E0, 0x1AAA1C, 0x1AAA68): it passes only when strictly below eps. The C uses `!(x > eps)`, which also passes when equal or NaN.
     Shown by: any NaN in x/y/z of +0x30 or +0x40 (original 0, C 1); also |a.b| exactly equal to the float at 0x2287D4 (9.99999975e-06).
   - The output range (1 byte at arg 0), the eax result and ret 4 are right, so the shadow check would catch both errors given such an input; its 1 live call did not supply one.

2. **0x000CE8A0 lookup_flag** (small) - src/readable/containers.c:4453-4454. With a null table the original does `xor al,al` (32 c0, 0x0CE8D0) while eax still holds arg 0, so eax = index & 0xFFFFFF00. The C returns 0 in all of eax.
   Shown by: null table and index >= 0x100. No effect on the game found: the one direct caller, 0x107D50, returns eax unchanged, and its 10 direct callers all test al only. The row is RET_INT, so such a call would be reported as a mismatch.

3. **0x0017BEC0 twiddle_table** (small, leftover register only) - src/readable/geometry.c:1151. For n/2 > 1 the original leaves edx = esi + 4*(n - h): `lea edx,[esi+edx*4-4]`, then `sub edx,4` once per pass, h - 1 passes. The C sets esi + 4*(n - h) - 4, which is 4 too low.
   Shown by: any n >= 4. The table, size, eax and stack temporaries are right. The harness does not compare edx, and neither caller (0x180680, 0x1807C0) reads it in its own code after the call; their callees were not traced.

4. **0x00113EC0 max_4_8** (small, leftover register only) - src/readable/geometry.c:1210. The original loads eax with the pointer argument (`mov eax,[esp+4]`) before `fnstsw ax`, so eax's upper half comes from that argument. The C keeps the upper half of the caller's eax.
   Shown by: any call where those halves differ. The ST0 result is right. The row is RET_ST0, so eax is not compared.

## CHECK GAP

1. **0x00093BF0 node_list_erase_self** - src/readable/containers.c:4389. The writes function returns -1 for a list of more than 64 nodes, so longer lists are never compared. 64 is an invented limit: at one range per node plus 3, READABLE_MAX_RANGES (512) would allow about 500. Ranges for shorter lists are complete.

Not a gap: 0x00113EC0 stores into its argument slot [esp+4] with leaves_writes_none, but the live shadow harness always saves and compares 64 bytes above the return address (registry.c:4168, 4578-4580).

## WRONG NAME/COMMENT

1. **0x001AA960** - geometry.c:2144-2148. "two 3-vectors ... unit-length and mutually orthogonal", "<= eps": it tests three vectors for unit length (+0x30, +0x40, +0x60), only the first two for orthogonality, and with strict <. The name does not mention the third.
2. **0x00093BF0** - containers.c:4361. The comment says "ret 4"; the original is a plain `ret` (c3). The code (guest_return(0)) is right. The routine erases [first, self), i.e. empties the list, so "erase_self" misleads.
3. **0x0017BEC0** - geometry.c:1114: "Never called on the farm route, so the shadow harness has not checked it" is out of date; the batch lists 2 live calls and issue 057 records it verified on farm_from_title.

## UNSURE

None.

## Matching, nothing to report (35)

12FB20, 381C0, 3A410, 4C0B0, 4EC30, 5AC90, 824D0, 899E0, 9D2B0, A6FA0, A9E60, B0B50, D8380, DAB00, E7810, 114530, 16AEB0, 18FF0, 17EA0, 7B900, 10BC50, 1A72F0, 4C060, 6ACC0, D7610, D81F0, D9B30, D9B50, D9BD0, F8230, 889F0, 12C120, 1E7E0, 42B70, 4F590.
There are no RET_VOID rows in this batch.

---
# Findings, batch 3 (leaves.c .. objects.c)

Totals: 37 routines compared with their disassembly, all paths; 27 match with nothing to report;
10 have findings (4 BUG, 5 CHECK GAP but code right, 1 comment only); 0 not finished. Everything was settled by reading
the bytes; nothing was run in the game.

## BUG

1. **0x0007B9F0 scatter_copy** - src/readable/objects.c:4499-4507 (struct Self7B9F0), used at 4558-4562.
   Four bytes of padding are missing between `d_20C` and `d_214`, so five fields sit 4 bytes low.
   Compiled offsets of the struct as written: d_214=0x210, f_224=0x220, f_22C=0x228, f_23C=0x238, f_244=0x240.
   The original reads 0x214 (7BA62), 0x224 (7BA86), 0x22C (7BAD0), 0x23C (7BA90), 0x244 (7BAD6).
   So dst +0xC4, +0xD4/+0xD8, +0xDC, +0xEC/+0xF0, +0xF4 get the wrong source words. `unknown_248[0x10]`
   absorbs the error, so d_254 and d_25C are right, and the asserts only cover 0x54, 0x1DC, 0x20C and 0x25C.
   Shows whenever a word differs from the one 4 bytes below it. The writes function does cover these
   destinations, so the one compared call must have had equal values in each pair.

2. **0x00128C80 quat_self_from_matrix** - src/readable/matrix.c:2776-2779.
   The C stores {stale stack word, q0, q1, q2} at self+0x38..0x44; the original stores {q0, q1, q2, q3}.
   With A = the aligned frame base, esp is A-0x20 after `push esi`; `push eax; lea ecx,[esp+0x14]` puts the
   quaternion at A-0x10. The callee 0xB8870 ends in `ret 4` on both exits, so esp is A-0x20 again and
   `movss xmm0,[esp+0x10]` (128CA2) reads A-0x10 = q0, then +0x14/+0x18/+0x1C = q1, q2, q3. The C was
   evidently written as if the callee did not pop its argument.
   Shows on every call with [self+0x24] != 0. Even an identity matrix differs: original 0,0,0,1, C gives stale,0,0,0.
   The 2 "verified" calls therefore presumably took the null path, where only eax is compared.
   The routine is in six .rdata tables (0x22C7D4, 0x237494, 0x237574, 0x23799C, 0x237DC4, 0x237F34).
   Extra hazard for the fix: the scratch quaternion is placed as in the original frame but g_esp is not
   lowered first, so guest_call's argument, return mark and the callee's frame overlap it. If the lifted
   0xB8870 runs there, its q stores can hit its own saved ebx/ebp (entry esp = 0 or 0xC mod 16).

3. **0x001320B0 vec4_send_zero** - src/readable/leaves.c:2786-2788 with 2794. Depends on stack alignment.
   The scratch vec4 is at ((esp-4) & ~15) - 0x10, but g_esp is not lowered before guest_call, which writes
   the argument at esp-4 and the return mark 0xCA11BAC0 at esp-8 (readable.h, guest_call_raw).
   When entry esp = 4 mod 16 the scratch is esp-0x14..esp-5, so esp-8 is its fourth float: the target's
   +0xEC receives 0xCA11BAC0 instead of 0.0. The other three alignments are unaffected. The original lowers
   esp first (`and esp,-16; sub esp,0x10`), so its pushes land below the vec4.
   The only direct caller, 0x114C60, does not align its own stack, so the alignment is whatever its caller had.

4. **0x0005FF10 refresh_selection** - src/readable/objects.c:4220-4222. Wrong eax on the not-found path.
   When 0xE1B10 returns -1 the original does `xor eax,eax; mov [ebx+0x570],eax; ret` (5FF81), so eax = 0.
   The C returns (uint32_t)index = 0xFFFFFFFF. Memory is right (+0x570 = 0). Shows whenever a mode is set but
   [self+0x568] is not in the list. RET_INT would flag it, so the one compared call did not take this path.
   Low impact: the one direct caller (0x600E1) ignores eax.

## CHECK GAP

- **0x0005FF10 refresh_selection** - objects.c:4237-4238. Two over-wide ranges. The page 0x0020A000+0x1000
  ("callee working page") is invented: neither 0x5FE50 nor 0xE1B10 writes a global, and the page is the end of
  DSOUND and the start of BINK. All 0x574 bytes of the object are declared; the real writes are +0x500 (8),
  +0x534 (1), +0x56C (8).
- **0x0005D8F0 construct_vtables_22a7d4** - objects.c:4085. The 0x4000 length is invented. The last byte
  0x134650 writes is +0x3A7B (`mov [eax+0x3a78],ecx`), so 0x584 bytes past that are declared, snapshotted and
  restored for nothing. The code itself matches.
- **0x0004F7D0 movement_state_closed** - movement_states.c:816. The writes function always returns -1, so the
  shadow never compares it; its evidence is DAH_READABLE=trace, 2 Enter calls. The code matches. RET_VOID hides
  nothing I found: the C leaves the same eax, and the two Process senders I read (0x4C984, 0x9920D) ignore it.
- **0x00163BA0 construct_23a1f8** - nodes.c:547. Counts above 200 return -1 and are never compared. The limit is
  arbitrary: 200 vectors are 3.2 KB and the harness takes 96 KB. The code matches.
- **0x00050F30, 0x0005FF10, 0x00089A20** - objects.c:4438, 4211/4219, 4624 use guest_call_raw, which
  skips the trace-replay and leaf-log hooks, so those two modes cannot see these calls. Shadow is unaffected.

## WRONG NAME/COMMENT

- **0x00128C80** - matrix.c:2756-2760: "stored at self + 0x3C..0x44 as x, y, z ... self + 0x38 receives whatever
  the local frame slot held" is false (BUG 2). All four components go to +0x38..+0x44. The manifest summary
  ("0x38 keeps frame garbage") repeats it.
- **0x00088590 rec16_24_flag** - lists.c:1163: "*index = its index, or where the search stopped" describes a
  parameter that does not exist. The code matches.
- **0x0004F7D0** - movement_states.c:478: "detach-on-Closed" (marked there as inference) is not what the callee
  does. 0x7E5D0 jumps to 0x50A30 on [character+0x130], which replaces a 0 argument with its default object at
  +0x84 and switches to that; it detaches only if +0x84 is 0 too.

## UNSURE

- **0x0007B9F0, 0x00050F30** copy floats with fld/fstp, which turns a signalling NaN into a quiet one; the C
  copies `float` directly (elsewhere the project uses x87_float_copy for this). It matters only if a source
  field ever holds a signalling NaN. A shadow call with 0x7F800001 in self+0x18 (50F30) or self+0x1DC (7B9F0)
  would settle whether the built code differs.

---
# Batch 4 findings (objects.c forward_flag_zero .. small.c global_2487a8_flag_clear)

**Totals: 32 routines compared, 13 matching with nothing to report, 19 with findings (4 with a BUG, of which 2 matter in play), 0 not finished.**

All comparison was by reading the bytes; nothing was run in the game. Line numbers are the working tree of 2026-12-23.

## BUG

1. **0x0009BF40 forward_flag_zero, src/readable/objects.c:4253-4264: two wrong paths.**
   - **The callee's argument is always 0.** The original computes it at 9BF53-9BF6B: `test dl,dl / je`, `mov dl,[eax+0x116] / test dl,dl`, `mov byte [esp+4],1 / jne`, else `mov byte [esp+4],0`. It passes 1 when the caller's byte and the byte at self+0x116 are both non-zero. The C stores 0 unconditionally (line 4262) and never reads +0x116.
     Input: byte = 1, [self+0x116] != 0, group non-null. The original calls 0x21E10 with 1 (CLEARS flag 0x20 on the group's node); the C calls it with 0 (SETS it).
   - **The null test on the group is missing.** `mov ecx,[eax+0x10] / test ecx,ecx / je 0x9BF78` returns with `ret 4` and eax = self. The C always jumps to 0x21E10 (line 4256), which then dereferences group 0.
     Input: [self+0x10] == 0.
   - Reachability: 0xA2E36 always passes 0. The thunk at 0xA2E10 (`add ecx,0x48 / jmp 0x9BF40`) passes its own caller's byte through, so 1 is possible.
   - objects_writes_forward_flag_zero (4266) has the same missing null test: with group 0 it reads a NodeGroup at address 0 and declares ranges from it.
   - The name, the comment (4236-4239) and the manifest summary ("zero arg byte") describe the wrong behaviour too.

2. **0x000D2200 slot_take_or_release, objects.c:4858-4860: signed compare, the original is unsigned.**
   `mov dl,[ebx+8] / cmp dl,[eax+8] / jbe 0xD2234` (D221D-D2223). The C loads both as int8_t and tests `want > have`.
   Input: exactly one of the two priority bytes >= 0x80. Example want = 0x80, have = 0x01: the original refuses (al = 0, marks `owner`); the C takes the slot (al = 1, writes +8/+0xC). The struct field (int8_t, "signed") and the header comment repeat the error.

3. **0x001083B0 scale_record_tick, objects.c:5640: rounding of subnormal products.**
   `fld [esp+8] / fmul [ecx+0x30] / fstp [eax+8]` under single precision control rounds to 24 bits with a wide exponent, then again on the store. The C does one float multiply; x87_mul() exists for this. Differs only when the product is below 1.18e-38.
   Checked with the toolkit's round24 model: 0x00BC9869 * 0x3EB34873 gives 0x004209F8 through the x87 and 0x004209F9 in C. Negligible in play, but a real last-bit difference.

4. **0x00181490 construct_buffered_object, objects.c:4943-4966: fs:[0] is modelled wrongly (latent, no difference in the final result).**
   The original does `mov eax,fs:[0]`, `mov fs:[0],esp`, and restores it. In the lifted code that is MEM32(XBOX_FS_BASE), and XBOX_FS_BASE is defined as g_fs_base (gen/recomp_types.h:221): g_fs_base is the ADDRESS of the thread block, not the chain head. The C saves g_fs_base itself in the frame and points g_fs_base at the guest stack while 0xB8CE0 runs, and never touches fs:[0].
   It restores g_fs_base afterwards and 0xB8CE0 uses no fs, so self, eax and esp all end up right. Any fs access or thread-identity query during the call would use a stack address (kernel_rtl.c:274 returns g_fs_base as the thread id). Checks cannot see it: the saved word is in the ignored frame. The comment at 4943 ("SEH chain head") is wrong.

## CHECK GAP

5. **0x000D3D70 slot_object_setup, objects.c:3882-3884: a write is not declared.** When the held object survives (same key), the declared ranges are obj+0x04..0x4B and obj+0x4C..0x4F. 0xCFE50, called on this path at D3E67, also does `movss [ecx+0x50],xmm0` (CFE60). obj+0x50..0x53 is missing. The pool path is fine (0x64 bytes).

6. **0x001083B0 scale_record_tick, objects.c:5657-5675: three faults in the writes function.**
   - Line 5669 `n = animator_tick_writes(out, max, ...)` restarts at out[0], so the record+8 range added at 5665 is thrown away. It is still covered by accident for index 0..3 (each loaded channel declares +0..+0x17), but not for index >= 4.
   - The tick is predicted from the record's OLD +8. The original overwrites +8 with arg1 * scale before the tick, so the clip-end branch and the collected-key ranges (animation.c:830-831, 862, 891) are computed from the wrong time. Input: old time inside the clip, new time past its end; the flag words at animator+0x14/0x84/0xF4/0x164 and the sink entries are then undeclared (those of channels with no clip loaded, for the flags).
   - Shared helper writes_chan_resample (animation.c:822-905): 0xCC970 calls 0xCBB30 (channel_sample) at CCC7A and CCCAF, which writes bone records (0xF0 each), track cursors, materials and curve targets; animation_writes_channel_sample declares those. The helper declares bone and curve writes only under flag 8, so on the ordinary path (flag 8 clear) none are declared. This also affects 0xCCD90, and 0xCC970 where it uses this helper.

7. **All seven powers.c routines: 0x00097D70, 0x00098FA0, 0x00099120, 0x0009A6C0, 0x000A19F0, 0x000A1A30, 0x000A3C90.** powers_writes_decline (powers.c:492) returns -1 on every call, so the shadow harness always skips them: no memory, eax or esp comparison ever happens. The manifest has no replay entry for any of them; the file header says they were checked by comparing DAH_POWERS_LOG state-change lines. "verified, 1-3 calls, 0 mismatches" therefore means the log lines agreed. By reading, all seven match on every path, including NaN, and the helpers begin_target (0x97C90), end_target (0x98050) and state_tick (0x991A0) match too.

8. **Over-wide ranges (harmless, sizes not taken from the code):**
   - 0x000D36C0, objects.c:4690: self+0x2440 for 0x1404 bytes runs to +0x3844; the last write is the dword at +0x3808. 0x38 bytes too many.
   - 0x000D1E30, objects.c:5290: self+0..0x53 is declared on top of the exact ranges; +0x20..0x3F is never written (only +0x50 was needed).
   - 0x00048F10, small.c:4362: starts at self+0; the first write is at +0x10.

RET_VOID rows: 1083B0, 97D70, 98FA0, 99120, A19F0, A1A30, D4260, 37230, 6ACF0, 6AD00. No direct caller reads eax straight after the call. Callers that return at once pass eax on; see UNSURE.

## WRONG NAME/COMMENT

9. **0x000D9400 register_object_d91f0, objects.c:4088-4103.** The object is not registered: 0xB3EE2 ignores ecx and only swaps the global at 0x287998 with its argument. 0xD91F0 is code, not a "record": an exception filter (it tests C0000005, C000001D, C0000094, C00000FD...). The routine installs that filter and sets the callback 0xD9370 at [0x250A5C]+0x44. Behaviour matches.
10. **0x000D2200, objects.c:4795-4870.** Besides "signed": on the want > have path the handle marked is arg 1, the would-be NEW owner, and the slot is left alone. The comments say the current owner is released, and that owner and tag land in the slot "either way".
11. **0x000AF5B0 construct_ptr_array, objects.c:4752-4754.** Elements start at self+0, not +0x10: 40 * 0x110 = 0x2A80, exactly where the table starts, and the table holds self + i*0x110. The constructor runs on a sub-object at +0x10 of each element.
12. **0x00125040 attachment_vec3, objects.c:4281-4284.** "a frame byte nobody reads": it is read at once (`cmp byte [eax],0`, 125059) and picks the source; the same comment goes on to say so.
13. **0x000DB2D0 construct_manager, objects.c:5097-5099.** "the two buffer pointers": only one pointer is stored (+0x1A14 = self+0x24); +0x1C and +0x20 are zeroed.
14. **0x00181490, objects.c:4904-4913.** "zeroes ... the field at +0x14": +0x10 is zeroed, +0x14 is set to -1.

## UNSURE

- **0x00125040, overlapping output.** On the object path the original loads all three floats before storing (125064-125083); copy_float_triple copies one at a time. Different only if `out` overlaps the source at entry+0x54 or +0x58. The routine is reached only through vtables (0x235D3C, 0x237274); listing those call sites' `out` arguments would settle it.
- **RET_VOID through tail returns and vtables.** 1083B0 (e.g. from 0x5338F, 0x9F6B1, jumps at 0x9F720 and 0x9FD46), 99120, 98FA0, A19F0 and A1A30 are also reached by tail position or vtable slot. The vtable calls seen in this batch (+0x60 from A3C90, +0xA0 from 99120) ignore eax; the rest were not traced. Tracing them would settle it.

## Matching, nothing to report (13)

CE570, CFCE0, E9DD0, 134650, FF110, D4260, 2DDE0, 37230, 3A3F0, 42620, 51000, 6ACF0, 6AD00.

---
# Audit batch 5 (small.c, 56 routines)

Totals: 56 compared, 41 matching with nothing to report, 15 with findings (2 BUG, 8 CHECK GAP,
9 WRONG NAME/COMMENT; some routines appear under more than one heading). Not finished: none. UNSURE: 1.
All lines are in src/readable/small.c. Method: reading against the disassembly; nothing was run.

## BUG

1. 0x0006F620 noop_clear60, small.c:4264 (nothing_then_clear60). The store is conditional in the original:
   `0006F62E cmp edi, 0x84ebaeed` / `0006F634 jne 0x6f63d` / `0006F636 mov dword [esi+0x60], 0xffffffff`
   (edi = the stack argument). The C never tests the argument and always writes -1 to self+0x60.
   Shown by any call whose argument is not 0x84EBAEED: the original leaves self+0x60 alone, the C destroys it.
   The routine is a virtual method in five vtable slots (0x22BA38, 0x22BA50, 0x22BA68, 0x22BA98, 0x22BAB4).
   The writes function does cover +0x60, so shadow would catch it, unless the field already holds -1; the
   3 live calls evidently had the matching argument or a field already at -1.

2. 0x000E0A30 clear_far_flag, small.c:5469. Original is a BYTE store: `C6 81 88040000 00  mov byte [ecx+0x488], 0`.
   The C writes a uint32_t 0, so it also zeroes +0x489..+0x48B. Shown by any object with a nonzero byte there.
   The setter at 0xE0A20 and the reader at 0xE10FC also use a byte. I found no access with displacement
   0x489..0x48B in .text, so those bytes may be padding (harmless in play, still not what the original does).
   The 4-byte range at :5474 is wide enough to catch it; it passed because the bytes were already 0.
   When the store is fixed the range should be 1 byte (or stay 4 to keep guarding this).

## CHECK GAP

3. 0x00113EE0 reset_init_block, glue small.c:4471, RET_VOID. The original returns self
   (`00113EE0 mov eax, ecx`, eax never changed again) and its only caller uses it:
   `0005CE7E call 0x113ee0` / `0005CE83 mov [0x28679c], eax`. The glue never sets g_eax and RET_VOID means
   it is never compared. It works today only because that caller does `mov ecx, eax` just before the call,
   so the stale eax happens to equal self. Should be RET_INT with g_eax = self.

4. 0x000C6EB0 construct_params, glue small.c:4570, RET_VOID. Same: original returns self (`mov eax, ecx`), glue
   leaves eax stale, never compared. No visible harm found: the call at 0x131CF5 overwrites eax at once;
   the other route is the tail jump at 0xC6F88 (routine 0xC6F80, reached through a table at 0x23231C).

5. 0x001AA1C0 dword_copy_to_14, glue small.c:4007, RET_VOID. Original leaves eax = the source pointer
   (`mov eax, [esp+4]`); glue leaves eax stale, never compared. Callers: 0x18FCC0's overwrites eax;
   0x18FB60 overwrites only al, so the upper 24 bits of its own eax differ. No use of them found.

6. 0x000DDCE0 bitmap_clear_fwd, small.c:4765. Range is an invented 0x400 bytes from the start of the bitmap.
   The callee 0x19F2B0 writes only words[bit/32] for `count` bits. Exact, with B = self+4:
   first = (lo - [B+8]) >> [B+0xC]; count = ((hi + [B+0x10]) & ~[B+0x10]) >> [B+0xC]; nothing if count <= 0;
   words at [B+0x14]. The constructor call at 0xDC40F gives the bitmap 0x800 bytes, so 0x400 is half of
   the storage. With the built-in 0x600000-byte pool only about 0x180 bytes are used (0x800-byte blocks), so
   0x400 is over-wide there; a configured pool above 16 MB would write past it.

7. 0x000CE670 refresh_2745b4, small.c:4093. Range 0x270DB0 + 0x4000 is invented. The callee 0xCE570 writes
   0x3004 bytes at most (0x100 records of 0x2C, dword at +0x2C00, `rep stosd` of 0x100 dwords at +0x2C04).
   The excess also overlaps 0x2745B4, which is declared a second time.

8. 0x00089980 retire_global_block, small.c:4135-4138. Invented or wrong ranges:
   - 0x20A000 + 0x1000 "callee working page": nothing on this path writes there (0x8B3A0, 0x8A510, 0x89A20,
     0x899E0 all read).
   - 0x249AE4: only read, never written.
   - 0x263700 + 0x100: the real writes are [0x249AE4] + 0x3A40..0x3A8B. The image value 0x25FD38 puts them at
     0x263778..0x2637C3, inside the range, and I found no direct store to 0x249AE4 in .text, so coverage is right
     in practice, but by a fixed address and not from the pointer (the comment's 0x263784 start is wrong).
   - 0x265A00 + 0x100: the real writes are 0x265A0C..0x265A4B.

9. 0x000D3290 fill_stride_slots, small.c:5199. Range 0x1404 from +0x2440 ends at +0x3844; the slot array ends
   at +0x3840 and the last byte written is +0x380B. +0x3804 (8 bytes) is then declared twice, being inside slot 63.

10. 0x000816A0 tail_next_noop, small.c:5597. The original writes nothing (load, then `jmp 0x29b30`, a bare `ret`), but
    self+0x138 is declared as written so that the negative control has a byte to flip. That control only
    proves the harness sees its own flip. What is really checked is esp and callee-saved registers. The
    declared slot is read, not written, so small_writes_none is the honest entry.

## WRONG NAME/COMMENT

- 0x0006F620 noop_clear60, :4252. Comment and name omit the 0x84EBAEED test (see BUG 1). "eax = the no-op's residue (the
  argument)" is also wrong: 0xC7E80 is just `ret 4`, eax is whatever the caller had. The manifest repeats "eax=arg".
- 0x000C6EB0, :4482: says "-10.0 at +0x04"; the value is -9.8 (0xC11CCCCD), as the struct and code have it.
- 0x000BB5E0, :4840: "eax = the word" is wrong; it is an immediate store, eax is untouched.
- 0x00181460, :4945: the same wrong "eax = the word".
- 0x0010DC80, :5202: "bit 2 of the top byte" is wrong; `test ah, 2` is bit 9 of the dword (mask 0x200). Code is right.
- 0x000DDCE0, :4744: "cdecl" is wrong; it takes self in ecx and pops its argument (`ret 4`), i.e. thiscall.
- 0x000EC3E0, :4768: "split each ... into two byte-weighted floats" is wrong; only the smaller value is split (high part
  to [ecx], low byte to stack arg 2). The larger one is used only for the ratio. ecx and edx are both
  arguments, so it is fastcall, not thiscall. Code is right.
- 0x001AE3F0 set_boot_a, :5382: "boot flags / RNG seeds" is wrong here; 0x3EB2B8C3 is the float 0.3490659 (20 degrees in
  radians).
- 0x00089980, :4095: "tail-jump to 0x8A510 with whatever ecx the notification left" suggests ecx matters; 0x8A510
  starts with `mov ecx, 0x265a0c`.

## UNSURE

- 0x000C6EB0: whether anything reached through the table at 0x23231C (0xC6F80, tail jump) uses the returned eax.
  Settled by finding the code that reads that table (0x232318 is pushed in recomp_0045.c:1575).

## Matching (41)

82330 82570 82580 82590 89C70 AE9B0 B83C0 B8410 BB690 BBD10 C6EA0 C7330 CFCD0 D3230 D3240 D9BE0 D9BF0 E4D40 F81C0
FBC90 FBCA0 11DFD0 1226E0 1226F0 122C50 12B600 132030 135A50 135A60 166490 1707A0 1853A0 18F7C0 1A5AF0 1A9D70
1A9E80 1AA1D0 1AA930 1AE330 1AE390 1AE3C0

---
# Batch 6 findings

Totals: 41 routines compared (every one, all paths), 0 behaviour bugs. 17 have nothing to report;
24 have a finding below (check gap or wrong name/comment only). Not finished: none.
Static comparison only: nothing was built or run.

## BUG
None. Constants, strides, loop counts, compares, call arguments, stack pops and result registers match in all 41.

## CHECK GAP
All are declared ranges wider than the original writes. None hides a write: every byte the originals
write is declared. No RET_VOID row hides a result (init routines leave eax meaningless; the only
caller of 0xD4390, 0xD8430, discards it).
- 0x0017BD70 sincos_table_fill, vecmath.c:2699. Declares `4*n0 + 0x40` bytes at edi. The +0x40 is
  invented: the highest index written is n0-2 (enumerated for every n0 from 3 to 19999), so `4*n0`
  is enough. For n0 <= 2 the original returns at 0x17BD82 having written only the 8-byte header,
  yet the table range is still declared.
- 0x000D1DC0 retarget_masked, timing.c:980. Declares 0xA0 bytes from +0x91C. The mask is one byte
  (`movzx esi, byte`), so only channels 0..7 are reachable: +0x91C, +0x95C and +0x99C, 0x20 bytes
  each. +0x93C..+0x95B and +0x97C..+0x99B are never written.
- 0x001AF060 stamp_globals, small.c:4441. First range is 0x20 bytes; the original writes 0x1C
  (last store 0x2591E4). 0x2591E8..EB is never written.
- 0x001AE4B0, 0x001AE6F0, 0x001AE720, 0x001AE760, 0x001AE7A0, 0x001AE7F0, 0x001AE850
  init_class_b..h, small.c:5269-5275. Each declares the whole 0x10-stride array; only the first 8 bytes
  of each entry are written, +8..+0xF never.

## WRONG NAME/COMMENT
- 0x001AE5B0 init_cos_84, small.c:4695-4705 (also the manifest summary). The pushed constant 0x42AA0000
  is 85.0f, not 84.0f. The bits passed are right; the name, helper name and comments are wrong.
- 0x001AEB80 link_free_a, small.c:5333. 0x270AB0 is not a free list. It heads a registration
  list of static {factory function, next, pointer to instance slot} nodes: 0x181CB0 walks it, calls
  [node] when the slot is empty, and stores the result through [node+8]. The same applies to
  link_free_b..f (0x001AF490, 0x001AF4B0, 0x001AF4D0, 0x001AF6E0, 0x001AF740).
- 0x001AEFC0 init_free_records, small.c:5428. The first dword 0x2347D4 is not a "next_free_marker"; it
  is a vtable in .rdata (first entries 0xE6770, 0xE6130). +4 is a reference count
  (inc at 0xE6424, dec at 0xE644C), and freed indices go on a separate stack at 0x27DF30.
- 0x001AE400/410/420 set_boot_b/c/d and 0x001AEF30/F40 set_boot_e/f, small.c:5382. "boot flags / RNG
  seeds" is wrong. b, c, d are floats: -1.0472, -0.34907, +0.08727 (-60, -20, +5 degrees in
  radians; b is read as a float at 0x4D140). e and f store the addresses 0x275198 and 0x275188.
- 0x000D4390 build_trig_tables, vecmath.c:721-722. "2^-15 up to just under 1, eight steps per octave" is
  wrong. `(k | 0x1C0) << 21` gives four steps per octave, from 2^-15 (k=0) to 1.75 (k=63).

## UNSURE
None.

# Second audit: the 87 routines with 4 to 10 calls

---
# Findings, batch 7 (17 routines, arrays.c and classes.c)

Totals: 17 compared, 7 matching with no remarks, 10 with findings, 0 not finished.
- BUG in 4: 59B40, 5AE00, 67480, 8A690. 67480 and 8A690 are reachable today, but the only wrong thing is a dead argument slot (a shadow mismatch, no game effect). 59B40 and 5AE00 give wrong records or run away, but their only callers always append at the end, so those paths do not run today.
- CHECK GAP or comment only in 6: 59E50, 680E0, 69660, 8A620, CE870, 20950.
- Matching, no remarks: CEEE0, 1A790, 605F0, 67450, AA6C0, 12C060, 146070.

Line numbers are from the working tree as read. E = esp at entry (E+4 = arg0, E+8 = arg1). The live shadow compares the 64 bytes from E+4 on every call (registry.c:4168, 4578), so a wrong or missing argument-slot store is a mismatch as soon as that path runs.

## BUG

1. **0x5AE00 gap_shift_records, arrays.c:2371-2380: the first copy loop runs the wrong way.**
   - Original: source ebx = self+4+idx*8 (5AE44), destination esi = self+4+(idx+g)*8 (5AE48), then `mov ebp,[ebx]; mov [esi],ebp` (5AE54). Records move UP by g.
   - C: src = idx+g, dst = idx. It copies the stale slots past the end down over the live records. The null test sits on the same address as the original's, but there that address is the destination.
   - Shown by: any insert not at the end (n1 > 0 and g > 0). With count 3, inserting 1 at index 1, the original does rec3=rec2, rec2=rec1. The C does rec2=rec3 (garbage), rec2=rec1, so the old rec2 is lost and rec3 is never written.
   - Reach: the only caller (0x5B820, call at 5B863) passes arg1 = self+4+count*8, so n1 = 0 on all current calls.

2. **0x59B40 insert_range_76, arrays.c:3216-3217, 3221, 3229: signed tests done unsigned.**
   - Original: `test eax,eax; jle` on n_after (59B82, 59B9C), `test ecx,ecx; jle` on head (59BA9), `test edi,edi; jle` on tail (59BEF), all signed. In the C, n_after, head, tail and k are uint32_t.
   - Shown by: inserting more elements than follow the insertion point (n_ins > n_after > 0, e.g. 2 before the last one). tail = -1: the original skips the second loop, the C loops 0xFFFFFFFF times and runs off the vector. A negative n_after (arg1 past the end) or a negative n_ins with n_after > 0 also takes the wrong path.
   - Reach: the only caller is 0x59E50, whose only caller (0x59EB0) passes the end, so n_after = 0.

3. **0x59B40 again, arrays.c:3247-3249: wrong final values in both argument slots.** The original uses the slots as loop counters.
   - E+8 is set to head at 59BBA and counted down at 59BE5, so it ends at 0 when head > 0. The C leaves head.
   - E+4 is set to tail and counted down at 59C1D, so it ends at 0 when tail > 0. The C leaves tail. (tail <= 0 stays as stored, which the C has right.)
   - Shown by: any insert not at the end. The slots are dead after `ret 8`.

4. **0x67480 record64_erase, arrays.c:395-414: missing store to the arg1 slot.** When n > 0 the original keeps its destination pointer in E+8 (674BD, 674DD). It ends as self+4+(at+n)*64. The C leaves arg1 there.
   - Shown by: erasing a range with records after it. Reachable now: 0x68D10 (call at 68D99) erases one record from the middle of the vector. The other four calls erase everything (n = 0).
   - Records, count and eax are right.

5. **0x8A690 record12_erase, arrays.c:1777-1796: missing store to the arg1 slot.** When tail > 0 the original counts down in E+8 (8A6F4, 8A71B), which ends at 0. The C leaves arg1 there.
   - Shown by: erasing an entry that is not the last. Reachable now: 0x8AFB0 and 0x8B020 erase one found entry. The other four calls erase everything (tail = 0).
   - Records, count and eax are right.

### Outside this batch, found while following callees
- **0x69480 vector56_open_gap, arrays.c:1674-1701** (callee of 69660, manifest state "written", not "verified"). Three differences:
  - arg1 is an absolute address (69660 passes the element address; the original computes (count*56 - arg1 + self+4)/56 at 6949A-694C2). The C uses `at = arg1/56` as an index and never subtracts self+4. For addresses below 0x80000000 count-at is negative, so nothing is ever shifted. The writes function (1715) has the same error.
  - eax: the original returns the new count, `mov eax,[ebx]; add eax,ebp` (6957C-69580). The C returns count-1, or the last source index. This differs even on a plain append. 69660 ignores that eax.
  - The argument-slot stores (E+4 set to 0 at 694D2, or used as a counter; E+8 used as the source pointer) are missing.
  - The manifest records 3 replay cases with 0 mismatches, which does not fit the eax difference. Its replay result should be redone.

## CHECK GAP

1. **0x59E50 vector76_append (writes, arrays.c:1879-1884) and 0x69660 vector56_append (writes, arrays.c:1840-1845):** only one slot at the element argument is declared. If that argument is not the end, the gap call also moves every later record up (to end + one record), and that is not declared. Latent: the only callers (0x59EB0, 0x69950) pass the end. 59E50 also declares [self+0], which the original never writes.
2. **0x680E0 rebuild_spawn_vector, arrays.c:3083:** declares 0x40 bytes at the generator 0x278A58. The original writes 4 (D4300 stores only [ecx]; rng_writes declares 4). 0x40 is invented. Line 3080 is also over-wide: it covers (old count + sub count) records, but the vector is emptied first, so only sub-count records are written.
3. **0x59B40, arrays.c:3261:** declares the whole vector from its first element. The original writes only from the insertion region upwards. A vector over 96 KB would be skipped for that reason alone.
4. **0x5AE00, arrays.c:2416-2417:** declares all records from the first, plus 8 invented bytes past the last one written.
5. **0x67480, arrays.c:425:** returns -1 for more than 512 moved records ("32 KB harness cap"). The pool is now 96 KB (readable.h:245), so the limit is stale.
6. **0x20950 construct_2275fc:** declares sizeof(Class226E60) = 0x48. The last byte written is +0x44, so 3 padding bytes are extra. Harmless.

## WRONG NAME/COMMENT

- **0x8A620 record72_find, arrays.c:1730 and 1757:** "The first argument is not read" and "(out *, key *, unused)". There are two arguments (`ret 8`): the first is the output pointer and is used (8A664, 8A677). There is no third. The code is right.
- **0x59E50 (arrays.c:1848) and 0x69660 (arrays.c:1810):** "points at the last element". It is the insertion position, and the callers pass the end, one past the last element. With the real last element the new record would go before it.
- **0x5AE00, arrays.c:2358-2359:** "m records slide down one gap backward". Both loops move records up by g; this comment matches bug 1.
- **0xCE870 count_used_3404, arrays.c:749:** the "residue" g_edx = table pointer is only right when the table is null or its loop does not run. Otherwise edx ends at table + 4 + 8*(last+1) (CE888, CE896). The caller (0x107D10) does not use edx.
- **0x20950, classes.c:1404-1405:** Class226E60 has zeroed[6] at +0x24 and unknown +0x3C. The callee 0x94CB0 clears 7 dwords, so +0x3C is zeroed too. Behaviour is right because the C calls the callee.

## UNSURE

None.

---
# Audit batch 8 findings (classes.c through lists.c)

Totals: 25 routines compared, 22 matching in behaviour, 3 with a behaviour BUG (one of them also a CHECK GAP), 3 others with comment errors only, 0 not finished, 0 UNSURE.

All line numbers are in src/readable/. Everything was settled by reading the disassembly; nothing was run.

## BUG

1. 0x0007E880 gauge_drain, damage.c:155-159 (glue damage.c:161). The global lock byte is not tested.
   - Original: `0007E887 mov al,[0x2867AC]; 0007E88C test al,al; 0007E88E jne 0x7E8A2` returns without touching the gauge when the byte is non-zero.
   - The C only tests the gauge's own flags (inside gauge_set), so it drains the gauge anyway.
   - Shown by: gauge flags (+0x10) == 0 and byte [0x2867AC] != 0. Original leaves +0x08 alone and returns eax = that byte (upper bits 0); C writes +0x08 and returns gauge_set's eax.
   - The byte is set at run time by 0x0009DF70. The existing writes range (the whole Gauge) and RET_INT would catch this; the 7 live calls never had the byte set.

2. 0x0004B610 mark_subtree_flag20, lists.c:2902-2906. A condition is missing.
   - Original: `0004B61F mov edx,[ecx+0x2C]; 0004B622 shr edx,5; 0004B625 test dl,1; 0004B628 jne 0x4B632` skips BOTH `or [ecx+0x2C],0x20` and `or [eax+0x4C],8` when the sub-object's bit 0x20 is already set.
   - The C always does both. The first is harmless (bit already set), the second is not: obj+0x4C gets bit 8.
   - Shown by: [holder+4] != 0, sub-object flags +0x2C already with 0x20, obj+0x4C with bit 8 clear. Original leaves obj+0x4C alone; C sets bit 8.
   - The routine's own header comment states the condition, and leaves.c:1047 has the same pattern written correctly. The writes function declares obj+0x4C, so the check is not blind; the input did not occur in 6 calls.

3. 0x000DDF10 erase_six_lists, containers.c:4399-4407 (impl), glue 4409. A store is missing.
   - Original: `000DDF1D mov dword ptr [esi],0x234014` sets the object's class word (vtable) before the first erase. This is a destructor body.
   - The C never writes [self+0].
   - Shown by: any call where [self] is not already 0x00234014. The constructor (0x000DDE55 onward) stores the same value and the only direct caller is that class's own deleting destructor 0x000DE820 (its only reference in the image is at 0x0023401C, in that vtable), so for a plain object of this class the store changes nothing. That is why it never showed.

## CHECK GAP

1. 0x000DDF10 erase_six_lists, containers_writes_erase_six_lists, containers.c:4415-4437. [self+0], 4 bytes, is not declared although the original writes it on every call. BUG 3 therefore cannot be detected by the check, whatever the input.
   - Lesser: `steps` (limit 64) is shared by all six lists, so a call with more than 64 nodes in total is skipped, not compared.

## WRONG NAME/COMMENT

1. 0x000DDF10, comment at containers.c:4395: does not mention the class word store; it is the destructor of the class with vtable 0x00234014, not just an erase. The manifest summary has the same omission.
2. 0x0007E880, comment at damage.c:154: does not mention the [0x2867AC] gate.
3. 0x0004B610, header comment at lists.c:2855-2856: says the object's +0x4C gets "flag bit 0x20". The original ORs 8 into +0x4C; 0x20 goes only to +0x2C of the sub-object. The manifest summary omits the condition.
4. 0x0006B730 recognise_id_6b730, comment at ids.c:226: "two store a handler address". Only 0x00119500 is code. 0x0022B4FC is the address of a string beginning "ufo-rele", and 0x0022B508 is the string "ufo.log". The C stores the right values.
5. 0x0018CB80 init_18cb80, classes.c:850: `g_ecx = 0` is commented "residue: 1.0f's bits". ecx = 0 is right; the 1.0f bits are left in edx, which the glue does not set (scratch register, not compared).
6. 0x00069170 name_flags_apply, manifest convention "cdecl 2p; ret 8": callee pops, so it is stdcall. The glue is right.

## UNSURE

None.

## Notes on RET_VOID rows (checked, no finding)

- 0x0002EAA0 and 0x000660E0 leave eax = the out pointer; the glue does not set it. Each has one direct caller (return addresses 0x0002FD10 and 0x0006645F), both reload eax before using it, and no pointer to either exists in the XBE.
- 0x00069170: both callers (0x00069420, 0x00069460) ignore eax.
- 0x000DDF10: its caller 0x000DE820 ignores eax.

## Compared and matching in behaviour (22)

0x0018CB80, 0x0002EAA0, 0x000660E0, 0x00069170, 0x00059560, 0x0004C280, 0x000D7F40, 0x000E0BB0, 0x00122720, 0x000D0960, 0x00043370, 0x0006B730, 0x0008DC70, 0x00018FB0, 0x00097B30, 0x000FA2F0, 0x001046D0, 0x00112E90, 0x00128B30, 0x00131540, 0x00139960, 0x0006AD10.

---
# Findings, batch 9 (lists.c .. powers.c)

Totals: 19 compared, 13 matching with nothing to report, 6 with findings, 0 not finished.
No wrong behaviour found on any input the game is known to produce. There are 3 latent
differences, 3 check gaps, 1 wrong comment and 1 unsure.
All paths and line numbers are in /var/home/paul/Projects/agents/dah/my_xbox_game/src/readable/.

## BUG (latent only: real differences from the bytes, no known game input reaches them)
- 0x000D1C80 flag_objects, objects.c:4368 (flag_objects_table, `if (obj == 0u) continue;`):
  the original has no null test. 000D1C95 `mov eax,[esi]` / 000D1C97 `cmp word [eax+0x44],0`
  dereferences the slot at once (same at 000D1CC4). The C skips a null slot. Shows only with a
  null entry in the +0x454 or +0x898 table, where the original reads address 0x44.
  The writes function (objects.c:4401) has the same invented skip.
- 0x00097C90 begin_target, powers.c:178-188: two small differences.
  a) 00097CFF `mov ecx,[esi+0x20]` reloads the character after the 0x0009FFF0 call; the C uses
     the `chr` it read before it. Shows only if set-mode's callees change ability+0x20.
  b) 00097D0C `mov al,[esi+0x34]` returns the raw byte; the C returns `!= 0` as 0/1. Shows only
     if +0x34 holds something other than 0/1. The four stores to it found in the ability code
     (recomp_0014.c:5925, 6129, 6681, 6940) write 0 or 1, and the 12 direct callers either
     test al against 0 or ignore it.

## CHECK GAP
- 0x000D3250 update_used_slots, objects.c:4152: the writes function declares only the slot array
  (0x40 * 0x90). Both callees also write a word in the slot's object: 0x000D3CC0 at 000D3CE7 and
  0x000D3EA0 at 000D3EC3, `mov [ecx+0x46],ax` with ecx = [slot+4]. Missing range: [slot+4]+0x46,
  2 bytes, for each slot with a non-null +4. The write is idempotent (& 0xFEFF, | 4), so running
  it twice does no harm, but shadow never compares it. The C behaviour is right.
- 0x0004FFD0 movement_state_opening, movement_states.c:816 (movement_state_writes_decline):
  always -1, so shadow mode always skips it. Only trace/replay can compare it.
- 0x00097C90 begin_target and 0x00098050 end_target, powers.c:492 (powers_writes_decline): the
  same, always -1. Both also write directly (+0x34, +0x37, and +0x38 in end_target), so those
  bytes too are checked only by trace/replay.

## WRONG NAME/COMMENT
- 0x000677B0 construct_physics_descriptor, objects.c:5312-5315: "0.1f at its head and a 0.5f at
  +0x44" is wrong. The 0.1f values are at +0x24, 0x64, 0xA4, 0xE4, 0x124 and the 0.5f values at
  +0x28, 0x68, 0xA8, 0xE8, 0x128: adjacent words. The code is right: all 71 stores were
  checked by a script against the disassembly.

## UNSURE
- 0x0004FFD0 movement_state_opening, movement_states.c, clip_in_flight (line 470):
  `!((float)guest_pop_st0() >= 1.0f)`. The original (0005005F fcomp) compares ST0 unrounded. Equal
  when the x87 is in single precision, which readable.h says the title uses. In double precision
  a progress just under 1.0 rounds up to 1.0 and the C says "finished" one frame early. Settled by
  confirming the control word on the thread that runs the handler, or by dropping the cast.

## Matching
0x00075470, 0x000FD7A0, 0x00118000, 0x000C6AE0, 0x00181050, 0x0003BF90, 0x0005A4F0, 0x0007B9C0,
0x000AAD90, 0x000D0160, 0x000D19D0, 0x000D39A0, 0x000DBCE0.

RET_VOID rows: no direct caller of 0x0007B9C0, 0x000D1C80, 0x000D3250 or 0x00098050 reads eax
after the call (a few callers of 0x00098050 return at once with eax untouched; their own callers
were not followed). 0x000991A0, which dispatches state handlers, does not read eax after handlers such
as 0x0004FFD0. 0x0007B9C0 and 0x00098050 are also in vtables (0x0022C708, 0x0022C788; 0x0022F230,
0x0022F388); their indirect callers were not traced.

---
# Batch 10 findings (powers.c to vertex.c)

Totals: 26 routines compared, 21 matching with no findings, 5 with findings (0 behaviour bugs), 0 not finished.
Static comparison only; nothing was run. Callees followed: 0x98050, 0x4F6B0, 0x991A0, 0xFF250, 0xFF1E0,
0xD51D0, 0xC7E80, 0x21E10, 0x19E6E0, 0x10DAC0.

## BUG
None found.

## CHECK GAP
- 0x0009A760 lock_end, powers.c:492 (registry.c:2776): `powers_writes_decline` always returns -1, so the shadow
  harness runs only the original and counts the call as skipped, not as a call (registry.c, the `pre.n < 0` branch).
  The manifest's "7 calls, 0 mismatches" therefore cannot be a shadow comparison with the present row. By reading,
  the C does match on both paths, including the inlined 0x98050 and state-change helpers. RET_VOID is moot here,
  since nothing is compared; whether callers through the vtable slot (0x0022F4D8) use eax was not checked.
- 0x000FEF30 retire_record_node, records.c:592-600, and 0x000FEFD0 record_use_register, records.c:411-416 (minor):
  the writes functions declare +0x1F8/+0x246 of the record at table position `index`. The callee 0xFF1E0 writes
  through that record's own first dword instead (`mov edx,[ecx]; imul edx,edx,0x92` and `mov ecx,[ecx]; imul
  ecx,ecx,0x248`). The ranges are right only while record[i].index == i. The constructor 0xFF390 sets it that way
  (0 to 3); I did not search for a later writer. If the two differ, the real write is undeclared. The C behaviour
  itself is right: it uses the record's own index too.

## WRONG NAME/COMMENT
- 0x000FEF30 retire_record_node, struct fields at records.c:523-524 and 533:
  - `prev_0x00` and `next_0x04` are swapped. 0xFEFD0 appends to the same list with new->[0] = header,
    new->[4] = old tail, old tail->[0] = new, so +0 is next and +4 is prev (as UpdateNode in the same file says).
  - `free_0x20` is not a free count: 0xFEFD0 does `inc [eax+0x20]` when it takes a node and this routine decrements
    it when it gives one back. It counts nodes in use (UpdateRegistry calls it `count`).
- 0x001A4250 set_class_240120, small.c:4961: the comment says "eax = the word". The original is
  `mov dword ptr [ecx], 0x240120; ret` and leaves eax alone. The code and the manifest are right.
- 0x0010DCA0 vertex_sized_total, vertex.c:328-332 (comment, name, `extra_0x04`): it is described as a byte total. The result
  is an address: base (+4) plus the sizes of all ten parts, i.e. the data gated by flag 0x400. Both direct callers
  dereference it (0x44FD0 and 0xAB461: `call 0x10dca0; mov eax,[eax]`). +4 is the base, as in VertexFormat.

## UNSURE
- Whether record[i].index can ever differ from i (the second CHECK GAP). A search of every store to the first dword
  of a 0x248-byte record, or a check of the four records during play, would settle it.

## Matching, no findings
0xFF280, 0xFF3C0, 0x6DC70, 0x70670, 0x9C120, 0xC00C0, 0xDA180, 0xDA390, 0xDB7F0, 0xDB940, 0x12B5F0, 0x17BC20,
0x184460, 0x1A4210, 0x1A9880, 0x1AA300, 0x197160, 0x11C080, 0x10DAC0, 0x10DB90, 0x10DBD0.
RET_VOID rows: 0x6DC70, 0xDA390 and 0x1A4250 never touch eax, so nothing is hidden; 0xFEF30 has one direct caller
(0x100952), which clears eax straight after.
