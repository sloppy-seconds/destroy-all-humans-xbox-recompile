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
#include "types/vehicle.h"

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

/* 0x00107C00: play the cue with this name once where the object is, as loud as the second argument says. No name, or
 * no such cue: nothing. */
#define CUE_PLAY_ONCE_VA     0x000D1890u     /* thiscall on the manager (cue, position, loudness); not readable yet */

static void object_cue_play_once(uint32_t object_va, uint32_t name, uint32_t loudness)
{
    if (!name)
        return;
    const uint32_t cue = guest_thiscall(FIND_CUE_VA, GUEST_U32(CUE_MANAGER_GLOBAL_VA), 1, &name);
    if (!cue)
        return;
    const uint32_t play[3] = { cue, object_va + (uint32_t)offsetof(CueEmitter, position), loudness };
    guest_thiscall(CUE_PLAY_ONCE_VA, GUEST_U32(CUE_MANAGER_GLOBAL_VA), 3, play);
}

/* thiscall (name, loudness); ret 8; one saved register; the callers read no result. A sound starts:
 * sounds_writes_decline, as for the next. */
void sounds_glue_object_cue_play_once(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0), loudness = guest_arg(1);
    g_esp = entry - 4u;
    object_cue_play_once(g_ecx, name, loudness);
    g_esp = entry;
    guest_return(8);
}

/* ---- what a vehicle sounds like (VehicleShow, types/vehicle.h): engine, horn, tires ---- */

#define VEHICLE_ABS_VA        0x000D41A0u    /* (float), on the x87 */
#define VEHICLE_CUE_PLAY_VA   0x001089F0u    /* thiscall on an instance (slot, name): the first cue of that name its model
                                              * has that plays; al */
#define OWNER_HAS_CUE_VA      0x00108360u    /* thiscall on an instance (name): its model has a cue of that name; al */
#define VEHICLE_SLOT_STOP_VA  0x000CFCE0u    /* thiscall on a slot (): let it end */
#define VEHICLE_RIDER_VA      0x000326F0u    /* registers: a list of riders, one to leave out -> a rider, or 0 */
#define VEHICLE_ENGINE_FADE_VA 0x0003B350u   /* thiscall (dt, which comes up, which goes down, the name of the first) */
#define CUE_HORN              0xFD76C74Cu    /* "horn", "brakes", "Engine", "engine_moving" */
#define CUE_BRAKES            0xE25FED52u
#define CUE_ENGINE            0x2C22F222u
#define CUE_ENGINE_MOVING     0x5FDF7B42u
#define CUE_TIRES_TURNING     0x78D18509u    /* what it spells is not known */
#define SPEED_STANDING_VA     0x00226178u    /* 0.001f */
#define SPEED_MOVING_VA       0x002262F8u    /* 0.1f */
#define SPEED_BRAKES_VA       0x00228AD8u    /* 2.0f; and the shortest wait for the horn */
#define SPEED_LOUD_VA         0x00228AE0u    /* 10.0f */
#define HARD_BRAKING_VA       0x00228AE8u    /* -7.0f */
#define SHARP_TURN_VA         0x00228B00u    /* 0.2f, radians */
#define FLOAT_THREE_VA        0x00228ADCu    /* 3.0f */
#define VOICE_HAS_PITCH       0x0002u
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t id; } VehicleRider;          /* +0x24 */
_Static_assert(offsetof(VehicleRider, id) == 0x24, "VehicleRider layout");

static double vehicle_abs(float x)
{
    uint32_t bits;
    memcpy(&bits, &x, sizeof bits);
    guest_thiscall(VEHICLE_ABS_VA, 0, 1, &bits);
    return guest_pop_st0();
}

static bool vehicle_cue_play(uint32_t vehicle, uint32_t slot, uint32_t name)
{
    const uint32_t play[2] = { slot, name };
    return (guest_thiscall(VEHICLE_CUE_PLAY_VA, GUEST(const Vehicle, vehicle)->instance, 2, play) & 0xFFu) != 0;
}

/* give a voice its volume at once */
static void voice_set_volume(uint32_t voice, float volume)
{
    uint32_t set[3] = { 0, 0, 0 };
    memcpy(&set[0], &volume, sizeof volume);
    guest_thiscall(RETARGET_VA, voice, 3, set);
}

/* 0x0003AF20: sound the horn now and then, while someone may and the vehicle moves (or its motion has the word at
 * +0x10 set):   wait = 3 u + 2 seconds, u in [0, 1] */
static bool vehicle_horn_is_quiet(const VehicleShow *show)
{
    if (!(GUEST(const Vehicle, show->vehicle)->flags & VEHICLE_FLAG_40))
        return true;
    const VehicleMotion *motion = vehicle_motion(show->vehicle);
    if (!motion->unknown_0x10 && vehicle_abs(motion->speed) <= (double)*GUEST(const float, SPEED_STANDING_VA))
        return true;
    const uint32_t vehicle = show->vehicle, vtable = GUEST(const Vehicle, vehicle)->vtable;
    return !(guest_thiscall(GUEST(const VehicleVtable, vtable)->may_sound_horn, vehicle, 0, NULL) & 0xFFu);
}

static bool vehicle_rider_keeps_quiet(const VehicleShow *show)
{
    const uint32_t vehicle = show->vehicle;
    if (!GUEST(const Vehicle, vehicle)->riders)
        return false;
    const uint32_t rider = guest_call(VEHICLE_RIDER_VA, vehicle + (uint32_t)offsetof(Vehicle, riders), vehicle, 0, NULL);
    return rider && GUEST(const VehicleRider, rider)->id == GUEST(const Vehicle, show->vehicle)->unknown_0x4E8;
}

static void vehicle_horn_step(uint32_t show_va, float dt)
{
    VehicleShow *show = GUEST(VehicleShow, show_va);
    if (vehicle_horn_is_quiet(show) || vehicle_rider_keeps_quiet(show))
        return;
    if (show->horn_wait < *GUEST(const float, GAME_FLOAT_0_VA)) {
        vehicle_cue_play(show->vehicle, show_va + (uint32_t)offsetof(VehicleShow, horn), CUE_HORN);
        guest_thiscall(RNG_UNIT_VA, RNG_VA, 0, NULL);
        const double part = x87_mul(guest_pop_st0(), *GUEST(const float, FLOAT_THREE_VA));
        show->horn_wait = (float)x87_add(part, *GUEST(const float, SPEED_BRAKES_VA));
    }
    show->horn_wait = (float)x87_sub(show->horn_wait, dt);
}

/* thiscall (dt), ret 4; a local and one saved register; the one caller reads no result. Starting a sound:
 * sounds_writes_decline, and so for the rest here. */
void sounds_glue_vehicle_horn_step(void)
{
    const uint32_t entry = g_esp;
    const float dt = *GUEST(const float, entry + 4u);
    g_esp = entry - 8u;
    vehicle_horn_step(g_ecx, dt);
    g_esp = entry;
    guest_return(4);
}

/* 0x0003B020: the brakes and the tires. After six steps of slowing down in a row the vehicle counts as braking, and
 * after as many of not doing so it no longer does; its lights are told either time. The tires sound in a sharp turn
 * and under hard braking, both only when fast; otherwise what sounded dies away, 2 a second. */
#define EVENT_BRAKES_ON_LIT   0x616D1F77u    /* events, by whether the lights are on; what they spell is not known */
#define EVENT_BRAKES_ON       0x62140E5Fu
#define EVENT_BRAKES_OFF_LIT  0x48E7241Cu
#define EVENT_BRAKES_OFF      0x3CB52AC5u
enum { BRAKING_STEPS = 6 };

static void vehicle_event(uint32_t vehicle_va, uint32_t name)
{
    const uint32_t event[6] = { name, 0, 0, 0, 1, 0 };
    const uint32_t vtable = GUEST(const Vehicle, vehicle_va)->vtable;
    guest_thiscall(GUEST(const VehicleVtable, vtable)->event, vehicle_va, 6, event);
}

static void vehicle_brakes_step(VehicleShow *show, const VehicleMotion *motion)
{
    const float zero = *GUEST(const float, GAME_FLOAT_0_VA);
    if (motion->speed > zero && motion->acceleration < zero) {
        show->braking_steps++;
        if (show->braking_steps > BRAKING_STEPS)
            show->braking_steps = BRAKING_STEPS;
        if (!show->is_braking && show->braking_steps == BRAKING_STEPS) {
            show->is_braking = 1;
            vehicle_event(show->vehicle, show->lights_on ? EVENT_BRAKES_ON_LIT : EVENT_BRAKES_ON);
        }
    } else {
        show->braking_steps--;
        if (show->braking_steps < 0)
            show->braking_steps = 0;
        if (show->is_braking == 1 && show->braking_steps == 0) {
            show->is_braking = 0;
            vehicle_event(show->vehicle, show->lights_on == 1 ? EVENT_BRAKES_OFF_LIT : EVENT_BRAKES_OFF);
        }
    }
}

static void vehicle_tires_sound(uint32_t show_va, uint32_t name)
{
    VehicleShow *show = GUEST(VehicleShow, show_va);
    if (show->tires_sound == name)
        return;
    show->tires_sound = name;
    vehicle_cue_play(show->vehicle, show_va + (uint32_t)offsetof(VehicleShow, tires), name);
    if (show->tires.playing)
        voice_set_volume(show->tires.playing, 1.0f);
}

/* `value`: the argument's place, where the original works the volume out: volume - 2 dt, kept within 0 to 1 */
static void vehicle_tires_die_away(uint32_t show_va, float *value)
{
    VehicleShow *show = GUEST(VehicleShow, show_va);
    if (show->tires.playing) {
        const float zero = *GUEST(const float, GAME_FLOAT_0_VA), one = *GUEST(const float, GAME_FLOAT_1_VA);
        *value = (float)x87_sub(GUEST(const Voice, show->tires.playing)->volume, x87_add(*value, *value));
        if (!(zero < *value))
            *value = zero;
        else if (*value > one)
            *value = 1.0f;
        if (*value == zero)
            guest_thiscall(VEHICLE_SLOT_STOP_VA, show_va + (uint32_t)offsetof(VehicleShow, tires), 0, NULL);
        else
            voice_set_volume(show->tires.playing, *value);
    }
    show->tires_sound = 0;
}

static void vehicle_tires_step(uint32_t show_va, float *dt)
{
    VehicleShow *show = GUEST(VehicleShow, show_va);
    const VehicleMotion *motion = vehicle_motion(show->vehicle);
    const float loud = *GUEST(const float, SPEED_LOUD_VA);
    vehicle_brakes_step(show, motion);
    if (motion->speed > loud && vehicle_abs(motion->steering) > (double)*GUEST(const float, SHARP_TURN_VA)) {
        vehicle_tires_sound(show_va, CUE_TIRES_TURNING);
    } else if (show->is_braking == 1 && motion->speed > *GUEST(const float, SPEED_BRAKES_VA)
               && motion->acceleration < *GUEST(const float, HARD_BRAKING_VA)) {
        if (motion->speed > loud)
            vehicle_tires_sound(show_va, CUE_BRAKES);
    } else {
        vehicle_tires_die_away(show_va, dt);
    }
}

/* thiscall (dt, whose place is stored into), ret 4; a local and three saved registers; the one caller reads no
 * result */
void sounds_glue_vehicle_tires_step(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    vehicle_tires_step(g_ecx, GUEST(float, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* 0x0003B490: the engine: one sound standing and one moving, if the type has both, faded into each other; none for a
 * wreck. Both follow the vehicle, higher the faster it goes:   pitch = 3 speed / top speed */
static void vehicle_engine_choose(uint32_t show_va, float speed, uint32_t dt_bits)
{
    VehicleShow *show = GUEST(VehicleShow, show_va);
    const uint32_t engine = show_va + (uint32_t)offsetof(VehicleShow, engine);
    const uint32_t health = show->vehicle + (uint32_t)offsetof(Vehicle, health);
    const uint32_t is_gone = GUEST(const VehicleHealthVtable, GUEST_U32(health))->is_gone;
    if (guest_thiscall(is_gone, health, 0, NULL) & 0xFFu) {
        for (uint32_t i = 0; i < VEHICLE_ENGINE_SOUNDS; i++)
            if (show->engine[i].playing)
                guest_thiscall(VEHICLE_SLOT_STOP_VA, engine + i * (uint32_t)sizeof(VoiceSlot), 0, NULL);
    } else if (!show->has_engine[1]) {
        if (!show->engine[0].playing)
            vehicle_cue_play(show->vehicle, engine, CUE_ENGINE);
    } else {
        const bool moves = speed > *GUEST(const float, SPEED_MOVING_VA);
        const uint32_t fade[4] = { dt_bits, moves ? 1u : 0u, moves ? 0u : 1u, moves ? CUE_ENGINE_MOVING : CUE_ENGINE };
        guest_thiscall(VEHICLE_ENGINE_FADE_VA, show_va, 4, fade);
    }
}

static void vehicle_engine_follow(uint32_t show_va, uint32_t which, float pitch)
{
    VehicleShow *show = GUEST(VehicleShow, show_va);
    const VoiceSlot *slot = &show->engine[which];
    Voice *voice = GUEST(Voice, slot->playing);
    if (!slot->playing)
        return;
    voice->flags |= VOICE_HAS_PITCH;
    voice->pitch = pitch;
    const uint32_t position = GUEST(const Vehicle, show->vehicle)->instance + (uint32_t)offsetof(VehicleInstance, position);
    guest_thiscall(SLOT_SET_POSITION_VA,
                   show_va + (uint32_t)offsetof(VehicleShow, engine) + which * (uint32_t)sizeof(VoiceSlot), 1, &position);
    const VehicleMotion *motion = vehicle_motion(show->vehicle);
    GUEST(Voice, slot->playing)->velocity = motion->velocity;
    voice_set_volume(slot->playing, show->engine_volume[which]);
}

static void vehicle_engine_step(uint32_t show_va, float *dt)
{
    const VehicleShow *show = GUEST(const VehicleShow, show_va);
    const float speed = vehicle_motion(show->vehicle)->speed;
    uint32_t dt_bits;
    memcpy(&dt_bits, dt, sizeof dt_bits);
    vehicle_engine_choose(show_va, speed, dt_bits);
    const VehicleType *type = GUEST(const VehicleType, GUEST(const Vehicle, show->vehicle)->type);
    *dt = (float)x87_mul(x87_div(speed, type->top_speed), *GUEST(const float, FLOAT_THREE_VA));
    for (uint32_t i = 0; i < VEHICLE_ENGINE_SOUNDS; i++)
        vehicle_engine_follow(show_va, i, *dt);
}

/* thiscall (dt; the pitch is left in its place), ret 4; a local and four saved registers; the one caller reads no
 * result */
void sounds_glue_vehicle_engine_step(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 20u;
    vehicle_engine_step(g_ecx, GUEST(float, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* 0x0003A940: start what a vehicle shows afresh: two effects at named places of its model, nothing shown yet; which
 * engine sounds its model has; and nothing sounding. */
#define EXHAUST_PLACE_FIRST   0xAACAC23Bu    /* what they spell is not known */
#define EXHAUST_PLACE_SECOND  0xA789E4E2u

static uint8_t vehicle_has_cue(const VehicleShow *show, uint32_t name)
{
    return (uint8_t)guest_thiscall(OWNER_HAS_CUE_VA, GUEST(const Vehicle, show->vehicle)->instance, 1, &name);
}

static void vehicle_show_start(uint32_t show_va)
{
    VehicleShow *show = GUEST(VehicleShow, show_va);
    const uint32_t engine = show_va + (uint32_t)offsetof(VehicleShow, engine);
    show->exhaust[0].shown = 0;
    show->exhaust[0].place = EXHAUST_PLACE_FIRST;
    show->exhaust[1].shown = 0;
    show->exhaust[1].place = EXHAUST_PLACE_SECOND;
    show->has_engine[0] = vehicle_has_cue(show, CUE_ENGINE);
    show->has_engine[1] = vehicle_has_cue(show, CUE_ENGINE_MOVING);
    for (uint32_t i = 0; i < VEHICLE_ENGINE_SOUNDS; i++)
        if (show->engine[i].playing)
            guest_thiscall(VEHICLE_SLOT_STOP_VA, engine + i * (uint32_t)sizeof(VoiceSlot), 0, NULL);
    if (show->tires.playing)
        guest_thiscall(VEHICLE_SLOT_STOP_VA, show_va + (uint32_t)offsetof(VehicleShow, tires), 0, NULL);
}

/* thiscall, plain ret (one way out is a tail jump); three saved registers; the callers, two constructors, read no
 * result */
void sounds_glue_vehicle_show_start(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    vehicle_show_start(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* ---- a cue a character or a vehicle repeats: asked for a number of times, with waits between ---- */

#define REPEAT_GATE_GLOBAL_VA 0x0025AB70u
#define REPEAT_GATE_ASK_VA    0x0003C370u    /* thiscall on it (CueRequest *): false while that name is resting; al */
#define RNG_BETWEEN_VA        0x000D4300u    /* rng_in_range_float (rng.c): thiscall (float[2]), on the x87 */
#define RNG_BETWEEN_INT_VA    0x000D4350u    /* rng_in_range_int (rng.c): thiscall (int32_t[2]) */
enum { REQUEST_AT_ONCE = 0x2, REQUEST_REPLACES = 0x2, REQUEST_ASKS_FIRST = 0x8 };      /* CueRequest.flags */
typedef struct {
    uint32_t name;               /* +0x00  hash */
    int32_t  times[2];           /* +0x04  how often: from, to */
    float    first_wait[2];      /* +0x0C  seconds: from, to */
    uint32_t wait[2];            /* +0x14  floats: the same between two */
    uint32_t flags;              /* +0x1C */
    uint32_t rests;              /* +0x20  not 0: the name rests for everyone after it was played */
    float    rest[2];            /* +0x24  seconds: from, to */
} CueRequest;
_Static_assert(sizeof(CueRequest) == 0x2C, "CueRequest size");
typedef struct {
    uint32_t   owner;            /* +0x00  CueOwner * */
    uint8_t    is_on;            /* +0x04 */
    uint8_t    unknown_0x05[3];
    VoiceSlot  slot;             /* +0x08 */
    int32_t    played;           /* +0x10 */
    uint32_t   name;             /* +0x14 */
    int32_t    times;            /* +0x18 */
    float      wait_left;        /* +0x1C */
    uint32_t   wait[2];          /* +0x20 */
    uint32_t   flags;            /* +0x28 */
    CueRequest request;          /* +0x2C */
} CueRepeater;
_Static_assert(offsetof(CueRepeater, slot) == 0x08, "CueRepeater layout");
_Static_assert(offsetof(CueRepeater, wait) == 0x20, "CueRepeater layout");
_Static_assert(offsetof(CueRepeater, request) == 0x2C, "CueRepeater layout");
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t place;              /* +0x18  a part with its own vtable: () -> position */
    uint8_t  unknown_0x1C[0x0C];
    uint32_t instance;           /* +0x28 */
    uint8_t  unknown_0x2C[0x94];
    uint32_t body;               /* +0xC0  the same: OwnerBodyVtable */
} CueOwner;
_Static_assert(offsetof(CueOwner, instance) == 0x28, "CueOwner layout");
_Static_assert(offsetof(CueOwner, body) == 0xC0, "CueOwner layout");
typedef struct { uint32_t position; } OwnerPlaceVtable;                             /* +0x00 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t velocity; } OwnerBodyVtable;  /* +0x18  (where to put it) */
_Static_assert(offsetof(OwnerBodyVtable, velocity) == 0x18, "OwnerBodyVtable layout");

static bool cue_request_may_play(uint32_t request_va)
{
    return (guest_thiscall(REPEAT_GATE_ASK_VA, GUEST_U32(REPEAT_GATE_GLOBAL_VA), 1, &request_va) & 0xFFu) != 0;
}

static float cue_wait_drawn(uint32_t range_va)
{
    guest_thiscall(RNG_BETWEEN_VA, RNG_VA, 1, &range_va);
    return (float)guest_pop_st0();
}

/* have what plays be where its owner is and move as he does; `velocity_va` is a local for it */
static void cue_repeater_follow(uint32_t self, uint32_t velocity_va)
{
    const CueRepeater *repeater = GUEST(const CueRepeater, self);
    const uint32_t place = repeater->owner + (uint32_t)offsetof(CueOwner, place);
    const uint32_t position = guest_thiscall(GUEST(const OwnerPlaceVtable, GUEST_U32(place))->position, place, 0, NULL);
    guest_thiscall(SLOT_SET_POSITION_VA, self + (uint32_t)offsetof(CueRepeater, slot), 1, &position);
    const uint32_t body = repeater->owner + (uint32_t)offsetof(CueOwner, body);
    guest_thiscall(GUEST(const OwnerBodyVtable, GUEST_U32(body))->velocity, body, 1, &velocity_va);
    GUEST(Voice, repeater->slot.playing)->velocity = *GUEST(const VoiceVector, velocity_va);
}

static bool cue_repeater_play(uint32_t self)
{
    const CueRepeater *repeater = GUEST(const CueRepeater, self);
    const uint32_t play[2] = { self + (uint32_t)offsetof(CueRepeater, slot), repeater->name };
    return (guest_thiscall(VEHICLE_CUE_PLAY_VA, GUEST(const CueOwner, repeater->owner)->instance, 2, play) & 0xFFu) != 0;
}

/* 0x0003BFF0: go on: follow the owner while it sounds; else wait, and play it again until it was played as often as
 * asked. The next wait is drawn before it is known whether it may play. */
static void cue_repeater_step(uint32_t self, float dt, uint32_t velocity_va)
{
    CueRepeater *repeater = GUEST(CueRepeater, self);
    if (!repeater->is_on)
        return;
    if (repeater->slot.playing) {
        cue_repeater_follow(self, velocity_va);
        return;
    }
    if (repeater->played >= repeater->times) {
        repeater->is_on = 0;
        return;
    }
    const double left = x87_sub(repeater->wait_left, dt);
    repeater->wait_left = (float)left;
    if (!(left <= *GUEST(const float, GAME_FLOAT_0_VA)))
        return;
    repeater->played++;
    repeater->wait_left = cue_wait_drawn(self + (uint32_t)offsetof(CueRepeater, wait));
    if (repeater->request.rests && !cue_request_may_play(self + (uint32_t)offsetof(CueRepeater, request)))
        return;
    if (cue_repeater_play(self))
        cue_repeater_follow(self, velocity_va);
}

/* thiscall (dt), ret 4; the velocity is a local, below it one or two saved registers; no caller reads a result */
void sounds_glue_cue_repeater_step(void)
{
    const uint32_t entry = g_esp, velocity_va = entry - (uint32_t)sizeof(VoiceVector);
    const float dt = *GUEST(const float, entry + 4u);
    g_esp = velocity_va - 4u;
    cue_repeater_step(g_ecx, dt, velocity_va);
    g_esp = entry;
    guest_return(4);
}

/* 0x0003C120: ask for a cue to be repeated: not when the owner's model has none of that name, when it rests, or when it
 * is what sounds now. The request is copied; one with no first wait plays at once if it says so. */
static bool cue_repeater_takes(uint32_t self, uint32_t request_va)
{
    const CueRepeater *repeater = GUEST(const CueRepeater, self);
    const CueRequest *request = GUEST(const CueRequest, request_va);
    const uint32_t instance = GUEST(const CueOwner, repeater->owner)->instance, name = request->name;
    if (!(guest_thiscall(OWNER_HAS_CUE_VA, instance, 1, &name) & 0xFFu))
        return false;
    if ((request->flags & REQUEST_ASKS_FIRST) && request->rests && !cue_request_may_play(request_va))
        return false;
    if (repeater->slot.playing) {
        if (request->name == repeater->name)
            return false;
        if (request->flags & REQUEST_REPLACES)
            guest_thiscall(VEHICLE_SLOT_STOP_VA, self + (uint32_t)offsetof(CueRepeater, slot), 0, NULL);
    }
    return true;
}

static void cue_repeater_ask(uint32_t self, uint32_t request_va, uint32_t velocity_va)
{
    CueRepeater *repeater = GUEST(CueRepeater, self);
    const CueRequest *request = GUEST(const CueRequest, request_va);
    const uint32_t times_va = request_va + (uint32_t)offsetof(CueRequest, times);
    if (!cue_repeater_takes(self, request_va))
        return;
    repeater->request = *request;
    repeater->played = 0;
    repeater->name = request->name;
    repeater->wait_left = cue_wait_drawn(request_va + (uint32_t)offsetof(CueRequest, first_wait));
    repeater->times = (int32_t)guest_thiscall(RNG_BETWEEN_INT_VA, RNG_VA, 1, &times_va);
    repeater->wait[0] = request->wait[0];
    repeater->wait[1] = request->wait[1];
    repeater->flags = request->flags;
    repeater->is_on = 1;
    if (!(repeater->request.flags & REQUEST_AT_ONCE) || !(repeater->wait_left == *GUEST(const float, GAME_FLOAT_0_VA)))
        return;
    if (repeater->request.rests && !cue_request_may_play(self + (uint32_t)offsetof(CueRepeater, request)))
        return;
    if (!cue_repeater_play(self))
        return;
    repeater->played++;
    repeater->wait_left = cue_wait_drawn(self + (uint32_t)offsetof(CueRepeater, wait));
    cue_repeater_follow(self, velocity_va);
}

/* thiscall (CueRequest *), ret 4; the velocity is a local, below it two, then four saved registers; no caller reads a
 * result */
void sounds_glue_cue_repeater_ask(void)
{
    const uint32_t entry = g_esp, velocity_va = entry - (uint32_t)sizeof(VoiceVector), request = guest_arg(0);
    g_esp = velocity_va - 16u;
    cue_repeater_ask(g_ecx, request, velocity_va);
    g_esp = entry;
    guest_return(4);
}

/* 0x00107CC0: start the cue with this name on an object's sound handle and put the handle where the object is.
 * Returns whether it started. */
#define HANDLE_START_CUE_VA  0x000D01D0u     /* thiscall on the handle (cue) -> bool; not readable yet */
#define HANDLE_PLACE_VA      0x000D0190u     /* thiscall on the handle (position): positioned_handle_set */

static bool object_cue_start(uint32_t object_va, uint32_t handle_va, uint32_t name)
{
    if (!name)
        return false;
    const uint32_t cue = guest_thiscall(FIND_CUE_VA, GUEST_U32(CUE_MANAGER_GLOBAL_VA), 1, &name);
    if (!cue || !(guest_thiscall(HANDLE_START_CUE_VA, handle_va, 1, &cue) & 0xFFu))
        return false;
    const uint32_t position_va = object_va + (uint32_t)offsetof(CueEmitter, position);
    guest_thiscall(HANDLE_PLACE_VA, handle_va, 1, &position_va);
    return true;
}

/* thiscall (handle, name, a third that is not read); ret 0xC; two saved registers; al */
void sounds_glue_object_cue_start(void)
{
    const uint32_t entry = g_esp, handle = guest_arg(0), name = guest_arg(1);
    g_esp = entry - 8u;
    g_eax = object_cue_start(g_ecx, handle, name);
    g_esp = entry;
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

/* ---- a cue played once ---- */

int objects_pool_take_ranges(GuestRange *out, int max, int n, uint32_t pool_va, const uint32_t *sounds, uint32_t count);  /* objects.c */
#define POSITIONED_START_VA 0x000D1970u      /* thiscall on the pool (sound, position, level, value) */

/* 0x000D1890: play one of a cue's sounds at a place, once, with the cue's own random values: the level
 * asked for is multiplied by a random fraction. The first random value is left in the cue argument's
 * slot (kept). Returns what starting it does. */
static uint32_t cue_play_at(uint32_t pool_va, uint32_t cue, uint32_t position, float level, uint32_t *slot)
{
    const uint32_t sound = guest_thiscall(CUE_PICK_VA, cue, 0, NULL);
    float value;

    guest_thiscall(CUE_SPREAD_VA, cue, 0, NULL);
    value = (float)guest_pop_st0();
    memcpy(slot, &value, sizeof value);
    guest_thiscall(CUE_FLOOR_BLEND_VA, cue, 0, NULL);
    value = (float)x87_mul(guest_pop_st0(), level);
    uint32_t arguments[4] = { sound, position, 0, *slot };
    memcpy(&arguments[2], &value, sizeof value);
    return guest_thiscall(POSITIONED_START_VA, pool_va, 4, arguments);
}

/* thiscall (cue, position, level: a float); ret 12; three saved registers; 0x00107C00 hands the result on */
void sounds_glue_cue_play_at(void)
{
    const uint32_t entry = g_esp, cue = guest_arg(0), position = guest_arg(1);
    const float level = *GUEST(const float, entry + 12u);
    g_esp = entry - 12u;
    g_eax = cue_play_at(g_ecx, cue, position, level, GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    guest_return(12);
}

/* The slot, the cue's state and the generator, and the pool object for any sound the cue may pick; the
 * no-repeat pick is declined at a multiple of 32 sounds, as for repeating_sound_update. */
int sounds_writes_cue_play_at(GuestRange *out, int max)
{
    const uint32_t cue_va = guest_arg(0);
    const CuePick *cue = GUEST(const CuePick, cue_va);
    const uint32_t count = cue->count_mode >> 2, mode = cue->count_mode & 3u;
    uint32_t first = 0, sounds = 1;
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));

    if (count > 1 && mode == MODE_IN_ORDER)
        first = cue->next;
    else if (count > 1 && (mode == MODE_RANDOM || mode == MODE_NO_REPEAT))
        sounds = count;
    if (sounds > 1 && mode == MODE_NO_REPEAT && count % 32u == 0)
        return -1;
    n = add_write_range(out, max, n, cue_va, sizeof(uint32_t));
    n = add_write_range(out, max, n, cue_va + (uint32_t)offsetof(CuePick, next), sizeof(uint8_t));
    n = add_write_range(out, max, n, RNG_VA, sizeof(uint32_t));
    return objects_pool_take_ranges(out, max, n, g_ecx, &GUEST(const uint32_t, cue->sounds)[first], sounds);
}

/* 0x00113E60: the director of the level's music plays a cue of that name: one of its sounds, changed to over
 * `fade` seconds, which it remembers; with no such cue the music there is dies away in a second. */
#define MUSIC_CHANGE_VA   0x000D3B00u        /* thiscall (sound, fade, wait, start) */
#define MUSIC_FADE_OUT_VA 0x000D3C30u        /* thiscall (seconds) */
typedef struct { uint8_t unknown_0x00[0xA8]; uint32_t fade; } MusicDirector;             /* +0xA8  a float, as bits */
_Static_assert(offsetof(MusicDirector, fade) == 0xA8, "MusicDirector layout");

static void music_play_cue(MusicDirector *director, uint32_t name, const uint32_t how[3])
{
    static const float k_one_second = 1.0f;
    uint32_t seconds;
    const uint32_t pool = GUEST_U32(CUE_MANAGER_GLOBAL_VA);
    const uint32_t cue = guest_thiscall(FIND_CUE_VA, pool, 1, &name);
    if (!cue) {
        memcpy(&seconds, &k_one_second, sizeof seconds);
        guest_thiscall(MUSIC_FADE_OUT_VA, pool, 1, &seconds);
        return;
    }
    director->fade = how[0];
    const uint32_t args[4] = { guest_thiscall(CUE_PICK_VA, cue, 0, NULL), how[0], how[1], how[2] };
    guest_thiscall(MUSIC_CHANGE_VA, pool, 4, args);
}

/* thiscall (cue's name; fade, wait and start: floats, handed on as they came); ret 16; two saved registers;
 * no caller reads a result. Sounds start and stop: sounds_writes_decline. */
void sounds_glue_music_play_cue(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0), how[3] = { guest_arg(1), guest_arg(2), guest_arg(3) };
    g_esp = entry - 8u;
    music_play_cue(GUEST(MusicDirector, g_ecx), name, how);
    g_esp = entry;
    guest_return(16);
}

/* 0x00108360, 0x00108960, 0x001089F0: the cues a model has for something that happens to it, by the event's
 * name: is there one; play them all where the object is; play the first that will from a slot. The table at
 * [0x00278A50] finds a model's own table by the model's name, and that one a list of cues. */
#define MODEL_CUES_PLACE_VA    0x00278A50u
#define MODEL_CUES_FIND_VA     0x0010E3F0u   /* thiscall (model's name) -> its table, or 0 */
#define EVENT_CUES_FIND_VA     0x0019E730u   /* thiscall (event) -> its list; an empty one when there is none */
#define CUE_PLAY_AT_VA         0x000D1890u   /* thiscall (cue, position, level) */
#define CUE_PLAY_FROM_VA       0x00107C40u   /* thiscall (slot, name, 0) -> al */
typedef struct { uint32_t name; } NamedCue;
typedef struct { uint32_t count, cues[]; } EventCues;                                      /* NamedCue *[] */
typedef struct { uint8_t unknown_0x00[4]; uint32_t name; } SoundingModel;                  /* +0x04 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t model; } SoundingNode;               /* +0x18 */
typedef struct { uint32_t node; } SoundingInstance;          /* what is a CueEmitter too */
_Static_assert(offsetof(SoundingNode, model) == 0x18, "SoundingNode layout");

/* the address of the list, or 0 with no event or no table for the model */
static uint32_t event_cues_find(const SoundingInstance *instance, uint32_t event)
{
    if (!event)
        return 0;
    const uint32_t model = GUEST(const SoundingNode, instance->node)->model;
    const uint32_t model_name = model ? GUEST(const SoundingModel, model)->name : 0;
    const uint32_t events = guest_thiscall(MODEL_CUES_FIND_VA, GUEST_U32(MODEL_CUES_PLACE_VA), 1, &model_name);
    return events ? guest_thiscall(EVENT_CUES_FIND_VA, events, 1, &event) : 0;
}

static bool has_cue_for(const SoundingInstance *instance, uint32_t event)
{
    const uint32_t cues = event_cues_find(instance, event);
    return cues && GUEST(const EventCues, cues)->count != 0;
}

/* the count is read again after every cue */
static void cues_play_all(uint32_t instance_va, uint32_t event, uint32_t level)
{
    const uint32_t cues_va = event_cues_find(GUEST(const SoundingInstance, instance_va), event);
    if (!cues_va)
        return;
    const EventCues *cues = GUEST(const EventCues, cues_va);
    for (uint32_t i = 0; i != cues->count; i++) {
        const uint32_t name = GUEST(const NamedCue, cues->cues[i])->name;
        const uint32_t cue = name ? guest_thiscall(FIND_CUE_VA, GUEST_U32(CUE_MANAGER_GLOBAL_VA), 1, &name) : 0;
        if (cue) {
            const uint32_t args[3] = { cue, instance_va + (uint32_t)offsetof(CueEmitter, position), level };
            guest_thiscall(CUE_PLAY_AT_VA, GUEST_U32(CUE_MANAGER_GLOBAL_VA), 3, args);
        }
    }
}

static bool cue_play_first(uint32_t instance_va, uint32_t slot, uint32_t event)
{
    const uint32_t cues_va = event_cues_find(GUEST(const SoundingInstance, instance_va), event);
    if (!cues_va)
        return false;
    const EventCues *cues = GUEST(const EventCues, cues_va);
    for (uint32_t i = 0; i != cues->count; i++) {
        const uint32_t args[3] = { slot, GUEST(const NamedCue, cues->cues[i])->name, 0 };
        if (guest_thiscall(CUE_PLAY_FROM_VA, instance_va, 3, args) & 0xFFu)
            return true;
    }
    return false;
}

/* thiscall (event); ret 4; one saved register; al. Only reads. */
void sounds_glue_has_cue_for(void)
{
    const uint32_t entry = g_esp, event = guest_arg(0);
    g_esp = entry - 4u;
    const bool has = has_cue_for(GUEST(const SoundingInstance, g_ecx), event);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (has ? 1u : 0u);
    guest_return(4);
}

int sounds_writes_has_cue_for(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* thiscall (event, level: a float); ret 8; four saved registers; no caller reads a result. As many sounds
 * start as there are cues: sounds_writes_decline, for the next one too. */
void sounds_glue_cues_play_all(void)
{
    const uint32_t entry = g_esp, event = guest_arg(0), level = guest_arg(1);
    g_esp = entry - 16u;
    cues_play_all(g_ecx, event, level);
    g_esp = entry;
    guest_return(8);
}

/* thiscall (slot, event); ret 8; four saved registers; al = one plays */
void sounds_glue_cue_play_first(void)
{
    const uint32_t entry = g_esp, slot = guest_arg(0), event = guest_arg(1);
    g_esp = entry - 16u;
    const bool plays = cue_play_first(g_ecx, slot, event);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (plays ? 1u : 0u);
    guest_return(8);
}

/* ---- streamed sounds: flushing and destroying ---- */

typedef struct { uint32_t unknown_0x00, release; } SoundStreamRelease;                         /* +0x04: stdcall (stream) */
#define STREAMED_SOUND_VTABLE        0x00233530u
#define STREAMED_SOUND_SECOND_VTABLE 0x0023352Cu     /* at +0x08 */
#define STREAMED_SOUND_BASE_VTABLE   0x00233494u
#define SOUND_FREE_VA                0x0006B710u     /* (block) */
enum { STREAM_FLUSHED = 0x04 };
/* the same object as StreamedSound, with what only its destructor uses */
typedef struct {
    uint32_t vtable, busy;
    uint32_t second_vtable;      /* +0x08 */
    uint32_t stream;             /* +0x0C */
    uint8_t  unknown_0x10[0x34];
    uint32_t block;              /* +0x44  its own, or 0 */
} StreamedSoundParts;
_Static_assert(offsetof(StreamedSoundParts, stream) == offsetof(StreamedSound, stream), "StreamedSoundParts layout");
_Static_assert(offsetof(StreamedSoundParts, block) == 0x44, "StreamedSoundParts layout");

static void sound_stream_flush(uint32_t stream)
{
    const uint32_t vtable = GUEST_U32(stream);
    guest_thiscall(GUEST(const SoundStreamVtable, vtable)->flush, vtable, 1, &stream);
}

/* 0x000D2D30 (slot +0x0C of the vtable 0x00233530): stop a streamed sound: drop what its stream still
 * has to play. */
static void streamed_sound_flush(StreamedSound *sound)
{
    sound_stream_flush(sound->stream);
    sound->flags |= STREAM_FLUSHED;
    sound->busy = 0;
}

/* thiscall, one argument (not read); ret 4; one saved register; no result. The sound library's methods:
 * sounds_writes_decline, and so for the next. */
void sounds_glue_streamed_sound_flush(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    streamed_sound_flush(GUEST(StreamedSound, g_ecx));
    g_esp = entry;
    guest_return(4);
}

/* 0x000D31D0 (slot +0x00 of the same): the deleting destructor: flush and release the stream, if there is
 * one, free the block, become the base class, and free the object if asked. Returns the object. */
static uint32_t streamed_sound_delete(uint32_t self, uint32_t flags)
{
    StreamedSoundParts *sound = GUEST(StreamedSoundParts, self);

    sound->vtable = STREAMED_SOUND_VTABLE;
    sound->second_vtable = STREAMED_SOUND_SECOND_VTABLE;
    if (sound->stream) {
        sound_stream_flush(sound->stream);
        const uint32_t stream = sound->stream, vtable = GUEST_U32(stream);
        guest_call(GUEST(const SoundStreamRelease, vtable)->release, 0, vtable, 1, &stream);
        sound->stream = 0;
    }
    if (sound->block) {
        const uint32_t block = sound->block;
        guest_thiscall(SOUND_FREE_VA, 0, 1, &block);
    }
    sound->vtable = STREAMED_SOUND_BASE_VTABLE;
    if (flags & 1u)
        guest_thiscall(SOUND_FREE_VA, 0, 1, &self);
    return self;
}

/* thiscall (flags: a byte); ret 4; one saved register */
void sounds_glue_streamed_sound_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = streamed_sound_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

/* ---- voices: a playing sound on the sound hardware ----
 *
 * The manager gives each audible sound one of 48 voices. A voice is an object of one of two classes with
 * the same methods: a whole sound in one buffer (vtable 0x002334B4, "buffer voice" below) or one read from
 * the disc piece by piece (0x00233530, StreamedSound above). The methods: +0x00 delete, +0x04 start,
 * +0x08 update, +0x0C stop, +0x14 is it busy, +0x1C was it made. */

#define VOICE_POSITIONED 3u                  /* VoiceSound.mode: heard from a place */
#define ROLLOFF_POINTS   6u
#define SET_LATER        1u                  /* DS3D_DEFERRED: takes effect with the frame's commit */
#define MIX_FREQUENCY_SCALE_VA 0x002334D4u   /* about 0.000176: a frequency -> the release time */
#define FORMAT_CHANNELS_MONO 1u

typedef struct { uint32_t count, bins; } SoundMixBins;                                 /* bins -> {bin, volume}[] */
typedef struct {
    SoundMixBins mix;            /* +0x00  for a sound without a place */
    uint32_t format;             /* +0x08  SoundWaveFormat * */
    uint32_t file_key;           /* +0x0C  a streamed sound's file */
    uint32_t data, data_bytes;   /* +0x10, +0x14  a whole sound's samples */
} SoundBankEntry;
_Static_assert(sizeof(SoundBankEntry) == 0x18, "SoundBankEntry size");

typedef struct {
    uint8_t  unknown_0x00[6];
    uint16_t frequency;          /* +0x06 */
    uint8_t  unknown_0x08[2];
    uint8_t  flags;              /* +0x0A  SOUND_BANK_LOOPS */
    uint8_t  unknown_0x0B[9];
    SoundBankEntry entry[];      /* +0x14 */
} SoundBank;
_Static_assert(offsetof(SoundBank, frequency) == 0x06, "SoundBank layout");
_Static_assert(offsetof(SoundBank, flags) == 0x0A, "SoundBank layout");
_Static_assert(offsetof(SoundBank, entry) == 0x14, "SoundBank layout");
enum { SOUND_BANK_LOOPS = 0x01 };

typedef struct {
    uint16_t unknown_0x00;
    uint16_t channels;           /* +0x02 */
    uint8_t  unknown_0x04[8];
    uint16_t block_bytes;        /* +0x0C  the samples come in blocks of this size */
} SoundWaveFormat;
_Static_assert(offsetof(SoundWaveFormat, block_bytes) == 0x0C, "SoundWaveFormat layout");

/* What a voice reads of its sound (the same object as PlayingSound). The floats as bits: they are only
 * passed on. */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t position[3];        /* +0x04 */
    uint32_t velocity[3];        /* +0x10 */
    uint8_t  unknown_0x1C[0x24];
    uint32_t bank;               /* +0x40  SoundBank * */
    uint16_t mode;               /* +0x44 */
    uint8_t  unknown_0x46[2];
    uint32_t near_distance;      /* +0x48 */
    uint32_t far_distance;       /* +0x4C */
    uint32_t unknown_0x50;
    int32_t  pitch;              /* +0x54 */
} VoiceSound;
_Static_assert(offsetof(VoiceSound, velocity) == offsetof(PlayingSound, position) + 0x0C, "VoiceSound layout");
_Static_assert(offsetof(VoiceSound, bank) == 0x40, "VoiceSound layout");
_Static_assert(offsetof(VoiceSound, mode) == offsetof(PlayingSound, mode), "VoiceSound layout");
_Static_assert(offsetof(VoiceSound, near_distance) == 0x48, "VoiceSound layout");
_Static_assert(offsetof(VoiceSound, pitch) == 0x54, "VoiceSound layout");

/* What a voice is about to do, or did, about pausing. */
enum { VOICE_RUNS = 0, VOICE_TO_PAUSE = 1, VOICE_PAUSED = 2, VOICE_TO_GO_ON = 3 };
typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t pausing;            /* +0x04  VOICE_... */
    uint32_t buffer;             /* +0x08  IDirectSoundBuffer *, 0 when it could not be made */
} BufferVoice;
#define BUFFER_VOICE_VTABLE 0x002334B4u
#define BUFFER_BUSY_BIT     1u               /* DSBSTATUS_PLAYING */

/* the sound library's routines; all stdcall */
#define BUFFER_STOP_VA          0x001EDC45u  /* (buffer) */
#define BUFFER_STOP_EX_VA       0x001EDC5Du  /* (buffer, time low, time high, flags) */
#define BUFFER_STATUS_VA        0x001EDC9Du  /* (buffer, out) */
#define BUFFER_CREATE_VA        0x001EF9A9u  /* (description, out) */
#define BUFFER_HEADROOM_VA      0x001EDBE9u  /* (buffer, headroom) */
#define BUFFER_NEAR_VA          0x001EE712u  /* (buffer, distance, when) */
#define BUFFER_FAR_VA           0x001EE6EEu  /* (buffer, distance, when) */
#define BUFFER_ROLLOFF_VA       0x001EE7A0u  /* (buffer, points, count, when) */
#define BUFFER_FREQUENCY_VA     0x001EE6B6u  /* (buffer, frequency) */
#define BUFFER_DATA_VA          0x001EED8Bu  /* (buffer, data, bytes) */
#define BUFFER_ENVELOPE_VA      0x001EDBCDu  /* (buffer, envelope) */
#define BUFFER_PLAY_VA          0x001EDC21u  /* (buffer, 0, 0, flags) */
#define BUFFER_PITCH_VA         0x001EDBB1u  /* (buffer, pitch) */
#define BUFFER_VOLUME_VA        0x001EDB95u  /* (buffer, volume) */
#define BUFFER_POSITION_VA      0x001EE736u  /* (buffer, x, y, z, when) */
#define BUFFER_VELOCITY_VA      0x001EE76Bu  /* (buffer, x, y, z, when) */
#define BUFFER_PAUSE_VA         0x001EDC81u  /* (buffer, pause) */
#define BUFFER_RELEASE_VA       0x001EC9DCu  /* (buffer) */
#define BUFFER_ROLLOFF_CURVE_VA 0x00233450u
#define AUDIO_SETTINGS_VA       0x00142DF0u  /* () -> the console's audio settings */
#define AUDIO_SETTING_SURROUND  0x00010000u  /* the mix then has a sixth bin */
#define FLOAT_TO_INT_VA         0x000D4080u  /* stdcall (float) */
#define ENVELOPE_CLEAR_VA       0x000D51D0u  /* registers: where, byte; (bytes) */

static void sound_library(uint32_t routine, unsigned count, const uint32_t *arguments)
{
    guest_thiscall(routine, 0, count, arguments);
}

static const SoundBank *voice_sound_bank(uint32_t sound_va)
{
    return GUEST(const SoundBank, GUEST(const VoiceSound, sound_va)->bank);
}

static uint32_t sound_bank_entry(uint32_t bank_va, uint32_t index)
{
    return bank_va + (uint32_t)offsetof(SoundBank, entry) + index * (uint32_t)sizeof(SoundBankEntry);
}

/* 0x000D28D0 (slot +0x0C): stop a buffer voice, at once or with the envelope's release. */
static void buffer_voice_stop(BufferVoice *voice, uint32_t with_release)
{
    if (with_release == 1) {
        sound_library(BUFFER_STOP_EX_VA, 4, (const uint32_t[]){ voice->buffer, 0, 0, 1 });
    } else {
        sound_library(BUFFER_STOP_VA, 1, &voice->buffer);
    }
    voice->pausing = VOICE_RUNS;
}

/* thiscall (with the release?); ret 4; one saved register; no result, as for the other class's method. The
 * sound library's own memory: sounds_writes_decline, and so for all voices' methods. */
void sounds_glue_buffer_voice_stop(void)
{
    const uint32_t entry = g_esp, with_release = guest_arg(0);
    g_esp = entry - 4u;
    buffer_voice_stop(GUEST(BufferVoice, g_ecx), with_release);
    g_esp = entry;
    guest_return(4);
}

/* 0x000D2910 (slot +0x14): is a buffer voice busy: it plays, or a pause is waited for or on. The hardware
 * is asked in any case. */
static bool buffer_voice_is_busy(const BufferVoice *voice, uint32_t status_va)
{
    GUEST_U32(status_va) = 0;
    sound_library(BUFFER_STATUS_VA, 2, (const uint32_t[]){ voice->buffer, status_va });
    return voice->pausing != VOICE_RUNS || (GUEST_U32(status_va) & BUFFER_BUSY_BIT);
}

/* thiscall, plain ret; the status is a local, one saved register below it; eax = 0 or 1 */
void sounds_glue_buffer_voice_is_busy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    const bool busy = buffer_voice_is_busy(GUEST(const BufferVoice, g_ecx), entry - 4u);
    g_esp = entry;
    g_eax = busy ? 1u : 0u;
    guest_return(0);
}

/* The mix of a sound heard from a place is one of two fixed ones, by the console's audio settings. */
static uint32_t placed_mix(uint32_t plain, uint32_t surround)
{
    return guest_thiscall(AUDIO_SETTINGS_VA, 0, 0, NULL) & AUDIO_SETTING_SURROUND ? surround : plain;
}

/* the original's locals */
typedef struct { uint32_t bytes, flags, buffer_bytes, format, mix, unknown_0x14; } BufferDescription;
_Static_assert(sizeof(BufferDescription) == 0x18, "BufferDescription size");
#define BUFFER_MIX_VA          0x0024BA38u
#define BUFFER_MIX_SURROUND_VA 0x0024BA40u
#define VOICE_CREATE_PLACED    0x10u         /* DSBCAPS_CTRL3D, and the same for a stream */

/* 0x000D2940: make a buffer voice for one entry of a sound's bank. A sound heard from a place must have
 * one channel; for another the voice stays without a buffer. */
static void buffer_voice_construct(uint32_t self, uint32_t sound_va, uint32_t index, uint32_t description_va)
{
    BufferVoice *voice = GUEST(BufferVoice, self);
    BufferDescription *description = GUEST(BufferDescription, description_va);
    const VoiceSound *sound = GUEST(const VoiceSound, sound_va);
    voice->pausing = VOICE_RUNS;
    voice->vtable = BUFFER_VOICE_VTABLE;
    voice->buffer = 0;

    const uint32_t entry_va = sound_bank_entry(sound->bank, index);
    const uint32_t format = GUEST(const SoundBankEntry, entry_va)->format;
    *description = (BufferDescription){ .bytes = sizeof *description, .format = format };
    if (sound->mode == VOICE_POSITIONED) {
        if (GUEST(const SoundWaveFormat, format)->channels != FORMAT_CHANNELS_MONO)
            return;
        description->flags = VOICE_CREATE_PLACED;
        description->mix = placed_mix(BUFFER_MIX_VA, BUFFER_MIX_SURROUND_VA);
    } else {
        description->mix = entry_va + (uint32_t)offsetof(SoundBankEntry, mix);
    }
    sound_library(BUFFER_CREATE_VA, 2, (const uint32_t[]){ description_va, self + (uint32_t)offsetof(BufferVoice, buffer) });
    sound_library(BUFFER_HEADROOM_VA, 2, (const uint32_t[]){ voice->buffer, 0 });
}

/* thiscall (sound, entry's number); ret 8; eax = the voice; the description and three saved registers */
void sounds_glue_buffer_voice_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, sound = guest_arg(0), index = guest_arg(1);
    const uint32_t description = entry - (uint32_t)sizeof(BufferDescription);
    g_esp = description - 0x0Cu;
    buffer_voice_construct(self, sound, index, description);
    g_esp = entry;
    g_eax = self;
    guest_return(8);
}

/* A volume envelope as the sound library takes it: only the release and the level held are used. */
typedef struct {
    uint32_t which, mode;        /* +0x00, +0x04 */
    uint32_t unknown_0x08[4];
    uint32_t release;            /* +0x18 */
    uint32_t sustain;            /* +0x1C */
    uint32_t unknown_0x20[2];
} VoiceEnvelope;
_Static_assert(offsetof(VoiceEnvelope, sustain) == 0x1C, "VoiceEnvelope layout");
_Static_assert(sizeof(VoiceEnvelope) == 0x28, "VoiceEnvelope size");
enum { ENVELOPE_VOLUME = 1, ENVELOPE_ON = 1, ENVELOPE_FULL = 0xFF, STREAM_RELEASE_TIME = 0x20 };
enum { PLAY_LOOPING = 1, PLAY_ONCE = 2 };

static void voice_envelope_fill(uint32_t envelope_va, uint32_t release)
{
    VoiceEnvelope *envelope = GUEST(VoiceEnvelope, envelope_va);
    envelope->which = ENVELOPE_VOLUME;
    envelope->mode = ENVELOPE_ON;
    envelope->sustain = ENVELOPE_FULL;
    envelope->release = release;
}

static void voice_envelope_clear(uint32_t envelope_va)
{
    const uint32_t bytes = (uint32_t)sizeof(VoiceEnvelope);
    guest_call(ENVELOPE_CLEAR_VA, envelope_va, 0, 1, &bytes);
}

/* The rate as the release time: frequency * [0x002334D4], towards zero. */
static uint32_t buffer_release_time(uint32_t frequency)
{
    const float time = (float)(int32_t)frequency * *GUEST(const float, MIX_FREQUENCY_SCALE_VA);
    uint32_t bits;
    memcpy(&bits, &time, sizeof bits);
    return guest_thiscall(FLOAT_TO_INT_VA, 0, 1, &bits);
}

/* The distances between which a placed sound fades, and how. */
static void voice_set_distances(const uint32_t *hardware, const VoiceSound *sound, const uint32_t routine[3],
                                uint32_t curve)
{
    sound_library(routine[0], 3, (const uint32_t[]){ *hardware, sound->near_distance, SET_LATER });
    sound_library(routine[1], 3, (const uint32_t[]){ *hardware, sound->far_distance, SET_LATER });
    sound_library(routine[2], 4, (const uint32_t[]){ *hardware, curve, ROLLOFF_POINTS, SET_LATER });
}

/* 0x000D2A10 (slot +0x04): start a buffer voice on its entry of the bank. */
static void buffer_voice_start(const BufferVoice *voice, uint32_t sound_va, uint32_t index, uint32_t envelope_va)
{
    static const uint32_t k_distances[3] = { BUFFER_NEAR_VA, BUFFER_FAR_VA, BUFFER_ROLLOFF_VA };
    const VoiceSound *sound = GUEST(const VoiceSound, sound_va);
    if (sound->mode == VOICE_POSITIONED)
        voice_set_distances(&voice->buffer, sound, k_distances, BUFFER_ROLLOFF_CURVE_VA);
    const SoundBank *bank = voice_sound_bank(sound_va);
    sound_library(BUFFER_FREQUENCY_VA, 2, (const uint32_t[]){ voice->buffer, bank->frequency });
    const SoundBankEntry *entry = &bank->entry[index];
    sound_library(BUFFER_DATA_VA, 3, (const uint32_t[]){ voice->buffer, entry->data, entry->data_bytes });
    voice_envelope_clear(envelope_va);
    voice_envelope_fill(envelope_va, buffer_release_time(bank->frequency));
    sound_library(BUFFER_ENVELOPE_VA, 2, (const uint32_t[]){ voice->buffer, envelope_va });
    const uint32_t how = bank->flags & SOUND_BANK_LOOPS ? PLAY_LOOPING : PLAY_ONCE;
    sound_library(BUFFER_PLAY_VA, 4, (const uint32_t[]){ voice->buffer, 0, 0, how });
}

/* thiscall (sound, entry's number, a third this class does not read); ret 12; no result; the envelope and
 * two saved registers */
void sounds_glue_buffer_voice_start(void)
{
    const uint32_t entry = g_esp, sound = guest_arg(0), index = guest_arg(1);
    const uint32_t envelope = entry - (uint32_t)sizeof(VoiceEnvelope);
    g_esp = envelope - 8u;
    buffer_voice_start(GUEST(const BufferVoice, g_ecx), sound, index, envelope);
    g_esp = entry;
    guest_return(12);
}

#define PITCH_LOWEST  (-0x7FFF)
#define PITCH_HIGHEST 0x1FFF

/* A pause that was asked for begins once the sound is heard; before that it is dropped. */
static uint32_t buffer_voice_pause_step(const BufferVoice *voice, uint32_t status_va)
{
    uint32_t pause = 0;
    if (voice->pausing == VOICE_TO_PAUSE) {
        GUEST_U32(status_va) = 0;
        sound_library(BUFFER_STATUS_VA, 2, (const uint32_t[]){ voice->buffer, status_va });
        pause = GUEST_U32(status_va) & BUFFER_BUSY_BIT;
        if (!pause)
            return VOICE_RUNS;
    } else if (voice->pausing != VOICE_TO_GO_ON) {
        return voice->pausing;
    }
    sound_library(BUFFER_PAUSE_VA, 2, (const uint32_t[]){ voice->buffer, pause });
    return pause ? VOICE_PAUSED : VOICE_RUNS;
}

/* 0x000D2B00 (slot +0x08): once a frame: hand on the sound's pitch (limited), volume, and place and speed;
 * then pause or go on, if that was asked for. */
static void buffer_voice_update(BufferVoice *voice, uint32_t sound_va, uint32_t volume, uint32_t status_va)
{
    const VoiceSound *sound = GUEST(const VoiceSound, sound_va);
    int32_t pitch = sound->pitch;
    if (pitch <= PITCH_LOWEST)
        pitch = PITCH_LOWEST;
    else if (pitch >= PITCH_HIGHEST)
        pitch = PITCH_HIGHEST;
    sound_library(BUFFER_PITCH_VA, 2, (const uint32_t[]){ voice->buffer, (uint32_t)pitch });
    sound_library(BUFFER_VOLUME_VA, 2, (const uint32_t[]){ voice->buffer, volume });
    if (sound->mode == VOICE_POSITIONED) {
        const uint32_t *p = sound->position, *v = sound->velocity;
        sound_library(BUFFER_POSITION_VA, 5, (const uint32_t[]){ voice->buffer, p[0], p[1], p[2], SET_LATER });
        sound_library(BUFFER_VELOCITY_VA, 5, (const uint32_t[]){ voice->buffer, v[0], v[1], v[2], SET_LATER });
    }
    voice->pausing = buffer_voice_pause_step(voice, status_va);
}

/* thiscall (sound, volume); ret 8; two saved registers; no result. The status is written over the first
 * argument. */
void sounds_glue_buffer_voice_update(void)
{
    const uint32_t entry = g_esp, sound = guest_arg(0), volume = guest_arg(1);
    g_esp = entry - 8u;
    buffer_voice_update(GUEST(BufferVoice, g_ecx), sound, volume, entry + 4u);
    g_esp = entry;
    guest_return(8);
}

/* 0x000D2BD0 (slot +0x00): the deleting destructor: release the buffer, if there is one, become the base
 * class, and free the object if asked. Returns the object. */
static uint32_t buffer_voice_delete(uint32_t self, uint32_t flags)
{
    BufferVoice *voice = GUEST(BufferVoice, self);
    const uint32_t buffer = voice->buffer;
    voice->vtable = BUFFER_VOICE_VTABLE;
    if (buffer) {
        sound_library(BUFFER_RELEASE_VA, 1, &buffer);
        voice->buffer = 0;
    }
    voice->vtable = STREAMED_SOUND_BASE_VTABLE;
    if (flags & 1u)
        guest_thiscall(SOUND_FREE_VA, 0, 1, &self);
    return self;
}

/* thiscall (flags: a byte); ret 4; one saved register */
void sounds_glue_buffer_voice_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = buffer_voice_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

/* ---- streamed voices: making and starting ---- */

#define STREAM_NEAR_VA          0x001EE7E1u  /* as the buffer's, on a stream */
#define STREAM_FAR_VA           0x001EE7C9u
#define STREAM_ROLLOFF_VA       0x001EE84Bu
#define STREAM_FREQUENCY_VA     0x001EE7C4u
#define STREAM_ENVELOPE_VA      0x001EDD2Fu
#define STREAM_CREATE_VA        0x001EFA00u  /* (description, out) */
#define STREAM_HEADROOM_VA      0x001EDD34u
#define STREAM_ROLLOFF_CURVE_VA 0x002334E4u
#define STREAM_START_SCALE_VA   0x00233528u  /* -2/7 */
#define STREAM_MIX_VA           0x0024BAD8u
#define STREAM_MIX_SURROUND_VA  0x0024BAE0u
#define STREAM_CREATE_00040000  0x00040000u
#define STREAM_FILES_VA         0x000DAAF0u  /* () -> the resource manager */
#define STREAM_FILE_TYPE        0x270248B1u
#define STREAM_ALLOC_VA         0x0006B6F0u  /* cdecl (bytes) */
#define STREAM_PART_VTABLE      0x002297B8u  /* the second base's, on the way */
enum { STREAM_PIECES = 3, STREAM_CHANNEL_BYTES_SHIFT = 15 };

/* the same object as StreamedSound, whole */
typedef struct { uint32_t status, bytes; } StreamPiece;
typedef struct {
    uint32_t    vtable, pausing; /* +0x00, +0x04 */
    uint32_t    second_vtable;   /* +0x08  hears of finished reads */
    uint32_t    stream;          /* +0x0C */
    uint32_t    next_to_play;    /* +0x10  number of a piece */
    uint32_t    next_to_read;    /* +0x14 */
    StreamPiece piece[STREAM_PIECES];                                                  /* +0x18 */
    uint32_t    position;        /* +0x30  in the file, of what is to be read next */
    int32_t     left;            /* +0x34  bytes from there on */
    int32_t     read_bytes;      /* +0x38  of the next read */
    int32_t     piece_bytes;     /* +0x3C */
    uint32_t    piece_room;      /* +0x40  the same, a multiple of 16 */
    uint32_t    room;            /* +0x44  for three pieces */
    uint8_t     flags;           /* +0x48  bit 0: loops */
    uint8_t     unknown_0x49[3];
    uint32_t    file[3];         /* +0x4C  the file, where the sound starts in it, its bytes */
} StreamVoice;
_Static_assert(offsetof(StreamVoice, stream) == offsetof(StreamedSound, stream), "StreamVoice layout");
_Static_assert(offsetof(StreamVoice, position) == 0x30, "StreamVoice layout");
_Static_assert(offsetof(StreamVoice, room) == offsetof(StreamedSoundParts, block), "StreamVoice layout");
_Static_assert(offsetof(StreamVoice, flags) == offsetof(StreamedSound, flags), "StreamVoice layout");
_Static_assert(offsetof(StreamVoice, file) == 0x4C, "StreamVoice layout");

/* float to integer towards zero, as cvttss2si answers it */
static int32_t stream_float_to_int(float f)
{
    return f >= -2147483648.0f && f < 2147483648.0f ? (int32_t)f : INT32_MIN;
}

/* A streamed sound can start further on: by
 *   (piece - to_int(channels * frequency * later * -2/7) - 1) / piece
 * whole pieces, or not at all where less than a piece would be left. */
static void stream_voice_skip(StreamVoice *voice, uint32_t channels, uint32_t frequency, float later)
{
    const uint32_t piece = (uint32_t)voice->piece_bytes;
    const float bytes = (float)(int32_t)channels * (float)(int32_t)frequency * later * *GUEST(const float, STREAM_START_SCALE_VA);
    const int32_t rounded_up = (int32_t)(piece - (uint32_t)stream_float_to_int(bytes) - 1u);
    const uint32_t left = (uint32_t)voice->left;
    uint32_t skipped = (uint32_t)(rounded_up / (int32_t)piece) * piece;
    if ((int32_t)skipped > (int32_t)(left - piece))
        skipped = 0;
    voice->left = (int32_t)(left - skipped);
    voice->position += skipped;
}

/* 0x000D2C40 (slot +0x04): start a streamed voice, `later` into the sound (its unit is not known). */
static void stream_voice_start(uint32_t self, uint32_t sound_va, uint32_t index, float later, uint32_t envelope_va)
{
    static const uint32_t k_distances[3] = { STREAM_NEAR_VA, STREAM_FAR_VA, STREAM_ROLLOFF_VA };
    StreamVoice *voice = GUEST(StreamVoice, self);
    const VoiceSound *sound = GUEST(const VoiceSound, sound_va);
    if (sound->mode == VOICE_POSITIONED)
        voice_set_distances(&voice->stream, sound, k_distances, STREAM_ROLLOFF_CURVE_VA);
    const SoundBank *bank = voice_sound_bank(sound_va);
    stream_voice_skip(voice, GUEST(const SoundWaveFormat, bank->entry[index].format)->channels, bank->frequency, later);
    sound_library(STREAM_FREQUENCY_VA, 2, (const uint32_t[]){ voice->stream, bank->frequency });
    voice_envelope_clear(envelope_va);
    voice_envelope_fill(envelope_va, STREAM_RELEASE_TIME);
    sound_library(STREAM_ENVELOPE_VA, 2, (const uint32_t[]){ voice->stream, envelope_va });
}

/* thiscall (sound, entry's number, a float); ret 12; no result; the envelope and two saved registers */
void sounds_glue_stream_voice_start(void)
{
    const uint32_t entry = g_esp, sound = guest_arg(0), index = guest_arg(1);
    const float later = *GUEST(const float, entry + 12u);
    const uint32_t envelope = entry - (uint32_t)sizeof(VoiceEnvelope);
    g_esp = envelope - 8u;
    stream_voice_start(g_ecx, sound, index, later, envelope);
    g_esp = entry;
    guest_return(12);
}

/* the original's locals */
typedef struct { uint32_t flags, pieces, format, unknown_0x0C, unknown_0x10, mix; } StreamDescription;
typedef struct { uint32_t bank; StreamDescription description; } StreamVoiceFrame;
_Static_assert(sizeof(StreamVoiceFrame) == 0x1C, "StreamVoiceFrame size");
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t find_file; } StreamFilesVtable;  /* +0x20  (type, key, out) */

/* the file with the sound, noted in the voice; false when there is none */
static bool stream_voice_find_file(uint32_t self, const SoundBankEntry *entry)
{
    const uint32_t files = guest_thiscall(STREAM_FILES_VA, 0, 0, NULL), vtable = GUEST_U32(files);
    const uint32_t arguments[3] = { STREAM_FILE_TYPE, entry->file_key, self + (uint32_t)offsetof(StreamVoice, file) };
    return (guest_call(GUEST(const StreamFilesVtable, vtable)->find_file, files, vtable, 3, arguments) & 0xFFu) != 0;
}

/* the hardware's stream; false for a placed sound that has not one channel */
static bool stream_voice_create(uint32_t self, uint32_t sound_va, uint32_t entry_va, uint32_t description_va)
{
    StreamDescription *description = GUEST(StreamDescription, description_va);
    const uint32_t format = GUEST(const SoundBankEntry, entry_va)->format;
    *description = (StreamDescription){ .pieces = STREAM_PIECES, .format = format };
    if (GUEST(const VoiceSound, sound_va)->mode == VOICE_POSITIONED) {
        if (GUEST(const SoundWaveFormat, format)->channels != FORMAT_CHANNELS_MONO)
            return false;
        description->flags = VOICE_CREATE_PLACED;
        description->mix = placed_mix(STREAM_MIX_VA, STREAM_MIX_SURROUND_VA);
    } else {
        description->mix = entry_va + (uint32_t)offsetof(SoundBankEntry, mix);
    }
    description->flags |= STREAM_CREATE_00040000;
    sound_library(STREAM_CREATE_VA, 2, (const uint32_t[]){ description_va, self + (uint32_t)offsetof(StreamVoice, stream) });
    sound_library(STREAM_HEADROOM_VA, 2, (const uint32_t[]){ GUEST(const StreamVoice, self)->stream, 0 });
    return true;
}

/* Pieces of 32 KB for each channel, rounded up to whole blocks of samples, and room for three. */
static void stream_voice_set_up_pieces(StreamVoice *voice, const SoundWaveFormat *format, const SoundBank *bank)
{
    memset(voice->piece, 0, sizeof voice->piece);
    voice->position = voice->file[1];
    voice->left = (int32_t)voice->file[2];
    voice->piece_bytes = format->channels << STREAM_CHANNEL_BYTES_SHIFT;
    if (voice->piece_bytes % format->block_bytes)
        voice->piece_bytes = (voice->piece_bytes / format->block_bytes + 1) * format->block_bytes;
    voice->read_bytes = voice->piece_bytes;
    voice->flags |= bank->flags & SOUND_BANK_LOOPS;
    voice->piece_room = ((uint32_t)voice->piece_bytes + 15u) & ~15u;
    const uint32_t bytes = voice->piece_room * STREAM_PIECES;
    voice->room = guest_thiscall(STREAM_ALLOC_VA, 0, 1, &bytes);
    if (voice->left < voice->read_bytes)
        voice->read_bytes = voice->left;
}

/* 0x000D2E70: make a streamed voice for one entry of a sound's bank. Without its file, or for a placed
 * sound that has not one channel, it stays without a stream. */
static void stream_voice_construct(uint32_t self, uint32_t sound_va, uint32_t index, uint32_t frame_va)
{
    StreamVoice *voice = GUEST(StreamVoice, self);
    StreamVoiceFrame *frame = GUEST(StreamVoiceFrame, frame_va);
    voice->pausing = VOICE_RUNS;
    voice->second_vtable = STREAM_PART_VTABLE;
    voice->vtable = STREAMED_SOUND_VTABLE;
    voice->second_vtable = STREAMED_SOUND_SECOND_VTABLE;
    voice->stream = 0;
    voice->next_to_play = 0;
    voice->next_to_read = 0;
    voice->position = 0;
    voice->room = 0;
    voice->flags = 0;
    frame->bank = GUEST(const VoiceSound, sound_va)->bank;
    const uint32_t entry_va = sound_bank_entry(frame->bank, index);
    if (!stream_voice_find_file(self, GUEST(const SoundBankEntry, entry_va)))
        return;
    if (!stream_voice_create(self, sound_va, entry_va, frame_va + (uint32_t)offsetof(StreamVoiceFrame, description)))
        return;
    stream_voice_set_up_pieces(voice, GUEST(const SoundWaveFormat, frame->description.format),
                               GUEST(const SoundBank, frame->bank));
}

/* thiscall (sound, entry's number); ret 8; eax = the voice; the locals and four saved registers */
void sounds_glue_stream_voice_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, sound = guest_arg(0), index = guest_arg(1);
    const uint32_t frame = entry - (uint32_t)sizeof(StreamVoiceFrame);
    g_esp = frame - 0x10u;
    stream_voice_construct(self, sound, index, frame);
    g_esp = entry;
    g_eax = self;
    guest_return(8);
}

/* ---- the manager's voices ---- */

#define SHIFT_LEFT_64_VA 0x0013B0A0u         /* the runtime's; registers only */
enum { VOICES = 48 };
typedef struct {
    uint8_t  unknown_0x000[0xA3C];
    uint32_t voice[VOICES];      /* +0xA3C  objects, 0: none */
    uint32_t sound[VOICES];      /* +0xAFC  the sound each belongs to */
    uint32_t unknown_0xBBC;
    uint32_t taken[2];           /* +0xBC0  a bit for each voice, 64 */
} VoiceManager;
_Static_assert(offsetof(VoiceManager, sound) == 0xAFC, "VoiceManager layout");
_Static_assert(offsetof(VoiceManager, taken) == 0xBC0, "VoiceManager layout");
typedef struct { uint32_t delete_self; } VoiceVtable;                                  /* +0x00  (1: free it) */

/* The runtime's 64-bit shift, which takes the value in eax and edx and hands the result back the same way.
 * It is called as the original calls it; what it computes is a plain shift, 0 from 64 places on. */
static uint64_t glue_shift_left_64(uint64_t value, uint32_t places)
{
    const uint32_t by = places & 0xFFu;
    g_eax = (uint32_t)value;
    guest_call(SHIFT_LEFT_64_VA, places, (uint32_t)(value >> 32), 0, NULL);
    return by < 64u ? value << by : 0;
}

/* 0x000D0460: give a voice back: delete it and mark its place free. */
static void voice_give_back(uint32_t manager_va, uint32_t index)
{
    static const uint32_t k_free_it = 1;
    VoiceManager *manager = GUEST(VoiceManager, manager_va);
    const uint32_t voice = manager->voice[index];
    if (voice)
        guest_thiscall(GUEST(const VoiceVtable, GUEST_U32(voice))->delete_self, voice, 1, &k_free_it);
    manager->voice[index] = 0;
    const uint64_t bit = glue_shift_left_64(1, index);
    manager->taken[0] &= ~(uint32_t)bit;
    manager->taken[1] &= ~(uint32_t)(bit >> 32);
}

/* thiscall (voice's number); ret 4; two saved registers; the one caller (0x000D0860) reads no result */
void sounds_glue_voice_give_back(void)
{
    const uint32_t entry = g_esp, index = guest_arg(0);
    g_esp = entry - 8u;
    voice_give_back(g_ecx, index);
    g_esp = entry;
    guest_return(4);
}

/* 0x000D3CF0: is a point inside a sound zone: false while the zone is off, else whether its place in the
 * zone's own space (the matrix at +0x40) is within -1 .. 1 on each axis (0x000D3660). */
#define ZONE_BOX_HOLDS_VA 0x000D3660u        /* registers: matrix, point -> al */
typedef struct {
    uint8_t  unknown_0x00[0x40];
    float    to_zone[4][4];      /* +0x40 */
    uint8_t  flags;              /* +0x80  bit 3: in use */
} PlacedZone;
_Static_assert(offsetof(PlacedZone, flags) == 0x80, "PlacedZone layout");
enum { PLACED_ZONE_IN_USE = 0x08 };

static bool placed_zone_holds(uint32_t zone_va, uint32_t point_va)
{
    if (!(GUEST(const PlacedZone, zone_va)->flags & PLACED_ZONE_IN_USE))
        return false;
    return (guest_call(ZONE_BOX_HOLDS_VA, zone_va + (uint32_t)offsetof(PlacedZone, to_zone), point_va, 0, NULL) & 0xFFu) != 0;
}

/* thiscall (point); ret 4; eax = 0 or 1 */
void sounds_glue_placed_zone_holds(void)
{
    g_eax = placed_zone_holds(g_ecx, guest_arg(0)) ? 1u : 0u;
    guest_return(4);
}

/* nothing: the callee works in its own frame, and what it calls (vec3_transform_point) writes there */
int sounds_writes_placed_zone_holds(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x000D1770: give the scripts the table "sound": 27 functions, named and implemented in the table at
 * 0x002331C8 {name, routine, ...}. */
#define SOUND_SCRIPTS_PREPARE_VA 0x000D3930u /* (): makes the table at [0x00278A50] */
#define SCRIPT_TABLE_REGISTER_VA 0x001393B0u /* thiscall on the state (table name, functions, count) */
#define SOUND_TABLE_NAME_VA      0x0023330Cu
#define SOUND_FUNCTIONS_VA       0x002331C8u
enum { SOUND_FUNCTIONS = 27 };

static void sound_scripts_register(uint32_t state)
{
    static const uint32_t arguments[3] = { SOUND_TABLE_NAME_VA, SOUND_FUNCTIONS_VA, SOUND_FUNCTIONS };
    guest_call(SOUND_SCRIPTS_PREPARE_VA, 0, 0, 0, NULL);
    guest_thiscall(SCRIPT_TABLE_REGISTER_VA, state, 3, arguments);
}

/* thiscall on the state; plain ret; one saved register; no result. The interpreter's memory:
 * sounds_writes_decline. */
void sounds_glue_scripts_register(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    sound_scripts_register(g_ecx);
    g_esp = entry;
    guest_return(0);
}


/* ---- what a script asks of the thoughts ----
 * 0x00097400 serves three script routines; which one it is comes as the last argument, the id they were
 * registered with (0x00097560, objects.c). One names the thoughts of a level; the other two look a thought
 * up by the name of who is read and a number, each in a table and a play state of its own, and hand the script
 * the cue and the line as text ("%08x"). The two pass their outputs in opposite order in the frame (kept). */
#define THOUGHTS_GLOBAL_VA       0x00265CB0u /* -> ThoughtLists */
#define THOUGHTS_LOOKUP_VA       0x00097200u /* thought_lookup, above */
#define THOUGHTS_RESET_VA        0x000970C0u /* the name's CRC in a register */
#define THOUGHT_STRING_CRC_VA    0x000D54A0u /* (string, starting value) in registers */
#define SCRIPT_ARG_ID_VA         0x00139580u /* thiscall (index): a value kept with the routine */
#define SCRIPT_ARG_STRING_VA     0x00139520u /* thiscall (index) */
#define SCRIPT_ARG_NUMBER_VA     0x00139510u /* thiscall (index) -> float */
#define SCRIPT_DROP_VA           0x001392D0u /* thiscall (count) */
#define SCRIPT_PUSH_ID_VA        0x00139160u /* thiscall (id): as text */
#define THOUGHTS_ASK_RESET       0xCCB3995Fu
#define THOUGHTS_ASK_FIRST       0xEF7D4561u
#define THOUGHTS_ASK_SECOND      0x9F938570u
typedef struct { uint32_t tables[2]; } ThoughtTables;                                    /* +0x00, +0x04 */
typedef struct { uint32_t tables; StateList states[2]; } ThoughtLists;                   /* +0x04, +0x10 */
_Static_assert(sizeof(ThoughtLists) == 0x1C, "ThoughtLists layout");

/* the frame's three locals */
typedef struct { uint32_t lower_id, upper_id; float number; } ThoughtAnswer;

static uint32_t script_string_crc(uint32_t script, uint32_t index)
{
    const uint32_t string = guest_thiscall(SCRIPT_ARG_STRING_VA, script, 1, &index);
    return guest_call(THOUGHT_STRING_CRC_VA, string, 0, 0, NULL);
}

/* `cue_va`, `line_va`: which of the frame's words get them. Returns how many values the script gets. */
static uint32_t script_thought_answer(uint32_t script, uint32_t which, uint32_t cue_va, uint32_t line_va, float *number)
{
    static const uint32_t k_name = 1, k_number = 2;
    const uint32_t name = guest_thiscall(SCRIPT_ARG_STRING_VA, script, 1, &k_name);
    guest_thiscall(SCRIPT_ARG_NUMBER_VA, script, 1, &k_number);
    *number = (float)guest_pop_st0();
    *GUEST(uint32_t, cue_va) = 0;
    *GUEST(uint32_t, line_va) = 0;
    const uint32_t key = guest_call(THOUGHT_STRING_CRC_VA, name, 0, 0, NULL);
    const uint32_t lists_va = GUEST_U32(THOUGHTS_GLOBAL_VA), tables = GUEST(const ThoughtLists, lists_va)->tables;
    if (!tables)
        return 0;
    uint32_t number_bits;
    memcpy(&number_bits, number, sizeof number_bits);
    const uint32_t states = lists_va + (uint32_t)(offsetof(ThoughtLists, states) + which * sizeof(StateList));
    const uint32_t args[6] = { GUEST(const ThoughtTables, tables)->tables[which], key, number_bits, cue_va, line_va, states };
    if (!(guest_thiscall(THOUGHTS_LOOKUP_VA, lists_va, 6, args) & 0xFFu))
        return 0;
    guest_thiscall(SCRIPT_PUSH_ID_VA, script, 1, GUEST(const uint32_t, cue_va));
    guest_thiscall(SCRIPT_PUSH_ID_VA, script, 1, GUEST(const uint32_t, line_va));
    return 2;
}

static uint32_t script_thoughts(uint32_t script, uint32_t answer_va)
{
    static const uint32_t k_last = 0xFFFFFFFFu, k_one = 1;
    const uint32_t upper = answer_va + (uint32_t)offsetof(ThoughtAnswer, upper_id);
    const uint32_t lower = answer_va + (uint32_t)offsetof(ThoughtAnswer, lower_id);
    float *number = &GUEST(ThoughtAnswer, answer_va)->number;
    const uint32_t asked = guest_thiscall(SCRIPT_ARG_ID_VA, script, 1, &k_last);
    guest_thiscall(SCRIPT_DROP_VA, script, 1, &k_one);
    switch (asked) {
    case THOUGHTS_ASK_SECOND: return script_thought_answer(script, 1, upper, lower, number);
    case THOUGHTS_ASK_FIRST:  return script_thought_answer(script, 0, lower, upper, number);
    case THOUGHTS_ASK_RESET:  guest_thiscall(THOUGHTS_RESET_VA, script_string_crc(script, 1), 0, NULL); return 0;
    default:                  return 0;
    }
}

/* thiscall on the script state, called by the script itself; plain ret; eax = how many values it returns.
 * Three locals and two saved registers. Strings are made in the script's memory: sounds_writes_decline. */
void sounds_glue_script_thoughts(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    g_eax = script_thoughts(g_ecx, entry - (uint32_t)sizeof(ThoughtAnswer));
    g_esp = entry;
    guest_return(0);
}


/* ---- volumes and voices, the other way round ---- */

#define VOLUME_QUIETEST_DB_VA 0x0024B968u    /* -10000.0f, hundredths of a decibel */
#define VOLUME_LOUDEST_DB_VA  0x0024B96Cu    /* 0.0f */
#define POWERS_PER_DB_VA      0x00230288u    /* 0.0005f: 1 / 2000 */
#define SOUND_POWER_VA        0x000D4200u    /* stdcall (value, exponent), on the x87 */

/* 0x000D22D0: hundredths of a decibel as a volume (0..1), what 0x000D2350 undoes: 10 ^ (db / 2000), both
 * limited. The argument's slot ends holding the result (kept). A NaN counts as the quietest. */
static float volume_from_millibels(float *slot)
{
    const float quietest = *GUEST(const float, VOLUME_QUIETEST_DB_VA), loudest = *GUEST(const float, VOLUME_LOUDEST_DB_VA);
    const float floor_volume = *GUEST(const float, VOLUME_FLOOR_VA);
    float millibels = *slot > quietest ? *slot : quietest;
    if (millibels > loudest)
        millibels = loudest;
    const float power[2] = { 10.0f, millibels * *GUEST(const float, POWERS_PER_DB_VA) };
    uint32_t arguments[2];
    memcpy(arguments, power, sizeof arguments);
    guest_call(SOUND_POWER_VA, 0, 0, 2, arguments);
    float volume = (float)guest_pop_st0();
    if (!(volume > floor_volume))
        volume = floor_volume;
    const float ceiling_volume = *GUEST(const float, VOLUME_CEILING_VA);
    if (volume > ceiling_volume)
        volume = ceiling_volume;
    *slot = volume;
    return volume;
}

/* stdcall (a float); ret 4; the result is on the x87 stack */
void sounds_glue_volume_from_millibels(void)
{
    guest_return_st0((double)volume_from_millibels(GUEST(float, g_esp + 4u)));
    guest_return(4);
}

int sounds_writes_volume_from_millibels(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
}

/* 0x000D04C0: take a voice for one entry of a sound's bank: the first free place of the 48, and a voice in it, read
 * from the disc piece by piece or whole in a buffer, as the bank says. Returns the place's number, or -1 when all
 * are taken or the hardware gave none. A refused allocation is not tested (kept). */
#define VOICE_ALLOCATE_VA         0x0006B6F0u /* cdecl (bytes) */
#define STREAM_VOICE_CONSTRUCT_VA 0x000D2E70u /* both: thiscall (sound, entry's number) */
#define BUFFER_VOICE_CONSTRUCT_VA 0x000D2940u
#define NO_VOICE                  0xFFFFFFFFu
enum { SOUND_BANK_STREAMED = 0x02, STREAM_VOICE_BYTES = 0x58, BUFFER_VOICE_BYTES = 0x0C };
typedef struct { uint32_t delete_self; uint8_t unknown_0x04[0x18]; uint32_t was_made; } VoiceMadeVtable;   /* +0x1C  () -> al */
_Static_assert(sizeof(StreamVoice) == STREAM_VOICE_BYTES, "StreamVoice size");
_Static_assert(sizeof(BufferVoice) == BUFFER_VOICE_BYTES, "BufferVoice size");
_Static_assert(offsetof(VoiceMadeVtable, was_made) == 0x1C, "VoiceMadeVtable layout");

/* how many of the next `most` groups of places, `bits` each, are taken whole; *place moves past them */
static void taken_groups_skip(uint64_t taken, uint32_t *place, uint32_t bits, int most)
{
    const uint64_t group = (1u << bits) - 1u;
    for (int i = 0; i < most; i++) {
        const uint64_t mask = glue_shift_left_64(group, *place);
        if ((taken & mask) != mask)
            return;
        *place += bits;
    }
}

static uint32_t voice_construct(uint32_t sound_va, uint32_t index)
{
    const bool streamed = (voice_sound_bank(sound_va)->flags & SOUND_BANK_STREAMED) != 0;
    const uint32_t bytes = streamed ? STREAM_VOICE_BYTES : BUFFER_VOICE_BYTES;
    const uint32_t voice = guest_thiscall(VOICE_ALLOCATE_VA, 0, 1, &bytes);
    const uint32_t arguments[2] = { sound_va, index };
    if (!voice)
        return 0;
    return guest_thiscall(streamed ? STREAM_VOICE_CONSTRUCT_VA : BUFFER_VOICE_CONSTRUCT_VA, voice, 2, arguments);
}

/* The place is marked free with a 32-bit shift, widened with its sign: right for places below 31; 31 frees all from
 * 32 on with it, and a place from 32 on stays taken and frees the one 32 below (kept). */
static void voice_take_back(VoiceManager *manager, uint32_t place)
{
    static const uint32_t k_free_it = 1;
    const int32_t keep = (int32_t)~(1u << (place & 31u));
    manager->taken[0] &= (uint32_t)keep;
    manager->taken[1] &= keep < 0 ? 0xFFFFFFFFu : 0u;
    const uint32_t voice = manager->voice[place];
    manager->sound[place] = 0;
    if (voice)
        guest_thiscall(GUEST(const VoiceVtable, GUEST_U32(voice))->delete_self, voice, 1, &k_free_it);
    manager->voice[place] = 0;
}

static uint32_t voice_take(uint32_t manager_va, uint32_t sound_va, uint32_t index)
{
    VoiceManager *manager = GUEST(VoiceManager, manager_va);
    const uint64_t taken = manager->taken[0] | (uint64_t)manager->taken[1] << 32;
    uint32_t place = 0;

    taken_groups_skip(taken, &place, 16, 3);
    if (place == VOICES)
        return NO_VOICE;
    taken_groups_skip(taken, &place, 4, 4);
    taken_groups_skip(taken, &place, 1, 4);
    const uint64_t now_taken = taken | glue_shift_left_64(1, place);
    manager->taken[0] = (uint32_t)now_taken;
    manager->taken[1] = (uint32_t)(now_taken >> 32);
    manager->sound[place] = sound_va;
    const uint32_t voice = voice_construct(sound_va, index);
    manager->voice[place] = voice;
    if (guest_thiscall(GUEST(const VoiceMadeVtable, GUEST_U32(voice))->was_made, voice, 0, NULL) & 0xFFu)
        return place;
    voice_take_back(manager, place);
    return NO_VOICE;
}

/* thiscall (sound, entry's number); ret 8; two locals and four saved registers; eax = the place or -1. The voice
 * starts the sound hardware: sounds_writes_decline. */
void sounds_glue_voice_take(void)
{
    const uint32_t entry = g_esp, sound = guest_arg(0), index = guest_arg(1);
    g_esp = entry - 0x18u;
    const uint32_t place = voice_take(g_ecx, sound, index);
    g_esp = entry;
    g_eax = place;
    guest_return(8);
}

/* 0x000D3030 (slot +0x08 of the vtable 0x00233530): once a frame: hand on the sound's pitch, volume, place and speed
 * as buffer_voice_update does; ask for the next piece from the disc, when there is a free place for it; give the
 * hardware the pieces that were read; then pause or go on, if that was asked for. */
#define STREAM_PITCH_VA         0x001EDD2Au  /* as the buffer's, on a stream */
#define STREAM_VOLUME_VA        0x001EDD25u
#define STREAM_POSITION_VA      0x001EE7F9u
#define STREAM_VELOCITY_VA      0x001EE822u
#define STREAM_PAUSE_VA         0x001EDD39u  /* (stream, on) */
#define RESOURCE_MANAGER_CAST_VA 0x000D2E50u /* thiscall () -> the same */
#define FILE_READ_ASK_VA        0x000DD540u  /* thiscall (file, to, room, from, bytes, who is told, 0) */
typedef struct { uint8_t unknown_0x0000[0x1A14]; uint32_t reader; } FileReaderHolder;     /* +0x1A14 */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t process; } StreamProcessVtable;     /* +0x10: stdcall (stream, in, out) */
_Static_assert(offsetof(FileReaderHolder, reader) == 0x1A14, "FileReaderHolder layout");
_Static_assert(offsetof(StreamProcessVtable, process) == 0x10, "StreamProcessVtable layout");
/* the original's local (XMEDIAPACKET) */
typedef struct { uint32_t data, bytes, bytes_done_out, status_out, context, time; } StreamPacket;
_Static_assert(sizeof(StreamPacket) == 0x18, "StreamPacket size");

static uint32_t stream_piece_room(const StreamVoice *voice, uint32_t piece)
{
    return voice->room + voice->piece_room * piece;
}

static void stream_voice_read_ahead(StreamVoice *voice, uint32_t self)
{
    if (!voice->left || (voice->flags & (STREAM_GOES_ON | STREAM_FLUSHED)) || voice->pausing != VOICE_RUNS
        || voice->piece[voice->next_to_read].status)
        return;
    const uint32_t to = stream_piece_room(voice, voice->next_to_read);
    const uint32_t manager = guest_thiscall(RESOURCE_MANAGER_CAST_VA, guest_thiscall(STREAM_FILES_VA, 0, 0, NULL), 0, NULL);
    const uint32_t arguments[7] = { voice->file[0], to, voice->piece_room, voice->position, (uint32_t)voice->read_bytes,
                                    self + (uint32_t)offsetof(StreamVoice, second_vtable), 0 };
    guest_thiscall(FILE_READ_ASK_VA, GUEST(const FileReaderHolder, manager)->reader, 7, arguments);
    voice->flags |= STREAM_GOES_ON;
}

static void stream_voice_hand_over(StreamVoice *voice, uint32_t self, uint32_t packet_va)
{
    while (voice->next_to_play != voice->next_to_read) {
        const uint32_t piece = voice->next_to_play, piece_va = self + (uint32_t)offsetof(StreamVoice, piece[piece]);
        *GUEST(StreamPacket, packet_va) = (StreamPacket){
            .data = stream_piece_room(voice, piece), .bytes = voice->piece[piece].bytes,
            .status_out = piece_va + (uint32_t)offsetof(StreamPiece, status),
        };
        voice->piece[piece].bytes = 0;
        const uint32_t arguments[3] = { voice->stream, packet_va, 0 };
        guest_thiscall(GUEST(const StreamProcessVtable, GUEST_U32(voice->stream))->process, 0, 3, arguments);
        voice->next_to_play++;
        if (voice->next_to_play == STREAM_PIECES)
            voice->next_to_play = 0;
    }
}

/* A pause begins once the stream is heard; before that it is dropped. */
static void stream_voice_pause_step(StreamVoice *voice, uint32_t status_va)
{
    if (voice->pausing == VOICE_TO_PAUSE) {
        const uint32_t arguments[2] = { voice->stream, status_va };
        GUEST_U32(status_va) = 0;
        guest_thiscall(GUEST(const SoundStreamVtable, GUEST_U32(voice->stream))->get_status, 0, 2, arguments);
        const bool heard = (GUEST_U32(status_va) & STREAM_STATUS_PLAYING) != 0;
        if (heard)
            sound_library(STREAM_PAUSE_VA, 2, (const uint32_t[]){ voice->stream, 1 });
        voice->pausing = heard ? VOICE_PAUSED : VOICE_RUNS;
    } else if (voice->pausing == VOICE_TO_GO_ON) {
        sound_library(STREAM_PAUSE_VA, 2, (const uint32_t[]){ voice->stream, 0 });
        voice->pausing = VOICE_RUNS;
    }
}

static void stream_voice_update(uint32_t self, uint32_t sound_va, uint32_t volume, uint32_t packet_va, uint32_t status_va)
{
    StreamVoice *voice = GUEST(StreamVoice, self);
    const VoiceSound *sound = GUEST(const VoiceSound, sound_va);
    int32_t pitch = sound->pitch;
    if (pitch <= PITCH_LOWEST)
        pitch = PITCH_LOWEST;
    else if (pitch >= PITCH_HIGHEST)
        pitch = PITCH_HIGHEST;
    sound_library(STREAM_PITCH_VA, 2, (const uint32_t[]){ voice->stream, (uint32_t)pitch });
    sound_library(STREAM_VOLUME_VA, 2, (const uint32_t[]){ voice->stream, volume });
    if (sound->mode == VOICE_POSITIONED) {
        const uint32_t *p = sound->position, *v = sound->velocity;
        sound_library(STREAM_POSITION_VA, 5, (const uint32_t[]){ voice->stream, p[0], p[1], p[2], SET_LATER });
        sound_library(STREAM_VELOCITY_VA, 5, (const uint32_t[]){ voice->stream, v[0], v[1], v[2], SET_LATER });
    }
    stream_voice_read_ahead(voice, self);
    stream_voice_hand_over(voice, self, packet_va);
    stream_voice_pause_step(voice, status_va);
}

/* thiscall (sound, volume); ret 8; the packet as local and three saved registers; no result. The status is written
 * over the first argument. sounds_writes_decline, as above. */
void sounds_glue_stream_voice_update(void)
{
    const uint32_t entry = g_esp, sound = guest_arg(0), volume = guest_arg(1);
    const uint32_t packet = entry - (uint32_t)sizeof(StreamPacket);
    g_esp = packet - 0x0Cu;
    stream_voice_update(g_ecx, sound, volume, packet, entry + 4u);
    g_esp = entry;
    guest_return(8);
}

/* 0x000D35D0 (from 0x000D3730): of the 64 sounds kept in places (SoundZones, below its zones), let the one in whose
 * zone the listener is be heard (the last, if in several) and the sound without a place not; out of all of them, the
 * other way round. */
#define PLACED_SOUND_HOLDS_VA 0x000D3CF0u      /* thiscall (point): placed_zone_holds */
#define PLACED_SOUND_HEAR_VA  0x000D3F90u      /* thiscall (): slot_hear */
#define PLACED_SOUND_HUSH_VA  0x000D3CC0u      /* thiscall (): clear_pending_80 */
enum { PLACED_SOUNDS = 64, PLACED_SOUND_BYTES = 0x90, SOUND_LISTENER_AT = 0x04 };
typedef struct {
    uint8_t sounds[PLACED_SOUNDS][PLACED_SOUND_BYTES];
    uint8_t unknown_0x2400[0x1404];
    int32_t everywhere;          /* +0x3804  the number of the sound without a place (PendingSounds.latest) */
    int32_t inside;              /* +0x3808  of the zone the listener was in, -1: none */
} PlacedSounds;
_Static_assert(offsetof(PlacedSounds, everywhere) == 0x3804, "PlacedSounds layout");

static uint32_t placed_sound_va(uint32_t self, int32_t number) { return self + (uint32_t)number * PLACED_SOUND_BYTES; }

static void placed_sounds_hear(uint32_t self)
{
    PlacedSounds *sounds = GUEST(PlacedSounds, self);
    int32_t inside = -1;

    for (int32_t i = 0; i < PLACED_SOUNDS; i++) {
        const uint32_t point = GUEST_U32(CUE_MANAGER_GLOBAL_VA) + SOUND_LISTENER_AT;
        if (guest_thiscall(PLACED_SOUND_HOLDS_VA, placed_sound_va(self, i), 1, &point) & 0xFFu)
            inside = i;
    }
    if (inside >= 0) {
        if (sounds->everywhere >= 0)
            guest_thiscall(PLACED_SOUND_HUSH_VA, placed_sound_va(self, sounds->everywhere), 0, NULL);
        guest_thiscall(PLACED_SOUND_HEAR_VA, placed_sound_va(self, inside), 0, NULL);
    } else if (sounds->inside >= 0) {
        guest_thiscall(PLACED_SOUND_HUSH_VA, placed_sound_va(self, sounds->inside), 0, NULL);
        if (sounds->everywhere >= 0)
            guest_thiscall(PLACED_SOUND_HEAR_VA, placed_sound_va(self, sounds->everywhere), 0, NULL);
    }
    sounds->inside = inside;
}

/* thiscall, no arguments; plain ret; four saved registers; its caller reads no result. Letting a sound be heard
 * takes objects from the pool: sounds_writes_decline. */
void sounds_glue_placed_sounds_hear(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    placed_sounds_hear(g_ecx);
    g_esp = entry;
    guest_return(0);
}
