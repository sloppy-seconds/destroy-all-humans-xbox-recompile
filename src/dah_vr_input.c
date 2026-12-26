/*
 * Touch controllers -> Xbox pad. The layout and the reasons are in docs/vr-plan.md,
 * "Controls". Rules this keeps:
 *
 * - A button gives, until it is let go, what it gave when it was pressed. So closing a grip
 *   while X is down does not turn X into WHITE.
 * - A stick changes role only in the middle. Closing the left grip while walking keeps
 *   walking; the stick becomes the d-pad once it has been let go.
 * - Sticks and triggers pass in full: the game has its own dead zone (0.25 a axis) and its
 *   own trigger threshold (past half).
 * - One poll in, one pad out: nothing is held back or put in another order. The game itself
 *   reads A before the triggers within a poll (0xFF520).
 */
#include "dah_vr_input.h"

#include <string.h>

enum { PAD_UP = 0x0001, PAD_DOWN = 0x0002, PAD_LEFT = 0x0004, PAD_RIGHT = 0x0008,
       PAD_START = 0x0010, PAD_BACK = 0x0020, PAD_RSTICK = 0x0080 };
enum { SLOT_A, SLOT_B, SLOT_X, SLOT_Y, SLOT_BLACK, SLOT_WHITE, SLOT_LT, SLOT_RT };

/* The game reads a stick as 0 inside this (0x235248), so changing its role here is unseen. */
#define MIDDLE 0.25f
/* The held d-pad direction gives way to another only when that is clearly further. */
#define DPAD_TURN 0.15f

void dah_vr_input_defaults(DahVrInputSettings *set)
{
    set->layout = DAH_VR_LAYOUT_PAD;
    set->turn = DAH_VR_TURN_SMOOTH;
    set->tilt = 1;
    set->grip_on = 0.6f;
    set->grip_off = 0.4f;
    set->dpad_on = 0.5f;
    set->dpad_off = 0.3f;
    set->snap_on = 0.7f;
    set->snap_off = 0.4f;
    set->pitch_limit = 0;
    set->pitch_min = -0.5235988f; /* -30 degrees */
    set->pitch_max = 0.1745329f;  /* +10 degrees */
}

void dah_vr_input_reset(DahVrInputState *s)
{
    static const DahVrInputState init = DAH_VR_INPUT_STATE_INIT;
    *s = init;
}

/* NaN reads as lo. */
static float clampf(float v, float lo, float hi)
{
    return v > lo ? (v < hi ? v : hi) : lo;
}

static float stick(float v)
{
    return v == v ? clampf(v, -1.0f, 1.0f) : 0.0f;
}

float dah_vr_pitch_clamp(float pitch, const DahVrInputSettings *set)
{
    return set->pitch_limit ? clampf(pitch, set->pitch_min, set->pitch_max) : pitch;
}

/* Positive effective RY increases camera pitch. Do not feed more input outwards at a
 * limit; inverted is the game's RotateX setting, and the returned axis keeps the pad's sign. */
int16_t dah_vr_pitch_axis(int16_t axis, float pitch, const DahVrInputSettings *set, int inverted)
{
    int32_t effective = inverted ? -(int32_t)axis : axis;

    if (!set->pitch_limit)
        return axis;
    if ((pitch >= set->pitch_max && effective > 0) ||
        (pitch <= set->pitch_min && effective < 0))
        return 0;
    return axis;
}

static float mag(float v)
{
    return v < 0 ? -v : v;
}

static int16_t to_thumb(float v)
{
    return (int16_t)(v * 32767.0f + (v < 0 ? -0.5f : 0.5f));
}

static uint8_t to_byte(float v)
{
    return (uint8_t)(clampf(v, 0.0f, 1.0f) * 255.0f);
}

static unsigned char grip(unsigned char closed, float v, const DahVrInputSettings *set)
{
    return closed ? v > set->grip_off : v >= set->grip_on;
}

static uint16_t dpad(uint16_t held, float x, float y, const DahVrInputSettings *set)
{
    uint16_t want;
    float far_axis, now;

    if (mag(x) > mag(y)) {
        want = x > 0 ? PAD_RIGHT : PAD_LEFT;
        far_axis = mag(x);
    } else {
        want = y > 0 ? PAD_UP : PAD_DOWN;
        far_axis = mag(y);
    }
    now = held == PAD_RIGHT ? x : held == PAD_LEFT ? -x : held == PAD_UP ? y
        : held == PAD_DOWN ? -y : 0.0f;
    if (held && now > set->dpad_off
        && (want == held || far_axis < set->dpad_on || far_axis < now + DPAD_TURN))
        return held;
    return far_axis >= set->dpad_on ? want : 0;
}

/* One axis of the right stick: its value for the pad, given whether it may pass now. */
static float right_axis(DahVrInputState *s, int i, float v, int passes)
{
    if (s->right_passes[i] != passes) {
        s->right_passes[i] = (unsigned char)passes;
        s->right_wait[i] = mag(v) > MIDDLE;
    }
    if (s->right_wait[i] && mag(v) <= MIDDLE)
        s->right_wait[i] = 0;
    return passes && !s->right_wait[i] ? v : 0.0f;
}

unsigned dah_vr_input_map(const DahTouchState *t, const DahVrInputSettings *set, int can_snap,
                          DahVrInputState *s, DahVrPad *pad)
{
    static const unsigned face[4] = { DAH_TOUCH_A, DAH_TOUCH_B, DAH_TOUCH_X, DAH_TOUCH_Y };
    unsigned events = 0;
    unsigned char had_right, had_both;
    float lx, ly, rx, ry;
    int right_hand = set->layout == DAH_VR_LAYOUT_RIGHT_HAND;
    int lock, snapping;

    memset(pad, 0, sizeof *pad);
    if (!t->connected) {
        dah_vr_input_reset(s);
        return 0;
    }

    had_right = s->rgrip;
    had_both = s->lgrip && s->rgrip;
    s->lgrip = grip(s->lgrip, t->lgrip, set);
    s->rgrip = grip(s->rgrip, t->rgrip, set);
    if (right_hand ? !had_both && s->lgrip && s->rgrip : !had_right && s->rgrip)
        events |= DAH_VR_EV_RECENTRE;

    if (t->buttons & DAH_TOUCH_MENU)   pad->buttons |= PAD_START;
    if (t->buttons & DAH_TOUCH_LSTICK) pad->buttons |= PAD_BACK;
    if (t->buttons & DAH_TOUCH_RSTICK) pad->buttons |= PAD_RSTICK;

    for (int i = 0; i < 4; i++) {
        if (!(t->buttons & face[i])) {
            s->role[i] = -1;
            continue;
        }
        if (s->role[i] < 0) {
            int slot = SLOT_A + i;
            if (i == 2 && s->lgrip) slot = SLOT_WHITE;
            if (i == 3 && s->lgrip) slot = SLOT_BLACK;
            if (i == 0 && right_hand && s->rgrip) slot = SLOT_X;
            if (i == 1 && right_hand && s->rgrip) slot = SLOT_Y;
            s->role[i] = (signed char)slot;
        }
        pad->analog[s->role[i]] = 255;
    }
    pad->analog[SLOT_LT] = to_byte(t->ltrigger);
    pad->analog[SLOT_RT] = to_byte(t->rtrigger);

    lx = stick(t->lx);
    ly = stick(t->ly);
    if (mag(lx) <= MIDDLE && mag(ly) <= MIDDLE)
        s->dpad_role = s->lgrip;
    if (s->dpad_role) {
        s->dpad = dpad(s->dpad, lx, ly, set);
        pad->buttons |= s->dpad;
    } else {
        s->dpad = 0;
        pad->sticks[0] = to_thumb(lx);
        pad->sticks[1] = to_thumb(ly);
    }

    /* While the lock is up the right stick picks the next target, so it always passes. */
    rx = stick(t->rx);
    ry = stick(t->ry);
    lock = pad->analog[SLOT_LT] > 127;
    snapping = set->turn == DAH_VR_TURN_SNAP && can_snap && !lock;
    pad->sticks[2] = to_thumb(right_axis(s, 0, rx, !snapping));
    pad->sticks[3] = to_thumb(right_axis(s, 1, ry, set->tilt || lock));
    if (s->snap_wait && mag(rx) <= set->snap_off)
        s->snap_wait = 0;
    if (snapping && !s->right_wait[0] && !s->snap_wait && mag(rx) >= set->snap_on) {
        events |= rx > 0 ? DAH_VR_EV_SNAP_RIGHT : DAH_VR_EV_SNAP_LEFT;
        s->snap_wait = 1;
    }
    return events;
}
