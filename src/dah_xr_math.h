/*
 * OpenXR poses and fields of view -> the game's convention (dah_vr.h). Pure functions, no
 * OpenXR types: tested by tests/xr_math.
 *
 * OpenXR's space is x right, y up, z backward; the game's view space is x left, y up,
 * z forward. Both are right-handed; S = diag(-1, 1, -1), half a turn about y, goes from one
 * to the other, and u game units make a metre: g = u S o.
 *
 * An eye at pose (R, p) in the reference space sees a point of that space at R^T (o - p), so
 *     g_eye = S R^T S (g - u S p)
 * and as row vectors g_eye = g A + t, with A = S R S (the transposed transpose) and
 * t = -u (S p) A.
 */
#ifndef DAH_XR_MATH_H
#define DAH_XR_MATH_H

#include <math.h>
#include "dah_vr.h"

/* Same fields, same order as XrPosef. */
typedef struct {
    float qx, qy, qz, qw;
    float px, py, pz;
} DahXrPose;

/* Rotation matrix of a quaternion, column vectors: v' = r v. */
static inline void dah_xr_quat_matrix(const DahXrPose *p, float r[3][3])
{
    float x = p->qx, y = p->qy, z = p->qz, w = p->qw;
    float n = x * x + y * y + z * z + w * w;
    float s = n > 0.0f ? 2.0f / n : 0.0f;      /* a runtime's quaternion is only nearly unit */
    r[0][0] = 1 - s * (y * y + z * z); r[0][1] = s * (x * y - w * z); r[0][2] = s * (x * z + w * y);
    r[1][0] = s * (x * y + w * z); r[1][1] = 1 - s * (x * x + z * z); r[1][2] = s * (y * z - w * x);
    r[2][0] = s * (x * z - w * y); r[2][1] = s * (y * z + w * x); r[2][2] = 1 - s * (x * x + y * y);
}

/* `pose` is the eye in the recentred reference space, whose origin is the game camera. The
 * angles are XrFovf's: radians, left and down negative. */
static inline void dah_xr_eye(const DahXrPose *pose, float angle_left, float angle_right,
                              float angle_up, float angle_down, float units_per_metre,
                              DahVrEye *out)
{
    static const float s[3] = { -1.0f, 1.0f, -1.0f };
    float r[3][3], sp[3];
    float *m = out->from_camera;
    int i, j;

    dah_xr_quat_matrix(pose, r);
    sp[0] = -pose->px * units_per_metre;
    sp[1] =  pose->py * units_per_metre;
    sp[2] = -pose->pz * units_per_metre;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++)
            m[i * 4 + j] = s[i] * r[i][j] * s[j];
        m[i * 4 + 3] = 0.0f;
    }
    for (j = 0; j < 3; j++)
        m[12 + j] = -(sp[0] * m[j] + sp[1] * m[4 + j] + sp[2] * m[8 + j]);
    m[15] = 1.0f;
    out->tan_left  = tanf(angle_left);
    out->tan_right = tanf(angle_right);
    out->tan_up    = tanf(angle_up);
    out->tan_down  = tanf(angle_down);
}

/* Recentring: the head's place and the direction it faces on the horizon, upright. */
static inline void dah_xr_upright(const DahXrPose *head, DahXrPose *out)
{
    float r[3][3], fx, fz, yaw;

    dah_xr_quat_matrix(head, r);
    fx = -r[0][2]; fz = -r[2][2];                   /* forward, -z, on the floor */
    if (fx * fx + fz * fz < 1e-4f) {
        /* Looking straight up or down: the crown of the head points backward or forward. */
        float k = -r[1][2] > 0.0f ? -1.0f : 1.0f;
        fx = k * r[0][1]; fz = k * r[2][1];
    }
    yaw = atan2f(-fx, -fz);
    out->qx = 0.0f; out->qy = sinf(yaw * 0.5f); out->qz = 0.0f; out->qw = cosf(yaw * 0.5f);
    out->px = head->px; out->py = head->py; out->pz = head->pz;
}

/* a then b as nested spaces: the pose in the outer space of something at `b` inside `a`. */
static inline void dah_xr_compose(const DahXrPose *a, const DahXrPose *b, DahXrPose *out)
{
    float r[3][3];
    DahXrPose o;
    dah_xr_quat_matrix(a, r);
    o.qw = a->qw * b->qw - a->qx * b->qx - a->qy * b->qy - a->qz * b->qz;
    o.qx = a->qw * b->qx + a->qx * b->qw + a->qy * b->qz - a->qz * b->qy;
    o.qy = a->qw * b->qy - a->qx * b->qz + a->qy * b->qw + a->qz * b->qx;
    o.qz = a->qw * b->qz + a->qx * b->qy - a->qy * b->qx + a->qz * b->qw;
    o.px = a->px + r[0][0] * b->px + r[0][1] * b->py + r[0][2] * b->pz;
    o.py = a->py + r[1][0] * b->px + r[1][1] * b->py + r[1][2] * b->pz;
    o.pz = a->pz + r[2][0] * b->px + r[2][1] * b->py + r[2][2] * b->pz;
    *out = o;
}

#endif
