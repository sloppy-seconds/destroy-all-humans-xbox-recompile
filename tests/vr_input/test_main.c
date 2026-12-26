/* Touch controllers -> Xbox pad (src/dah_vr_input.c): every row of the layouts in
 * docs/vr-plan.md, the grips, role changes, disconnection, extremes, snap turning.
 *
 *   cmake -S tests/vr_input -B build-vr-input && cmake --build build-vr-input && build-vr-input/vr_input_test
 */
#include "dah_vr_input.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_failed, g_checks;
#define CHECK(cond) do { g_checks++; if (!(cond)) { \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); g_failed++; } } while (0)

/* Written out here from the XDK's XINPUT_GAMEPAD, not taken from the module. */
enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, START = 0x10, BACK = 0x20, LTHUMB = 0x40, RTHUMB = 0x80 };
enum { A, B, X, Y, BLACK, WHITE, LT, RT };

static DahVrInputSettings set;
static DahVrInputState st;
static DahTouchState t;
static DahVrPad p;
static unsigned ev;

static void fresh(void)
{
    dah_vr_input_defaults(&set);
    dah_vr_input_reset(&st);
    memset(&t, 0, sizeof t);
    t.connected = 1;
}

static void poll_snap(int can_snap) { ev = dah_vr_input_map(&t, &set, can_snap, &st, &p); }
static void poll(void) { poll_snap(0); }

/* The pad is exactly this: digital buttons, one analog slot at 255 (or -1), sticks at rest. */
static int only(uint16_t buttons, int slot)
{
    DahVrPad w;
    memset(&w, 0, sizeof w);
    w.buttons = buttons;
    if (slot >= 0) w.analog[slot] = 255;
    return !memcmp(&w, &p, sizeof w);
}

static void left(float x, float y) { t.lx = x; t.ly = y; }
static void right(float x, float y) { t.rx = x; t.ry = y; }

static void test_rows(void)
{
    static const struct { unsigned touch; uint16_t buttons; int slot; } rows[] = {
        { DAH_TOUCH_A, 0, A }, { DAH_TOUCH_B, 0, B }, { DAH_TOUCH_X, 0, X }, { DAH_TOUCH_Y, 0, Y },
        { DAH_TOUCH_MENU, START, -1 }, { DAH_TOUCH_LSTICK, BACK, -1 }, { DAH_TOUCH_RSTICK, RTHUMB, -1 },
    };
    for (int layout = 1; layout <= 2; layout++)
        for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
            fresh();
            set.layout = layout;
            poll(); CHECK(only(0, -1));
            t.buttons = rows[i].touch;
            poll(); CHECK(only(rows[i].buttons, rows[i].slot)); CHECK(ev == 0);
            t.buttons = 0;
            poll(); CHECK(only(0, -1));
        }
    /* all at once: nothing hides anything, and the left stick click is never sent */
    fresh();
    t.buttons = 0x7F; t.ltrigger = t.rtrigger = 1; left(1, -1); right(-1, 1);
    poll();
    CHECK(p.buttons == (START | BACK | RTHUMB));
    CHECK(p.analog[A] == 255 && p.analog[B] == 255 && p.analog[X] == 255 && p.analog[Y] == 255);
    CHECK(p.analog[LT] == 255 && p.analog[RT] == 255 && !p.analog[BLACK] && !p.analog[WHITE]);
    CHECK(p.sticks[0] == 32767 && p.sticks[1] == -32767 && p.sticks[2] == -32767 && p.sticks[3] == 32767);
}

static void test_analog(void)
{
    fresh();
    for (int i = 0; i <= 100; i++) {
        float v = (float)i / 100.0f;
        t.ltrigger = v; t.rtrigger = 1 - v;
        left(v, -v); right(-v, v);
        poll();
        /* the game: pressed past half (byte > 127) */
        CHECK((p.analog[LT] > 127) == (v > 0.5f));
        CHECK(fabsf(p.analog[LT] - v * 255) <= 1 && fabsf(p.analog[RT] - (1 - v) * 255) <= 1);
        /* no dead zone and no curve of ours */
        CHECK(fabsf(p.sticks[0] - v * 32767) <= 1 && fabsf(p.sticks[1] + v * 32767) <= 1);
        CHECK(fabsf(p.sticks[2] + v * 32767) <= 1 && fabsf(p.sticks[3] - v * 32767) <= 1);
    }
    /* out of range and not a number */
    left(7, -7); right(NAN, INFINITY); t.ltrigger = 9; t.rtrigger = -3; t.lgrip = NAN;
    poll();
    CHECK(p.sticks[0] == 32767 && p.sticks[1] == -32767 && p.sticks[2] == 0 && p.sticks[3] == 32767);
    CHECK(p.analog[LT] == 255 && p.analog[RT] == 0);
    t.ltrigger = NAN; left(NAN, NAN); t.lgrip = 1;
    poll();
    CHECK(p.analog[LT] == 0 && p.sticks[0] == 0 && p.sticks[1] == 0 && !(p.buttons & 15));
}

static void test_dpad(void)
{
    static const struct { float x, y; uint16_t d; } dirs[] = {
        { 0, 1, UP }, { 0, -1, DOWN }, { -1, 0, LEFT }, { 1, 0, RIGHT },
        { 0.5f, 0, RIGHT }, { 0.49f, 0, 0 }, { 0.6f, 0.8f, UP }, { -0.8f, -0.6f, LEFT },
    };
    for (size_t i = 0; i < sizeof dirs / sizeof dirs[0]; i++) {
        fresh();
        t.lgrip = 1; poll(); CHECK(only(0, -1));
        left(dirs[i].x, dirs[i].y);
        poll(); CHECK(only(dirs[i].d, -1));
        left(0, 0); poll(); CHECK(only(0, -1));
    }
    /* holds down to dpad_off, then lets go */
    fresh();
    t.lgrip = 1; poll();
    left(0, 0.6f);  poll(); CHECK(only(UP, -1));
    left(0, 0.35f); poll(); CHECK(only(UP, -1));
    left(0, 0.28f); poll(); CHECK(only(0, -1));
    left(0, 0.45f); poll(); CHECK(only(0, -1));
    /* one direction at a time while the stick goes round the rim, and no flicker on the
     * diagonal */
    left(0, 1); poll();
    int changes = 0; uint16_t last = p.buttons;
    for (int deg = 0; deg <= 360; deg++) {
        float a = (float)deg * 3.14159265f / 180;
        left(sinf(a), cosf(a)); poll();
        CHECK(p.buttons == UP || p.buttons == DOWN || p.buttons == LEFT || p.buttons == RIGHT);
        CHECK(p.sticks[0] == 0 && p.sticks[1] == 0);
        changes += p.buttons != last; last = p.buttons;
    }
    CHECK(changes == 4);
    left(0.72f, 0.70f); poll(); last = p.buttons;
    for (int i = 0; i < 20; i++) {
        left(0.7f + (i & 1 ? 0.03f : -0.03f), 0.7f); poll(); CHECK(p.buttons == last);
    }
}

static void test_grip(void)
{
    /* hysteresis */
    static const struct { float v; int closed; } seq[] = {
        { 0.0f, 0 }, { 0.5f, 0 }, { 0.59f, 0 }, { 0.6f, 1 }, { 0.5f, 1 }, { 0.41f, 1 },
        { 0.4f, 0 }, { 0.5f, 0 }, { 1.0f, 1 }, { 0.0f, 0 },
    };
    fresh();
    for (size_t i = 0; i < sizeof seq / sizeof seq[0]; i++) {
        t.lgrip = seq[i].v; t.buttons = 0; poll();
        t.buttons = DAH_TOUCH_X; poll(); CHECK(only(0, seq[i].closed ? WHITE : X));
    }
    /* X, Y -> WHITE, BLACK; A, B, triggers and clicks are not shifted */
    fresh();
    t.lgrip = 1;
    t.buttons = DAH_TOUCH_X; poll(); CHECK(only(0, WHITE));
    t.buttons = DAH_TOUCH_Y; poll(); CHECK(only(0, BLACK));
    t.buttons = DAH_TOUCH_A; poll(); CHECK(only(0, A));
    t.buttons = DAH_TOUCH_B; poll(); CHECK(only(0, B));
    t.buttons = DAH_TOUCH_LSTICK | DAH_TOUCH_MENU | DAH_TOUCH_RSTICK; poll();
    CHECK(only(START | BACK | RTHUMB, -1));
    /* held through a grip change: stays what it was, both ways */
    fresh();
    t.buttons = DAH_TOUCH_X; poll(); CHECK(only(0, X));
    t.lgrip = 1; poll(); CHECK(only(0, X));
    t.buttons = 0; poll(); CHECK(only(0, -1));
    t.buttons = DAH_TOUCH_X; poll(); CHECK(only(0, WHITE));
    t.lgrip = 0; poll(); CHECK(only(0, WHITE));
    t.buttons = 0; poll(); CHECK(only(0, -1));
    /* the grip and the button in the same poll: shifted */
    t.lgrip = 1; t.buttons = DAH_TOUCH_Y; poll(); CHECK(only(0, BLACK));

    /* stick held while the grip closes: keeps walking, no direction; then the d-pad */
    fresh();
    left(0, 1); poll(); CHECK(p.sticks[1] == 32767);
    t.lgrip = 1; poll(); CHECK(p.sticks[1] == 32767 && !p.buttons);
    left(0.8f, 0.3f); poll(); CHECK(p.sticks[0] > 26000 && !p.buttons);
    left(0.1f, 0.2f); poll(); CHECK(!p.buttons && !p.sticks[0] && !p.sticks[1]);
    left(0, 1); poll(); CHECK(only(UP, -1));
    /* stick held while the grip opens: the direction stays and Crypto does not walk off */
    t.lgrip = 0; poll(); CHECK(only(UP, -1));
    left(0, 0.4f); poll(); CHECK(only(UP, -1));
    left(0, 0.27f); poll(); CHECK(only(0, -1));
    left(0, 0.1f); poll(); CHECK(!p.buttons && p.sticks[1] > 0);
    left(0, 1); poll(); CHECK(!p.buttons && p.sticks[1] == 32767);

    /* right grip: one request each time it closes, and nothing on the pad */
    fresh();
    t.rgrip = 0.5f; poll(); CHECK(ev == 0);
    t.rgrip = 1; poll(); CHECK(ev == DAH_VR_EV_RECENTRE && only(0, -1));
    poll(); CHECK(ev == 0);
    t.rgrip = 0.5f; poll(); t.rgrip = 1; poll(); CHECK(ev == 0);
    t.rgrip = 0; poll(); t.rgrip = 1; poll(); CHECK(ev == DAH_VR_EV_RECENTRE);
    t.buttons = DAH_TOUCH_A; poll(); CHECK(only(0, A));
}

static void test_right_hand(void)
{
    fresh();
    set.layout = DAH_VR_LAYOUT_RIGHT_HAND;
    t.rgrip = 1; poll(); CHECK(ev == 0 && only(0, -1));
    t.buttons = DAH_TOUCH_A; poll(); CHECK(only(0, X));
    t.rgrip = 0; poll(); CHECK(only(0, X));
    t.buttons = 0; poll();
    t.buttons = DAH_TOUCH_A; poll(); CHECK(only(0, A));
    t.rgrip = 1; poll(); CHECK(only(0, A));
    t.buttons = DAH_TOUCH_B; poll(); CHECK(only(0, Y));
    /* X and Y under the left thumb still work, also together with the right hand's */
    t.buttons = DAH_TOUCH_X; poll(); CHECK(only(0, X));
    t.buttons = DAH_TOUCH_Y; poll(); CHECK(only(0, Y));
    /* pull an object in (lock + X) and walk at the same time */
    t.buttons = DAH_TOUCH_A; t.ltrigger = 1; left(0, 1); poll();
    CHECK(p.analog[X] == 255 && !p.analog[A] && p.analog[LT] == 255 && p.sticks[1] == 32767);
    /* both grips: recentre, once */
    fresh();
    set.layout = DAH_VR_LAYOUT_RIGHT_HAND;
    t.lgrip = 1; poll(); CHECK(ev == 0);
    t.rgrip = 1; poll(); CHECK(ev == DAH_VR_EV_RECENTRE);
    poll(); CHECK(ev == 0);
    t.lgrip = 0; poll(); t.lgrip = 1; poll(); CHECK(ev == DAH_VR_EV_RECENTRE);
}

/* What is pressed shows in the poll it was pressed in: lock then A, A then lock, both. */
static void test_order(void)
{
    fresh();
    t.ltrigger = 1; poll(); CHECK(only(0, LT));
    t.buttons = DAH_TOUCH_A; poll(); CHECK(p.analog[LT] == 255 && p.analog[A] == 255);
    t.ltrigger = 0; poll(); CHECK(only(0, A));
    fresh();
    t.buttons = DAH_TOUCH_A; poll(); CHECK(only(0, A));
    t.ltrigger = 1; poll(); CHECK(p.analog[LT] == 255 && p.analog[A] == 255);
    fresh();
    t.buttons = DAH_TOUCH_A; t.ltrigger = 1; poll(); CHECK(p.analog[LT] == 255 && p.analog[A] == 255);
}

static void test_disconnect(void)
{
    fresh();
    t.buttons = 0x7F; t.ltrigger = t.rtrigger = t.lgrip = t.rgrip = 1; left(1, 1); right(1, 1);
    poll();
    t.connected = 0; poll(); CHECK(only(0, -1) && ev == 0);
    poll_snap(1); CHECK(only(0, -1) && ev == 0);
    /* back with nothing held: nothing left over from before */
    memset(&t, 0, sizeof t); t.connected = 1;
    poll(); CHECK(only(0, -1) && ev == 0);
    t.buttons = DAH_TOUCH_X; poll(); CHECK(only(0, X));
    left(0, 1); poll(); CHECK(p.sticks[1] == 32767 && !p.buttons);
}

static void test_turn(void)
{
    /* smooth: the stick, always */
    fresh();
    right(1, -1); poll_snap(1); CHECK(ev == 0 && p.sticks[2] == 32767 && p.sticks[3] == -32767);

    /* snap: one step a push, nothing on the pad's x, y still tilts */
    fresh();
    set.turn = DAH_VR_TURN_SNAP;
    poll_snap(1);
    right(0.6f, 0.5f); poll_snap(1); CHECK(ev == 0 && p.sticks[2] == 0 && p.sticks[3] > 16000);
    right(0.8f, 0); poll_snap(1); CHECK(ev == DAH_VR_EV_SNAP_RIGHT && only(0, -1));
    poll_snap(1); CHECK(ev == 0);
    right(0.5f, 0); poll_snap(1); right(1, 0); poll_snap(1); CHECK(ev == 0);
    right(0.3f, 0); poll_snap(1); CHECK(ev == 0);
    right(-1, 0); poll_snap(1); CHECK(ev == DAH_VR_EV_SNAP_LEFT && only(0, -1));
    /* straight across without a stop in the middle: not a second turn */
    right(1, 0); poll_snap(1); CHECK(ev == 0);

    /* where the view cannot snap (saucer) the stick passes */
    fresh();
    set.turn = DAH_VR_TURN_SNAP;
    poll(); right(1, 0); poll(); CHECK(ev == 0 && p.sticks[2] == 32767);
    /* landing with the stick still held: neither, until it has been let go */
    poll_snap(1); CHECK(ev == 0 && p.sticks[2] == 0);
    right(0, 0); poll_snap(1);
    right(1, 0); poll_snap(1); CHECK(ev == DAH_VR_EV_SNAP_RIGHT);

    /* the lock: the stick picks a target; a held snap must not pick one, nor a held pick turn */
    fresh();
    set.turn = DAH_VR_TURN_SNAP;
    poll_snap(1);
    right(1, 0); poll_snap(1); CHECK(ev == DAH_VR_EV_SNAP_RIGHT);
    t.ltrigger = 1; poll_snap(1); CHECK(ev == 0 && p.sticks[2] == 0);
    right(0, 0); poll_snap(1);
    right(-1, 0); poll_snap(1); CHECK(ev == 0 && p.sticks[2] == -32767);
    t.ltrigger = 0; poll_snap(1); CHECK(ev == 0 && p.sticks[2] == 0);
    right(0, 0); poll_snap(1);
    right(-1, 0); poll_snap(1); CHECK(ev == DAH_VR_EV_SNAP_LEFT);

    /* no tilt: y only with the lock up */
    fresh();
    set.tilt = 0;
    right(1, 1); poll(); CHECK(p.sticks[2] == 32767 && p.sticks[3] == 0);
    right(0, 0); t.ltrigger = 1; poll();
    right(0, 1); poll(); CHECK(p.sticks[3] == 32767);
    t.ltrigger = 0; poll(); CHECK(p.sticks[3] == 0);
}

static void test_pitch_limit(void)
{
    fresh();
    set.pitch_limit = 1;
    set.pitch_min = -0.5f;
    set.pitch_max = 0.25f;
    CHECK(dah_vr_pitch_clamp(-1.0f, &set) == -0.5f);
    CHECK(dah_vr_pitch_clamp(1.0f, &set) == 0.25f);
    CHECK(dah_vr_pitch_clamp(0.0f, &set) == 0.0f);
    CHECK(dah_vr_pitch_axis(100, 0.25f, &set, 0) == 0);
    CHECK(dah_vr_pitch_axis(-100, 0.25f, &set, 0) == -100);
    CHECK(dah_vr_pitch_axis(-100, -0.5f, &set, 0) == 0);
    CHECK(dah_vr_pitch_axis(100, -0.5f, &set, 0) == 100);
    CHECK(dah_vr_pitch_axis(100, 0.0f, &set, 0) == 100);
    CHECK(dah_vr_pitch_axis(100, 0.25f, &set, 1) == 100);
    CHECK(dah_vr_pitch_axis(-100, 0.25f, &set, 1) == 0);
    CHECK(dah_vr_pitch_axis(100, -0.5f, &set, 1) == 0);
    CHECK(dah_vr_pitch_axis(-100, -0.5f, &set, 1) == -100);
    fresh();
    CHECK(dah_vr_pitch_clamp(1.0f, &set) == 1.0f);
    CHECK(dah_vr_pitch_axis(100, 1.0f, &set, 0) == 100);
}

int main(void)
{
    test_rows();
    test_analog();
    test_dpad();
    test_grip();
    test_right_hand();
    test_order();
    test_disconnect();
    test_turn();
    test_pitch_limit();
    printf("vr_input: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
