#include "dah_vr_math.h"

#include <math.h>
#include <string.h>

enum { COL_X, COL_Y, COL_Z, COL_W };

static float length3(const float *v) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

int dah_vr_uses_projection(const float m[4][4], const DahVrProjection *p)
{
    const float w = length3(m[COL_W]);
    float across, up;

    if (!(w > 1e-6f) || !p->p00 || !p->p11)
        return 0;                       /* no perspective */
    for (int i = 0; i < 3; i++)
        if (fabsf(m[COL_Z][i] - p->p22 * m[COL_W][i]) > 2e-6f * w * fabsf(p->p22))
            return 0;
    if (fabsf(m[COL_Z][3] - p->p22 * m[COL_W][3] - p->p32)
        > 1e-3f * fabsf(p->p32) + 4e-7f * fabsf(m[COL_W][3]))
        return 0;
    across = length3(m[COL_X]) / (w * fabsf(p->p00));
    up = length3(m[COL_Y]) / (w * fabsf(p->p11));
    return across < DAH_VR_STRETCH && across > 1.0f / DAH_VR_STRETCH
        && up < DAH_VR_STRETCH && up > 1.0f / DAH_VR_STRETCH;
}

void dah_vr_eye_columns(const float m[4][4], const DahVrProjection *p, const DahVrEye *eye,
                        float out[4][4])
{
    const float *E = eye->from_camera;
    const float width = eye->tan_right - eye->tan_left, height = eye->tan_up - eye->tan_down;
    const float right_plus_left = eye->tan_right + eye->tan_left;
    const float up_plus_down = eye->tan_up + eye->tan_down;

    for (int i = 0; i < 4; i++) {
        const float x = m[COL_X][i] / p->p00, y = m[COL_Y][i] / p->p11, z = m[COL_W][i];
        const float one = i == 3 ? 1.0f : 0.0f;
        const float ex = x * E[0] + y * E[4] + z * E[8] + one * E[12];
        const float ey = x * E[1] + y * E[5] + z * E[9] + one * E[13];
        const float ez = x * E[2] + y * E[6] + z * E[10] + one * E[14];

        /* the player's right is the game's -x */
        out[COL_X][i] = (-2.0f * ex - right_plus_left * ez) / width;
        out[COL_Y][i] = (2.0f * ey - up_plus_down * ez) / height;
        out[COL_Z][i] = m[COL_Z][i] + p->p22 * (ez - z);
        out[COL_W][i] = ez;
    }
}

static void identity(float m[16])
{
    memset(m, 0, 16 * sizeof *m);
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

void dah_vr_camera_eye(const DahVrProjection *p, DahVrEye *eye)
{
    identity(eye->from_camera);
    eye->tan_right = 1.0f / fabsf(p->p00);
    eye->tan_left = -eye->tan_right;
    eye->tan_up = 1.0f / p->p11;
    eye->tan_down = -eye->tan_up;
}

void dah_vr_side_by_side_eye(const DahVrProjection *p, int eye, float separation,
                             float convergence, DahVrEye *out)
{
    const float to_right = (eye ? 0.5f : -0.5f) * separation;
    const float shift = convergence > 0.0f ? -to_right / convergence : 0.0f;

    dah_vr_camera_eye(p, out);
    out->from_camera[12] = to_right;    /* the eye moves right, so points move left, which is +x */
    out->tan_left += shift;
    out->tan_right += shift;
}

void dah_vr_screen_rows(const DahVrProjection *p, const DahVrEye *eye, float distance,
                        float row[3][4])
{
    /* As a matrix for a "model" whose x and y are the picture's and whose z is 1. */
    float m[4][4] = { { 0 } }, placed[4][4];
    m[COL_X][0] = distance;                 /* view x is x * distance / p00, and so on */
    m[COL_Y][1] = distance;
    m[COL_Z][3] = p->p22 * distance + p->p32;
    m[COL_W][3] = distance;
    dah_vr_eye_columns((const float (*)[4])m, p, eye, placed);
    for (int i = 0; i < 3; i++) {
        const float *from = placed[i < 2 ? i : COL_W];
        row[i][0] = from[0];
        row[i][1] = from[1];
        row[i][2] = from[3];
        row[i][3] = 0.0f;
    }
}
