/**
 * dah - Recompiled code chunk 43
 * Functions: 250 (0x001AC888 - 0x001AD5F8)
 */

#define RECOMP_GENERATED_CODE
#include "recomp_funcs.h"
#include <math.h>

/**
 * sub_001AC888
 * Original: 0x001AC888 - 0x001AC892 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC888(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC888: ;
    eax = 0x2423BC;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC8A0
 * Original: 0x001AC8A0 - 0x001AC8AB (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC8A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC8A0: ;
    eax = MEM32(ebp + 4);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AC8A9u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AC8A9: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AC8AB
 * Original: 0x001AC8AB - 0x001AC8B6 (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC8AB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC8AB: ;
    eax = MEM32(ebp + 4);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AC8B4u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AC8B4: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AC8B6
 * Original: 0x001AC8B6 - 0x001AC8C0 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC8B6(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC8B6: ;
    eax = 0x242414;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC8C0
 * Original: 0x001AC8C0 - 0x001AC8C8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC8C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC8C0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_0014A7D0(); return; /* tail jmp 0x0014A7D0 */

}

/**
 * sub_001AC8C8
 * Original: 0x001AC8C8 - 0x001AC8D2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC8C8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC8C8: ;
    eax = 0x242438;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC8E0
 * Original: 0x001AC8E0 - 0x001AC8EB (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC8E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC8E0: ;
    ecx = ebp + -608;
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001AC8EB
 * Original: 0x001AC8EB - 0x001AC8F6 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC8EB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC8EB: ;
    ecx = ebp + -948;
    g_seh_ebp = ebp; sub_0015F650(); return; /* tail jmp 0x0015F650 */

}

/**
 * sub_001AC8F6
 * Original: 0x001AC8F6 - 0x001AC900 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC8F6(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC8F6: ;
    eax = 0x242464;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC900
 * Original: 0x001AC900 - 0x001AC90B (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC900(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC900: ;
    ecx = ebp + -544;
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001AC90B
 * Original: 0x001AC90B - 0x001AC916 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC90B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC90B: ;
    ecx = ebp + -884;
    g_seh_ebp = ebp; sub_0015F650(); return; /* tail jmp 0x0015F650 */

}

/**
 * sub_001AC916
 * Original: 0x001AC916 - 0x001AC920 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC916(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC916: ;
    eax = 0x242490;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC920
 * Original: 0x001AC920 - 0x001AC92B (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC920(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC920: ;
    ecx = ebp + -800;
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001AC92B
 * Original: 0x001AC92B - 0x001AC935 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC92B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC92B: ;
    eax = 0x2424B4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC940
 * Original: 0x001AC940 - 0x001AC94B (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC940(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC940: ;
    ecx = ebp + -600;
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001AC94B
 * Original: 0x001AC94B - 0x001AC955 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC94B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC94B: ;
    eax = 0x2424D8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC960
 * Original: 0x001AC960 - 0x001AC968 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC960(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC960: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001AC968
 * Original: 0x001AC968 - 0x001AC972 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC968(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC968: ;
    eax = 0x2424FC;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC980
 * Original: 0x001AC980 - 0x001AC988 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC980(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC980: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC988
 * Original: 0x001AC988 - 0x001AC992 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC988(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC988: ;
    eax = 0x242520;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC9A0
 * Original: 0x001AC9A0 - 0x001AC9A8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC9A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC9A0: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC9A8
 * Original: 0x001AC9A8 - 0x001AC9B0 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC9A8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC9A8: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001AC9B0
 * Original: 0x001AC9B0 - 0x001AC9BA (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC9B0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC9B0: ;
    eax = 0x24254C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC9C0
 * Original: 0x001AC9C0 - 0x001AC9CB (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC9C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC9C0: ;
    ecx = ebp + -152;
    g_seh_ebp = ebp; sub_000C13F0(); return; /* tail jmp 0x000C13F0 */

}

/**
 * sub_001AC9CB
 * Original: 0x001AC9CB - 0x001AC9D6 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC9CB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC9CB: ;
    ecx = ebp + -152;
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC9D6
 * Original: 0x001AC9D6 - 0x001AC9E0 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC9D6(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC9D6: ;
    eax = 0x2425A4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AC9E0
 * Original: 0x001AC9E0 - 0x001AC9EB (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC9E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC9E0: ;
    ecx = ebp + -148;
    g_seh_ebp = ebp; sub_000C13F0(); return; /* tail jmp 0x000C13F0 */

}

/**
 * sub_001AC9EB
 * Original: 0x001AC9EB - 0x001AC9F6 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC9EB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC9EB: ;
    ecx = ebp + -148;
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AC9F6
 * Original: 0x001AC9F6 - 0x001ACA00 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AC9F6(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AC9F6: ;
    eax = 0x242578;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACA00
 * Original: 0x001ACA00 - 0x001ACA0B (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACA00(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACA00: ;
    ecx = MEM32(ebp + -152);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001ACA0B
 * Original: 0x001ACA0B - 0x001ACA19 (14 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACA0B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACA0B: ;
    ecx = MEM32(ebp + -152);
    _fb = (uint32_t)(0xC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0xC;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_0018FFB0(); return; /* tail jmp 0x0018FFB0 */

}

/**
 * sub_001ACA19
 * Original: 0x001ACA19 - 0x001ACA24 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACA19(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACA19: ;
    ecx = ebp + -148;
    g_seh_ebp = ebp; sub_000C13F0(); return; /* tail jmp 0x000C13F0 */

}

/**
 * sub_001ACA24
 * Original: 0x001ACA24 - 0x001ACA2F (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACA24(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACA24: ;
    ecx = ebp + -148;
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001ACA2F
 * Original: 0x001ACA2F - 0x001ACA39 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACA2F(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACA2F: ;
    eax = 0x242628;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACA40
 * Original: 0x001ACA40 - 0x001ACA48 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACA40(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACA40: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001ACA48
 * Original: 0x001ACA48 - 0x001ACA52 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACA48(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACA48: ;
    eax = 0x24264C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACA60
 * Original: 0x001ACA60 - 0x001ACA68 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACA60(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACA60: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001ACA68
 * Original: 0x001ACA68 - 0x001ACA72 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACA68(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACA68: ;
    eax = 0x2425C8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACA80
 * Original: 0x001ACA80 - 0x001ACA88 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACA80(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACA80: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001ACA88
 * Original: 0x001ACA88 - 0x001ACA92 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACA88(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACA88: ;
    eax = 0x2425EC;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACAA0
 * Original: 0x001ACAA0 - 0x001ACAAB (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACAA0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACAA0: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ACAA9u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001ACAA9: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ACAAB
 * Original: 0x001ACAAB - 0x001ACAB5 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACAAB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACAAB: ;
    eax = 0x242670;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACAC0
 * Original: 0x001ACAC0 - 0x001ACAC8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACAC0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACAC0: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001ACAC8
 * Original: 0x001ACAC8 - 0x001ACAD0 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACAC8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACAC8: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001ACAD0
 * Original: 0x001ACAD0 - 0x001ACADA (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACAD0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACAD0: ;
    eax = 0x24269C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACAE0
 * Original: 0x001ACAE0 - 0x001ACAE8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACAE0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACAE0: ;
    ecx = MEM32(ebp + -32);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001ACAE8
 * Original: 0x001ACAE8 - 0x001ACAF2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACAE8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACAE8: ;
    eax = 0x2426C0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACB00
 * Original: 0x001ACB00 - 0x001ACB0B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACB00(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACB00: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ACB09u); RECOMP_ABI_CALL(0x0014D7A0u, sub_0014D7A0); /* call 0x0014D7A0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001ACB09: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ACB0B
 * Original: 0x001ACB0B - 0x001ACB15 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACB0B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACB0B: ;
    eax = 0x2426E4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACB20
 * Original: 0x001ACB20 - 0x001ACB28 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACB20(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACB20: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001ACB28
 * Original: 0x001ACB28 - 0x001ACB32 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACB28(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACB28: ;
    eax = 0x242708;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACB40
 * Original: 0x001ACB40 - 0x001ACB48 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACB40(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACB40: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001ACB48
 * Original: 0x001ACB48 - 0x001ACB52 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACB48(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACB48: ;
    eax = 0x24272C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACB60
 * Original: 0x001ACB60 - 0x001ACB68 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACB60(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACB60: ;
    ecx = ebp + -40;
    g_seh_ebp = ebp; sub_00137CB0(); return; /* tail jmp 0x00137CB0 */

}

/**
 * sub_001ACB68
 * Original: 0x001ACB68 - 0x001ACB72 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACB68(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACB68: ;
    eax = 0x242750;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACB80
 * Original: 0x001ACB80 - 0x001ACB88 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACB80(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACB80: ;
    ecx = ebp + -40;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001ACB88
 * Original: 0x001ACB88 - 0x001ACB92 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACB88(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACB88: ;
    eax = 0x242774;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACBA0
 * Original: 0x001ACBA0 - 0x001ACBA8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACBA0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACBA0: ;
    ecx = ebp + -112;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001ACBA8
 * Original: 0x001ACBA8 - 0x001ACBB0 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACBA8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACBA8: ;
    ecx = ebp + -64;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001ACBB0
 * Original: 0x001ACBB0 - 0x001ACBBA (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACBB0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACBB0: ;
    eax = 0x2427A0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACBC0
 * Original: 0x001ACBC0 - 0x001ACBCB (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACBC0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACBC0: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ACBC9u); RECOMP_ABI_CALL(0x000BB5C0u, sub_000BB5C0); /* call 0x000BB5C0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001ACBC9: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ACBCB
 * Original: 0x001ACBCB - 0x001ACBD5 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACBCB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACBCB: ;
    eax = 0x2427C4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACBE0
 * Original: 0x001ACBE0 - 0x001ACBF1 (17 bytes, 7 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACBE0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACBE0: ;
    eax = MEM32(ebp + 4);
    PUSH32(esp, eax);
    ecx = MEM32(ebp + -16);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ACBEDu); RECOMP_ABI_CALL(0x00029B30u, sub_00029B30); /* call 0x00029B30 */

loc_001ACBED: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ACBF1
 * Original: 0x001ACBF1 - 0x001ACBFB (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACBF1(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACBF1: ;
    eax = 0x2427E8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACC00
 * Original: 0x001ACC00 - 0x001ACC0B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACC00(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACC00: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ACC09u); RECOMP_ABI_CALL(0x000BB5C0u, sub_000BB5C0); /* call 0x000BB5C0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001ACC09: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ACC0B
 * Original: 0x001ACC0B - 0x001ACC15 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACC0B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACC0B: ;
    eax = 0x24280C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACC20
 * Original: 0x001ACC20 - 0x001ACC31 (17 bytes, 7 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACC20(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACC20: ;
    eax = MEM32(ebp + 4);
    PUSH32(esp, eax);
    ecx = MEM32(ebp + -16);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ACC2Du); RECOMP_ABI_CALL(0x00029B30u, sub_00029B30); /* call 0x00029B30 */

loc_001ACC2D: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ACC31
 * Original: 0x001ACC31 - 0x001ACC3B (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACC31(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACC31: ;
    eax = 0x242830;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACC40
 * Original: 0x001ACC40 - 0x001ACC48 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACC40(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACC40: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_000C13F0(); return; /* tail jmp 0x000C13F0 */

}

/**
 * sub_001ACC48
 * Original: 0x001ACC48 - 0x001ACC52 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACC48(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACC48: ;
    eax = 0x242854;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACC60
 * Original: 0x001ACC60 - 0x001ACC68 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACC60(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACC60: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00163EC0(); return; /* tail jmp 0x00163EC0 */

}

/**
 * sub_001ACC68
 * Original: 0x001ACC68 - 0x001ACC72 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACC68(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACC68: ;
    eax = 0x242878;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACC80
 * Original: 0x001ACC80 - 0x001ACC88 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACC80(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACC80: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_001388C0(); return; /* tail jmp 0x001388C0 */

}

/**
 * sub_001ACC88
 * Original: 0x001ACC88 - 0x001ACC93 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACC88(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACC88: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x28) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x28;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_001A6A20(); return; /* tail jmp 0x001A6A20 */

}

/**
 * sub_001ACC93
 * Original: 0x001ACC93 - 0x001ACC9D (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACC93(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACC93: ;
    eax = 0x2428A4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACCA0
 * Original: 0x001ACCA0 - 0x001ACCA8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACCA0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACCA0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_001388C0(); return; /* tail jmp 0x001388C0 */

}

/**
 * sub_001ACCA8
 * Original: 0x001ACCA8 - 0x001ACCB3 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACCA8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACCA8: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0xC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0xC;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_0018FFB0(); return; /* tail jmp 0x0018FFB0 */

}

/**
 * sub_001ACCB3
 * Original: 0x001ACCB3 - 0x001ACCBD (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACCB3(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACCB3: ;
    eax = 0x2428D0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACCC0
 * Original: 0x001ACCC0 - 0x001ACCC8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACCC0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACCC0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_001388C0(); return; /* tail jmp 0x001388C0 */

}

/**
 * sub_001ACCC8
 * Original: 0x001ACCC8 - 0x001ACCD3 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACCC8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACCC8: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0xC) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0xC;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_0018FFB0(); return; /* tail jmp 0x0018FFB0 */

}

/**
 * sub_001ACCD3
 * Original: 0x001ACCD3 - 0x001ACCDB (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACCD3(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACCD3: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001ACCDB
 * Original: 0x001ACCDB - 0x001ACCE5 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACCDB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACCDB: ;
    eax = 0x242904;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACCF0
 * Original: 0x001ACCF0 - 0x001ACCF8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACCF0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACCF0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_000C13F0(); return; /* tail jmp 0x000C13F0 */

}

/**
 * sub_001ACCF8
 * Original: 0x001ACCF8 - 0x001ACD02 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACCF8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACCF8: ;
    eax = 0x242928;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACD10
 * Original: 0x001ACD10 - 0x001ACD24 (20 bytes, 8 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACD10(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACD10: ;
    ebx = MEM32(ebp + -16);
    eax = MEM32(ebx + 8);
    PUSH32(esp, eax);
    ecx = MEM32(ebp + -20);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ACD20u); RECOMP_ABI_CALL(0x00029B30u, sub_00029B30); /* call 0x00029B30 */

loc_001ACD20: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ACD24
 * Original: 0x001ACD24 - 0x001ACD2E (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACD24(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACD24: ;
    eax = 0x24294C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACD30
 * Original: 0x001ACD30 - 0x001ACD3B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACD30(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACD30: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ACD39u); RECOMP_ABI_CALL(0x00166090u, sub_00166090); /* call 0x00166090 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001ACD39: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ACD3B
 * Original: 0x001ACD3B - 0x001ACD45 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACD3B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACD3B: ;
    eax = 0x242970;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACD50
 * Original: 0x001ACD50 - 0x001ACD61 (17 bytes, 7 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACD50(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACD50: ;
    eax = MEM32(ebp + 4);
    PUSH32(esp, eax);
    ecx = MEM32(ebp + -16);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ACD5Du); RECOMP_ABI_CALL(0x00029B30u, sub_00029B30); /* call 0x00029B30 */

loc_001ACD5D: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ACD61
 * Original: 0x001ACD61 - 0x001ACD6B (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACD61(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACD61: ;
    eax = 0x242994;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACD70
 * Original: 0x001ACD70 - 0x001ACD7B (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACD70(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACD70: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x24) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x24;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001ACD7B
 * Original: 0x001ACD7B - 0x001ACD86 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACD7B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACD7B: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x30) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x30;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001ACD86
 * Original: 0x001ACD86 - 0x001ACD91 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACD86(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACD86: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x3C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x3C;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001ACD91
 * Original: 0x001ACD91 - 0x001ACD9C (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACD91(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACD91: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x48) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x48;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001ACD9C
 * Original: 0x001ACD9C - 0x001ACDA7 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACD9C(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACD9C: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x54) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x54;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_00187350(); return; /* tail jmp 0x00187350 */

}

/**
 * sub_001ACDA7
 * Original: 0x001ACDA7 - 0x001ACDB2 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACDA7(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACDA7: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x60) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x60;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001ACDB2
 * Original: 0x001ACDB2 - 0x001ACDBD (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACDB2(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACDB2: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x6C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x6C;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001ACDBD
 * Original: 0x001ACDBD - 0x001ACDC8 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACDBD(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACDBD: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x78) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x78;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001ACDC8
 * Original: 0x001ACDC8 - 0x001ACDD6 (14 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACDC8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACDC8: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x84) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x84;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001ACDD6
 * Original: 0x001ACDD6 - 0x001ACDE4 (14 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACDD6(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACDD6: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x90) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x90;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001ACDE4
 * Original: 0x001ACDE4 - 0x001ACDF2 (14 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACDE4(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACDE4: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x9C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x9C;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001ACDF2
 * Original: 0x001ACDF2 - 0x001ACDFC (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACDF2(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACDF2: ;
    eax = 0x242A08;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACE00
 * Original: 0x001ACE00 - 0x001ACE0B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACE00(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACE00: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ACE09u); RECOMP_ABI_CALL(0x000BB5C0u, sub_000BB5C0); /* call 0x000BB5C0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001ACE09: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ACE0B
 * Original: 0x001ACE0B - 0x001ACE15 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACE0B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACE0B: ;
    eax = 0x242A2C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACE20
 * Original: 0x001ACE20 - 0x001ACE31 (17 bytes, 7 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACE20(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACE20: ;
    eax = MEM32(ebp + 4);
    PUSH32(esp, eax);
    ecx = MEM32(ebp + -16);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ACE2Du); RECOMP_ABI_CALL(0x00029B30u, sub_00029B30); /* call 0x00029B30 */

loc_001ACE2D: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ACE31
 * Original: 0x001ACE31 - 0x001ACE3B (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACE31(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACE31: ;
    eax = 0x242A50;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACE40
 * Original: 0x001ACE40 - 0x001ACE4B (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACE40(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACE40: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 4;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001ACE4B
 * Original: 0x001ACE4B - 0x001ACE55 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACE4B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACE4B: ;
    eax = 0x242A74;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACE60
 * Original: 0x001ACE60 - 0x001ACE6B (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACE60(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACE60: ;
    ecx = ebp + -272;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001ACE6B
 * Original: 0x001ACE6B - 0x001ACE76 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACE6B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACE6B: ;
    ecx = ebp + -160;
    g_seh_ebp = ebp; sub_00137CA0(); return; /* tail jmp 0x00137CA0 */

}

/**
 * sub_001ACE76
 * Original: 0x001ACE76 - 0x001ACE80 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACE76(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACE76: ;
    eax = 0x242AA0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACE80
 * Original: 0x001ACE80 - 0x001ACE8B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACE80(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACE80: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ACE89u); RECOMP_ABI_CALL(0x000BB5C0u, sub_000BB5C0); /* call 0x000BB5C0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001ACE89: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ACE8B
 * Original: 0x001ACE8B - 0x001ACE95 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACE8B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACE8B: ;
    eax = 0x242AC4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACEA0
 * Original: 0x001ACEA0 - 0x001ACEB1 (17 bytes, 7 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACEA0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACEA0: ;
    eax = MEM32(ebp + 4);
    PUSH32(esp, eax);
    ecx = MEM32(ebp + -16);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ACEADu); RECOMP_ABI_CALL(0x00029B30u, sub_00029B30); /* call 0x00029B30 */

loc_001ACEAD: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ACEB1
 * Original: 0x001ACEB1 - 0x001ACEBB (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACEB1(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACEB1: ;
    eax = 0x242AE8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACEC0
 * Original: 0x001ACEC0 - 0x001ACECB (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACEC0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACEC0: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ACEC9u); RECOMP_ABI_CALL(0x001707B0u, sub_001707B0); /* call 0x001707B0 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001ACEC9: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ACECB
 * Original: 0x001ACECB - 0x001ACED5 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACECB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACECB: ;
    eax = 0x242B0C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACEE0
 * Original: 0x001ACEE0 - 0x001ACEF4 (20 bytes, 8 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACEE0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACEE0: ;
    ebx = MEM32(ebp + -16);
    eax = MEM32(ebx + 8);
    PUSH32(esp, eax);
    ecx = MEM32(ebp + -20);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001ACEF0u); RECOMP_ABI_CALL(0x00029B30u, sub_00029B30); /* call 0x00029B30 */

loc_001ACEF0: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001ACEF4
 * Original: 0x001ACEF4 - 0x001ACEFE (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACEF4(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACEF4: ;
    eax = 0x242B30;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACF00
 * Original: 0x001ACF00 - 0x001ACF0B (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACF00(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACF00: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 8;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001ACF0B
 * Original: 0x001ACF0B - 0x001ACF19 (14 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACF0B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACF0B: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x1B0) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x1B0;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_0018D570(); return; /* tail jmp 0x0018D570 */

}

/**
 * sub_001ACF19
 * Original: 0x001ACF19 - 0x001ACF23 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACF19(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACF19: ;
    eax = 0x242B5C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACF30
 * Original: 0x001ACF30 - 0x001ACF3B (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACF30(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACF30: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 8;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001ACF3B
 * Original: 0x001ACF3B - 0x001ACF49 (14 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACF3B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACF3B: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x1B0) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x1B0;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_0018D570(); return; /* tail jmp 0x0018D570 */

}

/**
 * sub_001ACF49
 * Original: 0x001ACF49 - 0x001ACF57 (14 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACF49(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACF49: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x2100) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x2100;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000C6B30(); return; /* tail jmp 0x000C6B30 */

}

/**
 * sub_001ACF57
 * Original: 0x001ACF57 - 0x001ACF61 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACF57(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACF57: ;
    eax = 0x242B90;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACF70
 * Original: 0x001ACF70 - 0x001ACF7B (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACF70(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACF70: ;
    ecx = ebp + -10240;
    g_seh_ebp = ebp; sub_001710A0(); return; /* tail jmp 0x001710A0 */

}

/**
 * sub_001ACF7B
 * Original: 0x001ACF7B - 0x001ACF86 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACF7B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACF7B: ;
    ecx = ebp + -11136;
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001ACF86
 * Original: 0x001ACF86 - 0x001ACF91 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACF86(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACF86: ;
    ecx = ebp + -12032;
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001ACF91
 * Original: 0x001ACF91 - 0x001ACF9B (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACF91(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACF91: ;
    eax = 0x242BC4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACFA0
 * Original: 0x001ACFA0 - 0x001ACFA8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACFA0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACFA0: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001ACFA8
 * Original: 0x001ACFA8 - 0x001ACFB2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACFA8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACFA8: ;
    eax = 0x242BE8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACFC0
 * Original: 0x001ACFC0 - 0x001ACFCB (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACFC0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACFC0: ;
    ecx = ebp + -1052;
    g_seh_ebp = ebp; sub_00175620(); return; /* tail jmp 0x00175620 */

}

/**
 * sub_001ACFCB
 * Original: 0x001ACFCB - 0x001ACFD5 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACFCB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACFCB: ;
    eax = 0x242C0C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001ACFE0
 * Original: 0x001ACFE0 - 0x001ACFEB (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACFE0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACFE0: ;
    ecx = ebp + -208;
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001ACFEB
 * Original: 0x001ACFEB - 0x001ACFF6 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACFEB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACFEB: ;
    ecx = ebp + -160;
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001ACFF6
 * Original: 0x001ACFF6 - 0x001AD000 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001ACFF6(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001ACFF6: ;
    eax = 0x242C38;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD000
 * Original: 0x001AD000 - 0x001AD008 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD000(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD000: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_000C6B30(); return; /* tail jmp 0x000C6B30 */

}

/**
 * sub_001AD008
 * Original: 0x001AD008 - 0x001AD012 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD008(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD008: ;
    eax = 0x242C5C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD020
 * Original: 0x001AD020 - 0x001AD028 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD020(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD020: ;
    ecx = ebp + -32;
    g_seh_ebp = ebp; sub_000BCC40(); return; /* tail jmp 0x000BCC40 */

}

/**
 * sub_001AD028
 * Original: 0x001AD028 - 0x001AD032 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD028(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD028: ;
    eax = 0x242C80;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD040
 * Original: 0x001AD040 - 0x001AD048 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD040(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD040: ;
    ecx = ebp + -32;
    g_seh_ebp = ebp; sub_00146120(); return; /* tail jmp 0x00146120 */

}

/**
 * sub_001AD048
 * Original: 0x001AD048 - 0x001AD050 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD048(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD048: ;
    ecx = ebp + -52;
    g_seh_ebp = ebp; sub_00146120(); return; /* tail jmp 0x00146120 */

}

/**
 * sub_001AD050
 * Original: 0x001AD050 - 0x001AD05A (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD050(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD050: ;
    eax = 0x242CAC;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD060
 * Original: 0x001AD060 - 0x001AD06B (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD060(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD060: ;
    ecx = ebp + -544;
    g_seh_ebp = ebp; sub_0018FFB0(); return; /* tail jmp 0x0018FFB0 */

}

/**
 * sub_001AD06B
 * Original: 0x001AD06B - 0x001AD075 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD06B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD06B: ;
    eax = 0x242CD0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD080
 * Original: 0x001AD080 - 0x001AD08B (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD080(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD080: ;
    ecx = ebp + -536;
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001AD08B
 * Original: 0x001AD08B - 0x001AD095 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD08B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD08B: ;
    eax = 0x242CF4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD0A0
 * Original: 0x001AD0A0 - 0x001AD0AB (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD0A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD0A0: ;
    ecx = ebp + -3488;
    g_seh_ebp = ebp; sub_001789E0(); return; /* tail jmp 0x001789E0 */

}

/**
 * sub_001AD0AB
 * Original: 0x001AD0AB - 0x001AD0B6 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD0AB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD0AB: ;
    ecx = ebp + -3408;
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001AD0B6
 * Original: 0x001AD0B6 - 0x001AD0C1 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD0B6(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD0B6: ;
    ecx = ebp + -2080;
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001AD0C1
 * Original: 0x001AD0C1 - 0x001AD0CC (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD0C1(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD0C1: ;
    ecx = ebp + -3136;
    g_seh_ebp = ebp; sub_0018FFB0(); return; /* tail jmp 0x0018FFB0 */

}

/**
 * sub_001AD0CC
 * Original: 0x001AD0CC - 0x001AD0D7 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD0CC(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD0CC: ;
    ecx = ebp + -2608;
    g_seh_ebp = ebp; sub_0018FFB0(); return; /* tail jmp 0x0018FFB0 */

}

/**
 * sub_001AD0D7
 * Original: 0x001AD0D7 - 0x001AD0E1 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD0D7(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD0D7: ;
    eax = 0x242D38;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD0F0
 * Original: 0x001AD0F0 - 0x001AD0FB (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD0F0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD0F0: ;
    ecx = ebp + -1052;
    g_seh_ebp = ebp; sub_00175620(); return; /* tail jmp 0x00175620 */

}

/**
 * sub_001AD0FB
 * Original: 0x001AD0FB - 0x001AD106 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD0FB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD0FB: ;
    ecx = ebp + -2092;
    g_seh_ebp = ebp; sub_00175620(); return; /* tail jmp 0x00175620 */

}

/**
 * sub_001AD106
 * Original: 0x001AD106 - 0x001AD111 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD106(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD106: ;
    ecx = ebp + -2120;
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001AD111
 * Original: 0x001AD111 - 0x001AD11B (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD111(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD111: ;
    eax = 0x242D6C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD120
 * Original: 0x001AD120 - 0x001AD12B (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD120(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD120: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(4) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 4;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_0018FFB0(); return; /* tail jmp 0x0018FFB0 */

}

/**
 * sub_001AD12B
 * Original: 0x001AD12B - 0x001AD135 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD12B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD12B: ;
    eax = 0x242D90;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD140
 * Original: 0x001AD140 - 0x001AD148 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD140(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD140: ;
    ecx = ebp + -92;
    g_seh_ebp = ebp; sub_000C6B30(); return; /* tail jmp 0x000C6B30 */

}

/**
 * sub_001AD148
 * Original: 0x001AD148 - 0x001AD150 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD148(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD148: ;
    ecx = ebp + -104;
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001AD150
 * Original: 0x001AD150 - 0x001AD158 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD150(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD150: ;
    ecx = ebp + -116;
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001AD158
 * Original: 0x001AD158 - 0x001AD162 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD158(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD158: ;
    eax = 0x242DC4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD170
 * Original: 0x001AD170 - 0x001AD178 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD170(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD170: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_0014A7D0(); return; /* tail jmp 0x0014A7D0 */

}

/**
 * sub_001AD178
 * Original: 0x001AD178 - 0x001AD182 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD178(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD178: ;
    eax = 0x242DE8;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD190
 * Original: 0x001AD190 - 0x001AD198 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD190(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD190: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AD198
 * Original: 0x001AD198 - 0x001AD1A2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD198(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD198: ;
    eax = 0x242E0C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD1B0
 * Original: 0x001AD1B0 - 0x001AD1B8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD1B0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD1B0: ;
    ecx = MEM32(ebp + -20);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AD1B8
 * Original: 0x001AD1B8 - 0x001AD1C3 (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD1B8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD1B8: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD1C1u); RECOMP_ABI_CALL(0x00181020u, sub_00181020); /* call 0x00181020 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AD1C1: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD1C3
 * Original: 0x001AD1C3 - 0x001AD1CD (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD1C3(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD1C3: ;
    eax = 0x242E38;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD1D0
 * Original: 0x001AD1D0 - 0x001AD1D8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD1D0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD1D0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AD1D8
 * Original: 0x001AD1D8 - 0x001AD1E2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD1D8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD1D8: ;
    eax = 0x242E5C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD1F0
 * Original: 0x001AD1F0 - 0x001AD1F8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD1F0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD1F0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181460(); return; /* tail jmp 0x00181460 */

}

/**
 * sub_001AD1F8
 * Original: 0x001AD1F8 - 0x001AD202 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD1F8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD1F8: ;
    eax = 0x242E80;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD210
 * Original: 0x001AD210 - 0x001AD218 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD210(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD210: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AD218
 * Original: 0x001AD218 - 0x001AD223 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD218(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD218: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 8;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_00180E20(); return; /* tail jmp 0x00180E20 */

}

/**
 * sub_001AD223
 * Original: 0x001AD223 - 0x001AD22E (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD223(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD223: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x14) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x14;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_00180E20(); return; /* tail jmp 0x00180E20 */

}

/**
 * sub_001AD22E
 * Original: 0x001AD22E - 0x001AD238 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD22E(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD22E: ;
    eax = 0x242EB4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD240
 * Original: 0x001AD240 - 0x001AD248 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD240(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD240: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AD248
 * Original: 0x001AD248 - 0x001AD253 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD248(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD248: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 8;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_00180E20(); return; /* tail jmp 0x00180E20 */

}

/**
 * sub_001AD253
 * Original: 0x001AD253 - 0x001AD25D (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD253(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD253: ;
    eax = 0x242EE0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD260
 * Original: 0x001AD260 - 0x001AD26B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD260(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD260: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD269u); RECOMP_ABI_CALL(0x00181020u, sub_00181020); /* call 0x00181020 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AD269: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD26B
 * Original: 0x001AD26B - 0x001AD276 (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD26B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD26B: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD274u); RECOMP_ABI_CALL(0x00181020u, sub_00181020); /* call 0x00181020 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AD274: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD276
 * Original: 0x001AD276 - 0x001AD280 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD276(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD276: ;
    eax = 0x242F0C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD280
 * Original: 0x001AD280 - 0x001AD28B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD280(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD280: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD289u); RECOMP_ABI_CALL(0x00181020u, sub_00181020); /* call 0x00181020 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AD289: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD28B
 * Original: 0x001AD28B - 0x001AD296 (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD28B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD28B: ;
    eax = MEM32(ebp + 4);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD294u); RECOMP_ABI_CALL(0x00181020u, sub_00181020); /* call 0x00181020 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AD294: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD296
 * Original: 0x001AD296 - 0x001AD2A0 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD296(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD296: ;
    eax = 0x242F38;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD2A0
 * Original: 0x001AD2A0 - 0x001AD2A8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD2A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD2A0: ;
    ecx = ebp + -24;
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001AD2A8
 * Original: 0x001AD2A8 - 0x001AD2B2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD2A8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD2A8: ;
    eax = 0x242F5C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD2C0
 * Original: 0x001AD2C0 - 0x001AD2CB (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD2C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD2C0: ;
    ecx = ebp + -632;
    g_seh_ebp = ebp; sub_00180E20(); return; /* tail jmp 0x00180E20 */

}

/**
 * sub_001AD2CB
 * Original: 0x001AD2CB - 0x001AD2D6 (11 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD2CB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD2CB: ;
    ecx = ebp + -640;
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AD2D6
 * Original: 0x001AD2D6 - 0x001AD2E0 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD2D6(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD2D6: ;
    eax = 0x242F88;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD2E0
 * Original: 0x001AD2E0 - 0x001AD2E8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD2E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD2E0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AD2E8
 * Original: 0x001AD2E8 - 0x001AD2F3 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD2E8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD2E8: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 8;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_0014A7D0(); return; /* tail jmp 0x0014A7D0 */

}

/**
 * sub_001AD2F3
 * Original: 0x001AD2F3 - 0x001AD2FD (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD2F3(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD2F3: ;
    eax = 0x242FB4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD300
 * Original: 0x001AD300 - 0x001AD30B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD300(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD300: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD309u); RECOMP_ABI_CALL(0x0006B710u, sub_0006B710); /* call 0x0006B710 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AD309: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD30B
 * Original: 0x001AD30B - 0x001AD316 (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD30B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD30B: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD314u); RECOMP_ABI_CALL(0x000B8E20u, sub_000B8E20); /* call 0x000B8E20 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AD314: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD316
 * Original: 0x001AD316 - 0x001AD320 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD316(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD316: ;
    eax = 0x242FE0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD320
 * Original: 0x001AD320 - 0x001AD328 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD320(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD320: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AD328
 * Original: 0x001AD328 - 0x001AD332 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD328(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD328: ;
    eax = 0x243004;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD340
 * Original: 0x001AD340 - 0x001AD348 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD340(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD340: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AD348
 * Original: 0x001AD348 - 0x001AD352 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD348(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD348: ;
    eax = 0x243028;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD360
 * Original: 0x001AD360 - 0x001AD368 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD360(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD360: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AD368
 * Original: 0x001AD368 - 0x001AD372 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD368(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD368: ;
    eax = 0x24304C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD380
 * Original: 0x001AD380 - 0x001AD388 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD380(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD380: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AD388
 * Original: 0x001AD388 - 0x001AD392 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD388(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD388: ;
    eax = 0x243070;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD3A0
 * Original: 0x001AD3A0 - 0x001AD3A8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD3A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD3A0: ;
    ecx = MEM32(ebp + -20);
    g_seh_ebp = ebp; sub_000C70F0(); return; /* tail jmp 0x000C70F0 */

}

/**
 * sub_001AD3A8
 * Original: 0x001AD3A8 - 0x001AD3B2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD3A8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD3A8: ;
    eax = 0x243094;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD3C0
 * Original: 0x001AD3C0 - 0x001AD3C8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD3C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD3C0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00183680(); return; /* tail jmp 0x00183680 */

}

/**
 * sub_001AD3C8
 * Original: 0x001AD3C8 - 0x001AD3D6 (14 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD3C8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD3C8: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0xC0) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0xC0;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_0018FFB0(); return; /* tail jmp 0x0018FFB0 */

}

/**
 * sub_001AD3D6
 * Original: 0x001AD3D6 - 0x001AD3E0 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD3D6(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD3D6: ;
    eax = 0x2430C0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD3E0
 * Original: 0x001AD3E0 - 0x001AD3E8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD3E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD3E0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00183680(); return; /* tail jmp 0x00183680 */

}

/**
 * sub_001AD3E8
 * Original: 0x001AD3E8 - 0x001AD3F2 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD3E8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD3E8: ;
    eax = 0x2430E4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD400
 * Original: 0x001AD400 - 0x001AD40B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD400(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD400: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD409u); RECOMP_ABI_CALL(0x000C0770u, sub_000C0770); /* call 0x000C0770 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AD409: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD40B
 * Original: 0x001AD40B - 0x001AD415 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD40B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD40B: ;
    eax = 0x243108;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD420
 * Original: 0x001AD420 - 0x001AD431 (17 bytes, 7 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD420(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD420: ;
    eax = MEM32(ebp + 4);
    PUSH32(esp, eax);
    ecx = MEM32(ebp + -16);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD42Du); RECOMP_ABI_CALL(0x00029B30u, sub_00029B30); /* call 0x00029B30 */

loc_001AD42D: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD431
 * Original: 0x001AD431 - 0x001AD43B (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD431(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD431: ;
    eax = 0x24312C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD440
 * Original: 0x001AD440 - 0x001AD44B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD440(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD440: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD449u); RECOMP_ABI_CALL(0x000C0770u, sub_000C0770); /* call 0x000C0770 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AD449: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD44B
 * Original: 0x001AD44B - 0x001AD455 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD44B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD44B: ;
    eax = 0x243150;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD460
 * Original: 0x001AD460 - 0x001AD471 (17 bytes, 7 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD460(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD460: ;
    eax = MEM32(ebp + 4);
    PUSH32(esp, eax);
    ecx = MEM32(ebp + -16);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD46Du); RECOMP_ABI_CALL(0x00029B30u, sub_00029B30); /* call 0x00029B30 */

loc_001AD46D: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD471
 * Original: 0x001AD471 - 0x001AD47B (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD471(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD471: ;
    eax = 0x243174;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD480
 * Original: 0x001AD480 - 0x001AD488 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD480(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD480: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_000C7D40(); return; /* tail jmp 0x000C7D40 */

}

/**
 * sub_001AD488
 * Original: 0x001AD488 - 0x001AD492 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD488(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD488: ;
    eax = 0x243198;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD4A0
 * Original: 0x001AD4A0 - 0x001AD4AB (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD4A0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD4A0: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD4A9u); RECOMP_ABI_CALL(0x00185060u, sub_00185060); /* call 0x00185060 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AD4A9: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD4AB
 * Original: 0x001AD4AB - 0x001AD4B5 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD4AB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD4AB: ;
    eax = 0x2431BC;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD4C0
 * Original: 0x001AD4C0 - 0x001AD4D1 (17 bytes, 7 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD4C0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD4C0: ;
    eax = MEM32(ebp + 4);
    PUSH32(esp, eax);
    ecx = MEM32(ebp + -16);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD4CDu); RECOMP_ABI_CALL(0x00029B30u, sub_00029B30); /* call 0x00029B30 */

loc_001AD4CD: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD4D1
 * Original: 0x001AD4D1 - 0x001AD4DB (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD4D1(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD4D1: ;
    eax = 0x2431E0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD4E0
 * Original: 0x001AD4E0 - 0x001AD4EB (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD4E0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD4E0: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x1C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x1C;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001AD4EB
 * Original: 0x001AD4EB - 0x001AD4F6 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD4EB(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD4EB: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x28) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x28;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001AD4F6
 * Original: 0x001AD4F6 - 0x001AD501 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD4F6(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD4F6: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x34) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x34;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001AD501
 * Original: 0x001AD501 - 0x001AD50B (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD501(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD501: ;
    eax = 0x243214;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD510
 * Original: 0x001AD510 - 0x001AD51B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD510(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD510: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD519u); RECOMP_ABI_CALL(0x00185060u, sub_00185060); /* call 0x00185060 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AD519: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD51B
 * Original: 0x001AD51B - 0x001AD525 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD51B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD51B: ;
    eax = 0x243238;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD530
 * Original: 0x001AD530 - 0x001AD541 (17 bytes, 7 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD530(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD530: ;
    eax = MEM32(ebp + 4);
    PUSH32(esp, eax);
    ecx = MEM32(ebp + -16);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD53Du); RECOMP_ABI_CALL(0x00029B30u, sub_00029B30); /* call 0x00029B30 */

loc_001AD53D: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD541
 * Original: 0x001AD541 - 0x001AD54B (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD541(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD541: ;
    eax = 0x24325C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD550
 * Original: 0x001AD550 - 0x001AD55B (11 bytes, 5 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD550(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD550: ;
    eax = MEM32(ebp + -16);
    PUSH32(esp, eax);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD559u); RECOMP_ABI_CALL(0x00185060u, sub_00185060); /* call 0x00185060 */
    _cf = g_eflags & 1u; /* callee carry */

loc_001AD559: ;
    POP32(esp, ecx);
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD55B
 * Original: 0x001AD55B - 0x001AD565 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD55B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD55B: ;
    eax = 0x243280;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD570
 * Original: 0x001AD570 - 0x001AD581 (17 bytes, 7 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD570(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD570: ;
    eax = MEM32(ebp + 4);
    PUSH32(esp, eax);
    ecx = MEM32(ebp + -16);
    PUSH32(esp, ecx);
    g_ebp = ebp; /* frame stays current across calls */
    g_seh_ebp = ebp;
    PUSH32(esp, 0x001AD57Du); RECOMP_ABI_CALL(0x00029B30u, sub_00029B30); /* call 0x00029B30 */

loc_001AD57D: ;
    _fb = (uint32_t)(8) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    _cf = (int)((((uint64_t)(esp) + (uint64_t)(8)) >> 32) & 1);
    esp = esp + 8;
    _fa = (uint32_t)(esp) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_eflags = (g_eflags & ~0x8C5u) | ((_cf) ? 0x1u : 0u) | ((RECOMP_PARITY8(_fa)) ? 0x4u : 0u) | (((_fa == 0)) ? 0x40u : 0u) | (((_fas < 0)) ? 0x80u : 0u) | ((((((uint32_t)(((uint32_t)~((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fb))) & ((uint32_t)((_fa - _fb)) ^ (uint32_t)(_fa)))) >> 31) != 0)) ? 0x800u : 0u); /* flags across call boundary */
    g_ebp = ebp; g_seh_ebp = ebp; esp += 4; return; /* ret */

}

/**
 * sub_001AD581
 * Original: 0x001AD581 - 0x001AD58B (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD581(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD581: ;
    eax = 0x2432A4;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD590
 * Original: 0x001AD590 - 0x001AD59B (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD590(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD590: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x10) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x10;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BC700(); return; /* tail jmp 0x000BC700 */

}

/**
 * sub_001AD59B
 * Original: 0x001AD59B - 0x001AD5A6 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD59B(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD59B: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x1C) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x1C;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001AD5A6
 * Original: 0x001AD5A6 - 0x001AD5B1 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD5A6(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD5A6: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x28) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x28;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001AD5B1
 * Original: 0x001AD5B1 - 0x001AD5BC (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD5B1(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD5B1: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x34) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x34;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_000BB260(); return; /* tail jmp 0x000BB260 */

}

/**
 * sub_001AD5BC
 * Original: 0x001AD5BC - 0x001AD5C6 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD5BC(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD5BC: ;
    eax = 0x2432E0;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD5D0
 * Original: 0x001AD5D0 - 0x001AD5D8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD5D0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD5D0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00184B40(); return; /* tail jmp 0x00184B40 */

}

/**
 * sub_001AD5D8
 * Original: 0x001AD5D8 - 0x001AD5E3 (11 bytes, 3 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD5D8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    uint32_t _fa = 0, _fb = 0;
    int32_t _fas = 0, _fbs = 0;
    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD5D8: ;
    ecx = MEM32(ebp + -16);
    _fb = (uint32_t)(0x20) & 0xFFFFFFFFu; _fbs = (int32_t)(int32_t)(_fb); /* add source, before the write */
    ecx = ecx + 0x20;
    _fa = (uint32_t)(ecx) & 0xFFFFFFFFu; _fas = (int32_t)(int32_t)(_fa); /* add result */
    g_seh_ebp = ebp; sub_001867A0(); return; /* tail jmp 0x001867A0 */

}

/**
 * sub_001AD5E3
 * Original: 0x001AD5E3 - 0x001AD5ED (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD5E3(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD5E3: ;
    eax = 0x24330C;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}

/**
 * sub_001AD5F0
 * Original: 0x001AD5F0 - 0x001AD5F8 (8 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD5F0(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    int _cf = 0; /* carry flag */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD5F0: ;
    ecx = MEM32(ebp + -16);
    g_seh_ebp = ebp; sub_00181040(); return; /* tail jmp 0x00181040 */

}

/**
 * sub_001AD5F8
 * Original: 0x001AD5F8 - 0x001AD602 (10 bytes, 2 insns)
 * CC: cdecl, 0 params, returns int_or_void
 * Frame: fpo_leaf
 */
void sub_001AD5F8(void)
{
    uint32_t ebp = 0;
    ebp = g_ebp;  /* frameless: caller's frame */
    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */

loc_001AD5F8: ;
    eax = 0x243330;
    g_seh_ebp = ebp; CxxFrameHandler(); return; /* tail jmp 0x0013A961 */

}
