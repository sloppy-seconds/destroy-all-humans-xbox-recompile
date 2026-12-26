/*
 * DAH_VR_INPUT=1: Touch controllers as an input source for the game's pad.
 *
 * Off by default; off, nothing here runs and the pad path is the ordinary one. The state
 * comes from a provider: the headset side sets one with dah_vr_set_touch_provider, or
 *
 *   DAH_VR_TOUCH=<file>    a scripted one, to try the controls on a PC. One step a line,
 *                          timed as DAH_ROUTE is (loops of the title's counter 0x25B1DC
 *                          from the first poll):
 *                              <loops> <inputs> [lx ly rx ry]     # comment
 *                          inputs: '-', 'OFF' (not connected), or '+'-joined
 *                          A B X Y MENU LS RS LT RT LG RG; a trigger or a grip may have a
 *                          value, LT=0.4. Sticks are -1..1, up positive. After the last
 *                          step everything is released.
 *
 * DAH_ROUTE wins over both. Settings:
 *   DAH_VR_LAYOUT=1|2          2: the right grip turns A, B into X, Y (see docs/vr-plan.md)
 *   DAH_VR_TURN=smooth|snap    DAH_VR_SNAP_DEG=<degrees>, 45 if not given
 *   DAH_VR_TILT=0|1            0: the right stick does not tilt the camera
 *   DAH_VR_PITCH_LIMIT=1       clamp the on-foot Follow camera pitch
 *   DAH_VR_PITCH_MIN=-30       lower limit in degrees (-30 if not given)
 *   DAH_VR_PITCH_MAX=10        upper limit in degrees (+10 if not given)
 *
 * Snap turning cannot be a pad input: the game takes the right stick as a turning speed
 * that it builds up and lets run out (0x4E960). So a snap is applied to the on-foot
 * camera's yaw itself, the three writes of the script call SetHeading (0x4CB78). Only that
 * camera, and only in its following state, in which the stick would turn it; elsewhere
 * (saucer, lock, cutscenes) the stick passes.
 */
#include "dah_vr_input.h"

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

extern uintptr_t g_xbox_mem_offset;
uint32_t dah_route_tick(void);      /* src/dah_route.c */

#define G32(va) (*(volatile uint32_t *)(g_xbox_mem_offset + (uint32_t)(va)))
#define G8(va)  (*(volatile uint8_t *)(g_xbox_mem_offset + (uint32_t)(va)))
#define GF(va)  (*(volatile float *)(g_xbox_mem_offset + (uint32_t)(va)))

static DahTouchProvider s_provider;
static void *s_user;
static DahVrInputSettings s_set;
static DahVrInputState s_state = DAH_VR_INPUT_STATE_INIT;
static float s_snap;                /* radians */
static atomic_uint s_recentre;
static atomic_uint s_motors;        /* left << 16 | right */

/* ---- the scripted provider ------------------------------------------------ */

#define MAX_STEPS 4096
typedef struct { uint32_t loops; DahTouchState t; } TouchStep;
static TouchStep s_steps[MAX_STEPS];
static int s_step_count;

static int parse_input(char *name, DahTouchState *t)
{
    static const struct { const char *n; unsigned b; } buttons[] = {
        { "A", DAH_TOUCH_A }, { "B", DAH_TOUCH_B }, { "X", DAH_TOUCH_X }, { "Y", DAH_TOUCH_Y },
        { "MENU", DAH_TOUCH_MENU }, { "LS", DAH_TOUCH_LSTICK }, { "RS", DAH_TOUCH_RSTICK },
    };
    char *eq = strchr(name, '=');
    float v = 1.0f;

    if (eq) {
        *eq = 0;
        v = strtof(eq + 1, NULL);
    } else {
        for (size_t i = 0; i < sizeof buttons / sizeof buttons[0]; i++)
            if (!strcasecmp(name, buttons[i].n)) {
                t->buttons |= buttons[i].b;
                return 1;
            }
    }
    if (!strcasecmp(name, "LT")) t->ltrigger = v;
    else if (!strcasecmp(name, "RT")) t->rtrigger = v;
    else if (!strcasecmp(name, "LG")) t->lgrip = v;
    else if (!strcasecmp(name, "RG")) t->rgrip = v;
    else return 0;
    return 1;
}

static int load_touch(const char *path)
{
    char line[256];
    FILE *f = fopen(path, "r");

    if (!f) {
        fprintf(stderr, "Warning: DAH_VR_TOUCH: cannot open %s\n", path);
        return 0;
    }
    while (s_step_count < MAX_STEPS && fgets(line, sizeof line, f)) {
        char *hash = strchr(line, '#'), *tok, *save, *b, *bsave;
        TouchStep st;
        float *stick[4] = { &st.t.lx, &st.t.ly, &st.t.rx, &st.t.ry };

        memset(&st, 0, sizeof st);
        st.t.connected = 1;
        if (hash)
            *hash = 0;
        if (!(tok = strtok_r(line, " \t\r\n", &save)))
            continue;
        st.loops = (uint32_t)strtoul(tok, NULL, 0);
        tok = strtok_r(NULL, " \t\r\n", &save);
        if (tok && !strcasecmp(tok, "OFF"))
            st.t.connected = 0;
        else if (tok && strcmp(tok, "-") != 0)
            for (b = strtok_r(tok, "+", &bsave); b; b = strtok_r(NULL, "+", &bsave))
                if (!parse_input(b, &st.t))
                    fprintf(stderr, "Warning: DAH_VR_TOUCH: unknown input '%s'\n", b);
        for (int i = 0; i < 4 && (tok = strtok_r(NULL, " \t\r\n", &save)); i++)
            *stick[i] = strtof(tok, NULL);
        s_steps[s_step_count++] = st;
    }
    fclose(f);
    fprintf(stderr, "[VR-INPUT] %s: %d steps, timed by the frame counter\n", path, s_step_count);
    return s_step_count > 0;
}

static void touch_from_file(DahTouchState *out, void *user)
{
    static int last = -1;
    uint32_t rel = dah_route_tick(), at = 0;
    int i;

    (void)user;
    for (i = 0; i < s_step_count && rel >= at + s_steps[i].loops; i++)
        at += s_steps[i].loops;
    if (i != last) {
        last = i;
        fprintf(stderr, "[VR-INPUT] loop %6u (planned %6u): step %d%s\n", rel, at, i,
                i < s_step_count ? "" : " (finished)");
    }
    if (i < s_step_count) {
        *out = s_steps[i].t;
        return;
    }
    memset(out, 0, sizeof *out);
    out->connected = 1;
}

/* ---- the source ------------------------------------------------------------ */

int dah_vr_input_on(void)
{
    static int on = -1;
    const char *e;

    if (on >= 0)
        return on;
    e = getenv("DAH_VR_INPUT");
    if (!e || !*e)
        e = getenv("DAH_XR");           /* a headset brings its controllers */
    on = e && *e && strcmp(e, "0") != 0;
    if (!on)
        return 0;
    dah_vr_input_defaults(&s_set);
    if ((e = getenv("DAH_VR_LAYOUT")) && *e == '2')
        s_set.layout = DAH_VR_LAYOUT_RIGHT_HAND;
    if ((e = getenv("DAH_VR_TURN")) && !strcasecmp(e, "snap"))
        s_set.turn = DAH_VR_TURN_SNAP;
    if ((e = getenv("DAH_VR_TILT")) && *e == '0')
        s_set.tilt = 0;
    e = getenv("DAH_VR_PITCH_LIMIT");
    s_set.pitch_limit = e && *e && strcmp(e, "0") != 0;
    if ((e = getenv("DAH_VR_PITCH_MIN")) && *e)
        s_set.pitch_min = strtof(e, NULL) * (3.14159265f / 180.0f);
    if ((e = getenv("DAH_VR_PITCH_MAX")) && *e)
        s_set.pitch_max = strtof(e, NULL) * (3.14159265f / 180.0f);
    if (s_set.pitch_limit &&
        (!isfinite(s_set.pitch_min) || !isfinite(s_set.pitch_max) ||
         s_set.pitch_min > s_set.pitch_max)) {
        s_set.pitch_limit = 0;
        fprintf(stderr, "[VR-INPUT] invalid pitch limits; pitch limiting disabled\n");
    }
    s_snap = 45.0f;
    if ((e = getenv("DAH_VR_SNAP_DEG")) && *e)
        s_snap = strtof(e, NULL);
    s_snap *= 3.14159265f / 180.0f;
    e = getenv("DAH_VR_TOUCH");
    if (e && *e && load_touch(e))
        dah_vr_set_touch_provider(touch_from_file, NULL);
    return 1;
}

void dah_vr_set_touch_provider(DahTouchProvider fn, void *user)
{
    s_provider = fn;
    s_user = user;
}

static int heap_ok(uint32_t va)
{
    return !(va & 3) && ((va >= 0x10000u && va < 0x04000000u - 0x300u)
                         || (va >= 0x80000000u && va < 0x84000000u - 0x300u));
}

/* The on-foot camera when it is the current one and follows the player, else 0:
 * camera manager [0x286788], current camera +0x14, vtable 0x2298B0, and its state machine's
 * record at +0x90, whose first word is the state's name (0x40FA971A, "Follow"). */
static uint32_t follow_camera(void)
{
    uint32_t v = G32(0x286788u), cam, state;

    if (!heap_ok(v) || !heap_ok(cam = G32(v + 0x14u)) || G32(cam) != 0x2298B0u)
        return 0;
    state = G32(cam + 0x90u);
    return heap_ok(state) && G32(state) == 0x40FA971Au ? cam : 0;
}

static void snap_turn(uint32_t cam, float angle)
{
    float yaw = remainderf(GF(cam + 0xBCu) + angle, 6.28318531f);

    GF(cam + 0xC4u) = 0.0f;
    GF(cam + 0xC0u) = yaw;
    GF(cam + 0xBCu) = yaw;
}

static int pitch_inverted(uint32_t cam)
{
    uint32_t player = G32(cam + 0x9Cu), settings;

    if (!heap_ok(player))
        return 0;
    settings = G32(player + 0x12Cu);
    return heap_ok(settings) && G8(settings + 0x50u) != 0;
}

int dah_vr_pitch_limit_on(void)
{
    return s_set.pitch_limit;
}

/* After FOLLOW's own step, its lock-on pull and stick update have both run. Clamp the
 * values it wrote, and do not carry an outward speed into the next step. */
void dah_vr_input_limit_control(uint32_t control_va)
{
    uint32_t cam;
    float pitch, limited;

    if (!s_set.pitch_limit || !heap_ok(control_va))
        return;
    cam = G32(control_va);                 /* CameraControl.camera */
    if (!heap_ok(cam) || G32(cam) != 0x2298B0u)
        return;
    pitch = GF(cam + 0xA4u);
    limited = dah_vr_pitch_clamp(pitch, &s_set);
    if (limited == pitch)
        return;
    GF(control_va + 0x08u) = limited;       /* CameraControl.pitch */
    GF(control_va + 0x18u) = 0.0f;          /* pitch_held */
    GF(control_va + 0x20u) = 0.0f;          /* last_pitch_axis */
    GF(control_va + 0x48u) = 0.0f;          /* pitch_carry */
    GF(cam + 0xA4u) = limited;              /* FollowCamera.pitch.value */
    GF(cam + 0xA8u) = limited;              /* pitch.target */
    GF(cam + 0xACu) = 0.0f;                 /* pitch.velocity */
}

static void limit_pitch(uint32_t cam, DahVrPad *pad)
{
    float pitch = GF(cam + 0xA4u);
    float target = GF(cam + 0xA8u);
    float limited = dah_vr_pitch_clamp(pitch, &s_set);
    float limited_target = dah_vr_pitch_clamp(target, &s_set);
    int16_t axis = dah_vr_pitch_axis(pad->sticks[3], limited, &s_set, pitch_inverted(cam));

    if (limited != pitch || limited_target != target || axis != pad->sticks[3])
        GF(cam + 0xACu) = 0.0f;
    if (limited != pitch)
        GF(cam + 0xA4u) = limited;
    if (limited_target != target)
        GF(cam + 0xA8u) = limited_target;
    pad->sticks[3] = axis;
}

int dah_vr_input_pad(uint16_t *buttons, uint8_t analog[8], int16_t sticks[4])
{
    DahTouchState t;
    DahVrPad pad;
    uint32_t cam;
    unsigned ev;

    if (!dah_vr_input_on() || !s_provider)
        return 0;
    memset(&t, 0, sizeof t);
    s_provider(&t, s_user);
    cam = (s_set.turn == DAH_VR_TURN_SNAP || s_set.pitch_limit) ? follow_camera() : 0;
    ev = dah_vr_input_map(&t, &s_set,
                          cam != 0 && s_set.turn == DAH_VR_TURN_SNAP, &s_state, &pad);
    if (ev & DAH_VR_EV_RECENTRE)
        atomic_fetch_add(&s_recentre, 1);
    if (cam && (ev & (DAH_VR_EV_SNAP_LEFT | DAH_VR_EV_SNAP_RIGHT)))
        snap_turn(cam, ev & DAH_VR_EV_SNAP_RIGHT ? -s_snap : s_snap);
    if (t.connected && cam && s_set.pitch_limit)
        limit_pitch(cam, &pad);
    *buttons = pad.buttons;
    memcpy(analog, pad.analog, sizeof pad.analog);
    memcpy(sticks, pad.sticks, sizeof pad.sticks);
    return t.connected ? 1 : 2;
}

unsigned dah_vr_take_recentre(void)
{
    return atomic_exchange(&s_recentre, 0);
}

void dah_vr_set_motors(uint16_t left, uint16_t right)
{
    atomic_store(&s_motors, (unsigned)left << 16 | right);
}

void dah_vr_get_motors(uint16_t *left, uint16_t *right)
{
    unsigned m = atomic_load(&s_motors);

    *left = (uint16_t)(m >> 16);
    *right = (uint16_t)m;
}
