/*
 * Psychokinesis: routines that run every frame while it holds an object
 * (found by coverage on tools/routes/farm_pk_cows.txt). It is built as a
 * weapon class beside the alien weapon's (0xA5xxx next to 0xA8xxx), and its
 * beam is the same arc (weapons.c, anim.c).
 */
#include "readable.h"

/* ---------------------------------------------------------------- kinds */

/* 0x000A5600 (a vtable method): is this one of the class ids the object
 * answers to? Six ids. eax keeps the id's upper bytes, al the answer. */
static const uint32_t PK_KINDS[6] = {
    0xF762918Fu, 0x2B34A201u, 0x9D4EA2E9u, 0x1DE7E3DAu, 0x3BE6820Cu, 0xA75FFAEBu,
};

static int pk_is_kind(uint32_t id)
{
    for (int i = 0; i < 6; i++)
        if (id == PK_KINDS[i])
            return 1;
    return 0;
}

void abilities_glue_pk_is_kind(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & 0xFFFFFF00u) | (uint32_t)pk_is_kind(id);
    guest_return(4);
}

int abilities_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

#define CAST_KIND_B1401582 0xB1401582u

/* 0x0008C290: the object itself if it answers to class id 0xB1401582 (its
 * vtable +0 is the kind check), else 0. */
static uint32_t as_kind_b1401582(uint32_t obj)
{
    if (!obj)
        return 0;
    uint32_t id = CAST_KIND_B1401582;
    uint32_t yes = guest_call(GUEST_U32(GUEST_U32(obj)), obj, g_edx, 1, &id) & 0xFFu;
    return yes ? obj : 0;
}

void abilities_glue_as_kind_b1401582(void)
{
    uint32_t entry = g_esp;
    g_esp = entry - 4u;                  /* esi saved */
    g_eax = as_kind_b1401582(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* ---------------------------------------------------------------- modes */

/* The flag both mode queries read. */
#define PK_FLAG_1C4(self) (*GUEST(const uint8_t, (self) + 0x1C4u))

/* 0x000A56C0: a yes/no per mode: no for 0 and below or above 3, yes for 3,
 * and for 1 and 2 yes while the flag at +0x1C4 is clear. Returns eax as the
 * original leaves it (the mode's upper bytes where only al is set). */
static uint32_t pk_mode_allows(uint32_t self, int32_t mode)
{
    if (mode <= 0 || mode > 3)
        return (uint32_t)mode & 0xFFFFFF00u;
    if (mode == 3)
        return ((uint32_t)mode & 0xFFFFFF00u) | 1u;
    return PK_FLAG_1C4(self) == 0;
}

void abilities_glue_pk_mode_allows(void)
{
    g_eax = pk_mode_allows(g_ecx, (int32_t)guest_arg(0));
    guest_return(4);
}

/* 0x000A56F0: a count per mode: 1 for modes 1 and 2, for mode 3 one more
 * while the flag at +0x1C4 is clear, 0 otherwise. */
static uint32_t pk_mode_count(uint32_t self, int32_t mode)
{
    if (mode == 1 || mode == 2)
        return 1;
    if (mode == 3)
        return (PK_FLAG_1C4(self) == 0) + 1u;
    return 0;
}

void abilities_glue_pk_mode_count(void)
{
    g_eax = pk_mode_count(g_ecx, (int32_t)guest_arg(0));
    guest_return(4);
}

/* ---------------------------------------------------------------- maths */

#define MINUS_ONE_VA 0x002262E8u
#define PLUS_ONE_VA  0x00225C28u

/* 0x0003F8D0: -1 for a negative number, else 1 (NaN too). */
static double sign_of(float x)
{
    if ((x87_compare(x, 0.0) & (X87_C0 | X87_C2)) == X87_C0)     /* x < 0 */
        return *GUEST(const float, MINUS_ONE_VA);
    return *GUEST(const float, PLUS_ONE_VA);
}

void abilities_glue_sign_of(void)
{
    double r = sign_of(*GUEST(float, g_esp + 4u));
    guest_return(4);
    guest_return_st0(r);
}
