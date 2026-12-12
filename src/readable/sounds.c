/*
 * Which of several sounds (or thoughts) plays next.
 *
 * A sound cue lists one or more sounds; each time it plays, one is picked by the
 * cue's mode (0x000D17F0). The mode that avoids repeats keeps a bit mask of the
 * entries already played and picks at random among the rest (0x00096CF0); the
 * mind-read's thought lookup (0x00097200) picks a target type's thoughts the
 * same way. Both draw from the game's shared generator at 0x00278A58 (rng.c).
 *
 * Evidence: src/recomp/gen (sub_00096CF0, sub_000D17F0).
 */
#include <string.h>
#include "readable.h"

#define RNG_VA        0x00278A58u     /* the shared generator's state word */
#define RNG_BELOW_VA  0x000D4290u     /* rng_below (rng.c): [0, n) */

/* A cue as the pick reads it (the audio group's cue record). */
typedef struct {
    uint32_t played;      /* +0x00 the no-repeat mode's mask of played entries */
    uint32_t sounds;      /* +0x04 -> the sounds, one pointer each */
    uint8_t  pad[3];      /* +0x08 */
    uint8_t  count_mode;  /* +0x0B count << 2 | mode */
    uint8_t  next;        /* +0x0C the next (in order) or the last played (no repeat) */
} CuePick;

enum { MODE_RANDOM = 0, MODE_IN_ORDER = 1, MODE_NO_REPEAT = 2 };

static uint32_t rng_below_call(uint32_t n)
{
    return guest_call(RNG_BELOW_VA, RNG_VA, g_edx, 1, &n);
}

/* 0x00096CF0 -- among `count` entries, one not yet in `*played`, at random;
 * marks it played and returns its index. Once all are played, the mask starts
 * again holding only `last` (the one just played), so it is not picked twice
 * in a row.
 *
 * The original writes the chosen bit as a float into its first argument's slot
 * and reads the index back from the float's exponent; the slot keeps that float
 * (`arg_slot`). */
static uint32_t pick_unplayed(uint32_t *played, uint8_t count, uint8_t last, uint32_t *arg_slot)
{
    uint32_t all = (1u << (count & 31u)) - 1u;
    uint32_t free = ~*played & all, left = 0, draw, bit;
    float f;

    for (uint32_t v = free; v; v &= v - 1u)
        left++;
    if (left == 0) {                          /* every one played: start again */
        left = (uint32_t)count - 1u;
        *played = 1u << (last & 31u);
    }
    draw = rng_below_call(left);
    free = ~*played & all;
    for (int32_t k = (int32_t)draw; k > 0; k--)   /* skip `draw` free entries */
        free &= free - 1u;
    bit = (((free - 1u) ^ free) + 1u) >> 1;       /* the lowest one left */
    *played |= bit;
    f = (float)bit;
    memcpy(arg_slot, &f, 4);
    return (*arg_slot >> 23) - 127u;
}

/* 0x000D17F0 -- the sound a cue plays this time: its count, then its mode --
 * at random, in order (wrapping), or without repeats; a single sound, or the
 * fourth mode, always gives the first. `local_va` is the original's stack byte
 * that holds the count for the no-repeat pick. */
static uint32_t cue_pick(uint32_t cue_va, uint32_t local_va)
{
    CuePick *cue = GUEST(CuePick, cue_va);
    const uint32_t *sounds = GUEST(const uint32_t, cue->sounds);
    uint8_t count = cue->count_mode >> 2;
    uint32_t i = 0;

    if (count > 1) {
        switch (cue->count_mode & 3u) {
        case MODE_RANDOM:
            i = rng_below_call(count);
            break;
        case MODE_IN_ORDER:
            i = cue->next;
            if (++cue->next == count)
                cue->next = 0;
            break;
        case MODE_NO_REPEAT: {
            uint32_t args[2] = { local_va, cue_va + 0x0Cu };
            *GUEST(uint8_t, local_va) = count;
            i = guest_call(0x00096CF0u, cue_va, g_edx, 2, args) & 0xFFu;
            cue->next = (uint8_t)i;
            break;
        }
        default:
            break;
        }
    }
    return sounds[i];
}

/* ---- glue ---- */

void sounds_glue_pick_unplayed(void)
{
    uint32_t E = g_esp;
    uint8_t count = *GUEST(uint8_t, guest_arg(0));
    uint8_t last = *GUEST(uint8_t, guest_arg(1));
    g_esp = E - 0x0Cu;                       /* esi edi ebx */
    g_eax = pick_unplayed(GUEST(uint32_t, g_ecx), count, last, GUEST(uint32_t, E + 4u));
    g_esp = E;
    guest_return(8);
}

/* the mask, and the generator */
int sounds_writes_pick_unplayed(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 4);
    return add_write_range(out, max, n, RNG_VA, 4);
}

void sounds_glue_cue_pick(void)
{
    uint32_t E = g_esp;
    g_esp = E - 0x0Cu;                       /* the local (ecx's push), esi, edi */
    g_eax = cue_pick(g_ecx, E - 1u);
    g_esp = E;
    guest_return(0);
}

/* the mask, the next/last byte, and the generator */
int sounds_writes_cue_pick(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 4);
    n = add_write_range(out, max, n, g_ecx + 0x0Cu, 1);
    return add_write_range(out, max, n, RNG_VA, 4);
}
