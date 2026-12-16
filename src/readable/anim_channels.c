/*
 * Three small accessors on an object's animation channels.
 *
 * An animated object keeps its instance at +0x28 (the 0x58-byte object 0x001092A0
 * builds); the instance's +0x08 is its animator, or 0 when the object has none. The
 * animator holds four channels of 0x70 bytes (src/readable/animation.c): the clip at
 * +0x00, the channel's time in seconds at +0x08, its playback rate at +0x10.
 *
 * The jetpack's state handlers use all three on the jetpack's own object, channel 0:
 * the clip in flight gates Opening and closing (channel_progress), and the Active
 * state sets channel 0's rate from the clip's duration (channel_clip_duration,
 * channel_set_rate). Locomotion reads the same progress (0x00028220) as a clip phase.
 * Earlier readings called 0x0004F470 / 0x0004F4C0 "supply get / add": they read and
 * write the animation channel, not a supply (issues/041).
 */
#include "readable.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    uint32_t clip;          /* +0x00 the clip playing, 0 for none */
    uint32_t unknown_0x04;
    float time;             /* +0x08 seconds into the clip */
    uint32_t unknown_0x0C;
    float rate;             /* +0x10 seconds of clip per second */
    uint8_t unknown_0x14[0x5C];
} AnimChannel;
_Static_assert(sizeof(AnimChannel) == 0x70, "an animator channel is 0x70 bytes");

typedef struct {
    uint8_t unknown_0x00[0x30];
    float duration;         /* +0x30 seconds */
} ClipHeader;

#define OBJECT_INSTANCE   0x28u   /* object: its animated instance */
#define INSTANCE_ANIMATOR 0x08u   /* instance: its animator (the channel array), or 0 */
#define F_ZERO_VA         0x00225C20u   /* 0.0f */
#define F_ONE_VA          0x00225C28u   /* 1.0f */

/* the object's channel `index`, or 0 when the object has no animator */
static uint32_t channel_of(uint32_t object, uint32_t index)
{
    const uint32_t instance = GUEST_U32(object + OBJECT_INSTANCE);
    const uint32_t animator = GUEST_U32(instance + INSTANCE_ANIMATOR);
    return animator ? animator + index * (uint32_t)sizeof(AnimChannel) : 0u;
}

static float gf(uint32_t va) { return *GUEST(float, va); }

/*
 * 0x00028220 - how far channel `index` is through its clip: time / duration. An object
 * with no animator answers 0, a channel with no clip 1 - "finished", which is what
 * lets a state handler that waits for its clip move on when there is none.
 */
double channel_progress(uint32_t object, uint32_t index)
{
    const uint32_t chan = channel_of(object, index);
    if (!chan)
        return gf(F_ZERO_VA);
    const AnimChannel *c = GUEST(AnimChannel, chan);
    if (!c->clip)
        return gf(F_ONE_VA);
    return x87_div(c->time, GUEST(ClipHeader, c->clip)->duration);
}

/* 0x0004F470 - the duration of channel `index`'s clip; 0 without animator or clip. */
double channel_clip_duration(uint32_t object, uint32_t index)
{
    const uint32_t chan = channel_of(object, index);
    const uint32_t clip = chan ? GUEST(AnimChannel, chan)->clip : 0u;
    return clip ? GUEST(ClipHeader, clip)->duration : gf(F_ZERO_VA);
}

/*
 * 0x0004F4C0 - set channel `index`'s playback rate (nothing without an animator). The
 * value goes through the FPU on its way, which quiets a signalling NaN; the round trip
 * through double here does the same.
 */
void channel_set_rate(uint32_t object, float rate, uint32_t index)
{
    const uint32_t chan = channel_of(object, index);
    if (chan)
        GUEST(AnimChannel, chan)->rate = (float)(double)rate;
}

/* ---- glue ---- */

static float stack_float(unsigned i)
{
    const uint32_t bits = guest_arg(i);
    float f;
    memcpy(&f, &bits, 4);
    return f;
}

void anim_channels_glue_progress(void)
{
    const double r = channel_progress(g_ecx, guest_arg(0));
    guest_return(4);
    guest_return_st0(r);
}

void anim_channels_glue_clip_duration(void)
{
    const double r = channel_clip_duration(g_ecx, guest_arg(0));
    guest_return(4);
    guest_return_st0(r);
}

void anim_channels_glue_set_rate(void)
{
    channel_set_rate(g_ecx, stack_float(0), guest_arg(1));
    guest_return(8);
}

int anim_channels_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x0004F4C0 writes the channel's rate - declared even without an animator would be
 * nothing to declare, so then none. */
int anim_channels_writes_set_rate(GuestRange *out, int max)
{
    const uint32_t chan = channel_of(g_ecx, guest_arg(1));
    if (!chan)
        return 0;
    return add_write_range(out, max, 0, chan + offsetof(AnimChannel, rate), 4u);
}
