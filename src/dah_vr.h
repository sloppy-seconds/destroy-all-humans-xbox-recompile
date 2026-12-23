/*
 * VR: what the headset side gives the renderer and the input. No OpenXR and no SDL types,
 * so each side builds and is tested without the other. Everything here is off by default.
 *
 * Matrices are the game's own convention: row vectors, 16 floats row by row, translation in
 * the last row, v' = v * M. The game's view space: x LEFT, y up, z forward: its projection
 * (0xE0A40) is P[0][0] = -1/half-width, P[1][1] = 1/half-height, P[2][3] = 1, P[2][2] =
 * far/(far-near), P[3][2] = -near*far/(far-near). OpenXR is x right, y up, z BACKWARD, so a
 * pose converts by turning half a turn about y (negate x and z). Lengths are game units.
 */
#ifndef DAH_VR_H
#define DAH_VR_H

typedef struct {
    float from_camera[16];                    /* the game camera's view space -> this eye's */
    float tan_left, tan_right, tan_up, tan_down;   /* the eye's frustum at depth 1; as seen by the player: left and down negative */
} DahVrEye;

/* Touch controllers as they are read, before any mapping. Sticks -1..1, up positive. */
enum {
    DAH_TOUCH_A = 1 << 0, DAH_TOUCH_B = 1 << 1, DAH_TOUCH_X = 1 << 2, DAH_TOUCH_Y = 1 << 3,
    DAH_TOUCH_MENU = 1 << 4, DAH_TOUCH_LSTICK = 1 << 5, DAH_TOUCH_RSTICK = 1 << 6
};
typedef struct {
    int      connected;
    unsigned buttons;                         /* DAH_TOUCH_* */
    float    lx, ly, rx, ry;
    float    ltrigger, rtrigger, lgrip, rgrip;     /* 0..1 */
} DahTouchState;

#endif
