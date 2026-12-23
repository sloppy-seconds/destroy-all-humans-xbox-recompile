/* Unit test for src/dah_vr_math.c: cc -std=c11 -Wall -Isrc tests/vr_math_test.c src/dah_vr_math.c -lm */
#include "dah_vr_math.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int s_failed;
#define CHECK(c, ...) do { if (!(c)) { s_failed++; printf("FAIL %s:%d ", __FILE__, __LINE__); \
                                       printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { double m[4][4]; } Mat;       /* row vectors: v' = v * m */

static Mat mul(Mat a, Mat b)
{
    Mat r;
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            r.m[i][j] = 0;
            for (int k = 0; k < 4; k++) r.m[i][j] += a.m[i][k] * b.m[k][j];
        }
    return r;
}

static Mat turn(double yaw, double pitch, double x, double y, double z, double sx, double sy, double sz)
{
    const double cy = cos(yaw), sn = sin(yaw), cp = cos(pitch), sp = sin(pitch);
    Mat s = { { { sx, 0, 0, 0 }, { 0, sy, 0, 0 }, { 0, 0, sz, 0 }, { 0, 0, 0, 1 } } };
    Mat a = { { { cy, 0, -sn, 0 }, { 0, 1, 0, 0 }, { sn, 0, cy, 0 }, { 0, 0, 0, 1 } } };
    Mat b = { { { 1, 0, 0, 0 }, { 0, cp, sp, 0 }, { 0, -sp, cp, 0 }, { x, y, z, 1 } } };
    return mul(s, mul(a, b));
}

static void columns(Mat a, float out[4][4])
{
    for (int c = 0; c < 4; c++)
        for (int i = 0; i < 4; i++) out[c][i] = (float)a.m[i][c];
}

static void project(const float m[4][4], const double v[3], double out[4])
{
    for (int c = 0; c < 4; c++)
        out[c] = m[c][0] * v[0] + m[c][1] * v[1] + m[c][2] * v[2] + m[c][3];
}

int main(void)
{
    /* the farm's camera, as recorded: near 0.5, far about 1000 */
    const DahVrProjection p = { -1.428f, 1.904f, 1.0005f, -0.50025f };
    const DahVrProjection window = { -16.0f, 426.667f, 1.0101f, -2.0202f };
    const Mat P = { { { p.p00, 0, 0, 0 }, { 0, p.p11, 0, 0 }, { 0, 0, p.p22, 1 }, { 0, 0, p.p32, 0 } } };
    const Mat W = { { { window.p00, 0, 0, 0 }, { 0, window.p11, 0, 0 }, { 0, 0, window.p22, 1 },
                      { 0, 0, window.p32, 0 } } };
    const Mat flat = { { { 0.003, 0, 0, 0 }, { 0, -0.004, 0, 0 }, { 0, 0, 0, 0 }, { -1, 1, 0.5, 1 } } };
    const double point[3] = { 0.4, -1.1, 0.7 };
    int n = 0;

    for (int k = 0; k < 400; k++) {
        const double yaw = k * 0.37, pitch = sin(k) * 1.2, z = 3 + 11 * (k % 40);
        const double sx = k % 3 ? 1 : 2.5, sz = k % 5 ? 1 : 0.4;
        const Mat view = turn(yaw, pitch, 9 * sin(k * 1.7), 5 * cos(k * 0.9), z, sx, 1, sz);
        float m[4][4], got[4][4], w[4][4];
        double a[4], b[4], v[4];
        DahVrEye eye;

        columns(mul(view, P), m);
        CHECK(dah_vr_uses_projection((const float (*)[4])m, &p), "own projection, case %d", k);
        columns(mul(view, W), w);
        CHECK(!dah_vr_uses_projection((const float (*)[4])w, &p), "a window's projection, case %d", k);

        /* the camera's own eye changes nothing */
        dah_vr_camera_eye(&p, &eye);
        dah_vr_eye_columns((const float (*)[4])m, &p, &eye, got);
        for (int c = 0; c < 4; c++)
            for (int i = 0; i < 4; i++)
                CHECK(fabsf(got[c][i] - m[c][i]) <= 1e-5f * (1 + fabsf(m[c][i])), "identity %d %d %d", k, c, i);

        /* a turned, moved eye with a lopsided frustum, against the plain long way round */
        {
            const Mat E = turn(0.3 * sin(k * 2.1), 0.2 * cos(k), 0.4, -0.2, 0.1, 1, 1, 1);
            for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) eye.from_camera[i * 4 + j] = (float)E.m[i][j];
            eye.tan_left = -1.2f; eye.tan_right = 0.8f; eye.tan_up = 0.9f; eye.tan_down = -1.1f;
            dah_vr_eye_columns((const float (*)[4])m, &p, &eye, got);
            for (int j = 0; j < 4; j++) {
                const Mat ve = mul(view, E);
                v[j] = point[0] * ve.m[0][j] + point[1] * ve.m[1][j] + point[2] * ve.m[2][j] + ve.m[3][j];
            }
            a[0] = ((-v[0] / v[2]) - (-1.2)) / 2.0 * 2 - 1;          /* across the frustum, -1 left, 1 right */
            a[1] = ((v[1] / v[2]) - (-1.1)) / 2.0 * 2 - 1;
            a[2] = p.p22 + p.p32 / v[2];
            project((const float (*)[4])got, point, b);
            if (v[2] > 0.5) {
                n++;
                CHECK(fabs(b[3] - v[2]) < 1e-3, "w, case %d", k);
                for (int c = 0; c < 3; c++)
                    CHECK(fabs(b[c] / b[3] - a[c]) < 2e-3 * (1 + fabs(a[c])), "turned eye, case %d lane %d: %g for %g", k, c, b[c] / b[3], a[c]);
            }
        }
    }
    CHECK(n > 300, "only %d turned cases were in front", n);
    {
        float m[4][4], l[4][4], r[4][4];
        double a[4], b[4];
        const Mat ahead = turn(0, 0, 0, 0, 0, 1, 1, 1);
        const double at[3] = { 0.5, 0.2, 10 }, nearer[3] = { 0.5, 0.2, 4 }, farther[3] = { 0.5, 0.2, 90 };
        DahVrEye eye;

        columns(flat, m);
        CHECK(!dah_vr_uses_projection((const float (*)[4])m, &p), "a flat matrix");
        columns(mul(ahead, P), m);
        dah_vr_side_by_side_eye(&p, 0, 0.2f, 10, &eye); dah_vr_eye_columns((const float (*)[4])m, &p, &eye, l);
        dah_vr_side_by_side_eye(&p, 1, 0.2f, 10, &eye); dah_vr_eye_columns((const float (*)[4])m, &p, &eye, r);
        project((const float (*)[4])l, at, a); project((const float (*)[4])r, at, b);
        CHECK(fabs(a[0] / a[3] - b[0] / b[3]) < 1e-5, "meets at the convergence depth");
        project((const float (*)[4])l, nearer, a); project((const float (*)[4])r, nearer, b);
        CHECK(a[0] / a[3] > b[0] / b[3], "nearer: further right in the left eye");
        project((const float (*)[4])l, farther, a); project((const float (*)[4])r, farther, b);
        CHECK(a[0] / a[3] < b[0] / b[3], "farther: further left in the left eye");

        /* the virtual screen: a point of the picture is where a thing at that depth would be */
        for (int e = 0; e < 2; e++) {
            const double thing[3] = { 1.1, -0.7, 6 };
            float row[3][4];
            double t[3];
            columns(mul(ahead, P), m);
            project((const float (*)[4])m, thing, a);
            dah_vr_side_by_side_eye(&p, e, 0.3f, 0, &eye);
            eye.from_camera[13] = 0.05f;
            dah_vr_eye_columns((const float (*)[4])m, &p, &eye, l);
            project((const float (*)[4])l, thing, b);
            dah_vr_screen_rows(&p, &eye, 6, row);
            for (int k = 0; k < 3; k++)
                t[k] = row[k][0] * a[0] / a[3] + row[k][1] * a[1] / a[3] + row[k][2];
            CHECK(fabs(t[0] / t[2] - b[0] / b[3]) < 1e-5 && fabs(t[1] / t[2] - b[1] / b[3]) < 1e-5
                  && fabs(t[2] - 6) < 1e-5, "virtual screen, eye %d", e);
        }
    }
    printf(s_failed ? "%d checks failed\n" : "vr_math_test: ok (%d turned cases)\n", s_failed ? s_failed : n);
    return s_failed != 0;
}
