/*
 * VR: which camera the game is drawing with, and the two eyes.
 *
 *   DAH_STEREO=<separation>[,<convergence>]   two eyes side by side, no headset: how far apart
 *       they are and the depth at which they agree, in game units
 *   DAH_VR_WIDEN=<factor>    the view the game culls against, that many times wider and higher
 *       than the one it draws, so that objects beyond its own screen edge exist
 *
 *   DAH_VR_HUD=<distance>    stand the HUD on a virtual screen that far ahead, in game units
 *       (default 4 with a headset; in DAH_STEREO it stays flat on the picture)
 *
 *   DAH_VR_HEAD=<yaw>,<pitch>,<roll>,<separation>,<tan>   a pretend headset, held still: degrees
 *       right, up and tilted from the game's view, eyes that far apart, each seeing <tan> to
 *       every side (1 is 45 degrees); the pictures are shown side by side
 *   DAH_VR_CHECK=1           a test: the right picture is drawn untouched, so with DAH_STEREO=0 any
 *       difference between the two is an error in the arithmetic
 *
 * The matrices reach the GPU already multiplied by the projection (dah_vr_math.h), and the
 * executor draws a frame or so after the game built it. So the game thread notes each frame's
 * projection as the game finishes it, and the executor looks a batch's matrix up among the last
 * few. A batch that matches none (the interface's own 3D windows, flat drawing) is left alone.
 */
#include "dah_vr_view.h"
#include "dah_vr_math.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "readable/readable.h"

void sub_000E0A40(void);

#define CAMERA_VA 0x00250E60u           /* pointer to the shared camera */
enum {
    CAMERA_PROJECTION = 0x10,           /* 4x4 */
    CAMERA_HALF_WIDTH = 0x100,          /* at depth 1 */
    CAMERA_HALF_HEIGHT = 0x104,
    CAMERA_SIDE_PLANES = 0x18C          /* four x, four y, four z: left, bottom, right, top */
};

#define NOTED 8
static pthread_mutex_t s_mu = PTHREAD_MUTEX_INITIALIZER;
static DahVrProjection s_noted[NOTED];      /* newest at s_newest */
static int s_newest = -1, s_count;
static DahVrEye s_headset[2];
static int s_headset_on;
static uint32_t s_headset_pose;

static float s_separation, s_convergence, s_widen = 1.0f;
static float s_hud = -1.0f;
static int s_check;
static int s_armed = -1;

/* executor thread only */
static DahVrEye s_eyes[2];
static int s_eyes_given;
static uint32_t s_pose, s_drawn_pose;
static int s_drawn_eyes, s_drawn_two;
static DahVrProjection s_main;               /* the last one a batch was placed with */
static int s_main_known, s_placed_in_frame;
/* Nothing in the last frame came from the main camera (a movie, a loading screen). With a
 * headset, this frame is then drawn as one flat picture, for the panel; the first frame of the
 * world after it is too, because a frame's kind has to be known before it is drawn. */
static int s_flat_frame = 1;
static unsigned long s_on_screen, s_world, s_flat, s_other, s_widened, s_plane_doubt;

static void cross(const float a[3], const float b[3], float out[3])
{
    for (int i = 0; i < 3; i++)
        out[i] = a[(i + 1) % 3] * b[(i + 2) % 3] - a[(i + 2) % 3] * b[(i + 1) % 3];
}

/* DAH_VR_HEAD */
static int pretend_headset(const char *spec)
{
    const float degree = 3.14159265f / 180.0f;
    float yaw, pitch, roll, separation, reach, axis[3][3], level_up[3], level_left[3];

    if (!spec || sscanf(spec, "%f,%f,%f,%f,%f", &yaw, &pitch, &roll, &separation, &reach) != 5)
        return 0;
    yaw *= degree; pitch *= degree; roll *= degree;
    /* The head's axes in the camera's space: x left, y up, z forward. */
    axis[2][0] = -sinf(yaw) * cosf(pitch); axis[2][1] = sinf(pitch); axis[2][2] = cosf(yaw) * cosf(pitch);
    level_left[0] = cosf(yaw); level_left[1] = 0.0f; level_left[2] = sinf(yaw);
    cross(axis[2], level_left, level_up);
    for (int i = 0; i < 3; i++) {
        axis[0][i] = cosf(roll) * level_left[i] + sinf(roll) * level_up[i];
        axis[1][i] = cosf(roll) * level_up[i] - sinf(roll) * level_left[i];
    }
    for (int e = 0; e < 2; e++) {
        float *m = s_headset[e].from_camera;
        memset(m, 0, sizeof s_headset[e].from_camera);
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 3; j++)
                m[i * 4 + j] = axis[j][i];
        m[12] = (e ? 0.5f : -0.5f) * separation;
        m[15] = 1.0f;
        s_headset[e].tan_right = s_headset[e].tan_up = reach;
        s_headset[e].tan_left = s_headset[e].tan_down = -reach;
    }
    return s_headset_on = 1;
}

int dah_vr_armed(void)
{
    if (s_armed < 0) {
        const char *s = getenv("DAH_STEREO"), *w = getenv("DAH_VR_WIDEN"), *x = getenv("DAH_XR");
        if (s && *s)
            sscanf(s, "%f,%f", &s_separation, &s_convergence);
        if (w && atof(w) > 1.0)
            s_widen = (float)atof(w);
        if (getenv("DAH_VR_HUD"))
            s_hud = (float)atof(getenv("DAH_VR_HUD"));
        s_check = getenv("DAH_VR_CHECK") && atoi(getenv("DAH_VR_CHECK"));
        s_armed = pretend_headset(getenv("DAH_VR_HEAD")) || (s && *s) || s_widen > 1.0f || (x && *x && *x != '0');
        if (s_armed)
            fprintf(stderr, "[VR] separation %g, convergence %g, culling x%g\n",
                    s_separation, s_convergence, s_widen);
    }
    return s_armed;
}

int dah_vr_stereo(void)
{
    static int side_by_side = -1;
    if (side_by_side < 0) {
        const char *s = getenv("DAH_STEREO");
        side_by_side = dah_vr_armed() && s && *s;
    }
    return side_by_side || (s_eyes_given && !s_flat_frame);
}

void dah_vr_set_eyes(const DahVrEye eyes[2], uint32_t pose_id)
{
    pthread_mutex_lock(&s_mu);
    s_headset_on = eyes != NULL;
    s_headset_pose = pose_id;
    if (eyes)
        memcpy(s_headset, eyes, sizeof s_headset);
    pthread_mutex_unlock(&s_mu);
}

void dah_vr_frame_end(void)
{
    if (!dah_vr_armed())
        return;
    s_drawn_two = dah_vr_stereo();
    s_drawn_eyes = s_eyes_given && !s_flat_frame;
    s_drawn_pose = s_pose;
    s_flat_frame = !s_placed_in_frame;
    s_placed_in_frame = 0;
    pthread_mutex_lock(&s_mu);
    s_eyes_given = s_headset_on;
    s_pose = s_headset_pose;
    if (s_headset_on)
        memcpy(s_eyes, s_headset, sizeof s_eyes);
    pthread_mutex_unlock(&s_mu);
}

/* For the statistics: the fields of view of cameras that are not the main one. */
static struct { float across, up, far_near; unsigned long n; } s_others[16];
static void note_other(float c[4][4])
{
    const float w = sqrtf(c[3][0] * c[3][0] + c[3][1] * c[3][1] + c[3][2] * c[3][2]);
    float v[3];
    for (int k = 0; k < 3; k++)
        v[k] = sqrtf(c[k][0] * c[k][0] + c[k][1] * c[k][1] + c[k][2] * c[k][2]) / w;
    for (int i = 0; i < 16; i++)
        if (!s_others[i].n || (fabsf(s_others[i].across / v[0] - 1) < 0.02f
                               && fabsf(s_others[i].up / v[1] - 1) < 0.02f)) {
            if (!s_others[i].n) {
                s_others[i].across = v[0]; s_others[i].up = v[1]; s_others[i].far_near = v[2];
            }
            s_others[i].n++;
            return;
        }
}

static DahVrEye eye_now(int eye)
{
    DahVrEye e = s_eyes[eye];
    if (!s_eyes_given)
        dah_vr_side_by_side_eye(&s_main, eye, s_separation, s_convergence, &e);
    return e;
}

int dah_vr_place_batch(float c[4][4], int eye)
{
    DahVrProjection noted[NOTED];
    float placed[4][4];
    DahVrEye e;
    int n = 0, i;

    pthread_mutex_lock(&s_mu);
    for (i = 0; i < s_count; i++)
        noted[n++] = s_noted[(s_newest - i + NOTED) % NOTED];
    pthread_mutex_unlock(&s_mu);
    for (i = 0; i < n; i++)
        if (dah_vr_uses_projection((const float (*)[4])c, &noted[i]))
            break;
    if (i == n) {
        if (c[3][0] || c[3][1] || c[3][2]) { s_other++; note_other(c); } else s_flat++;
        return 0;
    }
    s_world++;
    if (s_check && eye)
        return 1;
    s_placed_in_frame++;
    if (!dah_vr_stereo())
        return 1;
    s_main = noted[i];
    s_main_known = 1;
    e = eye_now(eye);
    dah_vr_eye_columns((const float (*)[4])c, &s_main, &e, placed);
    memcpy(c, placed, sizeof placed);
    return 1;
}

int dah_vr_screen(int eye, float row[3][4])
{
    const float distance = s_hud >= 0.0f ? s_hud : s_eyes_given ? 4.0f : 0.0f;
    DahVrEye e;

    if (!(distance > 0.0f) || !s_main_known || s_flat_frame || (s_check && eye))
        return 0;
    e = eye_now(eye);
    dah_vr_screen_rows(&s_main, &e, distance, row);
    s_on_screen++;
    return 1;
}

int dah_vr_drawn_two(void) { return s_drawn_two; }

int dah_vr_drawn_pose(uint32_t *pose_id)
{
    *pose_id = s_drawn_pose;
    return s_drawn_eyes;
}

/* The game's side planes are the unit normals (1, 0, hw), (0, 1, hh), (-1, 0, hw), (0, -1, hh).
 * They are replaced only when they are what is expected, so that a frame set up some other way
 * keeps its own. */
static void widen_culling(uint32_t camera)
{
    const float hw = *GUEST(const float, camera + CAMERA_HALF_WIDTH);
    const float hh = *GUEST(const float, camera + CAMERA_HALF_HEIGHT);
    float *plane = GUEST(float, camera + CAMERA_SIDE_PLANES);
    static const float side[4] = { 1, 0, -1, 0 }, up[4] = { 0, 1, 0, -1 };

    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < 4; i++) {
            const float reach = (i & 1 ? hh : hw) * (pass ? s_widen : 1.0f);
            const float inverse = 1.0f / sqrtf(1.0f + reach * reach);
            const float want[3] = { side[i] * inverse, up[i] * inverse, reach * inverse };
            for (int k = 0; k < 3; k++) {
                if (pass)
                    plane[k * 4 + i] = want[k];
                else if (!(fabsf(plane[k * 4 + i] - want[k]) < 1e-3f)) {
                    if (s_plane_doubt++ < 4)
                        fprintf(stderr, "[VR] side plane %d lane %d is %g, expected %g: left alone\n",
                                i, k, plane[k * 4 + i], want[k]);
                    return;
                }
            }
        }
    s_widened++;
}

void dah_vr_begin_frame(void)
{
    uint32_t camera;
    const float *m;
    DahVrProjection p;

    sub_000E0A40();
    camera = GUEST_U32(CAMERA_VA);
    m = GUEST(const float, camera + CAMERA_PROJECTION);
    p = (DahVrProjection){ m[0], m[5], m[10], m[14] };
    pthread_mutex_lock(&s_mu);
    if (s_newest < 0 || memcmp(&s_noted[s_newest], &p, sizeof p)) {
        s_newest = (s_newest + 1) % NOTED;
        s_noted[s_newest] = p;
        if (s_count < NOTED)
            s_count++;
    }
    pthread_mutex_unlock(&s_mu);
    if (s_widen > 1.0f)
        widen_culling(camera);
}

void dah_vr_stats(void)
{
    if (dah_vr_armed())
        fprintf(stderr, "[VR] batches placed %lu, on the virtual screen %lu, flat %lu, other cameras %lu; frames widened %lu, "
                        "plane doubts %lu; projection %g %g %g %g\n",
                s_world, s_on_screen, s_flat, s_other, s_widened, s_plane_doubt,
                s_count ? s_noted[s_newest].p00 : 0, s_count ? s_noted[s_newest].p11 : 0,
                s_count ? s_noted[s_newest].p22 : 0, s_count ? s_noted[s_newest].p32 : 0);
    for (int i = 0; dah_vr_armed() && i < 16 && s_others[i].n; i++)
        fprintf(stderr, "[VR]   other camera: x %g y %g z %g, %lu batches\n", s_others[i].across,
                s_others[i].up, s_others[i].far_near, s_others[i].n);
}
