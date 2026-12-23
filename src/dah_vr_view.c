/*
 * VR: which camera the game is drawing with, and the two eyes.
 *
 *   DAH_STEREO=<separation>[,<convergence>]   two eyes side by side, no headset: how far apart
 *       they are and the depth at which they agree, in game units
 *   DAH_VR_WIDEN=<factor>    the view the game culls against, that many times wider and higher
 *       than what will be seen, so that objects beyond its own screen edge exist. With a
 *       headset what is seen is the head's own view, and the factor (then 1.2 if not given)
 *       allows for the head moving on before the frame is shown
 *
 *   DAH_VR_HUD=<distance>    stand the HUD on a virtual screen that far ahead, in game units
 *       (default 4 with a headset; in DAH_STEREO it stays flat on the picture)
 *
 *   DAH_VR_LEVEL=0           keep the pitch of the game's camera. Otherwise, with a headset, the
 *       horizon stays level under the cameras the player steers, and the HUD keeps the pitch,
 *       so that the crosshair is still where the game aims
 *   DAH_VR_FIRST_PERSON=1    on foot, see from the point the camera circles: Crypto's head
 *   DAH_VR_SCENES=3d         scenes with a camera of their own (cutscenes, talks) around the player as
 *       well; otherwise a headset shows them flat, on its panel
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
void sub_000DFED0(void);
void sub_000E1660(void);
void sub_000E9920(void);

#define CAMERA_VA 0x00250E60u           /* pointer to the shared camera */
enum {
    CAMERA_PROJECTION = 0x10,           /* 4x4 */
    CAMERA_VIEW = 0x50,
    CAMERA_INVERSE_VIEW = 0x90,         /* 4x4, view space to world */
    CAMERA_NODE = 0xEC,
    CAMERA_HALF_WIDTH = 0x100,          /* at depth 1 */
    CAMERA_HALF_HEIGHT = 0x104,
    CAMERA_NEAR = 0x108,
    CAMERA_FAR = 0x10C,
    CAMERA_CORNERS = 0x114,             /* four near ones, four far ones, world space */
    CAMERA_FOOTPRINT = 0x174,           /* three map points: the eye, far +x, far -x */
    CAMERA_SIDE_PLANES = 0x18C          /* four x, four y, four z: left, bottom, right, top */
};

#define MAP_BEHIND 20.0f                 /* metres: a cell's worth and to spare near the feet */
#define NOTED 8
static pthread_mutex_t s_mu = PTHREAD_MUTEX_INITIALIZER;
static DahVrProjection s_noted[NOTED];      /* newest at s_newest */
static int s_newest = -1, s_count;
static DahVrEye s_headset[2];
static int s_headset_on;
static uint32_t s_headset_pose;

static float s_separation, s_convergence, s_widen;
static float s_hud = -1.0f;
static int s_level = 1, s_first_person, s_scenes_flat = 1;
static int s_scene;                          /* the camera is not one the player steers; s_mu */
/* The game's camera seen from the levelled one: rotation only. */
static float s_tilt[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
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
static unsigned long s_on_screen, s_world, s_flat, s_other, s_widened;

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
        s_level = !(getenv("DAH_VR_LEVEL") && !atoi(getenv("DAH_VR_LEVEL")));
        s_first_person = getenv("DAH_VR_FIRST_PERSON") && atoi(getenv("DAH_VR_FIRST_PERSON"));
        s_scenes_flat = !(getenv("DAH_VR_SCENES") && !strcmp(getenv("DAH_VR_SCENES"), "3d"));
        s_check = getenv("DAH_VR_CHECK") && atoi(getenv("DAH_VR_CHECK"));
        s_armed = pretend_headset(getenv("DAH_VR_HEAD")) || (s && *s) || s_widen > 0.0f || (x && *x && *x != '0');
        if (s_armed)
            fprintf(stderr, "[VR] separation %g, convergence %g, culling x%g (0: the game's own)\n",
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
    s_flat_frame |= s_scene && s_scenes_flat;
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

/* The screen stands in front of the game's own camera, pitch and all. */
static void tilt_eye(DahVrEye *e)
{
    float turned[9];

    pthread_mutex_lock(&s_mu);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            turned[i * 3 + j] = s_tilt[i][0] * e->from_camera[j] + s_tilt[i][1] * e->from_camera[4 + j]
                              + s_tilt[i][2] * e->from_camera[8 + j];
    pthread_mutex_unlock(&s_mu);
    for (int i = 0; i < 3; i++)
        memcpy(&e->from_camera[i * 4], &turned[i * 3], 3 * sizeof(float));
}

int dah_vr_screen(int eye, float row[3][4])
{
    const float distance = s_hud >= 0.0f ? s_hud : s_eyes_given ? 4.0f : 0.0f;
    DahVrEye e;

    if (!(distance > 0.0f) || !s_main_known || s_flat_frame || (s_check && eye))
        return 0;
    e = eye_now(eye);
    tilt_eye(&e);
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

/* ---- the player's place in the world (game thread) ---- */

#define CAMERA_MANAGER_VA   0x00286788u
#define ON_FOOT_CAMERA_VTABLE 0x002298B0u
#define SAUCER_CAMERA_VTABLE  0x0022EF48u
/* 0x0004C710 does not draw Crypto while a wall leaves the camera less than this part of its
 * distance (0.3 at first). */
#define HIDE_CRYPTO_BELOW_VA 0x0025ABBCu
enum { MANAGER_CURRENT = 0x14, NODE_LENS = 0x18, LENS_TARGET = 0x1C };

static float s_aim_view[16];            /* the player's place, the game's direction */
static int s_placed;                    /* this frame's view was changed */

static void view_from_axes(const float axis[3][3], const float at[3], float view[16])
{
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++)
            view[i * 4 + j] = axis[j][i];
        view[i * 4 + 3] = 0.0f;
        view[12 + i] = -(at[0] * axis[i][0] + at[1] * axis[i][1] + at[2] * axis[i][2]);
    }
    view[15] = 1.0f;
}

/* 0x000E9920, the camera's view set-up. The world has z up; the view's axes, rows of its inverse,
 * are left, up and ahead. Only cameras the player steers are changed: a scene's own camera keeps
 * its framing. */
void dah_vr_view_setup(void)
{
    const uint32_t camera = g_ecx;
    uint32_t manager, current, kind = 0;
    float game[3][3], level[3][3], at[3], tilt[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, size;
    float *inverse;
    int headset, steered;

    sub_000E9920();
    pthread_mutex_lock(&s_mu);
    headset = s_headset_on;
    pthread_mutex_unlock(&s_mu);
    manager = GUEST_U32(CAMERA_MANAGER_VA);
    if (manager && (current = GUEST_U32(manager + MANAGER_CURRENT)))
        kind = GUEST_U32(current);
    inverse = GUEST(float, camera + CAMERA_INVERSE_VIEW);
    for (int i = 0; i < 3; i++) {
        memcpy(game[i], &inverse[i * 4], sizeof game[i]);
        at[i] = inverse[12 + i];
    }
    memcpy(level, game, sizeof level);
    size = sqrtf(game[2][0] * game[2][0] + game[2][1] * game[2][1]);
    steered = kind == ON_FOOT_CAMERA_VTABLE || kind == SAUCER_CAMERA_VTABLE;
    s_placed = headset && steered;
    if (s_placed && s_level && size > 1e-3f) {
        const float up[3] = { 0, 0, 1 };
        level[2][0] = game[2][0] / size; level[2][1] = game[2][1] / size; level[2][2] = 0.0f;
        memcpy(level[1], up, sizeof up);
        cross(level[1], level[2], level[0]);
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 3; j++)
                tilt[i][j] = game[i][0] * level[j][0] + game[i][1] * level[j][1] + game[i][2] * level[j][2];
    }
    if (s_placed) {
        if (s_first_person && kind == ON_FOOT_CAMERA_VTABLE) {
            *GUEST(float, HIDE_CRYPTO_BELOW_VA) = 2.0f;     /* always: we are inside his head */
            memcpy(at, GUEST(const float, GUEST_U32(GUEST_U32(camera + CAMERA_NODE) + NODE_LENS) + LENS_TARGET),
                   sizeof at);
        }
        view_from_axes((const float (*)[3])level, at, GUEST(float, camera + CAMERA_VIEW));
        view_from_axes((const float (*)[3])game, at, s_aim_view);
        for (int i = 0; i < 3; i++) {
            memcpy(&inverse[i * 4], level[i], sizeof level[i]);
            inverse[12 + i] = at[i];
        }
    }
    pthread_mutex_lock(&s_mu);
    memcpy(s_tilt, tilt, sizeof tilt);
    if (s_scene != !steered)
        fprintf(stderr, "[VR] camera %08X: %s\n", kind, steered ? "the player's" : "a scene's");
    s_scene = !steered;
    pthread_mutex_unlock(&s_mu);
}

/* 0x000E1660 puts a world point on the picture, for marks and labels of the HUD. They end up on
 * the virtual screen, which keeps the game's direction. */
void dah_vr_project_point(void)
{
    float *view = GUEST(float, g_ecx + CAMERA_VIEW), was[16];

    if (!s_placed || g_ecx != GUEST_U32(CAMERA_VA)) {
        sub_000E1660();
        return;
    }
    memcpy(was, view, sizeof was);
    memcpy(view, s_aim_view, sizeof was);
    sub_000E1660();
    memcpy(view, was, sizeof was);
}

/* What will be seen, for the game's culling: the four corners of a view as rays in the camera's
 * view space, at depth 1 along the direction looked in. Order as the camera keeps its corners:
 * -x top, -x bottom, +x bottom, +x top. Game thread. */
static int seen_view(uint32_t camera, float ray[4][3])
{
    static const float side[4] = { -1, -1, 1, 1 }, up[4] = { 1, -1, -1, 1 };
    float wide = *GUEST(const float, camera + CAMERA_HALF_WIDTH);
    float high = *GUEST(const float, camera + CAMERA_HALF_HEIGHT), more = s_widen;
    DahVrEye eye[2];
    int headset;

    pthread_mutex_lock(&s_mu);
    if ((headset = s_headset_on))
        memcpy(eye, s_headset, sizeof eye);
    pthread_mutex_unlock(&s_mu);
    if (headset) {
        wide = high = 0.0f;
        for (int e = 0; e < 2; e++) {
            wide = fmaxf(wide, fmaxf(eye[e].tan_right, -eye[e].tan_left));
            high = fmaxf(high, fmaxf(eye[e].tan_up, -eye[e].tan_down));
        }
        if (!(more > 0.0f))
            more = 1.2f;
    } else if (!(more > 0.0f)) {
        return 0;
    }
    for (int i = 0; i < 4; i++) {
        const float head[3] = { side[i] * wide * more, up[i] * high * more, 1.0f };
        for (int k = 0; k < 3; k++)     /* back through the eye's rotation */
            ray[i][k] = headset ? head[0] * eye[0].from_camera[k * 4] + head[1] * eye[0].from_camera[k * 4 + 1]
                                      + head[2] * eye[0].from_camera[k * 4 + 2]
                                : head[k];
    }
    return 1;
}

static int s_sees_more;                  /* this frame; game thread */

static void to_world(uint32_t camera, const float v[3], float w, float out[3])
{
    const float *m = GUEST(const float, camera + CAMERA_INVERSE_VIEW);
    for (int k = 0; k < 3; k++)
        out[k] = v[0] * m[k] + v[1] * m[4 + k] + v[2] * m[8 + k] + w * m[12 + k];
}

/* 0xE9920 has worked out what the camera sees; put what the player sees in its place: the side
 * planes, the corners (whose bounds choose the grid cells the scene looks through) and the
 * triangle covered on the map. The projection and the view size stay the game's: they decide
 * aiming, level of detail and where things land on the picture. */
static void see_more(uint32_t camera)
{
    const float near_z = *GUEST(const float, camera + CAMERA_NEAR), far_z = *GUEST(const float, camera + CAMERA_FAR);
    float *plane = GUEST(float, camera + CAMERA_SIDE_PLANES), *corner = GUEST(float, camera + CAMERA_CORNERS);
    float *map = GUEST(float, camera + CAMERA_FOOTPRINT);
    float ray[4][3], ahead[3] = { 0, 0, 0 }, eye[3], spread = 0.0f, size, dx, dy;
    static const float origin[3] = { 0, 0, 0 };

    if (!(s_sees_more = seen_view(camera, ray)))
        return;
    for (int i = 0; i < 4; i++) {
        float n[3];
        cross(ray[i], ray[(i + 1) & 3], n);
        size = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        for (int k = 0; k < 3; k++) {
            plane[k * 4 + i] = n[k] / size;
            ahead[k] += ray[i][k];
        }
        for (int far_end = 0; far_end < 2; far_end++) {
            const float depth = far_end ? far_z : near_z;
            const float p[3] = { ray[i][0] * depth, ray[i][1] * depth, ray[i][2] * depth };
            to_world(camera, p, 1.0f, &corner[(far_end * 4 + i) * 3]);
        }
    }
    /* The map: a triangle from a little behind the eye, as wide as the corners spread seen from
     * above. Looking steeply up or down they spread all round: then as wide as a triangle can
     * usefully be. */
    to_world(camera, origin, 1.0f, eye);
    to_world(camera, ahead, 0.0f, ray[0]);
    dx = ray[0][0]; dy = ray[0][1];
    size = sqrtf(dx * dx + dy * dy);
    if (size > 1e-3f) {
        dx /= size; dy /= size;
        for (int i = 0; i < 4; i++) {
            const float *c = &corner[(4 + i) * 3];
            spread = fmaxf(spread, fabsf(atan2f((c[1] - eye[1]) * dx - (c[0] - eye[0]) * dy,
                                                (c[0] - eye[0]) * dx + (c[1] - eye[1]) * dy)));
        }
        if (!(spread < 1.4f))
            spread = 1.4f;                  /* 80 degrees to each side */
        map[0] = eye[0] - dx * MAP_BEHIND;
        map[1] = eye[1] - dy * MAP_BEHIND;
        for (int i = 0; i < 2; i++) {       /* +x is to the left, which is anticlockwise from above */
            const float a = i ? -tanf(spread) : tanf(spread), reach = far_z + MAP_BEHIND;
            map[2 + i * 2] = map[0] + (dx - dy * a) * reach;
            map[3 + i * 2] = map[1] + (dy + dx * a) * reach;
        }
    }
    s_widened++;
}

/* 0x000DFED0, the sphere test of everything drawn, also cuts at the camera's near depth; a head
 * turned far enough sees things beside and behind the camera. The side planes are the player's
 * by now, so let them decide, and answer "crosses near" as the game would have. */
void dah_vr_sphere_test(void)
{
    const uint32_t camera = g_ecx, out = GUEST_U32(g_esp + 12), flags = GUEST_U32(g_esp + 16);
    float *near_z = GUEST(float, camera + CAMERA_NEAR);
    const float was = *near_z;

    if (!s_sees_more) {
        sub_000DFED0();
        return;
    }
    *near_z = -*GUEST(const float, camera + CAMERA_FAR);
    sub_000DFED0();
    *near_z = was;
    if ((g_eax & 0xFFu) && was - GUEST(const float, out)[2] > -GUEST(const float, out)[3])
        *GUEST(uint32_t, flags) |= 1u;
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
    see_more(camera);
}

void dah_vr_stats(void)
{
    if (dah_vr_armed())
        fprintf(stderr, "[VR] batches placed %lu, on the virtual screen %lu, flat %lu, other cameras %lu; frames widened %lu; "
                        "projection %g %g %g %g\n",
                s_world, s_on_screen, s_flat, s_other, s_widened,
                s_count ? s_noted[s_newest].p00 : 0, s_count ? s_noted[s_newest].p11 : 0,
                s_count ? s_noted[s_newest].p22 : 0, s_count ? s_noted[s_newest].p32 : 0);
    for (int i = 0; dah_vr_armed() && i < 16 && s_others[i].n; i++)
        fprintf(stderr, "[VR]   other camera: x %g y %g z %g, %lu batches\n", s_others[i].across,
                s_others[i].up, s_others[i].far_near, s_others[i].n);
}
