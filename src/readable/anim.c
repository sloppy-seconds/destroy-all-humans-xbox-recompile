/*
 * Keyframe tracks: a value over time, stored as keys at 1/60 s ticks. Found
 * under the zap gun's arc (its texture animation), but general.
 *
 * Both lookups take a starting index (the last result, so a track played
 * forwards finds its place at once) and return the index i of the first key
 * later than t whose predecessor is not: key i-1 holds at t.
 */
#include "readable.h"
#include <stdbool.h>
#include "types/anim.h"

#include <string.h>

/* A key that holds a value until the next. */
typedef struct {
    int16_t  tick;               /* +0x00 time in 1/60 s */
    uint16_t pad;
    uint32_t value;              /* +0x04 */
} StepKey;

/* A key on a curve: the value there and the slopes into and out of it. */
typedef struct {
    int16_t  tick;               /* +0x00 */
    uint16_t pad;
    float    value;              /* +0x04 */
    float    slope_in;           /* +0x08 */
    float    slope_out;          /* +0x0C */
} CurveKey;
_Static_assert(sizeof(StepKey) == 8, "StepKey size");
_Static_assert(sizeof(CurveKey) == 16, "CurveKey size");

#define TWO_VA              0x00226194u
#define THREE_VA            0x00226190u

/* 0x000CE410: the held value at t. Returns the index found (count when t is
 * past the last key, whose value then holds). Comparisons are false for a
 * NaN t, so it runs to the end. The original's loop is unrolled by four:
 * the same keys, tested in the same order. */
static int32_t step_track_sample(const KeyTrack *tr, float t, uint32_t *out, int32_t start)
{
    const StepKey *k = GUEST(const StepKey, tr->keys_va);
    int32_t i;
    for (i = start; i < tr->count; i++)
        if (t >= tick_time(k[i - 1].tick) && tick_time(k[i].tick) > t)
            break;
    *out = k[i - 1].value;
    return i;
}

void anim_glue_step_track_sample(void)
{
    uint32_t out = guest_arg(1);
    g_eax = (uint32_t)step_track_sample(GUEST(const KeyTrack, g_ecx), *GUEST(float, g_esp + 4u),
                                        GUEST(uint32_t, out), (int32_t)guest_arg(2));
    guest_return(12);
}

/* 0x000CDF40: the curve's value at t: a cubic Hermite between key i-1 and
 * key i, u = (t - t0) / (t1 - t0), with key i-1's out slope and key i's in
 * slope. Past the last key, its value. Returns the index found. */
int32_t curve_track_sample(const KeyTrack *tr, float t, float *out, int32_t start)
{
    const CurveKey *k = GUEST(const CurveKey, tr->keys_va);
    int32_t i;
    for (i = start; i < tr->count; i++)
        if (t >= tick_time(k[i - 1].tick) && tick_time(k[i].tick) > t)
            break;
    if (i == tr->count) {
        *out = k[tr->count - 1].value;
        return i;
    }
    const CurveKey *a = &k[i - 1], *b = &k[i];
    float t0 = tick_time(a->tick);
    float u = (t - t0) / (tick_time(b->tick) - t0);
    const float two = *GUEST(const float, TWO_VA), three = *GUEST(const float, THREE_VA);
    float p0 = a->value, m0 = a->slope_out, p1 = b->value, m1 = b->slope_in;
    /* p(u) = c3 u^3 + c2 u^2 + m0 u + p0 */
    float c3 = ((p0 * two - p1 * two) + m1) + m0;
    float c2 = ((p1 * three - p0 * three) - m0 * two) - m1;
    *out = ((c3 * u + c2) * u + m0) * u + p0;
    return i;
}

void anim_glue_curve_track_sample(void)
{
    uint32_t out = guest_arg(1);
    g_eax = (uint32_t)curve_track_sample(GUEST(const KeyTrack, g_ecx), *GUEST(float, g_esp + 4u),
                                         GUEST(float, out), (int32_t)guest_arg(2));
    guest_return(12);
}

int anim_writes_arg1_word(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(1), 4); }

/* ---------------------------------------------------------------- texture animation */

/* A texture animation: nine tracks over time. Two vec3 curves (colours, as
 * far as the uses show), six scalar curves for a value and the 2D texture
 * transform, and a step track that picks the texture frame. */
typedef struct {
    uint32_t unknown_0x00;
    KeyTrack colour_a;           /* +0x04 vec3 -> target +0x50 */
    KeyTrack colour_b;           /* +0x0C vec3 -> target +0x5C */
    KeyTrack value_68;           /* +0x14 -> target +0x68 */
    KeyTrack offset_u;           /* +0x1C -> target +0x08 */
    KeyTrack offset_v;           /* +0x24 -> target +0x0C */
    KeyTrack scale_u;            /* +0x2C -> target +0x10 */
    KeyTrack scale_v;            /* +0x34 -> target +0x14 */
    KeyTrack angle;              /* +0x3C -> target +0x18 */
    KeyTrack frame;              /* +0x44 step: texture frame */
} TextureAnim;
_Static_assert(offsetof(TextureAnim, frame) == 0x44, "TextureAnim.frame");

/* Where each track's search resumes: nine 16-bit indices, all 1 at the start
 * (weapons.c anim_cursors_reset). */
enum { CUR_COLOUR_A, CUR_COLOUR_B, CUR_VALUE_68, CUR_OFFSET_U, CUR_OFFSET_V,
       CUR_SCALE_U, CUR_SCALE_V, CUR_ANGLE, CUR_FRAME, CURSORS };

#define VEC3_TRACK_SAMPLE_VA  0x000CD0B0u
#define CURVE_TRACK_SAMPLE_VA 0x000CDF40u
#define STEP_TRACK_SAMPLE_VA  0x000CE410u
#define SET_TEXTURE_FRAME_VA  0x000E5FF0u
#define UV_TRANSFORM_BUILD_VA 0x000E5970u

/* Sample one track through its routine; `out` is a guest address. */
static void sample(uint32_t fn, uint32_t track, uint32_t t_bits, uint32_t out, uint16_t *cursor, uint32_t frame)
{
    uint32_t args[3] = { t_bits, out, (uint32_t)(int32_t)(int16_t)*cursor };
    g_esp = frame;
    *cursor = (uint16_t)guest_call(fn, track, g_edx, 3, args);
}

/* 0x000CE9E0: evaluate the animation at time t into `target` (a material:
 * colours at +0x50/+0x5C, a value at +0x68, the UvTransform at +0x08, the
 * texture frame), then rebuild the texture transform. Tracks without keys
 * are left alone. The original uses its own argument slots as scratch: the
 * scalar outputs for +0x68 and the angle go through the target pointer's
 * slot (`slot_target`), the frame through the cursors pointer's
 * (`slot_cursors`), and the vec3s through a local (`local`). */
static void texture_anim_eval(const TextureAnim *a, uint32_t a_va, uint32_t t_bits, uint16_t *cur,
                              uint32_t target, uint32_t slot_target, uint32_t slot_cursors,
                              uint32_t local, uint32_t frame)
{
#define TRACK(field) (a_va + (uint32_t)offsetof(TextureAnim, field))
    if (a->colour_a.count) {
        sample(VEC3_TRACK_SAMPLE_VA, TRACK(colour_a), t_bits, local, &cur[CUR_COLOUR_A], frame);
        memcpy(GUEST(uint8_t, target + 0x50u), GUEST(uint8_t, local), 12);
    }
    if (a->colour_b.count) {
        sample(VEC3_TRACK_SAMPLE_VA, TRACK(colour_b), t_bits, local, &cur[CUR_COLOUR_B], frame);
        memcpy(GUEST(uint8_t, target + 0x5Cu), GUEST(uint8_t, local), 12);
    }
    if (a->value_68.count) {
        sample(CURVE_TRACK_SAMPLE_VA, TRACK(value_68), t_bits, slot_target, &cur[CUR_VALUE_68], frame);
        GUEST_U32(target + 0x68u) = GUEST_U32(slot_target);
    }
    if (a->offset_u.count)
        sample(CURVE_TRACK_SAMPLE_VA, TRACK(offset_u), t_bits, target + 0x08u, &cur[CUR_OFFSET_U], frame);
    if (a->offset_v.count)
        sample(CURVE_TRACK_SAMPLE_VA, TRACK(offset_v), t_bits, target + 0x0Cu, &cur[CUR_OFFSET_V], frame);
    if (a->angle.count) {
        sample(CURVE_TRACK_SAMPLE_VA, TRACK(angle), t_bits, slot_target, &cur[CUR_ANGLE], frame);
        GUEST_U32(target + 0x18u) = GUEST_U32(slot_target);
    }
    if (a->scale_u.count)
        sample(CURVE_TRACK_SAMPLE_VA, TRACK(scale_u), t_bits, target + 0x10u, &cur[CUR_SCALE_U], frame);
    if (a->scale_v.count)
        sample(CURVE_TRACK_SAMPLE_VA, TRACK(scale_v), t_bits, target + 0x14u, &cur[CUR_SCALE_V], frame);
    if (a->frame.count) {
        sample(STEP_TRACK_SAMPLE_VA, TRACK(frame), t_bits, slot_cursors, &cur[CUR_FRAME], frame);
        uint32_t args[2] = { 0, GUEST_U32(slot_cursors) };
        g_esp = frame;
        guest_call(SET_TEXTURE_FRAME_VA, target, g_edx, 2, args);
    }
    g_esp = frame;
    guest_call(UV_TRANSFORM_BUILD_VA, target, g_edx, 0, NULL);
#undef TRACK
}

void anim_glue_texture_anim_eval(void)
{
    uint32_t entry = g_esp;
    uint32_t t_bits = guest_arg(1), cursors = guest_arg(3), target = guest_arg(4);
    /* frame: sub 0xC, then ebx, ebp, esi, edi saved */
    texture_anim_eval(GUEST(const TextureAnim, g_ecx), g_ecx, t_bits, GUEST(uint16_t, cursors), target,
                      entry + 0x14u, entry + 0x10u, entry - 0x0Cu, entry - 0x1Cu);
    g_esp = entry;
    guest_return(20);
}

/* The frame switch changes texture reference counts (0xE6430 / 0xE6410):
 * not repeatable, so animations with a frame track run the original alone. */
int anim_writes_texture_anim_eval(GuestRange *out, int max)
{
    const TextureAnim *a = GUEST(const TextureAnim, g_ecx);
    if (a->frame.count)
        return -1;
    int n = add_write_range(out, max, 0, guest_arg(4) + 0x08u, 0x64u);
    return add_write_range(out, max, n, guest_arg(3), CURSORS * 2u);
}

/* ---------------------------------------------------------------- playing it */

/* Plays a texture animation on a material (the zap gun's arc has one). */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t instance_va;        /* +0x10 -> +0x0C must be set, +0x10 the clip */
    uint8_t  unknown_0x14[0x10];
    uint32_t target_va;          /* +0x24 the material */
    uint16_t cursors[CURSORS];   /* +0x28 */
    uint16_t pad_0x3A;
    float    time;               /* +0x3C seconds into the clip */
    uint8_t  playing;            /* +0x40 */
} TextureAnimPlayer;
_Static_assert(offsetof(TextureAnimPlayer, cursors) == 0x28, "TextureAnimPlayer.cursors");
_Static_assert(offsetof(TextureAnimPlayer, time) == 0x3C, "TextureAnimPlayer.time");
_Static_assert(offsetof(TextureAnimPlayer, playing) == 0x40, "TextureAnimPlayer.playing");

/* The clip: its animation at +0x0C, its length at +0x30. */
#define CLIP_ANIM(clip)   GUEST_U32((clip) + 0x0Cu)
#define CLIP_PERIOD(clip) (*GUEST(const float, (clip) + 0x30u))
#define ANIM_CURSORS_RESET_VA  0x00093260u
#define TEXTURE_ANIM_EVAL_VA   0x000CE9E0u

/* The clip being played, or 0 when there is nothing to play. */
static uint32_t player_clip(const TextureAnimPlayer *p)
{
    if (!p->playing || !p->instance_va || !GUEST_U32(p->instance_va + 0x0Cu))
        return 0;
    uint32_t clip = GUEST_U32(p->instance_va + 0x10u);
    return clip && CLIP_ANIM(clip) ? clip : 0;
}

/* 0x000933E0: advance by dt; past the clip's end, rewind the cursors and
 * bring the time back into (.., period] by whole periods. Then evaluate the
 * animation onto the material, from the previous time to the new. The
 * original leaves the period in the dt argument's slot (`dt_slot`) and
 * keeps the previous time at `prev_slot`. */
static void texture_anim_player_update(TextureAnimPlayer *p, uint32_t p_va, uint32_t dt_slot,
                                       uint32_t prev_slot, uint32_t frame)
{
    uint32_t clip = player_clip(p);
    if (!clip)
        return;
    float period = CLIP_PERIOD(clip);
    memcpy(GUEST(uint8_t, prev_slot), &p->time, 4);
    double t = x87_add(*GUEST(float, dt_slot), p->time);
    p->time = (float)t;
    memcpy(GUEST(uint8_t, dt_slot), &period, 4);
    if (!(x87_compare(t, period) & (X87_C0 | X87_C3))) {          /* t > period */
        g_esp = frame;
        guest_call(ANIM_CURSORS_RESET_VA, p_va + (uint32_t)offsetof(TextureAnimPlayer, cursors), g_edx, 0, NULL);
        double w = p->time;
        do
            w = x87_sub(w, period);
        while (!(x87_compare(w, period) & (X87_C0 | X87_C3)));     /* w > period */
        p->time = (float)w;
    }
    uint32_t time_bits, period_bits;
    memcpy(&time_bits, &p->time, 4);
    memcpy(&period_bits, &period, 4);
    uint32_t args[5] = { GUEST_U32(prev_slot), time_bits, period_bits,
                         p_va + (uint32_t)offsetof(TextureAnimPlayer, cursors), p->target_va };
    g_esp = frame;
    guest_call(TEXTURE_ANIM_EVAL_VA, CLIP_ANIM(clip), g_edx, 5, args);
}

void anim_glue_texture_anim_player_update(void)
{
    uint32_t entry = g_esp;
    /* frame: the scratch slot (push ecx) at entry-4, then esi saved */
    texture_anim_player_update(GUEST(TextureAnimPlayer, g_ecx), g_ecx, entry + 4u, entry - 4u, entry - 8u);
    g_esp = entry;
    guest_return(4);
}

/* Writes the cursors and the time, and through texture_anim_eval the
 * material; with a frame track that is not repeatable (see above). */
int anim_writes_texture_anim_player_update(GuestRange *out, int max)
{
    const TextureAnimPlayer *p = GUEST(const TextureAnimPlayer, g_ecx);
    uint32_t clip = player_clip(p);
    if (!clip)
        return 0;
    if (GUEST(const TextureAnim, CLIP_ANIM(clip))->frame.count)
        return -1;
    int n = add_write_range(out, max, 0, g_ecx + 0x28u, 0x18u);
    return add_write_range(out, max, n, p->target_va + 0x08u, 0x64u);
}


/* 0x000CEB80: texture_anim_eval without memory: the texture animation at time t onto a material,
 * every search from the first key, and what has no track taken from another material (all but the
 * value at +0x68, which stays). The texture frame is set even when it comes from there; the texture
 * transform is rebuilt last. */
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t offset_u, offset_v;         /* +0x08  floats, carried as words */
    uint32_t scale_u, scale_v;           /* +0x10 */
    uint32_t angle;                      /* +0x18 */
    uint8_t  unknown_0x1C[0x34];
    uint32_t colour_a[3], colour_b[3];   /* +0x50, +0x5C */
    uint32_t value_68;                   /* +0x68 */
    uint32_t frame;                      /* +0x6C  a texture handle */
} AnimatedMaterial;
_Static_assert(offsetof(AnimatedMaterial, colour_a) == 0x50, "AnimatedMaterial layout");
_Static_assert(offsetof(AnimatedMaterial, frame) == 0x6C, "AnimatedMaterial layout");

typedef struct { uint32_t anim, time, target, defaults; } MaterialAnimPass;

/* Room the pass uses: a vector, and a word each for the numbers and the frame. */
typedef struct { uint32_t vector, number, frame; } MaterialAnimRoom;

/* Sample the track at this place in the animation; false when it has no keys. */
static bool pass_sample(const MaterialAnimPass *pass, uint32_t routine, size_t track_at, uint32_t out)
{
    const uint32_t track = pass->anim + (uint32_t)track_at, args[3] = { pass->time, out, 1 };
    if (!GUEST(const KeyTrack, track)->count)
        return false;
    guest_thiscall(routine, track, 3, args);
    return true;
}

static void pass_colour(const MaterialAnimPass *pass, size_t track_at, size_t field_at, uint32_t vector)
{
    const bool sampled = pass_sample(pass, VEC3_TRACK_SAMPLE_VA, track_at, vector);
    const uint32_t from = sampled ? vector : pass->defaults + (uint32_t)field_at;
    memcpy(GUEST(uint8_t, pass->target + (uint32_t)field_at), GUEST(const uint8_t, from), 3 * sizeof(float));
}

/* a number sampled right into the material */
static void pass_number(const MaterialAnimPass *pass, size_t track_at, size_t field_at)
{
    const uint32_t field = pass->target + (uint32_t)field_at;
    if (!pass_sample(pass, CURVE_TRACK_SAMPLE_VA, track_at, field))
        *GUEST(uint32_t, field) = *GUEST(const uint32_t, pass->defaults + (uint32_t)field_at);
}

static void material_anim_apply(const MaterialAnimPass *pass, const MaterialAnimRoom *room)
{
    AnimatedMaterial *target = GUEST(AnimatedMaterial, pass->target);
    const AnimatedMaterial *defaults = GUEST(const AnimatedMaterial, pass->defaults);

    pass_colour(pass, offsetof(TextureAnim, colour_a), offsetof(AnimatedMaterial, colour_a), room->vector);
    pass_colour(pass, offsetof(TextureAnim, colour_b), offsetof(AnimatedMaterial, colour_b), room->vector);
    if (pass_sample(pass, CURVE_TRACK_SAMPLE_VA, offsetof(TextureAnim, value_68), room->number))
        target->value_68 = *GUEST(const uint32_t, room->number);
    pass_number(pass, offsetof(TextureAnim, offset_u), offsetof(AnimatedMaterial, offset_u));
    pass_number(pass, offsetof(TextureAnim, offset_v), offsetof(AnimatedMaterial, offset_v));
    if (pass_sample(pass, CURVE_TRACK_SAMPLE_VA, offsetof(TextureAnim, angle), room->number))
        target->angle = *GUEST(const uint32_t, room->number);
    else
        target->angle = defaults->angle;
    pass_number(pass, offsetof(TextureAnim, scale_u), offsetof(AnimatedMaterial, scale_u));
    pass_number(pass, offsetof(TextureAnim, scale_v), offsetof(AnimatedMaterial, scale_v));

    uint32_t set_frame[2] = { 0, 0 };                /* the material's first texture */
    if (pass_sample(pass, STEP_TRACK_SAMPLE_VA, offsetof(TextureAnim, frame), room->frame))
        set_frame[1] = *GUEST(const uint32_t, room->frame);
    else
        set_frame[1] = defaults->frame;
    guest_thiscall(SET_TEXTURE_FRAME_VA, pass->target, 2, set_frame);
    guest_thiscall(UV_TRANSFORM_BUILD_VA, pass->target, 0, NULL);
}

/* thiscall (t, target, defaults); ret 0xC; its one caller reads no result. The frame is the vector
 * and four saved registers; the number goes through the target's argument slot and the frame
 * through the defaults'. */
void anim_glue_material_anim_apply(void)
{
    const uint32_t entry = g_esp;
    const MaterialAnimPass pass = { g_ecx, guest_arg(0), guest_arg(1), guest_arg(2) };
    const MaterialAnimRoom room = { entry - 0x0Cu, entry + 8u, entry + 0x0Cu };
    g_esp = entry - 0x1Cu;
    material_anim_apply(&pass, &room);
    g_esp = entry;
    guest_return(12);
}

int handles_replace_ranges(GuestRange *out, int max, uint32_t slot_at);              /* handles.c */
int handles_add_use_ranges(GuestRange *out, int max, int n, int16_t handle);

/* Setting the texture frame of a material, whichever key of the track it comes from. */
static int texture_frame_ranges(GuestRange *out, int max, const KeyTrack *frame, uint32_t target)
{
    const StepKey *key = GUEST(const StepKey, frame->keys_va);
    int n = handles_replace_ranges(out, max, target + (uint32_t)offsetof(AnimatedMaterial, frame));
    for (int32_t i = 0; i < frame->count && n >= 0; i++)
        n = handles_add_use_ranges(out, max, n, (int16_t)key[i].value);
    return n;
}

/* the material from the offsets up to its texture, and the texture's use count */
static int material_ranges(GuestRange *out, int max, int n, uint32_t target)
{
    const uint32_t first = (uint32_t)offsetof(AnimatedMaterial, offset_u);
    return n < 0 ? -1 : add_write_range(out, max, n, target + first,
                                        (uint32_t)offsetof(AnimatedMaterial, frame) - first);
}

int anim_writes_material_anim_apply(GuestRange *out, int max)
{
    const KeyTrack *frame = &GUEST(const TextureAnim, g_ecx)->frame;
    int n = texture_frame_ranges(out, max, frame, guest_arg(1));
    if (n >= 0 && !frame->count)
        n = handles_add_use_ranges(out, max, n, (int16_t)GUEST(const AnimatedMaterial, guest_arg(2))->frame);
    n = material_ranges(out, max, n, guest_arg(1));
    return n < 0 ? -1 : add_write_range(out, max, n, g_esp + 8u, 2 * sizeof(uint32_t));
}

/* 0x0011DAC0: play a texture animation on: move the time by dt and put the animation at the new
 * time on the material. Past the end a looping one starts its searches again and takes whole
 * lengths off the time; any other stops there, showing its end once more. Returns whether it was
 * playing. */
enum { MATERIAL_ANIM_LOOPS = 1, MATERIAL_ANIM_PLAYS = 2 };
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t target;             /* +0x10  AnimatedMaterial * */
    float    length;             /* +0x14  seconds */
    uint32_t anim;               /* +0x18  TextureAnim * */
    uint16_t cursors[CURSORS];   /* +0x1C */
    uint16_t unknown_0x2E;
    float    time;               /* +0x30 */
    uint32_t flags;              /* +0x34 */
} MaterialAnimPlayer;
_Static_assert(offsetof(MaterialAnimPlayer, cursors) == 0x1C, "MaterialAnimPlayer layout");
_Static_assert(offsetof(MaterialAnimPlayer, flags) == 0x34, "MaterialAnimPlayer layout");

static bool material_anim_play(uint32_t player_va, float dt)
{
    MaterialAnimPlayer *p = GUEST(MaterialAnimPlayer, player_va);
    uint32_t args[5];
    if (!(p->flags & MATERIAL_ANIM_PLAYS))
        return false;
    memcpy(&args[0], &p->time, sizeof args[0]);
    p->time = (float)x87_add(dt, p->time);
    if (p->time > p->length) {
        if (p->flags & MATERIAL_ANIM_LOOPS) {
            for (int i = 0; i < CURSORS; i++)
                p->cursors[i] = 1;
            while (p->time > p->length)
                p->time = (float)x87_sub(p->time, p->length);
        } else {
            p->flags &= ~(uint32_t)MATERIAL_ANIM_PLAYS;
            p->time = p->length;
        }
    }
    memcpy(&args[1], &p->time, sizeof args[1]);
    memcpy(&args[2], &p->length, sizeof args[2]);
    args[3] = player_va + (uint32_t)offsetof(MaterialAnimPlayer, cursors);
    args[4] = p->target;
    guest_thiscall(TEXTURE_ANIM_EVAL_VA, p->anim, 5, args);
    return true;
}

/* thiscall (dt); ret 4; the result is al; a local and one saved register */
void anim_glue_material_anim_play(void)
{
    const uint32_t entry = g_esp;
    const float dt = *GUEST(const float, entry + 4u);
    g_esp = entry - 8u;
    const bool playing = material_anim_play(g_ecx, dt);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (playing ? 1u : 0u);
    guest_return(4);
}

int anim_writes_material_anim_play(GuestRange *out, int max)
{
    const MaterialAnimPlayer *p = GUEST(const MaterialAnimPlayer, g_ecx);
    const uint32_t first = (uint32_t)offsetof(MaterialAnimPlayer, cursors);
    if (!(p->flags & MATERIAL_ANIM_PLAYS))
        return 0;
    const KeyTrack *frame = &GUEST(const TextureAnim, p->anim)->frame;
    int n = frame->count ? texture_frame_ranges(out, max, frame, p->target) : 0;
    n = material_ranges(out, max, n, p->target);
    return n < 0 ? -1 : add_write_range(out, max, n, g_ecx + first, (uint32_t)sizeof *p - first);
}

/* 0x000CF0B0: the next value of a curve. With samples, bump the out-pointer argument
 * slot by 4, set the start slot to 1, and tail-jump curve_track_sample with the track at
 * self + 4; the callee's ret 0xC pops the three argument slots. Without any (+0x08 is 0),
 * the third argument points at the value to copy instead, at its +4, and is the result. */
#define CURVE_TRACK_SAMPLE_CF0B0_VA 0x000CDF40u

typedef struct { uint8_t unknown_0x00[8]; uint32_t samples; } CurveCF0B0;          /* +0x08 */
typedef struct { uint32_t unknown_0x00; uint32_t value; } CurveValueCF0B0;         /* +0x04 */

/* false when the curve has no samples and the fallback was copied */
static bool curve_sample_next(uint32_t track, uint32_t *out_slot, uint32_t *start_slot)
{
    if (!GUEST(const CurveCF0B0, track)->samples) {
        GUEST(CurveValueCF0B0, *out_slot)->value = GUEST(const CurveValueCF0B0, *start_slot)->value;
        return false;
    }
    *out_slot += 4u;
    *start_slot = 1u;
    guest_tail_jump(CURVE_TRACK_SAMPLE_CF0B0_VA, track + 4u);
    return true;
}

void anim_glue_curve_sample_next(void)
{
    const uint32_t fallback = guest_arg(2);
    if (!curve_sample_next(g_ecx, GUEST(uint32_t, g_esp + 8u), GUEST(uint32_t, g_esp + 0xCu))) {
        g_eax = fallback;
        guest_return(12);
    }
}

int anim_writes_curve_sample_next(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GUEST_U32(g_esp + 8u) + 4u, 4u);
}

/* ---- a curve of two keys, from one value to another ---- */

#define CURVE_KEYS_ALLOCATE_VA 0x000CF000u   /* thiscall (count) */
#define CURVE_FLOOR_VA         0x000D41E0u   /* (float); on the x87 */
#define CURVE_TO_INTEGER_VA    0x00139AF0u   /* argument on the x87 */
#define CURVE_SAMPLE_VA        0x000CDF40u   /* thiscall (time, out, start) */
#define TICKS_PER_SECOND_VA    0x002329CCu   /* 60.0f */
#define CURVE_HALF_VA          0x00225C3Cu   /* 0.5f */

typedef struct { uint32_t unknown_0x00; KeyTrack track; } CurveHolder;      /* +0x04 */
_Static_assert(offsetof(CurveHolder, track) == 0x04, "CurveHolder layout");
int memory_alloc_16_object_writes(GuestRange *out, int max, int n, uint32_t size);  /* memory.c */

/* the arguments; the original reuses the first three */
typedef struct {
    union { uint32_t from; float value; };           /* a CurveKey *; then the value sampled */
    union { uint32_t to; float slope_out; };         /* a CurveKey *; then the first key's slope */
    union { uint32_t running; float slope_in; };     /* a CurveHolder *; then the running curve's slope */
    uint32_t time;                                   /* a float */
    float    seconds;
} BlendCurveArgs;
_Static_assert(sizeof(BlendCurveArgs) == 0x14, "BlendCurveArgs layout");

/* the nearest tick; the runtime's own rounding */
static int16_t curve_tick(float ticks_and_half)
{
    uint32_t bits;
    memcpy(&bits, &ticks_and_half, sizeof bits);
    guest_thiscall(CURVE_FLOOR_VA, 0, 1, &bits);             /* its result stays on the x87 */
    return (int16_t)guest_thiscall(CURVE_TO_INTEGER_VA, 0, 0, NULL);
}

/* A key is made in a local and copied whole, with whatever is in its unused halfword (kept). */
static void curve_key_store(uint32_t holder_va, int i, CurveKey *key, int16_t tick, float value, float slope_in, float slope_out)
{
    key->tick = tick;
    key->value = value;
    key->slope_in = slope_in;
    key->slope_out = slope_out;
    GUEST(CurveKey, GUEST(const CurveHolder, holder_va)->track.keys_va)[i] = *key;
}

/* 0x000CF0F0: make a curve from one value to another in some seconds. When a curve is running
 * already, the new one starts from the first value at the slope (the running curve's first value
 * less that), and ends at what the running one is at `time`, at the slope into its first key turned
 * round (as written; the second value is not used). Otherwise both slopes are 0. */
static void blend_curve_make(uint32_t holder_va, BlendCurveArgs *args, uint32_t args_va, CurveKey *key)
{
    const uint32_t track_va = holder_va + (uint32_t)offsetof(CurveHolder, track), keys = 2;
    const float half = *GUEST(const float, CURVE_HALF_VA);

    if (!GUEST(const CurveHolder, holder_va)->track.count)
        guest_thiscall(CURVE_KEYS_ALLOCATE_VA, track_va, 1, &keys);
    const KeyTrack *running = &GUEST(const CurveHolder, args->running)->track;
    if (!running->count) {
        curve_key_store(holder_va, 0, key, curve_tick(0.5f), GUEST(const CurveKey, args->from)->value, 0.0f, 0.0f);
        const int16_t end = curve_tick(args->seconds * *GUEST(const float, TICKS_PER_SECOND_VA) + half);
        curve_key_store(holder_va, 1, key, end, GUEST(const CurveKey, args->to)->value, 0.0f, 0.0f);
        return;
    }
    const uint32_t running_va = args->running + (uint32_t)offsetof(CurveHolder, track);
    const uint32_t sample[3] = { args->time, args_va, 1 };
    const float from = GUEST(const CurveKey, args->from)->value;
    const float running_first = GUEST(const CurveKey, running->keys_va)->value;
    args->slope_out = running_first - from;
    args->slope_in = from;
    curve_key_store(holder_va, 0, key, curve_tick(0.5f), from, 0.0f, args->slope_out);
    guest_thiscall(CURVE_SAMPLE_VA, running_va, 3, sample);
    args->slope_in = GUEST(const CurveKey, running->keys_va)->slope_in;
    const int16_t end = curve_tick(args->seconds * *GUEST(const float, TICKS_PER_SECOND_VA) + half);
    curve_key_store(holder_va, 1, key, end, args->value, 0.0f - args->slope_in, 0.0f);
}

/* thiscall (from, to, running curve, time, seconds); ret 0x14; its one caller (0x000CC410) uses no
 * result */
void anim_glue_blend_curve_make(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    blend_curve_make(g_ecx, GUEST(BlendCurveArgs, entry + 4u), entry + 4u, GUEST(CurveKey, entry - (uint32_t)sizeof(CurveKey)));
    g_esp = entry;
    guest_return(20);
}

/* the keys, allocated first when there are none yet, and the three arguments reused */
int anim_writes_blend_curve_make(GuestRange *out, int max)
{
    const uint32_t two_keys = 2 * (uint32_t)sizeof(CurveKey);
    const CurveHolder *holder = GUEST(const CurveHolder, g_ecx);
    int n = add_write_range(out, max, 0, g_esp + 4u, (uint32_t)offsetof(BlendCurveArgs, time));
    if (holder->track.count)
        return add_write_range(out, max, n, holder->track.keys_va, two_keys);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(CurveHolder, track), sizeof(KeyTrack));
    return memory_alloc_16_object_writes(out, max, n, two_keys);
}

/* ---- the messages a texture animation's player is given ---- */

#define MATERIAL_ANIM_PLAY_VA 0x0011DAC0u    /* thiscall (dt) */
#define LIST_MESSAGE_VA       0x00111650u    /* thiscall (message) */
#define MESSAGE_SIMULATE      0xD2EB1B81u    /* every frame, with the seconds */
typedef struct { uint32_t unknown_0x00, id, seconds; } AnimMessage;
int containers_writes_list_message(GuestRange *out, int max);                       /* containers.c */

/* 0x0011DC50 (slot 0 of the vtable 0x00235F40): play on when it is told that time has passed; then
 * what its base class does with any message: enter or leave the list of what is played. */
static uint32_t material_anim_message(uint32_t player_va, uint32_t message_va)
{
    const AnimMessage *message = GUEST(const AnimMessage, message_va);
    if (message->id == MESSAGE_SIMULATE) {
        const uint32_t seconds = message->seconds;
        guest_thiscall(MATERIAL_ANIM_PLAY_VA, player_va, 1, &seconds);
    }
    return guest_thiscall(LIST_MESSAGE_VA, player_va, 1, &message_va);
}

/* thiscall (message); ret 4; the base class's result is handed on */
void anim_glue_material_anim_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 8u;
    g_eax = material_anim_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

/* one or the other: the base class does nothing with the message that time has passed */
int anim_writes_material_anim_message(GuestRange *out, int max)
{
    return GUEST(const AnimMessage, guest_arg(0))->id == MESSAGE_SIMULATE ? anim_writes_material_anim_play(out, max)
                                                                          : containers_writes_list_message(out, max);
}
