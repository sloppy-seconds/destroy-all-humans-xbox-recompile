/*
 * Which of several sounds (or thoughts) plays next.
 *
 * A sound cue lists one or more sounds; each time it plays, one is picked by the
 * cue's mode (0x000D17F0). The mode that avoids repeats keeps a bit mask of the
 * entries already played and picks at random among the rest (0x00096CF0); the
 * mind-read's thought lookup (0x00097200) picks a target type's thoughts the
 * same way. Both draw from the game's shared generator at 0x00278A58 (rng.c).
 *
 * Evidence: src/recomp/gen (sub_00096CF0, sub_000D17F0, sub_00097200).
 */
#include <stdbool.h>
#include <string.h>
#include "readable.h"

#define RNG_VA        0x00278A58u     /* the shared generator's state word */
#define RNG_BELOW_VA  0x000D4290u     /* rng_below (rng.c): [0, n) */
#define RNG_UNIT_VA   0x000D42C0u     /* rng_unit (rng.c): a float in [0, 1] */
#define PERCENT_SCALE_VA 0x00226E38u  /* 0.01f */

/* A cue as the pick reads it (the audio group's cue record). */
typedef struct {
    uint32_t played;      /* +0x00 the no-repeat mode's mask of played entries */
    uint32_t sounds;      /* +0x04 -> the sounds, one pointer each */
    int8_t   spread_low;  /* +0x08 */
    int8_t   spread_high; /* +0x09 */
    uint8_t  floor_percent; /* +0x0A */
    uint8_t  count_mode;  /* +0x0B count << 2 | mode */
    uint8_t  next;        /* +0x0C the next (in order) or the last played (no repeat) */
} CuePick;
_Static_assert(offsetof(CuePick, count_mode) == 0x0B, "CuePick layout");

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

/* ---- the mind read's thought lookup ----
 *
 * The thoughts record's tables (web/assets/src/thoughts.ts) map a key -- a
 * target type's name CRC, or an instance tag -- to a node: { key, options,
 * number map }. Options are a count, then (cue CRC, line CRC) pairs. The number
 * map lists extra options by a number the caller gives (mapped first by
 * 0x00096E20). Each key has a play state in the caller's list (12 bytes:
 * { played mask, count, last, -, key }), made on first use. */
#define FIND_NODE_VA    0x00096CA0u   /* table, &out node, &key; 0xA00FA00F: none */
#define MAP_NUMBER_VA   0x00096E20u
#define FIND_STATE_VA   0x00096C30u   /* list, &out iterator, &state */
#define STATE_SPOT_VA   0x00096D90u   /* list, &in/out position, &state */
#define STATE_INSERT_VA 0x00097050u   /* list, &out iterator, position, &state */
#define PICK_UNPLAYED_VA 0x00096CF0u
#define NO_NODE         0xA00FA00Fu

typedef struct {
    uint32_t count;       /* +0x00 */
    uint32_t pad;         /* +0x04 */
    uint32_t states;      /* +0x08 -> count entries of 12 bytes */
} StateList;

/* 0x00097200 -- the thought to play for `key`: its cue into *cue_out and its
 * line into *line_out; false when the table has no such key. The original
 * reuses its argument slots as scratch: the found node goes into the first, then
 * the option count; the play state's iterator into the second. `E` is the entry
 * esp, the slots' and the locals' base. */
static bool thought_lookup(uint32_t self, uint32_t E)
{
    /* the arguments, read from the entry esp (the glue has moved esp) */
    const uint32_t table = GUEST_U32(E + 4u), key = GUEST_U32(E + 8u), number = GUEST_U32(E + 0x0Cu);
    const uint32_t cue_out = GUEST_U32(E + 0x10u), line_out = GUEST_U32(E + 0x14u), list = GUEST_U32(E + 0x18u);
    const uint32_t node_slot = E + 4u, iter_slot = E + 8u;
    const uint32_t state = E - 0x0Cu, extra_slot = E - 0x10u;   /* locals */
    uint32_t args[2], node, options, numbers, n, mapped, extra = 0, it, idx;
    uint8_t total;

    args[0] = node_slot; args[1] = iter_slot;                /* the key is in the second slot */
    guest_call(FIND_NODE_VA, table, g_edx, 2, args);
    node = GUEST_U32(node_slot);
    if (node == NO_NODE)
        return false;
    options = GUEST_U32(node + 4u);
    numbers = GUEST_U32(node + 8u);
    n = GUEST_U32(options);
    GUEST_U32(node_slot) = n;
    GUEST_U32(extra_slot) = 0;

    /* extra options for the caller's number */
    mapped = guest_call(MAP_NUMBER_VA, self, g_edx, 1, &number);
    for (uint32_t i = 0; i < GUEST_U32(numbers); i++) {
        uint32_t e = numbers + 4u + 8u * i;
        if (GUEST_U32(e) == mapped) {
            extra = GUEST_U32(GUEST_U32(e + 4u));
            GUEST_U32(extra_slot) = e;
            break;
        }
    }

    /* the key's play state, made on first use */
    GUEST_U32(state) = 0; *GUEST(uint8_t, state + 4u) = 0; *GUEST(uint8_t, state + 5u) = 0;
    GUEST_U32(state + 8u) = key;
    args[0] = iter_slot; args[1] = state;
    guest_call(FIND_STATE_VA, list, g_edx, 2, args);
    it = GUEST_U32(iter_slot);
    if (it == GUEST(StateList, list)->states + GUEST(StateList, list)->count * 12u) {
        uint32_t esp0 = g_esp;
        GUEST_U32(E - 0x24u) = state;
        GUEST_U32(E - 0x28u) = it;                           /* the position, in and out */
        g_esp = E - 0x28u;
        args[0] = E - 0x28u; args[1] = state;
        guest_call(STATE_SPOT_VA, list, g_edx, 2, args);
        guest_call(STATE_INSERT_VA, list, g_edx, 1, &iter_slot);   /* + the two above */
        g_esp = esp0;
        it = GUEST_U32(iter_slot);
    }

    /* pick among the options and the extras */
    total = (uint8_t)(n + extra);
    *GUEST(uint8_t, it + 4u) = total;
    if (total <= 1) {
        *GUEST(uint8_t, it + 5u) = 0;
        idx = 0;
    } else {
        args[0] = it + 4u; args[1] = it + 5u;
        idx = guest_call(PICK_UNPLAYED_VA, it, g_edx, 2, args) & 0xFFu;
        *GUEST(uint8_t, it + 5u) = (uint8_t)idx;
    }
    if (idx < n) {
        GUEST_U32(cue_out) = GUEST_U32(options + 8u * idx + 4u);
        GUEST_U32(line_out) = GUEST_U32(options + 8u * idx + 8u);
    } else {
        uint32_t extras = GUEST_U32(GUEST_U32(extra_slot) + 4u), off = 8u * (idx - n);
        GUEST_U32(cue_out) = GUEST_U32(extras + off + 4u);
        GUEST_U32(line_out) = GUEST_U32(extras + off + 8u);
    }
    return true;
}

void sounds_glue_thought_lookup(void)
{
    uint32_t E = g_esp;
    bool found;
    g_esp = E - 0x20u;                       /* 0x10 of locals, ebx ebp esi edi */
    found = thought_lookup(g_ecx, E);
    g_esp = E;
    g_eax = (g_eax & ~0xFFu) | (found ? 1u : 0u);
    guest_return(0x18);
}

/* The two outputs, the key's play state (mask, count, last) and the generator.
 * A key with no play state yet gets one inserted into a heap array, which the
 * shadow run cannot restore between its two runs: then the original runs alone
 * (-1). The state list is searched here as a plain scan of the keys at +8. */
int sounds_writes_thought_lookup(GuestRange *out, int max)
{
    uint32_t E = g_esp, list = GUEST_U32(E + 0x18u), key = GUEST_U32(E + 8u), it = 0;
    const StateList *L = GUEST(const StateList, list);
    int n;
    for (uint32_t i = 0; i < L->count; i++)
        if (GUEST_U32(L->states + 12u * i + 8u) == key) { it = L->states + 12u * i; break; }
    if (!it)
        return -1;
    n = add_write_range(out, max, 0, GUEST_U32(E + 0x10u), 4);
    n = add_write_range(out, max, n, GUEST_U32(E + 0x14u), 4);
    n = add_write_range(out, max, n, it, 6);
    return add_write_range(out, max, n, RNG_VA, 4);
}

/* ---- a cue's random variation (the two bytes' spread, the floor) ----
 * What the cue record's bytes at +8 .. +0xA mean in game terms is not known;
 * these draw from the shared generator's unit float u. */

static double draw_unit(void)
{
    guest_thiscall(RNG_UNIT_VA, RNG_VA, 0, NULL);
    return guest_pop_st0();
}

/* 0x000D1790 -- a random offset centred on zero, as wide as the cue's signed
 * byte range:  w = high - low;  offset = u w - w / 2 */
static double cue_spread_sample(const CuePick *cue)
{
    float width = (float)(cue->spread_high - cue->spread_low);
    double u = draw_unit();
    return x87_sub(x87_mul(u, width), x87_mul(width, *GUEST(float, GAME_FLOAT_HALF_VA)));
}

void sounds_glue_cue_spread_sample(void)
{
    double v = cue_spread_sample(GUEST(const CuePick, g_ecx));
    guest_return(0);
    guest_return_st0(v);
}

/* 0x000D17C0 -- a random fraction between the cue's floor and 1:
 *   f = floor_percent 0.01 (rounded to float);  fraction = u (1 - f) + f */
static double cue_floor_blend_sample(const CuePick *cue)
{
    float floor_fraction = (float)x87_mul((double)cue->floor_percent,
                                          (double)*GUEST(float, PERCENT_SCALE_VA));
    double u = draw_unit();
    return x87_add(x87_mul(u, x87_sub(*GUEST(float, GAME_FLOAT_1_VA), floor_fraction)), floor_fraction);
}

void sounds_glue_cue_floor_blend_sample(void)
{
    double v = cue_floor_blend_sample(GUEST(const CuePick, g_ecx));
    guest_return(0);
    guest_return_st0(v);
}

/* both advance the shared generator */
int sounds_writes_cue_sample(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, RNG_VA, 4);
}

/* 0x00107C40: play a named cue from an object: find the cue, pick one of its sounds, make
 * the slot hold a playing object for it (replacing what it held), place it at the
 * object's position and give it the cue's two random values. Returns whether something
 * plays; no name, no such cue or no free object plays nothing. The second random value
 * is left in the name argument's slot (kept). */
#define CUE_MANAGER_GLOBAL_VA  0x0024B87Cu
#define FIND_CUE_VA            0x000D1870u   /* thiscall (name) */
#define CUE_PICK_VA            0x000D17F0u
#define CUE_SPREAD_VA          0x000D1790u   /* result on the x87 stack */
#define CUE_FLOOR_BLEND_VA     0x000D17C0u   /* result on the x87 stack */
#define SLOT_CLAIM_VA          0x000CFC00u   /* thiscall (sound, replace) */
#define SLOT_SET_POSITION_VA   0x000CFD00u   /* thiscall (position) */
#define RETARGET_VA            0x000CFE90u   /* thiscall (value, seconds, flag) */
#define PLAYING_FLAG_SPREAD    0x0002u       /* a spread value was given */

typedef struct { uint8_t unknown_0x00[0x2C]; float position[3]; } CueEmitter;
typedef struct { uint32_t unknown_0x00; uint32_t playing; } CueSlot;
typedef struct {
    uint32_t unknown_0x00;
    float    position[3];        /* +0x04 */
    uint8_t  unknown_0x10[0x0C];
    float    spread;             /* +0x1C  the cue's centred random value */
    float    blend[3];           /* +0x20  value, target and rate (0x000CFE90) */
    uint8_t  unknown_0x2C[0x18];
    uint16_t mode;               /* +0x44 */
    uint16_t flags;              /* +0x46 */
} PlayingSound;
_Static_assert(offsetof(CueEmitter, position) == 0x2C, "CueEmitter layout");
_Static_assert(offsetof(PlayingSound, spread) == 0x1C, "PlayingSound layout");
_Static_assert(offsetof(PlayingSound, mode) == 0x44, "PlayingSound layout");
_Static_assert(offsetof(PlayingSound, flags) == 0x46, "PlayingSound layout");

static bool cue_play_from(uint32_t emitter_va, uint32_t slot_va, uint32_t *name)
{
    const CueSlot *slot = GUEST(const CueSlot, slot_va);
    if (!*name)
        return false;
    const uint32_t cue = guest_thiscall(FIND_CUE_VA, GUEST_U32(CUE_MANAGER_GLOBAL_VA), 1, name);
    if (!cue)
        return false;
    const uint32_t claim[2] = { guest_thiscall(CUE_PICK_VA, cue, 0, NULL), 1 };
    if (!(guest_thiscall(SLOT_CLAIM_VA, slot_va, 2, claim) & 0xFFu))
        return false;

    const uint32_t position_va = emitter_va + (uint32_t)offsetof(CueEmitter, position);
    guest_thiscall(SLOT_SET_POSITION_VA, slot_va, 1, &position_va);

    guest_thiscall(CUE_SPREAD_VA, cue, 0, NULL);
    PlayingSound *playing = GUEST(PlayingSound, slot->playing);
    playing->flags |= PLAYING_FLAG_SPREAD;
    playing->spread = (float)guest_pop_st0();

    guest_thiscall(CUE_FLOOR_BLEND_VA, cue, 0, NULL);
    const float blend = (float)guest_pop_st0();
    memcpy(name, &blend, sizeof blend);
    const uint32_t jump[3] = { *name, 0, 0 };         /* in no time: set, not approached */
    guest_thiscall(RETARGET_VA, slot->playing, 3, jump);
    return true;
}

/* thiscall, (slot, name, a third that is not read); ret 0xC; al = plays. The original
 * holds the name in eax when it tests it, so with no name all of eax ends 0; on success
 * the rest of eax is the blend value's, left in the name's slot. */
void sounds_glue_cue_play_from(void)
{
    const uint32_t emitter = g_ecx, slot = guest_arg(0);
    g_eax = guest_arg(1);
    if (cue_play_from(emitter, slot, GUEST(uint32_t, g_esp + 8u)))
        g_eax = (guest_arg(1) & ~0xFFu) | 1u;
    else
        g_eax &= ~0xFFu;
    guest_return(12);
}

uint32_t resources_peek_1520e7af(uint32_t name);                                      /* resources.c */
int objects_slot_claim_ranges(GuestRange *, int, int, uint32_t slot, uint32_t sound);   /* objects.c */

/* What the claim writes for whichever sound 0x000D17F0 picks. Which one is random, but
 * the claim's writes depend on the sound only through two of its flag bits (which pool,
 * and whether the manager is told), so one sound of each combination in the cue stands
 * for all. The no-repeat pick breaks down when the count is a multiple of 32 (its mask
 * is empty and the index falls outside the cue): declined, no cue is expected to. */
static int cue_claim_ranges(GuestRange *out, int max, int n, const CuePick *cue, uint32_t slot_va)
{
    const uint32_t *sounds = GUEST(const uint32_t, cue->sounds);
    const uint32_t count = cue->count_mode >> 2, mode = cue->count_mode & 3u;
    uint32_t first = 0, end = 1, seen = 0;

    if (count > 1 && mode == MODE_IN_ORDER) {
        first = cue->next;
        end = first + 1u;
    } else if (count > 1 && (mode == MODE_RANDOM || mode == MODE_NO_REPEAT)) {
        if (mode == MODE_NO_REPEAT && count % 32u == 0)
            return -1;
        end = count;
    }
    for (uint32_t i = first; i < end; i++) {
        const uint32_t kind = 1u << (*GUEST(const uint8_t, sounds[i] + 0x0Au) & 0x0Au);
        if (!(seen & kind))
            n = objects_slot_claim_ranges(out, max, n, slot_va, sounds[i]);
        seen |= kind;
    }
    return n;
}

/* The name's slot always; with a cue: its pick state, the generator, the claim's writes,
 * and the fields set on an object the slot already held and keeps (a pinned one): a new
 * object is declared whole by the claim. */
int sounds_writes_cue_play_from(GuestRange *out, int max)
{
    const uint32_t slot_va = guest_arg(0), name = guest_arg(1);
    int n = add_write_range(out, max, 0, g_esp + 8u, sizeof(uint32_t));
    const uint32_t cue_va = name ? resources_peek_1520e7af(name) : 0;
    if (!cue_va)
        return n;

    n = add_write_range(out, max, n, cue_va, sizeof(uint32_t));
    n = add_write_range(out, max, n, cue_va + (uint32_t)offsetof(CuePick, next), sizeof(uint8_t));
    n = add_write_range(out, max, n, RNG_VA, sizeof(uint32_t));
    const uint32_t held = GUEST(const CueSlot, slot_va)->playing;
    if (held)
        n = add_write_range(out, max, n, held, sizeof(PlayingSound));
    return cue_claim_ranges(out, max, n, GUEST(const CuePick, cue_va), slot_va);
}

/* ---- volume as hundredths of a decibel ---- */

#define VOLUME_FLOOR_VA    0x0024B960u   /* 1e-6f, the quietest volume taken */
#define VOLUME_CEILING_VA  0x0024B964u   /* 1.0f, the loudest */
#define TEN_DOUBLE_VA      0x002333E0u   /* 10.0 (a double) */
#define HUNDRED_DB_VA      0x00232998u   /* 2000.0f: hundredths of a decibel per power of ten */
#define CRT_FTOL_VA        0x00139AF0u   /* the runtime's float-to-int, argument and result on the x87 */
#define LN_2               0.69314718055994530942
#define QUIETEST_MILLIBELS (-10000)

/* 0x000D2350: a volume (0..1) as the hundredths of a decibel DirectSound takes, as a float:
 *   volume = min(max(volume, 1e-6), 1.0)        (a NaN becomes 1e-6)
 *   mb = ftol(volume's log10 * 2000)   as (1 / ln 10) * ln volume * 2000, single precision
 * limited to -10000 .. 0. The argument slot ends holding the limited value as an integer
 * (kept). `*raw` is the conversion limited below only. */
static double volume_millibels(uint32_t *slot, int32_t *raw)
{
    float floor_volume = *GUEST(const float, VOLUME_FLOOR_VA);
    float ceiling_volume = *GUEST(const float, VOLUME_CEILING_VA);
    float volume;
    double reciprocal_ln10, log_volume;
    int32_t millibels, limited;

    memcpy(&volume, slot, sizeof volume);
    if (!(volume > floor_volume))
        volume = floor_volume;
    if (volume > ceiling_volume)
        volume = ceiling_volume;

    reciprocal_ln10 = x87_div(*GUEST(const float, GAME_FLOAT_1_VA),
                              LN_2 * log2(*GUEST(const double, TEN_DOUBLE_VA)));
    log_volume = LN_2 * log2((double)volume);
    guest_push_st0(x87_mul(x87_mul(reciprocal_ln10, log_volume), *GUEST(const float, HUNDRED_DB_VA)));
    millibels = (int32_t)guest_call(CRT_FTOL_VA, 0, 0, 0, NULL);
    if (millibels < QUIETEST_MILLIBELS)
        millibels = QUIETEST_MILLIBELS;
    *raw = millibels;
    limited = millibels > 0 ? 0 : millibels;
    *slot = (uint32_t)limited;
    return (double)limited;
}

/* stdcall, (volume); ret 4; the result is on the x87 stack. The result register ends as the
 * conversion limited below only (-10000), not above (the original's residue). */
void sounds_glue_volume_millibels(void)
{
    int32_t raw;
    double result = volume_millibels(GUEST(uint32_t, g_esp + 4u), &raw);
    g_eax = (uint32_t)raw;
    guest_return_st0(result);
    guest_return(4);
}

int sounds_writes_volume_millibels(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
}

/* 0x000D2D50: does a streamed sound still go on (slot +0x18 of the vtable 0x0023352C)? It does
 * as long as it is busy or marked to go on whatever the stream says. Otherwise the hardware
 * stream is asked; one whose status has the bit 0x80000 is flushed and counts as over, when the
 * sound asks for that. (The Xbox SDK should call that bit "envelope complete"; not checked.) */
#define STREAM_STATUS_PLAYING 0x00010000u
#define STREAM_STATUS_80000 0x00080000u
enum { STREAM_GOES_ON = 0x02, STREAM_FLUSH_ON_80000 = 0x08 };
typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t busy;               /* +0x04 */
    uint32_t unknown_0x08;
    uint32_t stream;             /* +0x0C  IDirectSoundStream * */
    uint8_t  unknown_0x10[0x38];
    uint8_t  flags;              /* +0x48 */
} StreamedSound;
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t get_status;         /* +0x0C: stdcall (stream, out) */
    uint8_t  unknown_0x10[8];
    uint32_t flush;              /* +0x18: stdcall (stream) */
} SoundStreamVtable;
_Static_assert(offsetof(StreamedSound, stream) == 0x0C, "StreamedSound layout");
_Static_assert(offsetof(StreamedSound, flags) == 0x48, "StreamedSound layout");
_Static_assert(offsetof(SoundStreamVtable, get_status) == 0x0C, "SoundStreamVtable layout");
_Static_assert(offsetof(SoundStreamVtable, flush) == 0x18, "SoundStreamVtable layout");

static bool streamed_sound_goes_on(const StreamedSound *sound, uint32_t status_va)
{
    if (sound->busy || (sound->flags & STREAM_GOES_ON))
        return true;
    const uint32_t arguments[2] = { sound->stream, status_va }, vtable = GUEST_U32(sound->stream);
    GUEST_U32(status_va) = 0;
    guest_call(GUEST(const SoundStreamVtable, vtable)->get_status, vtable, status_va, 2, arguments);
    const uint32_t status = GUEST_U32(status_va);
    if ((sound->flags & STREAM_FLUSH_ON_80000) && (status & STREAM_STATUS_80000)) {
        const uint32_t stream = sound->stream;
        guest_call(GUEST(const SoundStreamVtable, GUEST_U32(stream))->flush, 0, 0, 1, &stream);
        return false;
    }
    return (status & STREAM_STATUS_PLAYING) != 0;
}

/* thiscall, plain ret; the status is a local, one saved register below it; the answer is in al */
void sounds_glue_streamed_sound_goes_on(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    const bool on = streamed_sound_goes_on(GUEST(const StreamedSound, g_ecx), entry - 4u);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (on ? 1u : 0u);
    guest_return(0);
}

/* The stream's methods are the sound library's: checked with DAH_READABLE=trace, never by
 * running them twice. */
int sounds_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* ---- a sound played again and again ---- */

int objects_slot_setup_ranges(GuestRange *, int, int, uint32_t setup, const uint32_t *requests, uint32_t count);  /* objects.c */

#define SLOT_SETUP_VA 0x000D3D70u            /* thiscall (sound, volume?, float, spread); al */

/* The first fields of the object 0x000D3D70 sets a slot up for (SlotSetup in objects.c). */
typedef struct {
    uint8_t  unknown_0x00[8];
    float    wait_least, wait_most;          /* +0x08  seconds */
    float    wait;                           /* +0x10  until it plays next */
    float    second_value, first_value;      /* +0x14  to use instead of the sound's own; 0: do not */
    uint8_t  unknown_0x1C[4];
    uint32_t cue;                            /* +0x20  CuePick *, or 0 */
} RepeatingSound;
_Static_assert(offsetof(RepeatingSound, cue) == 0x20, "RepeatingSound layout");
typedef struct { int16_t first_value, second_value; } SoundRecordHead;

/* 0x000D3FC0: count down; when the time is up play one of the cue's sounds and wait again:
 *     wait = u (most - least) + least
 * `slot` is the argument's place: the original puts the second value there, then most - least. */
static void repeating_sound_update(uint32_t self_va, float dt, float *slot)
{
    RepeatingSound *self = GUEST(RepeatingSound, self_va);
    float first;

    if (!self->cue)
        return;
    self->wait = self->wait - dt;
    if (!(0.0f >= self->wait))
        return;
    const uint32_t sound = guest_thiscall(CUE_PICK_VA, self->cue, 0, NULL);
    first = (float)GUEST(const SoundRecordHead, sound)->first_value;
    *slot = (float)GUEST(const SoundRecordHead, sound)->second_value;
    if (self->second_value != 0.0f)
        *slot = self->second_value;
    if (self->first_value != 0.0f)
        first = self->first_value;
    guest_thiscall(CUE_SPREAD_VA, self->cue, 0, NULL);
    const float spread = (float)guest_pop_st0();
    uint32_t arguments[4] = { sound };
    memcpy(&arguments[1], &first, sizeof first);
    memcpy(&arguments[2], slot, sizeof *slot);
    memcpy(&arguments[3], &spread, sizeof spread);
    guest_thiscall(SLOT_SETUP_VA, self_va, 4, arguments);
    *slot = (float)x87_sub(self->wait_most, self->wait_least);
    self->wait = (float)x87_add(x87_mul(draw_unit(), *slot), self->wait_least);
}

/* thiscall (dt); ret 4; its one caller (0x000D38CC) uses no result */
void sounds_glue_repeating_sound_update(void)
{
    const uint32_t entry = g_esp;
    float *slot = GUEST(float, entry + 4u);
    g_esp = entry - 12u;
    repeating_sound_update(g_ecx, *slot, slot);
    g_esp = entry;
    guest_return(4);
}

/* The time, and the argument; when it plays also the cue's state, the generator, and the slot's
 * set-up for any sound the cue may pick (as cue_claim_ranges: the no-repeat pick breaks down at a
 * multiple of 32 sounds, which is declined). */
int sounds_writes_repeating_sound_update(GuestRange *out, int max)
{
    const RepeatingSound *self = GUEST(const RepeatingSound, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(RepeatingSound, wait), sizeof(float));
    n = add_write_range(out, max, n, g_esp + 4u, sizeof(float));
    if (!self->cue || !(0.0f >= self->wait - *GUEST(const float, g_esp + 4u)))
        return n;

    const CuePick *cue = GUEST(const CuePick, self->cue);
    const uint32_t count = cue->count_mode >> 2, mode = cue->count_mode & 3u;
    uint32_t first = 0, sounds = 1;
    if (count > 1 && mode == MODE_IN_ORDER)
        first = cue->next;
    else if (count > 1 && (mode == MODE_RANDOM || mode == MODE_NO_REPEAT))
        sounds = count;
    if (sounds > 1 && mode == MODE_NO_REPEAT && count % 32u == 0)
        return -1;
    n = add_write_range(out, max, n, self->cue, sizeof(uint32_t));
    n = add_write_range(out, max, n, self->cue + (uint32_t)offsetof(CuePick, next), sizeof(uint8_t));
    n = add_write_range(out, max, n, RNG_VA, sizeof(uint32_t));
    return objects_slot_setup_ranges(out, max, n, g_ecx, &GUEST(const uint32_t, cue->sounds)[first], sounds);
}

/* ---- how loud a sound is by its distance ---- */

#define FADE_CURVE_VA     0x00232A28u        /* 1, 0.338, 0.197, 0.133, 0.061, 0 */
#define FADE_STEPS_INV_VA 0x00228B00u        /* 0.2f */
#define FADE_FLOOR_VA     0x000D41E0u        /* (float); on the x87 */
typedef struct {
    uint8_t unknown_0x00[0x48];
    float   near_distance, far_distance;     /* +0x48 */
} FadedSound;
_Static_assert(offsetof(FadedSound, near_distance) == 0x48, "FadedSound layout");

/* 0x000CFF20: what part of a sound is heard at a distance: all of it up to the near distance, none
 * from the far one on, and in between a curve of five straight pieces:
 *     step = (far - near) / 5,   k = floor((d - near) / step),   x = (d - near - k step) / step
 *     (1 - x) curve[k] + x curve[k + 1]
 * x is left in the argument's slot. */
static float distance_fade(const FadedSound *sound, float *slot)
{
    const float distance = *slot, one = *GUEST(const float, GAME_FLOAT_1_VA);
    const float *curve = GUEST(const float, FADE_CURVE_VA);
    float step, per_step, whole, at;
    uint32_t bits;

    if (sound->near_distance >= distance)
        return one;
    if (!(sound->far_distance > distance))
        return 0.0f;
    step = (sound->far_distance - sound->near_distance) * *GUEST(const float, FADE_STEPS_INV_VA);
    per_step = one / step;
    at = (distance - sound->near_distance) * per_step;
    memcpy(&bits, &at, sizeof bits);
    guest_thiscall(FADE_FLOOR_VA, 0, 1, &bits);
    whole = (float)guest_pop_st0();
    *slot = ((distance - sound->near_distance) - whole * step) * per_step;
    guest_push_st0(whole);
    const int32_t k = (int32_t)guest_thiscall(CRT_FTOL_VA, 0, 0, NULL);
    return (one - *slot) * curve[k] + curve[k + 1] * *slot;
}

/* thiscall (distance); ret 4; the result is on the x87 */
void sounds_glue_distance_fade(void)
{
    const uint32_t entry = g_esp;
    float heard;
    g_esp = entry - 0x14u;
    heard = distance_fade(GUEST(const FadedSound, g_ecx), GUEST(float, entry + 4u));
    g_esp = entry;
    guest_return(4);
    guest_return_st0(heard);
}

int sounds_writes_distance_fade(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(float));
}

/* ---- places that sound different inside ---- */

#define ZONE_POINT_TRANSFORM_VA 0x000D68C0u  /* registers: out, point; (matrix) */
#define CHANNELS_RETARGET_VA    0x000D1DC0u  /* thiscall (channels: a bit each, volume, seconds) */
#define CHANNEL_NAMES_VA        0x00233568u  /* uint32_t[8]: name CRCs */
#define ZONE_CHANNEL_NAME       0x826CBF75u
#define ZONE_FADE_SECONDS       0.5f
#define SOUND_ZONES             64
#define ZONE_CORNER_VA          0x002262E8u  /* -1.0f */
enum { SOUND_CHANNELS = 8 };

typedef struct {
    float    into[4][4];         /* +0x00  world to a box from -1 to 1 each way */
    float    volume;             /* +0x40  below 0: not in use */
    uint32_t reverb;             /* +0x44  its settings, or 0: the usual ones */
    uint8_t  unknown_0x48[8];
} SoundZone;
_Static_assert(sizeof(SoundZone) == 0x50, "SoundZone size");
typedef struct {
    uint8_t   unknown_0x0000[0x2400];
    SoundZone zones[SOUND_ZONES];            /* +0x2400 */
    uint8_t   inside;                        /* +0x3800 */
} SoundZones;
_Static_assert(offsetof(SoundZones, inside) == 0x3800, "SoundZones layout");
typedef struct {
    uint32_t vtable;
    float    ear[3];             /* +0x04 */
    uint8_t  unknown_0x10[0xA00 - 0x10];
    uint32_t usual_reverb;       /* +0xA00  the settings themselves */
} SoundManager;
_Static_assert(offsetof(SoundManager, usual_reverb) == 0xA00, "SoundManager layout");
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t set_reverb; } SoundManagerClass;       /* +0x18  (settings) */

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint8_t  channels;           /* +0x10  passed as a whole word, the rest as the stack had it (kept) */
    uint8_t  rest_of_word[3];
    float    ear[3];             /* +0x14 */
} ZonesFrame;
_Static_assert(offsetof(ZonesFrame, channels) == 0x10, "ZonesFrame layout");
_Static_assert(sizeof(ZonesFrame) == 0x20, "ZonesFrame layout");

/* Fade the one channel the zones act on to `volume`, and give the manager reverb settings, 0 for
 * the usual ones. No channel of that name: none is faded. */
static void zone_apply(uint32_t frame_va, float volume, uint32_t reverb)
{
    const float seconds = ZONE_FADE_SECONDS;
    const uint32_t channels_va = frame_va + (uint32_t)offsetof(ZonesFrame, channels);
    uint32_t arguments[3], manager;
    int channel = 0;

    while (channel < SOUND_CHANNELS && GUEST(const uint32_t, CHANNEL_NAMES_VA)[channel] != ZONE_CHANNEL_NAME)
        channel++;
    GUEST(ZonesFrame, frame_va)->channels = channel < SOUND_CHANNELS ? (uint8_t)(1u << channel) : 0;
    arguments[0] = GUEST_U32(channels_va);
    memcpy(&arguments[1], &volume, sizeof volume);
    memcpy(&arguments[2], &seconds, sizeof seconds);
    guest_thiscall(CHANNELS_RETARGET_VA, GUEST_U32(CUE_MANAGER_GLOBAL_VA), 3, arguments);
    manager = GUEST_U32(CUE_MANAGER_GLOBAL_VA);
    if (!reverb)
        reverb = manager + (uint32_t)offsetof(SoundManager, usual_reverb);
    guest_thiscall(GUEST(const SoundManagerClass, GUEST_U32(manager))->set_reverb, manager, 1, &reverb);
}

static bool zone_holds_ear(uint32_t zone_va, uint32_t frame_va)
{
    const float least = *GUEST(const float, ZONE_CORNER_VA), most = *GUEST(const float, GAME_FLOAT_1_VA);
    const float *ear = GUEST(const ZonesFrame, frame_va)->ear;

    guest_call(ZONE_POINT_TRANSFORM_VA, frame_va + (uint32_t)offsetof(ZonesFrame, ear),
               GUEST_U32(CUE_MANAGER_GLOBAL_VA) + (uint32_t)offsetof(SoundManager, ear), 1, &zone_va);
    for (int axis = 0; axis < 3; axis++)
        if (!(ear[axis] >= least) || !(most >= ear[axis]))
            return false;
    return true;
}

/* 0x000D3730: the sound zones, once a frame: each that the listener is in sets the volume of its
 * channel and the reverb (the last one stays); on leaving the last of them both go back. */
static void sound_zones_update(uint32_t self_va, uint32_t frame_va)
{
    SoundZones *self = GUEST(SoundZones, self_va);
    bool inside = false;

    for (uint32_t i = 0; i < SOUND_ZONES; i++) {
        const SoundZone *zone = &self->zones[i];
        const uint32_t zone_va = self_va + (uint32_t)offsetof(SoundZones, zones) + i * (uint32_t)sizeof(SoundZone);
        if (!(zone->volume >= *GUEST(const float, GAME_FLOAT_0_VA)) || !zone_holds_ear(zone_va, frame_va))
            continue;
        zone_apply(frame_va, zone->volume, zone->reverb);
        inside = true;
        self->inside = true;
    }
    if (inside || !self->inside)
        return;
    zone_apply(frame_va, *GUEST(const float, GAME_FLOAT_1_VA), 0);
    self->inside = false;
}

/* thiscall, no arguments; plain ret; its one caller (0x000D38A0) uses no result. The manager passes
 * the reverb on to the sound hardware: sounds_writes_decline. */
void sounds_glue_sound_zones_update(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(ZonesFrame);
    g_esp = frame;
    sound_zones_update(g_ecx, frame);
    g_esp = entry;
    guest_return(0);
}
