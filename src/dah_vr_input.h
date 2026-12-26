/*
 * VR controls: Touch controllers in, Xbox pad out (docs/vr-plan.md, "Controls").
 *
 * dah_vr_input_map is a pure function: its result depends only on its arguments, and it
 * keeps what it must remember in DahVrInputState. No OpenXR, SDL or game memory, so
 * tests/vr_input checks it alone. The rest of the file is the input source built on it,
 * behind DAH_VR_INPUT (off by default); see src/dah_vr_input_source.c.
 */
#ifndef DAH_VR_INPUT_H
#define DAH_VR_INPUT_H

#include "dah_vr.h"
#include <stdint.h>

/* The fields dah_route_pad fills: XINPUT_GAMEPAD's buttons, A B X Y BLACK WHITE LT RT, and
 * LX LY RX RY (up positive). */
typedef struct {
    uint16_t buttons;
    uint8_t  analog[8];
    int16_t  sticks[4];
} DahVrPad;

enum { DAH_VR_LAYOUT_PAD = 1, DAH_VR_LAYOUT_RIGHT_HAND = 2 };
enum { DAH_VR_TURN_SMOOTH = 0, DAH_VR_TURN_SNAP = 1 };

/* What the mapping reports beside the pad. */
enum {
    DAH_VR_EV_RECENTRE   = 1 << 0,   /* set the headset's forward direction again */
    DAH_VR_EV_SNAP_LEFT  = 1 << 1,   /* turn the view by one step */
    DAH_VR_EV_SNAP_RIGHT = 1 << 2
};

typedef struct {
    int   layout;               /* DAH_VR_LAYOUT_* */
    int   turn;                 /* DAH_VR_TURN_* */
    int   tilt;                 /* 1: the right stick may tilt the camera */
    float grip_on, grip_off;    /* a grip closes at grip_on and opens at grip_off */
    float dpad_on, dpad_off;    /* the left stick as a d-pad */
    float snap_on, snap_off;    /* the right stick as a snap turn */
    int   pitch_limit;          /* 0: off; 1: clamp the on-foot Follow camera */
    float pitch_min, pitch_max; /* radians; host-side VR limits */
} DahVrInputSettings;

typedef struct {
    unsigned char lgrip, rgrip;      /* closed */
    unsigned char dpad_role;         /* the left stick is the d-pad until it is back in the middle */
    unsigned char right_passes[2];   /* right stick x, y: goes to the pad */
    unsigned char right_wait[2];     /* right stick x, y: ignored until back in the middle */
    unsigned char snap_wait;         /* a snap turn was given; wait for the middle */
    uint16_t      dpad;              /* the direction held, an Xbox d-pad bit or 0 */
    signed char   role[4];           /* analog slot each of A B X Y gives while it is held, -1 up */
} DahVrInputState;

#define DAH_VR_INPUT_STATE_INIT { 0, 0, 0, { 1, 1 }, { 0, 0 }, 0, 0, { -1, -1, -1, -1 } }

void dah_vr_input_defaults(DahVrInputSettings *set);
void dah_vr_input_reset(DahVrInputState *s);
float dah_vr_pitch_clamp(float pitch, const DahVrInputSettings *set);
int16_t dah_vr_pitch_axis(int16_t axis, float pitch, const DahVrInputSettings *set, int inverted);
int dah_vr_pitch_limit_on(void);
void dah_vr_input_limit_control(uint32_t control_va);

/* One poll. can_snap: the view can take a snap turn now (dah_vr_input_source.c); while it
 * cannot, the right stick reaches the pad as usual. Returns DAH_VR_EV_*. */
unsigned dah_vr_input_map(const DahTouchState *t, const DahVrInputSettings *set, int can_snap,
                          DahVrInputState *s, DahVrPad *pad);

/* ---- the input source ---------------------------------------------------- */

/* Fills *out with the controllers as they are now; called on the game's thread at each
 * poll of the pad (about 30 a second). A press shorter than a poll is the provider's to
 * keep: report a button as down if it was down at any time since the last call. */
typedef void (*DahTouchProvider)(DahTouchState *out, void *user);
void dah_vr_set_touch_provider(DahTouchProvider fn, void *user);

/* DAH_VR_INPUT=1 */
int dah_vr_input_on(void);

/* The pad for this poll: 0 no provider, use the ordinary input; 1 filled; 2 filled with
 * everything released, because the controllers are not connected. */
int dah_vr_input_pad(uint16_t *buttons, uint8_t analog[8], int16_t sticks[4]);

/* Recentre requests since the last call. Any thread. */
unsigned dah_vr_take_recentre(void);

/* The motor speeds the game last set, 0..65535: left is the low-frequency motor, right the
 * high-frequency one. They hold until the game changes them. The game has already applied
 * its own vibration setting. Any thread. Always 0 unless DAH_VR_INPUT is on. */
void dah_vr_get_motors(uint16_t *left, uint16_t *right);
void dah_vr_set_motors(uint16_t left, uint16_t right);   /* the game's XInputSetState */

#endif
