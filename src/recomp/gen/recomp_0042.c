/**
 * dah - Recompiled code chunk 42
 * Functions: 250 (0x001ABB08 - 0x001AC880)
 */

#define RECOMP_GENERATED_CODE
#include "recomp_funcs.h"
#include <math.h>

/**
 * sub_001ABB08
 * Original: 0x001ABB08 - 0x001ABB2F (39 bytes, 9 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABB08(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _flags = 0; /* fallback flag var */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABB08: ;
    _fa = (uint32_t)(MEM32(ebp + -16)) & 0xFFFFFFFFu; _fb = (uint32_t)(0) & 0xFFFFFFFFu;
    _fas = (int32_t)(int32_t)(_fa); _fbs = (int32_t)(int32_t)(_fb); /* cmp MEM32(ebp + -16), 0 (32-bit) */
    _cf = 0; /* nothing borrows from zero */
    if (CMP_EQ(_fa, _fb)) goto loc_001ABB20; /* je: equal / zero */

loc_001ABB12: ;
    eax = MEM32(ebp + -16);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(8)) >> 32) & 1);
    eax = eax + 8;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    MEM32(ebp + -20) = eax;
    goto loc_001ABB27;

loc_001ABB20: ;
    MEM32(ebp + -20) = 0;

loc_001ABB27: ;
    ecx = MEM32(ebp + -20);
    g_seh_ebp = ebp; sub_000AF580(); return; /* tail jmp 0x000AF580 */

}

/**
 * sub_001ABB2F
 * Original: 0x001ABB2F - 0x001ABB39 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABB2F(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABB2F: ;
    eax = 0x241450;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABB40
 * Original: 0x001ABB40 - 0x001ABB48 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABB40(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABB40: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_000B6DE0(); return; /* tail jmp 0x000B6DE0 */

}

/**
 * sub_001ABB48
 * Original: 0x001ABB48 - 0x001ABB53 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABB48(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABB48: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(ecx) + (uint64_t)(8)) >> 32) & 1);
    ecx = ecx + 8;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_seh_ebp = ebp; sub_000AF580(); return; /* tail jmp 0x000AF580 */

}

/**
 * sub_001ABB53
 * Original: 0x001ABB53 - 0x001ABB5D (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABB53(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABB53: ;
    eax = 0x24147C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABB60
 * Original: 0x001ABB60 - 0x001ABB68 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABB60(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABB60: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001ABB68
 * Original: 0x001ABB68 - 0x001ABB72 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABB68(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABB68: ;
    eax = 0x2414A0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABB80
 * Original: 0x001ABB80 - 0x001ABB88 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABB80(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABB80: ;
    ecx = ebp + -72;
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001ABB88
 * Original: 0x001ABB88 - 0x001ABB90 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABB88(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABB88: ;
    ecx = ebp + -36;
    g_seh_ebp = ebp; sub_000C9510(); return; /* tail jmp 0x000C9510 */

}

/**
 * sub_001ABB90
 * Original: 0x001ABB90 - 0x001ABB98 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABB90(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABB90: ;
    ecx = ebp + -60;
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001ABB98
 * Original: 0x001ABB98 - 0x001ABBA2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABB98(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABB98: ;
    eax = 0x2414D4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABBB0
 * Original: 0x001ABBB0 - 0x001ABBBB (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABBB0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABBB0: ;
    ecx = ebp + -612;
    g_seh_ebp = ebp; sub_000C94E0(); return; /* tail jmp 0x000C94E0 */

}

/**
 * sub_001ABBBB
 * Original: 0x001ABBBB - 0x001ABBC5 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABBBB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABBBB: ;
    eax = 0x2414F8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABBD0
 * Original: 0x001ABBD0 - 0x001ABBD8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABBD0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABBD0: ;
    ecx = ebp + -128;
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001ABBD8
 * Original: 0x001ABBD8 - 0x001ABBE3 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABBD8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABBD8: ;
    ecx = ebp + -284;
    g_seh_ebp = ebp; sub_000C9510(); return; /* tail jmp 0x000C9510 */

}

/**
 * sub_001ABBE3
 * Original: 0x001ABBE3 - 0x001ABBED (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABBE3(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABBE3: ;
    eax = 0x241524;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABBF0
 * Original: 0x001ABBF0 - 0x001ABBFB (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABBF0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABBF0: ;
    ecx = ebp + -432;
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001ABBFB
 * Original: 0x001ABBFB - 0x001ABC06 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABBFB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABBFB: ;
    ecx = ebp + -448;
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001ABC06
 * Original: 0x001ABC06 - 0x001ABC11 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABC06(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABC06: ;
    ecx = ebp + -464;
    g_seh_ebp = ebp; sub_000C13F0(); return; /* tail jmp 0x000C13F0 */

}

/**
 * sub_001ABC11
 * Original: 0x001ABC11 - 0x001ABC1C (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABC11(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABC11: ;
    ecx = ebp + -476;
    g_seh_ebp = ebp; sub_000C94E0(); return; /* tail jmp 0x000C94E0 */

}

/**
 * sub_001ABC1C
 * Original: 0x001ABC1C - 0x001ABC26 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABC1C(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABC1C: ;
    eax = 0x241560;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABC30
 * Original: 0x001ABC30 - 0x001ABC41 (17 bytes, 7 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABC30(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABC30: ;
    eax = MEM32(ebp + 4);
    PUSH32(esp, eax);
    ecx = MEM32(ebp + -16);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ABC3Du); RECOMP_ABI_CALL(0x00029B30u, sub_00029B30); /* call 0x00029B30 */

loc_001ABC3D: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ABC41
 * Original: 0x001ABC41 - 0x001ABC4B (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABC41(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABC41: ;
    eax = 0x241584;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABC50
 * Original: 0x001ABC50 - 0x001ABC58 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABC50(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABC50: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001ABC58
 * Original: 0x001ABC58 - 0x001ABC66 (14 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABC58(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABC58: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x4D90) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x4D90;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_0018FFB0(); return; /* tail jmp 0x0018FFB0 */

}

/**
 * sub_001ABC66
 * Original: 0x001ABC66 - 0x001ABC74 (14 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABC66(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABC66: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x4D9C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x4D9C;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_001442D0(); return; /* tail jmp 0x001442D0 */

}

/**
 * sub_001ABC74
 * Original: 0x001ABC74 - 0x001ABC7E (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABC74(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABC74: ;
    eax = 0x2415B8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABC80
 * Original: 0x001ABC80 - 0x001ABC88 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABC80(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABC80: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001ABC88
 * Original: 0x001ABC88 - 0x001ABC92 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABC88(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABC88: ;
    eax = 0x2415DC;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABCA0
 * Original: 0x001ABCA0 - 0x001ABCA8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABCA0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABCA0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00146040(); return; /* tail jmp 0x00146040 */

}

/**
 * sub_001ABCA8
 * Original: 0x001ABCA8 - 0x001ABCB2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABCA8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABCA8: ;
    eax = 0x241600;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABCC0
 * Original: 0x001ABCC0 - 0x001ABCC8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABCC0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABCC0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001ABCC8
 * Original: 0x001ABCC8 - 0x001ABCD2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABCC8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABCC8: ;
    eax = 0x241624;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABCE0
 * Original: 0x001ABCE0 - 0x001ABCE8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABCE0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABCE0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00187350(); return; /* tail jmp 0x00187350 */

}

/**
 * sub_001ABCE8
 * Original: 0x001ABCE8 - 0x001ABCF2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABCE8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABCE8: ;
    eax = 0x241648;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABD00
 * Original: 0x001ABD00 - 0x001ABD08 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABD00(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABD00: ;
    ecx = MEM32(ebp + -52);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001ABD08
 * Original: 0x001ABD08 - 0x001ABD13 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABD08(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABD08: ;
    ecx = MEM32(ebp + -52);
    _fb = (uint32_t)(0x40) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x40;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001ABD13
 * Original: 0x001ABD13 - 0x001ABD29 (22 bytes, 8 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABD13(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABD13: ;
    PUSH32(esp, 0xBB260);
    PUSH32(esp, 3);
    PUSH32(esp, 0xC);
    eax = MEM32(ebp + -52);
    _fb = (uint32_t)(0x4C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0x4C)) >> 32) & 1);
    eax = eax + 0x4C;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ABD28u); RECOMP_ABI_CALL(0x001A4376u, M_YGXPAXIHP6EX0_Z_Z); /* call 0x001A4376 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001ABD28: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ABD29
 * Original: 0x001ABD29 - 0x001ABD33 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABD29(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABD29: ;
    eax = 0x24167C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABD40
 * Original: 0x001ABD40 - 0x001ABD48 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABD40(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABD40: ;
    ecx = ebp + -80;
    g_seh_ebp = ebp; sub_001461C0(); return; /* tail jmp 0x001461C0 */

}

/**
 * sub_001ABD48
 * Original: 0x001ABD48 - 0x001ABD52 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABD48(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABD48: ;
    eax = 0x2416A0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABD60
 * Original: 0x001ABD60 - 0x001ABD68 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABD60(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABD60: ;
    ecx = ebp + -36;
    g_seh_ebp = ebp; sub_001461C0(); return; /* tail jmp 0x001461C0 */

}

/**
 * sub_001ABD68
 * Original: 0x001ABD68 - 0x001ABD72 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABD68(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABD68: ;
    eax = 0x2416C4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABD80
 * Original: 0x001ABD80 - 0x001ABD88 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABD80(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABD80: ;
    ecx = ebp + -32;
    g_seh_ebp = ebp; sub_001461C0(); return; /* tail jmp 0x001461C0 */

}

/**
 * sub_001ABD88
 * Original: 0x001ABD88 - 0x001ABD92 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABD88(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABD88: ;
    eax = 0x2416E8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABDA0
 * Original: 0x001ABDA0 - 0x001ABDA8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABDA0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABDA0: ;
    ecx = ebp + -32;
    g_seh_ebp = ebp; sub_001462F0(); return; /* tail jmp 0x001462F0 */

}

/**
 * sub_001ABDA8
 * Original: 0x001ABDA8 - 0x001ABDB0 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABDA8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABDA8: ;
    ecx = ebp + -72;
    g_seh_ebp = ebp; sub_001461C0(); return; /* tail jmp 0x001461C0 */

}

/**
 * sub_001ABDB0
 * Original: 0x001ABDB0 - 0x001ABDB8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABDB0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABDB0: ;
    ecx = ebp + -52;
    g_seh_ebp = ebp; sub_000BCC40(); return; /* tail jmp 0x000BCC40 */

}

/**
 * sub_001ABDB8
 * Original: 0x001ABDB8 - 0x001ABDC2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABDB8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABDB8: ;
    eax = 0x24171C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABDD0
 * Original: 0x001ABDD0 - 0x001ABDD8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABDD0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABDD0: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00146420(); return; /* tail jmp 0x00146420 */

}

/**
 * sub_001ABDD8
 * Original: 0x001ABDD8 - 0x001ABDE3 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABDD8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABDD8: ;
    ecx = ebp + -156;
    g_seh_ebp = ebp; sub_001461C0(); return; /* tail jmp 0x001461C0 */

}

/**
 * sub_001ABDE3
 * Original: 0x001ABDE3 - 0x001ABDED (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABDE3(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABDE3: ;
    eax = 0x241748;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABDF0
 * Original: 0x001ABDF0 - 0x001ABDF8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABDF0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABDF0: ;
    ecx = ebp + -100;
    g_seh_ebp = ebp; sub_00146420(); return; /* tail jmp 0x00146420 */

}

/**
 * sub_001ABDF8
 * Original: 0x001ABDF8 - 0x001ABE02 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABDF8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABDF8: ;
    eax = 0x24176C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABE10
 * Original: 0x001ABE10 - 0x001ABE1B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABE10(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABE10: ;
    eax = MEM32(ebp + 0xC);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ABE19u); RECOMP_ABI_CALL(0x00144510u, sub_00144510); /* call 0x00144510 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001ABE19: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ABE1B
 * Original: 0x001ABE1B - 0x001ABE25 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABE1B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABE1B: ;
    eax = 0x241790;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABE30
 * Original: 0x001ABE30 - 0x001ABE38 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABE30(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABE30: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001ABE38
 * Original: 0x001ABE38 - 0x001ABE43 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABE38(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABE38: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x40) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x40;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001ABE43
 * Original: 0x001ABE43 - 0x001ABE59 (22 bytes, 8 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABE43(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABE43: ;
    PUSH32(esp, 0xBB260);
    PUSH32(esp, 3);
    PUSH32(esp, 0xC);
    eax = MEM32(ebp + -16);
    _fb = (uint32_t)(0x4C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(eax) + (uint64_t)(0x4C)) >> 32) & 1);
    eax = eax + 0x4C;
    _fa = (uint32_t)(eax) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ABE58u); RECOMP_ABI_CALL(0x001A4376u, M_YGXPAXIHP6EX0_Z_Z); /* call 0x001A4376 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001ABE58: ;
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ABE59
 * Original: 0x001ABE59 - 0x001ABE63 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABE59(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABE59: ;
    eax = 0x2417C4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABE70
 * Original: 0x001ABE70 - 0x001ABE78 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABE70(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABE70: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_001461C0(); return; /* tail jmp 0x001461C0 */

}

/**
 * sub_001ABE78
 * Original: 0x001ABE78 - 0x001ABE82 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABE78(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABE78: ;
    eax = 0x2417E8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABE90
 * Original: 0x001ABE90 - 0x001ABE98 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABE90(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABE90: ;
    ecx = ebp + -92;
    g_seh_ebp = ebp; sub_001461C0(); return; /* tail jmp 0x001461C0 */

}

/**
 * sub_001ABE98
 * Original: 0x001ABE98 - 0x001ABEA0 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABE98(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABE98: ;
    ecx = ebp + -32;
    g_seh_ebp = ebp; sub_00146120(); return; /* tail jmp 0x00146120 */

}

/**
 * sub_001ABEA0
 * Original: 0x001ABEA0 - 0x001ABEA8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABEA0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABEA0: ;
    ecx = ebp + -52;
    g_seh_ebp = ebp; sub_00146120(); return; /* tail jmp 0x00146120 */

}

/**
 * sub_001ABEA8
 * Original: 0x001ABEA8 - 0x001ABEB0 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABEA8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABEA8: ;
    ecx = ebp + -72;
    g_seh_ebp = ebp; sub_00146120(); return; /* tail jmp 0x00146120 */

}

/**
 * sub_001ABEB0
 * Original: 0x001ABEB0 - 0x001ABEB8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABEB0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABEB0: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00146120(); return; /* tail jmp 0x00146120 */

}

/**
 * sub_001ABEB8
 * Original: 0x001ABEB8 - 0x001ABEC2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABEB8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABEB8: ;
    eax = 0x24182C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABED0
 * Original: 0x001ABED0 - 0x001ABED8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABED0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABED0: ;
    ecx = ebp + -40;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001ABED8
 * Original: 0x001ABED8 - 0x001ABEE2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABED8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABED8: ;
    eax = 0x241850;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABEF0
 * Original: 0x001ABEF0 - 0x001ABEF8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABEF0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABEF0: ;
    ecx = ebp + -40;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001ABEF8
 * Original: 0x001ABEF8 - 0x001ABF02 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABEF8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABEF8: ;
    eax = 0x241874;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABF10
 * Original: 0x001ABF10 - 0x001ABF18 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABF10(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABF10: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001ABF18
 * Original: 0x001ABF18 - 0x001ABF20 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABF18(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABF18: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001ABF20
 * Original: 0x001ABF20 - 0x001ABF2A (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABF20(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABF20: ;
    eax = 0x241930;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABF30
 * Original: 0x001ABF30 - 0x001ABF38 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABF30(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABF30: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001ABF38
 * Original: 0x001ABF38 - 0x001ABF42 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABF38(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABF38: ;
    eax = 0x241898;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABF50
 * Original: 0x001ABF50 - 0x001ABF58 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABF50(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABF50: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_0014A940(); return; /* tail jmp 0x0014A940 */

}

/**
 * sub_001ABF58
 * Original: 0x001ABF58 - 0x001ABF62 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABF58(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABF58: ;
    eax = 0x2418BC;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABF70
 * Original: 0x001ABF70 - 0x001ABF7B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABF70(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABF70: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ABF79u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001ABF79: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ABF7B
 * Original: 0x001ABF7B - 0x001ABF85 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABF7B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABF7B: ;
    eax = 0x2418E0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABF90
 * Original: 0x001ABF90 - 0x001ABF9B (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABF90(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABF90: ;
    ecx = ebp + -368;
    g_seh_ebp = ebp; sub_0014AAB0(); return; /* tail jmp 0x0014AAB0 */

}

/**
 * sub_001ABF9B
 * Original: 0x001ABF9B - 0x001ABFA5 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABF9B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABF9B: ;
    eax = 0x241904;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABFB0
 * Original: 0x001ABFB0 - 0x001ABFB8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABFB0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABFB0: ;
    ecx = ebp + -40;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001ABFB8
 * Original: 0x001ABFB8 - 0x001ABFC2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABFB8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABFB8: ;
    eax = 0x241954;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABFD0
 * Original: 0x001ABFD0 - 0x001ABFD8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABFD0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABFD0: ;
    ecx = ebp + -40;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001ABFD8
 * Original: 0x001ABFD8 - 0x001ABFE2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABFD8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABFD8: ;
    eax = 0x241978;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ABFF0
 * Original: 0x001ABFF0 - 0x001ABFF8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABFF0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABFF0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_001A6A20(); return; /* tail jmp 0x001A6A20 */

}

/**
 * sub_001ABFF8
 * Original: 0x001ABFF8 - 0x001AC002 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ABFF8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ABFF8: ;
    eax = 0x24199C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC010
 * Original: 0x001AC010 - 0x001AC01B (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC010(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC010: ;
    ecx = ebp + -456;
    g_seh_ebp = ebp; sub_0014B900(); return; /* tail jmp 0x0014B900 */

}

/**
 * sub_001AC01B
 * Original: 0x001AC01B - 0x001AC025 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC01B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC01B: ;
    eax = 0x2419E4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC030
 * Original: 0x001AC030 - 0x001AC038 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC030(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC030: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC038
 * Original: 0x001AC038 - 0x001AC040 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC038(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC038: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC040
 * Original: 0x001AC040 - 0x001AC04A (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC040(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC040: ;
    eax = 0x241A10;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC050
 * Original: 0x001AC050 - 0x001AC05B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC050(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC050: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AC059u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AC059: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AC05B
 * Original: 0x001AC05B - 0x001AC065 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC05B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC05B: ;
    eax = 0x2419C0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC070
 * Original: 0x001AC070 - 0x001AC078 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC070(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC070: ;
    ecx = ebp + -40;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001AC078
 * Original: 0x001AC078 - 0x001AC082 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC078(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC078: ;
    eax = 0x241A34;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC090
 * Original: 0x001AC090 - 0x001AC098 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC090(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC090: ;
    ecx = ebp + -40;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC098
 * Original: 0x001AC098 - 0x001AC0A2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC098(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC098: ;
    eax = 0x241A58;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC0B0
 * Original: 0x001AC0B0 - 0x001AC0B8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC0B0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC0B0: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC0B8
 * Original: 0x001AC0B8 - 0x001AC0C0 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC0B8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC0B8: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC0C0
 * Original: 0x001AC0C0 - 0x001AC0CA (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC0C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC0C0: ;
    eax = 0x241ACC;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC0D0
 * Original: 0x001AC0D0 - 0x001AC0D8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC0D0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC0D0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_0014C780(); return; /* tail jmp 0x0014C780 */

}

/**
 * sub_001AC0D8
 * Original: 0x001AC0D8 - 0x001AC0E2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC0D8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC0D8: ;
    eax = 0x241AA0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC0F0
 * Original: 0x001AC0F0 - 0x001AC0FB (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC0F0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC0F0: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AC0F9u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AC0F9: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AC0FB
 * Original: 0x001AC0FB - 0x001AC105 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC0FB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC0FB: ;
    eax = 0x241A7C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC110
 * Original: 0x001AC110 - 0x001AC11B (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC110(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC110: ;
    ecx = ebp + -544;
    g_seh_ebp = ebp; sub_0014CB20(); return; /* tail jmp 0x0014CB20 */

}

/**
 * sub_001AC11B
 * Original: 0x001AC11B - 0x001AC126 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC11B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC11B: ;
    ecx = ebp + -708;
    g_seh_ebp = ebp; sub_0014C910(); return; /* tail jmp 0x0014C910 */

}

/**
 * sub_001AC126
 * Original: 0x001AC126 - 0x001AC130 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC126(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC126: ;
    eax = 0x241AF8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC130
 * Original: 0x001AC130 - 0x001AC138 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC130(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC130: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC138
 * Original: 0x001AC138 - 0x001AC142 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC138(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC138: ;
    eax = 0x241B1C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC150
 * Original: 0x001AC150 - 0x001AC158 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC150(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC150: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC158
 * Original: 0x001AC158 - 0x001AC163 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC158(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC158: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0xC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0xC;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001AC163
 * Original: 0x001AC163 - 0x001AC16D (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC163(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC163: ;
    eax = 0x241B48;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC170
 * Original: 0x001AC170 - 0x001AC178 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC170(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC170: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC178
 * Original: 0x001AC178 - 0x001AC182 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC178(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC178: ;
    eax = 0x241B6C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC190
 * Original: 0x001AC190 - 0x001AC198 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC190(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC190: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC198
 * Original: 0x001AC198 - 0x001AC1A0 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC198(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC198: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC1A0
 * Original: 0x001AC1A0 - 0x001AC1AA (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC1A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC1A0: ;
    eax = 0x241BBC;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC1B0
 * Original: 0x001AC1B0 - 0x001AC1BB (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC1B0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC1B0: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AC1B9u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AC1B9: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AC1BB
 * Original: 0x001AC1BB - 0x001AC1C5 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC1BB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC1BB: ;
    eax = 0x241B90;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC1D0
 * Original: 0x001AC1D0 - 0x001AC1DB (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC1D0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC1D0: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AC1D9u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AC1D9: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AC1DB
 * Original: 0x001AC1DB - 0x001AC1E3 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC1DB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC1DB: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC1E3
 * Original: 0x001AC1E3 - 0x001AC1ED (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC1E3(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC1E3: ;
    eax = 0x241BE8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC1F0
 * Original: 0x001AC1F0 - 0x001AC1F8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC1F0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC1F0: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001AC1F8
 * Original: 0x001AC1F8 - 0x001AC202 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC1F8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC1F8: ;
    eax = 0x241C0C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC210
 * Original: 0x001AC210 - 0x001AC218 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC210(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC210: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC218
 * Original: 0x001AC218 - 0x001AC222 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC218(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC218: ;
    eax = 0x241C30;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC230
 * Original: 0x001AC230 - 0x001AC238 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC230(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC230: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC238
 * Original: 0x001AC238 - 0x001AC240 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC238(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC238: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC240
 * Original: 0x001AC240 - 0x001AC24A (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC240(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC240: ;
    eax = 0x241C5C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC250
 * Original: 0x001AC250 - 0x001AC25B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC250(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC250: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AC259u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AC259: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AC25B
 * Original: 0x001AC25B - 0x001AC263 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC25B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC25B: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC263
 * Original: 0x001AC263 - 0x001AC26D (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC263(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC263: ;
    eax = 0x241C88;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC270
 * Original: 0x001AC270 - 0x001AC278 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC270(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC270: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001AC278
 * Original: 0x001AC278 - 0x001AC282 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC278(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC278: ;
    eax = 0x241CAC;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC290
 * Original: 0x001AC290 - 0x001AC298 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC290(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC290: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC298
 * Original: 0x001AC298 - 0x001AC2A2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC298(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC298: ;
    eax = 0x241CD0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC2B0
 * Original: 0x001AC2B0 - 0x001AC2B8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC2B0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC2B0: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC2B8
 * Original: 0x001AC2B8 - 0x001AC2C0 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC2B8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC2B8: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC2C0
 * Original: 0x001AC2C0 - 0x001AC2CA (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC2C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC2C0: ;
    eax = 0x241CFC;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC2D0
 * Original: 0x001AC2D0 - 0x001AC2D8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC2D0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC2D0: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001AC2D8
 * Original: 0x001AC2D8 - 0x001AC2E2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC2D8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC2D8: ;
    eax = 0x241D20;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC2F0
 * Original: 0x001AC2F0 - 0x001AC2F8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC2F0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC2F0: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC2F8
 * Original: 0x001AC2F8 - 0x001AC302 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC2F8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC2F8: ;
    eax = 0x241D44;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC310
 * Original: 0x001AC310 - 0x001AC318 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC310(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC310: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC318
 * Original: 0x001AC318 - 0x001AC320 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC318(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC318: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC320
 * Original: 0x001AC320 - 0x001AC32A (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC320(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC320: ;
    eax = 0x241D70;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC330
 * Original: 0x001AC330 - 0x001AC33B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC330(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC330: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AC339u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AC339: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AC33B
 * Original: 0x001AC33B - 0x001AC343 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC33B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC33B: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC343
 * Original: 0x001AC343 - 0x001AC34D (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC343(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC343: ;
    eax = 0x241D9C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC350
 * Original: 0x001AC350 - 0x001AC358 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC350(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC350: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001AC358
 * Original: 0x001AC358 - 0x001AC362 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC358(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC358: ;
    eax = 0x241DC0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC370
 * Original: 0x001AC370 - 0x001AC378 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC370(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC370: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC378
 * Original: 0x001AC378 - 0x001AC382 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC378(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC378: ;
    eax = 0x241DE4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC390
 * Original: 0x001AC390 - 0x001AC398 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC390(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC390: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC398
 * Original: 0x001AC398 - 0x001AC3A0 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC398(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC398: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC3A0
 * Original: 0x001AC3A0 - 0x001AC3AA (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC3A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC3A0: ;
    eax = 0x241E10;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC3B0
 * Original: 0x001AC3B0 - 0x001AC3B8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC3B0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC3B0: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001AC3B8
 * Original: 0x001AC3B8 - 0x001AC3C2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC3B8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC3B8: ;
    eax = 0x241E34;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC3D0
 * Original: 0x001AC3D0 - 0x001AC3D8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC3D0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC3D0: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC3D8
 * Original: 0x001AC3D8 - 0x001AC3E2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC3D8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC3D8: ;
    eax = 0x241E58;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC3F0
 * Original: 0x001AC3F0 - 0x001AC3F8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC3F0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC3F0: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC3F8
 * Original: 0x001AC3F8 - 0x001AC400 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC3F8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC3F8: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC400
 * Original: 0x001AC400 - 0x001AC40A (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC400(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC400: ;
    eax = 0x241E84;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC410
 * Original: 0x001AC410 - 0x001AC41B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC410(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC410: ;
    eax = MEM32(ebp + 4);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AC419u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AC419: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AC41B
 * Original: 0x001AC41B - 0x001AC423 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC41B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC41B: ;
    ecx = MEM32(ebp + 4);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC423
 * Original: 0x001AC423 - 0x001AC42D (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC423(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC423: ;
    eax = 0x241EB0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC430
 * Original: 0x001AC430 - 0x001AC438 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC430(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC430: ;
    ecx = MEM32(ebp + -84);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC438
 * Original: 0x001AC438 - 0x001AC442 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC438(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC438: ;
    eax = 0x241ED4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC450
 * Original: 0x001AC450 - 0x001AC45B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC450(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC450: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AC459u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AC459: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AC45B
 * Original: 0x001AC45B - 0x001AC465 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC45B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC45B: ;
    eax = 0x241EF8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC470
 * Original: 0x001AC470 - 0x001AC478 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC470(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC470: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_000C13F0(); return; /* tail jmp 0x000C13F0 */

}

/**
 * sub_001AC478
 * Original: 0x001AC478 - 0x001AC480 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC478(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC478: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC480
 * Original: 0x001AC480 - 0x001AC48A (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC480(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC480: ;
    eax = 0x241F24;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC490
 * Original: 0x001AC490 - 0x001AC498 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC490(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC490: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_000C13F0(); return; /* tail jmp 0x000C13F0 */

}

/**
 * sub_001AC498
 * Original: 0x001AC498 - 0x001AC4A2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC498(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC498: ;
    eax = 0x241F48;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC4B0
 * Original: 0x001AC4B0 - 0x001AC4B8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC4B0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC4B0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC4B8
 * Original: 0x001AC4B8 - 0x001AC4C3 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC4B8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC4B8: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x14) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x14;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_0014A7D0(); return; /* tail jmp 0x0014A7D0 */

}

/**
 * sub_001AC4C3
 * Original: 0x001AC4C3 - 0x001AC4CD (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC4C3(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC4C3: ;
    eax = 0x241F74;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC4D0
 * Original: 0x001AC4D0 - 0x001AC4D8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC4D0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC4D0: ;
    ecx = MEM32(ebp + -48);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC4D8
 * Original: 0x001AC4D8 - 0x001AC4E3 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC4D8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC4D8: ;
    ecx = MEM32(ebp + -48);
    _fb = (uint32_t)(0x14) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x14;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_0014A7D0(); return; /* tail jmp 0x0014A7D0 */

}

/**
 * sub_001AC4E3
 * Original: 0x001AC4E3 - 0x001AC4EE (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC4E3(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC4E3: ;
    ecx = MEM32(ebp + -48);
    _fb = (uint32_t)(0x24) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x24;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_0018FFB0(); return; /* tail jmp 0x0018FFB0 */

}

/**
 * sub_001AC4EE
 * Original: 0x001AC4EE - 0x001AC4F8 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC4EE(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC4EE: ;
    eax = 0x241FA8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC500
 * Original: 0x001AC500 - 0x001AC508 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC500(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC500: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC508
 * Original: 0x001AC508 - 0x001AC510 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC508(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC508: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC510
 * Original: 0x001AC510 - 0x001AC51A (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC510(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC510: ;
    eax = 0x241FF8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC520
 * Original: 0x001AC520 - 0x001AC52B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC520(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC520: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AC529u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AC529: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AC52B
 * Original: 0x001AC52B - 0x001AC535 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC52B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC52B: ;
    eax = 0x241FCC;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC540
 * Original: 0x001AC540 - 0x001AC548 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC540(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC540: ;
    ecx = ebp + -96;
    g_seh_ebp = ebp; sub_0015B1D0(); return; /* tail jmp 0x0015B1D0 */

}

/**
 * sub_001AC548
 * Original: 0x001AC548 - 0x001AC552 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC548(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC548: ;
    eax = 0x24201C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC560
 * Original: 0x001AC560 - 0x001AC568 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC560(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC560: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC568
 * Original: 0x001AC568 - 0x001AC570 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC568(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC568: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC570
 * Original: 0x001AC570 - 0x001AC57A (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC570(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC570: ;
    eax = 0x242104;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC580
 * Original: 0x001AC580 - 0x001AC588 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC580(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC580: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC588
 * Original: 0x001AC588 - 0x001AC592 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC588(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC588: ;
    eax = 0x242088;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC5A0
 * Original: 0x001AC5A0 - 0x001AC5A8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC5A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC5A0: ;
    ecx = MEM32(ebp + -28);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC5A8
 * Original: 0x001AC5A8 - 0x001AC5B3 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC5A8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC5A8: ;
    ecx = MEM32(ebp + -28);
    _fb = (uint32_t)(0xC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0xC;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_00146040(); return; /* tail jmp 0x00146040 */

}

/**
 * sub_001AC5B3
 * Original: 0x001AC5B3 - 0x001AC5BD (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC5B3(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC5B3: ;
    eax = 0x2420B4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC5C0
 * Original: 0x001AC5C0 - 0x001AC5CB (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC5C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC5C0: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AC5C9u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AC5C9: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AC5CB
 * Original: 0x001AC5CB - 0x001AC5D5 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC5CB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC5CB: ;
    eax = 0x2420D8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC5E0
 * Original: 0x001AC5E0 - 0x001AC5E8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC5E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC5E0: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001AC5E8
 * Original: 0x001AC5E8 - 0x001AC5F2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC5E8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC5E8: ;
    eax = 0x242040;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC600
 * Original: 0x001AC600 - 0x001AC608 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC600(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC600: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC608
 * Original: 0x001AC608 - 0x001AC612 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC608(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC608: ;
    eax = 0x242064;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC620
 * Original: 0x001AC620 - 0x001AC628 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC620(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC620: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC628
 * Original: 0x001AC628 - 0x001AC630 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC628(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC628: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC630
 * Original: 0x001AC630 - 0x001AC63A (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC630(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC630: ;
    eax = 0x2421EC;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC640
 * Original: 0x001AC640 - 0x001AC648 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC640(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC640: ;
    ecx = MEM32(ebp + -40);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC648
 * Original: 0x001AC648 - 0x001AC653 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC648(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC648: ;
    ecx = MEM32(ebp + -40);
    _fb = (uint32_t)(0xC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0xC;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001AC653
 * Original: 0x001AC653 - 0x001AC65D (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC653(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC653: ;
    eax = 0x242178;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC660
 * Original: 0x001AC660 - 0x001AC668 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC660(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC660: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC668
 * Original: 0x001AC668 - 0x001AC672 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC668(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC668: ;
    eax = 0x24219C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC680
 * Original: 0x001AC680 - 0x001AC688 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC680(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC680: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001AC688
 * Original: 0x001AC688 - 0x001AC692 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC688(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC688: ;
    eax = 0x242128;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC6A0
 * Original: 0x001AC6A0 - 0x001AC6A8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC6A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC6A0: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC6A8
 * Original: 0x001AC6A8 - 0x001AC6B2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC6A8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC6A8: ;
    eax = 0x24214C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC6C0
 * Original: 0x001AC6C0 - 0x001AC6CB (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC6C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC6C0: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AC6C9u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AC6C9: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AC6CB
 * Original: 0x001AC6CB - 0x001AC6D5 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC6CB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC6CB: ;
    eax = 0x2421C0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC6E0
 * Original: 0x001AC6E0 - 0x001AC6E8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC6E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC6E0: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC6E8
 * Original: 0x001AC6E8 - 0x001AC6F0 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC6E8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC6E8: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC6F0
 * Original: 0x001AC6F0 - 0x001AC6FA (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC6F0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC6F0: ;
    eax = 0x242260;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC700
 * Original: 0x001AC700 - 0x001AC708 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC700(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC700: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001AC708
 * Original: 0x001AC708 - 0x001AC712 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC708(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC708: ;
    eax = 0x242210;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC720
 * Original: 0x001AC720 - 0x001AC728 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC720(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC720: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC728
 * Original: 0x001AC728 - 0x001AC732 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC728(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC728: ;
    eax = 0x242234;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC740
 * Original: 0x001AC740 - 0x001AC74E (14 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC740(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC740: ;
    eax = MEM32(ebp + -132);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AC74Cu); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AC74C: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AC74E
 * Original: 0x001AC74E - 0x001AC759 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC74E(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC74E: ;
    ecx = MEM32(ebp + -132);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC759
 * Original: 0x001AC759 - 0x001AC763 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC759(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC759: ;
    eax = 0x24228C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC770
 * Original: 0x001AC770 - 0x001AC77B (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC770(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC770: ;
    ecx = MEM32(ebp + -296);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC77B
 * Original: 0x001AC77B - 0x001AC789 (14 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC77B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC77B: ;
    ecx = MEM32(ebp + -296);
    _fb = (uint32_t)(0xC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0xC;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_0018FFB0(); return; /* tail jmp 0x0018FFB0 */

}

/**
 * sub_001AC789
 * Original: 0x001AC789 - 0x001AC793 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC789(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC789: ;
    eax = 0x2422B8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC7A0
 * Original: 0x001AC7A0 - 0x001AC7A8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC7A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC7A0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC7A8
 * Original: 0x001AC7A8 - 0x001AC7B2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC7A8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC7A8: ;
    eax = 0x2422DC;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC7C0
 * Original: 0x001AC7C0 - 0x001AC7C8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC7C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC7C0: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001AC7C8
 * Original: 0x001AC7C8 - 0x001AC7D2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC7C8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC7C8: ;
    eax = 0x242300;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC7E0
 * Original: 0x001AC7E0 - 0x001AC7E8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC7E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC7E0: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC7E8
 * Original: 0x001AC7E8 - 0x001AC7F2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC7E8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC7E8: ;
    eax = 0x242324;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC800
 * Original: 0x001AC800 - 0x001AC80B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC800(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC800: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AC809u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AC809: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AC80B
 * Original: 0x001AC80B - 0x001AC815 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC80B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC80B: ;
    eax = 0x242348;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC820
 * Original: 0x001AC820 - 0x001AC828 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC820(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC820: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC828
 * Original: 0x001AC828 - 0x001AC830 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC828(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC828: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC830
 * Original: 0x001AC830 - 0x001AC83A (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC830(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC830: ;
    eax = 0x242374;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC840
 * Original: 0x001AC840 - 0x001AC848 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC840(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC840: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC848
 * Original: 0x001AC848 - 0x001AC850 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC848(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC848: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC850
 * Original: 0x001AC850 - 0x001AC85A (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC850(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC850: ;
    eax = 0x2423E8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC860
 * Original: 0x001AC860 - 0x001AC868 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC860(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC860: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001AC868
 * Original: 0x001AC868 - 0x001AC872 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC868(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC868: ;
    eax = 0x242398;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC880
 * Original: 0x001AC880 - 0x001AC888 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC880(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC880: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}
