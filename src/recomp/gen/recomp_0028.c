/**
 * dah - Recompiled code chunk 28
 * Functions: 250 (0x0011C4B0 - 0x00124980)
 */

#define RECOMP_GENERATED_CODE
#include "recomp_funcs.h"
#include <math.h>

/**
 * sub_0011C4B0
 * Original: 0x0011C4B0 - 0x0011C6DD (557 bytes, 188 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011C4B0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011C4B0: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(8));
    esp = esp - 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    PUSH32(esp, 0xFFFFFFFFu);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C4BEu); RECOMP_ABI_CALL(0x00139580u, sub_00139580); /* call 0x00139580 */

loc_0011C4BE: ;
    PUSH32(esp, 1);
    ecx = esi;
    edi = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C4C9u); RECOMP_ABI_CALL(0x001392D0u, sub_001392D0); /* call 0x001392D0 */

loc_0011C4C9: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x963C8F1Eu) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0x963C8F1Eu (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_A(_fa, _fb)) goto loc_0011C655; /* ja: above (unsigned >) */

loc_0011C4D5: ;
    if (CMP_EQ(_fa, _fb)) goto loc_0011C61F; /* je: equal / zero */

loc_0011C4DB: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x688EAE1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0x688EAE1 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011C5EC; /* je: equal / zero */

loc_0011C4E7: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x3B8E7EE1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0x3B8E7EE1 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011C541; /* je: equal / zero */

loc_0011C4EF: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x8657D158u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0x8657D158u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011C539; /* jne: not equal / not zero */

loc_0011C4F7: ;
    SET_LO8(edx, 1);
    ecx = 1;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C503u); RECOMP_ABI_CALL(0x0011C2A0u, sub_0011C2A0); /* call 0x0011C2A0 */

loc_0011C503: ;
    edi = eax;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011C539; /* je: equal / zero */

loc_0011C509: ;
    PUSH32(esp, 2);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C512u); RECOMP_ABI_CALL(0x001394B0u, sub_001394B0); /* call 0x001394B0 */

loc_0011C512: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011C528; /* jne: not equal / not zero */

loc_0011C516: ;
    PUSH32(esp, 2);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C51Fu); RECOMP_ABI_CALL(0x00139490u, sub_00139490); /* call 0x00139490 */

loc_0011C51F: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM8(esp + 8) = 1;
    if (CMP_EQ(_fa, _fb)) goto loc_0011C52D; /* je: equal / zero */

loc_0011C528: ;
    MEM8(esp + 8) = 0;

loc_0011C52D: ;
    eax = MEM32(esp + 8);
    PUSH32(esp, eax);
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C539u); RECOMP_ABI_CALL(0x0011C0D0u, sub_0011C0D0); /* call 0x0011C0D0 */

loc_0011C539: ;
    POP32(esp, edi);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    POP32(esp, esi);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011C541: ;
    ecx = esi;
    MEM32(esp + 8) = 0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C550u); RECOMP_ABI_CALL(0x001390A0u, sub_001390A0); /* call 0x001390A0 */

loc_0011C550: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(2) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 2 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011C562; /* jl: less (signed <) */

loc_0011C555: ;
    PUSH32(esp, 2);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C55Eu); RECOMP_ABI_CALL(0x00139510u, sub_00139510); /* call 0x00139510 */

loc_0011C55E: ;
    MEMF(esp + 8) = (float)fp_top(); fp_pop(); /* fstp */

loc_0011C562: ;
    _cf = 0; /* xor clears CF */
    edi = 0; /* xor self */
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    ecx = esi;
    MEM32(esp + 0xC) = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C56Fu); RECOMP_ABI_CALL(0x001390A0u, sub_001390A0); /* call 0x001390A0 */

loc_0011C56F: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(3) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 3 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011C581; /* jl: less (signed <) */

loc_0011C574: ;
    PUSH32(esp, 3);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C57Du); RECOMP_ABI_CALL(0x00139580u, sub_00139580); /* call 0x00139580 */

loc_0011C57D: ;
    MEM32(esp + 0xC) = eax;

loc_0011C581: ;
    PUSH32(esp, ebx);
    PUSH32(esp, ebp);
    ecx = esi;
    _cf = 0; /* xor clears CF */
    ebp = 0; /* xor self */
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C58Cu); RECOMP_ABI_CALL(0x001390A0u, sub_001390A0); /* call 0x001390A0 */

loc_0011C58C: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(4) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 4 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011C59C; /* jl: less (signed <) */

loc_0011C591: ;
    PUSH32(esp, 4);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C59Au); RECOMP_ABI_CALL(0x00139580u, sub_00139580); /* call 0x00139580 */

loc_0011C59A: ;
    ebp = eax;

loc_0011C59C: ;
    ecx = esi;
    _cf = 0; /* xor clears CF */
    ebx = 0; /* xor self */
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C5A5u); RECOMP_ABI_CALL(0x001390A0u, sub_001390A0); /* call 0x001390A0 */

loc_0011C5A5: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(5) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 5 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011C5B5; /* jl: less (signed <) */

loc_0011C5AA: ;
    PUSH32(esp, 5);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C5B3u); RECOMP_ABI_CALL(0x001395A0u, sub_001395A0); /* call 0x001395A0 */

loc_0011C5B3: ;
    ebx = eax;

loc_0011C5B5: ;
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C5BCu); RECOMP_ABI_CALL(0x001390A0u, sub_001390A0); /* call 0x001390A0 */

loc_0011C5BC: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(6) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 6 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011C5CC; /* jl: less (signed <) */

loc_0011C5C1: ;
    PUSH32(esp, 6);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C5CAu); RECOMP_ABI_CALL(0x001395A0u, sub_001395A0); /* call 0x001395A0 */

loc_0011C5CA: ;
    edi = eax;

loc_0011C5CC: ;
    ecx = MEM32(esp + 0x10);
    edx = MEM32(esp + 0x14);
    PUSH32(esp, edi);
    PUSH32(esp, ebx);
    PUSH32(esp, ebp);
    PUSH32(esp, ecx);
    ecx = 1;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C5E2u); RECOMP_ABI_CALL(0x0011C320u, sub_0011C320); /* call 0x0011C320 */

loc_0011C5E2: ;
    POP32(esp, ebp);
    POP32(esp, ebx);
    POP32(esp, edi);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    POP32(esp, esi);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011C5EC: ;
    SET_LO8(edx, 1);
    ecx = 1;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C5F8u); RECOMP_ABI_CALL(0x0011C2A0u, sub_0011C2A0); /* call 0x0011C2A0 */

loc_0011C5F8: ;
    edi = eax;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011C617; /* je: equal / zero */

loc_0011C5FE: ;
    PUSH32(esp, 2);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C607u); RECOMP_ABI_CALL(0x00139510u, sub_00139510); /* call 0x00139510 */

loc_0011C607: ;
    MEMF(esp + 0xC) = (float)fp_top(); fp_pop(); /* fstp */
    edx = MEM32(esp + 0xC);
    PUSH32(esp, edx);
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C617u); RECOMP_ABI_CALL(0x0011C050u, sub_0011C050); /* call 0x0011C050 */

loc_0011C617: ;
    POP32(esp, edi);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    POP32(esp, esi);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011C61F: ;
    SET_LO8(edx, 1);
    ecx = 1;
    MEM32(esp + 0xC) = 0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C633u); RECOMP_ABI_CALL(0x0011C2A0u, sub_0011C2A0); /* call 0x0011C2A0 */

loc_0011C633: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011C63E; /* je: equal / zero */

loc_0011C637: ;
    eax = MEM32(eax + 0x18);
    MEM32(esp + 0xC) = eax;

loc_0011C63E: ;
    ecx = MEM32(esp + 0xC);
    PUSH32(esp, ecx);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C64Au); RECOMP_ABI_CALL(0x00139120u, sub_00139120); /* call 0x00139120 */

loc_0011C64A: ;
    POP32(esp, edi);
    eax = 1;
    POP32(esp, esi);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011C655: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0xAFCD3B6Fu) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0xAFCD3B6Fu (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011C6B1; /* je: equal / zero */

loc_0011C65D: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0xFF62DA04u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0xFF62DA04u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011C539; /* jne: not equal / not zero */

loc_0011C669: ;
    SET_LO8(edx, 1);
    ecx = 1;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C675u); RECOMP_ABI_CALL(0x0011C2A0u, sub_0011C2A0); /* call 0x0011C2A0 */

loc_0011C675: ;
    edi = eax;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011C6A9; /* je: equal / zero */

loc_0011C67B: ;
    PUSH32(esp, 2);
    ecx = esi;
    MEM32(esp + 0x10) = 0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C68Cu); RECOMP_ABI_CALL(0x00139430u, sub_00139430); /* call 0x00139430 */

loc_0011C68C: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011C69D; /* je: equal / zero */

loc_0011C690: ;
    PUSH32(esp, 2);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C699u); RECOMP_ABI_CALL(0x00139510u, sub_00139510); /* call 0x00139510 */

loc_0011C699: ;
    MEMF(esp + 0xC) = (float)fp_top(); fp_pop(); /* fstp */

loc_0011C69D: ;
    edx = MEM32(esp + 0xC);
    PUSH32(esp, edx);
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C6A9u); RECOMP_ABI_CALL(0x0011C080u, sub_0011C080); /* call 0x0011C080 */

loc_0011C6A9: ;
    POP32(esp, edi);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    POP32(esp, esi);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011C6B1: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(edx, 0); /* xor self */
    _fa = (uint32_t)(LO8(edx)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    ecx = 1;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C6BDu); RECOMP_ABI_CALL(0x0011C2A0u, sub_0011C2A0); /* call 0x0011C2A0 */

loc_0011C6BD: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    SET_LO8(eax, (CMP_NE(_fa, _fb)) ? 1 : 0); /* setne */
    MEM8(esp + 0xC) = LO8(eax);
    ecx = MEM32(esp + 0xC);
    PUSH32(esp, ecx);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C6D2u); RECOMP_ABI_CALL(0x001390D0u, sub_001390D0); /* call 0x001390D0 */

loc_0011C6D2: ;
    POP32(esp, edi);
    eax = 1;
    POP32(esp, esi);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011C6E0
 * Original: 0x0011C6E0 - 0x0011C6EE (14 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011C6E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011C6E0: ;
    PUSH32(esp, 6);
    PUSH32(esp, 0x236A60);
    PUSH32(esp, edx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C6EDu); RECOMP_ABI_CALL(0x001393B0u, sub_001393B0); /* call 0x001393B0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011C6ED: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_0011C6F0
 * Original: 0x0011C6F0 - 0x0011C717 (39 bytes, 14 insns)
 * Category: game_vtable
 * CC: thiscall, 3 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011C6F0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011C6F0: ;
    eax = MEM32(esp + 0xC);
    PUSH32(esp, esi);
    esi = ecx;
    ecx = MEM32(esp + 8);
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C704u); RECOMP_ABI_CALL(0x0010D690u, sub_0010D690); /* call 0x0010D690 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011C704: ;
    edx = MEM32(esp + 0xC);
    MEM32(esi) = 0x236AB8;
    MEM32(esi + 0x18) = edx;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 16; return; /* ret 12 */

}

/**
 * sub_0011C720
 * Original: 0x0011C720 - 0x0011C73B (27 bytes, 8 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011C720(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_0011C720: ;
    eax = MEM32(esp + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x73E251C2) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x73E251C2 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011C730; /* jne: not equal / not zero */

loc_0011C72B: ;
    SET_LO8(eax, 1);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

loc_0011C730: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xCDDBBC04u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xCDDBBC04u (32-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_0011C740
 * Original: 0x0011C740 - 0x0011C746 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011C740(void)
{
    int _cf = 0; /* carry flag */

loc_0011C740: ;
    eax = 0x73E251C2;
    esp += 4; return; /* ret */

}

/**
 * sub_0011C750
 * Original: 0x0011C750 - 0x0011C756 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011C750(void)
{
    int _cf = 0; /* carry flag */

loc_0011C750: ;
    eax = 1;
    esp += 4; return; /* ret */

}

/**
 * sub_0011C760
 * Original: 0x0011C760 - 0x0011C765 (5 bytes, 1 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011C760(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011C760: ;
    g_seh_ebp = ebp; sub_0010D870(); return; /* tail jmp 0x0010D870 */

}

/**
 * sub_0011C770
 * Original: 0x0011C770 - 0x0011C81E (174 bytes, 57 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011C770(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011C770: ;
    _fb = (uint32_t)(0x10) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x10));
    esp = esp - 0x10;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, esi);
    esi = ecx;
    ecx = MEM32(esi + 4);
    eax = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x34); PUSH32(esp, 0x0011C77Eu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011C77Bu); } /* indirect call */
    }

loc_0011C77E: ;
    edx = MEM32(eax);
    ecx = esp + 8;
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, ecx);
    ecx = eax;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x18); PUSH32(esp, 0x0011C78Au); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011C787u); } /* indirect call */
    }

loc_0011C78A: ;
    ecx = esp + 8;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C793u); RECOMP_ABI_CALL(0x000D4EA0u, sub_000D4EA0); /* call 0x000D4EA0 */

loc_0011C793: ;
    MEMF(esp + 4) = (float)fp_top(); fp_pop(); /* fstp */
    ecx = MEM32(esi + 4);
    edx = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x34); PUSH32(esp, 0x0011C79Fu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011C79Cu); } /* indirect call */
    }

loc_0011C79F: ;
    edx = MEM32(eax);
    ecx = esp + 8;
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, ecx);
    ecx = eax;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x20); PUSH32(esp, 0x0011C7ABu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011C7A8u); } /* indirect call */
    }

loc_0011C7AB: ;
    ecx = esp + 8;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C7B4u); RECOMP_ABI_CALL(0x000D4EA0u, sub_000D4EA0); /* call 0x000D4EA0 */

loc_0011C7B4: ;
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esp + 4)); /* fadd dword ptr [esp + 4] */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(esi + 0x18)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [esi + 0x18] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0011C80B; /* jp: parity */

loc_0011C7C2: ;
    eax = MEM32(esi + 4);
    edx = MEM32(eax + 0xC0);
    ecx = eax + 0xC0;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 8); PUSH32(esp, 0x0011C7D4u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011C7D1u); } /* indirect call */
    }

loc_0011C7D4: ;
    edx = MEM32(eax);
    ecx = eax;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0xC0); PUSH32(esp, 0x0011C7DEu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011C7D8u); } /* indirect call */
    }

loc_0011C7DE: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011C80B; /* jne: not equal / not zero */

loc_0011C7E2: ;
    eax = MEM32(0x286768);
    fp_push(MEMF(eax + 0xC)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(esi + 0x10)); /* fsub dword ptr [esi + 0x10] */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C3C)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c3c] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011C817; /* jne: not equal / not zero */

loc_0011C7FA: ;
    ecx = MEM32(esi + 4);
    PUSH32(esp, 0);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C804u); RECOMP_ABI_CALL(0x001061D0u, sub_001061D0); /* call 0x001061D0 */

loc_0011C804: ;
    POP32(esp, esi);
    _fb = (uint32_t)(0x10) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x10)) >> 32) & 1);
    esp = esp + 0x10;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_0011C80B: ;
    ecx = MEM32(0x286768);
    edx = MEM32(ecx + 0xC);
    MEM32(esi + 0x10) = edx;

loc_0011C817: ;
    POP32(esp, esi);
    _fb = (uint32_t)(0x10) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x10)) >> 32) & 1);
    esp = esp + 0x10;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011C820
 * Original: 0x0011C820 - 0x0011C844 (36 bytes, 12 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011C820(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011C820: ;
    PUSH32(esp, esi);
    esi = ecx;
    MEM32(esi) = 0x236AB8;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C82Eu); RECOMP_ABI_CALL(0x0010D710u, sub_0010D710); /* call 0x0010D710 */

loc_0011C82E: ;
    _fa = (uint32_t)(MEM8(esp + 8)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 8), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011C83E; /* je: equal / zero */

loc_0011C835: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C83Bu); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_0011C83B: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_0011C83E: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011C850
 * Original: 0x0011C850 - 0x0011C88C (60 bytes, 20 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011C850(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)

loc_0011C850: ;
    eax = MEM32(esp + 4);
    eax = MEM32(eax + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011C889; /* je: equal / zero */

loc_0011C85B: ;
    _fa = (uint32_t)(MEM32(eax + 0x1C)) & 0xFFFFFFFFu; _fb = (uint32_t)(0xC64972C6u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(eax + 0x1C), 0xC64972C6u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011C889; /* jne: not equal / not zero */

loc_0011C864: ;
    edx = MEM32(ecx + 4);
    SET_LO8(eax, MEM8(edx + 0x24));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011C875; /* je: equal / zero */

loc_0011C86E: ;
    eax = MEM32(ecx + 0x1C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011C889; /* jne: not equal / not zero */

loc_0011C875: ;
    fp_push(MEMF(ecx + 0x24)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C20)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c20] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0011C889; /* jp: parity */

loc_0011C885: ;
    MEM8(ecx + 0x20) = 1;

loc_0011C889: ;
    esp += 8; return; /* ret 4 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011C890
 * Original: 0x0011C890 - 0x0011C8F3 (99 bytes, 41 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011C890(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011C890: ;
    PUSH32(esp, esi);
    esi = ecx;
    ecx = MEM32(esi + 0x14);
    SET_LO8(eax, MEM8(ecx + 0x24));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011C8A4; /* je: equal / zero */

loc_0011C89D: ;
    eax = MEM32(esi + 0x2C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011C8F1; /* jne: not equal / not zero */

loc_0011C8A4: ;
    fp_push(MEMF(esi + 0x34)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C20)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c20] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0011C8F1; /* jp: parity */

loc_0011C8B4: ;
    SET_LO8(eax, MEM8(esi + 0x20));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011C8C0; /* je: equal / zero */

loc_0011C8BB: ;
    eax = MEM32(ecx + 0x2C);
    goto loc_0011C8C3;

loc_0011C8C0: ;
    eax = MEM32(ecx + 0x28);

loc_0011C8C3: ;
    ecx = MEM32(esi + 0x3C);
    edx = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 0);
    PUSH32(esp, 1);
    PUSH32(esp, 0);
    PUSH32(esp, 0);
    PUSH32(esp, 0);
    PUSH32(esp, eax);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x6C); PUSH32(esp, 0x0011C8D6u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011C8D3u); } /* indirect call */
    }

loc_0011C8D6: ;
    ecx = MEM32(esi + 0x2C);
    SET_LO8(eax, MEM8(esi + 0x20));
    ecx++;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x2C) = ecx;
    ecx = MEM32(esi + 0x14);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    MEM8(esi + 0x20) = LO8(eax);
    edx = MEM32(ecx + 0x20);
    MEM32(esi + 0x34) = edx;

loc_0011C8F1: ;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011C900
 * Original: 0x0011C900 - 0x0011C9BF (191 bytes, 77 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011C900(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011C900: ;
    PUSH32(esp, ecx);
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    esi = ecx;
    fp_push(MEMF(esi + 0x34)); /* fld float */
    _cf = 0; /* xor clears CF */
    ebx = 0; /* xor self */
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(esp + 0x10)); /* fsub dword ptr [esp + 0x10] */
    MEM8(esp + 0xB) = LO8(ebx);
    MEMF(esi + 0x34) = (float)fp_top(); /* fst */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C20)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c20] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0011C925; /* jp: parity */

loc_0011C922: ;
    MEM32(esi + 0x34) = ebx;

loc_0011C925: ;
    _fa = (uint32_t)(MEM8(esi + 0x30)) & 0xFFu; _fb = (uint32_t)(LO8(ebx)) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp MEM8(esi + 0x30), LO8(ebx) (8-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011C97C; /* je: equal / zero */

loc_0011C92A: ;
    _fa = (uint32_t)(MEM8(esi + 0x38)) & 0xFFu; _fb = (uint32_t)(LO8(ebx)) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp MEM8(esi + 0x38), LO8(ebx) (8-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011C955; /* jne: not equal / not zero */

loc_0011C92F: ;
    _fa = (uint32_t)(MEM8(esi + 0x20)) & 0xFFu; _fb = (uint32_t)(LO8(ebx)) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp MEM8(esi + 0x20), LO8(ebx) (8-bit) */
    _cf = (int)(_fa < _fb);
    MEM8(esi + 0x38) = 1;
    if (CMP_EQ(_fa, _fb)) goto loc_0011C940; /* je: equal / zero */

loc_0011C938: ;
    eax = MEM32(esi + 0x14);
    eax = MEM32(eax + 0x30);
    goto loc_0011C946;

loc_0011C940: ;
    ecx = MEM32(esi + 0x14);
    eax = MEM32(ecx + 0x38);

loc_0011C946: ;
    ecx = MEM32(esi + 0x3C);
    edx = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, ebx);
    PUSH32(esp, 1);
    PUSH32(esp, ebx);
    PUSH32(esp, ebx);
    PUSH32(esp, ebx);
    PUSH32(esp, eax);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x6C); PUSH32(esp, 0x0011C955u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011C952u); } /* indirect call */
    }

loc_0011C955: ;
    fp_push(MEMF(esp + 0x10)); /* fld float */
    eax = MEM32(esi + 0x14);
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esi + 0x28)); /* fadd dword ptr [esi + 0x28] */
    MEMF(esi + 0x28) = (float)fp_top(); /* fst */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(eax + 0x1C)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [eax + 0x1c] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011C977; /* jne: not equal / not zero */

loc_0011C96C: ;
    MEM32(esi + 0x28) = ebx;
    MEM8(esp + 0xB) = 1;
    MEM8(esi + 0x30) = LO8(ebx);

loc_0011C977: ;
    _fa = (uint32_t)(MEM8(esi + 0x30)) & 0xFFu; _fb = (uint32_t)(LO8(ebx)) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp MEM8(esi + 0x30), LO8(ebx) (8-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011C9A9; /* jne: not equal / not zero */

loc_0011C97C: ;
    _fa = (uint32_t)(MEM8(esi + 0x38)) & 0xFFu; _fb = (uint32_t)(LO8(ebx)) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp MEM8(esi + 0x38), LO8(ebx) (8-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011C9A6; /* je: equal / zero */

loc_0011C981: ;
    _fa = (uint32_t)(MEM8(esi + 0x20)) & 0xFFu; _fb = (uint32_t)(LO8(ebx)) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp MEM8(esi + 0x20), LO8(ebx) (8-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011C98E; /* je: equal / zero */

loc_0011C986: ;
    ecx = MEM32(esi + 0x14);
    eax = MEM32(ecx + 0x34);
    goto loc_0011C994;

loc_0011C98E: ;
    edx = MEM32(esi + 0x14);
    eax = MEM32(edx + 0x3C);

loc_0011C994: ;
    ecx = MEM32(esi + 0x3C);
    edx = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, ebx);
    PUSH32(esp, 1);
    PUSH32(esp, ebx);
    PUSH32(esp, ebx);
    PUSH32(esp, ebx);
    PUSH32(esp, eax);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x6C); PUSH32(esp, 0x0011C9A3u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011C9A0u); } /* indirect call */
    }

loc_0011C9A3: ;
    MEM8(esi + 0x38) = LO8(ebx);

loc_0011C9A6: ;
    MEM32(esi + 0x28) = ebx;

loc_0011C9A9: ;
    _fa = (uint32_t)(MEM8(esp + 0xB)) & 0xFFu; _fb = (uint32_t)(LO8(ebx)) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp MEM8(esp + 0xB), LO8(ebx) (8-bit) */
    _cf = (int)(_fa < _fb);
    MEM8(esi + 0x30) = LO8(ebx);
    if (CMP_EQ(_fa, _fb)) goto loc_0011C9B9; /* je: equal / zero */

loc_0011C9B2: ;
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011C9B9u); RECOMP_ABI_CALL(0x0011C890u, sub_0011C890); /* call 0x0011C890 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011C9B9: ;
    POP32(esp, esi);
    POP32(esp, ebx);
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011C9C0
 * Original: 0x0011C9C0 - 0x0011CA68 (168 bytes, 58 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011C9C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011C9C0: ;
    _fb = (uint32_t)(0x24) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x24));
    esp = esp - 0x24;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 0x3C);
    eax = MEM32(eax + 0x28);
    PUSH32(esp, edi);
    edi = eax + 0x2C;
    ebx = eax + 0x38;
    eax = MEM32(esi + 0x44);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011CA29; /* je: equal / zero */

loc_0011C9DB: ;
    ecx = MEM32(esi + 0x40);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011CA0E; /* je: equal / zero */

loc_0011C9E2: ;
    edx = MEM32(eax + 0x14);
    MEM32(esp + 0x24) = edx;
    edx = MEM32(eax + 0x24);
    _fb = (uint32_t)(0x50) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0x50)) >> 32) & 1);
    ecx = ecx + 0x50;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEM32(esp + 0x28) = edx;
    eax = MEM32(eax + 0x34);
    PUSH32(esp, ecx);
    edx = esp + 0x28;
    ecx = esp + 0x1C;
    MEM32(esp + 0x30) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CA08u); RECOMP_ABI_CALL(0x000D68C0u, sub_000D68C0); /* call 0x000D68C0 */

loc_0011CA08: ;
    edx = esp + 0x18;
    goto loc_0011CA36;

loc_0011CA0E: ;
    ecx = MEM32(eax + 0x14);
    MEM32(esp + 0x18) = ecx;
    edx = MEM32(eax + 0x24);
    MEM32(esp + 0x1C) = edx;
    eax = MEM32(eax + 0x34);
    MEM32(esp + 0x20) = eax;
    edx = esp + 0x18;
    goto loc_0011CA36;

loc_0011CA29: ;
    eax = MEM32(esi + 0x40);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011CA4C; /* je: equal / zero */

loc_0011CA30: ;
    edx = eax + 0x80;

loc_0011CA36: ;
    ecx = esp + 0xC;
    PUSH32(esp, ebx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CA40u); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_0011CA40: ;
    ecx = esp + 0xC;
    edx = ecx;
    PUSH32(esp, edi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CA4Cu); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_0011CA4C: ;
    ecx = MEM32(esp + 0xC);
    edx = MEM32(esp + 0x10);
    eax = MEM32(esp + 0x14);
    POP32(esp, edi);
    MEM32(esi + 0x48) = ecx;
    MEM32(esi + 0x4C) = edx;
    MEM32(esi + 0x50) = eax;
    POP32(esp, esi);
    POP32(esp, ebx);
    _fb = (uint32_t)(0x24) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x24)) >> 32) & 1);
    esp = esp + 0x24;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_0011CA70
 * Original: 0x0011CA70 - 0x0011CA8B (27 bytes, 8 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CA70(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_0011CA70: ;
    eax = MEM32(esp + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x5126D0FC) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x5126D0FC (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011CA80; /* jne: not equal / not zero */

loc_0011CA7B: ;
    SET_LO8(eax, 1);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

loc_0011CA80: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xA75FFAEBu) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xA75FFAEBu (32-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_0011CA90
 * Original: 0x0011CA90 - 0x0011CA96 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CA90(void)
{
    int _cf = 0; /* carry flag */

loc_0011CA90: ;
    eax = 0x5126D0FC;
    esp += 4; return; /* ret */

}

/**
 * sub_0011CAA0
 * Original: 0x0011CAA0 - 0x0011CAA4 (4 bytes, 2 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CAA0(void)
{
    int _cf = 0; /* carry flag */

loc_0011CAA0: ;
    eax = ecx + 0x38;
    esp += 4; return; /* ret */

}

/**
 * sub_0011CAB0
 * Original: 0x0011CAB0 - 0x0011CAB7 (7 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CAB0(void)
{
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)

loc_0011CAB0: ;
    fp_push(MEMF(0x225E24)); /* fld float */
    esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011CAC0
 * Original: 0x0011CAC0 - 0x0011CACB (11 bytes, 3 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CAC0(void)
{
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_0011CAC0: ;
    eax = MEM32(0x235C84);
    _cf = 0; /* logical op clears CF */
    eax = eax | 0x11140;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_0011CAD0
 * Original: 0x0011CAD0 - 0x0011CAE2 (18 bytes, 7 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CAD0(void)
{
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_0011CAD0: ;
    eax = MEM32(ecx + 0x2C);
    ecx = MEM32(eax + 0x28);
    edx = MEM32(ecx);
    eax = MEM32(edx + 0x2C);
    if (((6) & 31u)) _cf = (int)(((uint32_t)(eax) >> (((((6) & 31u)) - 1) & 31u)) & 1u);
    eax = (uint32_t)(eax) >> ((6) & 31u);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    _cf = 0; /* logical op clears CF */
    eax = eax & 1;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_0011CAF0
 * Original: 0x0011CAF0 - 0x0011CB2F (63 bytes, 24 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_zero
 * Frame: fpo_leaf
 */
void sub_0011CAF0(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)

loc_0011CAF0: ;
    eax = MEM32(ecx + 0x2C);
    edx = MEM32(eax + 0x28);
    eax = MEM32(edx);
    edx = MEM32(eax + 0x2C);
    if (((5) & 31u)) _cf = (int)(((uint32_t)(edx) >> (((((5) & 31u)) - 1) & 31u)) & 1u);
    edx = (uint32_t)(edx) >> ((5) & 31u);
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    SET_LO8(edx, ~LO8(edx));
    _fa = (uint32_t)(LO8(edx)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(edx), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011CB2C; /* je: equal / zero */

loc_0011CB05: ;
    eax = MEM32(ecx + 4);
    SET_LO8(edx, MEM8(eax + 0x24));
    _fa = (uint32_t)(LO8(edx)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(edx), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011CB16; /* je: equal / zero */

loc_0011CB0F: ;
    eax = MEM32(ecx + 0x1C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011CB2C; /* jne: not equal / not zero */

loc_0011CB16: ;
    fp_push(MEMF(ecx + 0x24)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C20)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c20] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0011CB2C; /* jp: parity */

loc_0011CB26: ;
    eax = 1;
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa & _fb, 0)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) & (_fb))) ? 0x4u : 0u) | ((TEST_Z(_fa, _fb)) ? 0x40u : 0u) | ((TEST_S(_fas, _fbs)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

loc_0011CB2C: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011CB30
 * Original: 0x0011CB30 - 0x0011CB34 (4 bytes, 2 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CB30(void)
{
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)

loc_0011CB30: ;
    fp_push(MEMF(ecx + 0x14)); /* fld float */
    esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011CB40
 * Original: 0x0011CB40 - 0x0011CB47 (7 bytes, 3 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CB40(void)
{
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)

loc_0011CB40: ;
    eax = MEM32(ecx + 4);
    fp_push(MEMF(eax + 0x18)); /* fld float */
    esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011CB50
 * Original: 0x0011CB50 - 0x0011CB58 (8 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CB50(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011CB50: ;
    _fb = (uint32_t)(0x10) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(ecx) < (uint32_t)(0x10));
    ecx = ecx - 0x10;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)((_fa + _fb)) ^ (uint32_t)(_fb)) & ((uint32_t)((_fa + _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_seh_ebp = ebp; sub_0004F510(); return; /* tail jmp 0x0004F510 */

}

/**
 * sub_0011CB60
 * Original: 0x0011CB60 - 0x0011CB68 (8 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CB60(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011CB60: ;
    _fb = (uint32_t)(0x10) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    ecx = ecx - 0x10;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    g_seh_ebp = ebp; sub_000C7CA0(); return; /* tail jmp 0x000C7CA0 */

}

/**
 * sub_0011CB70
 * Original: 0x0011CB70 - 0x0011CC02 (146 bytes, 44 insns)
 * Category: game_vtable
 * CC: thiscall, 4 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CB70(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011CB70: ;
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CB7Au); RECOMP_ABI_CALL(0x00111620u, sub_00111620); /* call 0x00111620 */

loc_0011CB7A: ;
    ebx = MEM32(esp + 0x10);
    MEM32(esi + 0x10) = 0x229190;
    edi = esi + 0x10;
    MEM32(esi) = 0x236B48;
    MEM32(edi) = 0x236AE8;
    MEM32(esi + 0x14) = ebx;
    eax = MEM32(0x28678C);
    PUSH32(esp, eax);
    ecx = esi + 0x18;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CBA5u); RECOMP_ABI_CALL(0x0011CC60u, sub_0011CC60); /* call 0x0011CC60 */

loc_0011CBA5: ;
    edx = MEM32(esp + 0x14);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    MEM8(esi + 0x20) = LO8(eax);
    ecx = MEM32(ebx + 0x18);
    MEM32(esi + 0x24) = ecx;
    ecx = MEM32(esp + 0x1C);
    MEM32(esi + 0x28) = eax;
    MEM32(esi + 0x2C) = eax;
    MEM8(esi + 0x30) = LO8(eax);
    MEM32(esi + 0x34) = eax;
    MEM8(esi + 0x38) = LO8(eax);
    eax = MEM32(esp + 0x18);
    MEM32(esi + 0x3C) = edx;
    MEM32(esi + 0x40) = eax;
    MEM32(esi + 0x44) = ecx;
    edx = MEM32(0x278BEC);
    MEM32(esi + 0x48) = edx;
    eax = MEM32(0x278BF0);
    MEM32(esi + 0x4C) = eax;
    ecx = MEM32(0x278BF4);
    MEM32(esi + 0x50) = ecx;
    ecx = MEM32(0x286778);
    PUSH32(esp, edi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CBFAu); RECOMP_ABI_CALL(0x00110430u, sub_00110430); /* call 0x00110430 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011CBFA: ;
    POP32(esp, edi);
    eax = esi;
    POP32(esp, esi);
    POP32(esp, ebx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 20; return; /* ret 16 */

}

/**
 * sub_0011CC10
 * Original: 0x0011CC10 - 0x0011CC53 (67 bytes, 20 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CC10(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011CC10: ;
    PUSH32(esp, esi);
    esi = ecx;
    eax = esi + 0x10;
    MEM32(esi) = 0x236B48;
    MEM32(eax) = 0x236AE8;
    ecx = MEM32(0x286778);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CC2Eu); RECOMP_ABI_CALL(0x001102D0u, sub_001102D0); /* call 0x001102D0 */

loc_0011CC2E: ;
    ecx = esi + 0x18;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CC36u); RECOMP_ABI_CALL(0x0011CC90u, sub_0011CC90); /* call 0x0011CC90 */

loc_0011CC36: ;
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CC3Du); RECOMP_ABI_CALL(0x00111590u, sub_00111590); /* call 0x00111590 */

loc_0011CC3D: ;
    _fa = (uint32_t)(MEM8(esp + 8)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 8), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011CC4D; /* je: equal / zero */

loc_0011CC44: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CC4Au); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_0011CC4A: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_0011CC4D: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011CC60
 * Original: 0x0011CC60 - 0x0011CC83 (35 bytes, 15 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CC60(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011CC60: ;
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    edi = MEM32(esp + 0xC);
    esi = ecx;
    ecx = edi;
    MEM32(esi) = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CC71u); RECOMP_ABI_CALL(0x00113970u, sub_00113970); /* call 0x00113970 */

loc_0011CC71: ;
    PUSH32(esp, eax);
    ecx = edi;
    MEM32(esi + 4) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CC7Cu); RECOMP_ABI_CALL(0x00113A10u, sub_00113A10); /* call 0x00113A10 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011CC7C: ;
    POP32(esp, edi);
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011CC90
 * Original: 0x0011CC90 - 0x0011CC9C (12 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CC90(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011CC90: ;
    eax = MEM32(ecx + 4);
    ecx = MEM32(ecx);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CC9Bu); RECOMP_ABI_CALL(0x001139E0u, sub_001139E0); /* call 0x001139E0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011CC9B: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_0011CCA0
 * Original: 0x0011CCA0 - 0x0011CCC7 (39 bytes, 17 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CCA0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011CCA0: ;
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 4);
    ecx = MEM32(esi);
    PUSH32(esp, edi);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CCAFu); RECOMP_ABI_CALL(0x001139E0u, sub_001139E0); /* call 0x001139E0 */

loc_0011CCAF: ;
    edi = MEM32(esp + 0xC);
    ecx = MEM32(edi);
    PUSH32(esp, ecx);
    ecx = MEM32(esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CCBDu); RECOMP_ABI_CALL(0x00113A10u, sub_00113A10); /* call 0x00113A10 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011CCBD: ;
    edx = MEM32(edi);
    POP32(esp, edi);
    MEM32(esi + 4) = edx;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011CCD0
 * Original: 0x0011CCD0 - 0x0011CCD5 (5 bytes, 2 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CCD0(void)
{
    int _cf = 0; /* carry flag */

loc_0011CCD0: ;
    MEM8(ecx + 0x40) = 1;
    esp += 4; return; /* ret */

}

/**
 * sub_0011CCE0
 * Original: 0x0011CCE0 - 0x0011CDCE (238 bytes, 84 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CCE0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011CCE0: ;
    PUSH32(esp, edi);
    edi = ecx;
    eax = MEM32(edi + 8);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011CD02; /* je: equal / zero */

loc_0011CCEA: ;
    ecx = MEM32(eax + 8);
    edx = MEM32(edi + 4);
    MEM32(edi + 8) = ecx;
    MEM32(eax + 8) = edx;
    ecx = MEM32(edi + 0x10);
    ecx--;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    MEM32(edi + 4) = eax;
    MEM32(edi + 0x10) = ecx;
    POP32(esp, edi);
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((_fb != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011CD02: ;
    eax = MEM32(edi + 0x14);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011CD12; /* je: equal / zero */

loc_0011CD09: ;
    _fa = (uint32_t)(MEM32(edi + 0xC)) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(edi + 0xC), eax (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011CD12; /* jl: less (signed <) */

loc_0011CD0E: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    POP32(esp, edi);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011CD12: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CD18u); RECOMP_ABI_CALL(0x000DAAF0u, sub_000DAAF0); /* call 0x000DAAF0 */

loc_0011CD18: ;
    esi = eax;
    eax = MEM32(esi + 0x4A28);
    ecx = MEM32(eax + 0x3F0);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CD2Bu); RECOMP_ABI_CALL(0x000D8120u, sub_000D8120); /* call 0x000D8120 */

loc_0011CD2B: ;
    ecx = MEM32(esi + 0x4A28);
    ecx = MEM32(ecx + 0x3F0);
    edx = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 0x10);
    PUSH32(esp, 0x80);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 4); PUSH32(esp, 0x0011CD43u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011CD40u); } /* indirect call */
    }

loc_0011CD43: ;
    esi = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CD4Au); RECOMP_ABI_CALL(0x000D8160u, sub_000D8160); /* call 0x000D8160 */

loc_0011CD4A: ;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011CD53; /* jne: not equal / not zero */

loc_0011CD4E: ;
    POP32(esp, esi);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    POP32(esp, edi);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011CD53: ;
    eax = MEM32(edi + 8);
    MEM32(esi + 8) = eax;
    MEM8(esi + 0xC) = 0;
    MEM32(edi + 0x10) = MEM32(edi + 0x10) + 1;
    _fa = (uint32_t)(MEM32(edi + 0x10)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    MEM32(esi + 0x18) = esi;
    MEM8(esi + 0x1C) = 1;
    MEM32(edi + 0x10) = MEM32(edi + 0x10) + 1;
    _fa = (uint32_t)(MEM32(edi + 0x10)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    MEM8(esi + 0x2C) = 2;
    ecx = esi + 0x10;
    MEM32(esi + 0x28) = ecx;
    MEM32(edi + 0x10) = MEM32(edi + 0x10) + 1;
    _fa = (uint32_t)(MEM32(edi + 0x10)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    MEM8(esi + 0x3C) = 3;
    edx = esi + 0x20;
    MEM32(esi + 0x38) = edx;
    MEM32(edi + 0x10) = MEM32(edi + 0x10) + 1;
    _fa = (uint32_t)(MEM32(edi + 0x10)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    MEM8(esi + 0x4C) = 4;
    eax = esi + 0x30;
    MEM32(esi + 0x48) = eax;
    MEM32(edi + 0x10) = MEM32(edi + 0x10) + 1;
    _fa = (uint32_t)(MEM32(edi + 0x10)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    MEM8(esi + 0x5C) = 5;
    ecx = esi + 0x40;
    MEM32(esi + 0x58) = ecx;
    MEM32(edi + 0x10) = MEM32(edi + 0x10) + 1;
    _fa = (uint32_t)(MEM32(edi + 0x10)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    MEM8(esi + 0x6C) = 6;
    edx = esi + 0x50;
    MEM32(esi + 0x68) = edx;
    edx = MEM32(edi + 0x10);
    ecx = MEM32(edi + 4);
    eax = esi + 0x60;
    MEM32(edi + 8) = eax;
    _fb = (uint32_t)(0x70) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(0x70)) >> 32) & 1);
    esi = esi + 0x70;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    edx++;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    MEM32(edi + 0x10) = edx;
    MEM32(esi + 8) = ecx;
    MEM8(esi + 0xC) = 7;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(MEM32(edi + 0xC)) + (uint64_t)(8)) >> 32) & 1);
    MEM32(edi + 0xC) = MEM32(edi + 0xC) + 8;
    _fa = (uint32_t)(MEM32(edi + 0xC)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEM32(edi + 4) = esi;
    eax = esi;
    POP32(esp, esi);
    POP32(esp, edi);
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_0011CDD0
 * Original: 0x0011CDD0 - 0x0011CE1E (78 bytes, 30 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CDD0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011CDD0: ;
    PUSH32(esp, esi);
    esi = ecx;
    PUSH32(esp, edi);
    edi = MEM32(esp + 0xC);
    eax = MEM32(edi);
    MEM32(esi + 0xC) = eax;
    ecx = MEM32(edi + 4);
    MEM32(esi + 0x10) = ecx;
    edx = MEM32(edi + 8);
    MEM32(esi + 0x14) = edx;
    eax = MEM32(edi + 0xC);
    MEM32(esi + 0x18) = eax;
    eax = MEM32(esi + 0x1C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x20) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_0011CE19; /* je: equal / zero */

loc_0011CDF9: ;
    /* nop */

loc_0011CE00: ;
    ecx = MEM32(eax);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011CE0C; /* je: equal / zero */

loc_0011CE06: ;
    PUSH32(esp, edi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CE0Cu); RECOMP_ABI_CALL(0x0011EFB0u, sub_0011EFB0); /* call 0x0011EFB0 */

loc_0011CE0C: ;
    ecx = MEM32(esi + 0x20);
    eax = MEM32(ecx + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x20) = eax;
    if (CMP_NE(_fa, _fb)) goto loc_0011CE00; /* jne: not equal / not zero */

loc_0011CE19: ;
    POP32(esp, edi);
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011CE20
 * Original: 0x0011CE20 - 0x0011CE9F (127 bytes, 49 insns)
 * CC: cdecl, 3 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CE20(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_0011CE20: ;
    eax = MEM32(ecx + 0x3C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(ecx + 0x38)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, MEM32(ecx + 0x38) (32-bit) */
    _cf = (int)(_fa < _fb);
    PUSH32(esp, esi);
    if (CMP_GE(_fas, _fbs)) goto loc_0011CE48; /* jge: greater or equal (signed >=) */

loc_0011CE29: ;
    eax = MEM32(ecx + 0x2C);
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(ecx + 0x30) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_0011CE48; /* je: equal / zero */

loc_0011CE35: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(ecx + 0x3C)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, MEM32(ecx + 0x3C) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_0011CE4E; /* jge: greater or equal (signed >=) */

loc_0011CE3A: ;
    eax = MEM32(ecx + 0x30);
    eax = MEM32(eax + 0x28);
    edx++;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(ecx + 0x30) = eax;
    if (CMP_NE(_fa, _fb)) goto loc_0011CE35; /* jne: not equal / not zero */

loc_0011CE48: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 16; return; /* ret 12 */

loc_0011CE4E: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011CE48; /* je: equal / zero */

loc_0011CE52: ;
    edx = MEM32(esp + 0xC);
    esi = MEM32(edx);
    MEM32(eax) = esi;
    esi = MEM32(edx + 4);
    MEM32(eax + 4) = esi;
    edx = MEM32(edx + 8);
    MEM32(eax + 8) = edx;
    edx = MEM32(esp + 8);
    esi = MEM32(edx);
    MEM32(eax + 0xC) = esi;
    esi = MEM32(edx + 4);
    MEM32(eax + 0x10) = esi;
    edx = MEM32(edx + 8);
    MEM32(eax + 0x14) = edx;
    edx = MEM32(esp + 0x10);
    esi = MEM32(edx);
    MEM32(eax + 0x18) = esi;
    esi = MEM32(edx + 4);
    MEM32(eax + 0x1C) = esi;
    esi = MEM32(edx + 8);
    MEM32(eax + 0x20) = esi;
    edx = MEM32(edx + 0xC);
    MEM32(eax + 0x24) = edx;
    MEM32(ecx + 0x3C) = MEM32(ecx + 0x3C) + 1;
    _fa = (uint32_t)(MEM32(ecx + 0x3C)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    SET_LO8(eax, 1);
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((_fb != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 16; return; /* ret 12 */

}

/**
 * sub_0011CEA0
 * Original: 0x0011CEA0 - 0x0011CED0 (48 bytes, 21 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CEA0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011CEA0: ;
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 0x1C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x20) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_0011CECC; /* je: equal / zero */

loc_0011CEAD: ;
    PUSH32(esp, edi);
    edi = MEM32(esp + 0xC);

loc_0011CEB2: ;
    ecx = MEM32(eax);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011CEBE; /* je: equal / zero */

loc_0011CEB8: ;
    PUSH32(esp, edi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CEBEu); RECOMP_ABI_CALL(0x0011F310u, sub_0011F310); /* call 0x0011F310 */

loc_0011CEBE: ;
    eax = MEM32(esi + 0x20);
    eax = MEM32(eax + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x20) = eax;
    if (CMP_NE(_fa, _fb)) goto loc_0011CEB2; /* jne: not equal / not zero */

loc_0011CECB: ;
    POP32(esp, edi);

loc_0011CECC: ;
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011CED0
 * Original: 0x0011CED0 - 0x0011CF25 (85 bytes, 35 insns)
 * CC: cdecl, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CED0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011CED0: ;
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 8);
    _fa = (uint32_t)(MEM32(eax + 0xC)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x80000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(eax + 0xC), 0x80000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011CEF1; /* jne: not equal / not zero */

loc_0011CEDF: ;
    SET_LO8(eax, MEM8(esi + 0x40));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011CEF1; /* je: equal / zero */

loc_0011CEE6: ;
    edx = MEM32(esi);
    ecx = esi;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x20); PUSH32(esp, 0x0011CEEDu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011CEEAu); } /* indirect call */
    }

loc_0011CEED: ;
    MEM8(esi + 0x40) = 0;

loc_0011CEF1: ;
    eax = MEM32(esi + 0x1C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x20) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_0011CF21; /* je: equal / zero */

loc_0011CEFB: ;
    PUSH32(esp, ebx);
    ebx = MEM32(esp + 0xC);
    PUSH32(esp, edi);
    edi = MEM32(esp + 0x14);

loc_0011CF05: ;
    ecx = MEM32(eax);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011CF12; /* je: equal / zero */

loc_0011CF0B: ;
    PUSH32(esp, edi);
    PUSH32(esp, ebx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CF12u); RECOMP_ABI_CALL(0x0011F040u, sub_0011F040); /* call 0x0011F040 */

loc_0011CF12: ;
    eax = MEM32(esi + 0x20);
    eax = MEM32(eax + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x20) = eax;
    if (CMP_NE(_fa, _fb)) goto loc_0011CF05; /* jne: not equal / not zero */

loc_0011CF1F: ;
    POP32(esp, edi);
    POP32(esp, ebx);

loc_0011CF21: ;
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

}

/**
 * sub_0011CF30
 * Original: 0x0011CF30 - 0x0011D054 (292 bytes, 106 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011CF30(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011CF30: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(8));
    esp = esp - 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 8);
    _fa = (uint32_t)(MEM32(eax + 0xC)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x80000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(eax + 0xC), 0x80000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011CF54; /* jne: not equal / not zero */

loc_0011CF42: ;
    SET_LO8(eax, MEM8(esi + 0x40));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011CF54; /* je: equal / zero */

loc_0011CF49: ;
    edx = MEM32(esi);
    ecx = esi;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x20); PUSH32(esp, 0x0011CF50u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011CF4Du); } /* indirect call */
    }

loc_0011CF50: ;
    MEM8(esi + 0x40) = 0;

loc_0011CF54: ;
    PUSH32(esp, ebx);
    PUSH32(esp, edi);
    edi = MEM32(esi + 0x2C);
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x30) = edi;
    MEM32(esp + 0x10) = 0;
    if (CMP_EQ(_fa, _fb)) goto loc_0011CFC0; /* je: equal / zero */

loc_0011CF68: ;
    PUSH32(esp, ebp);
    /* nop */

loc_0011CF70: ;
    eax = MEM32(esp + 0x14);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(esi + 0x3C)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, MEM32(esi + 0x3C) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_0011CFBF; /* jge: greater or equal (signed >=) */

loc_0011CF79: ;
    ebx = MEM32(esp + 0x1C);
    ebp = edi + 0xC;
    PUSH32(esp, ebx);
    edx = edi;
    ecx = ebp;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CF8Au); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */

loc_0011CF8A: ;
    ecx = MEM32(esi + 0x28);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011CFA9; /* je: equal / zero */

loc_0011CF91: ;
    edx = MEM32(esi + 8);
    _fa = (uint32_t)(MEM32(edx + 0xC)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x80000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(edx + 0xC), 0x80000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011CFA9; /* jne: not equal / not zero */

loc_0011CF9D: ;
    eax = MEM32(ecx);
    edx = edi + 0x18;
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, edx);
    PUSH32(esp, ebp);
    PUSH32(esp, edi);
    PUSH32(esp, ebx);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0xC); PUSH32(esp, 0x0011CFA9u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011CFA6u); } /* indirect call */
    }

loc_0011CFA9: ;
    eax = MEM32(esi + 0x30);
    ecx = MEM32(esp + 0x14);
    edi = MEM32(eax + 0x28);
    ecx++;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x30) = edi;
    MEM32(esp + 0x14) = ecx;
    if (CMP_NE(_fa, _fb)) goto loc_0011CF70; /* jne: not equal / not zero */

loc_0011CFBF: ;
    POP32(esp, ebp);

loc_0011CFC0: ;
    eax = MEM32(esi + 0x1C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    SET_LO8(ebx, 1);
    MEM8(esp + 0xF) = LO8(ebx);
    MEM32(esi + 0x20) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_0011D02D; /* je: equal / zero */

loc_0011CFD0: ;
    edi = MEM32(eax);
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011D020; /* je: equal / zero */

loc_0011CFD6: ;
    ecx = MEM32(esp + 0x18);
    PUSH32(esp, ecx);
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CFE2u); RECOMP_ABI_CALL(0x0011F4C0u, sub_0011F4C0); /* call 0x0011F4C0 */

loc_0011CFE2: ;
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CFE9u); RECOMP_ABI_CALL(0x0011EFF0u, sub_0011EFF0); /* call 0x0011EFF0 */

loc_0011CFE9: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011D020; /* jne: not equal / not zero */

loc_0011CFED: ;
    ecx = edi;
    MEM8(esp + 0xF) = LO8(eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011CFF8u); RECOMP_ABI_CALL(0x0011EFA0u, sub_0011EFA0); /* call 0x0011EFA0 */

loc_0011CFF8: ;
    _fa = (uint32_t)(LO8(ebx)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(ebx), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011D017; /* je: equal / zero */

loc_0011CFFC: ;
    edx = MEM32(eax);
    MEM32(esi + 0xC) = edx;
    ecx = MEM32(eax + 4);
    MEM32(esi + 0x10) = ecx;
    edx = MEM32(eax + 8);
    MEM32(esi + 0x14) = edx;
    eax = MEM32(eax + 0xC);
    MEM32(esi + 0x18) = eax;
    _cf = 0; /* xor clears CF */
    SET_LO8(ebx, 0); /* xor self */
    _fa = (uint32_t)(LO8(ebx)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    goto loc_0011D020;

loc_0011D017: ;
    PUSH32(esp, eax);
    ecx = esi + 0xC;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D020u); RECOMP_ABI_CALL(0x000D7330u, sub_000D7330); /* call 0x000D7330 */

loc_0011D020: ;
    ecx = MEM32(esi + 0x20);
    eax = MEM32(ecx + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x20) = eax;
    if (CMP_NE(_fa, _fb)) goto loc_0011CFD0; /* jne: not equal / not zero */

loc_0011D02D: ;
    edx = MEM32(esi + 8);
    _fa = (uint32_t)(MEM32(edx + 0xC)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x80000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(edx + 0xC), 0x80000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    POP32(esp, edi);
    POP32(esp, ebx);
    if (TEST_Z(_fa, _fb)) goto loc_0011D042; /* je: equal / zero */

loc_0011D03B: ;
    MEM32(esi + 0x3C) = 0;

loc_0011D042: ;
    SET_LO8(ecx, MEM8(esp + 7));
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(LO8(ecx)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(ecx), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    POP32(esp, esi);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011D060
 * Original: 0x0011D060 - 0x0011D0BA (90 bytes, 35 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D060(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011D060: ;
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 8);
    _fa = (uint32_t)(MEM32(eax + 0xC)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x80000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(eax + 0xC), 0x80000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011D091; /* jne: not equal / not zero */

loc_0011D06F: ;
    SET_LO8(eax, MEM8(esi + 0x40));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011D083; /* je: equal / zero */

loc_0011D076: ;
    edx = MEM32(esi);
    ecx = esi;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x20); PUSH32(esp, 0x0011D07Du); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011D07Au); } /* indirect call */
    }

loc_0011D07D: ;
    MEM8(esi + 0x40) = 0;
    goto loc_0011D091;

loc_0011D083: ;
    eax = MEM32(esi + 0x28);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011D091; /* jne: not equal / not zero */

loc_0011D08A: ;
    eax = MEM32(esi);
    ecx = esi;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x14); PUSH32(esp, 0x0011D091u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011D08Eu); } /* indirect call */
    }

loc_0011D091: ;
    eax = MEM32(esi + 0x1C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x20) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_0011D0B8; /* je: equal / zero */

loc_0011D09B: ;
    goto loc_0011D0A0;

loc_0011D0A0: ;
    ecx = MEM32(eax);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011D0AB; /* je: equal / zero */

loc_0011D0A6: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D0ABu); RECOMP_ABI_CALL(0x0011F020u, sub_0011F020); /* call 0x0011F020 */

loc_0011D0AB: ;
    ecx = MEM32(esi + 0x20);
    eax = MEM32(ecx + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x20) = eax;
    if (CMP_NE(_fa, _fb)) goto loc_0011D0A0; /* jne: not equal / not zero */

loc_0011D0B8: ;
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_0011D0C0
 * Original: 0x0011D0C0 - 0x0011D0F7 (55 bytes, 25 insns)
 * Category: game_vtable
 * CC: thiscall, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D0C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011D0C0: ;
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 0x1C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x20) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_0011D0F3; /* je: equal / zero */

loc_0011D0CD: ;
    PUSH32(esp, ebx);
    ebx = MEM32(esp + 0x10);
    PUSH32(esp, edi);
    edi = MEM32(esp + 0x10);

loc_0011D0D7: ;
    ecx = MEM32(eax);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011D0E4; /* je: equal / zero */

loc_0011D0DD: ;
    PUSH32(esp, ebx);
    PUSH32(esp, edi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D0E4u); RECOMP_ABI_CALL(0x0011F3F0u, sub_0011F3F0); /* call 0x0011F3F0 */

loc_0011D0E4: ;
    eax = MEM32(esi + 0x20);
    eax = MEM32(eax + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x20) = eax;
    if (CMP_NE(_fa, _fb)) goto loc_0011D0D7; /* jne: not equal / not zero */

loc_0011D0F1: ;
    POP32(esp, edi);
    POP32(esp, ebx);

loc_0011D0F3: ;
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

}

/**
 * sub_0011D100
 * Original: 0x0011D100 - 0x0011D16A (106 bytes, 44 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D100(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_0011D100: ;
    eax = MEM32(ecx);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(ecx + 4) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_0011D15C; /* je: equal / zero */

loc_0011D109: ;
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    /* nop */

loc_0011D110: ;
    edx = MEM32(ecx + 4);
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    ebx = MEM32(edx + 4);
    edi = MEM32(ecx + 8);
    if (CMP_EQ(_fa, _fb)) goto loc_0011D150; /* je: equal / zero */

loc_0011D11D: ;
    eax = MEM32(edi + 4);
    _cf = 0; /* xor clears CF */
    esi = 0; /* xor self */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011D150; /* je: equal / zero */

loc_0011D126: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011D135; /* je: equal / zero */

loc_0011D12A: ;
    esi = eax;
    eax = MEM32(eax + 8);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011D126; /* jne: not equal / not zero */

loc_0011D133: ;
    goto loc_0011D150;

loc_0011D135: ;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    edx = MEM32(eax + 8);
    if (CMP_EQ(_fa, _fb)) goto loc_0011D141; /* je: equal / zero */

loc_0011D13C: ;
    MEM32(esi + 8) = edx;
    goto loc_0011D144;

loc_0011D141: ;
    MEM32(edi + 4) = edx;

loc_0011D144: ;
    edx = MEM32(edi + 8);
    MEM32(eax + 8) = edx;
    MEM32(edi + 8) = eax;
    MEM32(edi + 0x10) = MEM32(edi + 0x10) + 1;
    _fa = (uint32_t)(MEM32(edi + 0x10)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */

loc_0011D150: ;
    eax = ebx;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(ecx + 4) = ebx;
    if (CMP_NE(_fa, _fb)) goto loc_0011D110; /* jne: not equal / not zero */

loc_0011D159: ;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);

loc_0011D15C: ;
    MEM32(ecx) = 0;
    MEM32(ecx + 8) = 0;
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_0011D170
 * Original: 0x0011D170 - 0x0011D1CC (92 bytes, 37 insns)
 * CC: cdecl, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D170(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011D170: ;
    PUSH32(esp, esi);
    esi = ecx;
    ecx = MEM32(esp + 8);
    MEM32(esi + 8) = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D17Fu); RECOMP_ABI_CALL(0x0011CCE0u, sub_0011CCE0); /* call 0x0011CCE0 */

loc_0011D17F: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011D189; /* jne: not equal / not zero */

loc_0011D183: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

loc_0011D189: ;
    PUSH32(esp, edi);
    edi = MEM32(esp + 0x10);
    edi--;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    MEM32(esi) = eax;
    MEM32(esi + 4) = eax;
    if ((_fa == 0)) goto loc_0011D1B4; /* je: equal / zero */

loc_0011D196: ;
    ecx = MEM32(esi + 8);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D19Eu); RECOMP_ABI_CALL(0x0011CCE0u, sub_0011CCE0); /* call 0x0011CCE0 */

loc_0011D19E: ;
    ecx = MEM32(esi + 4);
    MEM32(ecx + 4) = eax;
    edx = MEM32(esi + 4);
    eax = MEM32(edx + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011D1C5; /* je: equal / zero */

loc_0011D1AE: ;
    edi--;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    MEM32(esi + 4) = eax;
    if ((_fa != 0)) goto loc_0011D196; /* jne: not equal / not zero */

loc_0011D1B4: ;
    eax = MEM32(esi + 4);
    POP32(esp, edi);
    MEM32(eax + 4) = 0;
    SET_LO8(eax, 1);
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((_fb != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

loc_0011D1C5: ;
    POP32(esp, edi);
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

}

/**
 * sub_0011D1D0
 * Original: 0x0011D1D0 - 0x0011D253 (131 bytes, 49 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D1D0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011D1D0: ;
    PUSH32(esp, ecx);
    PUSH32(esp, ebx);
    ebx = ecx;
    eax = MEM32(ebx + 0x1C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, esi);
    esi = ebx + 0x1C;
    MEM32(esi + 4) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_0011D224; /* je: equal / zero */

loc_0011D1E2: ;
    PUSH32(esp, ebp);
    PUSH32(esp, edi);
    _cf = 0; /* xor clears CF */
    ebp = 0; /* xor self */
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */

loc_0011D1E6: ;
    edi = MEM32(eax);
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011D212; /* je: equal / zero */

loc_0011D1EC: ;
    eax = MEM32(ebx + 8);
    ecx = MEM32(eax + 0x10);
    edx = MEM32(ecx + ebp + 4);
    ecx = edi;
    MEM32(esp + 0x10) = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D201u); RECOMP_ABI_CALL(0x0011F350u, sub_0011F350); /* call 0x0011F350 */

loc_0011D201: ;
    eax = MEM32(esp + 0x10);
    ecx = MEM32(eax + 0xB4);
    edx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D212u); RECOMP_ABI_CALL(0x00116A90u, sub_00116A90); /* call 0x00116A90 */

loc_0011D212: ;
    ecx = MEM32(esi + 4);
    eax = MEM32(ecx + 4);
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ebp) + (uint64_t)(4)) >> 32) & 1);
    ebp = ebp + 4;
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 4) = eax;
    if (CMP_NE(_fa, _fb)) goto loc_0011D1E6; /* jne: not equal / not zero */

loc_0011D222: ;
    POP32(esp, edi);
    POP32(esp, ebp);

loc_0011D224: ;
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D22Bu); RECOMP_ABI_CALL(0x0011D100u, sub_0011D100); /* call 0x0011D100 */

loc_0011D22B: ;
    ecx = ebx + 0x2C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D233u); RECOMP_ABI_CALL(0x0011A390u, sub_0011A390); /* call 0x0011A390 */

loc_0011D233: ;
    edx = MEM32(ebx + 0x28);
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011D24F; /* je: equal / zero */

loc_0011D23A: ;
    eax = MEM32(ebx + 8);
    ecx = MEM32(eax + 0x14);
    ecx = MEM32(ecx + 4);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D248u); RECOMP_ABI_CALL(0x00116AF0u, sub_00116AF0); /* call 0x00116AF0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011D248: ;
    MEM32(ebx + 0x28) = 0;

loc_0011D24F: ;
    POP32(esp, esi);
    POP32(esp, ebx);
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_0011D260
 * Original: 0x0011D260 - 0x0011D290 (48 bytes, 16 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D260(void)
{
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_0011D260: ;
    eax = ecx;
    _cf = 0; /* xor clears CF */
    ecx = 0; /* xor self */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    MEM32(eax) = 0x236B94;
    MEM32(eax + 4) = ecx;
    MEM32(eax + 8) = ecx;
    MEM32(eax + 0x1C) = ecx;
    MEM32(eax + 0x20) = ecx;
    MEM32(eax + 0x24) = ecx;
    MEM32(eax + 0x28) = ecx;
    MEM32(eax + 0x2C) = ecx;
    MEM32(eax + 0x30) = ecx;
    MEM32(eax + 0x34) = ecx;
    MEM32(eax + 0x38) = ecx;
    MEM32(eax + 0x3C) = ecx;
    MEM8(eax + 0x40) = 1;
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_0011D290
 * Original: 0x0011D290 - 0x0011D2B0 (32 bytes, 5 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D290(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_0011D290: ;
    ecx = MEM32(esp + 4);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0xFD21D593u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0xFD21D593u (32-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_0011D2B0
 * Original: 0x0011D2B0 - 0x0011D2B6 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D2B0(void)
{
    int _cf = 0; /* carry flag */

loc_0011D2B0: ;
    eax = 0xFD21D593u;
    esp += 4; return; /* ret */

}

/**
 * sub_0011D2C0
 * Original: 0x0011D2C0 - 0x0011D2F3 (51 bytes, 19 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D2C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011D2C0: ;
    PUSH32(esp, esi);
    esi = ecx;
    PUSH32(esp, edi);
    edi = esi + 0x1C;
    ecx = edi;
    MEM32(esi) = 0x236B94;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D2D4u); RECOMP_ABI_CALL(0x0011D100u, sub_0011D100); /* call 0x0011D100 */

loc_0011D2D4: ;
    ecx = MEM32(esi + 0x28);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    if (CMP_EQ(_fa, _fb)) goto loc_0011D2E2; /* je: equal / zero */

loc_0011D2DB: ;
    eax = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 1);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 8); PUSH32(esp, 0x0011D2E2u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011D2DFu); } /* indirect call */
    }

loc_0011D2E2: ;
    ecx = esi + 0x2C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D2EAu); RECOMP_ABI_CALL(0x0011A390u, sub_0011A390); /* call 0x0011A390 */

loc_0011D2EA: ;
    ecx = edi;
    POP32(esp, edi);
    POP32(esp, esi);
    g_seh_ebp = ebp; sub_0011D100(); return; /* tail jmp 0x0011D100 */

}

/**
 * sub_0011D300
 * Original: 0x0011D300 - 0x0011D348 (72 bytes, 26 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D300(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011D300: ;
    PUSH32(esp, esi);
    esi = ecx;
    PUSH32(esp, edi);
    edi = esi + 0x1C;
    ecx = edi;
    MEM32(esi) = 0x236B94;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D314u); RECOMP_ABI_CALL(0x0011D100u, sub_0011D100); /* call 0x0011D100 */

loc_0011D314: ;
    ecx = MEM32(esi + 0x28);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011D322; /* je: equal / zero */

loc_0011D31B: ;
    eax = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 1);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 8); PUSH32(esp, 0x0011D322u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011D31Fu); } /* indirect call */
    }

loc_0011D322: ;
    ecx = esi + 0x2C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D32Au); RECOMP_ABI_CALL(0x0011A390u, sub_0011A390); /* call 0x0011A390 */

loc_0011D32A: ;
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D331u); RECOMP_ABI_CALL(0x0011D100u, sub_0011D100); /* call 0x0011D100 */

loc_0011D331: ;
    _fa = (uint32_t)(MEM8(esp + 0xC)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 0xC), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011D341; /* je: equal / zero */

loc_0011D338: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D33Eu); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_0011D33E: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_0011D341: ;
    POP32(esp, edi);
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011D350
 * Original: 0x0011D350 - 0x0011D4F5 (421 bytes, 130 insns)
 * CC: cdecl, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D350(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011D350: ;
    eax = MEM32(esp + 4);
    _fb = (uint32_t)(0x28) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x28));
    esp = esp - 0x28;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, ebx);
    ebx = MEM32(esp + 0x34);
    PUSH32(esp, esi);
    esi = ecx;
    PUSH32(esp, edi);
    edi = esi + 0x2C;
    ecx = edi;
    MEM32(esi + 4) = eax;
    MEM32(esi + 8) = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D370u); RECOMP_ABI_CALL(0x0011A390u, sub_0011A390); /* call 0x0011A390 */

loc_0011D370: ;
    ecx = MEM32(esi + 8);
    eax = MEM32(ecx + 0x4C);
    MEM32(esi + 0x38) = eax;
    edx = MEM32(ebx + 0xC);
    _cf = 0; /* logical op clears CF */
    edx = edx & 0x80000;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _fb = (uint32_t)(0x80000) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(edx) < (uint32_t)(0x80000));
    edx = edx - 0x80000;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    _cf = (int)((edx) != 0);
    edx = (uint32_t)(0u - (uint32_t)(edx));
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* neg result */
    edx = _cf ? 0xFFFFFFFF : 0; /* sbb self (CF extend) */ _fb = 0;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sbb result */
    _cf = 0; /* logical op clears CF */
    edx = edx & eax;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    MEM32(esi + 0x3C) = edx;
    ecx = MEM32(0x2867E8);
    _fb = (uint32_t)(0x290) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0x290)) >> 32) & 1);
    ecx = ecx + 0x290;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D3A6u); RECOMP_ABI_CALL(0x0011A540u, sub_0011A540); /* call 0x0011A540 */

loc_0011D3A6: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011D4EC; /* je: equal / zero */

loc_0011D3AE: ;
    eax = MEM32(edi);
    MEM32(edi + 4) = eax;
    edx = MEM32(esi + 0x38);
    _cf = 0; /* xor clears CF */
    ecx = 0; /* xor self */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_0011D468; /* jle: less or equal (signed <=) */

loc_0011D3C0: ;
    edx = MEM32(0x278BEC);
    fp_push(MEMF(0x278BF0)); /* fld float */
    fp_push(MEMF(0x278BF4)); /* fld float */
    MEM32(esp + 0x18) = edx;
    edx = MEM32(0x278BF0);
    { double _t = fp_top(); fp_top() = fp_st1(); fp_st1() = _t; } /* fxch st(1) */
    MEM32(esp + 0x1C) = edx;
    edx = MEM32(0x278BF4);
    MEM32(esp + 0x20) = edx;
    edx = MEM32(0x2509CC);
    MEM32(esp + 0x24) = edx;
    edx = MEM32(0x2509D0);
    MEM32(esp + 0x28) = edx;
    edx = MEM32(0x2509D4);
    MEM32(esp + 0x2C) = edx;
    edx = MEM32(0x2509D8);
    MEM32(esp + 0x30) = edx;
    edx = MEM32(0x278BEC);
    MEMF(eax + 4) = (float)fp_top(); fp_pop(); /* fstp */
    MEM32(eax) = edx;
    edx = MEM32(esp + 0x18);
    MEMF(eax + 8) = (float)fp_top(); fp_pop(); /* fstp */
    MEM32(eax + 0xC) = edx;
    edx = MEM32(esp + 0x1C);
    MEM32(eax + 0x10) = edx;
    edx = MEM32(esp + 0x20);
    MEM32(eax + 0x14) = edx;
    edx = MEM32(esp + 0x24);
    MEM32(eax + 0x18) = edx;
    edx = MEM32(esp + 0x28);
    MEM32(eax + 0x1C) = edx;
    edx = MEM32(esp + 0x2C);
    MEM32(eax + 0x20) = edx;
    edx = MEM32(esp + 0x30);
    MEM32(eax + 0x24) = edx;
    eax = MEM32(edi + 4);
    eax = MEM32(eax + 0x28);
    MEM32(edi + 4) = eax;
    edx = MEM32(esi + 0x38);
    ecx++;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011D3C0; /* jl: less (signed <) */

loc_0011D468: ;
    ecx = MEM32(esi + 8);
    edx = MEM32(ecx + 0x10);
    ebx = MEM32(edx);
    edi = esi + 0x1C;
    ecx = edi;
    MEM32(esp + 0x38) = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D47Eu); RECOMP_ABI_CALL(0x0011D100u, sub_0011D100); /* call 0x0011D100 */

loc_0011D47E: ;
    eax = MEM32(0x2867E8);
    PUSH32(esp, ebx);
    _fb = (uint32_t)(0x2A8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0x2A8)) >> 32) & 1);
    eax = eax + 0x2A8;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, eax);
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D491u); RECOMP_ABI_CALL(0x0011D170u, sub_0011D170); /* call 0x0011D170 */

loc_0011D491: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011D4EC; /* je: equal / zero */

loc_0011D495: ;
    eax = MEM32(esp + 0x38);
    PUSH32(esp, ebp);
    ebp = MEM32(edi);
    _cf = 0; /* xor clears CF */
    ebx = 0; /* xor self */
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(edi + 4) = ebp;
    if (CMP_LE(_fas, _fbs)) goto loc_0011D4D4; /* jle: less or equal (signed <=) */

loc_0011D4A5: ;
    ecx = MEM32(esi + 8);
    edx = MEM32(ecx + 0x10);
    eax = MEM32(edx + ebx * 4 + 4);
    ecx = MEM32(eax + 0xB4);
    PUSH32(esp, eax);
    edx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D4BDu); RECOMP_ABI_CALL(0x00117330u, sub_00117330); /* call 0x00117330 */

loc_0011D4BD: ;
    MEM32(ebp) = eax;
    eax = MEM32(edi + 4);
    eax = MEM32(eax + 4);
    MEM32(edi + 4) = eax;
    ebp = eax;
    eax = MEM32(esp + 0x3C);
    ebx++;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebx, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011D4A5; /* jl: less (signed <) */

loc_0011D4D4: ;
    eax = MEM32(esi + 8);
    ecx = MEM32(eax + 0x14);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    POP32(esp, ebp);
    if (CMP_EQ(_fa, _fb)) goto loc_0011D4EC; /* je: equal / zero */

loc_0011D4DF: ;
    edx = ecx;
    ecx = MEM32(edx + 4);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D4E9u); RECOMP_ABI_CALL(0x001173B0u, sub_001173B0); /* call 0x001173B0 */

loc_0011D4E9: ;
    MEM32(esi + 0x28) = eax;

loc_0011D4EC: ;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);
    _fb = (uint32_t)(0x28) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x28)) >> 32) & 1);
    esp = esp + 0x28;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011D500
 * Original: 0x0011D500 - 0x0011D512 (18 bytes, 5 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D500(void)
{
    int _cf = 0; /* carry flag */

loc_0011D500: ;
    eax = ecx;
    ecx = MEM32(esp + 4);
    MEM32(eax) = 0x236BCC;
    MEM32(eax + 4) = ecx;
    esp += 8; return; /* ret 4 */

}

/**
 * sub_0011D520
 * Original: 0x0011D520 - 0x0011D544 (36 bytes, 12 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D520(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011D520: ;
    PUSH32(esp, esi);
    esi = ecx;
    MEM32(esi) = 0x236BCC;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D52Eu); RECOMP_ABI_CALL(0x0011DF40u, sub_0011DF40); /* call 0x0011DF40 */

loc_0011D52E: ;
    _fa = (uint32_t)(MEM8(esp + 8)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 8), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011D53E; /* je: equal / zero */

loc_0011D535: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D53Bu); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_0011D53B: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_0011D53E: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011D550
 * Original: 0x0011D550 - 0x0011D553 (3 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D550(void)
{
    int _cf = 0; /* carry flag */

loc_0011D550: ;
    SET_LO8(eax, 1);
    esp += 4; return; /* ret */

}

/**
 * sub_0011D560
 * Original: 0x0011D560 - 0x0011D5EF (143 bytes, 69 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D560(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011D560: ;
    eax = MEM32(ecx + 0xC);
    edx = MEM32(eax);
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    esi = ecx + 0xC;
    PUSH32(esp, edi);
    edx++;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    PUSH32(esp, edx);
    edi = ecx + 8;
    ecx = MEM32(ecx + 4);
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D57Au); RECOMP_ABI_CALL(0x0010E520u, sub_0010E520); /* call 0x0010E520 */

loc_0011D57A: ;
    ebx = MEM32(esi);
    ecx = MEM32(ebx);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(edi)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, MEM32(edi) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011D58A; /* jl: less (signed <) */

loc_0011D582: ;
    POP32(esp, edi);
    POP32(esp, esi);
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, ebx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_0011D58A: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, ebp);
    ebp = MEM32(esp + 0x14);
    if (CMP_LE(_fas, _fbs)) goto loc_0011D5AC; /* jle: less or equal (signed <=) */

loc_0011D595: ;
    edi = MEM32(ebp);
    edx = ebx + 4;
    goto loc_0011D5A0;

loc_0011D5A0: ;
    _fa = (uint32_t)(MEM32(edx)) & 0xFFFFFFFFu; _fb = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(edx), edi (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_0011D5AC; /* jge: greater or equal (signed >=) */

loc_0011D5A4: ;
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(4)) >> 32) & 1);
    edx = edx + 4;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011D5A0; /* jl: less (signed <) */

loc_0011D5AC: ;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_LE(_fas, _fbs)) goto loc_0011D5D6; /* jle: less or equal (signed <=) */

loc_0011D5B0: ;
    edx = MEM32(ebx + eax * 4 + 4);
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(ebp)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, MEM32(ebp) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011D5C2; /* jne: not equal / not zero */

loc_0011D5B9: ;
    POP32(esp, ebp);
    POP32(esp, edi);
    POP32(esp, esi);
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, ebx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_0011D5C2: ;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_LE(_fas, _fbs)) goto loc_0011D5D6; /* jle: less or equal (signed <=) */

loc_0011D5C6: ;
    edx = MEM32(esi);
    edi = MEM32(edx + ecx * 4);
    edx = edx + ecx * 4;
    ecx--;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(edx + 4) = edi;
    if (CMP_G(_fas, _fbs)) goto loc_0011D5C6; /* jg: greater (signed >) */

loc_0011D5D6: ;
    ecx = MEM32(esi);
    edx = MEM32(ebp);
    MEM32(ecx + eax * 4 + 4) = edx;
    esi = MEM32(esi);
    eax = MEM32(esi);
    POP32(esp, ebp);
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    POP32(esp, edi);
    MEM32(esi) = eax;
    POP32(esp, esi);
    SET_LO8(eax, 1);
    POP32(esp, ebx);
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((_fb != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011D5F0
 * Original: 0x0011D5F0 - 0x0011D643 (83 bytes, 39 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D5F0(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_0011D5F0: ;
    PUSH32(esp, esi);
    esi = MEM32(ecx + 0xC);
    edx = MEM32(esi);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_0011D613; /* jle: less or equal (signed <=) */

loc_0011D5FC: ;
    PUSH32(esp, edi);
    edi = MEM32(esp + 0xC);
    edi = MEM32(edi);
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(4)) >> 32) & 1);
    esi = esi + 4;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_0011D606: ;
    _fa = (uint32_t)(MEM32(esi)) & 0xFFFFFFFFu; _fb = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(esi), edi (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011D612; /* je: equal / zero */

loc_0011D60A: ;
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(4)) >> 32) & 1);
    esi = esi + 4;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011D606; /* jl: less (signed <) */

loc_0011D612: ;
    POP32(esp, edi);

loc_0011D613: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011D61D; /* jne: not equal / not zero */

loc_0011D617: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

loc_0011D61D: ;
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_0011D638; /* jge: greater or equal (signed >=) */

loc_0011D622: ;
    edx = MEM32(ecx + 0xC);
    esi = MEM32(edx + eax * 4 + 4);
    edx = edx + eax * 4;
    MEM32(edx) = esi;
    edx = MEM32(ecx + 0xC);
    esi = MEM32(edx);
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(esi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, esi (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011D622; /* jl: less (signed <) */

loc_0011D638: ;
    ecx = MEM32(ecx + 0xC);
    MEM32(ecx) = MEM32(ecx) - 1;
    _fa = (uint32_t)(MEM32(ecx)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    SET_LO8(eax, 1);
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((_fb != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_0011D650
 * Original: 0x0011D650 - 0x0011D689 (57 bytes, 19 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D650(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011D650: ;
    PUSH32(esp, esi);
    esi = ecx;
    ecx = MEM32(esp + 8);
    PUSH32(esp, edi);
    edi = esi + 0xC;
    eax = esi + 8;
    PUSH32(esp, edi);
    PUSH32(esp, eax);
    MEM32(esi) = 0x236BE0;
    MEM32(esi + 4) = ecx;
    MEM32(eax) = 0;
    MEM32(edi) = 0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D67Au); RECOMP_ABI_CALL(0x0010E490u, sub_0010E490); /* call 0x0010E490 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011D67A: ;
    eax = MEM32(edi);
    MEM32(eax) = 0;
    POP32(esp, edi);
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011D690
 * Original: 0x0011D690 - 0x0011D6C6 (54 bytes, 19 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D690(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011D690: ;
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 0xC);
    ecx = MEM32(esi + 8);
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    ecx = MEM32(esi + 4);
    MEM32(esi) = 0x236BE0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D6A9u); RECOMP_ABI_CALL(0x0010E4C0u, sub_0010E4C0); /* call 0x0010E4C0 */

loc_0011D6A9: ;
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D6B0u); RECOMP_ABI_CALL(0x0011DF40u, sub_0011DF40); /* call 0x0011DF40 */

loc_0011D6B0: ;
    _fa = (uint32_t)(MEM8(esp + 8)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 8), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011D6C0; /* je: equal / zero */

loc_0011D6B7: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D6BDu); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_0011D6BD: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_0011D6C0: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011D6D0
 * Original: 0x0011D6D0 - 0x0011D73D (109 bytes, 26 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D6D0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011D6D0: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(8));
    esp = esp - 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, esi);
    esi = ecx;
    eax = 1;
    MEM16(esi + 0xC8) = LO16(eax);
    MEM16(esi + 0xC6) = LO16(eax);
    MEM16(esi + 0xC4) = LO16(eax);
    eax = MEM32(esp + 0x10);
    MEM16(esi + 0xCA) = 0;
    _cf = 0; /* logical op clears CF */
    MEM32(esi + 0xD0) = MEM32(esi + 0xD0) | 4;
    _fa = (uint32_t)(MEM32(esi + 0xD0)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    edx = MEM32(esi);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 0);
    MEM32(esi + 0xCC) = eax;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x80); PUSH32(esp, 0x0011D714u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011D70Eu); } /* indirect call */
    }

loc_0011D714: ;
    PUSH32(esp, 0xBEEFED9Eu);
    ecx = esp + 8;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D722u); RECOMP_ABI_CALL(0x00111440u, sub_00111440); /* call 0x00111440 */

loc_0011D722: ;
    eax = MEM32(esi);
    ecx = esp + 4;
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, ecx);
    ecx = esi;
    MEM32(esp + 8) = 0x229C38;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 8); PUSH32(esp, 0x0011D736u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011D733u); } /* indirect call */
    }

loc_0011D736: ;
    POP32(esp, esi);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011D740
 * Original: 0x0011D740 - 0x0011D76B (43 bytes, 7 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D740(void)
{
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_0011D740: ;
    eax = 1;
    MEM16(ecx + 0xC8) = LO16(eax);
    MEM16(ecx + 0xC6) = LO16(eax);
    MEM16(ecx + 0xC4) = LO16(eax);
    MEM16(ecx + 0xCA) = 0;
    _cf = 0; /* logical op clears CF */
    MEM32(ecx + 0xD0) = MEM32(ecx + 0xD0) & 0xFFFFFFFBu;
    _fa = (uint32_t)(MEM32(ecx + 0xD0)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_0011D770
 * Original: 0x0011D770 - 0x0011D92F (447 bytes, 132 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D770(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011D770: ;
    _fb = (uint32_t)(0x588) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x588));
    esp = esp - 0x588;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, esi);
    esi = ecx;
    ecx = MEM32(esi + 0xD0);
    eax = ecx;
    if (((2) & 31u)) _cf = (int)(((uint32_t)(eax) >> (((((2) & 31u)) - 1) & 31u)) & 1u);
    eax = (uint32_t)(eax) >> ((2) & 31u);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(eax), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011D925; /* je: equal / zero */

loc_0011D78C: ;
    fp_push(MEMF(esp + 0x590)); /* fld float */
    edx = MEM32(esi + 0xCC);
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esi + 0xCC)); /* fadd dword ptr [esi + 0xcc] */
    MEM32(esp + 8) = edx;
    MEMF(esi + 0xCC) = (float)fp_top(); /* fst */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(esi + 0xBC)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [esi + 0xbc] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011D82D; /* jne: not equal / not zero */

loc_0011D7B6: ;
    _fa = (uint32_t)(LO8(ecx)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(ecx), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011D818; /* je: equal / zero */

loc_0011D7BB: ;
    eax = 1;
    MEM16(esi + 0xC8) = LO16(eax);
    MEM16(esi + 0xC6) = LO16(eax);
    MEM16(esi + 0xC4) = LO16(eax);
    MEM16(esi + 0xCA) = 0;
    fp_push(MEMF(esi + 0xCC)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(esi + 0xBC)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [esi + 0xbc] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011D82D; /* jne: not equal / not zero */

loc_0011D7F1: ;
    fp_push(MEMF(esi + 0xCC)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(esi + 0xBC)); /* fsub dword ptr [esi + 0xbc] */
    MEMF(esi + 0xCC) = (float)fp_top(); fp_pop(); /* fstp */
    fp_push(MEMF(esi + 0xCC)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(esi + 0xBC)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [esi + 0xbc] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011D7F1; /* je: equal / zero */

loc_0011D816: ;
    goto loc_0011D82D;

loc_0011D818: ;
    eax = MEM32(esi + 0xBC);
    _cf = 0; /* logical op clears CF */
    ecx = ecx & 0xFFFFFFFBu;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    MEM32(esi + 0xD0) = ecx;
    MEM32(esi + 0xCC) = eax;

loc_0011D82D: ;
    ecx = MEM32(esi + 0x28);
    PUSH32(esp, ebx);
    PUSH32(esp, ebp);
    PUSH32(esp, edi);
    edi = MEM32(ecx);
    eax = MEM32(edi + 0x18);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011D850; /* je: equal / zero */

loc_0011D83C: ;
    _fa = (uint32_t)(MEM32(eax + 0x10)) & 0xFFFFFFFFu; _fb = (uint32_t)(7) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(eax + 0x10), 7 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011D850; /* jne: not equal / not zero */

loc_0011D842: ;
    eax = MEM32(eax + 0x58);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011D850; /* je: equal / zero */

loc_0011D849: ;
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D850u); RECOMP_ABI_CALL(0x0019FDD0u, sub_0019FDD0); /* call 0x0019FDD0 */

loc_0011D850: ;
    eax = esp + 0x3C;
    ecx = 0x20;
    _cf = 0; /* logical op clears CF */
    edx = edx | 0xFFFFFFFFu;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    /* nop */

loc_0011D860: ;
    MEM32(eax + -36) = edx;
    _cf = 0; /* xor clears CF */
    ebx = 0; /* xor self */
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    ebp = eax + -32;
    MEM32(ebp) = ebx;
    MEM32(ebp + 4) = ebx;
    MEM32(ebp + 8) = ebx;
    MEM32(ebp + 0xC) = ebx;
    _cf = 0; /* xor clears CF */
    ebp = 0; /* xor self */
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    MEM16(eax) = LO16(ebp);
    MEM16(eax + 2) = LO16(ebp);
    _fb = (uint32_t)(0x2C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0x2C)) >> 32) & 1);
    eax = eax + 0x2C;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx--;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    if ((_fa != 0)) goto loc_0011D860; /* jne: not equal / not zero */

loc_0011D883: ;
    edx = esp + 0x10;
    PUSH32(esp, edx);
    edx = MEM32(esi + 0xBC);
    eax = esp + 0x1C;
    PUSH32(esp, eax);
    eax = MEM32(esi + 0xCC);
    PUSH32(esp, edi);
    ecx = esi + 0xC4;
    PUSH32(esp, ecx);
    ecx = MEM32(esp + 0x24);
    PUSH32(esp, edx);
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    ecx = MEM32(esi + 0xC0);
    MEM32(esp + 0x2C) = ebp;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D8B7u); RECOMP_ABI_CALL(0x0019E540u, sub_0019E540); /* call 0x0019E540 */

loc_0011D8B7: ;
    _fa = (uint32_t)(MEM32(esp + 0x10)) & 0xFFFFFFFFu; _fb = (uint32_t)(ebp) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(esp + 0x10), ebp (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_LE(_fas, _fbs)) goto loc_0011D8D8; /* jle: less or equal (signed <=) */

loc_0011D8BD: ;
    ebx = esp + 0x18;

loc_0011D8C1: ;
    edx = MEM32(esi);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, ebx);
    ecx = esi;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x98); PUSH32(esp, 0x0011D8CCu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011D8C6u); } /* indirect call */
    }

loc_0011D8CC: ;
    eax = MEM32(esp + 0x10);
    ebp++;
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fb = (uint32_t)(0x2C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ebx) + (uint64_t)(0x2C)) >> 32) & 1);
    ebx = ebx + 0x2C;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebp, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011D8C1; /* jl: less (signed <) */

loc_0011D8D8: ;
    eax = MEM32(esi + 0x28);
    ecx = MEM32(edi + 0x20);
    MEM32(eax + 0x2C) = ecx;
    edx = MEM32(edi + 0x24);
    MEM32(eax + 0x30) = edx;
    ecx = MEM32(edi + 0x28);
    MEM32(eax + 0x34) = ecx;
    _cf = 0; /* logical op clears CF */
    MEM32(eax + 0x4C) = MEM32(eax + 0x4C) | 1;
    _fa = (uint32_t)(MEM32(eax + 0x4C)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    eax = MEM32(esi + 0x28);
    edx = MEM32(edi + 0x40);
    MEM32(eax + 0x38) = edx;
    ecx = MEM32(edi + 0x44);
    MEM32(eax + 0x3C) = ecx;
    edx = MEM32(edi + 0x48);
    MEM32(eax + 0x40) = edx;
    ecx = MEM32(edi + 0x4C);
    MEM32(eax + 0x44) = ecx;
    _cf = 0; /* logical op clears CF */
    MEM32(eax + 0x4C) = MEM32(eax + 0x4C) | 2;
    _fa = (uint32_t)(MEM32(eax + 0x4C)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    esi = MEM32(esi + 0x28);
    edx = MEM32(edi + 0x30);
    eax = MEM32(esi + 0x4C);
    POP32(esp, edi);
    _cf = 0; /* logical op clears CF */
    eax = eax | 4;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    POP32(esp, ebp);
    MEM32(esi + 0x48) = edx;
    MEM32(esi + 0x4C) = eax;
    POP32(esp, ebx);

loc_0011D925: ;
    POP32(esp, esi);
    _fb = (uint32_t)(0x588) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x588)) >> 32) & 1);
    esp = esp + 0x588;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011D930
 * Original: 0x0011D930 - 0x0011D9F3 (195 bytes, 55 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011D930(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011D930: ;
    edx = MEM32(esp + 4);
    eax = MEM32(edx);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x96AE7AC4u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x96AE7AC4u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_A(_fa, _fb)) goto loc_0011D9A4; /* ja: above (unsigned >) */

loc_0011D93D: ;
    if (CMP_EQ(_fa, _fb)) goto loc_0011D98E; /* je: equal / zero */

loc_0011D93F: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x2769C38A) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x2769C38A (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011D97E; /* je: equal / zero */

loc_0011D946: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x55B18329) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x55B18329 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011D96E; /* je: equal / zero */

loc_0011D94D: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x7879B5B4) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x7879B5B4 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011D9F0; /* jne: not equal / not zero */

loc_0011D958: ;
    eax = MEM32(edx + 0xC);
    PUSH32(esp, 0);
    PUSH32(esp, eax);
    eax = MEM32(edx + 8);
    edx = MEM32(edx + 4);
    PUSH32(esp, eax);
    PUSH32(esp, edx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D96Bu); RECOMP_ABI_CALL(0x0004F4A0u, sub_0004F4A0); /* call 0x0004F4A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011D96B: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_0011D96E: ;
    eax = MEM32(ecx + 0x14);
    _fb = (uint32_t)(0x14) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0x14)) >> 32) & 1);
    ecx = ecx + 0x14;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEM32(esp + 4) = 1;
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_seh_ebp = ebp; RECOMP_ITAIL(MEM32(eax)); return; /* indirect tail jmp */

loc_0011D97E: ;
    edx = MEM32(ecx + 0x14);
    _fb = (uint32_t)(0x14) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0x14)) >> 32) & 1);
    ecx = ecx + 0x14;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEM32(esp + 4) = 0;
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_seh_ebp = ebp; RECOMP_ITAIL(MEM32(edx)); return; /* indirect tail jmp */

loc_0011D98E: ;
    edx = MEM32(edx + 4);
    eax = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 0);
    PUSH32(esp, 1);
    PUSH32(esp, 0);
    PUSH32(esp, 0);
    PUSH32(esp, 0);
    PUSH32(esp, edx);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x6C); PUSH32(esp, 0x0011D9A1u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011D99Eu); } /* indirect call */
    }
    _cf = g_eflags & 1u; /* callee carry */

loc_0011D9A1: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_0011D9A4: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xD890A634u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xD890A634u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011D9DF; /* je: equal / zero */

loc_0011D9AB: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xFF62DA04u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xFF62DA04u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011D9F0; /* jne: not equal / not zero */

loc_0011D9B2: ;
    eax = 1;
    MEM16(ecx + 0xC8) = LO16(eax);
    MEM16(ecx + 0xC6) = LO16(eax);
    MEM16(ecx + 0xC4) = LO16(eax);
    MEM16(ecx + 0xCA) = 0;
    _cf = 0; /* logical op clears CF */
    MEM32(ecx + 0xD0) = MEM32(ecx + 0xD0) & 0xFFFFFFFBu;
    _fa = (uint32_t)(MEM32(ecx + 0xD0)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_0011D9DF: ;
    eax = MEM32(edx + 4);
    ecx = MEM32(ecx + 0x28);
    PUSH32(esp, 0x3F800000);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011D9F0u); RECOMP_ABI_CALL(0x00108960u, sub_00108960); /* call 0x00108960 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011D9F0: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011DA00
 * Original: 0x0011DA00 - 0x0011DA75 (117 bytes, 43 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DA00(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DA00: ;
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 0xD0);
    if (((2) & 31u)) _cf = (int)(((uint32_t)(eax) >> (((((2) & 31u)) - 1) & 31u)) & 1u);
    eax = (uint32_t)(eax) >> ((2) & 31u);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(eax), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011DA71; /* je: equal / zero */

loc_0011DA10: ;
    ecx = MEM32(esp + 8);
    PUSH32(esp, ecx);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DA1Cu); RECOMP_ABI_CALL(0x0011D770u, sub_0011D770); /* call 0x0011D770 */

loc_0011DA1C: ;
    ecx = MEM32(esi + 0xD4);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011DA71; /* je: equal / zero */

loc_0011DA26: ;
    edx = MEM32(esi + 0x28);
    eax = MEM32(edx);
    eax = MEM32(eax + 0x18);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011DA71; /* je: equal / zero */

loc_0011DA32: ;
    edx = MEM32(eax + 0x10);
    _fb = (uint32_t)(2) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(edx) < (uint32_t)(2));
    edx = edx - 2;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    if ((_fa == 0)) goto loc_0011DA5A; /* je: equal / zero */

loc_0011DA3A: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(edx) < (uint32_t)(4));
    edx = edx - 4;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    if ((_fa != 0)) goto loc_0011DA71; /* jne: not equal / not zero */

loc_0011DA3F: ;
    edx = MEM32(esi + 0xBC);
    PUSH32(esp, eax);
    eax = MEM32(esi + 0xCC);
    PUSH32(esp, edx);
    PUSH32(esp, eax);
    edx = eax;
    PUSH32(esp, edx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DA56u); RECOMP_ABI_CALL(0x0019E640u, sub_0019E640); /* call 0x0019E640 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DA56: ;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_0011DA5A: ;
    edx = MEM32(esi + 0xCC);
    PUSH32(esp, eax);
    eax = MEM32(esi + 0xBC);
    PUSH32(esp, eax);
    PUSH32(esp, edx);
    eax = edx;
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DA71u); RECOMP_ABI_CALL(0x0019E4D0u, sub_0019E4D0); /* call 0x0019E4D0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DA71: ;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011DA80
 * Original: 0x0011DA80 - 0x0011DABA (58 bytes, 21 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DA80(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DA80: ;
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    edi = MEM32(esp + 0xC);
    PUSH32(esp, edi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DA8Eu); RECOMP_ABI_CALL(0x0011D930u, sub_0011D930); /* call 0x0011D930 */

loc_0011DA8E: ;
    _fa = (uint32_t)(MEM32(edi)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x7879B5B4) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(edi), 0x7879B5B4 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011DAB5; /* jne: not equal / not zero */

loc_0011DA96: ;
    eax = MEM32(esi + 0xDC);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011DAB5; /* jne: not equal / not zero */

loc_0011DAA0: ;
    eax = MEM32(edi + 4);
    PUSH32(esp, 0);
    PUSH32(esp, eax);
    ecx = esi + 0xD8;
    PUSH32(esp, ecx);
    ecx = MEM32(esi + 0x28);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DAB5u); RECOMP_ABI_CALL(0x00107C40u, sub_00107C40); /* call 0x00107C40 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DAB5: ;
    POP32(esp, edi);
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011DAC0
 * Original: 0x0011DAC0 - 0x0011DB6C (172 bytes, 63 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DAC0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DAC0: ;
    PUSH32(esp, ecx);
    edx = MEM32(ecx + 0x34);
    _fa = (uint32_t)(LO8(edx)) & 0xFFu; _fb = (uint32_t)(2) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(edx), 2 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011DACF; /* jne: not equal / not zero */

loc_0011DAC9: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, ecx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_0011DACF: ;
    fp_push(MEMF(esp + 8)); /* fld float */
    eax = MEM32(ecx + 0x30);
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(ecx + 0x30)); /* fadd dword ptr [ecx + 0x30] */
    MEM32(esp) = eax;
    PUSH32(esp, ebx);
    ebx = 1;
    MEMF(ecx + 0x30) = (float)fp_top(); /* fst */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(ecx + 0x14)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [ecx + 0x14] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011DB48; /* jne: not equal / not zero */

loc_0011DAEF: ;
    _fa = (uint32_t)(LO8(ebx)) & 0xFFu; _fb = (uint32_t)(LO8(edx)) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(ebx), LO8(edx) (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011DB3C; /* je: equal / zero */

loc_0011DAF3: ;
    MEM16(ecx + 0x2C) = LO16(ebx);
    MEM16(ecx + 0x2A) = LO16(ebx);
    MEM16(ecx + 0x28) = LO16(ebx);
    MEM16(ecx + 0x26) = LO16(ebx);
    MEM16(ecx + 0x24) = LO16(ebx);
    MEM16(ecx + 0x22) = LO16(ebx);
    MEM16(ecx + 0x20) = LO16(ebx);
    MEM16(ecx + 0x1E) = LO16(ebx);
    MEM16(ecx + 0x1C) = LO16(ebx);
    fp_push(MEMF(ecx + 0x30)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(ecx + 0x14)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [ecx + 0x14] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011DB48; /* jne: not equal / not zero */

loc_0011DB24: ;
    fp_push(MEMF(ecx + 0x30)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(ecx + 0x14)); /* fsub dword ptr [ecx + 0x14] */
    MEMF(ecx + 0x30) = (float)fp_top(); fp_pop(); /* fstp */
    fp_push(MEMF(ecx + 0x30)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(ecx + 0x14)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [ecx + 0x14] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011DB24; /* je: equal / zero */

loc_0011DB3A: ;
    goto loc_0011DB48;

loc_0011DB3C: ;
    _cf = 0; /* logical op clears CF */
    edx = edx & 0xFFFFFFFDu;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    MEM32(ecx + 0x34) = edx;
    edx = MEM32(ecx + 0x14);
    MEM32(ecx + 0x30) = edx;

loc_0011DB48: ;
    eax = MEM32(ecx + 0x10);
    PUSH32(esp, eax);
    eax = MEM32(ecx + 0x14);
    edx = ecx + 0x1C;
    PUSH32(esp, edx);
    edx = MEM32(ecx + 0x30);
    ecx = MEM32(ecx + 0x18);
    PUSH32(esp, eax);
    eax = MEM32(esp + 0x10);
    PUSH32(esp, edx);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DB65u); RECOMP_ABI_CALL(0x000CE9E0u, sub_000CE9E0); /* call 0x000CE9E0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DB65: ;
    SET_LO8(eax, LO8(ebx));
    POP32(esp, ebx);
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011DB70
 * Original: 0x0011DB70 - 0x0011DBBC (76 bytes, 15 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DB70(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DB70: ;
    PUSH32(esp, esi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DB78u); RECOMP_ABI_CALL(0x0010AD20u, sub_0010AD20); /* call 0x0010AD20 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DB78: ;
    MEM32(esi) = 0x236C08;
    MEM32(esi + 0x10) = 0x22D480;
    MEM32(esi + 0x14) = 0x225C90;
    MEM32(esi + 0x18) = 0x22C8A0;
    eax = 1;
    MEM16(esi + 0xC8) = LO16(eax);
    MEM16(esi + 0xC6) = LO16(eax);
    MEM16(esi + 0xC4) = LO16(eax);
    MEM16(esi + 0xCA) = 0;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011DBC0
 * Original: 0x0011DBC0 - 0x0011DC18 (88 bytes, 20 insns)
 * Category: game_vtable
 * CC: thiscall, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DBC0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DBC0: ;
    eax = MEM32(esp + 8);
    PUSH32(esp, esi);
    esi = ecx;
    ecx = MEM32(esp + 8);
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DBD4u); RECOMP_ABI_CALL(0x0010AE50u, sub_0010AE50); /* call 0x0010AE50 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DBD4: ;
    MEM32(esi) = 0x236C08;
    MEM32(esi + 0x10) = 0x22D480;
    MEM32(esi + 0x14) = 0x225C90;
    MEM32(esi + 0x18) = 0x22C8A0;
    eax = 1;
    MEM16(esi + 0xC8) = LO16(eax);
    MEM16(esi + 0xC6) = LO16(eax);
    MEM16(esi + 0xC4) = LO16(eax);
    MEM16(esi + 0xCA) = 0;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

}

/**
 * sub_0011DC20
 * Original: 0x0011DC20 - 0x0011DC4C (44 bytes, 17 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DC20(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DC20: ;
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    edi = MEM32(esp + 0xC);
    _fa = (uint32_t)(MEM32(edi + 4)) & 0xFFFFFFFFu; _fb = (uint32_t)(0xD2EB1B81u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(edi + 4), 0xD2EB1B81u (32-bit) */
    _cf = (int)(_fa < _fb);
    esi = ecx;
    if (CMP_NE(_fa, _fb)) goto loc_0011DC3F; /* jne: not equal / not zero */

loc_0011DC31: ;
    ecx = MEM32(edi + 8);
    eax = MEM32(esi);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, ecx);
    ecx = esi;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x80); PUSH32(esp, 0x0011DC3Fu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011DC39u); } /* indirect call */
    }

loc_0011DC3F: ;
    PUSH32(esp, edi);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DC47u); RECOMP_ABI_CALL(0x0010B4C0u, sub_0010B4C0); /* call 0x0010B4C0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DC47: ;
    POP32(esp, edi);
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011DC50
 * Original: 0x0011DC50 - 0x0011DC77 (39 bytes, 15 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DC50(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DC50: ;
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    edi = MEM32(esp + 0xC);
    _fa = (uint32_t)(MEM32(edi + 4)) & 0xFFFFFFFFu; _fb = (uint32_t)(0xD2EB1B81u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(edi + 4), 0xD2EB1B81u (32-bit) */
    _cf = (int)(_fa < _fb);
    esi = ecx;
    if (CMP_NE(_fa, _fb)) goto loc_0011DC6A; /* jne: not equal / not zero */

loc_0011DC61: ;
    eax = MEM32(edi + 8);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DC6Au); RECOMP_ABI_CALL(0x0011DAC0u, sub_0011DAC0); /* call 0x0011DAC0 */

loc_0011DC6A: ;
    PUSH32(esp, edi);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DC72u); RECOMP_ABI_CALL(0x00111650u, sub_00111650); /* call 0x00111650 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DC72: ;
    POP32(esp, edi);
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011DC80
 * Original: 0x0011DC80 - 0x0011DCD2 (82 bytes, 19 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DC80(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DC80: ;
    PUSH32(esp, esi);
    esi = ecx;
    ecx = esi + 0x2C;
    MEM32(esi) = 0x236C08;
    MEM32(esi + 0x10) = 0x22D480;
    MEM32(esi + 0x14) = 0x225C90;
    MEM32(esi + 0x18) = 0x22C8A0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DCA6u); RECOMP_ABI_CALL(0x0010C270u, sub_0010C270); /* call 0x0010C270 */

loc_0011DCA6: ;
    ecx = MEM32(0x286768);
    PUSH32(esp, esi);
    _fb = (uint32_t)(0x3148) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x3148;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DCB8u); RECOMP_ABI_CALL(0x0002FB70u, sub_0002FB70); /* call 0x0002FB70 */

loc_0011DCB8: ;
    ecx = MEM32(0x286768);
    PUSH32(esp, esi);
    _fb = (uint32_t)(0x30D8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x30D8;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DCCAu); RECOMP_ABI_CALL(0x0002FB70u, sub_0002FB70); /* call 0x0002FB70 */

loc_0011DCCA: ;
    ecx = esi;
    POP32(esp, esi);
    g_seh_ebp = ebp; sub_0010B300(); return; /* tail jmp 0x0010B300 */

}

/**
 * sub_0011DCE0
 * Original: 0x0011DCE0 - 0x0011DD37 (87 bytes, 17 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DCE0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DCE0: ;
    PUSH32(esp, esi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DCE8u); RECOMP_ABI_CALL(0x0010AD20u, sub_0010AD20); /* call 0x0010AD20 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DCE8: ;
    eax = 1;
    MEM16(esi + 0xC8) = LO16(eax);
    MEM16(esi + 0xC6) = LO16(eax);
    MEM16(esi + 0xC4) = LO16(eax);
    MEM16(esi + 0xCA) = 0;
    ecx = esi + 0xD8;
    MEM32(esi) = 0x236CA8;
    MEM32(esi + 0x10) = 0x22D480;
    MEM32(esi + 0x14) = 0x225C90;
    MEM32(esi + 0x18) = 0x22C8A0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DD31u); RECOMP_ABI_CALL(0x000CFB50u, sub_000CFB50); /* call 0x000CFB50 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DD31: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011DD40
 * Original: 0x0011DD40 - 0x0011DD80 (64 bytes, 17 insns)
 * Category: game_vtable
 * CC: thiscall, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DD40(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DD40: ;
    eax = MEM32(esp + 8);
    PUSH32(esp, esi);
    esi = ecx;
    ecx = MEM32(esp + 8);
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DD54u); RECOMP_ABI_CALL(0x0011DBC0u, sub_0011DBC0); /* call 0x0011DBC0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DD54: ;
    ecx = esi + 0xD8;
    MEM32(esi) = 0x236CA8;
    MEM32(esi + 0x10) = 0x22D480;
    MEM32(esi + 0x14) = 0x225C90;
    MEM32(esi + 0x18) = 0x22C8A0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DD7Au); RECOMP_ABI_CALL(0x000CFB50u, sub_000CFB50); /* call 0x000CFB50 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DD7A: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

}

/**
 * sub_0011DD80
 * Original: 0x0011DD80 - 0x0011DDAB (43 bytes, 12 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DD80(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DD80: ;
    PUSH32(esp, esi);
    esi = ecx;
    ecx = MEM32(esi + 0x18);
    MEM32(esi) = 0x235F38;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DD91u); RECOMP_ABI_CALL(0x000CE9A0u, sub_000CE9A0); /* call 0x000CE9A0 */

loc_0011DD91: ;
    ecx = MEM32(0x286768);
    PUSH32(esp, esi);
    _fb = (uint32_t)(0x30D8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x30D8;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DDA3u); RECOMP_ABI_CALL(0x0002FB70u, sub_0002FB70); /* call 0x0002FB70 */

loc_0011DDA3: ;
    ecx = esi;
    POP32(esp, esi);
    g_seh_ebp = ebp; sub_00111590(); return; /* tail jmp 0x00111590 */

}

/**
 * sub_0011DDB0
 * Original: 0x0011DDB0 - 0x0011DDCE (30 bytes, 11 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DDB0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DDB0: ;
    PUSH32(esp, esi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DDB8u); RECOMP_ABI_CALL(0x0011DC80u, sub_0011DC80); /* call 0x0011DC80 */

loc_0011DDB8: ;
    _fa = (uint32_t)(MEM8(esp + 8)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 8), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011DDC8; /* je: equal / zero */

loc_0011DDBF: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DDC5u); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_0011DDC5: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_0011DDC8: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011DDD0
 * Original: 0x0011DDD0 - 0x0011DE2B (91 bytes, 23 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DDD0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DDD0: ;
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 0xDC);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi) = 0x236CA8;
    MEM32(esi + 0x10) = 0x22D480;
    MEM32(esi + 0x14) = 0x225C90;
    MEM32(esi + 0x18) = 0x22C8A0;
    if (CMP_EQ(_fa, _fb)) goto loc_0011DE03; /* je: equal / zero */

loc_0011DDF8: ;
    ecx = esi + 0xD8;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DE03u); RECOMP_ABI_CALL(0x000CFCE0u, sub_000CFCE0); /* call 0x000CFCE0 */

loc_0011DE03: ;
    ecx = esi + 0xD8;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DE0Eu); RECOMP_ABI_CALL(0x000CFB60u, sub_000CFB60); /* call 0x000CFB60 */

loc_0011DE0E: ;
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DE15u); RECOMP_ABI_CALL(0x0011DC80u, sub_0011DC80); /* call 0x0011DC80 */

loc_0011DE15: ;
    _fa = (uint32_t)(MEM8(esp + 8)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 8), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011DE25; /* je: equal / zero */

loc_0011DE1C: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DE22u); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_0011DE22: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_0011DE25: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011DE30
 * Original: 0x0011DE30 - 0x0011DEA9 (121 bytes, 35 insns)
 * Category: game_vtable
 * CC: thiscall, 3 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DE30(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DE30: ;
    edx = MEM32(esp + 0xC);
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    edi = MEM32(esp + 0xC);
    eax = MEM32(edi + 4);
    esi = ecx;
    MEM32(esi + 0xBC) = eax;
    eax = MEM32(esp + 0x10);
    ecx = edi + 8;
    PUSH32(esp, edx);
    MEM32(esi + 0xC0) = ecx;
    PUSH32(esp, eax);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DE5Bu); RECOMP_ABI_CALL(0x001094E0u, sub_001094E0); /* call 0x001094E0 */

loc_0011DE5B: ;
    ecx = MEM32(edi + 0x2C);
    MEM32(esi + 0xD0) = ecx;
    ecx = MEM32(esi + 0x28);
    PUSH32(esp, 1);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DE6Eu); RECOMP_ABI_CALL(0x00108000u, sub_00108000); /* call 0x00108000 */

loc_0011DE6E: ;
    _fa = (uint32_t)(MEM8(esi + 0xD0)) & 0xFFu; _fb = (uint32_t)(2) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esi + 0xD0), 2 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011DE80; /* je: equal / zero */

loc_0011DE77: ;
    PUSH32(esp, 0);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DE80u); RECOMP_ABI_CALL(0x0011D6D0u, sub_0011D6D0); /* call 0x0011D6D0 */

loc_0011DE80: ;
    ecx = MEM32(0x286768);
    PUSH32(esp, esi);
    _fb = (uint32_t)(0x30D8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0x30D8)) >> 32) & 1);
    ecx = ecx + 0x30D8;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DE92u); RECOMP_ABI_CALL(0x0009E310u, sub_0009E310); /* call 0x0009E310 */

loc_0011DE92: ;
    ecx = MEM32(0x286768);
    PUSH32(esp, esi);
    _fb = (uint32_t)(0x3148) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0x3148)) >> 32) & 1);
    ecx = ecx + 0x3148;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DEA4u); RECOMP_ABI_CALL(0x0009E310u, sub_0009E310); /* call 0x0009E310 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DEA4: ;
    POP32(esp, edi);
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 16; return; /* ret 12 */

}

/**
 * sub_0011DEB0
 * Original: 0x0011DEB0 - 0x0011DEC6 (22 bytes, 5 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DEB0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DEB0: ;
    eax = MEM32(esp + 4);
    edx = MEM32(eax + 0x30);
    MEM32(ecx + 0xD4) = edx;
    MEM32(esp + 4) = eax;
    g_seh_ebp = ebp; sub_0011DE30(); return; /* tail jmp 0x0011DE30 */

}

/**
 * sub_0011DED0
 * Original: 0x0011DED0 - 0x0011DF3A (106 bytes, 28 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DED0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DED0: ;
    eax = MEM32(esp + 4);
    PUSH32(esp, esi);
    esi = ecx;
    ecx = MEM32(eax + 4);
    MEM32(esi + 0x14) = ecx;
    ecx = eax + 8;
    MEM32(esi + 0x18) = ecx;
    edx = MEM32(eax);
    MEM32(esi + 0x10) = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DEEDu); RECOMP_ABI_CALL(0x000CE960u, sub_000CE960); /* call 0x000CE960 */

loc_0011DEED: ;
    MEM32(esi + 0x30) = 0;
    eax = 1;
    MEM16(esi + 0x2C) = LO16(eax);
    MEM16(esi + 0x2A) = LO16(eax);
    MEM16(esi + 0x28) = LO16(eax);
    MEM16(esi + 0x26) = LO16(eax);
    MEM16(esi + 0x24) = LO16(eax);
    MEM16(esi + 0x22) = LO16(eax);
    MEM16(esi + 0x20) = LO16(eax);
    MEM16(esi + 0x1E) = LO16(eax);
    MEM16(esi + 0x1C) = LO16(eax);
    MEM32(esi + 0x34) = 3;
    ecx = MEM32(0x286768);
    PUSH32(esp, esi);
    _fb = (uint32_t)(0x30D8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0x30D8)) >> 32) & 1);
    ecx = ecx + 0x30D8;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DF36u); RECOMP_ABI_CALL(0x0009E310u, sub_0009E310); /* call 0x0009E310 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DF36: ;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011DF40
 * Original: 0x0011DF40 - 0x0011DF47 (7 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DF40(void)
{
    int _cf = 0; /* carry flag */

loc_0011DF40: ;
    MEM32(ecx) = 0x236BB8;
    esp += 4; return; /* ret */

}

/**
 * sub_0011DF50
 * Original: 0x0011DF50 - 0x0011DFB8 (104 bytes, 49 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DF50(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DF50: ;
    PUSH32(esp, ebx);
    PUSH32(esp, ebp);
    eax = edx;
    PUSH32(esp, esi);
    ebp = ecx;
    PUSH32(esp, edi);
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DF61u); RECOMP_ABI_CALL(0x000D54A0u, sub_000D54A0); /* call 0x000D54A0 */

loc_0011DF61: ;
    ebx = MEM32(0x286774);
    edi = eax;
    PUSH32(esp, edi);
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DF71u); RECOMP_ABI_CALL(0x0010E3F0u, sub_0010E3F0); /* call 0x0010E3F0 */

loc_0011DF71: ;
    esi = eax;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011DF87; /* je: equal / zero */

loc_0011DF77: ;
    SET_LO8(eax, MEM8(esp + 0x14));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011DF95; /* je: equal / zero */

loc_0011DF7F: ;
    PUSH32(esp, edi);
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DF87u); RECOMP_ABI_CALL(0x0010E620u, sub_0010E620); /* call 0x0010E620 */

loc_0011DF87: ;
    PUSH32(esp, edi);
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DF8Fu); RECOMP_ABI_CALL(0x0010E790u, sub_0010E790); /* call 0x0010E790 */

loc_0011DF8F: ;
    esi = eax;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011DFAF; /* je: equal / zero */

loc_0011DF95: ;
    eax = MEM32(esi);
    ecx = esi;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 8); PUSH32(esp, 0x0011DF9Cu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011DF99u); } /* indirect call */
    }

loc_0011DF9C: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011DFAF; /* je: equal / zero */

loc_0011DFA0: ;
    edx = MEM32(esi);
    PUSH32(esp, ebp);
    ecx = esi;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0xC); PUSH32(esp, 0x0011DFA8u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011DFA5u); } /* indirect call */
    }
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DFA8: ;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebp);
    POP32(esp, ebx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_0011DFAF: ;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebp);
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, ebx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011DFC0
 * Original: 0x0011DFC0 - 0x0011DFCD (13 bytes, 4 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DFC0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DFC0: ;
    PUSH32(esp, ecx);
    ecx = MEM32(0x286794);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DFCCu); RECOMP_ABI_CALL(0x000E19B0u, sub_000E19B0); /* call 0x000E19B0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DFCC: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_0011DFD0
 * Original: 0x0011DFD0 - 0x0011DFDA (10 bytes, 4 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011DFD0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DFD0: ;
    PUSH32(esp, 0x30);
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011DFD9u); RECOMP_ABI_CALL(0x000D51D0u, sub_000D51D0); /* call 0x000D51D0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011DFD9: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_0011DFE0
 * Original: 0x0011DFE0 - 0x0011E0F8 (280 bytes, 75 insns)
 * CC: cdecl, 0 params, returns float_sse
 * Frame: fpo_leaf
 */
void sub_0011DFE0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011DFE0: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0xA1092DBBu) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0xA1092DBBu (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_A(_fa, _fb)) goto loc_0011E08C; /* ja: above (unsigned >) */

loc_0011DFEC: ;
    if (CMP_EQ(_fa, _fb)) goto loc_0011E07F; /* je: equal / zero */

loc_0011DFF2: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0x44D3EABD) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0x44D3EABD (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_A(_fa, _fb)) goto loc_0011E04E; /* ja: above (unsigned >) */

loc_0011DFFA: ;
    if (CMP_EQ(_fa, _fb)) goto loc_0011E041; /* je: equal / zero */

loc_0011DFFC: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0x4023539) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0x4023539 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011E033; /* je: equal / zero */

loc_0011E004: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0x15F292BF) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0x15F292BF (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011E025; /* je: equal / zero */

loc_0011E00C: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0x1C329AB7) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0x1C329AB7 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011E0F7; /* jne: not equal / not zero */

loc_0011E018: ;
    PUSH32(esp, 0x20);
    edx = 2;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E024u); RECOMP_ABI_CALL(0x00116330u, sub_00116330); /* call 0x00116330 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E024: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E025: ;
    PUSH32(esp, 2);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E02Cu); RECOMP_ABI_CALL(0x00139510u, sub_00139510); /* call 0x00139510 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E02C: ;
    MEMF(0x258D4C) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E033: ;
    PUSH32(esp, 2);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E03Au); RECOMP_ABI_CALL(0x00139510u, sub_00139510); /* call 0x00139510 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E03A: ;
    MEMF(0x258D3C) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E041: ;
    PUSH32(esp, 4);
    edx = 2;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E04Du); RECOMP_ABI_CALL(0x00116330u, sub_00116330); /* call 0x00116330 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E04D: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E04E: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0x55AF2ACF) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0x55AF2ACF (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011E06F; /* je: equal / zero */

loc_0011E056: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0x62F419BA) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0x62F419BA (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011E0F7; /* jne: not equal / not zero */

loc_0011E062: ;
    PUSH32(esp, 7);
    edx = 2;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E06Eu); RECOMP_ABI_CALL(0x00116330u, sub_00116330); /* call 0x00116330 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E06E: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E06F: ;
    PUSH32(esp, 0x80);
    edx = 2;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E07Eu); RECOMP_ABI_CALL(0x00116330u, sub_00116330); /* call 0x00116330 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E07E: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E07F: ;
    PUSH32(esp, 2);
    edx = 2;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E08Bu); RECOMP_ABI_CALL(0x00116330u, sub_00116330); /* call 0x00116330 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E08B: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E08C: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0xE11D8C8Du) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0xE11D8C8Du (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_A(_fa, _fb)) goto loc_0011E0CD; /* ja: above (unsigned >) */

loc_0011E094: ;
    if (CMP_EQ(_fa, _fb)) goto loc_0011E0C0; /* je: equal / zero */

loc_0011E096: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0xB8D89DC7u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0xB8D89DC7u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011E0B3; /* je: equal / zero */

loc_0011E09E: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0xCDDD6B85u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0xCDDD6B85u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011E0F7; /* jne: not equal / not zero */

loc_0011E0A6: ;
    PUSH32(esp, 8);
    edx = 2;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E0B2u); RECOMP_ABI_CALL(0x00116330u, sub_00116330); /* call 0x00116330 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E0B2: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E0B3: ;
    PUSH32(esp, 1);
    edx = 2;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E0BFu); RECOMP_ABI_CALL(0x00116330u, sub_00116330); /* call 0x00116330 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E0BF: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E0C0: ;
    PUSH32(esp, 0x40);
    edx = 2;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E0CCu); RECOMP_ABI_CALL(0x00116330u, sub_00116330); /* call 0x00116330 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E0CC: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E0CD: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0xE554FDE3u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0xE554FDE3u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011E0EA; /* je: equal / zero */

loc_0011E0D5: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0xEB71C9C1u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0xEB71C9C1u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011E0F7; /* jne: not equal / not zero */

loc_0011E0DD: ;
    PUSH32(esp, 0x10);
    edx = 2;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E0E9u); RECOMP_ABI_CALL(0x00116330u, sub_00116330); /* call 0x00116330 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E0E9: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E0EA: ;
    PUSH32(esp, 2);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E0F1u); RECOMP_ABI_CALL(0x00139510u, sub_00139510); /* call 0x00139510 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E0F1: ;
    MEMF(0x258D50) = (float)fp_top(); fp_pop(); /* fstp */

loc_0011E0F7: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011E100
 * Original: 0x0011E100 - 0x0011E3F5 (757 bytes, 273 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011E100(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011E100: ;
    PUSH32(esp, ecx);
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    PUSH32(esp, 0xFFFFFFFFu);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E10Du); RECOMP_ABI_CALL(0x00139580u, sub_00139580); /* call 0x00139580 */

loc_0011E10D: ;
    PUSH32(esp, 1);
    ecx = esi;
    edi = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E118u); RECOMP_ABI_CALL(0x001392D0u, sub_001392D0); /* call 0x001392D0 */

loc_0011E118: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x6E2BC129) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0x6E2BC129 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_A(_fa, _fb)) goto loc_0011E284; /* ja: above (unsigned >) */

loc_0011E124: ;
    if (CMP_EQ(_fa, _fb)) goto loc_0011E23B; /* je: equal / zero */

loc_0011E12A: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x626B708A) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0x626B708A (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_A(_fa, _fb)) goto loc_0011E20F; /* ja: above (unsigned >) */

loc_0011E136: ;
    if (CMP_EQ(_fa, _fb)) goto loc_0011E1ED; /* je: equal / zero */

loc_0011E13C: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x18705249) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0x18705249 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011E1A4; /* je: equal / zero */

loc_0011E144: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x2CDC5ACE) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0x2CDC5ACE (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011E3EE; /* jne: not equal / not zero */

loc_0011E150: ;
    PUSH32(esp, 1);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E159u); RECOMP_ABI_CALL(0x00139580u, sub_00139580); /* call 0x00139580 */

loc_0011E159: ;
    PUSH32(esp, 2);
    ecx = esi;
    edi = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E164u); RECOMP_ABI_CALL(0x00139520u, sub_00139520); /* call 0x00139520 */

loc_0011E164: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011E3EE; /* je: equal / zero */

loc_0011E16C: ;
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E175u); RECOMP_ABI_CALL(0x000D54A0u, sub_000D54A0); /* call 0x000D54A0 */

loc_0011E175: ;
    PUSH32(esp, eax);
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E17Du); RECOMP_ABI_CALL(0x0011AE30u, sub_0011AE30); /* call 0x0011AE30 */

loc_0011E17D: ;
    edi = eax;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011E3EE; /* je: equal / zero */

loc_0011E187: ;
    PUSH32(esp, 1);
    PUSH32(esp, 3);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E192u); RECOMP_ABI_CALL(0x001394F0u, sub_001394F0); /* call 0x001394F0 */

loc_0011E192: ;
    eax = SX16(LO16(eax));
    PUSH32(esp, eax);
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E19Du); RECOMP_ABI_CALL(0x0011F040u, sub_0011F040); /* call 0x0011F040 */

loc_0011E19D: ;
    POP32(esp, edi);
    POP32(esp, esi);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    POP32(esp, ebx);
    POP32(esp, ecx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E1A4: ;
    PUSH32(esp, 1);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E1ADu); RECOMP_ABI_CALL(0x001394B0u, sub_001394B0); /* call 0x001394B0 */

loc_0011E1AD: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011E1DC; /* jne: not equal / not zero */

loc_0011E1B1: ;
    PUSH32(esp, 1);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E1BAu); RECOMP_ABI_CALL(0x00139490u, sub_00139490); /* call 0x00139490 */

loc_0011E1BA: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011E1DC; /* jne: not equal / not zero */

loc_0011E1BE: ;
    PUSH32(esp, 1);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E1C7u); RECOMP_ABI_CALL(0x00139520u, sub_00139520); /* call 0x00139520 */

loc_0011E1C7: ;
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E1D0u); RECOMP_ABI_CALL(0x000D54A0u, sub_000D54A0); /* call 0x000D54A0 */

loc_0011E1D0: ;
    POP32(esp, edi);
    POP32(esp, esi);
    MEM32(0x258D40) = eax;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    POP32(esp, ebx);
    POP32(esp, ecx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E1DC: ;
    POP32(esp, edi);
    POP32(esp, esi);
    MEM32(0x258D40) = 0;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    POP32(esp, ebx);
    POP32(esp, ecx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E1ED: ;
    PUSH32(esp, 1);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E1F6u); RECOMP_ABI_CALL(0x00139520u, sub_00139520); /* call 0x00139520 */

loc_0011E1F6: ;
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E1FFu); RECOMP_ABI_CALL(0x000D54A0u, sub_000D54A0); /* call 0x000D54A0 */

loc_0011E1FF: ;
    edx = eax;
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E208u); RECOMP_ABI_CALL(0x0011DFE0u, sub_0011DFE0); /* call 0x0011DFE0 */

loc_0011E208: ;
    POP32(esp, edi);
    POP32(esp, esi);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    POP32(esp, ebx);
    POP32(esp, ecx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E20F: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x66A1F6CC) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0x66A1F6CC (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011E3EE; /* jne: not equal / not zero */

loc_0011E21B: ;
    ecx = MEM32(0x2867E8);
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    SET_LO8(edx, MEM8(ecx + 0x2D5));
    ecx = esi;
    PUSH32(esp, edx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E231u); RECOMP_ABI_CALL(0x001390D0u, sub_001390D0); /* call 0x001390D0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E231: ;
    POP32(esp, edi);
    POP32(esp, esi);
    eax = 1;
    POP32(esp, ebx);
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E23B: ;
    PUSH32(esp, ebp);
    PUSH32(esp, 1);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E245u); RECOMP_ABI_CALL(0x00139580u, sub_00139580); /* call 0x00139580 */

loc_0011E245: ;
    PUSH32(esp, 2);
    ecx = esi;
    ebp = eax;
    _cf = 0; /* xor clears CF */
    ebx = 0; /* xor self */
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E252u); RECOMP_ABI_CALL(0x00139580u, sub_00139580); /* call 0x00139580 */

loc_0011E252: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011E259; /* je: equal / zero */

loc_0011E256: ;
    ebx = MEM32(eax + 0x28);

loc_0011E259: ;
    ecx = esi;
    _cf = 0; /* logical op clears CF */
    edi = edi | 0xFFFFFFFFu;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E263u); RECOMP_ABI_CALL(0x001390A0u, sub_001390A0); /* call 0x001390A0 */

loc_0011E263: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(3) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 3 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011E273; /* jl: less (signed <) */

loc_0011E268: ;
    PUSH32(esp, 3);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E271u); RECOMP_ABI_CALL(0x001394F0u, sub_001394F0); /* call 0x001394F0 */

loc_0011E271: ;
    edi = eax;

loc_0011E273: ;
    PUSH32(esp, edi);
    PUSH32(esp, ebx);
    ecx = ebp;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E27Cu); RECOMP_ABI_CALL(0x0011AEC0u, sub_0011AEC0); /* call 0x0011AEC0 */

loc_0011E27C: ;
    POP32(esp, ebp);
    POP32(esp, edi);
    POP32(esp, esi);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    POP32(esp, ebx);
    POP32(esp, ecx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E284: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x9F1D54D0u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0x9F1D54D0u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_A(_fa, _fb)) goto loc_0011E36B; /* ja: above (unsigned >) */

loc_0011E290: ;
    if (CMP_EQ(_fa, _fb)) goto loc_0011E320; /* je: equal / zero */

loc_0011E296: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x905FB8BFu) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0x905FB8BFu (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011E30B; /* je: equal / zero */

loc_0011E29E: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x98BFA2A3u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0x98BFA2A3u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011E3EE; /* jne: not equal / not zero */

loc_0011E2AA: ;
    PUSH32(esp, 1);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E2B3u); RECOMP_ABI_CALL(0x001394B0u, sub_001394B0); /* call 0x001394B0 */

loc_0011E2B3: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011E2D5; /* jne: not equal / not zero */

loc_0011E2B7: ;
    PUSH32(esp, 1);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E2C0u); RECOMP_ABI_CALL(0x00139490u, sub_00139490); /* call 0x00139490 */

loc_0011E2C0: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011E2D5; /* jne: not equal / not zero */

loc_0011E2C4: ;
    PUSH32(esp, 1);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E2CDu); RECOMP_ABI_CALL(0x00139490u, sub_00139490); /* call 0x00139490 */

loc_0011E2CD: ;
    _cf = (int)((LO8(eax)) != 0);
    SET_LO8(eax, (uint32_t)(0u - (uint32_t)(LO8(eax))));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* neg result */
    SET_LO8(eax, _cf ? 0xFFFFFFFF : 0); /* sbb self (CF extend) */ _fb = 0;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* sbb result */
    SET_LO8(eax, LO8(eax) + 1);
    _fa = (uint32_t)(LO8(eax)) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fb = (_fa == 0x80u); /* inc result/SF/OF; CF unchanged */
    goto loc_0011E2E5;

loc_0011E2D5: ;
    eax = MEM32(0x2867E8);
    SET_LO8(ecx, MEM8(eax + 0x2D5));
    _fa = (uint32_t)(LO8(ecx)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(ecx), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */

loc_0011E2E5: ;
    ecx = MEM32(0x2867E8);
    MEM8(esp + 0xC) = LO8(eax);
    edx = MEM32(esp + 0xC);
    MEM8(ecx + 0x2D5) = LO8(eax);
    PUSH32(esp, edx);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E301u); RECOMP_ABI_CALL(0x001390D0u, sub_001390D0); /* call 0x001390D0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E301: ;
    POP32(esp, edi);
    POP32(esp, esi);
    eax = 1;
    POP32(esp, ebx);
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E30B: ;
    PUSH32(esp, 0x30);
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    ecx = 0x2867B8;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E319u); RECOMP_ABI_CALL(0x000D51D0u, sub_000D51D0); /* call 0x000D51D0 */

loc_0011E319: ;
    POP32(esp, edi);
    POP32(esp, esi);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    POP32(esp, ebx);
    POP32(esp, ecx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E320: ;
    PUSH32(esp, 1);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E329u); RECOMP_ABI_CALL(0x00139520u, sub_00139520); /* call 0x00139520 */

loc_0011E329: ;
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E332u); RECOMP_ABI_CALL(0x000D54A0u, sub_000D54A0); /* call 0x000D54A0 */

loc_0011E332: ;
    ecx = MEM32(0x2867E8);
    PUSH32(esp, 3);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E340u); RECOMP_ABI_CALL(0x001184A0u, sub_001184A0); /* call 0x001184A0 */

loc_0011E340: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    ecx = esi;
    if (CMP_EQ(_fa, _fb)) goto loc_0011E35C; /* je: equal / zero */

loc_0011E346: ;
    eax = MEM32(eax + 0xA0);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E352u); RECOMP_ABI_CALL(0x00139140u, sub_00139140); /* call 0x00139140 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E352: ;
    POP32(esp, edi);
    POP32(esp, esi);
    eax = 1;
    POP32(esp, ebx);
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E35C: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E361u); RECOMP_ABI_CALL(0x001390F0u, sub_001390F0); /* call 0x001390F0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011E361: ;
    POP32(esp, edi);
    POP32(esp, esi);
    eax = 1;
    POP32(esp, ebx);
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0011E36B: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0xC2888755u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0xC2888755u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011E3EE; /* jne: not equal / not zero */

loc_0011E373: ;
    PUSH32(esp, 1);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E37Cu); RECOMP_ABI_CALL(0x00139580u, sub_00139580); /* call 0x00139580 */

loc_0011E37C: ;
    PUSH32(esp, 2);
    ecx = esi;
    ebx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E387u); RECOMP_ABI_CALL(0x00139520u, sub_00139520); /* call 0x00139520 */

loc_0011E387: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011E3EE; /* je: equal / zero */

loc_0011E38B: ;
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    ecx = eax;
    _cf = 0; /* xor clears CF */
    edi = 0; /* xor self */
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E396u); RECOMP_ABI_CALL(0x000D54A0u, sub_000D54A0); /* call 0x000D54A0 */

loc_0011E396: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xE18C643Eu) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xE18C643Eu (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_A(_fa, _fb)) goto loc_0011E3C2; /* ja: above (unsigned >) */

loc_0011E39D: ;
    if (CMP_EQ(_fa, _fb)) goto loc_0011E3BB; /* je: equal / zero */

loc_0011E39F: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x3E6F6C6C) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x3E6F6C6C (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011E3B4; /* je: equal / zero */

loc_0011E3A6: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xB4132F89u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xB4132F89u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011E3CE; /* jne: not equal / not zero */

loc_0011E3AD: ;
    edi = 4;
    goto loc_0011E3CE;

loc_0011E3B4: ;
    edi = 0x20000000;
    goto loc_0011E3CE;

loc_0011E3BB: ;
    edi = 1;
    goto loc_0011E3CE;

loc_0011E3C2: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xFC38C807u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xFC38C807u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011E3CE; /* jne: not equal / not zero */

loc_0011E3C9: ;
    edi = 2;

loc_0011E3CE: ;
    PUSH32(esp, 3);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E3D7u); RECOMP_ABI_CALL(0x00139490u, sub_00139490); /* call 0x00139490 */

loc_0011E3D7: ;
    _cf = (int)((LO8(eax)) != 0);
    SET_LO8(eax, (uint32_t)(0u - (uint32_t)(LO8(eax))));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* neg result */
    SET_LO8(eax, _cf ? 0xFFFFFFFF : 0); /* sbb self (CF extend) */ _fb = 0;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* sbb result */
    SET_LO8(eax, LO8(eax) + 1);
    _fa = (uint32_t)(LO8(eax)) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fb = (_fa == 0x80u); /* inc result/SF/OF; CF unchanged */
    MEM8(esp + 0xC) = LO8(eax);
    ecx = MEM32(esp + 0xC);
    PUSH32(esp, ecx);
    PUSH32(esp, edi);
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E3EEu); RECOMP_ABI_CALL(0x0011AC20u, sub_0011AC20); /* call 0x0011AC20 */

loc_0011E3EE: ;
    POP32(esp, edi);
    POP32(esp, esi);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    POP32(esp, ebx);
    POP32(esp, ecx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_0011E400
 * Original: 0x0011E400 - 0x0011E423 (35 bytes, 11 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011E400(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011E400: ;
    eax = MEM32(0x258D1C);
    PUSH32(esp, esi);
    PUSH32(esp, 9);
    PUSH32(esp, 0x236DA0);
    PUSH32(esp, eax);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E415u); RECOMP_ABI_CALL(0x001393B0u, sub_001393B0); /* call 0x001393B0 */

loc_0011E415: ;
    edx = MEM32(0x258D1C);
    ecx = esi;
    POP32(esp, esi);
    g_seh_ebp = ebp; sub_0011B500(); return; /* tail jmp 0x0011B500 */

}

/**
 * sub_0011E430
 * Original: 0x0011E430 - 0x0011E4C8 (152 bytes, 51 insns)
 * CC: cdecl, 3 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011E430(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011E430: ;
    _fa = (uint32_t)(MEM16(ecx + 0xC)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp MEM16(ecx + 0xC), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_G(_fas, _fbs)) goto loc_0011E43D; /* jg: greater (signed >) */

loc_0011E437: ;
    _cf = 0; /* logical op clears CF */
    eax = eax | 0xFFFFFFFFu;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 16; return; /* ret 12 */

loc_0011E43D: ;
    PUSH32(esp, ebx);
    PUSH32(esp, ebp);
    PUSH32(esp, esi);
    SET_LO16(esi, MEM16(ecx + 0xE));
    eax = SX16(LO16(esi));
    edx = eax;
    _fa = ((int64_t)(int32_t)(edx) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(edx) * (uint32_t)(0x38)));
    edx = (uint32_t)((int32_t)edx * (int32_t)0x38);
    PUSH32(esp, edi);
    edi = MEM32(ecx + 4);
    SET_LO16(edx, MEM16(edx + edi + 0x34));
    _cf = 0; /* logical op clears CF */
    ebp = ebp | 0xFFFFFFFFu;
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    _fa = (uint32_t)(LO16(edx)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp LO16(edx), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM16(ecx + 0xE) = LO16(edx);
    if (CMP_L(_fas, _fbs)) goto loc_0011E46C; /* jl: less (signed <) */

loc_0011E461: ;
    edx = SX16(LO16(edx));
    _fa = ((int64_t)(int32_t)(edx) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(edx) * (uint32_t)(0x38)));
    edx = (uint32_t)((int32_t)edx * (int32_t)0x38);
    MEM16(edx + edi + 0x36) = LO16(ebp);

loc_0011E46C: ;
    edi = MEM32(ecx + 4);
    edx = eax;
    _fa = ((int64_t)(int32_t)(edx) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(edx) * (uint32_t)(0x38)));
    edx = (uint32_t)((int32_t)edx * (int32_t)0x38);
    MEM16(edi + edx + 0x34) = LO16(ebp);
    edi = MEM32(esp + 0x1C);
    SET_LO16(ebx, MEM16(edi));
    _fa = (uint32_t)(LO16(ebx)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp LO16(ebx), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_GE(_fas, _fbs)) goto loc_0011E496; /* jge: greater or equal (signed >=) */

loc_0011E485: ;
    ebx = MEM32(ecx + 4);
    MEM16(ebx + edx + 0x36) = LO16(ebp);
    MEM16(edi) = LO16(esi);
    edi = MEM32(esp + 0x18);
    goto loc_0011E4AF;

loc_0011E496: ;
    ebp = MEM32(ecx + 4);
    ebx = SX16(LO16(ebx));
    _fa = ((int64_t)(int32_t)(ebx) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(ebx) * (uint32_t)(0x38)));
    ebx = (uint32_t)((int32_t)ebx * (int32_t)0x38);
    MEM16(ebx + ebp + 0x34) = LO16(esi);
    ebx = MEM32(ecx + 4);
    SET_LO16(ebp, MEM16(edi));
    MEM16(ebx + edx + 0x36) = LO16(ebp);

loc_0011E4AF: ;
    MEM16(edi) = LO16(esi);
    esi = MEM32(ecx + 4);
    edi = MEM32(esp + 0x14);
    MEM32(esi + edx + 0x30) = edi;
    MEM16(ecx + 0xC) = MEM16(ecx + 0xC) - 1;
    _fa = (uint32_t)(MEM16(ecx + 0xC)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fb = (_fa == 0x7FFFu); /* dec result/SF/OF; CF unchanged */
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebp);
    POP32(esp, ebx);
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((_fb != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 16; return; /* ret 12 */

}

/**
 * sub_0011E4D0
 * Original: 0x0011E4D0 - 0x0011E586 (182 bytes, 54 insns)
 * CC: cdecl, 3 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011E4D0(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_0011E4D0: ;
    edx = MEM32(ecx + 4);
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    SET_LO16(edi, MEM16(esp + 0x10));
    eax = SX16(LO16(edi));
    _fa = ((int64_t)(int32_t)(eax) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(eax) * (uint32_t)(0x38)));
    eax = (uint32_t)((int32_t)eax * (int32_t)0x38);
    SET_LO16(esi, MEM16(edx + eax + 0x36));
    _fa = (uint32_t)(LO16(esi)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp LO16(esi), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_L(_fas, _fbs)) goto loc_0011E4FB; /* jl: less (signed <) */

loc_0011E4EB: ;
    SET_LO16(ebx, MEM16(edx + eax + 0x34));
    esi = SX16(LO16(esi));
    _fa = ((int64_t)(int32_t)(esi) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(esi) * (uint32_t)(0x38)));
    esi = (uint32_t)((int32_t)esi * (int32_t)0x38);
    MEM16(esi + edx + 0x34) = LO16(ebx);

loc_0011E4FB: ;
    edx = MEM32(ecx + 4);
    SET_LO16(esi, MEM16(edx + eax + 0x34));
    _fa = (uint32_t)(LO16(esi)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp LO16(esi), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_L(_fas, _fbs)) goto loc_0011E518; /* jl: less (signed <) */

loc_0011E508: ;
    SET_LO16(ebx, MEM16(edx + eax + 0x36));
    esi = SX16(LO16(esi));
    _fa = ((int64_t)(int32_t)(esi) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(esi) * (uint32_t)(0x38)));
    esi = (uint32_t)((int32_t)esi * (int32_t)0x38);
    MEM16(esi + edx + 0x36) = LO16(ebx);

loc_0011E518: ;
    edx = MEM32(esp + 0x14);
    _fa = (uint32_t)(LO16(edi)) & 0xFFFFu; _fb = (uint32_t)(MEM16(edx)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp LO16(edi), MEM16(edx) (16-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011E52C; /* jne: not equal / not zero */

loc_0011E521: ;
    esi = MEM32(ecx + 4);
    SET_LO16(esi, MEM16(esi + eax + 0x34));
    MEM16(edx) = LO16(esi);

loc_0011E52C: ;
    edx = MEM32(esp + 0x18);
    _fa = (uint32_t)(LO16(edi)) & 0xFFFFu; _fb = (uint32_t)(MEM16(edx)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp LO16(edi), MEM16(edx) (16-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011E540; /* jne: not equal / not zero */

loc_0011E535: ;
    esi = MEM32(ecx + 4);
    SET_LO16(esi, MEM16(esi + eax + 0x36));
    MEM16(edx) = LO16(esi);

loc_0011E540: ;
    SET_LO16(edx, MEM16(ecx + 0xE));
    _fa = (uint32_t)(LO16(edx)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp LO16(edx), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_L(_fas, _fbs)) goto loc_0011E557; /* jl: less (signed <) */

loc_0011E549: ;
    esi = MEM32(ecx + 4);
    edx = SX16(LO16(edx));
    _fa = ((int64_t)(int32_t)(edx) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(edx) * (uint32_t)(0x38)));
    edx = (uint32_t)((int32_t)edx * (int32_t)0x38);
    MEM16(edx + esi + 0x36) = LO16(edi);

loc_0011E557: ;
    SET_LO16(esi, MEM16(ecx + 0xE));
    edx = MEM32(ecx + 4);
    MEM16(edx + eax + 0x34) = LO16(esi);
    edx = MEM32(ecx + 4);
    MEM16(edx + eax + 0x36) = 0xFFFF;
    edx = MEM32(ecx + 4);
    MEM32(edx + eax + 0x30) = 0;
    MEM16(ecx + 0xC) = MEM16(ecx + 0xC) + 1;
    _fa = (uint32_t)(MEM16(ecx + 0xC)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fb = (_fa == 0x8000u); /* inc result/SF/OF; CF unchanged */
    MEM16(ecx + 0xE) = LO16(edi);
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((_fb != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 16; return; /* ret 12 */

}

/**
 * sub_0011E590
 * Original: 0x0011E590 - 0x0011E8D9 (841 bytes, 225 insns)
 * Category: game_vtable
 * CC: thiscall, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011E590(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011E590: ;
    _fb = (uint32_t)(0x34) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x34));
    esp = esp - 0x34;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, ebx);
    ebx = MEM32(0x285910);
    PUSH32(esp, edi);
    edi = ecx;
    ecx = MEM32(esp + 0x40);
    eax = MEM32(edi + 0x18);
    PUSH32(esp, ecx);
    ecx = edi;
    MEM32(esp + 0xC) = eax;
    MEM32(esp + 0x1C) = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E5B4u); RECOMP_ABI_CALL(0x0011F100u, sub_0011F100); /* call 0x0011F100 */

loc_0011E5B4: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0x40) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_0011E8D1; /* je: equal / zero */

loc_0011E5C0: ;
    ecx = MEM32(edi + 0x10);
    eax = MEM32(ecx + 0x3C);
    edx = MEM32(edi + 0x130);
    MEM32(esp + 0x20) = eax;
    eax--;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(esp + 0x1C) = ecx;
    if (CMP_G(_fas, _fbs)) goto loc_0011E5DB; /* jg: greater (signed >) */

loc_0011E5D9: ;
    eax = edx;

loc_0011E5DB: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, ebp);
    MEM32(edi + 0x130) = eax;
    ebp = MEM32(ecx + 0x2C);
    if (CMP_EQ(_fa, _fb)) goto loc_0011E5F6; /* je: equal / zero */

loc_0011E5E9: ;
    /* nop */

loc_0011E5F0: ;
    eax--;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    ebp = MEM32(ebp + 0x28);
    if ((_fa != 0)) goto loc_0011E5F0; /* jne: not equal / not zero */

loc_0011E5F6: ;
    fp_push((double)SMEM32(esp + 0x44)); /* fild */
    MEM32(ecx + 0x30) = ebp;
    MEM32(esp + 0x14) = 0;
    MEMF(esp + 0x18) = (float)fp_top(); fp_pop(); /* fstp */
    fp_push(MEMF(0x225C20)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(esp + 0x18)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [esp + 0x18] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0011E8D0; /* jp: parity */

loc_0011E61E: ;
    PUSH32(esp, esi);
    goto loc_0011E630;

loc_0011E621: ;
    ebx = MEM32(esp + 0x20);
    goto loc_0011E630;

loc_0011E630: ;
    esi = MEM32(edi + 0x14);
    ecx = MEM32(esp + 0x4C);
    edx = esi + 0x9A;
    PUSH32(esp, edx);
    eax = esi + 0x98;
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    ecx = MEM32(esi + 0x40);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E64Eu); RECOMP_ABI_CALL(0x0011E430u, sub_0011E430); /* call 0x0011E430 */

loc_0011E64E: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_L(_fas, _fbs)) goto loc_0011E659; /* jl: less (signed <) */

loc_0011E652: ;
    MEM16(esi + 0x9C) = MEM16(esi + 0x9C) + 1;
    _fa = (uint32_t)(MEM16(esi + 0x9C)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fb = (_fa == 0x8000u); /* inc result/SF/OF; CF unchanged */

loc_0011E659: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xFFFFFFFFu) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xFFFFFFFFu (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011E8CF; /* je: equal / zero */

loc_0011E662: ;
    edx = MEM32(ebx + 4);
    ecx = MEM32(ebx + 0x10);
    esi = eax;
    _fa = ((int64_t)(int32_t)(eax) * (int64_t)(int32_t)(0x34) != (int64_t)(int32_t)((uint32_t)(eax) * (uint32_t)(0x34)));
    eax = (uint32_t)((int32_t)eax * (int32_t)0x34);
    _fa = ((int64_t)(int32_t)(esi) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(esi) * (uint32_t)(0x38)));
    esi = (uint32_t)((int32_t)esi * (int32_t)0x38);
    _fb = (uint32_t)(edx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(edx)) >> 32) & 1);
    esi = esi + edx;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    edx = MEM32(edi + 0x18);
    _fb = (uint32_t)(ecx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(ecx)) >> 32) & 1);
    eax = eax + ecx;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx = 0x278A58;
    ebx = eax;
    MEM32(esp + 0x48) = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E687u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_0011E687: ;
    eax = MEM32(esp + 0x48);
    fp_top() = RECOMP_FP_PC(fp_top() + fp_top()); /* fadd st(0), st(0) */
    ecx = 0x278A58;
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(0x225C28)); /* fsub dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0xD0)); /* fmul dword ptr [eax + 0xd0] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(eax + 0xCC)); /* fadd dword ptr [eax + 0xcc] */
    eax = MEM32(edi + 0x18);
    MEM32(esp + 0x48) = eax;
    MEMF(esp + 0x14) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E6B4u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_0011E6B4: ;
    eax = MEM32(esp + 0x48);
    fp_top() = RECOMP_FP_PC(fp_top() + fp_top()); /* fadd st(0), st(0) */
    edx = MEM32(esp + 0x14);
    PUSH32(esp, 0x3F800000);
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(0x225C28)); /* fsub dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0xD8)); /* fmul dword ptr [eax + 0xd8] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(eax + 0xD4)); /* fadd dword ptr [eax + 0xd4] */
    MEMF(esp + 0x4C) = (float)fp_top(); fp_pop(); /* fstp */
    ecx = MEM32(esp + 0x4C);
    PUSH32(esp, ecx);
    PUSH32(esp, edx);
    ecx = esp + 0x38;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E6E8u); RECOMP_ABI_CALL(0x0010EF50u, sub_0010EF50); /* call 0x0010EF50 */

loc_0011E6E8: ;
    eax = MEM32(edi + 0x18);
    _fa = (uint32_t)(MEM32(eax + 0xB8)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x10000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(eax + 0xB8), 0x10000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011E711; /* je: equal / zero */

loc_0011E6F7: ;
    ecx = MEM32(esp + 0x2C);
    edx = MEM32(esp + 0x30);
    eax = MEM32(esp + 0x34);
    MEM32(esp + 0x38) = ecx;
    MEM32(esp + 0x3C) = edx;
    MEM32(esp + 0x40) = eax;
    goto loc_0011E722;

loc_0011E711: ;
    ecx = ebp + 0x18;
    PUSH32(esp, ecx);
    edx = esp + 0x30;
    ecx = esp + 0x3C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E722u); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_0011E722: ;
    ecx = 0x278A58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E72Cu); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_0011E72C: ;
    MEMF(esp + 0x14) = (float)fp_top(); fp_pop(); /* fstp */
    eax = 0x3F800000;
    MEM32(esi) = eax;
    MEM32(esi + 4) = eax;
    MEM32(esi + 8) = eax;
    MEM32(esi + 0xC) = eax;
    edx = MEM32(ebp + 0xC);
    MEM32(esi + 0x10) = edx;
    eax = MEM32(ebp + 0x10);
    MEM32(esi + 0x14) = eax;
    ecx = MEM32(ebp + 0x14);
    MEM32(esi + 0x18) = ecx;
    edx = MEM32(edi + 0x18);
    ecx = 0x278A58;
    MEM32(esp + 0x48) = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E763u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_0011E763: ;
    eax = MEM32(esp + 0x48);
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0xC8)); /* fmul dword ptr [eax + 0xc8] */
    PUSH32(esp, ecx);
    edx = esp + 0x3C;
    ecx = esi + 0x1C;
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0xC4)); /* fmul dword ptr [eax + 0xc4] */
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E789u); RECOMP_ABI_CALL(0x000D4A10u, sub_000D4A10); /* call 0x000D4A10 */

loc_0011E789: ;
    eax = MEM32(esp + 0x10);
    ecx = MEM32(eax + 0xEC);
    edx = MEM32(edi + 0x10);
    edx = MEM32(edx + 4);
    PUSH32(esp, ecx);
    _fb = (uint32_t)(0xD4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0xD4)) >> 32) & 1);
    edx = edx + 0xD4;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx = esi + 0x1C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E7A8u); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */

loc_0011E7A8: ;
    eax = MEM32(esp + 0x10);
    ecx = MEM32(eax + 0xEC);
    PUSH32(esp, ecx);
    edx = ebp;
    ecx = esi + 0x1C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E7BDu); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */

loc_0011E7BD: ;
    edx = MEM32(edi + 0x18);
    ecx = 0x278A58;
    MEM32(esp + 0x48) = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E7CEu); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_0011E7CE: ;
    eax = MEM32(esp + 0x48);
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0xE8)); /* fmul dword ptr [eax + 0xe8] */
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0xE4)); /* fmul dword ptr [eax + 0xe4] */
    MEMF(esi + 0x28) = (float)fp_top(); /* fst */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x236E0C)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x236e0c] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0011E7FB; /* jp: parity */

loc_0011E7F4: ;
    MEM32(esi + 0x28) = 0x358637BD;

loc_0011E7FB: ;
    eax = MEM32(esp + 0x14);
    MEM32(esi + 0x2C) = 0;
    esi = MEM32(esp + 0x10);
    PUSH32(esp, eax);
    ecx = esi + 0x138;
    PUSH32(esp, ecx);
    edx = esi + 0x128;
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E81Fu); RECOMP_ABI_CALL(0x000D5B00u, sub_000D5B00); /* call 0x000D5B00 */

loc_0011E81F: ;
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ebp) + (uint64_t)(0x18)) >> 32) & 1);
    ebp = ebp + 0x18;
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, ebp);
    edx = ebx;
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E82Cu); RECOMP_ABI_CALL(0x000D5A00u, sub_000D5A00); /* call 0x000D5A00 */

loc_0011E82C: ;
    edx = MEM32(esp + 0x14);
    PUSH32(esp, edx);
    eax = esi + 0x158;
    PUSH32(esp, eax);
    edx = esi + 0x148;
    ecx = ebx + 0x10;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E846u); RECOMP_ABI_CALL(0x000D5B00u, sub_000D5B00); /* call 0x000D5B00 */

loc_0011E846: ;
    fp_push(MEMF(esp + 0x14)); /* fld float */
    ecx = MEM32(0x278BEC);
    MEM32(ebx + 0x20) = ecx;
    edx = MEM32(0x278BF0);
    MEM32(ebx + 0x24) = edx;
    eax = MEM32(0x278BF4);
    MEM32(ebx + 0x28) = eax;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0x118)); /* fmul dword ptr [esi + 0x118] */
    eax = MEM32(esp + 0x24);
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0x114)); /* fmul dword ptr [esi + 0x114] */
    MEMF(ebx + 0x2C) = (float)fp_top(); fp_pop(); /* fstp */
    ecx = MEM32(eax + 0x30);
    ebp = MEM32(ecx + 0x28);
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebp, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(eax + 0x30) = ebp;
    if (CMP_NE(_fa, _fb)) goto loc_0011E890; /* jne: not equal / not zero */

loc_0011E88A: ;
    ebp = MEM32(eax + 0x2C);
    MEM32(eax + 0x30) = ebp;

loc_0011E890: ;
    MEM32(edi + 0x130) = MEM32(edi + 0x130) + 1;
    _fa = (uint32_t)(MEM32(edi + 0x130)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    edx = MEM32(esp + 0x28);
    _fa = (uint32_t)(MEM32(edi + 0x130)) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(edi + 0x130), edx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011E8B2; /* jne: not equal / not zero */

loc_0011E8A2: ;
    MEM32(edi + 0x130) = 0;
    ebp = MEM32(eax + 0x2C);
    MEM32(eax + 0x30) = ebp;

loc_0011E8B2: ;
    fp_push(MEMF(esp + 0x18)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(0x225C28)); /* fadd dword ptr [0x225c28] */
    MEMF(esp + 0x18) = (float)fp_top(); /* fst */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(esp + 0x1C)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [esp + 0x1c] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if ((!RECOMP_PARITY8((_fa) & (_fb)))) goto loc_0011E621; /* jnp: not parity */

loc_0011E8CF: ;
    POP32(esp, esi);

loc_0011E8D0: ;
    POP32(esp, ebp);

loc_0011E8D1: ;
    POP32(esp, edi);
    POP32(esp, ebx);
    _fb = (uint32_t)(0x34) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x34)) >> 32) & 1);
    esp = esp + 0x34;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011E8E0
 * Original: 0x0011E8E0 - 0x0011EDBE (1246 bytes, 347 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011E8E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011E8E0: ;
    _fb = (uint32_t)(0x74) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x74));
    esp = esp - 0x74;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    eax = MEM32(0x285910);
    PUSH32(esp, ebx);
    ebx = ecx;
    ecx = MEM32(ebx + 0x38);
    MEM32(esp + 0x30) = eax;
    eax = MEM32(ecx + 0x28);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, ebp);
    ebp = MEM32(ebx + 0x18);
    MEM32(esp + 0x10) = ebx;
    MEM32(esp + 0x1C) = ebp;
    if (CMP_EQ(_fa, _fb)) goto loc_0011EDB6; /* je: equal / zero */

loc_0011E909: ;
    edx = MEM32(eax + 0x18);
    eax = MEM32(edx + 0x14);
    fp_push(MEMF(eax + 0x50)); /* fld float */
    PUSH32(esp, esi);
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebp + 0xF0)); /* fmul dword ptr [ebp + 0xf0] */
    PUSH32(esp, edi);
    edi = MEM32(ebx + 0x14);
    ecx = ZX8(MEM8(edi + 0x9F));
    SET_LO16(esi, MEM16(edi + 0x98));
    MEMF(esp + 0x14) = (float)fp_top(); fp_pop(); /* fstp */
    _fa = (uint32_t)(LO16(esi)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp LO16(esi), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0x38) = ecx;
    MEM32(esp + 0x20) = 0xFFFFFFFFu;
    MEM8(esp + 0x13) = 0;
    if (CMP_L(_fas, _fbs)) goto loc_0011ECC1; /* jl: less (signed <) */

loc_0011E949: ;
    fp_push((double)SMEM32(ebp + 0xBC)); /* fild */
    PUSH32(esp, ecx);
    fp_top() = RECOMP_FP_PC(fp_top() / (double)SMEM32(esp + 0x3C)); /* fidiv dword ptr [esp + 0x3c] */
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E95Cu); RECOMP_ABI_CALL(0x000D41C0u, sub_000D41C0); /* call 0x000D41C0 */

loc_0011E95C: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E961u); RECOMP_ABI_CALL(0x00139AF0u, sub_00139AF0); /* call 0x00139AF0 */

loc_0011E961: ;
    MEM32(esp + 0x40) = eax;
    MEM32(esp + 0x28) = eax;
    eax = esi;
    ebp = 0xFFFFFFE8u;
    goto loc_0011E976;

loc_0011E972: ;
    eax = MEM32(esp + 0x34);

loc_0011E976: ;
    ecx = MEM32(esp + 0x3C);
    ebx = MEM32(ecx + 4);
    edx = eax;
    eax = SX16(LO16(eax));
    esi = eax;
    _fa = ((int64_t)(int32_t)(eax) * (int64_t)(int32_t)(0x34) != (int64_t)(int32_t)((uint32_t)(eax) * (uint32_t)(0x34)));
    eax = (uint32_t)((int32_t)eax * (int32_t)0x34);
    _fa = ((int64_t)(int32_t)(esi) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(esi) * (uint32_t)(0x38)));
    esi = (uint32_t)((int32_t)esi * (int32_t)0x38);
    fp_push(MEMF(esi + ebx + 0x2C)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(esi + ebx + 0x28)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [esi + ebx + 0x28] */
    _fb = (uint32_t)(ebx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(ebx)) >> 32) & 1);
    esi = esi + ebx;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ebx = MEM32(ecx + 0x10);
    _cf = 0; /* xor clears CF */
    ecx = 0; /* xor self */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    SET_LO16(ecx, MEM16(esi + 0x34));
    _fb = (uint32_t)(ebx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(ebx)) >> 32) & 1);
    eax = eax + ebx;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ebx = eax;
    MEM32(esp + 0x30) = edx;
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    eax = MEM32(esp + 0x18);
    MEM32(esp + 0x34) = ecx;
    if (TEST_NZ(_fa, _fb)) goto loc_0011E9DA; /* jne: not equal / not zero */

loc_0011E9B4: ;
    esi = MEM32(eax + 0x14);
    ecx = esi + 0x9A;
    PUSH32(esp, ecx);
    ecx = MEM32(esi + 0x40);
    eax = esi + 0x98;
    PUSH32(esp, eax);
    PUSH32(esp, edx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011E9CEu); RECOMP_ABI_CALL(0x0011E4D0u, sub_0011E4D0); /* call 0x0011E4D0 */

loc_0011E9CE: ;
    MEM16(esi + 0x9C) = MEM16(esi + 0x9C) - 1;
    _fa = (uint32_t)(MEM16(esi + 0x9C)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fb = (_fa == 0x7FFFu); /* dec result/SF/OF; CF unchanged */
    goto loc_0011EC3A;

loc_0011E9DA: ;
    fp_push(MEMF(esi + 0x2C)); /* fld float */
    ecx = MEM32(eax + 0x110);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    fp_top() = RECOMP_FP_PC(fp_top() / MEMF(esi + 0x28)); /* fdiv dword ptr [esi + 0x28] */
    MEMF(esp + 0x1C) = (float)fp_top(); fp_pop(); /* fstp */
    if (CMP_EQ(_fa, _fb)) goto loc_0011EA05; /* je: equal / zero */

loc_0011E9EE: ;
    edx = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 0);
    eax = esi + 0x10;
    PUSH32(esp, eax);
    eax = esi + 0x1C;
    PUSH32(esp, eax);
    eax = MEM32(esp + 0x94);
    PUSH32(esp, eax);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0xC); PUSH32(esp, 0x0011EA05u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011EA02u); } /* indirect call */
    }

loc_0011EA05: ;
    edx = MEM32(esp + 0x88);
    PUSH32(esp, edx);
    ecx = esi + 0x10;
    edx = esi + 0x1C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EA18u); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */

loc_0011EA18: ;
    eax = MEM32(esp + 0x24);
    ecx = MEM32(eax + 0x108);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0x2C) = 0x3F800000;
    if (CMP_EQ(_fa, _fb)) goto loc_0011EA49; /* je: equal / zero */

loc_0011EA2E: ;
    edx = MEM32(esp + 0x1C);
    PUSH32(esp, 1);
    ecx = esp + 0x30;
    PUSH32(esp, ecx);
    PUSH32(esp, edx);
    ecx = eax + 0x104;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EA45u); RECOMP_ABI_CALL(0x000CE130u, sub_000CE130); /* call 0x000CE130 */

loc_0011EA45: ;
    eax = MEM32(esp + 0x24);

loc_0011EA49: ;
    fp_push(MEMF(esp + 0x2C)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebx + 0x2C)); /* fmul dword ptr [ebx + 0x2c] */
    MEMF(ebx + 0x30) = (float)fp_top(); fp_pop(); /* fstp */
    ecx = MEM32(eax + 0x16C);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011EA73; /* je: equal / zero */

loc_0011EA5D: ;
    edx = MEM32(esp + 0x1C);
    PUSH32(esp, 1);
    ecx = ebx + 0x20;
    PUSH32(esp, ecx);
    PUSH32(esp, edx);
    ecx = eax + 0x168;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EA73u); RECOMP_ABI_CALL(0x000CDB80u, sub_000CDB80); /* call 0x000CDB80 */

loc_0011EA73: ;
    eax = ebx + 0x10;
    PUSH32(esp, eax);
    edx = ebx;
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EA80u); RECOMP_ABI_CALL(0x000D5A00u, sub_000D5A00); /* call 0x000D5A00 */

loc_0011EA80: ;
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EA87u); RECOMP_ABI_CALL(0x000D5CC0u, sub_000D5CC0); /* call 0x000D5CC0 */

loc_0011EA87: ;
    ebx = MEM32(esp + 0x24);
    eax = MEM32(ebx + 0x100);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011EAA8; /* je: equal / zero */

loc_0011EA95: ;
    ecx = MEM32(esp + 0x1C);
    PUSH32(esp, 1);
    PUSH32(esp, esi);
    PUSH32(esp, ecx);
    ecx = ebx + 0xFC;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EAA8u); RECOMP_ABI_CALL(0x000CDB80u, sub_000CDB80); /* call 0x000CDB80 */

loc_0011EAA8: ;
    eax = MEM32(ebx + 0xF8);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011EAC8; /* je: equal / zero */

loc_0011EAB2: ;
    eax = MEM32(esp + 0x1C);
    PUSH32(esp, 1);
    edx = esi + 0xC;
    PUSH32(esp, edx);
    PUSH32(esp, eax);
    ecx = ebx + 0xF4;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EAC8u); RECOMP_ABI_CALL(0x000CE130u, sub_000CE130); /* call 0x000CE130 */

loc_0011EAC8: ;
    fp_push(MEMF(esi + 0xC)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C28)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c28] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0011EADD; /* jp: parity */

loc_0011EAD8: ;
    MEM8(esp + 0x13) = 1;

loc_0011EADD: ;
    fp_push(MEMF(esp + 0x88)); /* fld float */
    eax = MEM32(esp + 0x28);
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esi + 0x2C)); /* fadd dword ptr [esi + 0x2c] */
    ecx = MEM32(esp + 0x40);
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    MEMF(esi + 0x2C) = (float)fp_top(); fp_pop(); /* fstp */
    MEM32(esp + 0x28) = eax;
    if (CMP_LE(_fas, _fbs)) goto loc_0011EBB8; /* jle: less or equal (signed <=) */

loc_0011EAFF: ;
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebp, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_L(_fas, _fbs)) goto loc_0011EB5B; /* jl: less (signed <) */

loc_0011EB03: ;
    ecx = esp + 0x44;
    PUSH32(esp, ecx);
    ecx = MEM32(edi + 0x90);
    _fb = (uint32_t)(ebp) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(ebp)) >> 32) & 1);
    ecx = ecx + ebp;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    edx = esp + 0x54;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EB19u); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_0011EB19: ;
    ecx = MEM32(edi + 0x90);
    PUSH32(esp, 0x3F000000);
    _fb = (uint32_t)(ebp) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(ebp)) >> 32) & 1);
    ecx = ecx + ebp;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EB2Bu); RECOMP_ABI_CALL(0x000D4A90u, sub_000D4A90); /* call 0x000D4A90 */

loc_0011EB2B: ;
    edx = esp + 0x44;
    PUSH32(esp, edx);
    edx = esp + 0x54;
    ecx = esp + 0x78;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EB3Du); RECOMP_ABI_CALL(0x000D4820u, sub_000D4820); /* call 0x000D4820 */

loc_0011EB3D: ;
    ebx = MEM32(edi + 0x90);
    ecx = esp + 0x74;
    _fb = (uint32_t)(ebp) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ebx) + (uint64_t)(ebp)) >> 32) & 1);
    ebx = ebx + ebp;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EB4Eu); RECOMP_ABI_CALL(0x000D4E40u, sub_000D4E40); /* call 0x000D4E40 */

loc_0011EB4E: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(0x225C3C)); /* fmul dword ptr [0x225c3c] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esp + 0x14)); /* fadd dword ptr [esp + 0x14] */
    MEMF(ebx + 0xC) = (float)fp_top(); fp_pop(); /* fstp */

loc_0011EB5B: ;
    ecx = MEM32(esp + 0x20);
    SET_LO16(edx, MEM16(esp + 0x30));
    ecx++;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    MEM32(esp + 0x20) = ecx;
    ecx = MEM32(edi + 0x90);
    MEM16(ecx + ebp + 0x28) = LO16(edx);
    ecx = MEM32(edi + 0x90);
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ebp) + (uint64_t)(0x18)) >> 32) & 1);
    ebp = ebp + 0x18;
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    MEM16(ecx + ebp + 0x14) = LO16(eax);
    MEM32(esp + 0x28) = eax;
    MEM32(esp + 0x50) = 0x47800000;
    MEM32(esp + 0x54) = 0x47800000;
    MEM32(esp + 0x58) = 0x47800000;
    MEM32(esp + 0x44) = 0xC7800000u;
    MEM32(esp + 0x48) = 0xC7800000u;
    MEM32(esp + 0x4C) = 0xC7800000u;

loc_0011EBB8: ;
    edx = MEM32(edi + 0x90);
    SET_LO16(eax, MEM16(esp + 0x30));
    MEM16(edx + ebp + 0x12) = LO16(eax);
    ecx = MEM32(edi + 0x90);
    MEM16(ecx + ebp + 0x14) = MEM16(ecx + ebp + 0x14) + 1;
    _fa = (uint32_t)(MEM16(ecx + ebp + 0x14)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fb = (_fa == 0x8000u); /* inc result/SF/OF; CF unchanged */
    fp_push(MEMF(esi + 0x18)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(esp + 0x14)); /* fsub dword ptr [esp + 0x14] */
    eax = ecx + ebp + 0x14;
    fp_push(MEMF(esi + 0x14)); /* fld float */
    eax = esi + 0x10;
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(esp + 0x14)); /* fsub dword ptr [esp + 0x14] */
    edx = esp + 0x5C;
    fp_push(MEMF(eax)); /* fld float */
    PUSH32(esp, edx);
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(esp + 0x18)); /* fsub dword ptr [esp + 0x18] */
    edx = esp + 0x54;
    ecx = edx;
    MEMF(esp + 0x60) = (float)fp_top(); fp_pop(); /* fstp */
    MEMF(esp + 0x64) = (float)fp_top(); fp_pop(); /* fstp */
    MEMF(esp + 0x68) = (float)fp_top(); fp_pop(); /* fstp */
    fp_push(MEMF(esp + 0x18)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esi + 0x18)); /* fadd dword ptr [esi + 0x18] */
    fp_push(MEMF(esp + 0x18)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esi + 0x14)); /* fadd dword ptr [esi + 0x14] */
    fp_push(MEMF(esp + 0x18)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(eax)); /* fadd dword ptr [eax] */
    MEMF(esp + 0x6C) = (float)fp_top(); fp_pop(); /* fstp */
    MEMF(esp + 0x70) = (float)fp_top(); fp_pop(); /* fstp */
    MEMF(esp + 0x74) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EC2Au); RECOMP_ABI_CALL(0x000D50D0u, sub_000D50D0); /* call 0x000D50D0 */

loc_0011EC2A: ;
    eax = esp + 0x68;
    edx = esp + 0x44;
    PUSH32(esp, eax);
    ecx = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EC3Au); RECOMP_ABI_CALL(0x000D5120u, sub_000D5120); /* call 0x000D5120 */

loc_0011EC3A: ;
    _fa = (uint32_t)(MEM16(esp + 0x34)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp MEM16(esp + 0x34), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_GE(_fas, _fbs)) goto loc_0011E972; /* jge: greater or equal (signed >=) */

loc_0011EC46: ;
    eax = MEM32(esp + 0x20);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_L(_fas, _fbs)) goto loc_0011ECB3; /* jl: less (signed <) */

loc_0011EC4E: ;
    ecx = MEM32(edi + 0x90);
    esi = eax + eax * 2;
    if (((3) & 31u)) _cf = (int)(((uint32_t)(esi) >> ((32 - (((3) & 31u))) & 31u)) & 1u);
    esi = (uint32_t)(esi) << ((3) & 31u);
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    _fb = (uint32_t)(esi) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(esi)) >> 32) & 1);
    ecx = ecx + esi;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(MEM16(ecx + 0x14)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp MEM16(ecx + 0x14), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_0011ECB3; /* jle: less or equal (signed <=) */

loc_0011EC63: ;
    edx = esp + 0x44;
    PUSH32(esp, edx);
    edx = esp + 0x54;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EC71u); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_0011EC71: ;
    ecx = MEM32(edi + 0x90);
    PUSH32(esp, 0x3F000000);
    _fb = (uint32_t)(esi) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(esi)) >> 32) & 1);
    ecx = ecx + esi;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EC83u); RECOMP_ABI_CALL(0x000D4A90u, sub_000D4A90); /* call 0x000D4A90 */

loc_0011EC83: ;
    eax = esp + 0x44;
    PUSH32(esp, eax);
    edx = esp + 0x54;
    ecx = esp + 0x78;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EC95u); RECOMP_ABI_CALL(0x000D4820u, sub_000D4820); /* call 0x000D4820 */

loc_0011EC95: ;
    ebx = MEM32(edi + 0x90);
    ecx = esp + 0x74;
    _fb = (uint32_t)(esi) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ebx) + (uint64_t)(esi)) >> 32) & 1);
    ebx = ebx + esi;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011ECA6u); RECOMP_ABI_CALL(0x000D4E40u, sub_000D4E40); /* call 0x000D4E40 */

loc_0011ECA6: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(0x225C3C)); /* fmul dword ptr [0x225c3c] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esp + 0x14)); /* fadd dword ptr [esp + 0x14] */
    MEMF(ebx + 0xC) = (float)fp_top(); fp_pop(); /* fstp */

loc_0011ECB3: ;
    eax = MEM32(esp + 0x18);
    _cf = 0; /* logical op clears CF */
    MEM32(eax + 0x4C) = MEM32(eax + 0x4C) | 4;
    _fa = (uint32_t)(MEM32(eax + 0x4C)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    ecx = MEM32(esp + 0x38);
    ebx = eax;

loc_0011ECC1: ;
    esi = MEM32(esp + 0x20);
    esi++;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_0011ECF2; /* jge: greater or equal (signed >=) */

loc_0011ECCA: ;
    eax = esi + esi * 2;
    if (((3) & 31u)) _cf = (int)(((uint32_t)(eax) >> ((32 - (((3) & 31u))) & 31u)) & 1u);
    eax = (uint32_t)(eax) << ((3) & 31u);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    _fb = (uint32_t)(esi) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(ecx) < (uint32_t)(esi));
    ecx = ecx - esi;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    _cf = 0; /* xor clears CF */
    ebp = 0; /* xor self */
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */

loc_0011ECD4: ;
    edx = MEM32(edi + 0x90);
    MEM16(eax + edx + 0x14) = LO16(ebp);
    edx = MEM32(edi + 0x90);
    MEM16(eax + edx + 0x10) = 0xFFFF;
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0x18)) >> 32) & 1);
    eax = eax + 0x18;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx--;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    if ((_fa != 0)) goto loc_0011ECD4; /* jne: not equal / not zero */

loc_0011ECF2: ;
    eax = MEM32(ebx + 0x18);
    _fa = (uint32_t)(MEM32(eax + 0xB8)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x10000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(eax + 0xB8), 0x10000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011EDA7; /* jne: not equal / not zero */

loc_0011ED05: ;
    _fa = (uint32_t)(MEM8(ebx + 0x4C)) & 0xFFu; _fb = (uint32_t)(0x10) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(ebx + 0x4C), 0x10 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011ED1D; /* je: equal / zero */

loc_0011ED0B: ;
    edx = ebx + 0x70;
    ecx = ebx + 0xB0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011ED19u); RECOMP_ABI_CALL(0x000D69B0u, sub_000D69B0); /* call 0x000D69B0 */

loc_0011ED19: ;
    _cf = 0; /* logical op clears CF */
    MEM32(ebx + 0x4C) = MEM32(ebx + 0x4C) & 0xFFFFFFEFu;
    _fa = (uint32_t)(MEM32(ebx + 0x4C)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */

loc_0011ED1D: ;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    ebp = ebx + 0xB0;
    if (CMP_LE(_fas, _fbs)) goto loc_0011EDA7; /* jle: less or equal (signed <=) */

loc_0011ED2B: ;
    _cf = 0; /* xor clears CF */
    ebx = 0; /* xor self */
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    MEM32(esp + 0x38) = esi;

loc_0011ED31: ;
    fp_push(MEMF(ebp + 8)); /* fld float */
    esi = MEM32(edi + 0x90);
    fp_push(MEMF(ebp + 4)); /* fld float */
    PUSH32(esp, ecx);
    fp_push(MEMF(ebp)); /* fld float */
    _fb = (uint32_t)(ebx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(ebx)) >> 32) & 1);
    esi = esi + ebx;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    { double _t = fp_top(); fp_push(_t); } /* fld st(0) */
    fp_top() = RECOMP_FP_PC(fp_top() * fp_st1()); /* fmul st(1) */
    { double _t = g_fp_stack[(g_fp_top + 2) & 7]; fp_push(_t); } /* fld st(2) */
    fp_top() = RECOMP_FP_PC(fp_top() * g_fp_stack[(g_fp_top + 3) & 7]); /* fmul st(3) */
    fp_st1() = RECOMP_FP_PC(fp_st1() + fp_top()); fp_pop(); /* faddp st(1) */
    { double _t = g_fp_stack[(g_fp_top + 3) & 7]; fp_push(_t); } /* fld st(3) */
    fp_top() = RECOMP_FP_PC(fp_top() * g_fp_stack[(g_fp_top + 4) & 7]); /* fmul st(4) */
    fp_st1() = RECOMP_FP_PC(fp_st1() + fp_top()); fp_pop(); /* faddp st(1) */
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    fp_pop(); /* fstp st(0) */
    fp_pop(); /* fstp st(0) */
    fp_pop(); /* fstp st(0) */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011ED61u); RECOMP_ABI_CALL(0x000D4160u, sub_000D4160); /* call 0x000D4160 */

loc_0011ED61: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0xC)); /* fmul dword ptr [esi + 0xc] */
    PUSH32(esp, ebp);
    edx = esi;
    ecx = esp + 0x78;
    MEMF(esp + 0x84) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011ED77u); RECOMP_ABI_CALL(0x000D68C0u, sub_000D68C0); /* call 0x000D68C0 */

loc_0011ED77: ;
    eax = MEM32(esp + 0x7C);
    ecx = MEM32(esp + 0x74);
    edx = MEM32(esp + 0x78);
    MEM32(esi + 8) = eax;
    eax = MEM32(esp + 0x38);
    MEM32(esi) = ecx;
    ecx = MEM32(esp + 0x80);
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ebx) + (uint64_t)(0x18)) >> 32) & 1);
    ebx = ebx + 0x18;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    eax--;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    MEM32(esi + 4) = edx;
    MEM32(esi + 0xC) = ecx;
    MEM32(esp + 0x38) = eax;
    if ((_fa != 0)) goto loc_0011ED31; /* jne: not equal / not zero */

loc_0011EDA3: ;
    ebx = MEM32(esp + 0x18);

loc_0011EDA7: ;
    edx = MEM32(ebx + 0x14);
    SET_LO8(eax, MEM8(esp + 0x13));
    POP32(esp, edi);
    MEM8(edx + 0x9E) = LO8(eax);
    POP32(esp, esi);

loc_0011EDB6: ;
    POP32(esp, ebp);
    POP32(esp, ebx);
    _fb = (uint32_t)(0x74) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x74)) >> 32) & 1);
    esp = esp + 0x74;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011EDC0
 * Original: 0x0011EDC0 - 0x0011EE6D (173 bytes, 45 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011EDC0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011EDC0: ;
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    esi = ecx;
    PUSH32(esp, edi);
    _cf = 0; /* xor clears CF */
    ebx = 0; /* xor self */
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    edi = esi + 0x20;
    ecx = edi;
    MEM32(esi) = 0x236E24;
    MEM32(esi + 0x10) = ebx;
    MEM32(esi + 0x14) = ebx;
    MEM32(esi + 0x18) = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EDE0u); RECOMP_ABI_CALL(0x000E2300u, sub_000E2300); /* call 0x000E2300 */

loc_0011EDE0: ;
    ecx = edi;
    MEM32(esi + 0x110) = ebx;
    MEM32(esi + 0x114) = ebx;
    MEM32(esi + 0x118) = ebx;
    MEM32(esi + 0x120) = 0x3F800000;
    MEM32(esi + 0x124) = ebx;
    MEM32(esi + 0x128) = ebx;
    MEM8(esi + 0x12C) = LO8(ebx);
    MEM8(esi + 0x12D) = LO8(ebx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EE1Bu); RECOMP_ABI_CALL(0x000E2630u, sub_000E2630); /* call 0x000E2630 */

loc_0011EE1B: ;
    eax = MEM32(0x2509CC);
    MEM32(esi + 0x60) = eax;
    ecx = MEM32(0x2509D0);
    MEM32(esi + 0x64) = ecx;
    edx = MEM32(0x2509D4);
    MEM32(esi + 0x68) = edx;
    eax = MEM32(0x2509D8);
    PUSH32(esp, 2);
    ecx = edi;
    MEM32(esi + 0x6C) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EE46u); RECOMP_ABI_CALL(0x000E27D0u, sub_000E27D0); /* call 0x000E27D0 */

loc_0011EE46: ;
    _cf = 0; /* logical op clears CF */
    MEM32(edi + 0x2C) = MEM32(edi + 0x2C) | 0x10000;
    _fa = (uint32_t)(MEM32(edi + 0x2C)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    ecx = MEM32(0x286768);
    edx = MEM32(ecx + 0x3050);
    eax = MEM32(edx);
    ecx = MEM32(eax + 0x28);
    edx = MEM32(ecx + 0x18);
    POP32(esp, edi);
    MEM32(esi + 0xFC) = edx;
    eax = esi;
    POP32(esp, esi);
    POP32(esp, ebx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_0011EE70
 * Original: 0x0011EE70 - 0x0011EE82 (18 bytes, 5 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011EE70(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_0011EE70: ;
    ecx = MEM32(esp + 4);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0x501C9BF4) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0x501C9BF4 (32-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_0011EE90
 * Original: 0x0011EE90 - 0x0011EE96 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011EE90(void)
{
    int _cf = 0; /* carry flag */

loc_0011EE90: ;
    eax = 0x501C9BF4;
    esp += 4; return; /* ret */

}

/**
 * sub_0011EEA0
 * Original: 0x0011EEA0 - 0x0011EEBB (27 bytes, 6 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011EEA0(void)
{
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_0011EEA0: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    MEM8(ecx + 0x12D) = LO8(eax);
    MEM8(ecx + 0x12C) = LO8(eax);
    MEM32(ecx + 0x114) = eax;
    MEM32(ecx + 0x118) = eax;
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_0011EEC0
 * Original: 0x0011EEC0 - 0x0011EF9A (218 bytes, 63 insns)
 * Category: game_vtable
 * CC: thiscall, 2 params, returns float_sse
 * Frame: fpo_leaf
 */
void sub_0011EEC0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011EEC0: ;
    PUSH32(esp, esi);
    esi = ecx;
    PUSH32(esp, edi);
    edi = esi + 0x20;
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EECEu); RECOMP_ABI_CALL(0x000E2630u, sub_000E2630); /* call 0x000E2630 */

loc_0011EECE: ;
    eax = MEM32(0x2509CC);
    MEM32(esi + 0x60) = eax;
    ecx = MEM32(0x2509D0);
    MEM32(esi + 0x64) = ecx;
    edx = MEM32(0x2509D4);
    MEM32(esi + 0x68) = edx;
    eax = MEM32(0x2509D8);
    PUSH32(esp, 2);
    ecx = edi;
    MEM32(esi + 0x6C) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EEF9u); RECOMP_ABI_CALL(0x000E27D0u, sub_000E27D0); /* call 0x000E27D0 */

loc_0011EEF9: ;
    ecx = MEM32(0x286768);
    edx = MEM32(ecx + 0x3050);
    eax = MEM32(edx);
    ecx = MEM32(eax + 8);
    PUSH32(esp, 0);
    PUSH32(esp, edi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EF12u); RECOMP_ABI_CALL(0x000E2970u, sub_000E2970); /* call 0x000E2970 */

loc_0011EF12: ;
    eax = MEM32(esp + 0x10);
    ecx = MEM32(esp + 0xC);
    MEM32(esi + 0x10) = ecx;
    MEM32(esi + 0x18) = eax;
    edx = MEM32(eax + 0xB8);
    MEM32(esi + 0x11C) = edx;
    ecx = MEM32(0x250EF8);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EF38u); RECOMP_ABI_CALL(0x000E3500u, sub_000E3500); /* call 0x000E3500 */

loc_0011EF38: ;
    ecx = MEM32(esi + 0x14);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x38) = eax;
    if (CMP_NE(_fa, _fb)) goto loc_0011EF4C; /* jne: not equal / not zero */

loc_0011EF42: ;
    edx = MEM32(eax);
    ecx = eax;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x20); PUSH32(esp, 0x0011EF49u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011EF46u); } /* indirect call */
    }

loc_0011EF49: ;
    MEM32(esi + 0x14) = eax;

loc_0011EF4C: ;
    ecx = MEM32(esi + 0x14);
    eax = MEM32(esi + 0x18);
    MEM32(esi + 0x3C) = ecx;
    edx = MEM32(eax + 0xC0);
    PUSH32(esp, edx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EF61u); RECOMP_ABI_CALL(0x000E79F0u, sub_000E79F0); /* call 0x000E79F0 */

loc_0011EF61: ;
    eax = MEM32(esi + 0x18);
    ecx = MEM32(eax + 0x110);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011EF80; /* je: equal / zero */

loc_0011EF6E: ;
    eax = ecx;
    ecx = MEM32(eax + 4);
    edx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011EF7Au); RECOMP_ABI_CALL(0x001173B0u, sub_001173B0); /* call 0x001173B0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011EF7A: ;
    MEM32(esi + 0x110) = eax;

loc_0011EF80: ;
    eax = MEM32(esi + 0x18);
    fp_push((double)SMEM32(eax + 0xBC)); /* fild */
    POP32(esp, edi);
    fp_top() = RECOMP_FP_PC(fp_top() / MEMF(eax + 0xE4)); /* fdiv dword ptr [eax + 0xe4] */
    MEMF(esi + 0x124) = (float)fp_top(); fp_pop(); /* fstp */
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011EFA0
 * Original: 0x0011EFA0 - 0x0011EFA7 (7 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011EFA0(void)
{
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_0011EFA0: ;
    eax = MEM32(ecx + 0x14);
    _fb = (uint32_t)(0x44) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0x44)) >> 32) & 1);
    eax = eax + 0x44;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_0011EFB0
 * Original: 0x0011EFB0 - 0x0011EFE1 (49 bytes, 17 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011EFB0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011EFB0: ;
    eax = MEM32(ecx + 0x14);
    edx = MEM32(esp + 4);
    PUSH32(esp, esi);
    esi = MEM32(edx);
    _fb = (uint32_t)(0x44) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0x44)) >> 32) & 1);
    eax = eax + 0x44;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEM32(eax) = esi;
    esi = MEM32(edx + 4);
    MEM32(eax + 4) = esi;
    esi = MEM32(edx + 8);
    MEM32(eax + 8) = esi;
    esi = MEM32(edx + 0xC);
    MEM32(eax + 0xC) = esi;
    POP32(esp, esi);
    MEM32(esp + 4) = edx;
    ecx = MEM32(ecx + 0x14);
    _fb = (uint32_t)(0x54) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0x54)) >> 32) & 1);
    ecx = ecx + 0x54;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_seh_ebp = ebp; sub_000D6B40(); return; /* tail jmp 0x000D6B40 */

}

/**
 * sub_0011EFF0
 * Original: 0x0011EFF0 - 0x0011F01C (44 bytes, 13 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011EFF0(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_0011EFF0: ;
    SET_LO8(eax, MEM8(ecx + 0x12D));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011F016; /* jne: not equal / not zero */

loc_0011EFFA: ;
    eax = MEM32(ecx + 0x11C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x40000000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test eax, 0x40000000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011F016; /* jne: not equal / not zero */

loc_0011F007: ;
    _cf = 0; /* logical op clears CF */
    eax = eax & 0x80000000u;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x80000000u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x80000000u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011F016; /* je: equal / zero */

loc_0011F013: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

loc_0011F016: ;
    eax = 1;
    esp += 4; return; /* ret */

}

/**
 * sub_0011F020
 * Original: 0x0011F020 - 0x0011F035 (21 bytes, 8 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011F020(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011F020: ;
    PUSH32(esp, esi);
    esi = ecx + 0x20;
    PUSH32(esp, 2);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F02Du); RECOMP_ABI_CALL(0x000E27D0u, sub_000E27D0); /* call 0x000E27D0 */

loc_0011F02D: ;
    ecx = esi;
    POP32(esp, esi);
    g_seh_ebp = ebp; sub_000E2BC0(); return; /* tail jmp 0x000E2BC0 */

}

/**
 * sub_0011F040
 * Original: 0x0011F040 - 0x0011F0FA (186 bytes, 62 insns)
 * CC: cdecl, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011F040(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011F040: ;
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    esi = ecx;
    PUSH32(esp, edi);
    edi = MEM32(esi + 0x11C);
    ecx = esi + 0x20;
    MEM8(esi + 0x12D) = 0;
    _cf = 0; /* logical op clears CF */
    edi = edi & 0x7FFFFFFF;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    MEM32(esi + 0x11C) = edi;
    _cf = 0; /* logical op clears CF */
    MEM32(ecx + 0x2C) = MEM32(ecx + 0x2C) & 0xFFFFFFDFu;
    _fa = (uint32_t)(MEM32(ecx + 0x2C)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F06Au); RECOMP_ABI_CALL(0x000E2AB0u, sub_000E2AB0); /* call 0x000E2AB0 */

loc_0011F06A: ;
    eax = MEM32(esi + 0x18);
    eax = MEM32(eax + 0xBC);
    ebx = MEM32(esp + 0x10);
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebx, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_LE(_fas, _fbs)) goto loc_0011F07D; /* jle: less or equal (signed <=) */

loc_0011F07B: ;
    ebx = eax;

loc_0011F07D: ;
    ecx = MEM32(esi + 0x14);
    edx = (uint32_t)(int32_t)SMEM16(ecx + 0x9C);
    _fb = (uint32_t)(edx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(eax) < (uint32_t)(edx));
    eax = eax - edx;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebx, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_LE(_fas, _fbs)) goto loc_0011F0D9; /* jle: less or equal (signed <=) */

loc_0011F08D: ;
    ecx = MEM32(esi + 0x11C);
    _fa = (uint32_t)(HI8(ecx)) & 0xFFu; _fb = (uint32_t)(0x10) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(ecx), 0x10 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011F0D3; /* je: equal / zero */

loc_0011F098: ;
    ecx = ebx;
    _fb = (uint32_t)(eax) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(ecx) < (uint32_t)(eax));
    ecx = ecx - eax;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_0011F0D9; /* jle: less or equal (signed <=) */

loc_0011F0A0: ;
    PUSH32(esp, ebp);
    ebp = ecx;

loc_0011F0A3: ;
    edi = MEM32(esi + 0x14);
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    SET_LO16(edx, MEM16(edi + 0x9A));
    eax = edi + 0x9A;
    PUSH32(esp, eax);
    ecx = edi + 0x98;
    PUSH32(esp, ecx);
    ecx = MEM32(edi + 0x40);
    PUSH32(esp, edx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F0C6u); RECOMP_ABI_CALL(0x0011E4D0u, sub_0011E4D0); /* call 0x0011E4D0 */

loc_0011F0C6: ;
    MEM16(edi + 0x9C) = MEM16(edi + 0x9C) - 1;
    _fa = (uint32_t)(MEM16(edi + 0x9C)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fb = (_fa == 0x7FFFu); /* dec result/SF/OF; CF unchanged */
    ebp--;
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    if ((_fa != 0)) goto loc_0011F0A3; /* jne: not equal / not zero */

loc_0011F0D0: ;
    POP32(esp, ebp);
    goto loc_0011F0D9;

loc_0011F0D3: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_0011F0F4; /* jle: less or equal (signed <=) */

loc_0011F0D7: ;
    ebx = eax;

loc_0011F0D9: ;
    edi = MEM32(esi + 0x118);
    ecx = MEM32(esp + 0x14);
    eax = MEM32(esi);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, ecx);
    _fb = (uint32_t)(ebx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edi) + (uint64_t)(ebx)) >> 32) & 1);
    edi = edi + ebx;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, ebx);
    ecx = esi;
    MEM32(esi + 0x118) = edi;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x14); PUSH32(esp, 0x0011F0F4u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011F0F1u); } /* indirect call */
    }
    _cf = g_eflags & 1u; /* callee carry */

loc_0011F0F4: ;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

}

/**
 * sub_0011F100
 * Original: 0x0011F100 - 0x0011F1BA (186 bytes, 53 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011F100(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011F100: ;
    PUSH32(esp, ecx);
    eax = MEM32(0x250E60);
    eax = MEM32(eax + 0xEC);
    PUSH32(esp, esi);
    esi = ecx;
    edx = eax + 0x20;
    ecx = esi + 0x40;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F11Au); RECOMP_ABI_CALL(0x000D4EF0u, sub_000D4EF0); /* call 0x000D4EF0 */

loc_0011F11A: ;
    ecx = MEM32(esi + 0x18);
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(ecx + 0x11C)); /* fsub dword ptr [ecx + 0x11c] */
    MEMF(esp + 4) = (float)fp_top(); /* fst */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(ecx + 0x120)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [ecx + 0x120] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011F13B; /* jne: not equal / not zero */

loc_0011F134: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    POP32(esp, esi);
    POP32(esp, ecx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_0011F13B: ;
    fp_push(MEMF(esp + 4)); /* fld float */
    MEM32(esi + 0x120) = 0x3F800000;
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C20)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c20] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011F1B1; /* jne: not equal / not zero */

loc_0011F156: ;
    fp_push(MEMF(ecx + 0x120)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(esp + 4)); /* fsub dword ptr [esp + 4] */
    fp_top() = RECOMP_FP_PC(fp_top() / MEMF(ecx + 0x11C)); /* fdiv dword ptr [ecx + 0x11c] */
    _cf = 0; /* xor clears CF */
    ecx = 0; /* xor self */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    MEMF(esi + 0x120) = (float)fp_top(); fp_pop(); /* fstp */
    fp_push(MEMF(esi + 0x128)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C28)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c28] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011F1A2; /* jne: not equal / not zero */

loc_0011F181: ;
    fp_push(MEMF(esi + 0x128)); /* fld float */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F18Cu); RECOMP_ABI_CALL(0x00139AF0u, sub_00139AF0); /* call 0x00139AF0 */

loc_0011F18C: ;
    ecx = eax;
    MEM32(esp + 4) = ecx;
    fp_push((double)SMEM32(esp + 4)); /* fild */
    fp_top() = RECOMP_FP_PC(MEMF(esi + 0x128) - fp_top()); /* fsubr dword ptr [esi + 0x128] */
    MEMF(esi + 0x128) = (float)fp_top(); fp_pop(); /* fstp */

loc_0011F1A2: ;
    eax = MEM32(esp + 0xC);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_LE(_fas, _fbs)) goto loc_0011F1B5; /* jle: less or equal (signed <=) */

loc_0011F1AA: ;
    eax = ecx;
    POP32(esp, esi);
    POP32(esp, ecx);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_0011F1B1: ;
    eax = MEM32(esp + 0xC);

loc_0011F1B5: ;
    POP32(esp, esi);
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011F1C0
 * Original: 0x0011F1C0 - 0x0011F213 (83 bytes, 35 insns)
 * CC: cdecl, 4 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011F1C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011F1C0: ;
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 8);
    PUSH32(esp, edi);
    _cf = 0; /* xor clears CF */
    edi = 0; /* xor self */
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_0011F20E; /* jle: less or equal (signed <=) */

loc_0011F1CD: ;
    PUSH32(esp, ebx);
    ebx = MEM32(esp + 0x1C);
    PUSH32(esp, ebp);
    ebp = MEM32(esp + 0x1C);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    /* nop */

loc_0011F1E0: ;
    ecx = MEM32(esi + 4);
    _fa = ((int64_t)(int32_t)(eax) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(eax) * (uint32_t)(0x38)));
    eax = (uint32_t)((int32_t)eax * (int32_t)0x38);
    edx = MEM32(esp + 0x14);
    _fa = (uint32_t)(MEM32(eax + ecx + 0x30)) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(eax + ecx + 0x30), edx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0011F201; /* jne: not equal / not zero */

loc_0011F1F0: ;
    eax = MEM32(esp + 0x18);
    MEM16(ebx) = MEM16(ebx) - 1;
    _fa = (uint32_t)(MEM16(ebx)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fb = (_fa == 0x7FFFu); /* dec result/SF/OF; CF unchanged */
    PUSH32(esp, ebp);
    PUSH32(esp, eax);
    PUSH32(esp, edi);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F201u); RECOMP_ABI_CALL(0x0011E4D0u, sub_0011E4D0); /* call 0x0011E4D0 */

loc_0011F201: ;
    ecx = MEM32(esi + 8);
    edi++;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    eax = SX16(LO16(edi));
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011F1E0; /* jl: less (signed <) */

loc_0011F20C: ;
    POP32(esp, ebp);
    POP32(esp, ebx);

loc_0011F20E: ;
    POP32(esp, edi);
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 20; return; /* ret 16 */

}

/**
 * sub_0011F220
 * Original: 0x0011F220 - 0x0011F305 (229 bytes, 65 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011F220(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011F220: ;
    PUSH32(esp, ecx);
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    esi = ecx;
    PUSH32(esp, edi);
    edi = MEM32(esi + 0x18);
    ecx = 0x278A58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F233u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_0011F233: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(edi + 0xE0)); /* fmul dword ptr [edi + 0xe0] */
    eax = MEM32(esi + 0x14);
    ecx = (uint32_t)(int32_t)SMEM16(eax + 0x9C);
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(edi + 0xDC)); /* fmul dword ptr [edi + 0xdc] */
    edi = MEM32(edi + 0xBC);
    ebx = edi;
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x236E18)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); /* fcom dword ptr [0x236e18] */
    _fb = (uint32_t)(ecx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(ebx) < (uint32_t)(ecx));
    ebx = ebx - ecx;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    MEM32(esp + 0xC) = edi;
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0011F27E; /* jp: parity */

loc_0011F26A: ;
    fp_pop(); /* fstp st(0) */
    fp_push((double)SMEM32(esp + 0xC)); /* fild */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esi + 0x114)); /* fadd dword ptr [esi + 0x114] */
    MEMF(esi + 0x114) = (float)fp_top(); fp_pop(); /* fstp */
    goto loc_0011F2B3;

loc_0011F27E: ;
    _fa = (uint32_t)(MEM32(esi + 0x11C)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x20000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(esi + 0x11C), 0x20000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0xC) = edi;
    if (TEST_NZ(_fa, _fb)) goto loc_0011F29B; /* jne: not equal / not zero */

loc_0011F28E: ;
    edx = MEM32(esi + 0x10);
    eax = MEM32(edx + 0x3C);
    _fa = ((int64_t)(int32_t)(eax) * (int64_t)(int32_t)(edi) != (int64_t)(int32_t)((uint32_t)(eax) * (uint32_t)(edi)));
    eax = (uint32_t)((int32_t)eax * (int32_t)edi);
    MEM32(esp + 0xC) = eax;

loc_0011F29B: ;
    fp_push((double)SMEM32(esp + 0xC)); /* fild */
    fp_top() = RECOMP_FP_PC(fp_top() / fp_st1()); /* fdiv st(1) */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esp + 0x14)); /* fmul dword ptr [esp + 0x14] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esi + 0x114)); /* fadd dword ptr [esi + 0x114] */
    MEMF(esi + 0x114) = (float)fp_top(); fp_pop(); /* fstp */
    fp_pop(); /* fstp st(0) */

loc_0011F2B3: ;
    fp_push(MEMF(esi + 0x114)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C28)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c28] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if ((!RECOMP_PARITY8((_fa) & (_fb)))) goto loc_0011F2FE; /* jnp: not parity */

loc_0011F2C6: ;
    ecx = MEM32(esi + 0x114);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F2D2u); RECOMP_ABI_CALL(0x000D4080u, sub_000D4080); /* call 0x000D4080 */

loc_0011F2D2: ;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0x14) = eax;
    if (CMP_G(_fas, _fbs)) goto loc_0011F2E5; /* jg: greater (signed >) */

loc_0011F2DA: ;
    ecx = MEM32(esi + 0x11C);
    _fa = (uint32_t)(HI8(ecx)) & 0xFFu; _fb = (uint32_t)(0x10) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(ecx), 0x10 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011F2FE; /* je: equal / zero */

loc_0011F2E5: ;
    fp_push((double)SMEM32(esp + 0x14)); /* fild */
    PUSH32(esp, esi);
    PUSH32(esp, eax);
    ecx = esi;
    fp_top() = RECOMP_FP_PC(MEMF(esi + 0x114) - fp_top()); /* fsubr dword ptr [esi + 0x114] */
    MEMF(esi + 0x114) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F2FEu); RECOMP_ABI_CALL(0x0011F040u, sub_0011F040); /* call 0x0011F040 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011F2FE: ;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011F310
 * Original: 0x0011F310 - 0x0011F347 (55 bytes, 17 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011F310(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011F310: ;
    edx = MEM32(esp + 4);
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011F323; /* jne: not equal / not zero */

loc_0011F318: ;
    ecx = MEM32(ecx + 0x14);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F320u); RECOMP_ABI_CALL(0x000E7B80u, sub_000E7B80); /* call 0x000E7B80 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011F320: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_0011F323: ;
    eax = MEM32(ecx + 0x14);
    ecx = eax + 0x9C;
    PUSH32(esp, ecx);
    ecx = eax + 0x9A;
    PUSH32(esp, ecx);
    ecx = eax + 0x98;
    PUSH32(esp, ecx);
    ecx = MEM32(eax + 0x40);
    PUSH32(esp, edx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F344u); RECOMP_ABI_CALL(0x0011F1C0u, sub_0011F1C0); /* call 0x0011F1C0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011F344: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011F350
 * Original: 0x0011F350 - 0x0011F3A3 (83 bytes, 23 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011F350(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011F350: ;
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi);
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0xC); PUSH32(esp, 0x0011F358u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011F355u); } /* indirect call */
    }

loc_0011F358: ;
    ecx = MEM32(esi + 0x14);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011F364; /* je: equal / zero */

loc_0011F35F: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F364u); RECOMP_ABI_CALL(0x000E7B80u, sub_000E7B80); /* call 0x000E7B80 */

loc_0011F364: ;
    PUSH32(esp, 1);
    ecx = esi + 0x20;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F36Eu); RECOMP_ABI_CALL(0x000E2E90u, sub_000E2E90); /* call 0x000E2E90 */

loc_0011F36E: ;
    edx = MEM32(esi + 0x110);
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x38) = 0;
    MEM32(esi + 0x3C) = 0;
    if (CMP_EQ(_fa, _fb)) goto loc_0011F3A1; /* je: equal / zero */

loc_0011F386: ;
    ecx = MEM32(esi + 0x18);
    eax = MEM32(ecx + 0x110);
    ecx = MEM32(eax + 4);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F397u); RECOMP_ABI_CALL(0x00116AF0u, sub_00116AF0); /* call 0x00116AF0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011F397: ;
    MEM32(esi + 0x110) = 0;

loc_0011F3A1: ;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_0011F3B0
 * Original: 0x0011F3B0 - 0x0011F3E5 (53 bytes, 19 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011F3B0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011F3B0: ;
    PUSH32(esp, esi);
    esi = ecx;
    MEM32(esi) = 0x236E24;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F3BEu); RECOMP_ABI_CALL(0x0011F350u, sub_0011F350); /* call 0x0011F350 */

loc_0011F3BE: ;
    ecx = MEM32(esi + 0x110);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    if (CMP_EQ(_fa, _fb)) goto loc_0011F3CF; /* je: equal / zero */

loc_0011F3C8: ;
    eax = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 1);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 8); PUSH32(esp, 0x0011F3CFu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011F3CCu); } /* indirect call */
    }

loc_0011F3CF: ;
    ecx = MEM32(esi + 0x14);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    if (CMP_EQ(_fa, _fb)) goto loc_0011F3DC; /* je: equal / zero */

loc_0011F3D6: ;
    edx = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 1);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx); PUSH32(esp, 0x0011F3DCu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011F3DAu); } /* indirect call */
    }

loc_0011F3DC: ;
    ecx = esi + 0x20;
    POP32(esp, esi);
    g_seh_ebp = ebp; sub_000E23A0(); return; /* tail jmp 0x000E23A0 */

}

/**
 * sub_0011F3F0
 * Original: 0x0011F3F0 - 0x0011F4BF (207 bytes, 64 insns)
 * CC: cdecl, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011F3F0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011F3F0: ;
    SET_LO8(eax, MEM8(esp + 8));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, esi);
    esi = ecx;
    if (CMP_EQ(_fa, _fb)) goto loc_0011F493; /* je: equal / zero */

loc_0011F3FF: ;
    PUSH32(esp, ebx);
    ebx = MEM32(esp + 0xC);
    _fa = (uint32_t)(LO8(ebx)) & 0xFFu; _fb = (uint32_t)(7) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(ebx), 7 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011F410; /* je: equal / zero */

loc_0011F409: ;
    _cf = 0; /* logical op clears CF */
    MEM32(esi + 0x11C) = MEM32(esi + 0x11C) & 0xFFFFFFF8u;
    _fa = (uint32_t)(MEM32(esi + 0x11C)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */

loc_0011F410: ;
    ecx = MEM32(esi + 0x11C);
    _cf = 0; /* logical op clears CF */
    ecx = ecx | ebx;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    _fa = (uint32_t)(LO8(ebx)) & 0xFFu; _fb = (uint32_t)(2) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(ebx), 2 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x11C) = ecx;
    if (TEST_NZ(_fa, _fb)) goto loc_0011F436; /* jne: not equal / not zero */

loc_0011F423: ;
    _fa = (uint32_t)(LO8(ebx)) & 0xFFu; _fb = (uint32_t)(4) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(ebx), 4 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011F431; /* je: equal / zero */

loc_0011F428: ;
    edx = MEM32(esi);
    ecx = esi;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0xC); PUSH32(esp, 0x0011F42Fu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011F42Cu); } /* indirect call */
    }

loc_0011F42F: ;
    goto loc_0011F43D;

loc_0011F431: ;
    _fa = (uint32_t)(LO8(ebx)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(ebx), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011F458; /* je: equal / zero */

loc_0011F436: ;
    eax = MEM32(esi);
    ecx = esi;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0xC); PUSH32(esp, 0x0011F43Du); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011F43Au); } /* indirect call */
    }

loc_0011F43D: ;
    _cf = 0; /* logical op clears CF */
    MEM32(esi + 0x11C) = MEM32(esi + 0x11C) & 0x7FFFFFFF;
    _fa = (uint32_t)(MEM32(esi + 0x11C)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    eax = MEM32(esi + 0x4C);
    ecx = esi + 0x20;
    _cf = 0; /* logical op clears CF */
    eax = eax & 0xFFFFFFDFu;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    MEM32(ecx + 0x2C) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F458u); RECOMP_ABI_CALL(0x000E2AB0u, sub_000E2AB0); /* call 0x000E2AB0 */

loc_0011F458: ;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fb = (uint32_t)(0x40000000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test ebx, 0x40000000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    POP32(esp, ebx);
    if (TEST_Z(_fa, _fb)) goto loc_0011F4BB; /* je: equal / zero */

loc_0011F461: ;
    edx = MEM32(esi);
    ecx = esi;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0xC); PUSH32(esp, 0x0011F468u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011F465u); } /* indirect call */
    }

loc_0011F468: ;
    ecx = MEM32(esi + 0x14);
    MEM8(esi + 0x12D) = 1;
    MEM8(esi + 0x12C) = 1;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F47Eu); RECOMP_ABI_CALL(0x000E7B80u, sub_000E7B80); /* call 0x000E7B80 */

loc_0011F47E: ;
    eax = MEM32(esi + 0x4C);
    ecx = esi + 0x20;
    _cf = 0; /* logical op clears CF */
    eax = eax | 0x20;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    MEM32(ecx + 0x2C) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F48Fu); RECOMP_ABI_CALL(0x000E2800u, sub_000E2800); /* call 0x000E2800 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011F48F: ;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

loc_0011F493: ;
    eax = MEM32(esp + 8);
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(7) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(eax), 7 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011F4BB; /* jne: not equal / not zero */

loc_0011F49B: ;
    edx = MEM32(esi + 0x11C);
    ecx = eax;
    ecx = ~ecx;
    _cf = 0; /* logical op clears CF */
    edx = edx & ecx;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x40000000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test eax, 0x40000000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x11C) = edx;
    if (TEST_Z(_fa, _fb)) goto loc_0011F4BB; /* je: equal / zero */

loc_0011F4B4: ;
    edx = MEM32(esi);
    ecx = esi;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0xC); PUSH32(esp, 0x0011F4BBu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011F4B8u); } /* indirect call */
    }
    _cf = g_eflags & 1u; /* callee carry */

loc_0011F4BB: ;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

}

/**
 * sub_0011F4C0
 * Original: 0x0011F4C0 - 0x0011F58C (204 bytes, 57 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011F4C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011F4C0: ;
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 0x11C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x40000000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test eax, 0x40000000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011F588; /* jne: not equal / not zero */

loc_0011F4D4: ;
    SET_LO8(ecx, MEM8(esi + 0x12D));
    _fa = (uint32_t)(LO8(ecx)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(ecx), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011F588; /* jne: not equal / not zero */

loc_0011F4E2: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(2) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(eax), 2 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    fp_push(MEMF(esi + 0x124)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0x120)); /* fmul dword ptr [esi + 0x120] */
    PUSH32(esp, edi);
    edi = MEM32(esp + 0xC);
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esp + 0xC)); /* fmul dword ptr [esp + 0xc] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esi + 0x128)); /* fadd dword ptr [esi + 0x128] */
    MEMF(esi + 0x128) = (float)fp_top(); fp_pop(); /* fstp */
    if (TEST_NZ(_fa, _fb)) goto loc_0011F515; /* jne: not equal / not zero */

loc_0011F507: ;
    SET_LO8(ecx, MEM8(esi + 0x12C));
    _fa = (uint32_t)(LO8(ecx)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(ecx), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011F54C; /* jne: not equal / not zero */

loc_0011F511: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(4) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(eax), 4 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011F54C; /* je: equal / zero */

loc_0011F515: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(4) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(eax), 4 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011F533; /* je: equal / zero */

loc_0011F519: ;
    eax = MEM32(esi + 0x18);
    ecx = MEM32(esi + 0x118);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(eax + 0xBC)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, MEM32(eax + 0xBC) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_0011F533; /* jl: less (signed <) */

loc_0011F52A: ;
    MEM8(esi + 0x12C) = 1;
    goto loc_0011F54C;

loc_0011F533: ;
    fp_push(MEMF(esp + 0xC)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C20)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c20] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011F54C; /* jne: not equal / not zero */

loc_0011F544: ;
    PUSH32(esp, edi);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F54Cu); RECOMP_ABI_CALL(0x0011F220u, sub_0011F220); /* call 0x0011F220 */

loc_0011F54C: ;
    edx = MEM32(esi);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, edi);
    ecx = esi;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x18); PUSH32(esp, 0x0011F554u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011F551u); } /* indirect call */
    }

loc_0011F554: ;
    _fa = (uint32_t)(MEM8(esi + 0x11C)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esi + 0x11C), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    POP32(esp, edi);
    if (TEST_NZ(_fa, _fb)) goto loc_0011F568; /* jne: not equal / not zero */

loc_0011F55E: ;
    SET_LO8(eax, MEM8(esi + 0x12C));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011F588; /* je: equal / zero */

loc_0011F568: ;
    eax = MEM32(esi + 0x14);
    _fa = (uint32_t)(MEM16(eax + 0x9C)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp MEM16(eax + 0x9C), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0011F588; /* jne: not equal / not zero */

loc_0011F575: ;
    ecx = esi + 0x20;
    MEM8(esi + 0x12D) = 1;
    _cf = 0; /* logical op clears CF */
    MEM32(ecx + 0x2C) = MEM32(ecx + 0x2C) | 0x20;
    _fa = (uint32_t)(MEM32(ecx + 0x2C)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F588u); RECOMP_ABI_CALL(0x000E2800u, sub_000E2800); /* call 0x000E2800 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0011F588: ;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011F590
 * Original: 0x0011F590 - 0x0011F5DA (74 bytes, 26 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011F590(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011F590: ;
    PUSH32(esp, esi);
    esi = ecx;
    MEM32(esi) = 0x236E24;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F59Eu); RECOMP_ABI_CALL(0x0011F350u, sub_0011F350); /* call 0x0011F350 */

loc_0011F59E: ;
    ecx = MEM32(esi + 0x110);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011F5AF; /* je: equal / zero */

loc_0011F5A8: ;
    eax = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 1);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 8); PUSH32(esp, 0x0011F5AFu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011F5ACu); } /* indirect call */
    }

loc_0011F5AF: ;
    ecx = MEM32(esi + 0x14);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011F5BC; /* je: equal / zero */

loc_0011F5B6: ;
    edx = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 1);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx); PUSH32(esp, 0x0011F5BCu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011F5BAu); } /* indirect call */
    }

loc_0011F5BC: ;
    ecx = esi + 0x20;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F5C4u); RECOMP_ABI_CALL(0x000E23A0u, sub_000E23A0); /* call 0x000E23A0 */

loc_0011F5C4: ;
    _fa = (uint32_t)(MEM8(esp + 8)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 8), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011F5D4; /* je: equal / zero */

loc_0011F5CB: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F5D1u); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_0011F5D1: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_0011F5D4: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_0011F5E0
 * Original: 0x0011F5E0 - 0x0011FA30 (1104 bytes, 296 insns)
 * Category: game_vtable
 * CC: thiscall, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011F5E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011F5E0: ;
    _fb = (uint32_t)(0x58) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x58));
    esp = esp - 0x58;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    eax = MEM32(esp + 0x5C);
    PUSH32(esp, ebx);
    PUSH32(esp, ebp);
    PUSH32(esp, edi);
    edi = MEM32(0x283738);
    ebx = ecx;
    ebp = MEM32(ebx + 0x18);
    PUSH32(esp, eax);
    MEM32(esp + 0x1C) = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F5FFu); RECOMP_ABI_CALL(0x0011F100u, sub_0011F100); /* call 0x0011F100 */

loc_0011F5FF: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0x68) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_0011FA27; /* je: equal / zero */

loc_0011F60B: ;
    PUSH32(esp, esi);
    esi = MEM32(ebx + 0x10);
    ecx = MEM32(esi + 0x3C);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0x24) = esi;
    MEM32(esp + 0x28) = ecx;
    if (CMP_EQ(_fa, _fb)) goto loc_0011FA26; /* je: equal / zero */

loc_0011F622: ;
    edx = MEM32(ebx + 0x130);
    ecx--;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_LE(_fas, _fbs)) goto loc_0011F62F; /* jle: less or equal (signed <=) */

loc_0011F62D: ;
    edx = ecx;

loc_0011F62F: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(ebx + 0x130) = edx;
    ecx = MEM32(esi + 0x2C);
    if (CMP_EQ(_fa, _fb)) goto loc_0011F646; /* je: equal / zero */

loc_0011F63C: ;
    /* nop */

loc_0011F640: ;
    edx--;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    ecx = MEM32(ecx + 0x28);
    if ((_fa != 0)) goto loc_0011F640; /* jne: not equal / not zero */

loc_0011F646: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x30) = ecx;
    MEM32(esp + 0x14) = ecx;
    MEM32(esp + 0x18) = 0;
    if (CMP_LE(_fas, _fbs)) goto loc_0011FA26; /* jle: less or equal (signed <=) */

loc_0011F65D: ;
    goto loc_0011F663;

loc_0011F65F: ;
    edi = MEM32(esp + 0x1C);

loc_0011F663: ;
    esi = MEM32(ebx + 0x14);
    eax = MEM32(esp + 0x70);
    ecx = esi + 0x9A;
    PUSH32(esp, ecx);
    ecx = MEM32(esi + 0x40);
    edx = esi + 0x98;
    PUSH32(esp, edx);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F681u); RECOMP_ABI_CALL(0x0011E430u, sub_0011E430); /* call 0x0011E430 */

loc_0011F681: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_L(_fas, _fbs)) goto loc_0011F68C; /* jl: less (signed <) */

loc_0011F685: ;
    MEM16(esi + 0x9C) = MEM16(esi + 0x9C) + 1;
    _fa = (uint32_t)(MEM16(esi + 0x9C)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fb = (_fa == 0x8000u); /* inc result/SF/OF; CF unchanged */

loc_0011F68C: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xFFFFFFFFu) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xFFFFFFFFu (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0011FA26; /* je: equal / zero */

loc_0011F695: ;
    ecx = MEM32(edi + 4);
    esi = eax;
    _fa = ((int64_t)(int32_t)(esi) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(esi) * (uint32_t)(0x38)));
    esi = (uint32_t)((int32_t)esi * (int32_t)0x38);
    _fb = (uint32_t)(ecx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(ecx)) >> 32) & 1);
    esi = esi + ecx;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx = MEM32(edi + 0x10);
    if (((6) & 31u)) _cf = (int)(((uint32_t)(eax) >> ((32 - (((6) & 31u))) & 31u)) & 1u);
    eax = (uint32_t)(eax) << ((6) & 31u);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    _fb = (uint32_t)(ecx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(ecx)) >> 32) & 1);
    eax = eax + ecx;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx = MEM32(ebx + 0x18);
    MEM32(esp + 0x10) = ecx;
    ecx = 0x278A58;
    edi = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F6BAu); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_0011F6BA: ;
    eax = MEM32(esp + 0x10);
    edx = MEM32(ebx + 0x18);
    fp_top() = RECOMP_FP_PC(fp_top() + fp_top()); /* fadd st(0), st(0) */
    ecx = 0x278A58;
    MEM32(esp + 0x10) = edx;
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(0x225C28)); /* fsub dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0xD0)); /* fmul dword ptr [eax + 0xd0] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(eax + 0xCC)); /* fadd dword ptr [eax + 0xcc] */
    MEMF(esp + 0x20) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F6E7u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_0011F6E7: ;
    eax = MEM32(esp + 0x10);
    fp_top() = RECOMP_FP_PC(fp_top() + fp_top()); /* fadd st(0), st(0) */
    ecx = MEM32(esp + 0x20);
    PUSH32(esp, 0x3F800000);
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(0x225C28)); /* fsub dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0xD8)); /* fmul dword ptr [eax + 0xd8] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(eax + 0xD4)); /* fadd dword ptr [eax + 0xd4] */
    MEMF(esp + 0x14) = (float)fp_top(); fp_pop(); /* fstp */
    eax = MEM32(esp + 0x14);
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    ecx = esp + 0x5C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F71Bu); RECOMP_ABI_CALL(0x0010EF50u, sub_0010EF50); /* call 0x0010EF50 */

loc_0011F71B: ;
    eax = MEM32(ebx + 0x11C);
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x20) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x20 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011F740; /* je: equal / zero */

loc_0011F726: ;
    edx = MEM32(esp + 0x50);
    eax = MEM32(esp + 0x54);
    ecx = MEM32(esp + 0x58);
    MEM32(esp + 0x44) = edx;
    MEM32(esp + 0x48) = eax;
    MEM32(esp + 0x4C) = ecx;
    goto loc_0011F755;

loc_0011F740: ;
    edx = MEM32(esp + 0x14);
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0x18)) >> 32) & 1);
    edx = edx + 0x18;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, edx);
    edx = esp + 0x54;
    ecx = esp + 0x48;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F755u); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_0011F755: ;
    ecx = MEM32(esp + 0x48);
    eax = MEM32(esp + 0x44);
    edx = MEM32(esp + 0x4C);
    MEM32(esp + 0x3C) = ecx;
    ecx = esp + 0x38;
    MEM32(esp + 0x38) = eax;
    MEM32(esp + 0x40) = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F776u); RECOMP_ABI_CALL(0x000D5010u, sub_000D5010); /* call 0x000D5010 */

loc_0011F776: ;
    eax = MEM32(esp + 0x3C);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F780u); RECOMP_ABI_CALL(0x000D41A0u, sub_000D41A0); /* call 0x000D41A0 */

loc_0011F780: ;
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x226E38)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x226e38] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0011F7BE; /* jp: parity */

loc_0011F78D: ;
    ecx = MEM32(esp + 0x38);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F797u); RECOMP_ABI_CALL(0x000D41A0u, sub_000D41A0); /* call 0x000D41A0 */

loc_0011F797: ;
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x226E38)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x226e38] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0011F7BE; /* jp: parity */

loc_0011F7A4: ;
    MEM32(esp + 0x2C) = 0x3F800000;
    MEM32(esp + 0x30) = 0;
    MEM32(esp + 0x34) = 0;
    goto loc_0011F7E1;

loc_0011F7BE: ;
    fp_push(MEMF(esp + 0x38)); /* fld float */
    edx = MEM32(esp + 0x3C);
    fp_top() = -fp_top(); /* fchs */
    ecx = esp + 0x2C;
    MEMF(esp + 0x30) = (float)fp_top(); fp_pop(); /* fstp */
    MEM32(esp + 0x2C) = edx;
    MEM32(esp + 0x34) = 0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F7E1u); RECOMP_ABI_CALL(0x000D5010u, sub_000D5010); /* call 0x000D5010 */

loc_0011F7E1: ;
    eax = esp + 0x38;
    PUSH32(esp, eax);
    edx = esp + 0x30;
    ecx = esp + 0x60;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F7F3u); RECOMP_ABI_CALL(0x000D5070u, sub_000D5070); /* call 0x000D5070 */

loc_0011F7F3: ;
    ecx = esp + 0x5C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F7FCu); RECOMP_ABI_CALL(0x000D5010u, sub_000D5010); /* call 0x000D5010 */

loc_0011F7FC: ;
    eax = 0x3F800000;
    MEM32(esi) = eax;
    MEM32(esi + 4) = eax;
    MEM32(esi + 8) = eax;
    MEM32(esi + 0xC) = eax;
    ecx = MEM32(ebx + 0x18);
    MEM32(esp + 0x10) = ecx;
    ecx = 0x278A58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F81Du); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_0011F81D: ;
    eax = MEM32(esp + 0x10);
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0xC8)); /* fmul dword ptr [eax + 0xc8] */
    PUSH32(esp, ecx);
    edx = esp + 0x48;
    ecx = esi + 0x1C;
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0xC4)); /* fmul dword ptr [eax + 0xc4] */
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F843u); RECOMP_ABI_CALL(0x000D4A10u, sub_000D4A10); /* call 0x000D4A10 */

loc_0011F843: ;
    edx = MEM32(ebp + 0xEC);
    eax = MEM32(ebx + 0x10);
    PUSH32(esp, edx);
    edx = MEM32(eax + 4);
    _fb = (uint32_t)(0xD4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0xD4)) >> 32) & 1);
    edx = edx + 0xD4;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx = esi + 0x1C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F85Eu); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */

loc_0011F85E: ;
    ecx = MEM32(ebp + 0xEC);
    edx = MEM32(esp + 0x14);
    PUSH32(esp, ecx);
    ecx = esi + 0x1C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F871u); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */

loc_0011F871: ;
    edx = MEM32(ebx + 0x18);
    ecx = 0x278A58;
    MEM32(esp + 0x10) = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F882u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_0011F882: ;
    eax = MEM32(esp + 0x10);
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0xE8)); /* fmul dword ptr [eax + 0xe8] */
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0xE4)); /* fmul dword ptr [eax + 0xe4] */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x236E40)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); /* fcom dword ptr [0x236e40] */
    MEMF(esi + 0x28) = (float)fp_top(); /* fst */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0011F8B0; /* jp: parity */

loc_0011F8A8: ;
    fp_pop(); /* fstp st(0) */
    fp_push(MEMF(0x236E40)); /* fld float */

loc_0011F8B0: ;
    eax = MEM32(esp + 0x14);
    MEMF(esi + 0x28) = (float)fp_top(); fp_pop(); /* fstp */
    MEM32(esi + 0x2C) = 0;
    ecx = MEM32(eax + 0xC);
    MEM32(esi + 0x10) = ecx;
    edx = MEM32(eax + 0x10);
    MEM32(esi + 0x14) = edx;
    eax = MEM32(eax + 0x14);
    MEM32(esi + 0x18) = eax;
    MEM32(edi) = ecx;
    edx = MEM32(esi + 0x14);
    MEM32(edi + 4) = edx;
    eax = MEM32(esi + 0x18);
    MEM32(edi + 8) = eax;
    ecx = MEM32(esp + 0x2C);
    MEM32(edi + 0xC) = ecx;
    edx = MEM32(esp + 0x30);
    MEM32(edi + 0x10) = edx;
    eax = MEM32(esp + 0x34);
    MEM32(edi + 0x14) = eax;
    ecx = MEM32(esp + 0x5C);
    MEM32(edi + 0x18) = ecx;
    edx = MEM32(esp + 0x60);
    MEM32(edi + 0x1C) = edx;
    eax = MEM32(esp + 0x64);
    ecx = 0x278A58;
    MEM32(edi + 0x20) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F912u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_0011F912: ;
    MEMF(esp + 0x14) = (float)fp_top(); /* fst */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebp + 0x118)); /* fmul dword ptr [ebp + 0x118] */
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebp + 0x114)); /* fmul dword ptr [ebp + 0x114] */
    MEMF(edi + 0x28) = (float)fp_top(); fp_pop(); /* fstp */
    fp_push(MEMF(esp + 0x14)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebp + 0x140)); /* fmul dword ptr [ebp + 0x140] */
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebp + 0x13C)); /* fmul dword ptr [ebp + 0x13c] */
    MEMF(edi + 0x2C) = (float)fp_top(); fp_pop(); /* fstp */
    fp_push(MEMF(ebp + 0x134)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C20)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c20] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011F990; /* jne: not equal / not zero */

loc_0011F957: ;
    fp_push(MEMF(esp + 0x14)); /* fld float */
    ecx = 0x278A58;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebp + 0x138)); /* fmul dword ptr [ebp + 0x138] */
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebp + 0x134)); /* fmul dword ptr [ebp + 0x134] */
    fp_top() = RECOMP_FP_PC(MEMF(0x22897C) / fp_top()); /* fdivr dword ptr [0x22897c] */
    MEMF(edi + 0x30) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011F980u); RECOMP_ABI_CALL(0x000D4270u, sub_000D4270); /* call 0x000D4270 */

loc_0011F980: ;
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(eax), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0011F995; /* je: equal / zero */

loc_0011F986: ;
    fp_push(MEMF(edi + 0x30)); /* fld float */
    fp_top() = -fp_top(); /* fchs */
    MEMF(edi + 0x30) = (float)fp_top(); fp_pop(); /* fstp */
    goto loc_0011F995;

loc_0011F990: ;
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    MEM32(edi + 0x30) = edx;

loc_0011F995: ;
    fp_push(MEMF(esp + 0x14)); /* fld float */
    eax = MEM32(esp + 0x24);
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebp + 0x128)); /* fmul dword ptr [ebp + 0x128] */
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebp + 0x124)); /* fmul dword ptr [ebp + 0x124] */
    MEMF(edi + 0x34) = (float)fp_top(); fp_pop(); /* fstp */
    fp_push(MEMF(esp + 0x14)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebp + 0x130)); /* fmul dword ptr [ebp + 0x130] */
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebp + 0x12C)); /* fmul dword ptr [ebp + 0x12c] */
    MEM16(edi + 0x3C) = LO16(edx);
    MEM16(edi + 0x3E) = LO16(edx);
    MEMF(edi + 0x38) = (float)fp_top(); fp_pop(); /* fstp */
    ecx = MEM32(eax + 0x30);
    ecx = MEM32(ecx + 0x28);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(eax + 0x30) = ecx;
    if (CMP_NE(_fa, _fb)) goto loc_0011F9E6; /* jne: not equal / not zero */

loc_0011F9E0: ;
    ecx = MEM32(eax + 0x2C);
    MEM32(eax + 0x30) = ecx;

loc_0011F9E6: ;
    edi = MEM32(ebx + 0x130);
    edi++;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    MEM32(esp + 0x14) = ecx;
    ecx = MEM32(esp + 0x28);
    esi = edi;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(ebx + 0x130) = edi;
    if (CMP_NE(_fa, _fb)) goto loc_0011FA11; /* jne: not equal / not zero */

loc_0011FA01: ;
    MEM32(ebx + 0x130) = edx;
    ecx = MEM32(eax + 0x2C);
    MEM32(eax + 0x30) = ecx;
    MEM32(esp + 0x14) = ecx;

loc_0011FA11: ;
    eax = MEM32(esp + 0x18);
    ecx = MEM32(esp + 0x6C);
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(esp + 0x18) = eax;
    if (CMP_L(_fas, _fbs)) goto loc_0011F65F; /* jl: less (signed <) */

loc_0011FA26: ;
    POP32(esp, esi);

loc_0011FA27: ;
    POP32(esp, edi);
    POP32(esp, ebp);
    POP32(esp, ebx);
    _fb = (uint32_t)(0x58) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x58)) >> 32) & 1);
    esp = esp + 0x58;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_0011FA30
 * Original: 0x0011FA30 - 0x00120120 (1776 bytes, 468 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_0011FA30(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_0011FA30: ;
    _fb = (uint32_t)(0x8C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x8C));
    esp = esp - 0x8C;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    eax = MEM32(0x283738);
    PUSH32(esp, ebx);
    ebx = ecx;
    ecx = MEM32(ebx + 0x10);
    PUSH32(esp, ebp);
    PUSH32(esp, esi);
    esi = MEM32(ecx + 4);
    edx = MEM32(esi + 0x60);
    MEM32(esp + 0x64) = edx;
    MEM32(esp + 0x88) = eax;
    eax = MEM32(esi + 0x64);
    MEM32(esp + 0x68) = eax;
    ecx = MEM32(esi + 0x68);
    MEM32(esp + 0x6C) = ecx;
    edx = MEM32(esi + 0x6C);
    MEM32(esp + 0x70) = edx;
    eax = MEM32(esi + 0xFC);
    MEM32(esp + 0x8C) = eax;
    ecx = MEM32(esi + 0x100);
    MEM32(esp + 0x90) = ecx;
    edx = MEM32(esi + 0x104);
    MEM32(esp + 0x94) = edx;
    ebp = MEM32(esi + 0x14);
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebp, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, edi);
    edi = MEM32(ebx + 0x18);
    MEM32(esp + 0x18) = edi;
    if (CMP_EQ(_fa, _fb)) goto loc_0011FACC; /* je: equal / zero */

loc_0011FA9F: ;
    eax = MEM32(ebp);
    ecx = MEM32(eax + 0x1C);
    edx = MEM32(ecx + 0x2C);
    PUSH32(esp, edx);
    edx = esp + 0x6C;
    ecx = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FAB4u); RECOMP_ABI_CALL(0x000D4A50u, sub_000D4A50); /* call 0x000D4A50 */

loc_0011FAB4: ;
    eax = MEM32(ebp);
    ecx = MEM32(eax + 0x1C);
    edx = MEM32(ecx + 0x2C);
    PUSH32(esp, edx);
    edx = esp + 0x94;
    ecx = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FACCu); RECOMP_ABI_CALL(0x000D4A10u, sub_000D4A10); /* call 0x000D4A10 */

loc_0011FACC: ;
    eax = MEM32(ebx + 0x14);
    ecx = MEM32(esp + 0x68);
    MEM32(eax + 0x20) = ecx;
    edx = MEM32(esp + 0x6C);
    MEM32(eax + 0x24) = edx;
    ecx = MEM32(esp + 0x70);
    MEM32(eax + 0x28) = ecx;
    edx = MEM32(esp + 0x74);
    _fb = (uint32_t)(0x20) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0x20)) >> 32) & 1);
    eax = eax + 0x20;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEM32(eax + 0xC) = edx;
    ecx = MEM32(esi + 0xFC);
    eax = MEM32(ebx + 0x14);
    MEM32(eax + 8) = ecx;
    edx = MEM32(esi + 0x100);
    MEM32(eax + 0xC) = edx;
    ecx = MEM32(esi + 0x104);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(8)) >> 32) & 1);
    eax = eax + 8;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEM32(eax + 8) = ecx;
    edx = MEM32(esi + 0x18);
    ebp = MEM32(ebx + 0x14);
    ecx = ZX8(MEM8(ebp + 0x9F));
    eax = ebp;
    MEM32(esp + 0x48) = 0x47800000;
    MEM32(esp + 0x4C) = 0x47800000;
    MEM32(esp + 0x50) = 0x47800000;
    MEM32(esp + 0x3C) = 0xC7800000u;
    MEM32(esp + 0x40) = 0xC7800000u;
    MEM32(esp + 0x44) = 0xC7800000u;
    SET_LO16(esi, MEM16(eax + 0x98));
    _fa = (uint32_t)(LO16(esi)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp LO16(esi), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0x64) = edx;
    MEM32(esp + 0x1C) = ecx;
    MEM32(esp + 0x20) = 0xFFFFFFFFu;
    MEM8(esp + 0x13) = 0;
    if (CMP_L(_fas, _fbs)) goto loc_0011FFD1; /* jl: less (signed <) */

loc_0011FB73: ;
    fp_push((double)SMEM32(edi + 0xBC)); /* fild */
    PUSH32(esp, ecx);
    fp_top() = RECOMP_FP_PC(fp_top() / (double)SMEM32(esp + 0x20)); /* fidiv dword ptr [esp + 0x20] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(0x225C3C)); /* fadd dword ptr [0x225c3c] */
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FB8Cu); RECOMP_ABI_CALL(0x000D41C0u, sub_000D41C0); /* call 0x000D41C0 */

loc_0011FB8C: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FB91u); RECOMP_ABI_CALL(0x00139AF0u, sub_00139AF0); /* call 0x00139AF0 */

loc_0011FB91: ;
    fp_push(MEMF(edi + 0x144)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x236E40)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x236e40] */
    MEM32(esp + 0x88) = eax;
    MEM32(esp + 0x2C) = eax;
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011FBDE; /* jne: not equal / not zero */

loc_0011FBAF: ;
    ecx = (uint32_t)(int32_t)SMEM16(edi + 0x14E);
    edx = (uint32_t)(int32_t)SMEM16(edi + 0x14C);
    _fa = ((int64_t)(int32_t)(ecx) * (int64_t)(int32_t)(edx) != (int64_t)(int32_t)((uint32_t)(ecx) * (uint32_t)(edx)));
    ecx = (uint32_t)((int32_t)ecx * (int32_t)edx);
    MEM32(esp + 0x30) = ecx;
    eax = esi;
    MEM32(esp + 0x14) = 0xFFFFFFE8u;
    fp_push((double)SMEM32(esp + 0x30)); /* fild */
    fp_top() = RECOMP_FP_PC(fp_top() / MEMF(edi + 0x144)); /* fdiv dword ptr [edi + 0x144] */
    MEMF(esp + 0x38) = (float)fp_top(); fp_pop(); /* fstp */
    goto loc_0011FBF6;

loc_0011FBDE: ;
    MEM32(esp + 0x38) = 0;
    eax = esi;
    MEM32(esp + 0x14) = 0xFFFFFFE8u;
    goto loc_0011FBF6;

loc_0011FBF2: ;
    eax = MEM32(esp + 0x30);

loc_0011FBF6: ;
    edi = SX16(LO16(eax));
    esi = edi;
    _fa = ((int64_t)(int32_t)(esi) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(esi) * (uint32_t)(0x38)));
    esi = (uint32_t)((int32_t)esi * (int32_t)0x38);
    ecx = eax;
    eax = MEM32(esp + 0x8C);
    _fb = (uint32_t)(MEM32(eax + 4)) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(MEM32(eax + 4))) >> 32) & 1);
    esi = esi + MEM32(eax + 4);
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    edx = MEM32(eax + 0x10);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    SET_LO16(eax, MEM16(esi + 0x34));
    fp_push(MEMF(esi + 0x2C)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(esi + 0x28)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [esi + 0x28] */
    if (((6) & 31u)) _cf = (int)(((uint32_t)(edi) >> ((32 - (((6) & 31u))) & 31u)) & 1u);
    edi = (uint32_t)(edi) << ((6) & 31u);
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    _fb = (uint32_t)(edx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edi) + (uint64_t)(edx)) >> 32) & 1);
    edi = edi + edx;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEM32(esp + 0x60) = ecx;
    MEM32(esp + 0x30) = eax;
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011FC53; /* jne: not equal / not zero */

loc_0011FC2D: ;
    esi = MEM32(ebx + 0x14);
    edx = esi + 0x9A;
    PUSH32(esp, edx);
    eax = esi + 0x98;
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    ecx = MEM32(esi + 0x40);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FC47u); RECOMP_ABI_CALL(0x0011E4D0u, sub_0011E4D0); /* call 0x0011E4D0 */

loc_0011FC47: ;
    MEM16(esi + 0x9C) = MEM16(esi + 0x9C) - 1;
    _fa = (uint32_t)(MEM16(esi + 0x9C)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fb = (_fa == 0x7FFFu); /* dec result/SF/OF; CF unchanged */
    goto loc_0011FF44;

loc_0011FC53: ;
    fp_push(MEMF(esi + 0x2C)); /* fld float */
    ecx = MEM32(edi);
    fp_top() = RECOMP_FP_PC(fp_top() / MEMF(esi + 0x28)); /* fdiv dword ptr [esi + 0x28] */
    MEMF(esp + 0x34) = (float)fp_top(); fp_pop(); /* fstp */
    fp_push(MEMF(esp + 0xA0)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(edi + 0x30)); /* fmul dword ptr [edi + 0x30] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(edi + 0x2C)); /* fadd dword ptr [edi + 0x2c] */
    MEMF(edi + 0x2C) = (float)fp_top(); fp_pop(); /* fstp */
    MEM32(esp + 0x54) = ecx;
    edx = MEM32(edi + 4);
    ecx = MEM32(esp + 0xA0);
    MEM32(esp + 0x58) = edx;
    eax = MEM32(edi + 8);
    PUSH32(esp, ecx);
    edx = esi + 0x1C;
    ecx = edi;
    MEM32(esp + 0x60) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FC93u); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */

loc_0011FC93: ;
    eax = MEM32(ebx + 0x110);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011FCB3; /* je: equal / zero */

loc_0011FC9D: ;
    PUSH32(esp, 0);
    ecx = eax;
    edx = MEM32(ecx);
    PUSH32(esp, edi);
    eax = esi + 0x1C;
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, eax);
    eax = MEM32(esp + 0xAC);
    PUSH32(esp, eax);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0xC); PUSH32(esp, 0x0011FCB3u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0011FCB0u); } /* indirect call */
    }

loc_0011FCB3: ;
    fp_push(MEMF(edi + 0x34)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x236E40)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x236e40] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011FD01; /* jne: not equal / not zero */

loc_0011FCC3: ;
    fp_push(MEMF(esi + 0x2C)); /* fld float */
    PUSH32(esp, ecx);
    fp_top() = RECOMP_FP_PC(fp_top() / MEMF(edi + 0x38)); /* fdiv dword ptr [edi + 0x38] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(0x22897C)); /* fmul dword ptr [0x22897c] */
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FCD8u); RECOMP_ABI_CALL(0x000D44D0u, sub_000D44D0); /* call 0x000D44D0 */

loc_0011FCD8: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(edi + 0x34)); /* fmul dword ptr [edi + 0x34] */
    edx = edi + 0xC;
    MEMF(esp + 0x24) = (float)fp_top(); fp_pop(); /* fstp */
    ecx = MEM32(esp + 0x24);
    PUSH32(esp, ecx);
    ecx = esp + 0x58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FCF0u); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */

loc_0011FCF0: ;
    edx = MEM32(esp + 0x24);
    PUSH32(esp, edx);
    edx = edi + 0x18;
    ecx = esp + 0x58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FD01u); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */

loc_0011FD01: ;
    fp_push(MEMF(esp + 0x38)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x236E40)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x236e40] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0011FD5F; /* jne: not equal / not zero */

loc_0011FD12: ;
    fp_push(MEMF(esp + 0x38)); /* fld float */
    PUSH32(esp, ecx);
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0x2C)); /* fmul dword ptr [esi + 0x2c] */
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FD22u); RECOMP_ABI_CALL(0x000D4080u, sub_000D4080); /* call 0x000D4080 */

loc_0011FD22: ;
    ecx = MEM32(esp + 0x18);
    ecx = (uint32_t)(int32_t)SMEM16(ecx + 0x14C);
    eax = SX16(LO16(eax));
    MEM32(esp + 0x24) = eax;
    edx = ((int32_t)eax < 0) ? 0xFFFFFFFF : 0; /* cdq */
    { int64_t _dividend = ((int64_t)(int32_t)edx << 32) | eax;
      eax = (uint32_t)((int32_t)(_dividend / (int32_t)ecx));
      edx = (uint32_t)((int32_t)(_dividend % (int32_t)ecx)); }
    eax = MEM32(esp + 0x24);
    MEM16(edi + 0x3C) = LO16(edx);
    edx = MEM32(esp + 0x18);
    ecx = (uint32_t)(int32_t)SMEM16(edx + 0x14C);
    edx = ((int32_t)eax < 0) ? 0xFFFFFFFF : 0; /* cdq */
    { int64_t _dividend = ((int64_t)(int32_t)edx << 32) | eax;
      eax = (uint32_t)((int32_t)(_dividend / (int32_t)ecx));
      edx = (uint32_t)((int32_t)(_dividend % (int32_t)ecx)); }
    edx = MEM32(esp + 0x18);
    ecx = (uint32_t)(int32_t)SMEM16(edx + 0x14E);
    edx = ((int32_t)eax < 0) ? 0xFFFFFFFF : 0; /* cdq */
    { int64_t _dividend = ((int64_t)(int32_t)edx << 32) | eax;
      eax = (uint32_t)((int32_t)(_dividend / (int32_t)ecx));
      edx = (uint32_t)((int32_t)(_dividend % (int32_t)ecx)); }
    MEM16(edi + 0x3E) = LO16(edx);

loc_0011FD5F: ;
    eax = MEM32(esp + 0x18);
    ecx = MEM32(eax + 0x108);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011FD96; /* je: equal / zero */

loc_0011FD6D: ;
    ecx = MEM32(esp + 0x34);
    PUSH32(esp, 1);
    edx = esp + 0x2C;
    PUSH32(esp, edx);
    PUSH32(esp, ecx);
    ecx = eax + 0x104;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FD84u); RECOMP_ABI_CALL(0x000CE130u, sub_000CE130); /* call 0x000CE130 */

loc_0011FD84: ;
    fp_push(MEMF(esp + 0x28)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esp + 0x64)); /* fmul dword ptr [esp + 0x64] */
    eax = MEM32(esp + 0x18);
    MEMF(esp + 0x28) = (float)fp_top(); fp_pop(); /* fstp */
    goto loc_0011FD9E;

loc_0011FD96: ;
    edx = MEM32(esp + 0x64);
    MEM32(esp + 0x28) = edx;

loc_0011FD9E: ;
    fp_push(MEMF(esp + 0x28)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(edi + 0x28)); /* fmul dword ptr [edi + 0x28] */
    MEMF(edi + 0x24) = (float)fp_top(); fp_pop(); /* fstp */
    ecx = MEM32(eax + 0x100);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011FDC9; /* je: equal / zero */

loc_0011FDB2: ;
    ecx = MEM32(esp + 0x34);
    PUSH32(esp, 1);
    PUSH32(esp, esi);
    PUSH32(esp, ecx);
    ecx = eax + 0xFC;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FDC5u); RECOMP_ABI_CALL(0x000CDB80u, sub_000CDB80); /* call 0x000CDB80 */

loc_0011FDC5: ;
    eax = MEM32(esp + 0x18);

loc_0011FDC9: ;
    ecx = MEM32(eax + 0xF8);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0011FDE9; /* je: equal / zero */

loc_0011FDD3: ;
    ecx = MEM32(esp + 0x34);
    PUSH32(esp, 1);
    edx = esi + 0xC;
    PUSH32(esp, edx);
    PUSH32(esp, ecx);
    ecx = eax + 0xF4;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FDE9u); RECOMP_ABI_CALL(0x000CE130u, sub_000CE130); /* call 0x000CE130 */

loc_0011FDE9: ;
    fp_push(MEMF(esi + 0xC)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C28)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c28] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0011FDFE; /* jp: parity */

loc_0011FDF9: ;
    MEM8(esp + 0x13) = 1;

loc_0011FDFE: ;
    edx = MEM32(esp + 0x54);
    fp_push(MEMF(esp + 0xA0)); /* fld float */
    MEM32(esi + 0x10) = edx;
    eax = MEM32(esp + 0x58);
    edx = MEM32(esp + 0x2C);
    MEM32(esi + 0x14) = eax;
    ecx = MEM32(esp + 0x5C);
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(esp + 0x88)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, MEM32(esp + 0x88) (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(esi + 0x18) = ecx;
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esi + 0x2C)); /* fadd dword ptr [esi + 0x2c] */
    MEMF(esi + 0x2C) = (float)fp_top(); fp_pop(); /* fstp */
    esi = MEM32(esp + 0x14);
    if (CMP_NE(_fa, _fb)) goto loc_0011FF01; /* jne: not equal / not zero */

loc_0011FE35: ;
    edx = MEM32(esp + 0x20);
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(0x18)) >> 32) & 1);
    esi = esi + 0x18;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    edx++;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0x20) = edx;
    MEM32(esp + 0x14) = esi;
    MEM32(esp + 0x2C) = 0;
    if (CMP_LE(_fas, _fbs)) goto loc_0011FEB4; /* jle: less or equal (signed <=) */

loc_0011FE51: ;
    ecx = MEM32(ebp + 0x90);
    eax = esp + 0x3C;
    PUSH32(esp, eax);
    ecx = ecx + esi + -24;
    edx = esp + 0x4C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FE69u); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_0011FE69: ;
    edx = MEM32(ebp + 0x90);
    PUSH32(esp, 0x3F000000);
    ecx = edx + esi + -24;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FE7Du); RECOMP_ABI_CALL(0x000D4A90u, sub_000D4A90); /* call 0x000D4A90 */

loc_0011FE7D: ;
    eax = esp + 0x3C;
    PUSH32(esp, eax);
    edx = esp + 0x4C;
    ecx = esp + 0x7C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FE8Fu); RECOMP_ABI_CALL(0x000D4820u, sub_000D4820); /* call 0x000D4820 */

loc_0011FE8F: ;
    ecx = MEM32(ebp + 0x90);
    edi = ecx + esi + -24;
    ecx = esp + 0x78;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FEA2u); RECOMP_ABI_CALL(0x000D4E40u, sub_000D4E40); /* call 0x000D4E40 */

loc_0011FEA2: ;
    edx = MEM32(ebx + 0x18);
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(0x225C3C)); /* fmul dword ptr [0x225c3c] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(edx + 0xF0)); /* fadd dword ptr [edx + 0xf0] */
    MEMF(edi + 0xC) = (float)fp_top(); fp_pop(); /* fstp */

loc_0011FEB4: ;
    eax = MEM32(ebp + 0x90);
    SET_LO16(ecx, MEM16(esp + 0x60));
    MEM16(eax + esi + 0x10) = LO16(ecx);
    edx = MEM32(ebp + 0x90);
    MEM16(edx + esi + 0x14) = 0;
    MEM32(esp + 0x48) = 0x47800000;
    MEM32(esp + 0x4C) = 0x47800000;
    MEM32(esp + 0x50) = 0x47800000;
    MEM32(esp + 0x3C) = 0xC7800000u;
    MEM32(esp + 0x40) = 0xC7800000u;
    MEM32(esp + 0x44) = 0xC7800000u;

loc_0011FF01: ;
    eax = MEM32(ebp + 0x90);
    SET_LO16(ecx, MEM16(esp + 0x60));
    MEM16(eax + esi + 0x12) = LO16(ecx);
    edx = MEM32(ebp + 0x90);
    MEM16(edx + esi + 0x14) = MEM16(edx + esi + 0x14) + 1;
    _fa = (uint32_t)(MEM16(edx + esi + 0x14)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fb = (_fa == 0x8000u); /* inc result/SF/OF; CF unchanged */
    eax = edx + esi + 0x14;
    MEM32(esp + 0x2C) = MEM32(esp + 0x2C) + 1;
    _fa = (uint32_t)(MEM32(esp + 0x2C)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    eax = esp + 0x54;
    edx = esp + 0x48;
    PUSH32(esp, eax);
    ecx = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FF34u); RECOMP_ABI_CALL(0x000D50D0u, sub_000D50D0); /* call 0x000D50D0 */

loc_0011FF34: ;
    ecx = esp + 0x54;
    edx = esp + 0x3C;
    PUSH32(esp, ecx);
    ecx = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FF44u); RECOMP_ABI_CALL(0x000D5120u, sub_000D5120); /* call 0x000D5120 */

loc_0011FF44: ;
    _fa = (uint32_t)(MEM16(esp + 0x30)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp MEM16(esp + 0x30), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_GE(_fas, _fbs)) goto loc_0011FBF2; /* jge: greater or equal (signed >=) */

loc_0011FF50: ;
    eax = MEM32(esp + 0x20);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_L(_fas, _fbs)) goto loc_0011FFC4; /* jl: less (signed <) */

loc_0011FF58: ;
    edx = MEM32(ebp + 0x90);
    esi = eax + eax * 2;
    if (((3) & 31u)) _cf = (int)(((uint32_t)(esi) >> ((32 - (((3) & 31u))) & 31u)) & 1u);
    esi = (uint32_t)(esi) << ((3) & 31u);
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    _fa = (uint32_t)(MEM16(esi + edx + 0x14)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp MEM16(esi + edx + 0x14), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    ecx = esi + edx;
    if (CMP_EQ(_fa, _fb)) goto loc_0011FFC4; /* je: equal / zero */

loc_0011FF6F: ;
    eax = esp + 0x3C;
    PUSH32(esp, eax);
    edx = esp + 0x4C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FF7Du); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_0011FF7D: ;
    ecx = MEM32(ebp + 0x90);
    PUSH32(esp, 0x3F000000);
    _fb = (uint32_t)(esi) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(esi)) >> 32) & 1);
    ecx = ecx + esi;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FF8Fu); RECOMP_ABI_CALL(0x000D4A90u, sub_000D4A90); /* call 0x000D4A90 */

loc_0011FF8F: ;
    ecx = esp + 0x3C;
    PUSH32(esp, ecx);
    edx = esp + 0x4C;
    ecx = esp + 0x7C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FFA1u); RECOMP_ABI_CALL(0x000D4820u, sub_000D4820); /* call 0x000D4820 */

loc_0011FFA1: ;
    edi = MEM32(ebp + 0x90);
    ecx = esp + 0x78;
    _fb = (uint32_t)(esi) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edi) + (uint64_t)(esi)) >> 32) & 1);
    edi = edi + esi;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0011FFB2u); RECOMP_ABI_CALL(0x000D4E40u, sub_000D4E40); /* call 0x000D4E40 */

loc_0011FFB2: ;
    edx = MEM32(ebx + 0x18);
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(0x225C3C)); /* fmul dword ptr [0x225c3c] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(edx + 0xF0)); /* fadd dword ptr [edx + 0xf0] */
    MEMF(edi + 0xC) = (float)fp_top(); fp_pop(); /* fstp */

loc_0011FFC4: ;
    eax = MEM32(ebx + 0x4C);
    ecx = MEM32(esp + 0x1C);
    _cf = 0; /* logical op clears CF */
    eax = eax | 4;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    MEM32(ebx + 0x4C) = eax;

loc_0011FFD1: ;
    esi = MEM32(esp + 0x20);
    esi++;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_00120002; /* jge: greater or equal (signed >=) */

loc_0011FFDA: ;
    eax = esi + esi * 2;
    if (((3) & 31u)) _cf = (int)(((uint32_t)(eax) >> ((32 - (((3) & 31u))) & 31u)) & 1u);
    eax = (uint32_t)(eax) << ((3) & 31u);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    _fb = (uint32_t)(esi) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(ecx) < (uint32_t)(esi));
    ecx = ecx - esi;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    _cf = 0; /* xor clears CF */
    edi = 0; /* xor self */
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */

loc_0011FFE4: ;
    edx = MEM32(ebp + 0x90);
    MEM16(edx + eax + 0x14) = LO16(edi);
    edx = MEM32(ebp + 0x90);
    MEM16(edx + eax + 0x10) = 0xFFFF;
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0x18)) >> 32) & 1);
    eax = eax + 0x18;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx--;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    if ((_fa != 0)) goto loc_0011FFE4; /* jne: not equal / not zero */

loc_00120002: ;
    eax = MEM32(ebx + 0x18);
    _fa = (uint32_t)(MEM32(eax + 0xB8)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x10000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(eax + 0xB8), 0x10000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_00120104; /* jne: not equal / not zero */

loc_00120015: ;
    _fa = (uint32_t)(MEM8(ebx + 0x4C)) & 0xFFu; _fb = (uint32_t)(0x10) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(ebx + 0x4C), 0x10 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0012002D; /* je: equal / zero */

loc_0012001B: ;
    edx = ebx + 0x70;
    ecx = ebx + 0xB0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120029u); RECOMP_ABI_CALL(0x000D69B0u, sub_000D69B0); /* call 0x000D69B0 */

loc_00120029: ;
    _cf = 0; /* logical op clears CF */
    MEM32(ebx + 0x4C) = MEM32(ebx + 0x4C) & 0xFFFFFFEFu;
    _fa = (uint32_t)(MEM32(ebx + 0x4C)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */

loc_0012002D: ;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    edi = ebx + 0xB0;
    if (CMP_LE(_fas, _fbs)) goto loc_001200EA; /* jle: less or equal (signed <=) */

loc_0012003B: ;
    MEM32(esp + 0x14) = 0;
    MEM32(esp + 0x1C) = esi;
    goto loc_00120050;

loc_00120050: ;
    fp_push(MEMF(edi + 8)); /* fld float */
    ecx = MEM32(esp + 0x14);
    fp_push(MEMF(edi + 4)); /* fld float */
    esi = MEM32(ebp + 0x90);
    fp_push(MEMF(edi)); /* fld float */
    PUSH32(esp, ecx);
    { double _t = fp_top(); fp_push(_t); } /* fld st(0) */
    _fb = (uint32_t)(ecx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(ecx)) >> 32) & 1);
    esi = esi + ecx;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    fp_top() = RECOMP_FP_PC(fp_top() * fp_st1()); /* fmul st(1) */
    { double _t = g_fp_stack[(g_fp_top + 2) & 7]; fp_push(_t); } /* fld st(2) */
    fp_top() = RECOMP_FP_PC(fp_top() * g_fp_stack[(g_fp_top + 3) & 7]); /* fmul st(3) */
    fp_st1() = RECOMP_FP_PC(fp_st1() + fp_top()); fp_pop(); /* faddp st(1) */
    { double _t = g_fp_stack[(g_fp_top + 3) & 7]; fp_push(_t); } /* fld st(3) */
    fp_top() = RECOMP_FP_PC(fp_top() * g_fp_stack[(g_fp_top + 4) & 7]); /* fmul st(4) */
    fp_st1() = RECOMP_FP_PC(fp_st1() + fp_top()); fp_pop(); /* faddp st(1) */
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    fp_pop(); /* fstp st(0) */
    fp_pop(); /* fstp st(0) */
    fp_pop(); /* fstp st(0) */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120083u); RECOMP_ABI_CALL(0x000D4160u, sub_000D4160); /* call 0x000D4160 */

loc_00120083: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0xC)); /* fmul dword ptr [esi + 0xc] */
    PUSH32(esp, edi);
    edx = esi;
    ecx = esp + 0x7C;
    MEMF(esp + 0x88) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120099u); RECOMP_ABI_CALL(0x000D68C0u, sub_000D68C0); /* call 0x000D68C0 */

loc_00120099: ;
    ecx = MEM32(esp + 0x78);
    eax = MEM32(esp + 0x80);
    edx = MEM32(esp + 0x7C);
    MEM32(esi) = ecx;
    ecx = MEM32(esp + 0x84);
    MEM32(esi + 0xC) = ecx;
    ecx = MEM32(esp + 0x14);
    MEM32(esi + 8) = eax;
    eax = MEM32(esp + 0x1C);
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0x18)) >> 32) & 1);
    ecx = ecx + 0x18;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    eax--;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    MEM32(esi + 4) = edx;
    MEM32(esp + 0x14) = ecx;
    MEM32(esp + 0x1C) = eax;
    if ((_fa != 0)) goto loc_00120050; /* jne: not equal / not zero */

loc_001200D0: ;
    edx = MEM32(ebx + 0x14);
    SET_LO8(eax, MEM8(esp + 0x13));
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebp);
    MEM8(edx + 0x9E) = LO8(eax);
    POP32(esp, ebx);
    _fb = (uint32_t)(0x8C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x8C)) >> 32) & 1);
    esp = esp + 0x8C;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_001200EA: ;
    ecx = MEM32(ebx + 0x14);
    SET_LO8(edx, MEM8(esp + 0x13));
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebp);
    MEM8(ecx + 0x9E) = LO8(edx);
    POP32(esp, ebx);
    _fb = (uint32_t)(0x8C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x8C)) >> 32) & 1);
    esp = esp + 0x8C;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_00120104: ;
    eax = MEM32(ebx + 0x14);
    SET_LO8(ecx, MEM8(esp + 0x13));
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebp);
    MEM8(eax + 0x9E) = LO8(ecx);
    POP32(esp, ebx);
    _fb = (uint32_t)(0x8C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x8C)) >> 32) & 1);
    esp = esp + 0x8C;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_00120120
 * Original: 0x00120120 - 0x00120139 (25 bytes, 8 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120120(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00120120: ;
    PUSH32(esp, esi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120128u); RECOMP_ABI_CALL(0x0011D260u, sub_0011D260); /* call 0x0011D260 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00120128: ;
    MEM32(esi) = 0x236E58;
    MEM32(esi + 0x44) = 0;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00120140
 * Original: 0x00120140 - 0x0012015B (27 bytes, 8 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120140(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00120140: ;
    eax = MEM32(esp + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x55BBDC66) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x55BBDC66 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00120150; /* jne: not equal / not zero */

loc_0012014B: ;
    SET_LO8(eax, 1);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

loc_00120150: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xFD21D593u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xFD21D593u (32-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_00120160
 * Original: 0x00120160 - 0x00120166 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120160(void)
{
    int _cf = 0; /* carry flag */

loc_00120160: ;
    eax = 0x55BBDC66;
    esp += 4; return; /* ret */

}

/**
 * sub_00120170
 * Original: 0x00120170 - 0x0012017B (11 bytes, 2 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120170(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00120170: ;
    MEM32(ecx) = 0x236E58;
    g_seh_ebp = ebp; sub_0011D2C0(); return; /* tail jmp 0x0011D2C0 */

}

/**
 * sub_00120180
 * Original: 0x00120180 - 0x0012018C (12 bytes, 2 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120180(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00120180: ;
    MEM32(ecx + 0x44) = 0;
    g_seh_ebp = ebp; sub_0011CCD0(); return; /* tail jmp 0x0011CCD0 */

}

/**
 * sub_00120190
 * Original: 0x00120190 - 0x001201B4 (36 bytes, 12 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120190(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00120190: ;
    PUSH32(esp, esi);
    esi = ecx;
    MEM32(esi) = 0x236E58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012019Eu); RECOMP_ABI_CALL(0x0011D2C0u, sub_0011D2C0); /* call 0x0011D2C0 */

loc_0012019E: ;
    _fa = (uint32_t)(MEM8(esp + 8)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 8), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_001201AE; /* je: equal / zero */

loc_001201A5: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001201ABu); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_001201AB: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_001201AE: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_001201C0
 * Original: 0x001201C0 - 0x001202CE (270 bytes, 83 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001201C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001201C0: ;
    _fb = (uint32_t)(0x14) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x14));
    esp = esp - 0x14;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, edi);
    edi = ecx;
    eax = MEM32(edi + 0x3C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_001202C9; /* je: equal / zero */

loc_001201D1: ;
    eax = MEM32(edi + 0x44);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_001202C9; /* je: equal / zero */

loc_001201DC: ;
    eax = MEM32(edi + 8);
    PUSH32(esp, esi);
    esi = MEM32(edi + 0x2C);
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0xC) = eax;
    MEM32(edi + 0x30) = esi;
    MEM32(esp + 8) = 0;
    if (CMP_EQ(_fa, _fb)) goto loc_001202C8; /* je: equal / zero */

loc_001201FA: ;
    PUSH32(esp, ebp);
    ebp = edi + 0x48;
    PUSH32(esp, ebx);
    /* nop */

loc_00120200: ;
    ecx = MEM32(esp + 0x10);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(edi + 0x3C)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, MEM32(edi + 0x3C) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_001202C6; /* jge: greater or equal (signed >=) */

loc_0012020D: ;
    edx = MEM32(ebp);
    eax = MEM32(edi + 0x44);
    _fa = ((int64_t)(int32_t)(edx) * (int64_t)(int32_t)(0xF0) != (int64_t)(int32_t)((uint32_t)(edx) * (uint32_t)(0xF0)));
    edx = (uint32_t)((int32_t)edx * (int32_t)0xF0);
    ecx = MEM32(eax + 0x4C);
    eax = edx + ecx + 0x80;
    edx = MEM32(eax);
    MEM32(esp + 0x18) = edx;
    ecx = MEM32(eax + 4);
    MEM32(esp + 0x1C) = ecx;
    edx = MEM32(eax + 8);
    eax = MEM32(esp + 0x14);
    _fa = (uint32_t)(MEM32(eax + 0xC)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x10000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(eax + 0xC), 0x10000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0x20) = edx;
    if (TEST_Z(_fa, _fb)) goto loc_0012025B; /* je: equal / zero */

loc_00120244: ;
    ecx = MEM32(esp + 0x18);
    MEM32(esi + 0xC) = ecx;
    edx = MEM32(esp + 0x1C);
    MEM32(esi + 0x10) = edx;
    eax = MEM32(esp + 0x20);
    MEM32(esi + 0x14) = eax;
    goto loc_00120286;

loc_0012025B: ;
    ecx = MEM32(edi + 4);
    _fb = (uint32_t)(0xEC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0xEC)) >> 32) & 1);
    ecx = ecx + 0xEC;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ebx = esi + 0xC;
    PUSH32(esp, ecx);
    edx = esp + 0x1C;
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120273u); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_00120273: ;
    edx = MEM32(edi + 4);
    _fb = (uint32_t)(0xE0) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0xE0)) >> 32) & 1);
    edx = edx + 0xE0;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, edx);
    edx = ebx;
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120286u); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_00120286: ;
    eax = MEM32(edi + 4);
    ecx = MEM32(eax + 0xEC);
    _fb = (uint32_t)(0xEC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0xEC)) >> 32) & 1);
    eax = eax + 0xEC;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEM32(esi + 0x18) = ecx;
    edx = MEM32(eax + 4);
    MEM32(esi + 0x1C) = edx;
    ecx = MEM32(eax + 8);
    MEM32(esi + 0x20) = ecx;
    edx = MEM32(eax + 0xC);
    MEM32(esi + 0x24) = edx;
    eax = MEM32(edi + 0x30);
    edx = MEM32(esp + 0x10);
    esi = MEM32(eax + 0x28);
    edx++;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ebp) + (uint64_t)(4)) >> 32) & 1);
    ebp = ebp + 4;
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(edi + 0x30) = esi;
    MEM32(esp + 0x10) = edx;
    if (CMP_NE(_fa, _fb)) goto loc_00120200; /* jne: not equal / not zero */

loc_001202C6: ;
    POP32(esp, ebx);
    POP32(esp, ebp);

loc_001202C8: ;
    POP32(esp, esi);

loc_001202C9: ;
    POP32(esp, edi);
    _fb = (uint32_t)(0x14) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x14)) >> 32) & 1);
    esp = esp + 0x14;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001202D0
 * Original: 0x001202D0 - 0x0012047C (428 bytes, 157 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: standard_frame
 */
void sub_001202D0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* prologue saves caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_001202D0: ;
    PUSH32(esp, ebp);
    ebp = esp;
    g_ebp = ebp; /* publish frame for frameless callees */
    g_seh_ebp = ebp;
    _fb = (uint32_t)(0x14) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x14));
    esp = esp - 0x14;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 4);
    ebx = MEM32(esi + 8);
    MEM32(esi + 0x3C) = 0;
    eax = MEM32(eax + 0x14);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, edi);
    MEM32(ebp + -4) = ebx;
    MEM32(ebp + -20) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_001202FA; /* je: equal / zero */

loc_001202F5: ;
    eax = MEM32(eax + 0x28);
    goto loc_001202FC;

loc_001202FA: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */

loc_001202FC: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x44) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_0012046B; /* je: equal / zero */

loc_00120307: ;
    SET_LO16(eax, MEM16(eax + 0x48));
    _fa = (uint32_t)(LO16(eax)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp LO16(eax), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0012046B; /* je: equal / zero */

loc_00120314: ;
    edi = ZX16(LO16(eax));
    eax = edi * 4;
    _fb = (uint32_t)(3) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(3)) >> 32) & 1);
    eax = eax + 3;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _cf = 0; /* logical op clears CF */
    eax = eax & 0xFFFFFFFCu;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120329u); RECOMP_ABI_CALL(0x00139D50u, sub_00139D50); /* call 0x00139D50 */

loc_00120329: ;
    ebx = MEM32(ebx + 0x50);
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebx, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    ecx = esp;
    MEM32(ebp + -16) = ecx;
    if (CMP_EQ(_fa, _fb)) goto loc_001203FF; /* je: equal / zero */

loc_0012033B: ;
    ecx = MEM32(ebp + -4);
    SET_LO8(eax, MEM8(ecx + 0x54));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00120392; /* je: equal / zero */

loc_00120345: ;
    _fa = (uint32_t)(MEM32(ebx)) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(ebx), edx (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(ebp + -12) = edx;
    if (CMP_LE(_fas, _fbs)) goto loc_0012041F; /* jle: less or equal (signed <=) */

loc_00120350: ;
    edi = ebx + 4;

loc_00120353: ;
    eax = MEM32(ebp + -4);
    edx = MEM32(esi + 0x3C);
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(eax + 0x4C)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, MEM32(eax + 0x4C) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_0012041F; /* jge: greater or equal (signed >=) */

loc_00120362: ;
    ecx = MEM32(edi);
    PUSH32(esp, ecx);
    ecx = MEM32(esi + 0x44);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012036Du); RECOMP_ABI_CALL(0x000E17E0u, sub_000E17E0); /* call 0x000E17E0 */

loc_0012036D: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_L(_fas, _fbs)) goto loc_0012037D; /* jl: less (signed <) */

loc_00120371: ;
    edx = MEM32(esi + 0x3C);
    ecx = MEM32(ebp + -16);
    MEM32(ecx + edx * 4) = eax;
    MEM32(esi + 0x3C) = MEM32(esi + 0x3C) + 1;
    _fa = (uint32_t)(MEM32(esi + 0x3C)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */

loc_0012037D: ;
    eax = MEM32(ebp + -12);
    ecx = MEM32(ebx);
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edi) + (uint64_t)(4)) >> 32) & 1);
    edi = edi + 4;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(ebp + -12) = eax;
    if (CMP_L(_fas, _fbs)) goto loc_00120353; /* jl: less (signed <) */

loc_0012038D: ;
    goto loc_0012041F;

loc_00120392: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(ebp + -8) = edx;
    if (CMP_LE(_fas, _fbs)) goto loc_0012041F; /* jle: less or equal (signed <=) */

loc_0012039D: ;
    MEM32(ebp + -12) = edx;

loc_001203A0: ;
    edx = MEM32(ebp + -4);
    eax = MEM32(esi + 0x3C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(edx + 0x4C)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, MEM32(edx + 0x4C) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_0012041F; /* jge: greater or equal (signed >=) */

loc_001203AB: ;
    eax = MEM32(esi + 0x44);
    ecx = MEM32(ebp + -12);
    eax = MEM32(eax + 0x4C);
    edx = MEM32(ebx);
    _fb = (uint32_t)(ecx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(ecx)) >> 32) & 1);
    eax = eax + ecx;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _cf = 0; /* xor clears CF */
    ecx = 0; /* xor self */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_001203D0; /* jle: less or equal (signed <=) */

loc_001203BE: ;
    eax = MEM32(eax + 4);
    edi = ebx + 4;

loc_001203C4: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(edi)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, MEM32(edi) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_001203DF; /* je: equal / zero */

loc_001203C8: ;
    ecx++;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edi) + (uint64_t)(4)) >> 32) & 1);
    edi = edi + 4;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_001203C4; /* jl: less (signed <) */

loc_001203D0: ;
    eax = MEM32(esi + 0x3C);
    ecx = MEM32(ebp + -16);
    edx = MEM32(ebp + -8);
    MEM32(ecx + eax * 4) = edx;
    MEM32(esi + 0x3C) = MEM32(esi + 0x3C) + 1;
    _fa = (uint32_t)(MEM32(esi + 0x3C)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */

loc_001203DF: ;
    edx = MEM32(ebp + -12);
    ecx = MEM32(esi + 0x44);
    eax = MEM32(ebp + -8);
    _fb = (uint32_t)(0xF0) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0xF0)) >> 32) & 1);
    edx = edx + 0xF0;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEM32(ebp + -12) = edx;
    edx = ZX16(MEM16(ecx + 0x48));
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(ebp + -8) = eax;
    if (CMP_L(_fas, _fbs)) goto loc_001203A0; /* jl: less (signed <) */

loc_001203FD: ;
    goto loc_0012041F;

loc_001203FF: ;
    eax = MEM32(ebp + -4);
    eax = MEM32(eax + 0x4C);
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_LE(_fas, _fbs)) goto loc_0012040B; /* jle: less or equal (signed <=) */

loc_00120409: ;
    edi = eax;

loc_0012040B: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(esi + 0x3C) = edi;
    if (CMP_LE(_fas, _fbs)) goto loc_0012041F; /* jle: less or equal (signed <=) */

loc_00120414: ;
    MEM32(ecx + eax * 4) = eax;
    edx = MEM32(esi + 0x3C);
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_00120414; /* jl: less (signed <) */

loc_0012041F: ;
    ecx = MEM32(esi + 0x3C);
    eax = 0x20;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_LE(_fas, _fbs)) goto loc_0012042E; /* jle: less or equal (signed <=) */

loc_0012042B: ;
    MEM32(esi + 0x3C) = eax;

loc_0012042E: ;
    eax = MEM32(esi + 0x3C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00120459; /* je: equal / zero */

loc_00120435: ;
    edx = MEM32(ebp + -16);
    ecx = eax * 4;
    PUSH32(esp, ecx);
    ecx = esi + 0x48;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120448u); RECOMP_ABI_CALL(0x000D5200u, sub_000D5200); /* call 0x000D5200 */

loc_00120448: ;
    eax = MEM32(esi);
    ecx = esi;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x14); PUSH32(esp, 0x0012044Fu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0012044Cu); } /* indirect call */
    }
    _cf = g_eflags & 1u; /* callee carry */

loc_0012044F: ;
    esp = ebp + -32;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);
    esp = ebp;
    POP32(esp, ebp);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_00120459: ;
    edx = MEM32(ebp + -20);
    ecx = MEM32(edx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120463u); RECOMP_ABI_CALL(0x000E5850u, sub_000E5850); /* call 0x000E5850 */

loc_00120463: ;
    ecx = MEM32(ebp + -4);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012046Bu); RECOMP_ABI_CALL(0x000E5850u, sub_000E5850); /* call 0x000E5850 */

loc_0012046B: ;
    eax = MEM32(esi);
    ecx = esi;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x14); PUSH32(esp, 0x00120472u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0012046Fu); } /* indirect call */
    }
    _cf = g_eflags & 1u; /* callee carry */

loc_00120472: ;
    esp = ebp + -32;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);
    esp = ebp;
    POP32(esp, ebp);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00120480
 * Original: 0x00120480 - 0x001204E3 (99 bytes, 21 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120480(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00120480: ;
    PUSH32(esp, esi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120488u); RECOMP_ABI_CALL(0x0011EDC0u, sub_0011EDC0); /* call 0x0011EDC0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00120488: ;
    MEM32(esi) = 0x236E88;
    eax = MEM32(0x2509CC);
    MEM32(esi + 0x130) = eax;
    ecx = MEM32(0x2509D0);
    MEM32(esi + 0x134) = ecx;
    edx = MEM32(0x2509D4);
    MEM32(esi + 0x138) = edx;
    eax = MEM32(0x2509D8);
    MEM32(esi + 0x13C) = eax;
    ecx = MEM32(0x278BEC);
    MEM32(esi + 0x140) = ecx;
    edx = MEM32(0x278BF0);
    MEM32(esi + 0x144) = edx;
    eax = MEM32(0x278BF4);
    MEM32(esi + 0x148) = eax;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001204F0
 * Original: 0x001204F0 - 0x0012050B (27 bytes, 8 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001204F0(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_001204F0: ;
    eax = MEM32(esp + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x82DA9DCDu) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x82DA9DCDu (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00120500; /* jne: not equal / not zero */

loc_001204FB: ;
    SET_LO8(eax, 1);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

loc_00120500: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x501C9BF4) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x501C9BF4 (32-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_00120510
 * Original: 0x00120510 - 0x00120516 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120510(void)
{
    int _cf = 0; /* carry flag */

loc_00120510: ;
    eax = 0x82DA9DCDu;
    esp += 4; return; /* ret */

}

/**
 * sub_00120520
 * Original: 0x00120520 - 0x0012052B (11 bytes, 2 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120520(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00120520: ;
    MEM32(ecx) = 0x236E88;
    g_seh_ebp = ebp; sub_0011F3B0(); return; /* tail jmp 0x0011F3B0 */

}

/**
 * sub_00120530
 * Original: 0x00120530 - 0x00120554 (36 bytes, 12 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120530(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00120530: ;
    PUSH32(esp, esi);
    esi = ecx;
    MEM32(esi) = 0x236E88;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012053Eu); RECOMP_ABI_CALL(0x0011F3B0u, sub_0011F3B0); /* call 0x0011F3B0 */

loc_0012053E: ;
    _fa = (uint32_t)(MEM8(esp + 8)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 8), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0012054E; /* je: equal / zero */

loc_00120545: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012054Bu); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_0012054B: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_0012054E: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_00120560
 * Original: 0x00120560 - 0x00120953 (1011 bytes, 272 insns)
 * Category: game_vtable
 * CC: thiscall, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120560(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00120560: ;
    _fb = (uint32_t)(0x6C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x6C));
    esp = esp - 0x6C;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, esi);
    esi = ecx;
    ecx = MEM32(0x28590C);
    edx = MEM32(esi + 0x14);
    eax = MEM32(esi + 0x18);
    MEM32(esp + 0x14) = ecx;
    ecx = (uint32_t)(int32_t)SMEM16(edx + 0x9C);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(eax + 0xBC)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, MEM32(eax + 0xBC) (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(esp + 4) = eax;
    MEM32(esp + 0x10) = ecx;
    if (CMP_GE(_fas, _fbs)) goto loc_0012094C; /* jge: greater or equal (signed >=) */

loc_00120591: ;
    eax = MEM32(eax + 0x130);
    PUSH32(esp, ebx);
    PUSH32(esp, ebp);
    PUSH32(esp, edi);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001205A0u); RECOMP_ABI_CALL(0x000D4160u, sub_000D4160); /* call 0x000D4160 */

loc_001205A0: ;
    MEMF(esp + 0x24) = (float)fp_top(); fp_pop(); /* fstp */
    eax = MEM32(esi + 0x10);
    ebp = MEM32(eax + 0x2C);
    _fb = (uint32_t)(0x2C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0x2C)) >> 32) & 1);
    eax = eax + 0x2C;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEM32(eax + 4) = ebp;
    eax = MEM32(esp + 0x1C);
    ecx = MEM32(esi + 0x14);
    ebx = (uint32_t)(int32_t)SMEM16(ecx + 0x9A);
    MEM32(esp + 0x18) = ebp;
    edi = ebp + 0xC;
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ebp) + (uint64_t)(0x18)) >> 32) & 1);
    ebp = ebp + 0x18;
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_001206E7; /* je: equal / zero */

loc_001205D0: ;
    edx = esi + 0x140;
    PUSH32(esp, edx);
    edx = edi;
    ecx = esp + 0x38;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001205E2u); RECOMP_ABI_CALL(0x000D4820u, sub_000D4820); /* call 0x000D4820 */

loc_001205E2: ;
    ecx = esp + 0x34;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001205EBu); RECOMP_ABI_CALL(0x000D4EA0u, sub_000D4EA0); /* call 0x000D4EA0 */

loc_001205EB: ;
    MEMF(esp + 0x14) = (float)fp_top(); /* fst */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x236E80)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x236e80] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if ((!RECOMP_PARITY8((_fa) & (_fb)))) goto loc_00120949; /* jnp: not parity */

loc_00120600: ;
    eax = MEM32(esp + 0x10);
    fp_push(MEMF(esp + 0x14)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(eax + 0x12C)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [eax + 0x12c] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_00120949; /* je: equal / zero */

loc_00120619: ;
    ecx = MEM32(esp + 0x14);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120623u); RECOMP_ABI_CALL(0x000D4160u, sub_000D4160); /* call 0x000D4160 */

loc_00120623: ;
    MEMF(esp + 0x14) = (float)fp_top(); fp_pop(); /* fstp */
    edx = MEM32(esi + 0x130);
    ecx = MEM32(esi + 0x138);
    eax = MEM32(esi + 0x134);
    MEM32(esp + 0x40) = edx;
    edx = MEM32(esi + 0x13C);
    MEM32(esp + 0x48) = ecx;
    ecx = MEM32(ebp + 4);
    MEM32(esp + 0x44) = eax;
    eax = MEM32(ebp);
    MEM32(esp + 0x4C) = edx;
    edx = MEM32(ebp + 8);
    MEM32(esp + 0x60) = ecx;
    ecx = esp + 0x40;
    MEM32(esp + 0x5C) = eax;
    eax = MEM32(ebp + 0xC);
    MEM32(esp + 0x64) = edx;
    PUSH32(esp, ecx);
    edx = esp + 0x60;
    ecx = esp + 0x70;
    MEM32(esp + 0x6C) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012067Du); RECOMP_ABI_CALL(0x000D4860u, sub_000D4860); /* call 0x000D4860 */

loc_0012067D: ;
    ecx = esp + 0x6C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120686u); RECOMP_ABI_CALL(0x000D4EC0u, sub_000D4EC0); /* call 0x000D4EC0 */

loc_00120686: ;
    _fa = (uint32_t)(MEM32(esp + 0x1C)) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(esp + 0x1C), 1 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_001206E5; /* je: equal / zero */

loc_0012068D: ;
    fp_push(MEMF(esp + 0x14)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(esp + 0x24)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [esp + 0x24] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_001206E5; /* je: equal / zero */

loc_0012069C: ;
    edx = MEM32(esp + 0x10);
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(edx + 0x134)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [edx + 0x134] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_001206E7; /* je: equal / zero */

loc_001206AD: ;
    ecx = MEM32(esp + 0x20);
    edx = MEM32(ecx + 4);
    eax = ebx;
    _fa = ((int64_t)(int32_t)(eax) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(eax) * (uint32_t)(0x38)));
    eax = (uint32_t)((int32_t)eax * (int32_t)0x38);
    eax = eax + edx + 0x10;
    PUSH32(esp, eax);
    edx = edi;
    ecx = esp + 0x44;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001206C9u); RECOMP_ABI_CALL(0x000D4820u, sub_000D4820); /* call 0x000D4820 */

loc_001206C9: ;
    edx = esp + 0x34;
    ecx = esp + 0x40;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001206D6u); RECOMP_ABI_CALL(0x000D4DD0u, sub_000D4DD0); /* call 0x000D4DD0 */

loc_001206D6: ;
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x2294C4)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x2294c4] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0012075C; /* jp: parity */

loc_001206E3: ;
    goto loc_001206E7;

loc_001206E5: ;
    fp_pop(); /* fstp st(0) */

loc_001206E7: ;
    ecx = MEM32(edi);
    MEM32(esi + 0x140) = ecx;
    edx = MEM32(edi + 4);
    MEM32(esi + 0x144) = edx;
    eax = MEM32(edi + 8);
    MEM32(esi + 0x148) = eax;
    ecx = MEM32(ebp);
    MEM32(esi + 0x130) = ecx;
    edx = MEM32(ebp + 4);
    MEM32(esi + 0x134) = edx;
    eax = MEM32(ebp + 8);
    MEM32(esi + 0x138) = eax;
    ecx = MEM32(ebp + 0xC);
    MEM32(esi + 0x13C) = ecx;
    edi = MEM32(esi + 0x14);
    ecx = MEM32(esp + 0x84);
    edx = edi + 0x9A;
    PUSH32(esp, edx);
    eax = edi + 0x98;
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    ecx = MEM32(edi + 0x40);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120746u); RECOMP_ABI_CALL(0x0011E430u, sub_0011E430); /* call 0x0011E430 */

loc_00120746: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_L(_fas, _fbs)) goto loc_00120751; /* jl: less (signed <) */

loc_0012074A: ;
    MEM16(edi + 0x9C) = MEM16(edi + 0x9C) + 1;
    _fa = (uint32_t)(MEM16(edi + 0x9C)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fb = (_fa == 0x8000u); /* inc result/SF/OF; CF unchanged */

loc_00120751: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xFFFFFFFFu) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xFFFFFFFFu (32-bit) */
    _cf = (int)(_fa < _fb);
    ebx = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_00120949; /* je: equal / zero */

loc_0012075C: ;
    eax = MEM32(esp + 0x20);
    ecx = MEM32(eax + 4);
    edi = ebx;
    _fa = ((int64_t)(int32_t)(edi) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(edi) * (uint32_t)(0x38)));
    edi = (uint32_t)((int32_t)edi * (int32_t)0x38);
    _fb = (uint32_t)(ecx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edi) + (uint64_t)(ecx)) >> 32) & 1);
    edi = edi + ecx;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx = MEM32(eax + 0x10);
    if (((4) & 31u)) _cf = (int)(((uint32_t)(ebx) >> ((32 - (((4) & 31u))) & 31u)) & 1u);
    ebx = (uint32_t)(ebx) << ((4) & 31u);
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    _fb = (uint32_t)(ecx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ebx) + (uint64_t)(ecx)) >> 32) & 1);
    ebx = ebx + ecx;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx = 0x278A58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012077Cu); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_0012077C: ;
    edx = MEM32(esi + 0x18);
    ecx = 0x278A58;
    MEMF(esp + 0x84) = (float)fp_top(); fp_pop(); /* fstp */
    MEM32(esp + 0x24) = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120794u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_00120794: ;
    eax = MEM32(esp + 0x24);
    fp_top() = RECOMP_FP_PC(fp_top() + fp_top()); /* fadd st(0), st(0) */
    ecx = 0x278A58;
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(0x225C28)); /* fsub dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0xD0)); /* fmul dword ptr [eax + 0xd0] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(eax + 0xCC)); /* fadd dword ptr [eax + 0xcc] */
    eax = MEM32(esi + 0x18);
    MEM32(esp + 0x24) = eax;
    MEMF(esp + 0x20) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001207C1u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_001207C1: ;
    eax = MEM32(esp + 0x24);
    fp_top() = RECOMP_FP_PC(fp_top() + fp_top()); /* fadd st(0), st(0) */
    edx = MEM32(esp + 0x20);
    PUSH32(esp, 0x3F800000);
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(0x225C28)); /* fsub dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0xD8)); /* fmul dword ptr [eax + 0xd8] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(eax + 0xD4)); /* fadd dword ptr [eax + 0xd4] */
    MEMF(esp + 0x28) = (float)fp_top(); fp_pop(); /* fstp */
    ecx = MEM32(esp + 0x28);
    PUSH32(esp, ecx);
    PUSH32(esp, edx);
    ecx = esp + 0x5C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001207F5u); RECOMP_ABI_CALL(0x0010EF50u, sub_0010EF50); /* call 0x0010EF50 */

loc_001207F5: ;
    PUSH32(esp, ebp);
    edx = esp + 0x54;
    ecx = esp + 0x2C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120803u); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_00120803: ;
    eax = MEM32(esi + 0x11C);
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0012089D; /* je: equal / zero */

loc_00120812: ;
    eax = MEM32(esp + 0x28);
    ebp = edi + 0x10;
    MEM32(ebp) = eax;
    ecx = MEM32(esp + 0x2C);
    eax = MEM32(esp + 0x10);
    MEM32(ebp + 4) = ecx;
    edx = MEM32(esp + 0x30);
    MEM32(ebp + 8) = edx;
    ecx = MEM32(eax + 0x124);
    PUSH32(esp, ecx);
    edx = ebp;
    ecx = ebp;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012083Eu); RECOMP_ABI_CALL(0x000D4A10u, sub_000D4A10); /* call 0x000D4A10 */

loc_0012083E: ;
    edx = MEM32(esp + 0x18);
    _fb = (uint32_t)(0xC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0xC)) >> 32) & 1);
    edx = edx + 0xC;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, ebp);
    ecx = ebp;
    MEM32(esp + 0x28) = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120851u); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_00120851: ;
    fp_push(MEMF(esp + 0x84)); /* fld float */
    edx = MEM32(esp + 0x28);
    ebp = MEM32(esp + 0x10);
    MEM32(ebx) = edx;
    eax = MEM32(esp + 0x2C);
    MEM32(ebx + 4) = eax;
    ecx = MEM32(esp + 0x30);
    MEM32(ebx + 8) = ecx;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebp + 0x118)); /* fmul dword ptr [ebp + 0x118] */
    PUSH32(esp, ecx);
    edx = ebx;
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    ecx = ebx;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebp + 0x114)); /* fmul dword ptr [ebp + 0x114] */
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012088Fu); RECOMP_ABI_CALL(0x000D4A10u, sub_000D4A10); /* call 0x000D4A10 */

loc_0012088F: ;
    edx = MEM32(esp + 0x24);
    PUSH32(esp, ebx);
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012089Bu); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_0012089B: ;
    goto loc_001208F7;

loc_0012089D: ;
    eax = MEM32(esp + 0x10);
    fp_push(MEMF(esp + 0x84)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0x118)); /* fmul dword ptr [eax + 0x118] */
    PUSH32(esp, ecx);
    edx = esp + 0x2C;
    ecx = edx;
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(eax + 0x114)); /* fmul dword ptr [eax + 0x114] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(0x225C3C)); /* fmul dword ptr [0x225c3c] */
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001208CFu); RECOMP_ABI_CALL(0x000D4A10u, sub_000D4A10); /* call 0x000D4A10 */

loc_001208CF: ;
    ebp = MEM32(esp + 0x18);
    edx = esp + 0x28;
    PUSH32(esp, edx);
    _fb = (uint32_t)(0xC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ebp) + (uint64_t)(0xC)) >> 32) & 1);
    ebp = ebp + 0xC;
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx = edi + 0x10;
    edx = ebp;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001208E5u); RECOMP_ABI_CALL(0x000D4820u, sub_000D4820); /* call 0x000D4820 */

loc_001208E5: ;
    eax = esp + 0x28;
    PUSH32(esp, eax);
    edx = ebp;
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001208F3u); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_001208F3: ;
    ebp = MEM32(esp + 0x10);

loc_001208F7: ;
    eax = 0x3F800000;
    MEM32(edi) = eax;
    MEM32(edi + 4) = eax;
    MEM32(edi + 8) = eax;
    MEM32(edi + 0xC) = eax;
    ecx = MEM32(ebp + 0xEC);
    edx = MEM32(esi + 0x10);
    edx = MEM32(edx + 4);
    ebx = edi + 0x1C;
    PUSH32(esp, ecx);
    _fb = (uint32_t)(0xD4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0xD4)) >> 32) & 1);
    edx = edx + 0xD4;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120924u); RECOMP_ABI_CALL(0x000D4A10u, sub_000D4A10); /* call 0x000D4A10 */

loc_00120924: ;
    eax = MEM32(ebp + 0xEC);
    edx = MEM32(esp + 0x18);
    PUSH32(esp, eax);
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120936u); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */

loc_00120936: ;
    ecx = MEM32(esi + 0x18);
    edx = MEM32(ecx + 0xE4);
    MEM32(edi + 0x28) = edx;
    MEM32(edi + 0x2C) = 0;

loc_00120949: ;
    POP32(esp, edi);
    POP32(esp, ebp);
    POP32(esp, ebx);

loc_0012094C: ;
    POP32(esp, esi);
    _fb = (uint32_t)(0x6C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x6C)) >> 32) & 1);
    esp = esp + 0x6C;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_00120960
 * Original: 0x00120960 - 0x00120F38 (1496 bytes, 397 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120960(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00120960: ;
    _fb = (uint32_t)(0x84) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x84));
    esp = esp - 0x84;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    eax = MEM32(0x28590C);
    PUSH32(esp, ebx);
    PUSH32(esp, ebp);
    ebp = ecx;
    PUSH32(esp, esi);
    esi = MEM32(ebp + 0x18);
    PUSH32(esp, edi);
    edi = MEM32(ebp + 0x14);
    ecx = ZX8(MEM8(edi + 0x9F));
    MEM32(esp + 0x64) = eax;
    eax = edi;
    MEM32(esp + 0x3C) = 0x47800000;
    MEM32(esp + 0x40) = 0x47800000;
    MEM32(esp + 0x44) = 0x47800000;
    MEM32(esp + 0x48) = 0xC7800000u;
    MEM32(esp + 0x4C) = 0xC7800000u;
    MEM32(esp + 0x50) = 0xC7800000u;
    ebx = (uint32_t)(int32_t)SMEM16(eax + 0x9A);
    _cf = 0; /* logical op clears CF */
    edx = edx | 0xFFFFFFFFu;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0x58) = ebp;
    MEM32(esp + 0x60) = esi;
    MEM32(esp + 0x18) = ecx;
    MEM32(esp + 0x34) = edx;
    MEM32(esp + 0x38) = 0;
    MEM8(esp + 0x13) = 0;
    MEM32(esp + 0x68) = ebx;
    if (CMP_L(_fas, _fbs)) goto loc_00120DEE; /* jl: less (signed <) */

loc_001209E7: ;
    fp_push((double)SMEM32(esi + 0xBC)); /* fild */
    PUSH32(esp, ecx);
    fp_top() = RECOMP_FP_PC(fp_top() / (double)SMEM32(esp + 0x1C)); /* fidiv dword ptr [esp + 0x1c] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(0x225C3C)); /* fadd dword ptr [0x225c3c] */
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120A00u); RECOMP_ABI_CALL(0x000D41C0u, sub_000D41C0); /* call 0x000D41C0 */

loc_00120A00: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120A05u); RECOMP_ABI_CALL(0x00139AF0u, sub_00139AF0); /* call 0x00139AF0 */

loc_00120A05: ;
    MEM32(esp + 0x6C) = eax;
    MEM32(esp + 0x30) = eax;
    eax = MEM32(esi + 0x10C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0x1C) = 0x3F800000;
    MEM32(esp + 0x20) = 0x3F800000;
    MEM32(esp + 0x24) = 0x3F800000;
    MEM32(esp + 0x28) = 0x3F800000;
    if (CMP_EQ(_fa, _fb)) goto loc_00120A6F; /* je: equal / zero */

loc_00120A37: ;
    esi = eax;
    ecx = MEM32(esi + 0x50);
    MEM32(esp + 0x1C) = ecx;
    fp_push(MEMF(esp + 0x1C)); /* fld float */
    edx = MEM32(esi + 0x54);
    MEM32(esp + 0x20) = edx;
    eax = MEM32(esi + 0x58);
    MEM32(esp + 0x24) = eax;
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esi + 0x5C)); /* fadd dword ptr [esi + 0x5c] */
    MEMF(esp + 0x1C) = (float)fp_top(); fp_pop(); /* fstp */
    fp_push(MEMF(esp + 0x20)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esi + 0x60)); /* fadd dword ptr [esi + 0x60] */
    MEMF(esp + 0x20) = (float)fp_top(); fp_pop(); /* fstp */
    fp_push(MEMF(esp + 0x24)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esi + 0x64)); /* fadd dword ptr [esi + 0x64] */
    MEMF(esp + 0x24) = (float)fp_top(); fp_pop(); /* fstp */

loc_00120A6F: ;
    ecx = MEM32(ebp + 0x10);
    edx = MEM32(ecx + 4);
    _fb = (uint32_t)(0x60) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0x60)) >> 32) & 1);
    edx = edx + 0x60;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx = esp + 0x1C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120A81u); RECOMP_ABI_CALL(0x000D49A0u, sub_000D49A0); /* call 0x000D49A0 */

loc_00120A81: ;
    MEM32(esp + 0x54) = 0xFFFFFFE8u;
    goto loc_00120A90;

loc_00120A8B: ;
    ebx = MEM32(esp + 0x5C);
    /* nop */

loc_00120A90: ;
    edx = MEM32(esp + 0x64);
    eax = MEM32(edx + 4);
    esi = ebx;
    _fa = ((int64_t)(int32_t)(esi) * (int64_t)(int32_t)(0x38) != (int64_t)(int32_t)((uint32_t)(esi) * (uint32_t)(0x38)));
    esi = (uint32_t)((int32_t)esi * (int32_t)0x38);
    fp_push(MEMF(esi + eax + 0x2C)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(esi + eax + 0x28)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [esi + eax + 0x28] */
    _fb = (uint32_t)(eax) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(eax)) >> 32) & 1);
    esi = esi + eax;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    eax = edx;
    edx = MEM32(eax + 0x10);
    ecx = ebx;
    if (((4) & 31u)) _cf = (int)(((uint32_t)(ebx) >> ((32 - (((4) & 31u))) & 31u)) & 1u);
    ebx = (uint32_t)(ebx) << ((4) & 31u);
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fb = (uint32_t)(edx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ebx) + (uint64_t)(edx)) >> 32) & 1);
    ebx = ebx + edx;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    edx = (uint32_t)(int32_t)SMEM16(esi + 0x36);
    MEM32(esp + 0x14) = ecx;
    MEM32(esp + 0x5C) = edx;
    if (TEST_NZ(_fa, _fb)) goto loc_00120AEB; /* jne: not equal / not zero */

loc_00120AC5: ;
    esi = MEM32(ebp + 0x14);
    eax = esi + 0x9A;
    PUSH32(esp, eax);
    edx = esi + 0x98;
    PUSH32(esp, edx);
    PUSH32(esp, ecx);
    ecx = MEM32(esi + 0x40);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120ADFu); RECOMP_ABI_CALL(0x0011E4D0u, sub_0011E4D0); /* call 0x0011E4D0 */

loc_00120ADF: ;
    MEM16(esi + 0x9C) = MEM16(esi + 0x9C) - 1;
    _fa = (uint32_t)(MEM16(esi + 0x9C)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fb = (_fa == 0x7FFFu); /* dec result/SF/OF; CF unchanged */
    goto loc_00120D5D;

loc_00120AEB: ;
    fp_push(MEMF(esi + 0x2C)); /* fld float */
    eax = MEM32(ebp + 0x110);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    fp_top() = RECOMP_FP_PC(fp_top() / MEMF(esi + 0x28)); /* fdiv dword ptr [esi + 0x28] */
    MEMF(esp + 0x2C) = (float)fp_top(); fp_pop(); /* fstp */
    if (CMP_EQ(_fa, _fb)) goto loc_00120B1B; /* je: equal / zero */

loc_00120AFF: ;
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 0);
    ecx = esi + 0x10;
    PUSH32(esp, ecx);
    ecx = MEM32(esp + 0xA0);
    edx = esi + 0x1C;
    ebp = eax;
    eax = MEM32(ebp);
    PUSH32(esp, edx);
    PUSH32(esp, ecx);
    ecx = ebp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0xC); PUSH32(esp, 0x00120B1Bu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x00120B18u); } /* indirect call */
    }

loc_00120B1B: ;
    eax = MEM32(esp + 0x98);
    ebp = esi + 0x10;
    edx = esi + 0x1C;
    PUSH32(esp, eax);
    ecx = ebp;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120B30u); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */

loc_00120B30: ;
    ecx = MEM32(esp + 0x98);
    PUSH32(esp, ecx);
    edx = esi + 0x1C;
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120B42u); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */

loc_00120B42: ;
    edx = MEM32(esp + 0x68);
    _fa = (uint32_t)(MEM32(esp + 0x14)) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(esp + 0x14), edx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_00120B73; /* je: equal / zero */

loc_00120B4C: ;
    eax = esp + 0x70;
    PUSH32(esp, eax);
    edx = ebp;
    ecx = esp + 0x8C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120B5Fu); RECOMP_ABI_CALL(0x000D4820u, sub_000D4820); /* call 0x000D4820 */

loc_00120B5F: ;
    ecx = esp + 0x88;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120B6Bu); RECOMP_ABI_CALL(0x000D4E40u, sub_000D4E40); /* call 0x000D4E40 */

loc_00120B6B: ;
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esp + 0x38)); /* fadd dword ptr [esp + 0x38] */
    MEMF(esp + 0x38) = (float)fp_top(); fp_pop(); /* fstp */

loc_00120B73: ;
    ecx = MEM32(ebp);
    MEM32(esp + 0x70) = ecx;
    edx = MEM32(ebp + 4);
    ecx = MEM32(esp + 0x38);
    MEM32(esp + 0x74) = edx;
    eax = MEM32(ebp + 8);
    MEM32(esp + 0x78) = eax;
    eax = MEM32(esp + 0x60);
    MEM32(ebx + 0xC) = ecx;
    ecx = MEM32(eax + 0x100);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00120BB4; /* je: equal / zero */

loc_00120B9D: ;
    edx = MEM32(esp + 0x2C);
    PUSH32(esp, 1);
    PUSH32(esp, esi);
    PUSH32(esp, edx);
    ecx = eax + 0xFC;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120BB0u); RECOMP_ABI_CALL(0x000CDB80u, sub_000CDB80); /* call 0x000CDB80 */

loc_00120BB0: ;
    eax = MEM32(esp + 0x60);

loc_00120BB4: ;
    ecx = MEM32(eax + 0xF8);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00120BD4; /* je: equal / zero */

loc_00120BBE: ;
    edx = MEM32(esp + 0x2C);
    PUSH32(esp, 1);
    ecx = esi + 0xC;
    PUSH32(esp, ecx);
    PUSH32(esp, edx);
    ecx = eax + 0xF4;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120BD4u); RECOMP_ABI_CALL(0x000CE130u, sub_000CE130); /* call 0x000CE130 */

loc_00120BD4: ;
    edx = esp + 0x1C;
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120BDFu); RECOMP_ABI_CALL(0x000D49A0u, sub_000D49A0); /* call 0x000D49A0 */

loc_00120BDF: ;
    eax = MEM32(esp + 0x58);
    ecx = MEM32(eax + 0x10);
    edx = MEM32(ecx + 4);
    _fb = (uint32_t)(0xFC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0xFC)) >> 32) & 1);
    edx = edx + 0xFC;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120BF6u); RECOMP_ABI_CALL(0x000D47B0u, sub_000D47B0); /* call 0x000D47B0 */

loc_00120BF6: ;
    fp_push(MEMF(esp + 0x28)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0xC)); /* fmul dword ptr [esi + 0xc] */
    MEMF(esi + 0xC) = (float)fp_top(); /* fst */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C28)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c28] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_00120C12; /* jp: parity */

loc_00120C0D: ;
    MEM8(esp + 0x13) = 1;

loc_00120C12: ;
    fp_push(MEMF(esp + 0x98)); /* fld float */
    edx = MEM32(esp + 0x30);
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esi + 0x2C)); /* fadd dword ptr [esi + 0x2c] */
    eax = MEM32(esp + 0x6C);
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    MEMF(esi + 0x2C) = (float)fp_top(); fp_pop(); /* fstp */
    esi = MEM32(esp + 0x54);
    if (CMP_NE(_fa, _fb)) goto loc_00120D01; /* jne: not equal / not zero */

loc_00120C33: ;
    edx = MEM32(esp + 0x34);
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(0x18)) >> 32) & 1);
    esi = esi + 0x18;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    edx++;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0x34) = edx;
    MEM32(esp + 0x54) = esi;
    MEM32(esp + 0x30) = 0;
    if (CMP_LE(_fas, _fbs)) goto loc_00120CB4; /* jle: less or equal (signed <=) */

loc_00120C4F: ;
    ecx = MEM32(edi + 0x90);
    eax = esp + 0x48;
    PUSH32(esp, eax);
    ecx = esi + ecx + -24;
    edx = esp + 0x40;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120C67u); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_00120C67: ;
    edx = MEM32(edi + 0x90);
    PUSH32(esp, 0x3F000000);
    ecx = esi + edx + -24;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120C7Bu); RECOMP_ABI_CALL(0x000D4A90u, sub_000D4A90); /* call 0x000D4A90 */

loc_00120C7B: ;
    eax = esp + 0x48;
    PUSH32(esp, eax);
    edx = esp + 0x40;
    ecx = esp + 0x80;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120C90u); RECOMP_ABI_CALL(0x000D4820u, sub_000D4820); /* call 0x000D4820 */

loc_00120C90: ;
    ecx = MEM32(edi + 0x90);
    edx = esi + ecx + -24;
    ecx = esp + 0x7C;
    MEM32(esp + 0x2C) = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120CA7u); RECOMP_ABI_CALL(0x000D4E40u, sub_000D4E40); /* call 0x000D4E40 */

loc_00120CA7: ;
    eax = MEM32(esp + 0x2C);
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(0x225C3C)); /* fmul dword ptr [0x225c3c] */
    MEMF(eax + 0xC) = (float)fp_top(); fp_pop(); /* fstp */

loc_00120CB4: ;
    ecx = MEM32(edi + 0x90);
    SET_LO16(edx, MEM16(esp + 0x14));
    MEM16(esi + ecx + 0x10) = LO16(edx);
    eax = MEM32(edi + 0x90);
    MEM16(esi + eax + 0x14) = 0;
    MEM32(esp + 0x3C) = 0x47800000;
    MEM32(esp + 0x40) = 0x47800000;
    MEM32(esp + 0x44) = 0x47800000;
    MEM32(esp + 0x48) = 0xC7800000u;
    MEM32(esp + 0x4C) = 0xC7800000u;
    MEM32(esp + 0x50) = 0xC7800000u;

loc_00120D01: ;
    ecx = MEM32(edi + 0x90);
    SET_LO16(edx, MEM16(esp + 0x14));
    MEM16(esi + ecx + 0x12) = LO16(edx);
    eax = MEM32(edi + 0x90);
    MEM16(esi + eax + 0x14) = MEM16(esi + eax + 0x14) + 1;
    _fa = (uint32_t)(MEM16(esi + eax + 0x14)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fb = (_fa == 0x8000u); /* inc result/SF/OF; CF unchanged */
    eax = esi + eax + 0x14;
    eax = MEM32(esp + 0x30);
    edx = esp + 0x3C;
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    PUSH32(esp, ebp);
    ecx = edx;
    MEM32(esp + 0x34) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120D35u); RECOMP_ABI_CALL(0x000D50D0u, sub_000D50D0); /* call 0x000D50D0 */

loc_00120D35: ;
    edx = esp + 0x3C;
    PUSH32(esp, ebx);
    ecx = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120D41u); RECOMP_ABI_CALL(0x000D50D0u, sub_000D50D0); /* call 0x000D50D0 */

loc_00120D41: ;
    edx = esp + 0x48;
    PUSH32(esp, ebp);
    ecx = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120D4Du); RECOMP_ABI_CALL(0x000D5120u, sub_000D5120); /* call 0x000D5120 */

loc_00120D4D: ;
    edx = esp + 0x48;
    PUSH32(esp, ebx);
    ecx = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120D59u); RECOMP_ABI_CALL(0x000D5120u, sub_000D5120); /* call 0x000D5120 */

loc_00120D59: ;
    ebp = MEM32(esp + 0x58);

loc_00120D5D: ;
    eax = MEM32(esp + 0x5C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_GE(_fas, _fbs)) goto loc_00120A8B; /* jge: greater or equal (signed >=) */

loc_00120D69: ;
    eax = MEM32(esp + 0x34);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_L(_fas, _fbs)) goto loc_00120DDE; /* jl: less (signed <) */

loc_00120D71: ;
    ecx = MEM32(edi + 0x90);
    esi = eax + eax * 2;
    if (((3) & 31u)) _cf = (int)(((uint32_t)(esi) >> ((32 - (((3) & 31u))) & 31u)) & 1u);
    esi = (uint32_t)(esi) << ((3) & 31u);
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    _fb = (uint32_t)(esi) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(esi)) >> 32) & 1);
    ecx = ecx + esi;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(MEM16(ecx + 0x14)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp MEM16(ecx + 0x14), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00120DDE; /* je: equal / zero */

loc_00120D86: ;
    edx = esp + 0x48;
    PUSH32(esp, edx);
    edx = esp + 0x40;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120D94u); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_00120D94: ;
    ecx = MEM32(edi + 0x90);
    PUSH32(esp, 0x3F000000);
    _fb = (uint32_t)(esi) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(esi)) >> 32) & 1);
    ecx = ecx + esi;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120DA6u); RECOMP_ABI_CALL(0x000D4A90u, sub_000D4A90); /* call 0x000D4A90 */

loc_00120DA6: ;
    eax = esp + 0x48;
    PUSH32(esp, eax);
    edx = esp + 0x40;
    ecx = esp + 0x80;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120DBBu); RECOMP_ABI_CALL(0x000D4820u, sub_000D4820); /* call 0x000D4820 */

loc_00120DBB: ;
    ebx = MEM32(edi + 0x90);
    ecx = esp + 0x7C;
    _fb = (uint32_t)(esi) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ebx) + (uint64_t)(esi)) >> 32) & 1);
    ebx = ebx + esi;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120DCCu); RECOMP_ABI_CALL(0x000D4E40u, sub_000D4E40); /* call 0x000D4E40 */

loc_00120DCC: ;
    ecx = MEM32(ebp + 0x18);
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(0x225C3C)); /* fmul dword ptr [0x225c3c] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(ecx + 0xF0)); /* fadd dword ptr [ecx + 0xf0] */
    MEMF(ebx + 0xC) = (float)fp_top(); fp_pop(); /* fstp */

loc_00120DDE: ;
    eax = MEM32(ebp + 0x4C);
    ecx = MEM32(esp + 0x18);
    _cf = 0; /* logical op clears CF */
    eax = eax | 4;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    MEM32(ebp + 0x4C) = eax;
    _cf = 0; /* logical op clears CF */
    edx = edx | 0xFFFFFFFFu;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */

loc_00120DEE: ;
    esi = MEM32(esp + 0x34);
    eax = MEM32(esp + 0x38);
    esi++;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(edi + 0xA0) = eax;
    if (CMP_GE(_fas, _fbs)) goto loc_00120E2E; /* jge: greater or equal (signed >=) */

loc_00120E01: ;
    eax = esi + esi * 2;
    if (((3) & 31u)) _cf = (int)(((uint32_t)(eax) >> ((32 - (((3) & 31u))) & 31u)) & 1u);
    eax = (uint32_t)(eax) << ((3) & 31u);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    _fb = (uint32_t)(esi) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(ecx) < (uint32_t)(esi));
    ecx = ecx - esi;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    /* nop */

loc_00120E10: ;
    ebx = MEM32(edi + 0x90);
    MEM16(eax + ebx + 0x14) = 0;
    ebx = MEM32(edi + 0x90);
    MEM16(eax + ebx + 0x10) = LO16(edx);
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0x18)) >> 32) & 1);
    eax = eax + 0x18;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx--;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    if ((_fa != 0)) goto loc_00120E10; /* jne: not equal / not zero */

loc_00120E2E: ;
    ecx = MEM32(ebp + 0x18);
    _fa = (uint32_t)(MEM32(ecx + 0xB8)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x10000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(ecx + 0xB8), 0x10000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_00120F1E; /* jne: not equal / not zero */

loc_00120E41: ;
    _fa = (uint32_t)(MEM8(ebp + 0x4C)) & 0xFFu; _fb = (uint32_t)(0x10) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(ebp + 0x4C), 0x10 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_00120E59; /* je: equal / zero */

loc_00120E47: ;
    edx = ebp + 0x70;
    ecx = ebp + 0xB0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120E55u); RECOMP_ABI_CALL(0x000D69B0u, sub_000D69B0); /* call 0x000D69B0 */

loc_00120E55: ;
    _cf = 0; /* logical op clears CF */
    MEM32(ebp + 0x4C) = MEM32(ebp + 0x4C) & 0xFFFFFFEFu;
    _fa = (uint32_t)(MEM32(ebp + 0x4C)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */

loc_00120E59: ;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    ebx = ebp + 0xB0;
    if (CMP_LE(_fas, _fbs)) goto loc_00120F04; /* jle: less or equal (signed <=) */

loc_00120E67: ;
    MEM32(esp + 0x14) = 0;
    MEM32(esp + 0x18) = esi;

loc_00120E73: ;
    fp_push(MEMF(ebx + 8)); /* fld float */
    ecx = MEM32(esp + 0x14);
    fp_push(MEMF(ebx + 4)); /* fld float */
    esi = MEM32(edi + 0x90);
    fp_push(MEMF(ebx)); /* fld float */
    PUSH32(esp, ecx);
    { double _t = fp_top(); fp_push(_t); } /* fld st(0) */
    _fb = (uint32_t)(ecx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(ecx)) >> 32) & 1);
    esi = esi + ecx;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    fp_top() = RECOMP_FP_PC(fp_top() * fp_st1()); /* fmul st(1) */
    { double _t = g_fp_stack[(g_fp_top + 2) & 7]; fp_push(_t); } /* fld st(2) */
    fp_top() = RECOMP_FP_PC(fp_top() * g_fp_stack[(g_fp_top + 3) & 7]); /* fmul st(3) */
    fp_st1() = RECOMP_FP_PC(fp_st1() + fp_top()); fp_pop(); /* faddp st(1) */
    { double _t = g_fp_stack[(g_fp_top + 3) & 7]; fp_push(_t); } /* fld st(3) */
    fp_top() = RECOMP_FP_PC(fp_top() * g_fp_stack[(g_fp_top + 4) & 7]); /* fmul st(4) */
    fp_st1() = RECOMP_FP_PC(fp_st1() + fp_top()); fp_pop(); /* faddp st(1) */
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    fp_pop(); /* fstp st(0) */
    fp_pop(); /* fstp st(0) */
    fp_pop(); /* fstp st(0) */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120EA6u); RECOMP_ABI_CALL(0x000D4160u, sub_000D4160); /* call 0x000D4160 */

loc_00120EA6: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0xC)); /* fmul dword ptr [esi + 0xc] */
    PUSH32(esp, ebx);
    edx = esi;
    ecx = esp + 0x20;
    MEMF(esp + 0x2C) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120EB9u); RECOMP_ABI_CALL(0x000D68C0u, sub_000D68C0); /* call 0x000D68C0 */

loc_00120EB9: ;
    ecx = MEM32(esp + 0x24);
    eax = MEM32(esp + 0x20);
    edx = MEM32(esp + 0x1C);
    MEM32(esi + 8) = ecx;
    ecx = MEM32(esp + 0x14);
    MEM32(esi + 4) = eax;
    eax = MEM32(esp + 0x18);
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0x18)) >> 32) & 1);
    ecx = ecx + 0x18;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEM32(esi) = edx;
    edx = MEM32(esp + 0x28);
    eax--;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    MEM32(esi + 0xC) = edx;
    MEM32(esp + 0x14) = ecx;
    MEM32(esp + 0x18) = eax;
    if ((_fa != 0)) goto loc_00120E73; /* jne: not equal / not zero */

loc_00120EEA: ;
    eax = MEM32(ebp + 0x14);
    SET_LO8(ecx, MEM8(esp + 0x13));
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebp);
    MEM8(eax + 0x9E) = LO8(ecx);
    POP32(esp, ebx);
    _fb = (uint32_t)(0x84) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x84)) >> 32) & 1);
    esp = esp + 0x84;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_00120F04: ;
    edx = MEM32(ebp + 0x14);
    SET_LO8(eax, MEM8(esp + 0x13));
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebp);
    MEM8(edx + 0x9E) = LO8(eax);
    POP32(esp, ebx);
    _fb = (uint32_t)(0x84) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x84)) >> 32) & 1);
    esp = esp + 0x84;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_00120F1E: ;
    ecx = MEM32(ebp + 0x14);
    SET_LO8(edx, MEM8(esp + 0x13));
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebp);
    MEM8(ecx + 0x9E) = LO8(edx);
    POP32(esp, ebx);
    _fb = (uint32_t)(0x84) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x84)) >> 32) & 1);
    esp = esp + 0x84;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_00120F40
 * Original: 0x00120F40 - 0x00120F6C (44 bytes, 13 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120F40(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00120F40: ;
    PUSH32(esp, esi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120F48u); RECOMP_ABI_CALL(0x00121C70u, sub_00121C70); /* call 0x00121C70 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00120F48: ;
    MEM32(esi) = 0x236EB0;
    eax = MEM32(0x278BEC);
    MEM32(esi + 8) = eax;
    ecx = MEM32(0x278BF0);
    MEM32(esi + 0xC) = ecx;
    edx = MEM32(0x278BF4);
    MEM32(esi + 0x10) = edx;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00120F70
 * Original: 0x00120F70 - 0x00120F8B (27 bytes, 8 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120F70(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00120F70: ;
    eax = MEM32(esp + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xFB4BC9AEu) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xFB4BC9AEu (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00120F80; /* jne: not equal / not zero */

loc_00120F7B: ;
    SET_LO8(eax, 1);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

loc_00120F80: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x16D2BCB2) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x16D2BCB2 (32-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_00120F90
 * Original: 0x00120F90 - 0x00120F96 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120F90(void)
{
    int _cf = 0; /* carry flag */

loc_00120F90: ;
    eax = 0xFB4BC9AEu;
    esp += 4; return; /* ret */

}

/**
 * sub_00120FA0
 * Original: 0x00120FA0 - 0x00120FAB (11 bytes, 2 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120FA0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00120FA0: ;
    MEM32(ecx) = 0x236EB0;
    g_seh_ebp = ebp; sub_00121CC0(); return; /* tail jmp 0x00121CC0 */

}

/**
 * sub_00120FB0
 * Original: 0x00120FB0 - 0x00120FD4 (36 bytes, 12 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120FB0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00120FB0: ;
    PUSH32(esp, esi);
    esi = ecx;
    MEM32(esi) = 0x236EB0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120FBEu); RECOMP_ABI_CALL(0x00121CC0u, sub_00121CC0); /* call 0x00121CC0 */

loc_00120FBE: ;
    _fa = (uint32_t)(MEM8(esp + 8)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 8), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_00120FCE; /* je: equal / zero */

loc_00120FC5: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00120FCBu); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_00120FCB: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_00120FCE: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_00120FE0
 * Original: 0x00120FE0 - 0x001210A1 (193 bytes, 66 insns)
 * Category: game_vtable
 * CC: thiscall, 4 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00120FE0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00120FE0: ;
    _fb = (uint32_t)(0x10) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x10));
    esp = esp - 0x10;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    eax = MEM32(esp + 0x1C);
    PUSH32(esp, esi);
    esi = MEM32(ecx + 4);
    fp_push(MEMF(esi + 0xC)); /* fld float */
    PUSH32(esp, edi);
    { double _t = fp_top(); fp_push(_t); } /* fld st(0) */
    edx = ecx + 8;
    fp_top() = RECOMP_FP_PC(fp_top() * fp_st1()); /* fmul st(1) */
    PUSH32(esp, eax);
    ecx = esp + 0x10;
    MEMF(esp + 0xC) = (float)fp_top(); fp_pop(); /* fstp */
    fp_pop(); /* fstp st(0) */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121006u); RECOMP_ABI_CALL(0x000D4820u, sub_000D4820); /* call 0x000D4820 */

loc_00121006: ;
    ecx = esp + 0xC;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012100Fu); RECOMP_ABI_CALL(0x000D4E40u, sub_000D4E40); /* call 0x000D4E40 */

loc_0012100F: ;
    fp_push(MEMF(0x225C20)); /* fld float */
    { double _t = fp_st1(); fp_push(_t); } /* fld st(1) */
    g_fp_cmp = RECOMP_FCMP(fp_top(), fp_st1()); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); fp_pop(); /* fucompp  */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x44) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x44 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if ((!RECOMP_PARITY8((_fa) & (_fb)))) goto loc_00121059; /* jnp: not parity */

loc_00121020: ;
    fp_push(MEMF(0x225C28)); /* fld float */
    edx = esp + 0xC;
    fp_top() = RECOMP_FP_PC(fp_top() / fp_st1()); /* fdiv st(1) */
    MEMF(esp + 0x24) = (float)fp_top(); fp_pop(); /* fstp */
    ecx = MEM32(esp + 0x24);
    PUSH32(esp, ecx);
    fp_pop(); /* fstp st(0) */
    ecx = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012103Eu); RECOMP_ABI_CALL(0x000D4A10u, sub_000D4A10); /* call 0x000D4A10 */

loc_0012103E: ;
    fp_push(MEMF(esp + 0x24)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0x10)); /* fmul dword ptr [esi + 0x10] */
    PUSH32(esp, ecx);
    edx = esp + 0x10;
    ecx = edx;
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esi + 0x14)); /* fadd dword ptr [esi + 0x14] */
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121057u); RECOMP_ABI_CALL(0x000D4A10u, sub_000D4A10); /* call 0x000D4A10 */

loc_00121057: ;
    goto loc_0012105B;

loc_00121059: ;
    fp_pop(); /* fstp st(0) */

loc_0012105B: ;
    edx = MEM32(esp + 0x1C);
    edi = MEM32(esp + 0x20);
    PUSH32(esp, edx);
    edx = esp + 0x10;
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012106Fu); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */

loc_0012106F: ;
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121076u); RECOMP_ABI_CALL(0x000D4EA0u, sub_000D4EA0); /* call 0x000D4EA0 */

loc_00121076: ;
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(esp + 8)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [esp + 8] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_00121097; /* jne: not equal / not zero */

loc_00121081: ;
    fp_push(MEMF(esp + 0x1C)); /* fld float */
    PUSH32(esp, ecx);
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 8)); /* fmul dword ptr [esi + 8] */
    edx = edi;
    ecx = edi;
    fp_top() = -fp_top(); /* fchs */
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121097u); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */

loc_00121097: ;
    POP32(esp, edi);
    SET_LO8(eax, 1);
    POP32(esp, esi);
    _fb = (uint32_t)(0x10) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x10)) >> 32) & 1);
    esp = esp + 0x10;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 20; return; /* ret 16 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_001210B0
 * Original: 0x001210B0 - 0x001210C2 (18 bytes, 7 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001210B0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001210B0: ;
    PUSH32(esp, esi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001210B8u); RECOMP_ABI_CALL(0x00121C70u, sub_00121C70); /* call 0x00121C70 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001210B8: ;
    MEM32(esi) = 0x236ECC;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001210D0
 * Original: 0x001210D0 - 0x001210EB (27 bytes, 8 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001210D0(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_001210D0: ;
    eax = MEM32(esp + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x975A3542u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x975A3542u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_001210E0; /* jne: not equal / not zero */

loc_001210DB: ;
    SET_LO8(eax, 1);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

loc_001210E0: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x16D2BCB2) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x16D2BCB2 (32-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_001210F0
 * Original: 0x001210F0 - 0x001210F6 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001210F0(void)
{
    int _cf = 0; /* carry flag */

loc_001210F0: ;
    eax = 0x975A3542u;
    esp += 4; return; /* ret */

}

/**
 * sub_00121100
 * Original: 0x00121100 - 0x0012110B (11 bytes, 2 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121100(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00121100: ;
    MEM32(ecx) = 0x236ECC;
    g_seh_ebp = ebp; sub_00121CC0(); return; /* tail jmp 0x00121CC0 */

}

/**
 * sub_00121110
 * Original: 0x00121110 - 0x00121134 (36 bytes, 12 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121110(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00121110: ;
    PUSH32(esp, esi);
    esi = ecx;
    MEM32(esi) = 0x236ECC;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012111Eu); RECOMP_ABI_CALL(0x00121CC0u, sub_00121CC0); /* call 0x00121CC0 */

loc_0012111E: ;
    _fa = (uint32_t)(MEM8(esp + 8)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 8), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0012112E; /* je: equal / zero */

loc_00121125: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012112Bu); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_0012112B: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_0012112E: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_00121140
 * Original: 0x00121140 - 0x00121196 (86 bytes, 34 insns)
 * Category: game_vtable
 * CC: thiscall, 4 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121140(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00121140: ;
    PUSH32(esp, ecx);
    eax = MEM32(esp + 8);
    PUSH32(esp, esi);
    esi = MEM32(ecx + 4);
    fp_push(MEMF(esi + 0xC)); /* fld float */
    PUSH32(esp, edi);
    edi = MEM32(esp + 0x14);
    { double _t = fp_top(); fp_push(_t); } /* fld st(0) */
    fp_top() = RECOMP_FP_PC(fp_top() * fp_st1()); /* fmul st(1) */
    PUSH32(esp, eax);
    edx = esi + 0x10;
    ecx = edi;
    MEMF(esp + 0xC) = (float)fp_top(); fp_pop(); /* fstp */
    fp_pop(); /* fstp st(0) */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121166u); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */

loc_00121166: ;
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012116Du); RECOMP_ABI_CALL(0x000D4EA0u, sub_000D4EA0); /* call 0x000D4EA0 */

loc_0012116D: ;
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(esp + 8)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [esp + 8] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_0012118E; /* jne: not equal / not zero */

loc_00121178: ;
    fp_push(MEMF(esp + 0x10)); /* fld float */
    PUSH32(esp, ecx);
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 8)); /* fmul dword ptr [esi + 8] */
    edx = edi;
    ecx = edi;
    fp_top() = -fp_top(); /* fchs */
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa & _fb, 0)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) & (_fb))) ? 0x4u : 0u) | ((TEST_Z(_fa, _fb)) ? 0x40u : 0u) | ((TEST_S(_fas, _fbs)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012118Eu); RECOMP_ABI_CALL(0x000D4B10u, sub_000D4B10); /* call 0x000D4B10 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0012118E: ;
    POP32(esp, edi);
    SET_LO8(eax, 1);
    POP32(esp, esi);
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 20; return; /* ret 16 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_001211A0
 * Original: 0x001211A0 - 0x001211B2 (18 bytes, 7 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001211A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001211A0: ;
    PUSH32(esp, esi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001211A8u); RECOMP_ABI_CALL(0x0011D260u, sub_0011D260); /* call 0x0011D260 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001211A8: ;
    MEM32(esi) = 0x236EE8;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001211C0
 * Original: 0x001211C0 - 0x001211DB (27 bytes, 8 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001211C0(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_001211C0: ;
    eax = MEM32(esp + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xCFB36AC7u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xCFB36AC7u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_001211D0; /* jne: not equal / not zero */

loc_001211CB: ;
    SET_LO8(eax, 1);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

loc_001211D0: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xFD21D593u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xFD21D593u (32-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_001211E0
 * Original: 0x001211E0 - 0x001211E6 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001211E0(void)
{
    int _cf = 0; /* carry flag */

loc_001211E0: ;
    eax = 0xCFB36AC7u;
    esp += 4; return; /* ret */

}

/**
 * sub_001211F0
 * Original: 0x001211F0 - 0x001212BF (207 bytes, 70 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001211F0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001211F0: ;
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x18));
    esp = esp - 0x18;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    edi = ecx;
    eax = MEM32(edi + 4);
    ecx = MEM32(eax + 0x70);
    _fb = (uint32_t)(0x70) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0x70)) >> 32) & 1);
    eax = eax + 0x70;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0x8F651465u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0x8F651465u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0012124A; /* jne: not equal / not zero */

loc_00121208: ;
    esi = MEM32(edi + 8);
    eax = MEM32(esi + 0x50);
    ecx = edi + 0x44;
    MEM32(ecx) = eax;
    edx = MEM32(esi + 0x54);
    MEM32(ecx + 4) = edx;
    eax = MEM32(esi + 0x58);
    PUSH32(esp, 0xBF000000u);
    edx = ecx;
    MEM32(ecx + 8) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012122Bu); RECOMP_ABI_CALL(0x000D4A10u, sub_000D4A10); /* call 0x000D4A10 */

loc_0012122B: ;
    ecx = MEM32(esi + 0x50);
    MEM32(edi + 0x50) = ecx;
    edx = MEM32(esi + 0x54);
    MEM32(edi + 0x54) = edx;
    eax = MEM32(esi + 0x58);
    MEM32(edi + 0x58) = eax;
    edx = MEM32(edi);
    ecx = edi;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x14); PUSH32(esp, 0x00121244u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x00121241u); } /* indirect call */
    }

loc_00121244: ;
    POP32(esp, edi);
    POP32(esp, esi);
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x18)) >> 32) & 1);
    esp = esp + 0x18;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_0012124A: ;
    fp_push(MEMF(eax + 0x38)); /* fld float */
    esi = eax + 8;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(0x2262FC)); /* fmul dword ptr [0x2262fc] */
    PUSH32(esp, ebx);
    ebx = edi + 0x44;
    PUSH32(esp, esi);
    MEMF(esp + 0x10) = (float)fp_top(); fp_pop(); /* fstp */
    edx = esp + 0x10;
    fp_push(MEMF(esi + 0x34)); /* fld float */
    ecx = ebx;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(0x2262FC)); /* fmul dword ptr [0x2262fc] */
    MEM32(esp + 0x18) = 0;
    MEMF(esp + 0x14) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012127Fu); RECOMP_ABI_CALL(0x000D7900u, sub_000D7900); /* call 0x000D7900 */

loc_0012127F: ;
    ecx = MEM32(esi + 0x30);
    MEM32(edi + 0x50) = ecx;
    edx = MEM32(esi + 0x34);
    MEM32(edi + 0x54) = edx;
    eax = MEM32(esi + 0x38);
    MEM32(edi + 0x58) = eax;
    ecx = MEM32(esi + 0xC);
    edx = MEM32(esi + 0x1C);
    eax = MEM32(esi + 0x2C);
    MEM32(esp + 0x18) = ecx;
    MEM32(esp + 0x1C) = edx;
    edx = esp + 0x18;
    ecx = ebx;
    MEM32(esp + 0x20) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001212B1u); RECOMP_ABI_CALL(0x000D47B0u, sub_000D47B0); /* call 0x000D47B0 */

loc_001212B1: ;
    edx = MEM32(edi);
    POP32(esp, ebx);
    ecx = edi;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x14); PUSH32(esp, 0x001212B9u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x001212B6u); } /* indirect call */
    }

loc_001212B9: ;
    POP32(esp, edi);
    POP32(esp, esi);
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x18)) >> 32) & 1);
    esp = esp + 0x18;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_001212C0
 * Original: 0x001212C0 - 0x00121799 (1241 bytes, 305 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: standard_frame
 */
void sub_001212C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* prologue saves caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)

loc_001212C0: ;
    PUSH32(esp, ebp);
    ebp = esp;
    g_ebp = ebp; /* publish frame for frameless callees */
    g_seh_ebp = ebp;
    _cf = 0; /* logical op clears CF */
    esp = esp & 0xFFFFFFF8u;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _fb = (uint32_t)(0xA8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0xA8));
    esp = esp - 0xA8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, ebx);
    PUSH32(esp, ebp);
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 0x3C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, edi);
    if (CMP_EQ(_fa, _fb)) goto loc_00121791; /* je: equal / zero */

loc_001212DD: ;
    edi = MEM32(esi + 4);
    ebx = MEM32(edi + 0x14);
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    eax = MEM32(esi + 8);
    MEM32(esp + 0x20) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_001212F3; /* je: equal / zero */

loc_001212EE: ;
    ebp = MEM32(ebx + 0x28);
    goto loc_001212F5;

loc_001212F3: ;
    _cf = 0; /* xor clears CF */
    ebp = 0; /* xor self */
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */

loc_001212F5: ;
    edx = MEM32(edi + 0x84);
    ecx = edi + 0x78;
    MEM32(esp + 0x48) = edx;
    eax = MEM32(ecx + 0x1C);
    MEM32(esp + 0x4C) = eax;
    edx = MEM32(ecx + 0x2C);
    eax = esp + 0x54;
    PUSH32(esp, eax);
    MEM32(esp + 0x54) = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012131Au); RECOMP_ABI_CALL(0x000D6B80u, sub_000D6B80); /* call 0x000D6B80 */

loc_0012131A: ;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00121420; /* je: equal / zero */

loc_00121322: ;
    SET_LO16(edi, MEM16(edi + 0x76));
    _fa = (uint32_t)(LO16(edi)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp LO16(edi), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_L(_fas, _fbs)) goto loc_00121420; /* jl: less (signed <) */

loc_0012132F: ;
    _fa = (uint32_t)(ebp) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebp, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00121420; /* je: equal / zero */

loc_00121337: ;
    edx = MEM32(ebp + 0x4C);
    ecx = SX16(LO16(edi));
    _fa = ((int64_t)(int32_t)(ecx) * (int64_t)(int32_t)(0xF0) != (int64_t)(int32_t)((uint32_t)(ecx) * (uint32_t)(0xF0)));
    ecx = (uint32_t)((int32_t)ecx * (int32_t)0xF0);
    eax = MEM32(ecx + edx + 0x80);
    edx = ecx + edx + 0x50;
    MEM32(esp + 0x14) = eax;
    ecx = MEM32(edx + 0x34);
    MEM32(esp + 0x18) = ecx;
    eax = MEM32(edx + 0x38);
    ecx = esp + 0x88;
    MEM32(esp + 0x1C) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012136Cu); RECOMP_ABI_CALL(0x000D5710u, sub_000D5710); /* call 0x000D5710 */

loc_0012136C: ;
    ecx = esp + 0x88;
    PUSH32(esp, ecx);
    edx = esp + 0x4C;
    ecx = esp + 0x40;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121381u); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_00121381: ;
    edx = esp + 0x14;
    PUSH32(esp, edx);
    edx = esp + 0x40;
    ecx = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121391u); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_00121391: ;
    eax = esp + 0x54;
    PUSH32(esp, eax);
    edx = esp + 0x8C;
    ecx = esp + 0x28;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001213A6u); RECOMP_ABI_CALL(0x000D5A00u, sub_000D5A00); /* call 0x000D5A00 */

loc_001213A6: ;
    ecx = MEM32(esp + 0x20);
    _fa = (uint32_t)(MEM32(ecx + 0xC)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x10000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(ecx + 0xC), 0x10000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_001214A9; /* jne: not equal / not zero */

loc_001213B7: ;
    edx = MEM32(esi + 4);
    _fb = (uint32_t)(0xEC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0xEC)) >> 32) & 1);
    edx = edx + 0xEC;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, edx);
    edx = esp + 0x40;
    ecx = esp + 0x78;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001213CEu); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_001213CE: ;
    eax = MEM32(esi + 4);
    _fb = (uint32_t)(0xE0) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0xE0)) >> 32) & 1);
    eax = eax + 0xE0;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, eax);
    edx = esp + 0x78;
    ecx = esp + 0x40;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001213E4u); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_001213E4: ;
    ecx = MEM32(esi + 4);
    _fb = (uint32_t)(0xEC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0xEC)) >> 32) & 1);
    ecx = ecx + 0xEC;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, ecx);
    edx = esp + 0x28;
    ecx = esp + 0x68;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001213FBu); RECOMP_ABI_CALL(0x000D5A00u, sub_000D5A00); /* call 0x000D5A00 */

loc_001213FB: ;
    edx = MEM32(esp + 0x64);
    eax = MEM32(esp + 0x68);
    ecx = MEM32(esp + 0x6C);
    MEM32(esp + 0x24) = edx;
    edx = MEM32(esp + 0x70);
    MEM32(esp + 0x28) = eax;
    MEM32(esp + 0x2C) = ecx;
    MEM32(esp + 0x30) = edx;
    goto loc_001214A9;

loc_00121420: ;
    eax = MEM32(esp + 0x20);
    _fa = (uint32_t)(MEM32(eax + 0xC)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x10000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(eax + 0xC), 0x10000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_00121467; /* je: equal / zero */

loc_0012142D: ;
    ecx = MEM32(esp + 0x48);
    edx = MEM32(esp + 0x4C);
    eax = MEM32(esp + 0x50);
    MEM32(esp + 0x3C) = ecx;
    ecx = MEM32(esp + 0x54);
    MEM32(esp + 0x40) = edx;
    edx = MEM32(esp + 0x58);
    MEM32(esp + 0x44) = eax;
    eax = MEM32(esp + 0x5C);
    MEM32(esp + 0x24) = ecx;
    ecx = MEM32(esp + 0x60);
    MEM32(esp + 0x28) = edx;
    MEM32(esp + 0x2C) = eax;
    MEM32(esp + 0x30) = ecx;
    goto loc_001214A9;

loc_00121467: ;
    edx = MEM32(esi + 4);
    _fb = (uint32_t)(0xEC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0xEC)) >> 32) & 1);
    edx = edx + 0xEC;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, edx);
    edx = esp + 0x4C;
    ecx = esp + 0x40;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012147Eu); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_0012147E: ;
    eax = MEM32(esi + 4);
    _fb = (uint32_t)(0xE0) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0xE0)) >> 32) & 1);
    eax = eax + 0xE0;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    edx = esp + 0x3C;
    PUSH32(esp, eax);
    ecx = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121492u); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_00121492: ;
    ecx = MEM32(esi + 4);
    _fb = (uint32_t)(0xEC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0xEC)) >> 32) & 1);
    ecx = ecx + 0xEC;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, ecx);
    edx = esp + 0x58;
    ecx = esp + 0x28;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001214A9u); RECOMP_ABI_CALL(0x000D5A00u, sub_000D5A00); /* call 0x000D5A00 */

loc_001214A9: ;
    edi = MEM32(esi + 0x2C);
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x30) = edi;
    if (CMP_EQ(_fa, _fb)) goto loc_00121791; /* je: equal / zero */

loc_001214B7: ;
    ebp = MEM32(esp + 0x20);
    goto loc_001214C0;

loc_001214C0: ;
    ebx = MEM32(esi + 8);
    ecx = 0x278A58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001214CDu); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_001214CD: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebx + 0x38)); /* fmul dword ptr [ebx + 0x38] */
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebx + 0x34)); /* fmul dword ptr [ebx + 0x34] */
    MEMF(esp + 0x20) = (float)fp_top(); /* fst */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x236EDC)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x236edc] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_00121557; /* jne: not equal / not zero */

loc_001214EA: ;
    ebx = MEM32(esi + 8);
    ecx = 0x278A58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001214F7u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_001214F7: ;
    fp_top() = RECOMP_FP_PC(fp_top() + fp_top()); /* fadd st(0), st(0) */
    ecx = 0x278A58;
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(0x225C28)); /* fsub dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebx + 0x40)); /* fmul dword ptr [ebx + 0x40] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(ebx + 0x3C)); /* fadd dword ptr [ebx + 0x3c] */
    ebx = MEM32(esi + 8);
    MEMF(esp + 0x34) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121516u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_00121516: ;
    edx = MEM32(esp + 0x20);
    fp_top() = RECOMP_FP_PC(fp_top() + fp_top()); /* fadd st(0), st(0) */
    ecx = MEM32(esp + 0x34);
    PUSH32(esp, edx);
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(0x225C28)); /* fsub dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebx + 0x48)); /* fmul dword ptr [ebx + 0x48] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(ebx + 0x44)); /* fadd dword ptr [ebx + 0x44] */
    MEMF(esp + 0x3C) = (float)fp_top(); fp_pop(); /* fstp */
    eax = MEM32(esp + 0x3C);
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    ecx = esp + 0x70;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121540u); RECOMP_ABI_CALL(0x0010EF50u, sub_0010EF50); /* call 0x0010EF50 */

loc_00121540: ;
    edx = MEM32(esi + 4);
    _fb = (uint32_t)(0xEC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0xEC)) >> 32) & 1);
    edx = edx + 0xEC;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, edx);
    edx = esp + 0x68;
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121555u); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_00121555: ;
    goto loc_00121570;

loc_00121557: ;
    eax = MEM32(0x278BEC);
    MEM32(edi) = eax;
    ecx = MEM32(0x278BF0);
    MEM32(edi + 4) = ecx;
    edx = MEM32(0x278BF4);
    MEM32(edi + 8) = edx;

loc_00121570: ;
    eax = MEM32(ebp + 0xC);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x100000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test eax, 0x100000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_0012168C; /* je: equal / zero */

loc_0012157E: ;
    PUSH32(esp, 4);
    ecx = 0x278A58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012158Au); RECOMP_ABI_CALL(0x000D4290u, sub_000D4290); /* call 0x000D4290 */

loc_0012158A: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(3) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 3 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_A(_fa, _fb)) goto loc_00121743; /* ja: above (unsigned >) */

loc_00121593: ;
    { uint32_t _jt = MEM32(eax * 4 + 0x12179C); /* switch: 4 entries, 4 targets */
    if (_jt == 0x0012159Au) goto loc_0012159A;
    if (_jt == 0x001215ECu) goto loc_001215EC;
    if (_jt == 0x00121615u) goto loc_00121615;
    if (_jt == 0x0012164Fu) goto loc_0012164F;
    g_seh_ebp = ebp; RECOMP_ITAIL(_jt); return; }

loc_0012159A: ;
    fp_push(MEMF(esi + 0x50)); /* fld float */
    eax = esp + 0xA8;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(0x225C3C)); /* fmul dword ptr [0x225c3c] */
    MEM32(esp + 0xA8) = 0xBF000000u;
    MEM32(esp + 0xAC) = 0x3F000000;
    PUSH32(esp, eax);

loc_001215C1: ;
    ecx = 0x278A58;
    MEMF(esp + 0x18) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001215CFu); RECOMP_ABI_CALL(0x000D4300u, sub_000D4300); /* call 0x000D4300 */

loc_001215CF: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0x54)); /* fmul dword ptr [esi + 0x54] */

loc_001215D2: ;
    ecx = 0x278A58;
    MEMF(esp + 0x18) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001215E0u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_001215E0: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0x58)); /* fmul dword ptr [esi + 0x58] */
    MEMF(esp + 0x1C) = (float)fp_top(); fp_pop(); /* fstp */
    goto loc_00121743;

loc_001215EC: ;
    fp_push(MEMF(esi + 0x50)); /* fld float */
    ecx = esp + 0xA0;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(0x2262FC)); /* fmul dword ptr [0x2262fc] */
    MEM32(esp + 0xA0) = 0xBF000000u;
    MEM32(esp + 0xA4) = 0x3F000000;
    PUSH32(esp, ecx);
    goto loc_001215C1;

loc_00121615: ;
    edx = esp + 0xB0;
    PUSH32(esp, edx);
    ecx = 0x278A58;
    MEM32(esp + 0xB4) = 0xBF000000u;
    MEM32(esp + 0xB8) = 0x3F000000;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012163Du); RECOMP_ABI_CALL(0x000D4300u, sub_000D4300); /* call 0x000D4300 */

loc_0012163D: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0x50)); /* fmul dword ptr [esi + 0x50] */
    MEMF(esp + 0x14) = (float)fp_top(); fp_pop(); /* fstp */
    fp_push(MEMF(esi + 0x54)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(0x225C3C)); /* fmul dword ptr [0x225c3c] */
    goto loc_001215D2;

loc_0012164F: ;
    eax = esp + 0x98;
    PUSH32(esp, eax);
    ecx = 0x278A58;
    MEM32(esp + 0x9C) = 0xBF000000u;
    MEM32(esp + 0xA0) = 0x3F000000;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121677u); RECOMP_ABI_CALL(0x000D4300u, sub_000D4300); /* call 0x000D4300 */

loc_00121677: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0x50)); /* fmul dword ptr [esi + 0x50] */
    MEMF(esp + 0x14) = (float)fp_top(); fp_pop(); /* fstp */
    fp_push(MEMF(esi + 0x54)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(0x2262FC)); /* fmul dword ptr [0x2262fc] */
    goto loc_001215D2;

loc_0012168C: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x200000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test eax, 0x200000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_001216CD; /* je: equal / zero */

loc_00121693: ;
    ecx = esp + 0x80;
    PUSH32(esp, ecx);
    ecx = 0x278A58;
    MEM32(esp + 0x84) = 0xBF000000u;
    MEM32(esp + 0x88) = 0x3F000000;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001216BBu); RECOMP_ABI_CALL(0x000D4300u, sub_000D4300); /* call 0x000D4300 */

loc_001216BB: ;
    MEM32(esp + 0x18) = 0;
    MEM32(esp + 0x1C) = 0;
    goto loc_0012173C;

loc_001216CD: ;
    ecx = 0x278A58;
    MEM32(esp + 0x88) = 0xBF000000u;
    MEM32(esp + 0x8C) = 0x3F000000;
    MEM32(esp + 0x74) = 0xBF000000u;
    MEM32(esp + 0x78) = 0x3F000000;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001216FDu); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_001216FD: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0x58)); /* fmul dword ptr [esi + 0x58] */
    edx = esp + 0x88;
    PUSH32(esp, edx);
    ecx = 0x278A58;
    MEMF(esp + 0x3C) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121716u); RECOMP_ABI_CALL(0x000D4300u, sub_000D4300); /* call 0x000D4300 */

loc_00121716: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0x54)); /* fmul dword ptr [esi + 0x54] */
    eax = esp + 0x74;
    PUSH32(esp, eax);
    ecx = 0x278A58;
    MEMF(esp + 0x38) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012172Cu); RECOMP_ABI_CALL(0x000D4300u, sub_000D4300); /* call 0x000D4300 */

loc_0012172C: ;
    ecx = MEM32(esp + 0x34);
    edx = MEM32(esp + 0x38);
    MEM32(esp + 0x18) = ecx;
    MEM32(esp + 0x1C) = edx;

loc_0012173C: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(esi + 0x50)); /* fmul dword ptr [esi + 0x50] */
    MEMF(esp + 0x14) = (float)fp_top(); fp_pop(); /* fstp */

loc_00121743: ;
    eax = esp + 0x24;
    ebx = edi + 0xC;
    PUSH32(esp, eax);
    edx = esp + 0x18;
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121756u); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_00121756: ;
    ecx = esp + 0x3C;
    PUSH32(esp, ecx);
    edx = ebx;
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121764u); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_00121764: ;
    edx = MEM32(esp + 0x24);
    MEM32(edi + 0x18) = edx;
    eax = MEM32(esp + 0x28);
    MEM32(edi + 0x1C) = eax;
    ecx = MEM32(esp + 0x2C);
    MEM32(edi + 0x20) = ecx;
    edx = MEM32(esp + 0x30);
    MEM32(edi + 0x24) = edx;
    eax = MEM32(esi + 0x30);
    edi = MEM32(eax + 0x28);
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x30) = edi;
    if (CMP_NE(_fa, _fb)) goto loc_001214C0; /* jne: not equal / not zero */

loc_00121791: ;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebp);
    POP32(esp, ebx);
    esp = ebp;
    POP32(esp, ebp);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_001217B0
 * Original: 0x001217B0 - 0x001217C2 (18 bytes, 7 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001217B0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001217B0: ;
    PUSH32(esp, esi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001217B8u); RECOMP_ABI_CALL(0x0011D260u, sub_0011D260); /* call 0x0011D260 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001217B8: ;
    MEM32(esi) = 0x236F18;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001217D0
 * Original: 0x001217D0 - 0x001217EB (27 bytes, 8 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001217D0(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_001217D0: ;
    eax = MEM32(esp + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x1F956CEE) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x1F956CEE (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_001217E0; /* jne: not equal / not zero */

loc_001217DB: ;
    SET_LO8(eax, 1);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

loc_001217E0: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xFD21D593u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xFD21D593u (32-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_001217F0
 * Original: 0x001217F0 - 0x001217F6 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001217F0(void)
{
    int _cf = 0; /* carry flag */

loc_001217F0: ;
    eax = 0x1F956CEE;
    esp += 4; return; /* ret */

}

/**
 * sub_00121800
 * Original: 0x00121800 - 0x00121805 (5 bytes, 2 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121800(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00121800: ;
    eax = MEM32(ecx);
    g_seh_ebp = ebp; RECOMP_ITAIL(MEM32(eax + 0x14)); return; /* indirect tail jmp */

}

/**
 * sub_00121810
 * Original: 0x00121810 - 0x00121822 (18 bytes, 7 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121810(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00121810: ;
    PUSH32(esp, esi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121818u); RECOMP_ABI_CALL(0x0011D260u, sub_0011D260); /* call 0x0011D260 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00121818: ;
    MEM32(esi) = 0x236F48;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00121830
 * Original: 0x00121830 - 0x0012184B (27 bytes, 8 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121830(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00121830: ;
    eax = MEM32(esp + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xD3FADEF9u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xD3FADEF9u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00121840; /* jne: not equal / not zero */

loc_0012183B: ;
    SET_LO8(eax, 1);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

loc_00121840: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xFD21D593u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xFD21D593u (32-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_00121850
 * Original: 0x00121850 - 0x00121856 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121850(void)
{
    int _cf = 0; /* carry flag */

loc_00121850: ;
    eax = 0xD3FADEF9u;
    esp += 4; return; /* ret */

}

/**
 * sub_00121860
 * Original: 0x00121860 - 0x00121A68 (520 bytes, 147 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121860(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00121860: ;
    _fb = (uint32_t)(0x68) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x68));
    esp = esp - 0x68;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    esi = ecx;
    ebx = MEM32(esi + 8);
    _fa = (uint32_t)(MEM32(ebx + 0xC)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x10000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(ebx + 0xC), 0x10000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, edi);
    MEM32(esp + 0x20) = ebx;
    if (TEST_Z(_fa, _fb)) goto loc_001218AB; /* je: equal / zero */

loc_00121878: ;
    eax = MEM32(ebx + 0x18);
    MEM32(esp + 0x24) = eax;
    ecx = MEM32(ebx + 0x1C);
    MEM32(esp + 0x28) = ecx;
    edx = MEM32(ebx + 0x20);
    MEM32(esp + 0x2C) = edx;
    eax = MEM32(ebx + 0x24);
    MEM32(esp + 0x54) = eax;
    ecx = MEM32(ebx + 0x28);
    MEM32(esp + 0x58) = ecx;
    edx = MEM32(ebx + 0x2C);
    MEM32(esp + 0x5C) = edx;
    eax = MEM32(ebx + 0x30);
    MEM32(esp + 0x60) = eax;
    goto loc_001218EC;

loc_001218AB: ;
    ecx = MEM32(esi + 4);
    _fb = (uint32_t)(0xEC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0xEC)) >> 32) & 1);
    ecx = ecx + 0xEC;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, ecx);
    edx = ebx + 0x18;
    ecx = esp + 0x28;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001218C1u); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_001218C1: ;
    edx = MEM32(esi + 4);
    _fb = (uint32_t)(0xE0) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0xE0)) >> 32) & 1);
    edx = edx + 0xE0;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, edx);
    edx = esp + 0x28;
    ecx = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001218D6u); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_001218D6: ;
    edx = MEM32(esi + 4);
    eax = ebx + 0x24;
    PUSH32(esp, eax);
    _fb = (uint32_t)(0xEC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0xEC)) >> 32) & 1);
    edx = edx + 0xEC;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx = esp + 0x58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001218ECu); RECOMP_ABI_CALL(0x000D5A00u, sub_000D5A00); /* call 0x000D5A00 */

loc_001218EC: ;
    fp_push((double)SMEM32(esi + 0x3C)); /* fild */
    edi = MEM32(esi + 0x2C);
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0xC) = 0;
    fp_top() = RECOMP_FP_PC(MEMF(0x22897C) / fp_top()); /* fdivr dword ptr [0x22897c] */
    MEM32(esi + 0x30) = edi;
    MEMF(esp + 0x1C) = (float)fp_top(); fp_pop(); /* fstp */
    if (CMP_EQ(_fa, _fb)) goto loc_00121A61; /* je: equal / zero */

loc_0012190F: ;
    PUSH32(esp, ebp);

loc_00121910: ;
    ebp = MEM32(esp + 0x10);
    PUSH32(esp, ebp);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012191Au); RECOMP_ABI_CALL(0x000D44D0u, sub_000D44D0); /* call 0x000D44D0 */

loc_0012191A: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebx + 0x50)); /* fmul dword ptr [ebx + 0x50] */
    PUSH32(esp, ebp);
    MEMF(esp + 0x18) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121927u); RECOMP_ABI_CALL(0x000D4420u, sub_000D4420); /* call 0x000D4420 */

loc_00121927: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebx + 0x50)); /* fmul dword ptr [ebx + 0x50] */
    ecx = MEM32(esp + 0x14);
    edx = esp + 0x58;
    MEM32(esp + 0x38) = ecx;
    ebx = edi + 0xC;
    MEMF(esp + 0x34) = (float)fp_top(); fp_pop(); /* fstp */
    PUSH32(esp, edx);
    edx = esp + 0x38;
    ecx = ebx;
    MEM32(esp + 0x40) = 0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121951u); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_00121951: ;
    edx = esp + 0x28;
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012195Cu); RECOMP_ABI_CALL(0x000D47B0u, sub_000D47B0); /* call 0x000D47B0 */

loc_0012195C: ;
    ebx = MEM32(esi + 8);
    ecx = 0x278A58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121969u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_00121969: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebx + 0x38)); /* fmul dword ptr [ebx + 0x38] */
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebx + 0x34)); /* fmul dword ptr [ebx + 0x34] */
    MEMF(esp + 0x14) = (float)fp_top(); /* fst */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x236F3C)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x236f3c] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_001219EE; /* jne: not equal / not zero */

loc_00121986: ;
    ebx = MEM32(esi + 8);
    ecx = 0x278A58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121993u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_00121993: ;
    fp_top() = RECOMP_FP_PC(fp_top() + fp_top()); /* fadd st(0), st(0) */
    ecx = 0x278A58;
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(0x225C28)); /* fsub dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebx + 0x40)); /* fmul dword ptr [ebx + 0x40] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(ebx + 0x3C)); /* fadd dword ptr [ebx + 0x3c] */
    ebx = MEM32(esi + 8);
    MEMF(esp + 0x1C) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001219B2u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_001219B2: ;
    eax = MEM32(esp + 0x14);
    fp_top() = RECOMP_FP_PC(fp_top() + fp_top()); /* fadd st(0), st(0) */
    edx = MEM32(esp + 0x1C);
    PUSH32(esp, eax);
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(0x225C28)); /* fsub dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(ebx + 0x48)); /* fmul dword ptr [ebx + 0x48] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(ebx + 0x44)); /* fadd dword ptr [ebx + 0x44] */
    MEMF(esp + 0x1C) = (float)fp_top(); fp_pop(); /* fstp */
    ecx = MEM32(esp + 0x1C);
    PUSH32(esp, ecx);
    PUSH32(esp, edx);
    ecx = esp + 0x58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001219DCu); RECOMP_ABI_CALL(0x0010EF50u, sub_0010EF50); /* call 0x0010EF50 */

loc_001219DC: ;
    eax = esp + 0x58;
    PUSH32(esp, eax);
    edx = esp + 0x50;
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001219ECu); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_001219EC: ;
    goto loc_00121A07;

loc_001219EE: ;
    ecx = MEM32(0x278BEC);
    MEM32(edi) = ecx;
    edx = MEM32(0x278BF0);
    MEM32(edi + 4) = edx;
    eax = MEM32(0x278BF4);
    MEM32(edi + 8) = eax;

loc_00121A07: ;
    PUSH32(esp, ebp);
    edx = esp + 0x44;
    ecx = esp + 0x6C;
    MEM32(esp + 0x44) = 0;
    MEM32(esp + 0x48) = 0;
    MEM32(esp + 0x4C) = 0x3F800000;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121A2Du); RECOMP_ABI_CALL(0x000D55D0u, sub_000D55D0); /* call 0x000D55D0 */

loc_00121A2D: ;
    ecx = esp + 0x68;
    PUSH32(esp, ecx);
    ecx = edi + 0x18;
    edx = esp + 0x5C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121A3Eu); RECOMP_ABI_CALL(0x000D5A00u, sub_000D5A00); /* call 0x000D5A00 */

loc_00121A3E: ;
    fp_push(MEMF(esp + 0x10)); /* fld float */
    edx = MEM32(esi + 0x30);
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(esp + 0x20)); /* fadd dword ptr [esp + 0x20] */
    edi = MEM32(edx + 0x28);
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEMF(esp + 0x10) = (float)fp_top(); fp_pop(); /* fstp */
    MEM32(esi + 0x30) = edi;
    if (CMP_EQ(_fa, _fb)) goto loc_00121A60; /* je: equal / zero */

loc_00121A57: ;
    ebx = MEM32(esp + 0x24);
    goto loc_00121910;

loc_00121A60: ;
    POP32(esp, ebp);

loc_00121A61: ;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);
    _fb = (uint32_t)(0x68) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x68)) >> 32) & 1);
    esp = esp + 0x68;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_00121A70
 * Original: 0x00121A70 - 0x00121A82 (18 bytes, 7 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121A70(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00121A70: ;
    PUSH32(esp, esi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121A78u); RECOMP_ABI_CALL(0x0011D260u, sub_0011D260); /* call 0x0011D260 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00121A78: ;
    MEM32(esi) = 0x236F78;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00121A90
 * Original: 0x00121A90 - 0x00121AAB (27 bytes, 8 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121A90(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00121A90: ;
    eax = MEM32(esp + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xABEED19Du) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xABEED19Du (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00121AA0; /* jne: not equal / not zero */

loc_00121A9B: ;
    SET_LO8(eax, 1);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

loc_00121AA0: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xFD21D593u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xFD21D593u (32-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_00121AB0
 * Original: 0x00121AB0 - 0x00121AB6 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121AB0(void)
{
    int _cf = 0; /* carry flag */

loc_00121AB0: ;
    eax = 0xABEED19Du;
    esp += 4; return; /* ret */

}

/**
 * sub_00121AC0
 * Original: 0x00121AC0 - 0x00121ADE (30 bytes, 11 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121AC0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00121AC0: ;
    PUSH32(esp, esi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121AC8u); RECOMP_ABI_CALL(0x0011D2C0u, sub_0011D2C0); /* call 0x0011D2C0 */

loc_00121AC8: ;
    _fa = (uint32_t)(MEM8(esp + 8)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 8), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_00121AD8; /* je: equal / zero */

loc_00121ACF: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121AD5u); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_00121AD5: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_00121AD8: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_00121AE0
 * Original: 0x00121AE0 - 0x00121C61 (385 bytes, 113 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121AE0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00121AE0: ;
    _fb = (uint32_t)(0x34) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x34));
    esp = esp - 0x34;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    ebx = ecx;
    PUSH32(esp, edi);
    edi = MEM32(ebx + 8);
    _fa = (uint32_t)(MEM32(edi + 0xC)) & 0xFFFFFFFFu; _fb = (uint32_t)(0x10000) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(edi + 0xC), 0x10000 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_00121B27; /* je: equal / zero */

loc_00121AF4: ;
    eax = MEM32(edi + 0x18);
    MEM32(esp + 0x18) = eax;
    ecx = MEM32(edi + 0x1C);
    MEM32(esp + 0x1C) = ecx;
    edx = MEM32(edi + 0x20);
    MEM32(esp + 0x20) = edx;
    eax = MEM32(edi + 0x24);
    MEM32(esp + 0x30) = eax;
    ecx = MEM32(edi + 0x28);
    MEM32(esp + 0x34) = ecx;
    edx = MEM32(edi + 0x2C);
    MEM32(esp + 0x38) = edx;
    eax = MEM32(edi + 0x30);
    MEM32(esp + 0x3C) = eax;
    goto loc_00121B68;

loc_00121B27: ;
    ecx = MEM32(ebx + 4);
    _fb = (uint32_t)(0xEC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0xEC)) >> 32) & 1);
    ecx = ecx + 0xEC;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, ecx);
    edx = edi + 0x18;
    ecx = esp + 0x1C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121B3Du); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_00121B3D: ;
    edx = MEM32(ebx + 4);
    _fb = (uint32_t)(0xE0) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0xE0)) >> 32) & 1);
    edx = edx + 0xE0;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, edx);
    edx = esp + 0x1C;
    ecx = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121B52u); RECOMP_ABI_CALL(0x000D4770u, sub_000D4770); /* call 0x000D4770 */

loc_00121B52: ;
    edx = MEM32(ebx + 4);
    eax = edi + 0x24;
    PUSH32(esp, eax);
    _fb = (uint32_t)(0xEC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edx) + (uint64_t)(0xEC)) >> 32) & 1);
    edx = edx + 0xEC;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx = esp + 0x34;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121B68u); RECOMP_ABI_CALL(0x000D5A00u, sub_000D5A00); /* call 0x000D5A00 */

loc_00121B68: ;
    esi = MEM32(ebx + 0x2C);
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(ebx + 0x30) = esi;
    if (CMP_EQ(_fa, _fb)) goto loc_00121C5A; /* je: equal / zero */

loc_00121B76: ;
    ecx = 0x278A58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121B80u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_00121B80: ;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(edi + 0x38)); /* fmul dword ptr [edi + 0x38] */
    fp_top() = RECOMP_FP_PC(MEMF(0x225C28) - fp_top()); /* fsubr dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(edi + 0x34)); /* fmul dword ptr [edi + 0x34] */
    MEMF(esp + 0xC) = (float)fp_top(); /* fst */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x236F6C)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x236f6c] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_00121BFF; /* jne: not equal / not zero */

loc_00121B9D: ;
    ecx = 0x278A58;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121BA7u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_00121BA7: ;
    fp_top() = RECOMP_FP_PC(fp_top() + fp_top()); /* fadd st(0), st(0) */
    ecx = 0x278A58;
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(0x225C28)); /* fsub dword ptr [0x225c28] */
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(edi + 0x40)); /* fmul dword ptr [edi + 0x40] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(edi + 0x3C)); /* fadd dword ptr [edi + 0x3c] */
    MEMF(esp + 0x14) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121BC3u); RECOMP_ABI_CALL(0x000D42C0u, sub_000D42C0); /* call 0x000D42C0 */

loc_00121BC3: ;
    ecx = MEM32(esp + 0xC);
    fp_top() = RECOMP_FP_PC(fp_top() + fp_top()); /* fadd st(0), st(0) */
    eax = MEM32(esp + 0x14);
    PUSH32(esp, ecx);
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(0x225C28)); /* fsub dword ptr [0x225c28] */
    ecx = esp + 0x28;
    fp_top() = RECOMP_FP_PC(fp_top() * MEMF(edi + 0x48)); /* fmul dword ptr [edi + 0x48] */
    fp_top() = RECOMP_FP_PC(fp_top() + MEMF(edi + 0x44)); /* fadd dword ptr [edi + 0x44] */
    MEMF(esp + 0x14) = (float)fp_top(); fp_pop(); /* fstp */
    edx = MEM32(esp + 0x14);
    PUSH32(esp, edx);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121BEDu); RECOMP_ABI_CALL(0x0010EF50u, sub_0010EF50); /* call 0x0010EF50 */

loc_00121BED: ;
    ecx = esp + 0x30;
    PUSH32(esp, ecx);
    edx = esp + 0x28;
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121BFDu); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_00121BFD: ;
    goto loc_00121C18;

loc_00121BFF: ;
    edx = MEM32(0x278BEC);
    MEM32(esi) = edx;
    eax = MEM32(0x278BF0);
    MEM32(esi + 4) = eax;
    ecx = MEM32(0x278BF4);
    MEM32(esi + 8) = ecx;

loc_00121C18: ;
    edx = MEM32(esp + 0x18);
    MEM32(esi + 0xC) = edx;
    eax = MEM32(esp + 0x1C);
    MEM32(esi + 0x10) = eax;
    ecx = MEM32(esp + 0x20);
    MEM32(esi + 0x14) = ecx;
    edx = MEM32(esp + 0x30);
    MEM32(esi + 0x18) = edx;
    eax = MEM32(esp + 0x34);
    MEM32(esi + 0x1C) = eax;
    ecx = MEM32(esp + 0x38);
    MEM32(esi + 0x20) = ecx;
    edx = MEM32(esp + 0x3C);
    MEM32(esi + 0x24) = edx;
    eax = MEM32(ebx + 0x30);
    esi = MEM32(eax + 0x28);
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(ebx + 0x30) = esi;
    if (CMP_NE(_fa, _fb)) goto loc_00121B76; /* jne: not equal / not zero */

loc_00121C5A: ;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);
    _fb = (uint32_t)(0x34) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x34)) >> 32) & 1);
    esp = esp + 0x34;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_00121C70
 * Original: 0x00121C70 - 0x00121C80 (16 bytes, 4 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121C70(void)
{
    int _cf = 0; /* carry flag */

loc_00121C70: ;
    eax = ecx;
    MEM32(eax) = 0x236FA8;
    MEM32(eax + 4) = 0;
    esp += 4; return; /* ret */

}

/**
 * sub_00121C80
 * Original: 0x00121C80 - 0x00121CA0 (32 bytes, 5 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121C80(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00121C80: ;
    ecx = MEM32(esp + 4);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0x16D2BCB2) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0x16D2BCB2 (32-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_00121CA0
 * Original: 0x00121CA0 - 0x00121CA6 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121CA0(void)
{
    int _cf = 0; /* carry flag */

loc_00121CA0: ;
    eax = 0x16D2BCB2;
    esp += 4; return; /* ret */

}

/**
 * sub_00121CB0
 * Original: 0x00121CB0 - 0x00121CBA (10 bytes, 3 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121CB0(void)
{
    int _cf = 0; /* carry flag */

loc_00121CB0: ;
    eax = MEM32(esp + 4);
    MEM32(ecx + 4) = eax;
    esp += 8; return; /* ret 4 */

}

/**
 * sub_00121CC0
 * Original: 0x00121CC0 - 0x00121CC7 (7 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121CC0(void)
{
    int _cf = 0; /* carry flag */

loc_00121CC0: ;
    MEM32(ecx) = 0x236FA8;
    esp += 4; return; /* ret */

}

/**
 * sub_00121CD0
 * Original: 0x00121CD0 - 0x00121CEF (31 bytes, 11 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121CD0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00121CD0: ;
    _fa = (uint32_t)(MEM8(esp + 4)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 4), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, esi);
    esi = ecx;
    MEM32(esi) = 0x236FA8;
    if (TEST_Z(_fa, _fb)) goto loc_00121CE9; /* je: equal / zero */

loc_00121CE0: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121CE6u); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_00121CE6: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_00121CE9: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_00121CF0
 * Original: 0x00121CF0 - 0x00121D68 (120 bytes, 50 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121CF0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00121CF0: ;
    eax = MEM32(ecx + 0x10);
    PUSH32(esp, ebx);
    _cf = 0; /* xor clears CF */
    ebx = 0; /* xor self */
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 1 (32-bit) */
    _cf = (int)(_fa < _fb);
    PUSH32(esp, edi);
    edi = MEM32(ecx);
    if (CMP_LE(_fas, _fbs)) goto loc_00121D63; /* jle: less or equal (signed <=) */

loc_00121CFE: ;
    PUSH32(esp, ebp);
    PUSH32(esp, esi);

loc_00121D00: ;
    esi = MEM32(edi);
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    edx = edi;
    if (CMP_EQ(_fa, _fb)) goto loc_00121D54; /* je: equal / zero */

loc_00121D08: ;
    goto loc_00121D10;

loc_00121D10: ;
    eax = MEM32(esi + 8);
    fp_push(MEMF(eax + 0xB0)); /* fld float */
    ebp = MEM32(edx + 8);
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(ebp + 0xB0)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [ebp + 0xb0] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_00121D2B; /* jp: parity */

loc_00121D29: ;
    edx = esi;

loc_00121D2B: ;
    esi = MEM32(esi);
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00121D10; /* jne: not equal / not zero */

loc_00121D31: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, edi (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_00121D54; /* je: equal / zero */

loc_00121D35: ;
    eax = MEM32(edx);
    esi = MEM32(edx + 4);
    MEM32(eax + 4) = esi;
    eax = MEM32(edx + 4);
    esi = MEM32(edx);
    MEM32(eax) = esi;
    eax = MEM32(edi + 4);
    MEM32(edx + 4) = eax;
    MEM32(edx) = edi;
    eax = MEM32(edi + 4);
    MEM32(eax) = edx;
    MEM32(edi + 4) = edx;

loc_00121D54: ;
    edi = MEM32(edx);
    edx = MEM32(ecx + 0x10);
    ebx++;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fb = (uint32_t)(ebx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(edx) < (uint32_t)(ebx));
    edx = edx - ebx;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 1 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_G(_fas, _fbs)) goto loc_00121D00; /* jg: greater (signed >) */

loc_00121D61: ;
    POP32(esp, esi);
    POP32(esp, ebp);

loc_00121D63: ;
    POP32(esp, edi);
    POP32(esp, ebx);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_00121D70
 * Original: 0x00121D70 - 0x00121DFF (143 bytes, 50 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00121D70(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00121D70: ;
    _fb = (uint32_t)(0x20) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x20));
    esp = esp - 0x20;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, ebx);
    PUSH32(esp, ebp);
    ebp = ecx;
    ebx = MEM32(ebp + 0x1C);
    eax = ebp + 0x1C;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebx, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_00121DF9; /* je: equal / zero */

loc_00121D81: ;
    PUSH32(esp, esi);
    PUSH32(esp, edi);

loc_00121D83: ;
    esi = MEM32(ebx + 8);
    _fa = (uint32_t)(MEM8(esi + 0xA8)) & 0xFFu; _fb = (uint32_t)(0x40) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esi + 0xA8), 0x40 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_00121DEE; /* je: equal / zero */

loc_00121D8F: ;
    ecx = MEM32(esi + 0xA0);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00121DB6; /* je: equal / zero */

loc_00121D99: ;
    edi = ecx + 0xB4;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121DA4u); RECOMP_ABI_CALL(0x0011A920u, sub_0011A920); /* call 0x0011A920 */

loc_00121DA4: ;
    PUSH32(esp, eax);
    edx = edi;
    ecx = esp + 0x24;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121DB0u); RECOMP_ABI_CALL(0x00093310u, sub_00093310); /* call 0x00093310 */

loc_00121DB0: ;
    ecx = esp + 0x20;
    goto loc_00121DD9;

loc_00121DB6: ;
    edx = MEM32(esi + 0x68);
    ecx = MEM32(esi + 0x70);
    eax = MEM32(esi + 0x6C);
    MEM32(esp + 0x10) = edx;
    edx = MEM32(0x236720);
    MEM32(esp + 0x18) = ecx;
    MEM32(esp + 0x14) = eax;
    MEM32(esp + 0x1C) = edx;
    ecx = esp + 0x10;

loc_00121DD9: ;
    eax = esi + 0x10;
    PUSH32(esp, eax);
    PUSH32(esp, esi);
    PUSH32(esp, ecx);
    ecx = MEM32(ebp + 0x10);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121DE7u); RECOMP_ABI_CALL(0x0019F540u, sub_0019F540); /* call 0x0019F540 */

loc_00121DE7: ;
    _cf = 0; /* logical op clears CF */
    MEM32(esi + 0xA8) = MEM32(esi + 0xA8) & 0xFFFFFFBFu;
    _fa = (uint32_t)(MEM32(esi + 0xA8)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */

loc_00121DEE: ;
    ebx = MEM32(ebx);
    eax = ebp + 0x1C;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebx, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00121D83; /* jne: not equal / not zero */

loc_00121DF7: ;
    POP32(esp, edi);
    POP32(esp, esi);

loc_00121DF9: ;
    POP32(esp, ebp);
    POP32(esp, ebx);
    _fb = (uint32_t)(0x20) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x20)) >> 32) & 1);
    esp = esp + 0x20;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00121E00
 * Original: 0x00121E00 - 0x00122064 (612 bytes, 188 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: standard_frame
 */
void sub_00121E00(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* prologue saves caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00121E00: ;
    PUSH32(esp, ebp);
    ebp = esp;
    g_ebp = ebp; /* publish frame for frameless callees */
    g_seh_ebp = ebp;
    _fb = (uint32_t)(0xC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0xC));
    esp = esp - 0xC;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    esi = ecx;
    ebx = esi + 0x6C;
    PUSH32(esp, edi);
    edi = MEM32(ebx);
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(ebx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, ebx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_00121E79; /* je: equal / zero */

loc_00121E14: ;
    ecx = MEM32(edi + 8);
    PUSH32(esp, 0xC0000000u);
    MEM32(ebp + -4) = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121E24u); RECOMP_ABI_CALL(0x0011BA90u, sub_0011BA90); /* call 0x0011BA90 */

loc_00121E24: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00121E73; /* je: equal / zero */

loc_00121E28: ;
    eax = MEM32(edi);
    ecx = MEM32(edi + 4);
    MEM32(ecx) = eax;
    MEM32(eax + 4) = ecx;
    MEM32(edi) = 0;
    MEM32(edi + 4) = 0;
    MEM32(ebx + 0xC) = MEM32(ebx + 0xC) - 1;
    _fa = (uint32_t)(MEM32(ebx + 0xC)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    ecx = MEM32(ebx + 0x20);
    MEM32(edi) = ecx;
    MEM32(ebx + 0x20) = edi;
    MEM32(ebx + 0x24) = MEM32(ebx + 0x24) - 1;
    _fa = (uint32_t)(MEM32(ebx + 0x24)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    edi = eax;
    eax = MEM32(ebp + -4);
    edx = MEM32(eax + 0xA8);
    _cf = 0; /* logical op clears CF */
    edx = edx & 0xFFFFFFFBu;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _cf = 0; /* logical op clears CF */
    edx = edx | 3;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    MEM32(eax + 0xA8) = edx;
    PUSH32(esp, 0);
    eax = ebp + -4;
    PUSH32(esp, eax);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121E71u); RECOMP_ABI_CALL(0x00118F40u, sub_00118F40); /* call 0x00118F40 */

loc_00121E71: ;
    goto loc_00121E75;

loc_00121E73: ;
    edi = MEM32(edi);

loc_00121E75: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(ebx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, ebx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00121E14; /* jne: not equal / not zero */

loc_00121E79: ;
    eax = MEM32(esi + 0xE8);
    if (((2) & 31u)) _cf = (int)(((uint32_t)(eax) >> ((32 - (((2) & 31u))) & 31u)) & 1u);
    eax = (uint32_t)(eax) << ((2) & 31u);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    _fb = (uint32_t)(3) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(3)) >> 32) & 1);
    eax = eax + 3;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _cf = 0; /* logical op clears CF */
    eax = eax & 0xFFFFFFFCu;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _cf = 0; /* xor clears CF */
    edi = 0; /* xor self */
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121E8Fu); RECOMP_ABI_CALL(0x00139D50u, sub_00139D50); /* call 0x00139D50 */

loc_00121E8F: ;
    eax = MEM32(esi + 0xEC);
    ecx = esi + 0xEC;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(ebp + -4) = esp;
    if (CMP_EQ(_fa, _fb)) goto loc_00121EF9; /* je: equal / zero */

loc_00121EA2: ;
    goto loc_00121EB0;

loc_00121EB0: ;
    edx = MEM32(eax + 8);
    _fa = (uint32_t)(MEM32(edx + 0x10C)) & 0xFFFFFFFFu; _fb = (uint32_t)(0xC0000000u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(edx + 0x10C), 0xC0000000u (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_00121EF3; /* je: equal / zero */

loc_00121EBF: ;
    ebx = MEM32(ebp + -4);
    MEM32(ebx + edi * 4) = edx;
    edx = MEM32(eax);
    ebx = MEM32(eax + 4);
    MEM32(ebx) = edx;
    MEM32(edx + 4) = ebx;
    MEM32(eax) = 0;
    MEM32(eax + 4) = 0;
    ebx = MEM32(ecx + 0xC);
    edi++;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    ebx--;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    MEM32(ecx + 0xC) = ebx;
    ebx = MEM32(ecx + 0x20);
    MEM32(eax) = ebx;
    MEM32(ecx + 0x20) = eax;
    MEM32(ecx + 0x24) = MEM32(ecx + 0x24) - 1;
    _fa = (uint32_t)(MEM32(ecx + 0x24)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    eax = edx;
    goto loc_00121EF5;

loc_00121EF3: ;
    eax = MEM32(eax);

loc_00121EF5: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00121EB0; /* jne: not equal / not zero */

loc_00121EF9: ;
    ecx = MEM32(esi + 0x13C);
    edx = MEM32(esi + 0x138);
    eax = ecx;
    _fb = (uint32_t)(edx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(eax) < (uint32_t)(edx));
    eax = eax - edx;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, edi (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_00121FDE; /* jge: greater or equal (signed >=) */

loc_00121F11: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_LE(_fas, _fbs)) goto loc_00121F7E; /* jle: less or equal (signed <=) */

loc_00121F15: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00121FDE; /* je: equal / zero */

loc_00121F1D: ;
    /* nop */

loc_00121F20: ;
    ecx = MEM32(esi + 0x118);
    ebx = MEM32(ecx + 8);
    eax = ecx;
    ecx = MEM32(eax);
    edx = MEM32(eax + 4);
    MEM32(edx) = ecx;
    MEM32(ecx + 4) = edx;
    MEM32(eax) = 0;
    MEM32(eax + 4) = 0;
    ecx = MEM32(esi + 0x120);
    edx = MEM32(esi + 0x134);
    ecx--;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    MEM32(esi + 0x120) = ecx;
    MEM32(eax) = edx;
    MEM32(esi + 0x134) = eax;
    edx = MEM32(esi + 0x138);
    edx--;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    PUSH32(esp, ebx);
    ecx = esi;
    MEM32(esi + 0x138) = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121F72u); RECOMP_ABI_CALL(0x001169A0u, sub_001169A0); /* call 0x001169A0 */

loc_00121F72: ;
    eax = MEM32(esi + 0x138);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_00121F20; /* jne: not equal / not zero */

loc_00121F7C: ;
    goto loc_00121FDE;

loc_00121F7E: ;
    ecx = edi;
    _fb = (uint32_t)(eax) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(ecx) < (uint32_t)(eax));
    ecx = ecx - eax;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_00121FDE; /* jle: less or equal (signed <=) */

loc_00121F86: ;
    MEM32(ebp + -8) = ecx;
    /* nop */

loc_00121F90: ;
    eax = MEM32(esi + 0x118);
    ebx = MEM32(eax + 8);
    ecx = MEM32(eax);
    edx = MEM32(eax + 4);
    MEM32(edx) = ecx;
    MEM32(ecx + 4) = edx;
    MEM32(eax) = 0;
    MEM32(eax + 4) = 0;
    MEM32(esi + 0x120) = MEM32(esi + 0x120) - 1;
    _fa = (uint32_t)(MEM32(esi + 0x120)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    ecx = MEM32(esi + 0x134);
    MEM32(eax) = ecx;
    MEM32(esi + 0x134) = eax;
    edx = MEM32(esi + 0x138);
    edx--;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    PUSH32(esp, ebx);
    ecx = esi;
    MEM32(esi + 0x138) = edx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00121FD9u); RECOMP_ABI_CALL(0x001169A0u, sub_001169A0); /* call 0x001169A0 */

loc_00121FD9: ;
    MEM32(ebp + -8) = MEM32(ebp + -8) - 1;
    _fa = (uint32_t)(MEM32(ebp + -8)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    if ((_fa != 0)) goto loc_00121F90; /* jne: not equal / not zero */

loc_00121FDE: ;
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_0012203D; /* jle: less or equal (signed <=) */

loc_00121FE4: ;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(esi + 0x13C)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, MEM32(esi + 0x13C) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_0012203D; /* jge: greater or equal (signed >=) */

loc_00121FEC: ;
    eax = MEM32(ebp + -4);
    ecx = MEM32(eax + edx * 4);
    MEM32(ebp + -12) = ecx;
    ecx = MEM32(esi + 0x114);
    eax = MEM32(ecx + 4);
    MEM32(ebp + -8) = eax;
    MEM32(esi + 0x120) = MEM32(esi + 0x120) + 1;
    _fa = (uint32_t)(MEM32(esi + 0x120)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    eax = MEM32(esi + 0x134);
    ebx = MEM32(eax);
    MEM32(esi + 0x134) = ebx;
    ebx = MEM32(ebp + -8);
    MEM32(eax + 4) = ebx;
    ebx = MEM32(ebp + -12);
    MEM32(eax) = ecx;
    MEM32(eax + 8) = ebx;
    MEM32(ecx + 4) = eax;
    ecx = MEM32(ebp + -8);
    MEM32(ecx) = eax;
    ebx = MEM32(esi + 0x138);
    ebx++;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    edx++;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, edi (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(esi + 0x138) = ebx;
    if (CMP_L(_fas, _fbs)) goto loc_00121FE4; /* jl: less (signed <) */

loc_0012203D: ;
    ebx = MEM32(esi + 0x13C);
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fb = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebx, edi (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_0012205A; /* jge: greater or equal (signed >=) */

loc_00122047: ;
    edx = MEM32(ebp + -4);
    eax = MEM32(edx + ebx * 4);
    PUSH32(esp, eax);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122055u); RECOMP_ABI_CALL(0x001169A0u, sub_001169A0); /* call 0x001169A0 */

loc_00122055: ;
    ebx++;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fb = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ebx, edi (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_00122047; /* jl: less (signed <) */

loc_0012205A: ;
    esp = ebp + -24;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);
    esp = ebp;
    POP32(esp, ebp);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00122070
 * Original: 0x00122070 - 0x001224A7 (1079 bytes, 355 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: standard_frame
 */
void sub_00122070(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* prologue saves caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)

loc_00122070: ;
    PUSH32(esp, ebp);
    ebp = esp;
    g_ebp = ebp; /* publish frame for frameless callees */
    g_seh_ebp = ebp;
    _fb = (uint32_t)(0x20) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x20));
    esp = esp - 0x20;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, ebx);
    ebx = ecx;
    ecx = MEM32(ebx + 0xE4);
    eax = MEM32(ecx);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    if (CMP_EQ(_fa, _fb)) goto loc_001220A4; /* je: equal / zero */

loc_00122087: ;
    goto loc_00122090;

loc_00122090: ;
    ecx = MEM32(eax + 8);
    _cf = 0; /* logical op clears CF */
    MEM32(ecx + 0xA8) = MEM32(ecx + 0xA8) & 0xFFFFFFDFu;
    _fa = (uint32_t)(MEM32(ecx + 0xA8)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    eax = MEM32(eax);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(ebx + 0xE4)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, MEM32(ebx + 0xE4) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00122090; /* jne: not equal / not zero */

loc_001220A4: ;
    eax = MEM32(ebx + 0xE4);
    esi = ebx + 0x94;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(esi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, esi (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_001220BA; /* jne: not equal / not zero */

loc_001220B4: ;
    esi = ebx + 0xBC;

loc_001220BA: ;
    PUSH32(esp, ecx);
    eax = esp;
    PUSH32(esp, ecx);
    MEM32(eax) = esi;
    ecx = MEM32(esi);
    eax = esp;
    edx = ebp + -24;
    MEM32(eax) = ecx;
    PUSH32(esp, edx);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001220D1u); RECOMP_ABI_CALL(0x0006D510u, sub_0006D510); /* call 0x0006D510 */

loc_001220D1: ;
    eax = MEM32(ebx + 0x110);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(ebx + 0xE8)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, MEM32(ebx + 0xE8) (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(ebp + -4) = eax;
    if (CMP_GE(_fas, _fbs)) goto loc_0012249D; /* jge: greater or equal (signed >=) */

loc_001220E6: ;
    edx = MEM32(ebx + 0x58);
    eax = ebx + 0x58;
    _cf = 0; /* xor clears CF */
    ecx = 0; /* xor self */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(ebp + -8) = ecx;
    MEM32(ebp + -12) = edx;
    if (CMP_EQ(_fa, _fb)) goto loc_0012216C; /* je: equal / zero */

loc_001220F8: ;
    goto loc_00122100;

loc_001220FA: ;
    edx = MEM32(ebp + -12);
    /* nop */

loc_00122100: ;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(0x258D48)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, MEM32(0x258D48) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_00122172; /* jge: greater or equal (signed >=) */

loc_00122108: ;
    eax = MEM32(ebp + -4);
    edi = MEM32(ebx + 0xE8);
    _fb = (uint32_t)(ecx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(ecx)) >> 32) & 1);
    eax = eax + ecx;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, edi (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_0012216C; /* jge: greater or equal (signed >=) */

loc_00122117: ;
    edi = MEM32(edx + 8);
    PUSH32(esp, 0xC0000000u);
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122126u); RECOMP_ABI_CALL(0x0011BA90u, sub_0011BA90); /* call 0x0011BA90 */

loc_00122126: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0012215A; /* jne: not equal / not zero */

loc_0012212A: ;
    edx = MEM32(esi + 0xC);
    ecx = MEM32(esi + 4);
    eax = MEM32(ebp + -8);
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    edx++;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    MEM32(esi + 0xC) = edx;
    MEM32(ebp + -8) = eax;
    eax = MEM32(esi + 0x20);
    edx = MEM32(eax);
    MEM32(esi + 0x20) = edx;
    MEM32(eax + 4) = ecx;
    MEM32(eax) = esi;
    MEM32(eax + 8) = edi;
    MEM32(esi + 4) = eax;
    MEM32(ecx) = eax;
    MEM32(esi + 0x24) = MEM32(esi + 0x24) + 1;
    _fa = (uint32_t)(MEM32(esi + 0x24)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _cf = 0; /* logical op clears CF */
    MEM32(edi + 0xA8) = MEM32(edi + 0xA8) | 0x20;
    _fa = (uint32_t)(MEM32(edi + 0xA8)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */

loc_0012215A: ;
    eax = MEM32(ebp + -12);
    eax = MEM32(eax);
    ecx = ebx + 0x58;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    ecx = MEM32(ebp + -8);
    MEM32(ebp + -12) = eax;
    if (CMP_NE(_fa, _fb)) goto loc_001220FA; /* jne: not equal / not zero */

loc_0012216C: ;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(0x258D48)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, MEM32(0x258D48) (32-bit) */
    _cf = (int)(_fa < _fb);

loc_00122172: ;
    if (CMP_LE(_fas, _fbs)) goto loc_0012218E; /* jle: less or equal (signed <=) */

loc_00122174: ;
    fp_push(MEMF(ebx + 0x2D0)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C20)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c20] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0012218E; /* jp: parity */

loc_00122187: ;
    MEM8(ebx + 0x2D4) = 1;

loc_0012218E: ;
    eax = MEM32(ebp + -4);
    edx = MEM32(ebx + 0x44);
    _fb = (uint32_t)(ecx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(ecx)) >> 32) & 1);
    eax = eax + ecx;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEM32(ebp + -4) = eax;
    eax = ebx + 0x44;
    _cf = 0; /* xor clears CF */
    ecx = 0; /* xor self */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(ebp + -8) = ecx;
    MEM32(ebp + -12) = edx;
    if (CMP_EQ(_fa, _fb)) goto loc_0012221C; /* je: equal / zero */

loc_001221A8: ;
    goto loc_001221B0;

loc_001221AA: ;
    edx = MEM32(ebp + -12);
    /* nop */

loc_001221B0: ;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(0x258D44)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, MEM32(0x258D44) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_00122222; /* jge: greater or equal (signed >=) */

loc_001221B8: ;
    eax = MEM32(ebp + -4);
    edi = MEM32(ebx + 0xE8);
    _fb = (uint32_t)(ecx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(ecx)) >> 32) & 1);
    eax = eax + ecx;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, edi (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_GE(_fas, _fbs)) goto loc_0012221C; /* jge: greater or equal (signed >=) */

loc_001221C7: ;
    edi = MEM32(edx + 8);
    PUSH32(esp, 0xC0000000u);
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001221D6u); RECOMP_ABI_CALL(0x0011BA90u, sub_0011BA90); /* call 0x0011BA90 */

loc_001221D6: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0012220A; /* jne: not equal / not zero */

loc_001221DA: ;
    edx = MEM32(esi + 0xC);
    ecx = MEM32(esi + 4);
    eax = MEM32(ebp + -8);
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    edx++;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    MEM32(esi + 0xC) = edx;
    MEM32(ebp + -8) = eax;
    eax = MEM32(esi + 0x20);
    edx = MEM32(eax);
    MEM32(esi + 0x20) = edx;
    MEM32(eax + 4) = ecx;
    MEM32(eax) = esi;
    MEM32(eax + 8) = edi;
    MEM32(esi + 4) = eax;
    MEM32(ecx) = eax;
    MEM32(esi + 0x24) = MEM32(esi + 0x24) + 1;
    _fa = (uint32_t)(MEM32(esi + 0x24)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _cf = 0; /* logical op clears CF */
    MEM32(edi + 0xA8) = MEM32(edi + 0xA8) | 0x20;
    _fa = (uint32_t)(MEM32(edi + 0xA8)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */

loc_0012220A: ;
    eax = MEM32(ebp + -12);
    eax = MEM32(eax);
    ecx = ebx + 0x44;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    ecx = MEM32(ebp + -8);
    MEM32(ebp + -12) = eax;
    if (CMP_NE(_fa, _fb)) goto loc_001221AA; /* jne: not equal / not zero */

loc_0012221C: ;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(0x258D44)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, MEM32(0x258D44) (32-bit) */
    _cf = (int)(_fa < _fb);

loc_00122222: ;
    if (CMP_LE(_fas, _fbs)) goto loc_0012223E; /* jle: less or equal (signed <=) */

loc_00122224: ;
    fp_push(MEMF(ebx + 0x2D0)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C20)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c20] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0012223E; /* jp: parity */

loc_00122237: ;
    MEM8(ebx + 0x2D4) = 1;

loc_0012223E: ;
    edi = MEM32(ebx + 0xE8);
    _fb = (uint32_t)(ecx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(edi) < (uint32_t)(ecx));
    edi = edi - ecx;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    _fb = (uint32_t)(MEM32(ebp + -4)) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(edi) < (uint32_t)(MEM32(ebp + -4)));
    edi = edi - MEM32(ebp + -4);
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_001223F5; /* jle: less or equal (signed <=) */

loc_00122251: ;
    ecx = MEM32(0x286768);
    edx = MEM32(ecx + 0x304C);
    eax = MEM32(edx + 0x14);
    eax = MEM32(eax + 0x10);
    fp_push(MEMF(eax + 0x24)); /* fld float */
    ecx = MEM32(eax + 0x20);
    _fb = (uint32_t)(0x20) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0x20)) >> 32) & 1);
    eax = eax + 0x20;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEMF(ebp + -28) = (float)fp_top(); fp_pop(); /* fstp */
    eax = edi * 4;
    _fb = (uint32_t)(3) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(3)) >> 32) & 1);
    eax = eax + 3;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _cf = 0; /* logical op clears CF */
    eax = eax & 0xFFFFFFFCu;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    MEM32(ebp + -32) = ecx;
    MEM32(ebp + -4) = 0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012228Bu); RECOMP_ABI_CALL(0x00139D50u, sub_00139D50); /* call 0x00139D50 */

loc_0012228B: ;
    ecx = MEM32(ebx + 0x10);
    eax = esp;
    PUSH32(esp, edi);
    edx = ebp + -4;
    PUSH32(esp, edx);
    PUSH32(esp, eax);
    MEM32(ebp + -8) = eax;
    eax = ebp + -32;
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001222A2u); RECOMP_ABI_CALL(0x0019F790u, sub_0019F790); /* call 0x0019F790 */

loc_001222A2: ;
    ecx = MEM32(ebp + -4);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_001222C4; /* jle: less or equal (signed <=) */

loc_001222AB: ;
    edx = 0xFFFFFFEFu;

loc_001222B0: ;
    ecx = MEM32(ebp + -8);
    ecx = MEM32(ecx + eax * 4);
    _cf = 0; /* logical op clears CF */
    MEM32(ecx + 0xA8) = MEM32(ecx + 0xA8) & edx;
    _fa = (uint32_t)(MEM32(ecx + 0xA8)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    ecx = MEM32(ebp + -4);
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_001222B0; /* jl: less (signed <) */

loc_001222C4: ;
    eax = edi * 4;
    _fb = (uint32_t)(3) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(3)) >> 32) & 1);
    eax = eax + 3;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _cf = 0; /* logical op clears CF */
    eax = eax & 0xFFFFFFFCu;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    MEM32(ebp + -20) = 0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001222DDu); RECOMP_ABI_CALL(0x00139D50u, sub_00139D50); /* call 0x00139D50 */

loc_001222DD: ;
    ecx = MEM32(ebx + 0x30);
    eax = ebx + 0x30;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(ebp + -16) = esp;
    MEM32(ebp + -12) = ecx;
    if (CMP_EQ(_fa, _fb)) goto loc_00122321; /* je: equal / zero */

loc_001222ED: ;
    goto loc_001222F2;

loc_001222EF: ;
    ecx = MEM32(ebp + -12);

loc_001222F2: ;
    ecx = MEM32(ecx + 8);
    PUSH32(esp, 0xC0000000u);
    MEM32(ebp + -24) = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122302u); RECOMP_ABI_CALL(0x0011BA90u, sub_0011BA90); /* call 0x0011BA90 */

loc_00122302: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_00122312; /* jne: not equal / not zero */

loc_00122306: ;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_00122312; /* jle: less or equal (signed <=) */

loc_0012230A: ;
    edx = MEM32(ebp + -24);
    eax = MEM32(ebp + -16);
    MEM32(eax) = edx;

loc_00122312: ;
    ecx = MEM32(ebp + -12);
    eax = MEM32(ecx);
    ecx = ebx + 0x30;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(ebp + -12) = eax;
    if (CMP_NE(_fa, _fb)) goto loc_001222EF; /* jne: not equal / not zero */

loc_00122321: ;
    ecx = MEM32(ebp + -4);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, edi (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_LE(_fas, _fbs)) goto loc_0012233C; /* jle: less or equal (signed <=) */

loc_00122328: ;
    eax = ecx;
    _fb = (uint32_t)(edi) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(eax) < (uint32_t)(edi));
    eax = eax - edi;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    edx = ((int32_t)eax < 0) ? 0xFFFFFFFF : 0; /* cdq */
    _fb = (uint32_t)(edx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(eax) < (uint32_t)(edx));
    eax = eax - edx;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    if (((1) & 31u)) _cf = (int)(((uint32_t)((int32_t)(int32_t)(eax)) >> (((((1) & 31u)) - 1) & 31u)) & 1);
    eax = (uint32_t)(((int32_t)(int32_t)(eax)) >> ((1) & 31u));
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sar result */
    _fb = (uint32_t)(eax) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(ecx) < (uint32_t)(eax));
    ecx = ecx - eax;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    _cf = (int)((eax) != 0);
    eax = (uint32_t)(0u - (uint32_t)(eax));
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* neg result */
    MEM32(ebp + -4) = ecx;
    MEM32(ebp + -20) = eax;

loc_0012233C: ;
    _cf = 0; /* xor clears CF */
    edi = 0; /* xor self */
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(ebp + -12) = edi;
    if (CMP_LE(_fas, _fbs)) goto loc_00122396; /* jle: less or equal (signed <=) */

loc_00122345: ;
    edx = MEM32(ebp + -8);
    ecx = MEM32(edx + edi * 4);
    PUSH32(esp, 0xC0000000u);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122355u); RECOMP_ABI_CALL(0x0011BA90u, sub_0011BA90); /* call 0x0011BA90 */

loc_00122355: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_0012238B; /* jne: not equal / not zero */

loc_00122359: ;
    edx = MEM32(esi + 4);
    eax = MEM32(ebp + -8);
    ecx = MEM32(eax + edi * 4);
    edi = MEM32(esi + 0xC);
    eax = MEM32(esi + 0x20);
    edi++;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    MEM32(esi + 0xC) = edi;
    edi = MEM32(eax);
    MEM32(esi + 0x20) = edi;
    edi = MEM32(ebp + -12);
    MEM32(eax + 4) = edx;
    MEM32(eax) = esi;
    MEM32(eax + 8) = ecx;
    MEM32(esi + 4) = eax;
    MEM32(edx) = eax;
    MEM32(esi + 0x24) = MEM32(esi + 0x24) + 1;
    _fa = (uint32_t)(MEM32(esi + 0x24)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _cf = 0; /* logical op clears CF */
    MEM32(ecx + 0xA8) = MEM32(ecx + 0xA8) | 0x20;
    _fa = (uint32_t)(MEM32(ecx + 0xA8)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */

loc_0012238B: ;
    eax = MEM32(ebp + -4);
    edi++;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(ebp + -12) = edi;
    if (CMP_L(_fas, _fbs)) goto loc_00122345; /* jl: less (signed <) */

loc_00122396: ;
    eax = MEM32(ebp + -20);
    _cf = 0; /* xor clears CF */
    edi = 0; /* xor self */
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(ebp + -12) = edi;
    if (CMP_LE(_fas, _fbs)) goto loc_0012240F; /* jle: less or equal (signed <=) */

loc_001223A2: ;
    ecx = MEM32(ebp + -16);
    ecx = MEM32(ecx + edi * 4);
    PUSH32(esp, 0xC0000000u);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001223B2u); RECOMP_ABI_CALL(0x0011BA90u, sub_0011BA90); /* call 0x0011BA90 */

loc_001223B2: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_001223E8; /* jne: not equal / not zero */

loc_001223B6: ;
    eax = MEM32(esi + 0x20);
    edx = MEM32(ebp + -16);
    ecx = MEM32(edx + edi * 4);
    edi = MEM32(esi + 0xC);
    edx = MEM32(esi + 4);
    edi++;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    MEM32(esi + 0xC) = edi;
    edi = MEM32(eax);
    MEM32(esi + 0x20) = edi;
    edi = MEM32(ebp + -12);
    MEM32(eax + 4) = edx;
    MEM32(eax) = esi;
    MEM32(eax + 8) = ecx;
    MEM32(esi + 4) = eax;
    MEM32(edx) = eax;
    MEM32(esi + 0x24) = MEM32(esi + 0x24) + 1;
    _fa = (uint32_t)(MEM32(esi + 0x24)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _cf = 0; /* logical op clears CF */
    MEM32(ecx + 0xA8) = MEM32(ecx + 0xA8) | 0x20;
    _fa = (uint32_t)(MEM32(ecx + 0xA8)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */

loc_001223E8: ;
    eax = MEM32(ebp + -20);
    edi++;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(ebp + -12) = edi;
    if (CMP_L(_fas, _fbs)) goto loc_001223A2; /* jl: less (signed <) */

loc_001223F3: ;
    goto loc_0012240F;

loc_001223F5: ;
    fp_push(MEMF(ebx + 0x2D0)); /* fld float */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C20)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c20] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x41) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x41 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0012240F; /* jp: parity */

loc_00122408: ;
    MEM8(ebx + 0x2D4) = 1;

loc_0012240F: ;
    ecx = MEM32(ebx + 0xE4);
    eax = MEM32(ecx);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(ecx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, ecx (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(ebp + -20) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_0012245E; /* je: equal / zero */

loc_0012241E: ;
    goto loc_00122423;

loc_00122420: ;
    eax = MEM32(ebp + -20);

loc_00122423: ;
    ecx = MEM32(eax + 8);
    edx = MEM32(ecx + 0xA0);
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    edi = ecx + 0xA0;
    if (CMP_EQ(_fa, _fb)) goto loc_00122451; /* je: equal / zero */

loc_00122436: ;
    _fa = (uint32_t)(MEM8(ecx + 0xA8)) & 0xFFu; _fb = (uint32_t)(0x20) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(ecx + 0xA8), 0x20 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_00122451; /* jne: not equal / not zero */

loc_0012243F: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122444u); RECOMP_ABI_CALL(0x0011BA80u, sub_0011BA80); /* call 0x0011BA80 */

loc_00122444: ;
    PUSH32(esp, 0);
    PUSH32(esp, edi);
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012244Eu); RECOMP_ABI_CALL(0x00118DE0u, sub_00118DE0); /* call 0x00118DE0 */

loc_0012244E: ;
    eax = MEM32(ebp + -20);

loc_00122451: ;
    eax = MEM32(eax);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(ebx + 0xE4)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, MEM32(ebx + 0xE4) (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(ebp + -20) = eax;
    if (CMP_NE(_fa, _fb)) goto loc_00122420; /* jne: not equal / not zero */

loc_0012245E: ;
    MEM32(ebx + 0xE4) = esi;
    edi = MEM32(esi);
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(esi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, esi (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0012249D; /* je: equal / zero */

loc_0012246A: ;
    /* nop */

loc_00122470: ;
    esi = MEM32(edi + 8);
    eax = MEM32(esi + 0xA0);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_00122493; /* jne: not equal / not zero */

loc_0012247D: ;
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122484u); RECOMP_ABI_CALL(0x0011BA80u, sub_0011BA80); /* call 0x0011BA80 */

loc_00122484: ;
    PUSH32(esp, esi);
    ecx = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012248Cu); RECOMP_ABI_CALL(0x00117DE0u, sub_00117DE0); /* call 0x00117DE0 */

loc_0012248C: ;
    _cf = 0; /* logical op clears CF */
    MEM32(esi + 0xA8) = MEM32(esi + 0xA8) & 0xFFFFFFDFu;
    _fa = (uint32_t)(MEM32(esi + 0xA8)) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */

loc_00122493: ;
    edi = MEM32(edi);
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(ebx + 0xE4)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, MEM32(ebx + 0xE4) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00122470; /* jne: not equal / not zero */

loc_0012249D: ;
    esp = ebp + -44;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);
    esp = ebp;
    POP32(esp, ebp);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_001224B0
 * Original: 0x001224B0 - 0x001225F3 (323 bytes, 87 insns)
 * CC: cdecl, 1 params, returns float_sse
 * Frame: fpo_leaf
 */
void sub_001224B0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001224B0: ;
    PUSH32(esp, edi);
    edi = ecx;
    fp_push(MEMF(edi + 0x2C4)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(esp + 8)); /* fsub dword ptr [esp + 8] */
    MEMF(edi + 0x2C4) = (float)fp_top(); /* fst */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C20)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c20] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_001224E9; /* jp: parity */

loc_001224D0: ;
    eax = esp + 8;
    PUSH32(esp, eax);
    ecx = edi + 0x30;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001224DDu); RECOMP_ABI_CALL(0x00121CF0u, sub_00121CF0); /* call 0x00121CF0 */

loc_001224DD: ;
    ecx = MEM32(0x258D4C);
    MEM32(edi + 0x2C4) = ecx;

loc_001224E9: ;
    fp_push(MEMF(edi + 0x2C8)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(esp + 8)); /* fsub dword ptr [esp + 8] */
    MEMF(edi + 0x2C8) = (float)fp_top(); /* fst */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C20)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c20] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_00122520; /* jp: parity */

loc_00122506: ;
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012250Du); RECOMP_ABI_CALL(0x00121E00u, sub_00121E00); /* call 0x00121E00 */

loc_0012250D: ;
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122514u); RECOMP_ABI_CALL(0x00122070u, sub_00122070); /* call 0x00122070 */

loc_00122514: ;
    edx = MEM32(0x258D50);
    MEM32(edi + 0x2C8) = edx;

loc_00122520: ;
    fp_push(MEMF(edi + 0x2CC)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(esp + 8)); /* fsub dword ptr [esp + 8] */
    MEMF(edi + 0x2CC) = (float)fp_top(); /* fst */
    g_fp_cmp = RECOMP_FCMP(fp_top(), MEMF(0x225C20)); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); fp_pop(); /* fcomp dword ptr [0x225c20] */
    eax = (eax & 0xFFFF0000u) | (uint32_t)(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc); /* fnstsw ax <- fpu status */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(5) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 5 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (RECOMP_PARITY8((_fa) & (_fb))) goto loc_0012254F; /* jp: parity */

loc_0012253D: ;
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122544u); RECOMP_ABI_CALL(0x00121D70u, sub_00121D70); /* call 0x00121D70 */

loc_00122544: ;
    eax = MEM32(0x258D54);
    MEM32(edi + 0x2CC) = eax;

loc_0012254F: ;
    eax = MEM32(edi + 0xE4);
    PUSH32(esp, ebx);
    PUSH32(esp, ebp);
    ebp = MEM32(esp + 0x10);
    PUSH32(esp, esi);
    esi = MEM32(eax);
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0012258B; /* je: equal / zero */

loc_00122562: ;
    ecx = MEM32(esi + 8);
    ecx = MEM32(ecx + 0xA0);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00122581; /* je: equal / zero */

loc_0012256F: ;
    _fa = (uint32_t)(MEM32(ecx + 0x10C)) & 0xFFFFFFFFu; _fb = (uint32_t)(0xC0000000u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(ecx + 0x10C), 0xC0000000u (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_00122581; /* jne: not equal / not zero */

loc_0012257B: ;
    PUSH32(esp, ebp);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122581u); RECOMP_ABI_CALL(0x0011B090u, sub_0011B090); /* call 0x0011B090 */

loc_00122581: ;
    esi = MEM32(esi);
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(edi + 0xE4)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, MEM32(edi + 0xE4) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00122562; /* jne: not equal / not zero */

loc_0012258B: ;
    esi = MEM32(edi + 0xEC);
    ebx = edi + 0xEC;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(ebx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, ebx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_001225BB; /* je: equal / zero */

loc_0012259B: ;
    goto loc_001225A0;

loc_001225A0: ;
    ecx = MEM32(esi + 8);
    _fa = (uint32_t)(MEM32(ecx + 0x10C)) & 0xFFFFFFFFu; _fb = (uint32_t)(0xC0000000u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* test MEM32(ecx + 0x10C), 0xC0000000u (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_NZ(_fa, _fb)) goto loc_001225B5; /* jne: not equal / not zero */

loc_001225AF: ;
    PUSH32(esp, ebp);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001225B5u); RECOMP_ABI_CALL(0x0011B090u, sub_0011B090); /* call 0x0011B090 */

loc_001225B5: ;
    esi = MEM32(esi);
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(ebx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, ebx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_001225A0; /* jne: not equal / not zero */

loc_001225BB: ;
    SET_LO8(eax, MEM8(edi + 0x2D4));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    POP32(esp, esi);
    POP32(esp, ebp);
    POP32(esp, ebx);
    if (CMP_EQ(_fa, _fb)) goto loc_001225DF; /* je: equal / zero */

loc_001225C8: ;
    edx = MEM32(0x258D3C);
    MEM32(edi + 0x2D0) = edx;
    MEM8(edi + 0x2D4) = 0;
    POP32(esp, edi);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint8_t)((uint8_t)(_fas) - (uint8_t)(_fbs)) >> 7) != 0)) ? 0x80u : 0u) | ((((((uint8_t)(((uint8_t)(_fa) ^ (uint8_t)(_fb)) & ((uint8_t)(_fa) ^ (uint8_t)((_fa) - (_fb))))) >> 7) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_001225DF: ;
    fp_push(MEMF(edi + 0x2D0)); /* fld float */
    fp_top() = RECOMP_FP_PC(fp_top() - MEMF(esp + 8)); /* fsub dword ptr [esp + 8] */
    MEMF(edi + 0x2D0) = (float)fp_top(); fp_pop(); /* fstp */
    POP32(esp, edi);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint8_t)((uint8_t)(_fas) - (uint8_t)(_fbs)) >> 7) != 0)) ? 0x80u : 0u) | ((((((uint8_t)(((uint8_t)(_fa) ^ (uint8_t)(_fb)) & ((uint8_t)(_fa) ^ (uint8_t)((_fa) - (_fb))))) >> 7) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_00122600
 * Original: 0x00122600 - 0x0012269C (156 bytes, 54 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122600(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122600: ;
    PUSH32(esp, esi);
    esi = ecx;
    SET_LO8(eax, MEM8(esi + 0x2D5));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_00122698; /* jne: not equal / not zero */

loc_00122611: ;
    PUSH32(esp, edi);
    edi = MEM32(esp + 0xC);
    eax = MEM32(edi + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xD2EB1B81u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xD2EB1B81u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_A(_fa, _fb)) goto loc_00122671; /* ja: above (unsigned >) */

loc_00122620: ;
    if (CMP_EQ(_fa, _fb)) goto loc_00122659; /* je: equal / zero */

loc_00122622: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x657F7CA) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x657F7CA (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_00122642; /* je: equal / zero */

loc_00122629: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x6C7C139F) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x6C7C139F (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00122678; /* jne: not equal / not zero */

loc_00122630: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122635u); RECOMP_ABI_CALL(0x00116270u, sub_00116270); /* call 0x00116270 */

loc_00122635: ;
    PUSH32(esp, edi);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012263Du); RECOMP_ABI_CALL(0x00111650u, sub_00111650); /* call 0x00111650 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0012263D: ;
    POP32(esp, edi);
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_00122642: ;
    ecx = MEM32(0x286768);
    PUSH32(esp, esi);
    _fb = (uint32_t)(0x3148) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0x3148)) >> 32) & 1);
    ecx = ecx + 0x3148;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122654u); RECOMP_ABI_CALL(0x0009E310u, sub_0009E310); /* call 0x0009E310 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00122654: ;
    POP32(esp, edi);
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_00122659: ;
    eax = MEM32(edi + 8);
    PUSH32(esp, eax);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122664u); RECOMP_ABI_CALL(0x001224B0u, sub_001224B0); /* call 0x001224B0 */

loc_00122664: ;
    PUSH32(esp, edi);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012266Cu); RECOMP_ABI_CALL(0x00111650u, sub_00111650); /* call 0x00111650 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0012266C: ;
    POP32(esp, edi);
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_00122671: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xE92EB4E5u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xE92EB4E5u (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_00122685; /* je: equal / zero */

loc_00122678: ;
    PUSH32(esp, edi);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122680u); RECOMP_ABI_CALL(0x00111650u, sub_00111650); /* call 0x00111650 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00122680: ;
    POP32(esp, edi);
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_00122685: ;
    ecx = MEM32(0x286768);
    PUSH32(esp, esi);
    _fb = (uint32_t)(0x3148) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(0x3148)) >> 32) & 1);
    ecx = ecx + 0x3148;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122697u); RECOMP_ABI_CALL(0x0002FB70u, sub_0002FB70); /* call 0x0002FB70 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00122697: ;
    POP32(esp, edi);

loc_00122698: ;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_001226A0
 * Original: 0x001226A0 - 0x001226B3 (19 bytes, 4 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001226A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001226A0: ;
    _fa = (uint32_t)(MEM32(0x2867F8)) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(0x2867F8), 1 (32-bit) */
    if (CMP_NE(_fa, _fb)) goto loc_001226AE; /* jne: not equal / not zero */

loc_001226A9: ;
    g_seh_ebp = ebp; sub_00123380(); return; /* tail jmp 0x00123380 */

loc_001226AE: ;
    g_seh_ebp = ebp; sub_00122CF0(); return; /* tail jmp 0x00122CF0 */

}

/**
 * sub_001226C0
 * Original: 0x001226C0 - 0x001226D1 (17 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001226C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001226C0: ;
    _fa = (uint32_t)(MEM32(0x2867F8)) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(0x2867F8), 1 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_001226CC; /* jne: not equal / not zero */

loc_001226C9: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_001226CC: ;
    g_seh_ebp = ebp; sub_00122D00(); return; /* tail jmp 0x00122D00 */

}

/**
 * sub_001226E0
 * Original: 0x001226E0 - 0x001226E8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001226E0(void)
{
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_001226E0: ;
    _cf = 0; /* logical op clears CF */
    MEM8(0x2867F4) = MEM8(0x2867F4) | ((2) & 0xFFu);
    _fa = (uint32_t)(MEM8(0x2867F4)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* or result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_001226F0
 * Original: 0x001226F0 - 0x001226F8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001226F0(void)
{
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_001226F0: ;
    _cf = 0; /* logical op clears CF */
    MEM8(0x2867F4) = MEM8(0x2867F4) & ((0xFD) & 0xFFu);
    _fa = (uint32_t)(MEM8(0x2867F4)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* and result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_00122700
 * Original: 0x00122700 - 0x00122708 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122700(void)
{
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00122700: ;
    _cf = 0; /* logical op clears CF */
    MEM8(0x2867F4) = MEM8(0x2867F4) | ((4) & 0xFFu);
    _fa = (uint32_t)(MEM8(0x2867F4)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* or result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_00122710
 * Original: 0x00122710 - 0x00122718 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122710(void)
{
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00122710: ;
    _cf = 0; /* logical op clears CF */
    MEM8(0x2867F4) = MEM8(0x2867F4) & ((0xFB) & 0xFFu);
    _fa = (uint32_t)(MEM8(0x2867F4)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* and result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_00122720
 * Original: 0x00122720 - 0x0012272D (13 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122720(void)
{
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00122720: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    SET_LO8(eax, MEM8(0x2867F4));
    eax = ~eax;
    _cf = 0; /* logical op clears CF */
    eax = eax & 1;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_00122730
 * Original: 0x00122730 - 0x00122738 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122730(void)
{
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00122730: ;
    _cf = 0; /* logical op clears CF */
    MEM8(0x2867F4) = MEM8(0x2867F4) & ((0xFE) & 0xFFu);
    _fa = (uint32_t)(MEM8(0x2867F4)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* and result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_00122740
 * Original: 0x00122740 - 0x00122751 (17 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122740(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122740: ;
    _fa = (uint32_t)(MEM32(0x2867F8)) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(0x2867F8), 1 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_0012274E; /* jne: not equal / not zero */

loc_00122749: ;
    g_seh_ebp = ebp; sub_00123620(); return; /* tail jmp 0x00123620 */

loc_0012274E: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00122760
 * Original: 0x00122760 - 0x00122778 (24 bytes, 7 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122760(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122760: ;
    _fa = (uint32_t)(MEM32(0x2867F8)) & 0xFFFFFFFFu; _fb = (uint32_t)(2) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(0x2867F8), 2 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00122777; /* jne: not equal / not zero */

loc_00122769: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012276Eu); RECOMP_ABI_CALL(0x00122CF0u, sub_00122CF0); /* call 0x00122CF0 */

loc_0012276E: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00122777; /* je: equal / zero */

loc_00122772: ;
    g_seh_ebp = ebp; sub_00122E50(); return; /* tail jmp 0x00122E50 */

loc_00122777: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00122780
 * Original: 0x00122780 - 0x001227C0 (64 bytes, 21 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122780(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122780: ;
    _fa = (uint32_t)(MEM32(0x2867F8)) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(0x2867F8), 1 (32-bit) */
    _cf = (int)(_fa < _fb);
    PUSH32(esp, esi);
    esi = ecx;
    if (CMP_NE(_fa, _fb)) goto loc_00122793; /* jne: not equal / not zero */

loc_0012278C: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122791u); RECOMP_ABI_CALL(0x00123380u, sub_00123380); /* call 0x00123380 */

loc_00122791: ;
    goto loc_00122798;

loc_00122793: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122798u); RECOMP_ABI_CALL(0x00122CF0u, sub_00122CF0); /* call 0x00122CF0 */

loc_00122798: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_001227A7; /* jne: not equal / not zero */

loc_0012279C: ;
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001227A3u); RECOMP_ABI_CALL(0x00123180u, sub_00123180); /* call 0x00123180 */

loc_001227A3: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_001227AB; /* jne: not equal / not zero */

loc_001227A7: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_001227AB: ;
    _cf = 0; /* logical op clears CF */
    MEM8(0x2867F4) = MEM8(0x2867F4) | ((1) & 0xFFu);
    _fa = (uint32_t)(MEM8(0x2867F4)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* or result */
    MEM32(0x2867F8) = 2;
    SET_LO8(eax, 1);
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001227C0
 * Original: 0x001227C0 - 0x00122847 (135 bytes, 46 insns)
 * CC: cdecl, 4 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001227C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001227C0: ;
    _fa = (uint32_t)(MEM32(0x2867F8)) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(0x2867F8), 1 (32-bit) */
    _cf = (int)(_fa < _fb);
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    esi = edx;
    edi = ecx;
    if (CMP_NE(_fa, _fb)) goto loc_001227D6; /* jne: not equal / not zero */

loc_001227CF: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001227D4u); RECOMP_ABI_CALL(0x00123380u, sub_00123380); /* call 0x00123380 */

loc_001227D4: ;
    goto loc_001227DB;

loc_001227D6: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001227DBu); RECOMP_ABI_CALL(0x00122CF0u, sub_00122CF0); /* call 0x00122CF0 */

loc_001227DB: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_001227F6; /* jne: not equal / not zero */

loc_001227DF: ;
    eax = MEM32(esp + 0x10);
    ecx = MEM32(esp + 0xC);
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    edx = esi;
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001227F2u); RECOMP_ABI_CALL(0x001234B0u, sub_001234B0); /* call 0x001234B0 */

loc_001227F2: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_001227FD; /* jne: not equal / not zero */

loc_001227F6: ;
    POP32(esp, edi);
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 20; return; /* ret 16 */

loc_001227FD: ;
    ecx = MEM32(esp + 0x14);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0012282A; /* je: equal / zero */

loc_00122805: ;
    PUSH32(esp, 1);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012280Cu); RECOMP_ABI_CALL(0x000D17F0u, sub_000D17F0); /* call 0x000D17F0 */

loc_0012280C: ;
    PUSH32(esp, eax);
    ecx = 0x2867FC;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122817u); RECOMP_ABI_CALL(0x000CFC00u, sub_000CFC00); /* call 0x000CFC00 */

loc_00122817: ;
    eax = MEM32(esp + 0x18);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0012282A; /* je: equal / zero */

loc_0012281F: ;
    PUSH32(esp, eax);
    ecx = 0x2867FC;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012282Au); RECOMP_ABI_CALL(0x000CFD00u, sub_000CFD00); /* call 0x000CFD00 */

loc_0012282A: ;
    SET_LO8(eax, MEM8(0x2867F4));
    _cf = 0; /* logical op clears CF */
    SET_LO8(eax, LO8(eax) | ((1) & 0xFFu));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* or result */
    POP32(esp, edi);
    MEM8(0x2867F4) = LO8(eax);
    MEM32(0x2867F8) = 1;
    SET_LO8(eax, 1);
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 20; return; /* ret 16 */

}

/**
 * sub_00122850
 * Original: 0x00122850 - 0x00122887 (55 bytes, 14 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122850(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122850: ;
    SET_LO8(ecx, MEM8(0x2867F4));
    eax = MEM32(0x2867F8);
    _cf = 0; /* logical op clears CF */
    SET_LO8(ecx, LO8(ecx) & ((0xFD) & 0xFFu));
    _fa = (uint32_t)(LO8(ecx)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* and result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 1 (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM8(0x2867F4) = LO8(ecx);
    if (CMP_NE(_fa, _fb)) goto loc_00122881; /* jne: not equal / not zero */

loc_00122869: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012286Eu); RECOMP_ABI_CALL(0x001232A0u, sub_001232A0); /* call 0x001232A0 */

loc_0012286E: ;
    eax = MEM32(0x286800);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00122886; /* je: equal / zero */

loc_00122877: ;
    ecx = 0x2867FC;
    g_seh_ebp = ebp; sub_000CFCE0(); return; /* tail jmp 0x000CFCE0 */

loc_00122881: ;
    g_seh_ebp = ebp; sub_00122CA0(); return; /* tail jmp 0x00122CA0 */

loc_00122886: ;
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00122890
 * Original: 0x00122890 - 0x00122902 (114 bytes, 36 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122890(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122890: ;
    SET_LO8(edx, MEM8(0x2867F4));
    eax = MEM32(0x286800);
    _fa = (uint32_t)(LO8(edx)) & 0xFFu; _fb = (uint32_t)(6) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test LO8(edx), 6 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, ebx);
    SET_LO8(ebx, (TEST_NZ(_fa, _fb)) ? 1 : 0); /* setne */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_001228B4; /* je: equal / zero */

loc_001228A6: ;
    _fa = (uint32_t)(LO8(ebx)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(ebx), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_001228B0; /* je: equal / zero */

loc_001228AA: ;
    _cf = 0; /* logical op clears CF */
    MEM8(eax + 0x46) = MEM8(eax + 0x46) | ((8) & 0xFFu);
    _fa = (uint32_t)(MEM8(eax + 0x46)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* or result */
    goto loc_001228B4;

loc_001228B0: ;
    _cf = 0; /* logical op clears CF */
    MEM8(eax + 0x46) = MEM8(eax + 0x46) | ((0x10) & 0xFFu);
    _fa = (uint32_t)(MEM8(eax + 0x46)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* or result */

loc_001228B4: ;
    _fa = (uint32_t)(MEM32(0x2867F8)) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(0x2867F8), 1 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_001228C4; /* jne: not equal / not zero */

loc_001228BD: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001228C2u); RECOMP_ABI_CALL(0x00123380u, sub_00123380); /* call 0x00123380 */

loc_001228C2: ;
    goto loc_001228C9;

loc_001228C4: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001228C9u); RECOMP_ABI_CALL(0x00122CF0u, sub_00122CF0); /* call 0x00122CF0 */

loc_001228C9: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_001228D1; /* je: equal / zero */

loc_001228CD: ;
    _fa = (uint32_t)(LO8(ebx)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(ebx), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_001228EA; /* je: equal / zero */

loc_001228D1: ;
    _fa = (uint32_t)(MEM32(0x2867F8)) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(0x2867F8), 1 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_001228E1; /* jne: not equal / not zero */

loc_001228DA: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001228DFu); RECOMP_ABI_CALL(0x00123600u, sub_00123600); /* call 0x00123600 */

loc_001228DF: ;
    goto loc_001228E6;

loc_001228E1: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001228E6u); RECOMP_ABI_CALL(0x00122CE0u, sub_00122CE0); /* call 0x00122CE0 */

loc_001228E6: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_001228FE; /* je: equal / zero */

loc_001228EA: ;
    _fa = (uint32_t)(MEM32(0x2867F8)) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(0x2867F8), 1 (32-bit) */
    _cf = (int)(_fa < _fb);
    POP32(esp, ebx);
    if (CMP_NE(_fa, _fb)) goto loc_001228F9; /* jne: not equal / not zero */

loc_001228F4: ;
    g_seh_ebp = ebp; sub_00123390(); return; /* tail jmp 0x00123390 */

loc_001228F9: ;
    g_seh_ebp = ebp; sub_00122D70(); return; /* tail jmp 0x00122D70 */

loc_001228FE: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, ebx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00122910
 * Original: 0x00122910 - 0x00122927 (23 bytes, 9 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122910(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122910: ;
    PUSH32(esp, esi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122918u); RECOMP_ABI_CALL(0x001226A0u, sub_001226A0); /* call 0x001226A0 */

loc_00122918: ;
    ecx = esi;
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122920u); RECOMP_ABI_CALL(0x001390D0u, sub_001390D0); /* call 0x001390D0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00122920: ;
    eax = 1;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00122930
 * Original: 0x00122930 - 0x00122947 (23 bytes, 9 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122930(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122930: ;
    PUSH32(esp, esi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122938u); RECOMP_ABI_CALL(0x001226C0u, sub_001226C0); /* call 0x001226C0 */

loc_00122938: ;
    ecx = esi;
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122940u); RECOMP_ABI_CALL(0x001390D0u, sub_001390D0); /* call 0x001390D0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00122940: ;
    eax = 1;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00122950
 * Original: 0x00122950 - 0x00122963 (19 bytes, 7 insns)
 * CC: cdecl, 0 params, returns float_sse
 * Frame: fpo_leaf
 */
void sub_00122950(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122950: ;
    PUSH32(esp, 1);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122957u); RECOMP_ABI_CALL(0x00139510u, sub_00139510); /* call 0x00139510 */

loc_00122957: ;
    PUSH32(esp, ecx);
    MEMF(esp) = (float)fp_top(); fp_pop(); /* fstp */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122960u); RECOMP_ABI_CALL(0x00122C50u, sub_00122C50); /* call 0x00122C50 */

loc_00122960: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_00122970
 * Original: 0x00122970 - 0x0012297A (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122970(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122970: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122975u); RECOMP_ABI_CALL(0x00122850u, sub_00122850); /* call 0x00122850 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00122975: ;
    g_seh_ebp = ebp; sub_00029B30(); return; /* tail jmp 0x00029B30 */

}

/**
 * sub_00122980
 * Original: 0x00122980 - 0x00122AA2 (290 bytes, 102 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122980(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122980: ;
    _fb = (uint32_t)(0x120) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x120));
    esp = esp - 0x120;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, ebx);
    PUSH32(esp, ebp);
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    _cf = 0; /* xor clears CF */
    ebx = 0; /* xor self */
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    PUSH32(esp, 1);
    esi = ecx;
    MEM8(esp + 0x30) = LO8(ebx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122999u); RECOMP_ABI_CALL(0x00139520u, sub_00139520); /* call 0x00139520 */

loc_00122999: ;
    edx = esp + 0x2C;
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001229A4u); RECOMP_ABI_CALL(0x000DA9A0u, sub_000DA9A0); /* call 0x000DA9A0 */

loc_001229A4: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001229A9u); RECOMP_ABI_CALL(0x000DAAF0u, sub_000DAAF0); /* call 0x000DAAF0 */

loc_001229A9: ;
    edi = eax;
    ebp = MEM32(edi);
    PUSH32(esp, 2);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001229B6u); RECOMP_ABI_CALL(0x00139520u, sub_00139520); /* call 0x00139520 */

loc_001229B6: ;
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001229BFu); RECOMP_ABI_CALL(0x000D54A0u, sub_000D54A0); /* call 0x000D54A0 */

loc_001229BF: ;
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, eax);
    PUSH32(esp, 0x9709513Eu);
    ecx = edi;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(ebp + 0x10); PUSH32(esp, 0x001229CAu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x001229C7u); } /* indirect call */
    }

loc_001229CA: ;
    PUSH32(esp, 3);
    ecx = esi;
    ebp = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001229D5u); RECOMP_ABI_CALL(0x001394F0u, sub_001394F0); /* call 0x001394F0 */

loc_001229D5: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    SET_LO8(eax, (CMP_NE(_fa, _fb)) ? 1 : 0); /* setne */
    PUSH32(esp, 4);
    ecx = esi;
    MEM8(esp + 0x18) = LO8(eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001229E7u); RECOMP_ABI_CALL(0x001394F0u, sub_001394F0); /* call 0x001394F0 */

loc_001229E7: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    SET_LO8(ecx, (CMP_NE(_fa, _fb)) ? 1 : 0); /* setne */
    MEM8(esp + 0x10) = LO8(ecx);
    PUSH32(esp, 5);
    ecx = esi;
    _cf = 0; /* xor clears CF */
    edi = 0; /* xor self */
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001229FBu); RECOMP_ABI_CALL(0x00139410u, sub_00139410); /* call 0x00139410 */

loc_001229FB: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00122A69; /* je: equal / zero */

loc_001229FF: ;
    PUSH32(esp, 5);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122A08u); RECOMP_ABI_CALL(0x00139520u, sub_00139520); /* call 0x00139520 */

loc_00122A08: ;
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122A11u); RECOMP_ABI_CALL(0x000D54A0u, sub_000D54A0); /* call 0x000D54A0 */

loc_00122A11: ;
    ecx = MEM32(0x24B87C);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122A1Du); RECOMP_ABI_CALL(0x000D1870u, sub_000D1870); /* call 0x000D1870 */

loc_00122A1D: ;
    edi = eax;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00122A69; /* je: equal / zero */

loc_00122A23: ;
    PUSH32(esp, 6);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122A2Cu); RECOMP_ABI_CALL(0x00139430u, sub_00139430); /* call 0x00139430 */

loc_00122A2C: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00122A69; /* je: equal / zero */

loc_00122A30: ;
    PUSH32(esp, 8);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122A39u); RECOMP_ABI_CALL(0x00139510u, sub_00139510); /* call 0x00139510 */

loc_00122A39: ;
    MEMF(esp + 0x18) = (float)fp_top(); fp_pop(); /* fstp */
    PUSH32(esp, 7);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122A46u); RECOMP_ABI_CALL(0x00139510u, sub_00139510); /* call 0x00139510 */

loc_00122A46: ;
    MEMF(esp + 0x1C) = (float)fp_top(); fp_pop(); /* fstp */
    PUSH32(esp, 6);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122A53u); RECOMP_ABI_CALL(0x00139510u, sub_00139510); /* call 0x00139510 */

loc_00122A53: ;
    MEMF(esp + 0x20) = (float)fp_top(); fp_pop(); /* fstp */
    edx = MEM32(esp + 0x1C);
    eax = MEM32(esp + 0x18);
    MEM32(esp + 0x24) = edx;
    MEM32(esp + 0x28) = eax;
    SET_LO8(ebx, 1);

loc_00122A69: ;
    edx = MEM32(esp + 0x10);
    eax = MEM32(esp + 0x14);
    _cf = (int)((LO8(ebx)) != 0);
    SET_LO8(ebx, (uint32_t)(0u - (uint32_t)(LO8(ebx))));
    _fa = (uint32_t)(LO8(ebx)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* neg result */
    ecx = esp + 0x20;
    ebx = _cf ? 0xFFFFFFFF : 0; /* sbb self (CF extend) */ _fb = 0;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sbb result */
    _cf = 0; /* logical op clears CF */
    ebx = ebx & ecx;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    PUSH32(esp, ebx);
    PUSH32(esp, edi);
    PUSH32(esp, edx);
    PUSH32(esp, eax);
    edx = ebp;
    ecx = esp + 0x3C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122A8Au); RECOMP_ABI_CALL(0x001227C0u, sub_001227C0); /* call 0x001227C0 */

loc_00122A8A: ;
    ecx = esi;
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122A92u); RECOMP_ABI_CALL(0x001390D0u, sub_001390D0); /* call 0x001390D0 */

loc_00122A92: ;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebp);
    eax = 1;
    POP32(esp, ebx);
    _fb = (uint32_t)(0x120) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x120)) >> 32) & 1);
    esp = esp + 0x120;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_00122AB0
 * Original: 0x00122AB0 - 0x00122AF6 (70 bytes, 20 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122AB0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122AB0: ;
    _fb = (uint32_t)(0x108) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x108));
    esp = esp - 0x108;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, esi);
    PUSH32(esp, 1);
    esi = ecx;
    MEM8(esp + 0xC) = 0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122AC5u); RECOMP_ABI_CALL(0x00139520u, sub_00139520); /* call 0x00139520 */

loc_00122AC5: ;
    edx = esp + 8;
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122AD0u); RECOMP_ABI_CALL(0x000DA9A0u, sub_000DA9A0); /* call 0x000DA9A0 */

loc_00122AD0: ;
    ecx = esp + 8;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122AD9u); RECOMP_ABI_CALL(0x00122780u, sub_00122780); /* call 0x00122780 */

loc_00122AD9: ;
    MEM8(esp + 4) = LO8(eax);
    eax = MEM32(esp + 4);
    PUSH32(esp, eax);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122AE9u); RECOMP_ABI_CALL(0x001390D0u, sub_001390D0); /* call 0x001390D0 */

loc_00122AE9: ;
    eax = 1;
    POP32(esp, esi);
    _fb = (uint32_t)(0x108) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x108)) >> 32) & 1);
    esp = esp + 0x108;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00122B00
 * Original: 0x00122B00 - 0x00122B08 (8 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_zero
 * Frame: fpo_leaf
 */
void sub_00122B00(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122B00: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122B05u); RECOMP_ABI_CALL(0x00122850u, sub_00122850); /* call 0x00122850 */

loc_00122B05: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00122B10
 * Original: 0x00122B10 - 0x00122B18 (8 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_zero
 * Frame: fpo_leaf
 */
void sub_00122B10(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122B10: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122B15u); RECOMP_ABI_CALL(0x001226E0u, sub_001226E0); /* call 0x001226E0 */

loc_00122B15: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00122B20
 * Original: 0x00122B20 - 0x00122B28 (8 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_zero
 * Frame: fpo_leaf
 */
void sub_00122B20(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122B20: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122B25u); RECOMP_ABI_CALL(0x001226F0u, sub_001226F0); /* call 0x001226F0 */

loc_00122B25: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00122B30
 * Original: 0x00122B30 - 0x00122B38 (8 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_zero
 * Frame: fpo_leaf
 */
void sub_00122B30(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122B30: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122B35u); RECOMP_ABI_CALL(0x00122700u, sub_00122700); /* call 0x00122700 */

loc_00122B35: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00122B40
 * Original: 0x00122B40 - 0x00122B48 (8 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_zero
 * Frame: fpo_leaf
 */
void sub_00122B40(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122B40: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122B45u); RECOMP_ABI_CALL(0x00122710u, sub_00122710); /* call 0x00122710 */

loc_00122B45: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00122B50
 * Original: 0x00122B50 - 0x00122C47 (247 bytes, 63 insns)
 * Category: game_audio
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122B50(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122B50: ;
    PUSH32(esp, esi);
    PUSH32(esp, 0);
    PUSH32(esp, 0x122980);
    PUSH32(esp, 0x22B7C4);
    PUSH32(esp, 0x237028);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122B69u); RECOMP_ABI_CALL(0x001392F0u, sub_001392F0); /* call 0x001392F0 */

loc_00122B69: ;
    PUSH32(esp, 0);
    PUSH32(esp, 0x122B00);
    PUSH32(esp, 0x22B7BC);
    PUSH32(esp, 0x237028);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122B81u); RECOMP_ABI_CALL(0x001392F0u, sub_001392F0); /* call 0x001392F0 */

loc_00122B81: ;
    PUSH32(esp, 0);
    PUSH32(esp, 0x122B10);
    PUSH32(esp, 0x2365FC);
    PUSH32(esp, 0x237028);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122B99u); RECOMP_ABI_CALL(0x001392F0u, sub_001392F0); /* call 0x001392F0 */

loc_00122B99: ;
    PUSH32(esp, 0);
    PUSH32(esp, 0x122B20);
    PUSH32(esp, 0x236168);
    PUSH32(esp, 0x237028);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122BB1u); RECOMP_ABI_CALL(0x001392F0u, sub_001392F0); /* call 0x001392F0 */

loc_00122BB1: ;
    PUSH32(esp, 0);
    PUSH32(esp, 0x122B30);
    PUSH32(esp, 0x23701C);
    PUSH32(esp, 0x237028);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122BC9u); RECOMP_ABI_CALL(0x001392F0u, sub_001392F0); /* call 0x001392F0 */

loc_00122BC9: ;
    PUSH32(esp, 0);
    PUSH32(esp, 0x122B40);
    PUSH32(esp, 0x237010);
    PUSH32(esp, 0x237028);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122BE1u); RECOMP_ABI_CALL(0x001392F0u, sub_001392F0); /* call 0x001392F0 */

loc_00122BE1: ;
    PUSH32(esp, 0);
    PUSH32(esp, 0x122AB0);
    PUSH32(esp, 0x237004);
    PUSH32(esp, 0x237028);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122BF9u); RECOMP_ABI_CALL(0x001392F0u, sub_001392F0); /* call 0x001392F0 */

loc_00122BF9: ;
    PUSH32(esp, 0);
    PUSH32(esp, 0x122950);
    PUSH32(esp, 0x23319C);
    PUSH32(esp, 0x237028);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122C11u); RECOMP_ABI_CALL(0x001392F0u, sub_001392F0); /* call 0x001392F0 */

loc_00122C11: ;
    PUSH32(esp, 0);
    PUSH32(esp, 0x122910);
    PUSH32(esp, 0x2331A8);
    PUSH32(esp, 0x237028);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122C29u); RECOMP_ABI_CALL(0x001392F0u, sub_001392F0); /* call 0x001392F0 */

loc_00122C29: ;
    PUSH32(esp, 0);
    PUSH32(esp, 0x122930);
    PUSH32(esp, 0x236FF8);
    PUSH32(esp, 0x237028);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122C41u); RECOMP_ABI_CALL(0x001392F0u, sub_001392F0); /* call 0x001392F0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00122C41: ;
    POP32(esp, esi);
    g_seh_ebp = ebp; sub_00029B30(); return; /* tail jmp 0x00029B30 */

}

/**
 * sub_00122C50
 * Original: 0x00122C50 - 0x00122C61 (17 bytes, 3 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122C50(void)
{
    int _cf = 0; /* carry flag */

loc_00122C50: ;
    xmm0 = XMM_SCALAR(MEMF(esp + 4)); /* movss */
    MEMF(0x2591A8) = xmm0.f[0]; /* movss */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_00122C70
 * Original: 0x00122C70 - 0x00122C89 (25 bytes, 8 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122C70(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122C70: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122C75u); RECOMP_ABI_CALL(0x000D8110u, sub_000D8110); /* call 0x000D8110 */

loc_00122C75: ;
    ecx = MEM32(esp + 4);
    edx = MEM32(eax);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 0x80);
    PUSH32(esp, ecx);
    ecx = eax;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 4); PUSH32(esp, 0x00122C86u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x00122C83u); } /* indirect call */
    }
    _cf = g_eflags & 1u; /* callee carry */

loc_00122C86: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_00122C90
 * Original: 0x00122C90 - 0x00122C9C (12 bytes, 4 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122C90(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122C90: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122C95u); RECOMP_ABI_CALL(0x000D8110u, sub_000D8110); /* call 0x000D8110 */

loc_00122C95: ;
    edx = MEM32(eax);
    ecx = eax;
    g_seh_ebp = ebp; RECOMP_ITAIL(MEM32(edx + 8)); return; /* indirect tail jmp */

}

/**
 * sub_00122CA0
 * Original: 0x00122CA0 - 0x00122CE0 (64 bytes, 16 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122CA0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122CA0: ;
    eax = MEM32(0x28681C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00122CDF; /* je: equal / zero */

loc_00122CA9: ;
    PUSH32(esp, 0xFFFFFFFFu);
    PUSH32(esp, 0);
    ecx = 0x2591C8;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122CB7u); RECOMP_ABI_CALL(0x000E5FF0u, sub_000E5FF0); /* call 0x000E5FF0 */

loc_00122CB7: ;
    eax = MEM32(0x28681C);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122CC2u); RECOMP_ABI_CALL(0x0020D610u, sub_0020D610); /* call 0x0020D610 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00122CC2: ;
    PUSH32(esp, 0);
    PUSH32(esp, 0);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122CCBu); RECOMP_ABI_CALL(0x0020CE10u, D3D_SetPushBufferSize_0020CE10); /* call 0x0020CE10 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00122CCB: ;
    MEM32(0x28681C) = 0;
    MEM32(0x286804) = 2;

loc_00122CDF: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00122CE0
 * Original: 0x00122CE0 - 0x00122CEE (14 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122CE0(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00122CE0: ;
    ecx = MEM32(0x286804);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    SET_LO8(eax, (CMP_G(_fas, _fbs)) ? 1 : 0); /* setg */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_00122CF0
 * Original: 0x00122CF0 - 0x00122CFD (13 bytes, 4 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122CF0(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00122CF0: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(MEM16(0x2591AC)) & 0xFFFFu; _fb = (uint32_t)(LO16(eax)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp MEM16(0x2591AC), LO16(eax) (16-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_GE(_fas, _fbs)) ? 1 : 0); /* setge */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint16_t)((uint16_t)(_fas) - (uint16_t)(_fbs)) >> 15) != 0)) ? 0x80u : 0u) | ((((((uint16_t)(((uint16_t)(_fa) ^ (uint16_t)(_fb)) & ((uint16_t)(_fa) ^ (uint16_t)((_fa) - (_fb))))) >> 15) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_00122D00
 * Original: 0x00122D00 - 0x00122D1F (31 bytes, 13 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122D00(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00122D00: ;
    eax = MEM32(0x28681C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00122D19; /* je: equal / zero */

loc_00122D09: ;
    ecx = MEM32(eax + 0xC);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_00122D1C; /* jne: not equal / not zero */

loc_00122D10: ;
    eax = MEM32(0x286820);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_00122D1C; /* jne: not equal / not zero */

loc_00122D19: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

loc_00122D1C: ;
    SET_LO8(eax, 1);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_00122D20
 * Original: 0x00122D20 - 0x00122D64 (68 bytes, 19 insns)
 * Category: game_render
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122D20(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122D20: ;
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    edi = 0x286810;
    esi = 0x286808;
    /* nop */

loc_00122D30: ;
    SET_LO16(ecx, MEM16(esi));
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122D38u); RECOMP_ABI_CALL(0x000E6430u, sub_000E6430); /* call 0x000E6430 */

loc_00122D38: ;
    eax = MEM32(edi);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122D40u); RECOMP_ABI_CALL(0x001DD3E0u, D3DResource_Release); /* call 0x001DD3E0 */

loc_00122D40: ;
    MEM32(edi) = 0;
    _fb = (uint32_t)(2) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    esi = esi + 2;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    edi = edi + 4;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x28680C) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0x28680C (32-bit) */
    if (CMP_L(_fas, _fbs)) goto loc_00122D30; /* jl: less (signed <) */

loc_00122D54: ;
    POP32(esp, edi);
    MEM16(0x2591AC) = 0xFFFF;
    POP32(esp, esi);
    g_seh_ebp = ebp; sub_00122730(); return; /* tail jmp 0x00122730 */

}

/**
 * sub_00122D70
 * Original: 0x00122D70 - 0x00122E50 (224 bytes, 68 insns)
 * Category: game_render
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122D70(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122D70: ;
    eax = MEM32(0x286804);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(8));
    esp = esp - 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00122D93; /* je: equal / zero */

loc_00122D7C: ;
    eax--;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    MEM32(0x286804) = eax;
    if ((_fa != 0)) goto loc_00122E4A; /* jne: not equal / not zero */

loc_00122D88: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122D8Du); RECOMP_ABI_CALL(0x00122D20u, sub_00122D20); /* call 0x00122D20 */

loc_00122D8D: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_00122D93: ;
    eax = MEM32(0x28681C);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122D9Eu); RECOMP_ABI_CALL(0x0020C950u, sub_0020C950); /* call 0x0020C950 */

loc_00122D9E: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_00122D93; /* jne: not equal / not zero */

loc_00122DA2: ;
    ecx = MEM32(0x28681C);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122DAEu); RECOMP_ABI_CALL(0x0020CE60u, sub_0020CE60); /* call 0x0020CE60 */

loc_00122DAE: ;
    eax = (uint32_t)(int32_t)SMEM16(0x2591AC);
    ecx = MEM32(eax * 4 + 0x286810);
    PUSH32(esp, 0);
    PUSH32(esp, 0);
    edx = esp + 8;
    PUSH32(esp, edx);
    PUSH32(esp, 0);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122DCDu); RECOMP_ABI_CALL(0x001DC8D0u, D3DTexture_LockRect); /* call 0x001DC8D0 */

loc_00122DCD: ;
    eax = MEM32(0x28681C);
    edx = MEM32(eax + 4);
    ecx = MEM32(esp);
    PUSH32(esp, 0x80000003u);
    PUSH32(esp, 0);
    PUSH32(esp, 0);
    PUSH32(esp, edx);
    edx = MEM32(esp + 0x14);
    PUSH32(esp, ecx);
    PUSH32(esp, edx);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122DEEu); RECOMP_ABI_CALL(0x0020CE20u, sub_0020CE20); /* call 0x0020CE20 */

loc_00122DEE: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(0x286820) = eax;
    if (CMP_NE(_fa, _fb)) goto loc_00122E27; /* jne: not equal / not zero */

loc_00122DF7: ;
    eax = (uint32_t)(int32_t)SMEM16(0x2591AC);
    ecx = (uint32_t)(int32_t)SMEM16(eax * 2 + 0x286808);
    PUSH32(esp, ecx);
    PUSH32(esp, 0);
    ecx = 0x2591C8;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122E13u); RECOMP_ABI_CALL(0x000E5FF0u, sub_000E5FF0); /* call 0x000E5FF0 */

loc_00122E13: ;
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    SET_LO8(edx, MEM8(0x2591AC));
    SET_LO8(edx, LO8(edx) - 1);
    _fa = (uint32_t)(LO8(edx)) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fb = (_fa == 0x7Fu); /* dec result/SF/OF; CF unchanged */
    _cf = 0; /* logical op clears CF */
    edx = edx & 1;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    MEM16(0x2591AC) = LO16(edx);

loc_00122E27: ;
    eax = MEM32(0x28681C);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122E32u); RECOMP_ABI_CALL(0x0020D460u, sub_0020D460); /* call 0x0020D460 */

loc_00122E32: ;
    eax = MEM32(0x28681C);
    ecx = MEM32(eax + 0xC);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(MEM32(eax + 8)) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, MEM32(eax + 8) (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00122E4A; /* jne: not equal / not zero */

loc_00122E3F: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00122E44u); RECOMP_ABI_CALL(0x00122CA0u, sub_00122CA0); /* call 0x00122CA0 */

loc_00122E44: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_00122E4A: ;
    SET_LO8(eax, 1);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00122E50
 * Original: 0x00122E50 - 0x0012317F (815 bytes, 135 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00122E50(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00122E50: ;
    eax = MEM32(0x28681C);
    _fb = (uint32_t)(0x10C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x10C));
    esp = esp - 0x10C;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00123178; /* je: equal / zero */

loc_00122E63: ;
    _fa = (uint32_t)(MEM32(eax + 0xC)) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(eax + 0xC), 1 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_A(_fa, _fb)) goto loc_00122E76; /* ja: above (unsigned >) */

loc_00122E69: ;
    eax = MEM32(0x286820);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00123178; /* je: equal / zero */

loc_00122E76: ;
    ecx = MEM32(0x250E60);
    eax = MEM32(ecx + 0x228);
    xmm4.f[0] = (float)(int32_t)MEM32(ecx + 0x22C); /* cvtsi2ss */
    xmm0 = XMM_ZERO(); /* xorps self = zero */
    xmm3.f[0] = (float)(int32_t)eax; /* cvtsi2ss */
    eax = MEM32(ecx + 0x1F4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 1 (32-bit) */
    _cf = (int)(_fa < _fb);
    MEMF(esp + 4) = xmm4.f[0]; /* movss */
    xmm2 = xmm0; /* movaps */
    MEMF(esp + 8) = xmm3.f[0]; /* movss */
    MEMF(esp) = xmm3.f[0]; /* movss */
    if (CMP_EQ(_fa, _fb)) goto loc_00122EB9; /* je: equal / zero */

loc_00122EB0: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(2) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 2 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00123024; /* jne: not equal / not zero */

loc_00122EB9: ;
    SET_LO8(eax, MEM8(ecx + 0x234));
    SET_LO8(edx, MEM8(ecx + 0x235));
    xmm1.f[0] = (float)(int32_t)MEM32(0x28680C); /* cvtsi2ss */
    xmm2.f[0] = (float)(int32_t)MEM32(0x286818); /* cvtsi2ss */
    PUSH32(esp, ebx);
    SET_LO8(ebx, MEM8(ecx + 0x236));
    eax = ZX8(LO8(eax));
    MEMF(esp + 0x10) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x14) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x18) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x1C) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x34) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x3C) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x50) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x58) = xmm0.f[0]; /* movss */
    xmm0.f[0] = (float)(int32_t)eax; /* cvtsi2ss */
    edx = ZX8(LO8(edx));
    eax = ZX8(LO8(ebx));
    MEMF(esp + 0x30) = xmm3.f[0]; /* movss */
    MEMF(esp + 0x38) = xmm1.f[0]; /* movss */
    MEMF(esp + 0x5C) = xmm2.f[0]; /* movss */
    MEMF(esp + 0x70) = xmm3.f[0]; /* movss */
    xmm3 = XMM_SCALAR(MEMF(0x259254)); /* movss */
    MEMF(esp + 0x78) = xmm1.f[0]; /* movss */
    MEMF(esp + 0x7C) = xmm2.f[0]; /* movss */
    xmm0.f[0] = xmm0.f[0] * xmm3.f[0]; /* mulss */
    xmm1.f[0] = (float)(int32_t)edx; /* cvtsi2ss */
    xmm1.f[0] = xmm1.f[0] * xmm3.f[0]; /* mulss */
    xmm2.f[0] = (float)(int32_t)eax; /* cvtsi2ss */
    xmm2.f[0] = xmm2.f[0] * xmm3.f[0]; /* mulss */
    xmm3 = XMM_SCALAR(MEMF(0x225C28)); /* movss */
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 0);
    PUSH32(esp, 4);
    eax = esp + 0x18;
    MEMF(esp + 0x5C) = xmm4.f[0]; /* movss */
    MEMF(esp + 0x7C) = xmm4.f[0]; /* movss */
    MEMF(esp + 0x28) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x2C) = xmm1.f[0]; /* movss */
    MEMF(esp + 0x30) = xmm2.f[0]; /* movss */
    MEMF(esp + 0x34) = xmm3.f[0]; /* movss */
    MEMF(esp + 0x48) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x4C) = xmm1.f[0]; /* movss */
    MEMF(esp + 0x50) = xmm2.f[0]; /* movss */
    MEMF(esp + 0x54) = xmm3.f[0]; /* movss */
    MEMF(esp + 0x68) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x6C) = xmm1.f[0]; /* movss */
    MEMF(esp + 0x70) = xmm2.f[0]; /* movss */
    MEMF(esp + 0x74) = xmm3.f[0]; /* movss */
    MEMF(esp + 0x88) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x8C) = xmm1.f[0]; /* movss */
    MEMF(esp + 0x90) = xmm2.f[0]; /* movss */
    MEMF(esp + 0x94) = xmm3.f[0]; /* movss */
    edx = MEM32(ecx);
    PUSH32(esp, eax);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x34); PUSH32(esp, 0x00122FE7u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x00122FE4u); } /* indirect call */
    }

loc_00122FE7: ;
    xmm0 = XMM_SCALAR(MEMF(esp + 0xC)); /* movss */
    xmm0.f[0] = xmm0.f[0] - MEMF(esp + 8); /* subss */
    xmm1 = XMM_SCALAR(MEMF(0x225C3C)); /* movss */
    xmm3 = XMM_SCALAR(MEMF(esp + 4)); /* movss */
    ecx = MEM32(0x250E60);
    xmm4 = XMM_SCALAR(MEMF(esp + 8)); /* movss */
    xmm0.f[0] = xmm0.f[0] * xmm1.f[0]; /* mulss */
    xmm3.f[0] = xmm3.f[0] - xmm0.f[0]; /* subss */
    xmm2 = xmm0; /* movaps */
    xmm0 = XMM_ZERO(); /* xorps self = zero */
    MEMF(esp + 4) = xmm3.f[0]; /* movss */
    POP32(esp, ebx);
    goto loc_0012302C;

loc_00123024: ;
    xmm1 = XMM_SCALAR(MEMF(0x225C3C)); /* movss */

loc_0012302C: ;
    xmm5.f[0] = (float)(int32_t)MEM32(0x28680C); /* cvtsi2ss */
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 0x2591C8);
    MEMF(esp + 0x90) = xmm2.f[0]; /* movss */
    MEMF(esp + 0x94) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x98) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x9C) = xmm0.f[0]; /* movss */
    MEMF(esp + 0xB4) = xmm0.f[0]; /* movss */
    MEMF(esp + 0xBC) = xmm0.f[0]; /* movss */
    MEMF(esp + 0xD0) = xmm2.f[0]; /* movss */
    xmm2.f[0] = (float)(int32_t)MEM32(0x286818); /* cvtsi2ss */
    MEMF(esp + 0xD8) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(0x225C28)); /* movss */
    PUSH32(esp, 4);
    eax = esp + 0x94;
    MEMF(esp + 0xB4) = xmm3.f[0]; /* movss */
    MEMF(esp + 0xBC) = xmm5.f[0]; /* movss */
    MEMF(esp + 0xD8) = xmm4.f[0]; /* movss */
    MEMF(esp + 0xE0) = xmm2.f[0]; /* movss */
    MEMF(esp + 0xF4) = xmm3.f[0]; /* movss */
    MEMF(esp + 0xF8) = xmm4.f[0]; /* movss */
    MEMF(esp + 0xFC) = xmm5.f[0]; /* movss */
    MEMF(esp + 0x100) = xmm2.f[0]; /* movss */
    MEMF(esp + 0xA4) = xmm1.f[0]; /* movss */
    MEMF(esp + 0xA8) = xmm1.f[0]; /* movss */
    MEMF(esp + 0xAC) = xmm1.f[0]; /* movss */
    MEMF(esp + 0xB0) = xmm0.f[0]; /* movss */
    MEMF(esp + 0xC4) = xmm1.f[0]; /* movss */
    MEMF(esp + 0xC8) = xmm1.f[0]; /* movss */
    MEMF(esp + 0xCC) = xmm1.f[0]; /* movss */
    MEMF(esp + 0xD0) = xmm0.f[0]; /* movss */
    MEMF(esp + 0xE4) = xmm1.f[0]; /* movss */
    MEMF(esp + 0xE8) = xmm1.f[0]; /* movss */
    MEMF(esp + 0xEC) = xmm1.f[0]; /* movss */
    MEMF(esp + 0xF0) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x104) = xmm1.f[0]; /* movss */
    MEMF(esp + 0x108) = xmm1.f[0]; /* movss */
    MEMF(esp + 0x10C) = xmm1.f[0]; /* movss */
    MEMF(esp + 0x110) = xmm0.f[0]; /* movss */
    edx = MEM32(ecx);
    PUSH32(esp, eax);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x34); PUSH32(esp, 0x00123178u); RECOMP_ICALL_SAFE_AT_CC(_icall_target, _icall_esp, 0x00123175u); } /* indirect call */
    }

loc_00123178: ;
    _fb = (uint32_t)(0x10C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x10C)) >> 32) & 1);
    esp = esp + 0x10C;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00123180
 * Original: 0x00123180 - 0x0012329F (287 bytes, 83 insns)
 * Category: game_render
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123180(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00123180: ;
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    PUSH32(esp, 0x122C90);
    PUSH32(esp, 0x122C70);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123193u); RECOMP_ABI_CALL(0x0020CE10u, D3D_SetPushBufferSize_0020CE10); /* call 0x0020CE10 */

loc_00123193: ;
    eax = MEM32(0x24B878);
    ecx = MEM32(eax + 0xA34);
    PUSH32(esp, ecx);
    PUSH32(esp, 0x20E320);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001231A9u); RECOMP_ABI_CALL(0x0020AA90u, sub_0020AA90); /* call 0x0020AA90 */

loc_001231A9: ;
    _cf = 0; /* xor clears CF */
    ebx = 0; /* xor self */
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001231B2u); RECOMP_ABI_CALL(0x0020B130u, sub_0020B130); /* call 0x0020B130 */

loc_001231B2: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(ebx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, ebx (32-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(0x28681C) = eax;
    if (CMP_NE(_fa, _fb)) goto loc_001231C0; /* jne: not equal / not zero */

loc_001231BB: ;
    POP32(esp, esi);
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, ebx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_001231C0: ;
    edx = MEM32(eax);
    MEM32(0x28680C) = edx;
    eax = MEM32(eax + 4);
    PUSH32(esp, edi);
    MEM32(0x286818) = eax;
    edi = 0x286808;
    esi = 0x286810;
    goto loc_001231E0;

loc_001231E0: ;
    ecx = MEM32(0x286818);
    edx = MEM32(0x28680C);
    PUSH32(esp, 3);
    PUSH32(esp, 0x1E);
    PUSH32(esp, ebx);
    PUSH32(esp, 1);
    PUSH32(esp, 1);
    PUSH32(esp, ecx);
    PUSH32(esp, edx);
    MEM32(esi) = ebx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001231FEu); RECOMP_ABI_CALL(0x001DC7D0u, D3DDevice_CreateTexture2); /* call 0x001DC7D0 */

loc_001231FE: ;
    ecx = eax;
    MEM32(esi) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123207u); RECOMP_ABI_CALL(0x000E63C0u, sub_000E63C0); /* call 0x000E63C0 */

loc_00123207: ;
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012320Eu); RECOMP_ABI_CALL(0x000E6410u, sub_000E6410); /* call 0x000E6410 */

loc_0012320E: ;
    MEM16(edi) = LO16(eax);
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(4)) >> 32) & 1);
    esi = esi + 4;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fb = (uint32_t)(2) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edi) + (uint64_t)(2)) >> 32) & 1);
    edi = edi + 2;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x286818) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0x286818 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_001231E0; /* jl: less (signed <) */

loc_0012321F: ;
    eax = (uint32_t)(int32_t)SMEM16(0x286808);
    PUSH32(esp, eax);
    PUSH32(esp, ebx);
    ecx = 0x2591C8;
    MEM16(0x2591AC) = LO16(ebx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123239u); RECOMP_ABI_CALL(0x000E5FF0u, sub_000E5FF0); /* call 0x000E5FF0 */

loc_00123239: ;
    eax = MEM32(0x259244);
    xmm0 = XMM_SCALAR(MEMF(0x225C28)); /* movss */
    MEMF(0x259230) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(0x2591A8)); /* movss */
    xmm0.f[0] = xmm0.f[0] * MEMF(0x2302C4); /* mulss */
    _cf = 0; /* logical op clears CF */
    eax = eax | 0x3000;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* or result */
    MEM32(0x259244) = eax;
    MEM32(0x25924C) = ebx;
    MEM32(0x286804) = ebx;
    MEM32(0x286820) = ebx;
    edi = (uint32_t)recomp_cvt_si32((double)xmm0.f[0], g_mxcsr, 1); /* cvttss2si */
    _cf = 0; /* xor clears CF */
    esi = 0; /* xor self */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */

loc_00123280: ;
    ecx = MEM32(0x28681C);
    PUSH32(esp, edi);
    PUSH32(esp, esi);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012328Eu); RECOMP_ABI_CALL(0x0020CC80u, sub_0020CC80); /* call 0x0020CC80 */

loc_0012328E: ;
    esi++;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(4) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 4 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_00123280; /* jl: less (signed <) */

loc_00123294: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123299u); RECOMP_ABI_CALL(0x00122D70u, sub_00122D70); /* call 0x00122D70 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00123299: ;
    POP32(esp, edi);
    POP32(esp, esi);
    SET_LO8(eax, 1);
    POP32(esp, ebx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001232A0
 * Original: 0x001232A0 - 0x001232D4 (52 bytes, 12 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001232A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001232A0: ;
    eax = MEM32(0x259258);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_001232D3; /* jne: not equal / not zero */

loc_001232A9: ;
    eax = (uint32_t)(int32_t)SMEM16(0x286848);
    ecx = MEM32(0x28687C);
    PUSH32(esp, eax);
    PUSH32(esp, 0);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001232BEu); RECOMP_ABI_CALL(0x000E5FF0u, sub_000E5FF0); /* call 0x000E5FF0 */

loc_001232BE: ;
    ecx = MEM32(0x286848);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001232C9u); RECOMP_ABI_CALL(0x000E6430u, sub_000E6430); /* call 0x000E6430 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001232C9: ;
    MEM32(0x259258) = 1;

loc_001232D3: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001232E0
 * Original: 0x001232E0 - 0x00123375 (149 bytes, 38 insns)
 * Category: game_video
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001232E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001232E0: ;
    eax = MEM32(0x286878);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00123374; /* je: equal / zero */

loc_001232ED: ;
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001232F5u); RECOMP_ABI_CALL(0x001B0A08u, sub_001B0A08); /* call 0x001B0A08 */

loc_001232F5: ;
    eax = MEM32(0x286878);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123300u); RECOMP_ABI_CALL(0x001B06F1u, sub_001B06F1); /* call 0x001B06F1 */

loc_00123300: ;
    MEM32(0x286878) = 0;
    edi = 0x286840;
    esi = 0x286838;

loc_00123314: ;
    SET_LO16(ecx, MEM16(esi));
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012331Cu); RECOMP_ABI_CALL(0x000E6430u, sub_000E6430); /* call 0x000E6430 */

loc_0012331C: ;
    ecx = MEM32(edi);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123324u); RECOMP_ABI_CALL(0x001DD3E0u, D3DResource_Release); /* call 0x001DD3E0 */

loc_00123324: ;
    MEM32(edi) = 0;
    _fb = (uint32_t)(2) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(2)) >> 32) & 1);
    esi = esi + 2;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edi) + (uint64_t)(4)) >> 32) & 1);
    edi = edi + 4;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x28683C) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0x28683C (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_00123314; /* jl: less (signed <) */

loc_00123338: ;
    eax = MEM32(0x28684C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    POP32(esp, edi);
    POP32(esp, esi);
    if (CMP_EQ(_fa, _fb)) goto loc_00123353; /* je: equal / zero */

loc_00123343: ;
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123349u); RECOMP_ABI_CALL(0x001DD3E0u, D3DResource_Release); /* call 0x001DD3E0 */

loc_00123349: ;
    MEM32(0x28684C) = 0;

loc_00123353: ;
    edx = MEM32(0x28687C);
    ecx = MEM32(0x250EF8);
    PUSH32(esp, edx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123365u); RECOMP_ABI_CALL(0x000E35F0u, sub_000E35F0); /* call 0x000E35F0 */

loc_00123365: ;
    MEM32(0x28687C) = 0;
    g_seh_ebp = ebp; sub_00122730(); return; /* tail jmp 0x00122730 */

loc_00123374: ;
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00123380
 * Original: 0x00123380 - 0x0012338E (14 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123380(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00123380: ;
    ecx = MEM32(0x286878);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    SET_LO8(eax, (CMP_NE(_fa, _fb)) ? 1 : 0); /* setne */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_00123390
 * Original: 0x00123390 - 0x001234AD (285 bytes, 89 insns)
 * Category: game_render
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123390(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00123390: ;
    eax = MEM32(0x259258);
    _fb = (uint32_t)(0x14) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x14));
    esp = esp - 0x14;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    _fb = (uint32_t)(0) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(eax) < (uint32_t)(0));
    eax = eax - 0;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, esi);
    if ((_fa == 0)) goto loc_001233B1; /* je: equal / zero */

loc_0012339E: ;
    eax--;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    if ((_fa != 0)) goto loc_001234A6; /* jne: not equal / not zero */

loc_001233A5: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001233AAu); RECOMP_ABI_CALL(0x001232E0u, sub_001232E0); /* call 0x001232E0 */

loc_001233AA: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, esi);
    _fb = (uint32_t)(0x14) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x14)) >> 32) & 1);
    esp = esp + 0x14;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_001233B1: ;
    eax = MEM32(0x28684C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, 0);
    if (CMP_NE(_fa, _fb)) goto loc_001233CA; /* jne: not equal / not zero */

loc_001233BC: ;
    eax = (uint32_t)(int32_t)SMEM16(0x28683C);
    eax = MEM32(eax * 4 + 0x286840);

loc_001233CA: ;
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001233D0u); RECOMP_ABI_CALL(0x001DC880u, D3DTexture_GetSurfaceLevel2); /* call 0x001DC880 */

loc_001233D0: ;
    edx = MEM32(0x286878);
    PUSH32(esp, 0);
    ecx = esp + 8;
    PUSH32(esp, ecx);
    esi = eax;
    PUSH32(esp, esi);
    PUSH32(esp, edx);
    MEM32(esp + 0x14) = 0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001233EEu); RECOMP_ABI_CALL(0x001B0A13u, sub_001B0A13); /* call 0x001B0A13 */

loc_001233EE: ;
    eax = MEM32(esp + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 1 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_00123412; /* je: equal / zero */

loc_001233F7: ;
    if (CMP_LE(_fas, _fbs)) goto loc_001234A0; /* jle: less or equal (signed <=) */

loc_001233FD: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(3) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 3 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_G(_fas, _fbs)) goto loc_001234A0; /* jg: greater (signed >) */

loc_00123406: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012340Bu); RECOMP_ABI_CALL(0x001232A0u, sub_001232A0); /* call 0x001232A0 */

loc_0012340B: ;
    SET_LO8(eax, 1);
    POP32(esp, esi);
    _fb = (uint32_t)(0x14) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x14)) >> 32) & 1);
    esp = esp + 0x14;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_00123412: ;
    eax = MEM32(0x28684C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0012346F; /* je: equal / zero */

loc_0012341B: ;
    PUSH32(esp, 0);
    PUSH32(esp, 0);
    ecx = esp + 0x18;
    PUSH32(esp, ecx);
    PUSH32(esp, 0);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012342Cu); RECOMP_ABI_CALL(0x001DC8D0u, D3DTexture_LockRect); /* call 0x001DC8D0 */

loc_0012342C: ;
    eax = (uint32_t)(int32_t)SMEM16(0x28683C);
    ecx = MEM32(eax * 4 + 0x286840);
    PUSH32(esp, 0);
    PUSH32(esp, 0);
    edx = esp + 0x10;
    PUSH32(esp, edx);
    PUSH32(esp, 0);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012344Bu); RECOMP_ABI_CALL(0x001DC8D0u, D3DTexture_LockRect); /* call 0x001DC8D0 */

loc_0012344B: ;
    edx = MEM32(0x28686C);
    eax = MEM32(0x286868);
    ecx = MEM32(esp + 0xC);
    PUSH32(esp, 4);
    PUSH32(esp, 0);
    PUSH32(esp, edx);
    edx = MEM32(esp + 0x20);
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    PUSH32(esp, 0);
    PUSH32(esp, 0);
    PUSH32(esp, edx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012346Fu); RECOMP_ABI_CALL(0x001EBF3Eu, XGSwizzleRect); /* call 0x001EBF3E */

loc_0012346F: ;
    eax = (uint32_t)(int32_t)SMEM16(0x28683C);
    ecx = (uint32_t)(int32_t)SMEM16(eax * 2 + 0x286838);
    PUSH32(esp, ecx);
    ecx = MEM32(0x28687C);
    PUSH32(esp, 0);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012348Cu); RECOMP_ABI_CALL(0x000E5FF0u, sub_000E5FF0); /* call 0x000E5FF0 */

loc_0012348C: ;
    _cf = 0; /* xor clears CF */
    edx = 0; /* xor self */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    SET_LO8(edx, MEM8(0x28683C));
    SET_LO8(edx, LO8(edx) - 1);
    _fa = (uint32_t)(LO8(edx)) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fb = (_fa == 0x7Fu); /* dec result/SF/OF; CF unchanged */
    _cf = 0; /* logical op clears CF */
    edx = edx & 1;
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    MEM16(0x28683C) = LO16(edx);

loc_001234A0: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001234A6u); RECOMP_ABI_CALL(0x001DD3E0u, D3DResource_Release); /* call 0x001DD3E0 */

loc_001234A6: ;
    SET_LO8(eax, 1);
    POP32(esp, esi);
    _fb = (uint32_t)(0x14) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x14)) >> 32) & 1);
    esp = esp + 0x14;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001234B0
 * Original: 0x001234B0 - 0x001235FF (335 bytes, 110 insns)
 * Category: game_video
 * CC: cdecl, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001234B0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001234B0: ;
    PUSH32(esp, ecx);
    eax = MEM32(0x286878);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp) = edx;
    if (CMP_NE(_fa, _fb)) goto loc_001234DF; /* jne: not equal / not zero */

loc_001234BD: ;
    SET_LO8(edx, MEM8(esp + 8));
    _fa = (uint32_t)(LO8(edx)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(edx), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    eax = 4;
    if (CMP_EQ(_fa, _fb)) goto loc_001234CF; /* je: equal / zero */

loc_001234CA: ;
    eax = 6;

loc_001234CF: ;
    PUSH32(esp, 0x286878);
    PUSH32(esp, ecx);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001234DBu); RECOMP_ABI_CALL(0x001B01ADu, sub_001B01AD); /* call 0x001B01AD */

loc_001234DB: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_GE(_fas, _fbs)) goto loc_001234E5; /* jge: greater or equal (signed >=) */

loc_001234DF: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, ecx);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

loc_001234E5: ;
    eax = MEM32(0x286878);
    PUSH32(esp, ebx);
    PUSH32(esp, ebp);
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    PUSH32(esp, 0x286868);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001234F9u); RECOMP_ABI_CALL(0x001B07D5u, sub_001B07D5); /* call 0x001B07D5 */

loc_001234F9: ;
    eax = MEM32(0x286874);
    _cf = 0; /* xor clears CF */
    esi = 0; /* xor self */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_BE(_fa, _fb)) goto loc_00123541; /* jbe: below or equal (unsigned <=) */

loc_00123504: ;
    edi = 0x286850;
    /* nop */

loc_00123510: ;
    ecx = MEM32(0x286878);
    PUSH32(esp, 0x286824);
    PUSH32(esp, esi);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123522u); RECOMP_ABI_CALL(0x001B07F1u, sub_001B07F1); /* call 0x001B07F1 */

loc_00123522: ;
    edx = MEM32(0x286878);
    PUSH32(esp, edi);
    PUSH32(esp, 0);
    PUSH32(esp, 0);
    PUSH32(esp, esi);
    PUSH32(esp, edx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123534u); RECOMP_ABI_CALL(0x001B0889u, sub_001B0889); /* call 0x001B0889 */

loc_00123534: ;
    eax = MEM32(0x286874);
    esi++;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edi) + (uint64_t)(4)) >> 32) & 1);
    edi = edi + 4;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_B(_fa, _fb)) goto loc_00123510; /* jb: below (unsigned <) */

loc_00123541: ;
    SET_LO8(ebx, MEM8(esp + 0x1C));
    ecx = MEM32(esp + 0x10);
    SET_LO8(eax, LO8(ebx));
    _cf = (int)((LO8(eax)) != 0);
    SET_LO8(eax, (uint32_t)(0u - (uint32_t)(LO8(eax))));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* neg result */
    PUSH32(esp, ecx);
    ecx = MEM32(0x250EF8);
    eax = _cf ? 0xFFFFFFFF : 0; /* sbb self (CF extend) */ _fb = 0;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sbb result */
    _cf = 0; /* logical op clears CF */
    eax = eax & 0xFFFFFFE9u;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _fb = (uint32_t)(0x1E) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0x1E)) >> 32) & 1);
    eax = eax + 0x1E;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ebp = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123563u); RECOMP_ABI_CALL(0x000E37E0u, sub_000E37E0); /* call 0x000E37E0 */

loc_00123563: ;
    MEM32(0x28687C) = eax;
    edi = 0x286838;
    esi = 0x286840;

loc_00123572: ;
    edx = MEM32(0x28686C);
    eax = MEM32(0x286868);
    PUSH32(esp, 3);
    PUSH32(esp, ebp);
    PUSH32(esp, 0);
    PUSH32(esp, 1);
    PUSH32(esp, 1);
    PUSH32(esp, edx);
    PUSH32(esp, eax);
    MEM32(esi) = 0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123593u); RECOMP_ABI_CALL(0x001DC7D0u, D3DDevice_CreateTexture2); /* call 0x001DC7D0 */

loc_00123593: ;
    ecx = eax;
    MEM32(esi) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012359Cu); RECOMP_ABI_CALL(0x000E63C0u, sub_000E63C0); /* call 0x000E63C0 */

loc_0012359C: ;
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001235A3u); RECOMP_ABI_CALL(0x000E6410u, sub_000E6410); /* call 0x000E6410 */

loc_001235A3: ;
    MEM16(edi) = LO16(eax);
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(4)) >> 32) & 1);
    esi = esi + 4;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fb = (uint32_t)(2) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(edi) + (uint64_t)(2)) >> 32) & 1);
    edi = edi + 2;
    _fa = (uint32_t)(edi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0x286848) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0x286848 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_00123572; /* jl: less (signed <) */

loc_001235B4: ;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebp);
    _fa = (uint32_t)(LO8(ebx)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(ebx), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    POP32(esp, ebx);
    if (CMP_EQ(_fa, _fb)) goto loc_001235DE; /* je: equal / zero */

loc_001235BC: ;
    ecx = MEM32(0x28686C);
    edx = MEM32(0x286868);
    PUSH32(esp, 3);
    PUSH32(esp, 0x1E);
    PUSH32(esp, 0);
    PUSH32(esp, 1);
    PUSH32(esp, 1);
    PUSH32(esp, ecx);
    PUSH32(esp, edx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001235D9u); RECOMP_ABI_CALL(0x001DC7D0u, D3DDevice_CreateTexture2); /* call 0x001DC7D0 */

loc_001235D9: ;
    MEM32(0x28684C) = eax;

loc_001235DE: ;
    eax = MEM32(esp);
    ecx = MEM32(eax + 0x6C);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001235E9u); RECOMP_ABI_CALL(0x000E6410u, sub_000E6410); /* call 0x000E6410 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001235E9: ;
    MEM16(0x286848) = LO16(eax);
    MEM32(0x259258) = 0;
    SET_LO8(eax, 1);
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

}

/**
 * sub_00123600
 * Original: 0x00123600 - 0x0012361B (27 bytes, 9 insns)
 * CC: cdecl, 0 params, returns int_zero
 * Frame: fpo_leaf
 */
void sub_00123600(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00123600: ;
    eax = MEM32(0x286878);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00123618; /* je: equal / zero */

loc_00123609: ;
    ecx = MEM32(0x259258);
    eax = 1;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, eax (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_0012361A; /* je: equal / zero */

loc_00123618: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */

loc_0012361A: ;
    esp += 4; return; /* ret */

}

/**
 * sub_00123620
 * Original: 0x00123620 - 0x0012363E (30 bytes, 11 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123620(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00123620: ;
    eax = MEM32(0x286878);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0012363B; /* je: equal / zero */

loc_00123629: ;
    eax = MEM32(0x286868);
    MEM32(ecx) = eax;
    ecx = MEM32(0x28686C);
    MEM32(edx) = ecx;
    SET_LO8(eax, 1);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

loc_0012363B: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_00123640
 * Original: 0x00123640 - 0x001236A9 (105 bytes, 29 insns)
 * CC: cdecl, 2 params, returns int_or_void
 * Frame: standard_frame
 */
void sub_00123640(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* prologue saves caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00123640: ;
    PUSH32(esp, ebp);
    ebp = esp;
    g_ebp = ebp; /* publish frame for frameless callees */
    g_seh_ebp = ebp;
    _cf = 0; /* logical op clears CF */
    esp = esp & 0xFFFFFFF0u;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _fb = (uint32_t)(0x20) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x20));
    esp = esp - 0x20;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    eax = MEM32(ebp + 8);
    xmm0 = XMM_MEM(eax); /* movaps */
    XMM_STORE(ecx + 0x10, xmm0); /* movaps */
    xmm0 = XMM_MEM(eax); /* movaps */
    xmm0 = XMM_MUL(xmm0, xmm0); /* mulps */
    xmm1 = xmm0; /* movaps */
    xmm1 = XMM_SHUFFLE(xmm1, xmm0, 0x55); /* shufps */
    xmm2 = xmm0; /* movaps */
    xmm1.f[0] = xmm1.f[0] + xmm0.f[0]; /* addss */
    xmm2 = XMM_SHUFFLE(xmm2, xmm0, 0xAA); /* shufps */
    xmm0 = xmm2; /* movaps */
    xmm0.f[0] = xmm0.f[0] + xmm1.f[0]; /* addss */
    XMM_STORE(esp + 0x10, xmm0); /* movaps */
    xmm0.f[0] = sqrtf(xmm0.f[0]); /* sqrtss */
    MEMF(esp + 0x10) = xmm0.f[0]; /* movss */
    xmm0 = XMM_MEM(esp + 0x10); /* movaps */
    eax = esp + 0xC;
    MEMF(eax) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0xC)); /* movss */
    MEMF(ecx + 0x24) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(ebp + 0xC)); /* movss */
    MEMF(ecx + 8) = xmm0.f[0]; /* movss */
    esp = ebp;
    POP32(esp, ebp);
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)((_fa + _fb)) ^ (uint32_t)(_fb)) & ((uint32_t)((_fa + _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

}

/**
 * sub_001236B0
 * Original: 0x001236B0 - 0x001236C2 (18 bytes, 5 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001236B0(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_001236B0: ;
    ecx = MEM32(esp + 4);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0xFFEE9E41u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0xFFEE9E41u (32-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_001236D0
 * Original: 0x001236D0 - 0x001236D6 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001236D0(void)
{
    int _cf = 0; /* carry flag */

loc_001236D0: ;
    eax = 0xFFEE9E41u;
    esp += 4; return; /* ret */

}

/**
 * sub_001236E0
 * Original: 0x001236E0 - 0x001236FF (31 bytes, 11 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001236E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001236E0: ;
    _fa = (uint32_t)(MEM8(esp + 4)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 4), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, esi);
    esi = ecx;
    MEM32(esi) = 0x2370A8;
    if (TEST_Z(_fa, _fb)) goto loc_001236F9; /* je: equal / zero */

loc_001236F0: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001236F6u); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_001236F6: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_001236F9: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_00123700
 * Original: 0x00123700 - 0x00123747 (71 bytes, 22 insns)
 * Category: game_vtable
 * CC: thiscall, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123700(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00123700: ;
    SET_LO8(eax, MEM8(esp + 4));
    PUSH32(esp, esi);
    esi = ecx;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    SET_LO8(eax, MEM8(esi + 0xC0));
    if (CMP_EQ(_fa, _fb)) goto loc_0012372C; /* je: equal / zero */

loc_00123711: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_00123743; /* jne: not equal / not zero */

loc_00123715: ;
    ecx = MEM32(0x286888);
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123721u); RECOMP_ABI_CALL(0x00134390u, sub_00134390); /* call 0x00134390 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00123721: ;
    MEM8(esi + 0xC0) = 1;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

loc_0012372C: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 1 (8-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00123743; /* jne: not equal / not zero */

loc_00123730: ;
    ecx = MEM32(0x286888);
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012373Cu); RECOMP_ABI_CALL(0x00134400u, sub_00134400); /* call 0x00134400 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0012373C: ;
    MEM8(esi + 0xC0) = 0;

loc_00123743: ;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

}

/**
 * sub_00123750
 * Original: 0x00123750 - 0x00123757 (7 bytes, 2 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123750(void)
{
    int _cf = 0; /* carry flag */

loc_00123750: ;
    SET_LO8(eax, MEM8(ecx + 0xC0));
    esp += 4; return; /* ret */

}

/**
 * sub_00123760
 * Original: 0x00123760 - 0x00123793 (51 bytes, 21 insns)
 * CC: cdecl, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123760(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00123760: ;
    edx = MEM32(ecx + 0x34);
    PUSH32(esp, esi);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_0012377D; /* jle: less or equal (signed <=) */

loc_0012376A: ;
    ecx = MEM32(ecx + 0x30);
    esi = MEM32(esp + 0xC);

loc_00123771: ;
    _fa = (uint32_t)(MEM32(ecx)) & 0xFFFFFFFFu; _fb = (uint32_t)(esi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(ecx), esi (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_00123788; /* je: equal / zero */

loc_00123775: ;
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(8)) >> 32) & 1);
    ecx = ecx + 8;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_00123771; /* jl: less (signed <) */

loc_0012377D: ;
    eax = MEM32(esp + 8);
    MEM8(eax) = 0;
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 12; return; /* ret 8 */

loc_00123788: ;
    eax = MEM32(esp + 8);
    MEM8(eax) = 1;
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 12; return; /* ret 8 */

}

/**
 * sub_001237A0
 * Original: 0x001237A0 - 0x001237BF (31 bytes, 11 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001237A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001237A0: ;
    _fa = (uint32_t)(MEM8(esp + 4)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 4), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, esi);
    esi = ecx;
    MEM32(esi) = 0x237090;
    if (TEST_Z(_fa, _fb)) goto loc_001237B9; /* je: equal / zero */

loc_001237B0: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001237B6u); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_001237B6: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_001237B9: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_001237C0
 * Original: 0x001237C0 - 0x00123851 (145 bytes, 40 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001237C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001237C0: ;
    _fb = (uint32_t)(0xC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0xC));
    esp = esp - 0xC;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    eax = MEM32(esp + 0x10);
    xmm0 = XMM_SCALAR(MEMF(eax + 8)); /* movss */
    xmm1 = XMM_SCALAR(MEMF(eax + 4)); /* movss */
    PUSH32(esp, esi);
    esi = ecx;
    ecx = MEM32(eax);
    MEM32(esi + 0x50) = ecx;
    MEMF(esi + 0x54) = xmm1.f[0]; /* movss */
    MEMF(esi + 0x58) = xmm0.f[0]; /* movss */
    xmm0 = XMM_ZERO(); /* xorps self = zero */
    MEMF(esi + 0x5C) = xmm0.f[0]; /* movss */
    edx = MEM32(eax);
    MEM32(esi + 0xB0) = edx;
    ecx = MEM32(eax + 4);
    PUSH32(esp, edi);
    edi = esi + 0xB0;
    MEM32(edi + 4) = ecx;
    edx = MEM32(eax + 8);
    MEM32(edi + 8) = edx;
    xmm0 = XMM_SCALAR(MEMF(esi + 0x40)); /* movss */
    MEMF(esp + 8) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esi + 0x44)); /* movss */
    eax = esp + 8;
    MEMF(esp + 0xC) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esi + 0x48)); /* movss */
    PUSH32(esp, eax);
    edx = edi;
    ecx = edi;
    MEMF(esp + 0x14) = xmm0.f[0]; /* movss */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123835u); RECOMP_ABI_CALL(0x000D4820u, sub_000D4820); /* call 0x000D4820 */

loc_00123835: ;
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012383Cu); RECOMP_ABI_CALL(0x000D4E40u, sub_000D4E40); /* call 0x000D4E40 */

loc_0012383C: ;
    MEMF(esi + 0xBC) = (float)fp_top(); fp_pop(); /* fstp */
    ecx = edi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123849u); RECOMP_ABI_CALL(0x000D5010u, sub_000D5010); /* call 0x000D5010 */

loc_00123849: ;
    POP32(esp, edi);
    POP32(esp, esi);
    _fb = (uint32_t)(0xC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0xC)) >> 32) & 1);
    esp = esp + 0xC;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_00123860
 * Original: 0x00123860 - 0x00123953 (243 bytes, 51 insns)
 * Category: game_vtable
 * CC: thiscall, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123860(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    double _fca = 0.0, _fcb = 0.0;
    (void)_fca; (void)_fcb;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00123860: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    PUSH32(esp, esi);
    esi = ecx;
    MEM32(esi) = 0x2370A8;
    MEM32(esi + 4) = eax;
    MEM32(esi + 0xC) = eax;
    MEM8(esi + 0x10) = LO8(eax);
    MEM32(esi + 8) = 4;
    xmm0 = XMM_SCALAR(MEMF(0x278BEC)); /* movss */
    MEMF(esi + 0x14) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(0x278BF0)); /* movss */
    MEMF(esi + 0x18) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(0x278BF4)); /* movss */
    MEMF(esi + 0x1C) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(0x225C28)); /* movss */
    ecx = MEM32(esp + 0xC);
    MEM32(esi + 0x20) = eax;
    MEM32(esi) = 0x237140;
    MEM8(esi + 0x60) = LO8(eax);
    MEM32(esi + 0x70) = 0x237098;
    MEMF(esi + 0x94) = xmm0.f[0]; /* movss */
    MEM32(esi + 0xA0) = eax;
    MEM32(esi + 0xA0) = eax;
    MEMF(esi + 0x94) = xmm0.f[0]; /* movss */
    MEMF(esi + 0x74) = xmm0.f[0]; /* movss */
    xmm0 = XMM_ZERO(); /* xorps self = zero */
    MEM8(esi + 0xC0) = LO8(eax);
    MEM8(esi + 0xC1) = LO8(eax);
    eax = MEM32(esp + 8);
    MEMF(esi + 0xC4) = xmm0.f[0]; /* movss */
    MEM32(esi + 0xC8) = 0xFFFFFFFFu;
    xmm1 = XMM_SCALAR(MEMF(eax + 8)); /* movss */
    xmm2 = XMM_SCALAR(MEMF(eax + 4)); /* movss */
    eax = MEM32(eax);
    MEM32(esi + 0x40) = eax;
    MEMF(esi + 0x44) = xmm2.f[0]; /* movss */
    MEMF(esi + 0x48) = xmm1.f[0]; /* movss */
    PUSH32(esp, ecx);
    MEMF(esi + 0x4C) = xmm0.f[0]; /* movss */
    ecx = esi;
    MEM8(esi + 0x60) = 1;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123931u); RECOMP_ABI_CALL(0x001237C0u, sub_001237C0); /* call 0x001237C0 */

loc_00123931: ;
    xmm0 = XMM_SCALAR(MEMF(esi + 0xC4)); /* movss */
    _fca = xmm0.f[0]; _fcb = MEMF(0x225C20); /* ucomiss */
    eax = (eax & 0xFFFF00FFu) | ((uint32_t)(((0) ? 0x80u : 0u) | (((_fca == _fcb || (_fca != _fca || _fcb != _fcb))) ? 0x40u : 0u) | (((_fca != _fca || _fcb != _fcb)) ? 0x04u : 0u) | (((_fca < _fcb || (_fca != _fca || _fcb != _fcb))) ? 0x01u : 0u) | 0x02u) << 8); /* lahf (ucomiss) */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x44) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x44 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    eax = esi;
    if ((!RECOMP_PARITY8((_fa) & (_fb)))) goto loc_0012394F; /* jnp: not parity */

loc_00123948: ;
    MEM8(esi + 0xC1) = 1;

loc_0012394F: ;
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa & _fb, 0)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) & (_fb))) ? 0x4u : 0u) | ((TEST_Z(_fa, _fb)) ? 0x40u : 0u) | ((TEST_S(_fas, _fbs)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

}

/**
 * sub_00123960
 * Original: 0x00123960 - 0x0012397B (27 bytes, 8 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123960(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00123960: ;
    eax = MEM32(esp + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0x6A1FD4FF) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0x6A1FD4FF (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_NE(_fa, _fb)) goto loc_00123970; /* jne: not equal / not zero */

loc_0012396B: ;
    SET_LO8(eax, 1);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

loc_00123970: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0xFFEE9E41u) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0xFFEE9E41u (32-bit) */
    _cf = (int)(_fa < _fb);
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_00123980
 * Original: 0x00123980 - 0x00123986 (6 bytes, 2 insns)
 * Category: game_vtable
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123980(void)
{
    int _cf = 0; /* carry flag */

loc_00123980: ;
    eax = 0x6A1FD4FF;
    esp += 4; return; /* ret */

}

/**
 * sub_00123990
 * Original: 0x00123990 - 0x001239B1 (33 bytes, 8 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123990(void)
{
    int _cf = 0; /* carry flag */

loc_00123990: ;
    xmm0 = XMM_SCALAR(MEMF(ecx + 0x40)); /* movss */
    xmm1 = XMM_SCALAR(MEMF(ecx + 0x44)); /* movss */
    xmm2 = XMM_SCALAR(MEMF(ecx + 0x48)); /* movss */
    eax = ecx + 0x24;
    MEMF(eax) = xmm0.f[0]; /* movss */
    MEMF(eax + 4) = xmm1.f[0]; /* movss */
    MEMF(eax + 8) = xmm2.f[0]; /* movss */
    esp += 4; return; /* ret */

}

/**
 * sub_001239C0
 * Original: 0x001239C0 - 0x001239E4 (36 bytes, 8 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001239C0(void)
{
    int _cf = 0; /* carry flag */

loc_001239C0: ;
    eax = MEM32(esp + 4);
    xmm0 = XMM_SCALAR(MEMF(ecx + 0x40)); /* movss */
    xmm1 = XMM_SCALAR(MEMF(ecx + 0x44)); /* movss */
    xmm2 = XMM_SCALAR(MEMF(ecx + 0x48)); /* movss */
    MEMF(eax) = xmm0.f[0]; /* movss */
    MEMF(eax + 4) = xmm1.f[0]; /* movss */
    MEMF(eax + 8) = xmm2.f[0]; /* movss */
    esp += 8; return; /* ret 4 */

}

/**
 * sub_001239F0
 * Original: 0x001239F0 - 0x00123A9B (171 bytes, 39 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001239F0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001239F0: ;
    _fb = (uint32_t)(0x20) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x20));
    esp = esp - 0x20;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    xmm0 = XMM_ZERO(); /* xorps self = zero */
    PUSH32(esp, esi);
    esi = ecx + 0xB0;
    eax = esp + 8;
    MEMF(esp + 8) = xmm0.f[0]; /* movss */
    MEMF(esp + 0xC) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(0x2262E8)); /* movss */
    PUSH32(esp, eax);
    edx = esi;
    ecx = esp + 0x1C;
    MEMF(esp + 0x14) = xmm0.f[0]; /* movss */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123A27u); RECOMP_ABI_CALL(0x000D5070u, sub_000D5070); /* call 0x000D5070 */

loc_00123A27: ;
    xmm0 = XMM_ZERO(); /* xorps self = zero */
    MEMF(esp + 8) = xmm0.f[0]; /* movss */
    MEMF(esp + 0xC) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(0x2262E8)); /* movss */
    edx = esp + 8;
    ecx = esi;
    MEMF(esp + 0x10) = xmm0.f[0]; /* movss */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123A4Fu); RECOMP_ABI_CALL(0x000D4DD0u, sub_000D4DD0); /* call 0x000D4DD0 */

loc_00123A4F: ;
    MEMF(esp + 4) = (float)fp_top(); fp_pop(); /* fstp */
    ecx = MEM32(esp + 4);
    PUSH32(esp, ecx);
    edx = esp + 0x1C;
    ecx = esp + 0xC;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123A65u); RECOMP_ABI_CALL(0x000D55D0u, sub_000D55D0); /* call 0x000D55D0 */

loc_00123A65: ;
    eax = MEM32(esp + 0x28);
    xmm0 = XMM_SCALAR(MEMF(esp + 8)); /* movss */
    MEMF(eax) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0xC)); /* movss */
    MEMF(eax + 4) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x10)); /* movss */
    MEMF(eax + 8) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x14)); /* movss */
    MEMF(eax + 0xC) = xmm0.f[0]; /* movss */
    POP32(esp, esi);
    _fb = (uint32_t)(0x20) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x20)) >> 32) & 1);
    esp = esp + 0x20;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_00123AA0
 * Original: 0x00123AA0 - 0x00123B4C (172 bytes, 42 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123AA0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00123AA0: ;
    _fb = (uint32_t)(0x20) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x20));
    esp = esp - 0x20;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    xmm0 = XMM_ZERO(); /* xorps self = zero */
    PUSH32(esp, esi);
    esi = ecx;
    PUSH32(esp, edi);
    eax = esp + 0xC;
    MEMF(esp + 0xC) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x10) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(0x2262E8)); /* movss */
    edi = esi + 0xB0;
    PUSH32(esp, eax);
    edx = edi;
    ecx = esp + 0x20;
    MEMF(esp + 0x18) = xmm0.f[0]; /* movss */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123ADAu); RECOMP_ABI_CALL(0x000D5070u, sub_000D5070); /* call 0x000D5070 */

loc_00123ADA: ;
    xmm0 = XMM_ZERO(); /* xorps self = zero */
    MEMF(esp + 0xC) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x10) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(0x2262E8)); /* movss */
    edx = esp + 0xC;
    ecx = edi;
    MEMF(esp + 0x14) = xmm0.f[0]; /* movss */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123B02u); RECOMP_ABI_CALL(0x000D4DD0u, sub_000D4DD0); /* call 0x000D4DD0 */

loc_00123B02: ;
    MEMF(esp + 8) = (float)fp_top(); fp_pop(); /* fstp */
    ecx = MEM32(esp + 8);
    PUSH32(esp, ecx);
    edx = esp + 0x20;
    ecx = esp + 0x10;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123B18u); RECOMP_ABI_CALL(0x000D55D0u, sub_000D55D0); /* call 0x000D55D0 */

loc_00123B18: ;
    xmm0 = XMM_SCALAR(MEMF(esp + 0xC)); /* movss */
    eax = esi + 0x30;
    MEMF(eax) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x10)); /* movss */
    MEMF(eax + 4) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x14)); /* movss */
    MEMF(eax + 8) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x18)); /* movss */
    POP32(esp, edi);
    MEMF(eax + 0xC) = xmm0.f[0]; /* movss */
    POP32(esp, esi);
    _fb = (uint32_t)(0x20) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x20)) >> 32) & 1);
    esp = esp + 0x20;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_00123B50
 * Original: 0x00123B50 - 0x00123B90 (64 bytes, 16 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123B50(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00123B50: ;
    _fb = (uint32_t)(0x10) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x10));
    esp = esp - 0x10;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    eax = MEM32(esp + 0x14);
    xmm0 = XMM_SCALAR(MEMF(eax)); /* movss */
    MEMF(esp) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(eax + 4)); /* movss */
    MEMF(esp + 4) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(eax + 8)); /* movss */
    MEMF(esp + 8) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(eax + 0xC)); /* movss */
    eax = MEM32(ecx);
    edx = esp;
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, edx);
    MEMF(esp + 0x10) = xmm0.f[0]; /* movss */
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x2C); PUSH32(esp, 0x00123B8Au); RECOMP_ICALL_SAFE_AT_CC(_icall_target, _icall_esp, 0x00123B87u); } /* indirect call */
    }

loc_00123B8A: ;
    _fb = (uint32_t)(0x10) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x10)) >> 32) & 1);
    esp = esp + 0x10;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_00123B90
 * Original: 0x00123B90 - 0x00123C00 (112 bytes, 31 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: standard_frame
 */
void sub_00123B90(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* prologue saves caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00123B90: ;
    PUSH32(esp, ebp);
    ebp = esp;
    g_ebp = ebp; /* publish frame for frameless callees */
    g_seh_ebp = ebp;
    _cf = 0; /* logical op clears CF */
    esp = esp & 0xFFFFFFF0u;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _fb = (uint32_t)(0xC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0xC));
    esp = esp - 0xC;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    eax = MEM32(ebp + 8);
    PUSH32(esp, esi);
    PUSH32(esp, eax);
    esi = ecx;
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)((_fa + _fb)) ^ (uint32_t)(_fb)) & ((uint32_t)((_fa + _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123BA5u); RECOMP_ABI_CALL(0x0009D490u, sub_0009D490); /* call 0x0009D490 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00123BA5: ;
    xmm0 = XMM_SCALAR(MEMF(esi + 0xB8)); /* movss */
    xmm1 = XMM_SCALAR(MEMF(esi + 0xB4)); /* movss */
    ecx = MEM32(esi + 0xB0);
    MEM32(esi + 0x50) = ecx;
    MEMF(esi + 0x54) = xmm1.f[0]; /* movss */
    MEMF(esi + 0x58) = xmm0.f[0]; /* movss */
    xmm0 = XMM_ZERO(); /* xorps self = zero */
    MEMF(esi + 0x5C) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esi + 0xBC)); /* movss */
    xmm1 = XMM_MEM(esi + 0x50); /* movaps */
    xmm2 = xmm0; /* movaps */
    xmm2 = XMM_SHUFFLE(xmm2, xmm0, 0); /* shufps */
    xmm2 = XMM_MUL(xmm2, xmm1); /* mulps */
    XMM_STORE(esi + 0x50, xmm2); /* movaps */
    xmm0 = XMM_MEM(esi + 0x40); /* movaps */
    xmm1 = XMM_MEM(esi + 0x50); /* movaps */
    xmm1 = XMM_ADD(xmm1, xmm0); /* addps */
    XMM_STORE(esi + 0x50, xmm1); /* movaps */
    POP32(esp, esi);
    esp = ebp;
    POP32(esp, ebp);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_00123C00
 * Original: 0x00123C00 - 0x00123C6A (106 bytes, 27 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: standard_frame
 */
void sub_00123C00(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* prologue saves caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00123C00: ;
    PUSH32(esp, ebp);
    ebp = esp;
    g_ebp = ebp; /* publish frame for frameless callees */
    g_seh_ebp = ebp;
    xmm1 = XMM_SCALAR(MEMF(ecx + 0xB4)); /* movss */
    edx = MEM32(ecx + 0xB0);
    eax = MEM32(ebp + 8);
    xmm0 = XMM_MEM(eax); /* movaps */
    XMM_STORE(ecx + 0x40, xmm0); /* movaps */
    xmm0 = XMM_SCALAR(MEMF(ecx + 0xB8)); /* movss */
    MEM32(ecx + 0x50) = edx;
    MEMF(ecx + 0x54) = xmm1.f[0]; /* movss */
    MEMF(ecx + 0x58) = xmm0.f[0]; /* movss */
    xmm0 = XMM_ZERO(); /* xorps self = zero */
    MEMF(ecx + 0x5C) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(ecx + 0xBC)); /* movss */
    xmm1 = XMM_MEM(ecx + 0x50); /* movaps */
    xmm2 = xmm0; /* movaps */
    xmm2 = XMM_SHUFFLE(xmm2, xmm0, 0); /* shufps */
    xmm2 = XMM_MUL(xmm2, xmm1); /* mulps */
    XMM_STORE(ecx + 0x50, xmm2); /* movaps */
    xmm0 = XMM_MEM(ecx + 0x40); /* movaps */
    xmm1 = XMM_MEM(ecx + 0x50); /* movaps */
    xmm1 = XMM_ADD(xmm1, xmm0); /* addps */
    _cf = 0; /* logical op clears CF */
    esp = esp & 0xFFFFFFF0u;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    XMM_STORE(ecx + 0x50, xmm1); /* movaps */
    esp = ebp;
    POP32(esp, ebp);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_00123C70
 * Original: 0x00123C70 - 0x00123CB8 (72 bytes, 20 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123C70(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00123C70: ;
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x18));
    esp = esp - 0x18;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    xmm0 = XMM_ZERO(); /* xorps self = zero */
    eax = MEM32(esp + 0x1C);
    PUSH32(esp, esi);
    esi = ecx;
    MEMF(esp + 4) = xmm0.f[0]; /* movss */
    MEMF(esp + 8) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(0x2262E8)); /* movss */
    PUSH32(esp, eax);
    edx = esp + 8;
    ecx = esp + 0x14;
    MEMF(esp + 0x10) = xmm0.f[0]; /* movss */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123CA5u); RECOMP_ABI_CALL(0x000D5D30u, sub_000D5D30); /* call 0x000D5D30 */

loc_00123CA5: ;
    ecx = esp + 0x10;
    PUSH32(esp, ecx);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123CB1u); RECOMP_ABI_CALL(0x0009D4B0u, sub_0009D4B0); /* call 0x0009D4B0 */

loc_00123CB1: ;
    POP32(esp, esi);
    _fb = (uint32_t)(0x18) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x18)) >> 32) & 1);
    esp = esp + 0x18;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_00123CC0
 * Original: 0x00123CC0 - 0x00123DB7 (247 bytes, 52 insns)
 * Category: game_vtable
 * CC: thiscall, 3 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123CC0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    double _fca = 0.0, _fcb = 0.0;
    (void)_fca; (void)_fcb;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00123CC0: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    PUSH32(esp, esi);
    esi = ecx;
    MEM32(esi) = 0x2370A8;
    MEM32(esi + 4) = eax;
    MEM32(esi + 0xC) = eax;
    MEM8(esi + 0x10) = LO8(eax);
    MEM32(esi + 8) = 4;
    xmm0 = XMM_SCALAR(MEMF(0x278BEC)); /* movss */
    MEMF(esi + 0x14) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(0x278BF0)); /* movss */
    MEMF(esi + 0x18) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(0x278BF4)); /* movss */
    MEMF(esi + 0x1C) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(0x225C28)); /* movss */
    ecx = MEM32(esp + 0xC);
    MEM32(esi + 0x20) = eax;
    MEM32(esi) = 0x237140;
    MEM8(esi + 0x60) = LO8(eax);
    MEM32(esi + 0x70) = 0x237098;
    MEMF(esi + 0x94) = xmm0.f[0]; /* movss */
    MEM32(esi + 0xA0) = eax;
    MEMF(esi + 0x94) = xmm0.f[0]; /* movss */
    MEM32(esi + 0xA0) = eax;
    MEMF(esi + 0x74) = xmm0.f[0]; /* movss */
    xmm0 = XMM_ZERO(); /* xorps self = zero */
    MEM8(esi + 0xC0) = LO8(eax);
    MEM8(esi + 0xC1) = LO8(eax);
    eax = MEM32(esp + 8);
    MEMF(esi + 0xC4) = xmm0.f[0]; /* movss */
    xmm1 = XMM_SCALAR(MEMF(eax + 8)); /* movss */
    xmm2 = XMM_SCALAR(MEMF(eax + 4)); /* movss */
    eax = MEM32(eax);
    MEM32(esi + 0x40) = eax;
    MEMF(esi + 0x44) = xmm2.f[0]; /* movss */
    MEMF(esi + 0x48) = xmm1.f[0]; /* movss */
    MEMF(esi + 0x4C) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x10)); /* movss */
    PUSH32(esp, ecx);
    ecx = esi;
    MEM8(esi + 0x60) = 1;
    MEMF(esi + 0xBC) = xmm0.f[0]; /* movss */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123D95u); RECOMP_ABI_CALL(0x0009D4B0u, sub_0009D4B0); /* call 0x0009D4B0 */

loc_00123D95: ;
    xmm0 = XMM_SCALAR(MEMF(esi + 0xC4)); /* movss */
    _fca = xmm0.f[0]; _fcb = MEMF(0x225C20); /* ucomiss */
    eax = (eax & 0xFFFF00FFu) | ((uint32_t)(((0) ? 0x80u : 0u) | (((_fca == _fcb || (_fca != _fca || _fcb != _fcb))) ? 0x40u : 0u) | (((_fca != _fca || _fcb != _fcb)) ? 0x04u : 0u) | (((_fca < _fcb || (_fca != _fca || _fcb != _fcb))) ? 0x01u : 0u) | 0x02u) << 8); /* lahf (ucomiss) */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x44) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x44 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    eax = esi;
    if ((!RECOMP_PARITY8((_fa) & (_fb)))) goto loc_00123DB3; /* jnp: not parity */

loc_00123DAC: ;
    MEM8(esi + 0xC1) = 1;

loc_00123DB3: ;
    POP32(esp, esi);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa & _fb, 0)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) & (_fb))) ? 0x4u : 0u) | ((TEST_Z(_fa, _fb)) ? 0x40u : 0u) | ((TEST_S(_fas, _fbs)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 16; return; /* ret 12 */

}

/**
 * sub_00123DC0
 * Original: 0x00123DC0 - 0x00123EDB (283 bytes, 102 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123DC0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00123DC0: ;
    PUSH32(esp, ecx);
    PUSH32(esp, edi);
    edi = ecx;
    _fa = (uint32_t)(MEM8(edi + 0xC0)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp MEM8(edi + 0xC0), 1 (8-bit) */
    _cf = (int)(_fa < _fb);
    MEM32(edi) = 0x237140;
    if (CMP_NE(_fa, _fb)) goto loc_00123DE6; /* jne: not equal / not zero */

loc_00123DD3: ;
    ecx = MEM32(0x286888);
    PUSH32(esp, edi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123DDFu); RECOMP_ABI_CALL(0x00134400u, sub_00134400); /* call 0x00134400 */

loc_00123DDF: ;
    MEM8(edi + 0xC0) = 0;

loc_00123DE6: ;
    eax = MEM32(edi + 0x20);
    PUSH32(esp, esi);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123DF0u); RECOMP_ABI_CALL(0x00132020u, sub_00132020); /* call 0x00132020 */

loc_00123DF0: ;
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123DF7u); RECOMP_ABI_CALL(0x000BD830u, sub_000BD830); /* call 0x000BD830 */

loc_00123DF7: ;
    ecx = MEM32(edi + 0x20);
    edx = MEM32(ecx + 0x34);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_00123E21; /* jle: less or equal (signed <=) */

loc_00123E03: ;
    esi = MEM32(ecx + 0x30);

loc_00123E06: ;
    _fa = (uint32_t)(MEM32(esi)) & 0xFFFFFFFFu; _fb = (uint32_t)(1) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(esi), 1 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_00123E15; /* je: equal / zero */

loc_00123E0B: ;
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(8)) >> 32) & 1);
    esi = esi + 8;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_00123E06; /* jl: less (signed <) */

loc_00123E13: ;
    goto loc_00123E21;

loc_00123E15: ;
    PUSH32(esp, 1);
    edx = esp + 0xC;
    PUSH32(esp, edx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123E21u); RECOMP_ABI_CALL(0x000C3430u, sub_000C3430); /* call 0x000C3430 */

loc_00123E21: ;
    ecx = MEM32(edi + 0x20);
    edx = MEM32(ecx + 0x34);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_00123E4B; /* jle: less or equal (signed <=) */

loc_00123E2D: ;
    esi = MEM32(ecx + 0x30);

loc_00123E30: ;
    _fa = (uint32_t)(MEM32(esi)) & 0xFFFFFFFFu; _fb = (uint32_t)(4) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(esi), 4 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_00123E3F; /* je: equal / zero */

loc_00123E35: ;
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(8)) >> 32) & 1);
    esi = esi + 8;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_00123E30; /* jl: less (signed <) */

loc_00123E3D: ;
    goto loc_00123E4B;

loc_00123E3F: ;
    PUSH32(esp, 4);
    eax = esp + 0xC;
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123E4Bu); RECOMP_ABI_CALL(0x000C3430u, sub_000C3430); /* call 0x000C3430 */

loc_00123E4B: ;
    ecx = MEM32(edi + 0x20);
    edx = MEM32(ecx + 0x34);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_00123E7B; /* jle: less or equal (signed <=) */

loc_00123E57: ;
    esi = MEM32(ecx + 0x30);
    /* nop */

loc_00123E60: ;
    _fa = (uint32_t)(MEM32(esi)) & 0xFFFFFFFFu; _fb = (uint32_t)(2) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(esi), 2 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_00123E6F; /* je: equal / zero */

loc_00123E65: ;
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(8)) >> 32) & 1);
    esi = esi + 8;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_00123E60; /* jl: less (signed <) */

loc_00123E6D: ;
    goto loc_00123E7B;

loc_00123E6F: ;
    PUSH32(esp, 2);
    edx = esp + 0xC;
    PUSH32(esp, edx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123E7Bu); RECOMP_ABI_CALL(0x000C3430u, sub_000C3430); /* call 0x000C3430 */

loc_00123E7B: ;
    ecx = MEM32(edi + 0x20);
    edx = MEM32(ecx + 0x34);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_LE(_fas, _fbs)) goto loc_00123EAB; /* jle: less or equal (signed <=) */

loc_00123E87: ;
    esi = MEM32(ecx + 0x30);
    /* nop */

loc_00123E90: ;
    _fa = (uint32_t)(MEM32(esi)) & 0xFFFFFFFFu; _fb = (uint32_t)(3) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(esi), 3 (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_00123E9F; /* je: equal / zero */

loc_00123E95: ;
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esi) + (uint64_t)(8)) >> 32) & 1);
    esi = esi + 8;
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(edx) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, edx (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_L(_fas, _fbs)) goto loc_00123E90; /* jl: less (signed <) */

loc_00123E9D: ;
    goto loc_00123EAB;

loc_00123E9F: ;
    PUSH32(esp, 3);
    eax = esp + 0xC;
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123EABu); RECOMP_ABI_CALL(0x000C3430u, sub_000C3430); /* call 0x000C3430 */

loc_00123EAB: ;
    ecx = MEM32(edi + 0x20);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    POP32(esp, esi);
    if (CMP_EQ(_fa, _fb)) goto loc_00123EC4; /* je: equal / zero */

loc_00123EB3: ;
    MEM16(ecx + 6) = MEM16(ecx + 6) - 1;
    _fa = (uint32_t)(MEM16(ecx + 6)) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fb = (_fa == 0x7FFFu); /* dec result/SF/OF; CF unchanged */
    _fa = (uint32_t)(MEM16(ecx + 6)) & 0xFFFFu; _fb = (uint32_t)(0) & 0xFFFFu;
    _fas = (int32_t)(int16_t)(_fa); _fbs = (int32_t)(int16_t)(_fb); /* cmp MEM16(ecx + 6), 0 (16-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_00123EC4; /* jne: not equal / not zero */

loc_00123EBE: ;
    edx = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 1);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx); PUSH32(esp, 0x00123EC4u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x00123EC2u); } /* indirect call */
    }
    _cf = g_eflags & 1u; /* callee carry */

loc_00123EC4: ;
    MEM32(edi + 0x20) = 0;
    MEM32(edi + 0x70) = 0x237090;
    MEM32(edi) = 0x2370A8;
    POP32(esp, edi);
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00123EE0
 * Original: 0x00123EE0 - 0x00123F70 (144 bytes, 40 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: standard_frame
 */
void sub_00123EE0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* prologue saves caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00123EE0: ;
    PUSH32(esp, ebp);
    ebp = esp;
    g_ebp = ebp; /* publish frame for frameless callees */
    g_seh_ebp = ebp;
    _cf = 0; /* logical op clears CF */
    esp = esp & 0xFFFFFFF0u;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _fb = (uint32_t)(0x30) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x30));
    esp = esp - 0x30;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    eax = ecx;
    ecx = MEM32(eax + 0x20);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00123F6C; /* je: equal / zero */

loc_00123EF2: ;
    xmm1 = XMM_MEM(eax + 0x50); /* movaps */
    xmm2 = XMM_MEM(eax + 0x40); /* movaps */
    SET_LO8(edx, MEM8(eax + 0xC1));
    _fa = (uint32_t)(LO8(edx)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(edx), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    xmm0 = xmm1; /* movaps */
    xmm0 = XMM_MIN(xmm0, xmm2); /* minps */
    xmm1 = XMM_MAX(xmm1, xmm2); /* maxps */
    XMM_STORE(esp + 0x10, xmm0); /* movaps */
    XMM_STORE(esp + 0x20, xmm1); /* movaps */
    if (CMP_EQ(_fa, _fb)) goto loc_00123F62; /* je: equal / zero */

loc_00123F17: ;
    xmm2 = XMM_SCALAR(MEMF(eax + 0xC4)); /* movss */
    MEMF(esp) = xmm2.f[0]; /* movss */
    MEMF(esp + 4) = xmm2.f[0]; /* movss */
    MEMF(esp + 8) = xmm2.f[0]; /* movss */
    xmm2 = XMM_ZERO(); /* xorps self = zero */
    MEMF(esp + 0xC) = xmm2.f[0]; /* movss */
    xmm2 = XMM_MEM(esp); /* movaps */
    xmm1 = XMM_ADD(xmm1, xmm2); /* addps */
    XMM_STORE(esp + 0x20, xmm1); /* movaps */
    xmm1 = XMM_SCALAR(MEMF(0x2262E8)); /* movss */
    xmm3 = xmm1; /* movaps */
    xmm3 = XMM_SHUFFLE(xmm3, xmm1, 0); /* shufps */
    xmm1 = xmm3; /* movaps */
    xmm1 = XMM_MUL(xmm1, xmm2); /* mulps */
    xmm0 = XMM_SUB(xmm0, xmm1); /* subps */
    XMM_STORE(esp + 0x10, xmm0); /* movaps */

loc_00123F62: ;
    eax = esp + 0x10;
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123F6Cu); RECOMP_ABI_CALL(0x000C0270u, sub_000C0270); /* call 0x000C0270 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00123F6C: ;
    esp = ebp;
    POP32(esp, ebp);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00123F70
 * Original: 0x00123F70 - 0x00123F90 (32 bytes, 11 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00123F70(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00123F70: ;
    PUSH32(esp, esi);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123F78u); RECOMP_ABI_CALL(0x00123DC0u, sub_00123DC0); /* call 0x00123DC0 */

loc_00123F78: ;
    _fa = (uint32_t)(MEM8(esp + 8)) & 0xFFu; _fb = (uint32_t)(1) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test MEM8(esp + 8), 1 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (TEST_Z(_fa, _fb)) goto loc_00123F88; /* je: equal / zero */

loc_00123F7F: ;
    PUSH32(esp, esi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123F85u); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */

loc_00123F85: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_00123F88: ;
    eax = esi;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_00123F90
 * Original: 0x00123F90 - 0x001242DC (844 bytes, 187 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: standard_frame
 */
void sub_00123F90(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* prologue saves caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00123F90: ;
    PUSH32(esp, ebp);
    ebp = esp;
    g_ebp = ebp; /* publish frame for frameless callees */
    g_seh_ebp = ebp;
    _cf = 0; /* logical op clears CF */
    esp = esp & 0xFFFFFFF0u;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _fb = (uint32_t)(0x134) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x134));
    esp = esp - 0x134;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    edi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123FA6u); RECOMP_ABI_CALL(0x00123EE0u, sub_00123EE0); /* call 0x00123EE0 */

loc_00123FA6: ;
    xmm1 = XMM_MEM(edi + 0x40); /* movaps */
    xmm0 = XMM_MEM(edi + 0x50); /* movaps */
    ebx = MEM32(edi + 0x20);
    xmm0 = XMM_SUB(xmm0, xmm1); /* subps */
    XMM_STORE(esp + 0x30, xmm0); /* movaps */
    xmm0 = XMM_SCALAR(MEMF(0x237074)); /* movss */
    _fb = (uint32_t)(0x80) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ebx) + (uint64_t)(0x80)) >> 32) & 1);
    ebx = ebx + 0x80;
    _fa = (uint32_t)(ebx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEMF(esp + 0xD0) = xmm0.f[0]; /* movss */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00123FD5u); RECOMP_ABI_CALL(0x00132020u, sub_00132020); /* call 0x00132020 */

loc_00123FD5: ;
    eax = MEM32(eax + 0xCC);
    ecx = MEM32(eax);
    xmm0 = XMM_MEM(esp + 0x30); /* movaps */
    MEM32(esp + 0xB0) = ecx;
    edx = MEM32(eax + 4);
    MEM32(esp + 0xB4) = edx;
    ecx = MEM32(eax + 8);
    MEM32(esp + 0xB8) = ecx;
    edx = MEM32(eax + 0xC);
    ecx = MEM32(edi + 0xC4);
    XMM_STORE(esp + 0xC0, xmm0); /* movaps */
    xmm0 = XMM_MUL(xmm0, xmm0); /* mulps */
    xmm1 = xmm0; /* movaps */
    xmm1 = XMM_SHUFFLE(xmm1, xmm0, 0x55); /* shufps */
    xmm2 = xmm0; /* movaps */
    xmm1.f[0] = xmm1.f[0] + xmm0.f[0]; /* addss */
    xmm2 = XMM_SHUFFLE(xmm2, xmm0, 0xAA); /* shufps */
    xmm0 = xmm2; /* movaps */
    xmm0.f[0] = xmm0.f[0] + xmm1.f[0]; /* addss */
    XMM_STORE(esp + 0x30, xmm0); /* movaps */
    xmm0.f[0] = sqrtf(xmm0.f[0]); /* sqrtss */
    MEMF(esp + 0x30) = xmm0.f[0]; /* movss */
    xmm0 = XMM_MEM(esp + 0x30); /* movaps */
    eax = esp + 0x14;
    MEMF(eax) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x14)); /* movss */
    MEMF(esp + 0xD4) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(0x2262F8)); /* movss */
    PUSH32(esp, ecx);
    ecx = esp + 0x1C;
    MEM32(esp + 0xC0) = edx;
    MEMF(esp + 0xBC) = xmm0.f[0]; /* movss */
    MEMF(esp + 0xD4) = xmm0.f[0]; /* movss */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124080u); RECOMP_ABI_CALL(0x000B8320u, sub_000B8320); /* call 0x000B8320 */

loc_00124080: ;
    xmm1 = XMM_SCALAR(MEMF(0x23708C)); /* movss */
    xmm0 = XMM_ZERO(); /* xorps self = zero */
    XMM_STORE(esp + 0xE0, xmm0); /* movaps */
    XMM_STORE(esp + 0xF0, xmm0); /* movaps */
    XMM_STORE(esp + 0x100, xmm0); /* movaps */
    XMM_STORE(esp + 0x110, xmm0); /* movaps */
    XMM_STORE(esp + 0x120, xmm0); /* movaps */
    xmm0 = XMM_SCALAR(MEMF(0x225C28)); /* movss */
    _cf = 0; /* xor clears CF */
    esi = 0; /* xor self */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    MEMF(esp + 0x100) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x114) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x128) = xmm0.f[0]; /* movss */
    xmm0 = XMM_MEM(edi + 0x40); /* movaps */
    XMM_STORE(esp + 0x130, xmm0); /* movaps */
    xmm0 = XMM_SCALAR(MEMF(0x237078)); /* movss */
    edx = esp + 0x18;
    eax = esp + 0xE0;
    MEMF(esp + 0xEC) = xmm1.f[0]; /* movss */
    MEMF(esp + 0xFC) = xmm1.f[0]; /* movss */
    MEM32(esp + 0x8C) = edx;
    MEM32(esp + 0x94) = eax;
    MEM32(esp + 0x98) = esi;
    MEM32(esp + 0x90) = 0xFFFFFFFFu;
    MEM32(esp + 0x9C) = esi;
    MEM32(esp + 0xA4) = esi;
    MEM32(esp + 0xA0) = esi;
    MEM32(esp + 0xAC) = esi;
    MEM32(esp + 0xA8) = 0xFFFFF800u;
    MEM32(esp + 0x40) = 0x237134;
    MEM32(esp + 0x70) = esi;
    MEMF(esp + 0x5C) = xmm0.f[0]; /* movss */
    MEMF(esp + 0x44) = xmm0.f[0]; /* movss */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012416Du); RECOMP_ABI_CALL(0x00132020u, sub_00132020); /* call 0x00132020 */

loc_0012416D: ;
    ecx = MEM32(eax + 0xC8);
    eax = MEM32(ebx + 4);
    eax--;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    MEM32(esp + 0x2C) = ecx;
    MEM32(esp + 0x14) = eax;
    if ((_fas < 0)) goto loc_001241DE; /* js: sign (negative) */

loc_00124181: ;
    edx = MEM32(ebx);
    esi = MEM32(edx + eax * 4);
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp esi, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_001241D5; /* je: equal / zero */

loc_0012418A: ;
    ecx = MEM32(esi);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_001241D5; /* je: equal / zero */

loc_00124190: ;
    eax = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x14); PUSH32(esp, 0x00124195u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x00124192u); } /* indirect call */
    }

loc_00124195: ;
    ecx = esp + 0x18;
    MEM32(esp + 0x28) = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001241A2u); RECOMP_ABI_CALL(0x00013DB0u, sub_00013DB0); /* call 0x00013DB0 */

loc_001241A2: ;
    edx = MEM32(esp + 0x28);
    PUSH32(esp, 0);
    if (((5) & 31u)) _cf = (int)(((uint32_t)(eax) >> ((32 - (((5) & 31u))) & 31u)) & 1u);
    eax = (uint32_t)(eax) << ((5) & 31u);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    _fb = (uint32_t)(edx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(edx)) >> 32) & 1);
    eax = eax + edx;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    ecx = esp + 0x44;
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, ecx);
    edx = esp + 0xB8;
    PUSH32(esp, edx);
    edx = MEM32(esp + 0x38);
    ecx = esp + 0x98;
    PUSH32(esp, esi);
    PUSH32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + eax * 4 + 0x318C); PUSH32(esp, 0x001241CEu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x001241C7u); } /* indirect call */
    }

loc_001241CE: ;
    eax = MEM32(esp + 0x28);
    _fb = (uint32_t)(0x14) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(0x14)) >> 32) & 1);
    esp = esp + 0x14;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */

loc_001241D5: ;
    eax--;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x7FFFFFFFu); /* dec result/SF/OF; CF unchanged */
    MEM32(esp + 0x14) = eax;
    if ((_fas >= 0)) goto loc_00124181; /* jns: not sign (positive) */

loc_001241DC: ;
    _cf = 0; /* xor clears CF */
    esi = 0; /* xor self */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */

loc_001241DE: ;
    _fa = (uint32_t)(MEM32(esp + 0x70)) & 0xFFFFFFFFu; _fb = (uint32_t)(esi) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(esp + 0x70), esi (32-bit) */
    _cf = (int)(_fa < _fb);
    if (CMP_EQ(_fa, _fb)) goto loc_001242AA; /* je: equal / zero */

loc_001241E8: ;
    SET_LO16(eax, MEM16(esp + 0x7C));
    esi = MEM32(ebp + 8);
    ecx = MEM32(esp + 0x78);
    MEM16(esi + 0x24) = LO16(eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001241FDu); RECOMP_ABI_CALL(0x0012D350u, sub_0012D350); /* call 0x0012D350 */

loc_001241FD: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esi + 0x20) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_001242A8; /* je: equal / zero */

loc_00124208: ;
    xmm0 = XMM_SCALAR(MEMF(esp + 0x5C)); /* movss */
    eax = MEM32(esp + 0x7C);
    ecx = MEM32(esp + 0x78);
    MEMF(esi + 0x18) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x60)); /* movss */
    MEM32(esi + 0x1C) = edi;
    MEMF(esi + 0xC) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x64)); /* movss */
    MEMF(esi + 0x10) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x68)); /* movss */
    MEMF(esi + 0x14) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x50)); /* movss */
    MEMF(esi) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x54)); /* movss */
    MEMF(esi + 4) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x58)); /* movss */
    edx = ZX16(LO16(eax));
    MEMF(esi + 8) = xmm0.f[0]; /* movss */
    MEM16(esi + 0x24) = LO16(eax);
    MEM32(esi + 0x28) = 0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124272u); RECOMP_ABI_CALL(0x0012AC30u, sub_0012AC30); /* call 0x0012AC30 */

loc_00124272: ;
    MEM32(esi + 0x2C) = eax;
    eax = MEM32(esp + 0x1C);
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp HI8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0x40) = 0x2370A0;
    MEM32(esp + 0x18) = 0x230CA0;
    if ((((uint8_t)((uint8_t)(_fa) - (uint8_t)(_fb)) >> 7) == 0)) goto loc_0012429D; /* jns: not sign (positive) */

loc_0012428D: ;
    _cf = 0; /* logical op clears CF */
    MEM8(esp + 0x1D) = MEM8(esp + 0x1D) & ((0x7F) & 0xFFu);
    _fa = (uint32_t)(MEM8(esp + 0x1D)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* and result */
    PUSH32(esp, 0);
    ecx = esp + 0x1C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012429Du); RECOMP_ABI_CALL(0x000B8F60u, sub_000B8F60); /* call 0x000B8F60 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0012429D: ;
    SET_LO8(eax, 1);
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);
    esp = ebp;
    POP32(esp, ebp);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_001242A8: ;
    _cf = 0; /* xor clears CF */
    esi = 0; /* xor self */
    _fa = (uint32_t)(esi) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */

loc_001242AA: ;
    eax = MEM32(esp + 0x1C);
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp HI8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(esp + 0x40) = 0x2370A0;
    MEM32(esp + 0x18) = 0x230CA0;
    if ((((uint8_t)((uint8_t)(_fa) - (uint8_t)(_fb)) >> 7) == 0)) goto loc_001242D1; /* jns: not sign (positive) */

loc_001242C2: ;
    _cf = 0; /* logical op clears CF */
    MEM8(esp + 0x1D) = MEM8(esp + 0x1D) & ((0x7F) & 0xFFu);
    _fa = (uint32_t)(MEM8(esp + 0x1D)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* and result */
    PUSH32(esp, esi);
    ecx = esp + 0x1C;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001242D1u); RECOMP_ABI_CALL(0x000B8F60u, sub_000B8F60); /* call 0x000B8F60 */

loc_001242D1: ;
    POP32(esp, edi);
    POP32(esp, esi);
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, ebx);
    esp = ebp;
    POP32(esp, ebp);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_001242E0
 * Original: 0x001242E0 - 0x00124460 (384 bytes, 107 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: standard_frame
 */
void sub_001242E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* prologue saves caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_001242E0: ;
    PUSH32(esp, ebp);
    ebp = esp;
    g_ebp = ebp; /* publish frame for frameless callees */
    g_seh_ebp = ebp;
    _cf = 0; /* logical op clears CF */
    esp = esp & 0xFFFFFFF0u;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _fb = (uint32_t)(0x14) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x14));
    esp = esp - 0x14;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, ebx);
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 0x20);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, edi);
    if (CMP_EQ(_fa, _fb)) goto loc_00124455; /* je: equal / zero */

loc_001242F9: ;
    ecx = MEM32(eax + 8);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00124455; /* je: equal / zero */

loc_00124304: ;
    SET_LO8(eax, MEM8(esi + 0xC1));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    ecx = esi;
    if (CMP_EQ(_fa, _fb)) goto loc_00124322; /* je: equal / zero */

loc_00124310: ;
    eax = MEM32(ebp + 8);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124319u); RECOMP_ABI_CALL(0x00123F90u, sub_00123F90); /* call 0x00123F90 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00124319: ;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);
    esp = ebp;
    POP32(esp, ebp);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_00124322: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124327u); RECOMP_ABI_CALL(0x00123EE0u, sub_00123EE0); /* call 0x00123EE0 */

loc_00124327: ;
    xmm0 = XMM_SCALAR(MEMF(0x225C28)); /* movss */
    edi = esi + 0x70;
    ecx = esp + 0xF;
    ebx = esi + 0x40;
    PUSH32(esp, ecx);
    MEM32(edi + 0x30) = 0;
    MEMF(edi + 0x24) = xmm0.f[0]; /* movss */
    ecx = ebx;
    MEMF(edi + 4) = xmm0.f[0]; /* movss */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124352u); RECOMP_ABI_CALL(0x000B8B00u, sub_000B8B00); /* call 0x000B8B00 */

loc_00124352: ;
    _fa = (uint32_t)(MEM8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp MEM8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00124373; /* je: equal / zero */

loc_00124357: ;
    edx = esp + 0xF;
    PUSH32(esp, edx);
    ecx = esi + 0x50;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124364u); RECOMP_ABI_CALL(0x000B8B00u, sub_000B8B00); /* call 0x000B8B00 */

loc_00124364: ;
    _fa = (uint32_t)(MEM8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp MEM8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00124373; /* je: equal / zero */

loc_00124369: ;
    ecx = MEM32(esi + 0x20);
    PUSH32(esp, edi);
    PUSH32(esp, ebx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124373u); RECOMP_ABI_CALL(0x000C0350u, sub_000C0350); /* call 0x000C0350 */

loc_00124373: ;
    eax = MEM32(esi + 0xA0);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00124455; /* je: equal / zero */

loc_00124381: ;
    edi = MEM32(ebp + 8);
    MEM32(edi + 0x1C) = esi;
    ecx = MEM32(esi + 0xA0);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124392u); RECOMP_ABI_CALL(0x0012D350u, sub_0012D350); /* call 0x0012D350 */

loc_00124392: ;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    MEM32(edi + 0x20) = eax;
    if (CMP_EQ(_fa, _fb)) goto loc_00124455; /* je: equal / zero */

loc_0012439D: ;
    xmm0 = XMM_SCALAR(MEMF(esi + 0xBC)); /* movss */
    xmm0.f[0] = xmm0.f[0] * MEMF(esi + 0x94); /* mulss */
    MEMF(edi + 0x18) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esi + 0x94)); /* movss */
    xmm1 = XMM_MEM(esi + 0x50); /* movaps */
    xmm3 = XMM_MEM(0x230690); /* movaps */
    xmm0 = XMM_SHUFFLE(xmm0, xmm0, 0); /* shufps */
    xmm2 = xmm0; /* movaps */
    xmm3 = XMM_SUB(xmm3, xmm0); /* subps */
    xmm0 = XMM_SCALAR(MEMF(esi + 0x80)); /* movss */
    xmm2 = XMM_MUL(xmm2, xmm1); /* mulps */
    xmm1 = XMM_MEM(ebx); /* movaps */
    xmm3 = XMM_MUL(xmm3, xmm1); /* mulps */
    xmm1 = XMM_SCALAR(MEMF(esi + 0x84)); /* movss */
    xmm3 = XMM_ADD(xmm3, xmm2); /* addps */
    xmm2 = XMM_SCALAR(MEMF(esi + 0x88)); /* movss */
    MEMF(edi + 0xC) = xmm0.f[0]; /* movss */
    MEMF(edi + 0x10) = xmm1.f[0]; /* movss */
    MEMF(edi + 0x14) = xmm2.f[0]; /* movss */
    XMM_STORE(esp + 0x10, xmm3); /* movaps */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x10)); /* movss */
    MEMF(edi) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x14)); /* movss */
    MEMF(edi + 4) = xmm0.f[0]; /* movss */
    xmm0 = XMM_SCALAR(MEMF(esp + 0x18)); /* movss */
    MEMF(edi + 8) = xmm0.f[0]; /* movss */
    SET_LO16(eax, MEM16(esi + 0x90));
    MEM16(edi + 0x24) = LO16(eax);
    MEM32(edi + 0x28) = 0;
    ecx = MEM32(esi + 0xA0);
    edx = ZX16(LO16(eax));
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124447u); RECOMP_ABI_CALL(0x0012AC30u, sub_0012AC30); /* call 0x0012AC30 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00124447: ;
    MEM32(edi + 0x2C) = eax;
    SET_LO8(eax, 1);
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);
    esp = ebp;
    POP32(esp, ebp);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

loc_00124455: ;
    POP32(esp, edi);
    POP32(esp, esi);
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    POP32(esp, ebx);
    esp = ebp;
    POP32(esp, ebp);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_00124460
 * Original: 0x00124460 - 0x00124526 (198 bytes, 68 insns)
 * CC: cdecl, 2 params, returns int_or_void
 * Frame: standard_frame
 */
void sub_00124460(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* prologue saves caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00124460: ;
    PUSH32(esp, ebp);
    ebp = esp;
    g_ebp = ebp; /* publish frame for frameless callees */
    g_seh_ebp = ebp;
    _cf = 0; /* logical op clears CF */
    esp = esp & 0xFFFFFFF0u;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _fb = (uint32_t)(0x4C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0x4C));
    esp = esp - 0x4C;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, esi);
    esi = ecx;
    ecx = esp + 0x10;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124475u); RECOMP_ABI_CALL(0x000C0820u, sub_000C0820); /* call 0x000C0820 */

loc_00124475: ;
    eax = MEM32(ebp + 0xC);
    xmm0 = XMM_MEM(esi + 0x50); /* movaps */
    xmm1 = XMM_MEM(esi + 0x40); /* movaps */
    ecx = MEM32(ebp + 8);
    PUSH32(esp, 0);
    xmm2 = xmm0; /* movaps */
    PUSH32(esp, eax);
    xmm2 = XMM_MIN(xmm2, xmm1); /* minps */
    xmm0 = XMM_MAX(xmm0, xmm1); /* maxps */
    PUSH32(esp, ecx);
    XMM_STORE(esp + 0x3C, xmm2); /* movaps */
    XMM_STORE(esp + 0x4C, xmm0); /* movaps */
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012449Fu); RECOMP_ABI_CALL(0x00132050u, sub_00132050); /* call 0x00132050 */

loc_0012449F: ;
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001244A6u); RECOMP_ABI_CALL(0x00136330u, sub_00136330); /* call 0x00136330 */

loc_001244A6: ;
    MEM32(esi + 0x64) = eax;
    ecx = MEM32(0x270A80);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 0x2C);
    MEM32(esp + 0x14) = eax;
    edx = MEM32(ecx);
    PUSH32(esp, 0x90);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x10); PUSH32(esp, 0x001244BFu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x001244BCu); } /* indirect call */
    }

loc_001244BF: ;
    ecx = esp + 0x10;
    PUSH32(esp, ecx);
    ecx = eax;
    MEM16(eax + 4) = 0x90;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001244D1u); RECOMP_ABI_CALL(0x000C0660u, sub_000C0660); /* call 0x000C0660 */

loc_001244D1: ;
    edx = MEM32(esi);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 4);
    PUSH32(esp, esi);
    ecx = esi;
    MEM32(esi + 0x20) = eax;
    MEM32(esi + 4) = eax;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x38); PUSH32(esp, 0x001244E1u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x001244DEu); } /* indirect call */
    }

loc_001244E1: ;
    eax = MEM32(esi);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 3);
    PUSH32(esp, 0);
    ecx = esi;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x38); PUSH32(esp, 0x001244ECu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x001244E9u); } /* indirect call */
    }

loc_001244EC: ;
    ecx = MEM32(esi + 0x20);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001244F5u); RECOMP_ABI_CALL(0x00132020u, sub_00132020); /* call 0x00132020 */

loc_001244F5: ;
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001244FCu); RECOMP_ABI_CALL(0x000BD700u, sub_000BD700); /* call 0x000BD700 */

loc_001244FC: ;
    eax = MEM32(esp + 0x24);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if ((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) goto loc_0012451F; /* js: sign (negative) */

loc_00124504: ;
    ecx = MEM32(0x270A80);
    edx = MEM32(ecx);
    _cf = 0; /* logical op clears CF */
    eax = eax & 0x7FFFFFFF;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    PUSH32(esp, 0x12);
    if (((3) & 31u)) _cf = (int)(((uint32_t)(eax) >> ((32 - (((3) & 31u))) & 31u)) & 1u);
    eax = (uint32_t)(eax) << ((3) & 31u);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* shift result */
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, eax);
    eax = MEM32(esp + 0x24);
    PUSH32(esp, eax);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x14); PUSH32(esp, 0x0012451Fu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0012451Cu); } /* indirect call */
    }
    _cf = g_eflags & 1u; /* callee carry */

loc_0012451F: ;
    POP32(esp, esi);
    esp = ebp;
    POP32(esp, ebp);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

}

/**
 * sub_00124530
 * Original: 0x00124530 - 0x00124555 (37 bytes, 14 insns)
 * CC: cdecl, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00124530(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00124530: ;
    eax = MEM32(esp + 8);
    PUSH32(esp, esi);
    PUSH32(esp, eax);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012453Du); RECOMP_ABI_CALL(0x00132050u, sub_00132050); /* call 0x00132050 */

loc_0012453D: ;
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124544u); RECOMP_ABI_CALL(0x00136220u, sub_00136220); /* call 0x00136220 */

loc_00124544: ;
    ecx = MEM32(esp + 8);
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124551u); RECOMP_ABI_CALL(0x00124460u, sub_00124460); /* call 0x00124460 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00124551: ;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

}

/**
 * sub_00124560
 * Original: 0x00124560 - 0x001245C7 (103 bytes, 37 insns)
 * CC: cdecl, 4 params, returns int_or_void
 * Frame: standard_frame
 */
void sub_00124560(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* prologue saves caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00124560: ;
    PUSH32(esp, ebp);
    ebp = esp;
    g_ebp = ebp; /* publish frame for frameless callees */
    g_seh_ebp = ebp;
    _cf = 0; /* logical op clears CF */
    esp = esp & 0xFFFFFFF0u;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _fb = (uint32_t)(0xD0) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0xD0));
    esp = esp - 0xD0;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    eax = MEM32(ebp + 8);
    PUSH32(esp, eax);
    PUSH32(esp, edx);
    PUSH32(esp, ecx);
    ecx = esp + 0xC;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012457Bu); RECOMP_ABI_CALL(0x00123CC0u, sub_00123CC0); /* call 0x00123CC0 */

loc_0012457B: ;
    ecx = MEM32(ebp + 0x10);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124584u); RECOMP_ABI_CALL(0x00132050u, sub_00132050); /* call 0x00132050 */

loc_00124584: ;
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012458Bu); RECOMP_ABI_CALL(0x00136220u, sub_00136220); /* call 0x00136220 */

loc_0012458B: ;
    edx = MEM32(ebp + 0xC);
    PUSH32(esp, eax);
    PUSH32(esp, edx);
    ecx = esp + 8;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124599u); RECOMP_ABI_CALL(0x00124460u, sub_00124460); /* call 0x00124460 */

loc_00124599: ;
    eax = MEM32(ebp + 0x14);
    PUSH32(esp, eax);
    ecx = esp + 4;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001245A6u); RECOMP_ABI_CALL(0x001242E0u, sub_001242E0); /* call 0x001242E0 */

loc_001245A6: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    ecx = esp;
    if (CMP_EQ(_fa, _fb)) goto loc_001245BA; /* je: equal / zero */

loc_001245AD: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001245B2u); RECOMP_ABI_CALL(0x00123DC0u, sub_00123DC0); /* call 0x00123DC0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001245B2: ;
    SET_LO8(eax, 1);
    esp = ebp;
    POP32(esp, ebp);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 20; return; /* ret 16 */

loc_001245BA: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001245BFu); RECOMP_ABI_CALL(0x00123DC0u, sub_00123DC0); /* call 0x00123DC0 */

loc_001245BF: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    esp = ebp;
    POP32(esp, ebp);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 20; return; /* ret 16 */

}

/**
 * sub_001245D0
 * Original: 0x001245D0 - 0x00124633 (99 bytes, 35 insns)
 * CC: cdecl, 3 params, returns int_or_void
 * Frame: standard_frame
 */
void sub_001245D0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* prologue saves caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_001245D0: ;
    PUSH32(esp, ebp);
    ebp = esp;
    g_ebp = ebp; /* publish frame for frameless callees */
    g_seh_ebp = ebp;
    _cf = 0; /* logical op clears CF */
    esp = esp & 0xFFFFFFF0u;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _fb = (uint32_t)(0xD0) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0xD0));
    esp = esp - 0xD0;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, edx);
    PUSH32(esp, ecx);
    ecx = esp + 8;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001245E7u); RECOMP_ABI_CALL(0x00123860u, sub_00123860); /* call 0x00123860 */

loc_001245E7: ;
    eax = MEM32(ebp + 0xC);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001245F0u); RECOMP_ABI_CALL(0x00132050u, sub_00132050); /* call 0x00132050 */

loc_001245F0: ;
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001245F7u); RECOMP_ABI_CALL(0x00136220u, sub_00136220); /* call 0x00136220 */

loc_001245F7: ;
    ecx = MEM32(ebp + 8);
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    ecx = esp + 8;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124605u); RECOMP_ABI_CALL(0x00124460u, sub_00124460); /* call 0x00124460 */

loc_00124605: ;
    edx = MEM32(ebp + 0x10);
    PUSH32(esp, edx);
    ecx = esp + 4;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124612u); RECOMP_ABI_CALL(0x001242E0u, sub_001242E0); /* call 0x001242E0 */

loc_00124612: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    ecx = esp;
    if (CMP_EQ(_fa, _fb)) goto loc_00124626; /* je: equal / zero */

loc_00124619: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012461Eu); RECOMP_ABI_CALL(0x00123DC0u, sub_00123DC0); /* call 0x00123DC0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_0012461E: ;
    SET_LO8(eax, 1);
    esp = ebp;
    POP32(esp, ebp);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 16; return; /* ret 12 */

loc_00124626: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012462Bu); RECOMP_ABI_CALL(0x00123DC0u, sub_00123DC0); /* call 0x00123DC0 */

loc_0012462B: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    esp = ebp;
    POP32(esp, ebp);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 16; return; /* ret 12 */

}

/**
 * sub_00124640
 * Original: 0x00124640 - 0x00124696 (86 bytes, 31 insns)
 * CC: cdecl, 3 params, returns int_or_void
 * Frame: standard_frame
 */
void sub_00124640(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* prologue saves caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_00124640: ;
    PUSH32(esp, ebp);
    ebp = esp;
    g_ebp = ebp; /* publish frame for frameless callees */
    g_seh_ebp = ebp;
    _cf = 0; /* logical op clears CF */
    esp = esp & 0xFFFFFFF0u;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* and result */
    _fb = (uint32_t)(0xD0) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* sub source, before the write */
    _cf = (int)((uint32_t)(esp) < (uint32_t)(0xD0));
    esp = esp - 0xD0;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sub result */
    PUSH32(esp, edx);
    PUSH32(esp, ecx);
    ecx = esp + 8;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124657u); RECOMP_ABI_CALL(0x00123860u, sub_00123860); /* call 0x00123860 */

loc_00124657: ;
    eax = MEM32(ebp + 0xC);
    ecx = MEM32(ebp + 8);
    PUSH32(esp, eax);
    PUSH32(esp, ecx);
    ecx = esp + 8;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124668u); RECOMP_ABI_CALL(0x00124460u, sub_00124460); /* call 0x00124460 */

loc_00124668: ;
    edx = MEM32(ebp + 0x10);
    PUSH32(esp, edx);
    ecx = esp + 4;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124675u); RECOMP_ABI_CALL(0x001242E0u, sub_001242E0); /* call 0x001242E0 */

loc_00124675: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    ecx = esp;
    if (CMP_EQ(_fa, _fb)) goto loc_00124689; /* je: equal / zero */

loc_0012467C: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124681u); RECOMP_ABI_CALL(0x00123DC0u, sub_00123DC0); /* call 0x00123DC0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00124681: ;
    SET_LO8(eax, 1);
    esp = ebp;
    POP32(esp, ebp);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 16; return; /* ret 12 */

loc_00124689: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012468Eu); RECOMP_ABI_CALL(0x00123DC0u, sub_00123DC0); /* call 0x00123DC0 */

loc_0012468E: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    esp = ebp;
    POP32(esp, ebp);
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 16; return; /* ret 12 */

}

/**
 * sub_001246A0
 * Original: 0x001246A0 - 0x001246D3 (51 bytes, 21 insns)
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001246A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001246A0: ;
    PUSH32(esp, ecx);
    PUSH32(esp, esi);
    eax = esp + 7;
    PUSH32(esp, eax);
    esi = ecx;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001246AEu); RECOMP_ABI_CALL(0x000BAF50u, sub_000BAF50); /* call 0x000BAF50 */

loc_001246AE: ;
    _fa = (uint32_t)(MEM8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp MEM8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_001246C1; /* jne: not equal / not zero */

loc_001246B3: ;
    eax = MEM32(esi + 0x44);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_001246C1; /* je: equal / zero */

loc_001246BA: ;
    ecx = esi;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001246C1u); RECOMP_ABI_CALL(0x000BAF70u, sub_000BAF70); /* call 0x000BAF70 */

loc_001246C1: ;
    ecx = MEM32(esi + 0x3C);
    eax = MEM32(esp + 0xC);
    edx = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, eax);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x70); PUSH32(esp, 0x001246CEu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x001246CBu); } /* indirect call */
    }
    _cf = g_eflags & 1u; /* callee carry */

loc_001246CE: ;
    POP32(esp, esi);
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_001246E0
 * Original: 0x001246E0 - 0x00124747 (103 bytes, 43 insns)
 * Category: game_vtable
 * CC: thiscall, 3 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001246E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001246E0: ;
    PUSH32(esp, ebx);
    ebx = MEM32(esp + 0xC);
    PUSH32(esp, ebp);
    ebp = MEM32(esp + 0xC);
    PUSH32(esp, esi);
    esi = ecx;
    ecx = MEM32(esi + 0x18);
    eax = MEM32(ecx + 0x8C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, edi);
    edi = MEM32(esp + 0x1C);
    if (CMP_LE(_fas, _fbs)) goto loc_00124715; /* jle: less or equal (signed <=) */

loc_001246FF: ;
    edx = MEM32(0x286888);
    eax = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, edx);
    edx = MEM32(esi + 0x20);
    PUSH32(esp, edi);
    PUSH32(esp, ebx);
    PUSH32(esp, ebp);
    PUSH32(esp, edx);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x94); PUSH32(esp, 0x00124715u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0012470Fu); } /* indirect call */
    }

loc_00124715: ;
    ecx = MEM32(esi + 0x1C);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00124740; /* je: equal / zero */

loc_0012471C: ;
    edx = MEM32(0x286888);
    eax = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, edx);
    PUSH32(esp, edi);
    PUSH32(esp, ebx);
    PUSH32(esp, ebp);
    PUSH32(esp, 2);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x94); PUSH32(esp, 0x00124730u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0012472Au); } /* indirect call */
    }

loc_00124730: ;
    eax = MEM32(esi + 0x18);
    ecx = MEM32(eax + 4);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_00124740; /* jne: not equal / not zero */

loc_0012473A: ;
    ecx = MEM32(esi + 0x1C);
    MEM32(esi + 0xC) = ecx;

loc_00124740: ;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebp);
    POP32(esp, ebx);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 16; return; /* ret 12 */

}

/**
 * sub_00124750
 * Original: 0x00124750 - 0x001247DF (143 bytes, 59 insns)
 * Category: game_vtable
 * CC: thiscall, 3 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00124750(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00124750: ;
    PUSH32(esp, ebx);
    ebx = MEM32(esp + 8);
    PUSH32(esp, esi);
    esi = ecx;
    ecx = MEM32(esi + 0x18);
    eax = MEM32(ecx + 0x8C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    PUSH32(esp, edi);
    edi = MEM32(esp + 0x14);
    if (CMP_LE(_fas, _fbs)) goto loc_00124784; /* jle: less or equal (signed <=) */

loc_0012476A: ;
    edx = MEM32(0x286888);
    eax = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, edx);
    edx = MEM32(esp + 0x1C);
    PUSH32(esp, edx);
    edx = MEM32(esi + 0x20);
    PUSH32(esp, edi);
    PUSH32(esp, ebx);
    PUSH32(esp, edx);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x98); PUSH32(esp, 0x00124784u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0012477Eu); } /* indirect call */
    }

loc_00124784: ;
    eax = MEM32(esi + 0x1C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_001247D9; /* je: equal / zero */

loc_0012478B: ;
    ecx = MEM32(esi + 0x18);
    PUSH32(esp, ebp);
    ebp = MEM32(eax);
    eax = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x20); PUSH32(esp, 0x00124796u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x00124793u); } /* indirect call */
    }

loc_00124796: ;
    ecx = MEM32(esi + 0x1C);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, eax);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(ebp + 0x18); PUSH32(esp, 0x0012479Du); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0012479Au); } /* indirect call */
    }

loc_0012479D: ;
    ecx = MEM32(esi + 0x18);
    edx = MEM32(esi + 0x1C);
    eax = MEM32(ecx);
    ebp = MEM32(edx);
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x34); PUSH32(esp, 0x001247AAu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x001247A7u); } /* indirect call */
    }

loc_001247AA: ;
    ecx = MEM32(esi + 0x1C);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, eax);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(ebp + 0x2C); PUSH32(esp, 0x001247B1u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x001247AEu); } /* indirect call */
    }

loc_001247B1: ;
    eax = MEM32(0x286888);
    ecx = MEM32(esi + 0x1C);
    edx = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, eax);
    PUSH32(esp, 0);
    PUSH32(esp, edi);
    PUSH32(esp, ebx);
    PUSH32(esp, 2);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x98); PUSH32(esp, 0x001247C8u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x001247C2u); } /* indirect call */
    }

loc_001247C8: ;
    ecx = MEM32(esi + 0x18);
    eax = MEM32(ecx + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    POP32(esp, ebp);
    if (CMP_NE(_fa, _fb)) goto loc_001247D9; /* jne: not equal / not zero */

loc_001247D3: ;
    edx = MEM32(esi + 0x1C);
    MEM32(esi + 0xC) = edx;

loc_001247D9: ;
    POP32(esp, edi);
    POP32(esp, esi);
    POP32(esp, ebx);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 16; return; /* ret 12 */

}

/**
 * sub_001247E0
 * Original: 0x001247E0 - 0x0012481A (58 bytes, 24 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001247E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001247E0: ;
    PUSH32(esp, esi);
    esi = ecx;
    eax = MEM32(esi + 0x18);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_NE(_fa, _fb)) goto loc_00124818; /* jne: not equal / not zero */

loc_001247EA: ;
    PUSH32(esp, 0x98);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001247F4u); RECOMP_ABI_CALL(0x0006B6F0u, sub_0006B6F0); /* call 0x0006B6F0 */

loc_001247F4: ;
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(4)) >> 32) & 1);
    esp = esp + 4;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00124810; /* je: equal / zero */

loc_001247FB: ;
    _cf = 0; /* xor clears CF */
    ecx = 0; /* xor self */
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    SET_LO8(ecx, MEM8(esi + 0x24));
    PUSH32(esp, ecx);
    ecx = eax;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124808u); RECOMP_ABI_CALL(0x00136C40u, sub_00136C40); /* call 0x00136C40 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00124808: ;
    MEM32(esi + 0x18) = eax;
    MEM32(esi + 0xC) = eax;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_00124810: ;
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    MEM32(esi + 0x18) = eax;
    MEM32(esi + 0xC) = eax;

loc_00124818: ;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00124820
 * Original: 0x00124820 - 0x00124869 (73 bytes, 26 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00124820(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00124820: ;
    PUSH32(esp, esi);
    esi = ecx;
    ecx = MEM32(esi + 0x18);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00124852; /* je: equal / zero */

loc_0012482A: ;
    eax = MEM32(ecx + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00124852; /* je: equal / zero */

loc_00124831: ;
    MEM32(esi + 0x14) = 0;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x0012483Du); RECOMP_ABI_CALL(0x00136CD0u, sub_00136CD0); /* call 0x00136CD0 */

loc_0012483D: ;
    ecx = MEM32(esi + 0x18);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0012484B; /* je: equal / zero */

loc_00124844: ;
    eax = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 1);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 8); PUSH32(esp, 0x0012484Bu); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x00124848u); } /* indirect call */
    }

loc_0012484B: ;
    MEM32(esi + 0x18) = 0;

loc_00124852: ;
    ecx = MEM32(esi + 0x1C);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00124867; /* je: equal / zero */

loc_00124859: ;
    edx = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, 1);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 8); PUSH32(esp, 0x00124860u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0012485Du); } /* indirect call */
    }
    _cf = g_eflags & 1u; /* callee carry */

loc_00124860: ;
    MEM32(esi + 0x1C) = 0;

loc_00124867: ;
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00124870
 * Original: 0x00124870 - 0x00124882 (18 bytes, 6 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00124870(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00124870: ;
    ecx = MEM32(ecx + 0x18);
    eax = MEM32(ecx + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0012487F; /* je: equal / zero */

loc_0012487A: ;
    g_seh_ebp = ebp; sub_001325B0(); return; /* tail jmp 0x001325B0 */

loc_0012487F: ;
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_00124890
 * Original: 0x00124890 - 0x001248E7 (87 bytes, 32 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00124890(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    double _fca = 0.0, _fcb = 0.0;
    (void)_fca; (void)_fcb;
    int _cf = 0; /* carry flag */
    #define fp_push(v) do { double _fp_value = (v); \
        g_fp_top = (g_fp_top + 7u) & 7u; \
        g_fp_stack[g_fp_top] = _fp_value; } while (0)
    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)
    #define fp_top() g_fp_stack[g_fp_top]
    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]
    #define fp_st1() fp_st(1)
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00124890: ;
    PUSH32(esp, ecx);
    PUSH32(esp, esi);
    esi = MEM32(ecx + 0x18);
    eax = MEM32(esi + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_001248DE; /* je: equal / zero */

loc_0012489C: ;
    eax = MEM32(esi);
    ecx = esi;
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0xC); PUSH32(esp, 0x001248A3u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x001248A0u); } /* indirect call */
    }

loc_001248A3: ;
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    ecx = MEM32(esi + 0x20);
    if (CMP_EQ(_fa, _fb)) goto loc_001248B1; /* je: equal / zero */

loc_001248AA: ;
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001248AFu); RECOMP_ABI_CALL(0x000BA420u, sub_000BA420); /* call 0x000BA420 */

loc_001248AF: ;
    goto loc_001248B4;

loc_001248B1: ;
    eax = MEM32(ecx + 0x3C);

loc_001248B4: ;
    xmm0 = XMM_SCALAR(MEMF(eax + 0x2C)); /* movss */
    xmm1 = XMM_ZERO(); /* xorps self = zero */
    _fca = xmm0.f[0]; _fcb = xmm1.f[0]; /* ucomiss */
    eax = (eax & 0xFFFF00FFu) | ((uint32_t)(((0) ? 0x80u : 0u) | (((_fca == _fcb || (_fca != _fca || _fcb != _fcb))) ? 0x40u : 0u) | (((_fca != _fca || _fcb != _fcb)) ? 0x04u : 0u) | (((_fca < _fcb || (_fca != _fca || _fcb != _fcb))) ? 0x01u : 0u) | 0x02u) << 8); /* lahf (ucomiss) */
    _fa = (uint32_t)(HI8(eax)) & 0xFFu; _fb = (uint32_t)(0x44) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* test HI8(eax), 0x44 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    if ((!RECOMP_PARITY8((_fa) & (_fb)))) goto loc_001248D1; /* jnp: not parity */

loc_001248C5: ;
    xmm1 = XMM_SCALAR(MEMF(0x225C28)); /* movss */
    xmm1.f[0] = xmm1.f[0] / xmm0.f[0]; /* divss */

loc_001248D1: ;
    MEMF(esp + 4) = xmm1.f[0]; /* movss */
    fp_push(MEMF(esp + 4)); /* fld float */
    POP32(esp, esi);
    POP32(esp, ecx);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa & _fb, 0)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) & (_fb))) ? 0x4u : 0u) | ((TEST_Z(_fa, _fb)) ? 0x40u : 0u) | ((TEST_S(_fas, _fbs)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_001248DE: ;
    fp_push(MEMF(0x225C28)); /* fld float */
    POP32(esp, esi);
    POP32(esp, ecx);
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

    #undef fp_push
    #undef fp_pop
    #undef fp_top
    #undef fp_st
    #undef fp_st1
}

/**
 * sub_001248F0
 * Original: 0x001248F0 - 0x00124906 (22 bytes, 8 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001248F0(void)
{
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */

loc_001248F0: ;
    edx = MEM32(ecx + 0x1C);
    ecx = MEM32(ecx + 0x18);
    _cf = 0; /* xor clears CF */
    eax = 0; /* xor self */
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* xor result */
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    edx = MEM32(ecx + 0x8C);
    SET_LO8(eax, (CMP_NE(_fa, _fb)) ? 1 : 0); /* setne */
    _fb = (uint32_t)(edx) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(edx)) >> 32) & 1);
    eax = eax + edx;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    esp += 4; return; /* ret */

}

/**
 * sub_00124910
 * Original: 0x00124910 - 0x0012492F (31 bytes, 10 insns)
 * Category: game_vtable
 * CC: cdecl, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00124910(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00124910: ;
    ecx = MEM32(ecx + 0x18);
    eax = MEM32(ecx + 4);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_0012492C; /* je: equal / zero */

loc_0012491A: ;
    SET_LO8(eax, MEM8(esp + 4));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fb = (uint32_t)(0) & 0xFFu;
    _fas = (int32_t)(int8_t)(_fa); _fbs = (int32_t)(int8_t)(_fb); /* cmp LO8(eax), 0 (8-bit) */
    _cf = 0; /* nothing borrows from zero */
    SET_LO8(eax, (CMP_EQ(_fa, _fb)) ? 1 : 0); /* sete */
    MEM32(esp + 4) = eax;
    g_seh_ebp = ebp; sub_00132710(); return; /* tail jmp 0x00132710 */

loc_0012492C: ;
    g_eflags = (g_eflags & ~0x8C5u) | ((CMP_B(_fa, _fb)) ? 0x1u : 0u) | ((RECOMP_PARITY8((_fa) - (_fb))) ? 0x4u : 0u) | ((CMP_EQ(_fa, _fb)) ? 0x40u : 0u) | (((((uint32_t)((uint32_t)(_fas) - (uint32_t)(_fbs)) >> 31) != 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)(_fa) ^ (uint32_t)(_fb)) & ((uint32_t)(_fa) ^ (uint32_t)((_fa) - (_fb))))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}

/**
 * sub_00124930
 * Original: 0x00124930 - 0x0012494A (26 bytes, 13 insns)
 * Category: game_vtable
 * CC: thiscall, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00124930(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00124930: ;
    eax = MEM32(ecx + 0x18);
    edx = MEM32(eax + 4);
    _fa = (uint32_t)(edx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp edx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00124947; /* je: equal / zero */

loc_0012493A: ;
    ecx = eax;
    edx = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0xC); PUSH32(esp, 0x00124941u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0012493Eu); } /* indirect call */
    }

loc_00124941: ;
    _cf = (int)((LO8(eax)) != 0);
    SET_LO8(eax, (uint32_t)(0u - (uint32_t)(LO8(eax))));
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* neg result */
    eax = _cf ? 0xFFFFFFFF : 0; /* sbb self (CF extend) */ _fb = 0;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* sbb result */
    eax++;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fb = (_fa == 0x80000000u); /* inc result/SF/OF; CF unchanged */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((_fb != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

loc_00124947: ;
    _cf = 0; /* xor clears CF */
    SET_LO8(eax, 0); /* xor self */
    _fa = (uint32_t)(LO8(eax)) & 0xFFu; _fas = (int32_t)(int8_t)(_fa); /* xor result */
    g_eflags = (g_eflags & ~0x8C5u) | ((0) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | (((0 != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_00124950
 * Original: 0x00124950 - 0x0012497A (42 bytes, 18 insns)
 * Category: game_vtable
 * CC: thiscall, 2 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00124950(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00124950: ;
    eax = MEM32(esp + 8);
    PUSH32(esp, esi);
    PUSH32(esp, edi);
    edi = MEM32(esp + 0xC);
    esi = ecx;
    ecx = MEM32(esi + 0x18);
    PUSH32(esp, eax);
    PUSH32(esp, edi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124966u); RECOMP_ABI_CALL(0x00132F60u, sub_00132F60); /* call 0x00132F60 */

loc_00124966: ;
    ecx = MEM32(esi + 0x1C);
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp ecx, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_00124975; /* je: equal / zero */

loc_0012496D: ;
    PUSH32(esp, 1);
    PUSH32(esp, edi);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x00124975u); RECOMP_ABI_CALL(0x00132F60u, sub_00132F60); /* call 0x00132F60 */
    _cf = g_eflags & 1u; /* callee carry */

loc_00124975: ;
    POP32(esp, edi);
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 12; return; /* ret 8 */

}

/**
 * sub_00124980
 * Original: 0x00124980 - 0x001249A5 (37 bytes, 18 insns)
 * Category: game_vtable
 * CC: thiscall, 1 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_00124980(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_00124980: ;
    PUSH32(esp, esi);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, edi);
    edi = MEM32(esp + 0xC);
    esi = ecx;
    ecx = MEM32(esi + 0x18);
    eax = MEM32(ecx);
    PUSH32(esp, edi);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(eax + 0x1C); PUSH32(esp, 0x00124991u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0012498Eu); } /* indirect call */
    }

loc_00124991: ;
    eax = MEM32(esi + 0x1C);
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp eax, 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_001249A0; /* je: equal / zero */

loc_00124998: ;
    ecx = eax;
    edx = MEM32(ecx);
    { uint32_t _icall_esp = g_esp;
    PUSH32(esp, edi);
    g_ebp = ebp; g_seh_ebp = ebp; { uint32_t _icall_target = MEM32(edx + 0x1C); PUSH32(esp, 0x001249A0u); RECOMP_ICALL_SAFE_AT(_icall_target, _icall_esp, 0x0012499Du); } /* indirect call */
    }
    _cf = g_eflags & 1u; /* callee carry */

loc_001249A0: ;
    POP32(esp, edi);
    POP32(esp, esi);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 8; return; /* ret 4 */

}
