/*
 * src/dah_xr_math.h against a computation that shares nothing with it: points are placed in
 * the player's room, moved into the eye by quaternion algebra (q* v q, no matrices), projected
 * with OpenXR's own fov definition, and must land where the game's convention puts them.
 *
 *   cmake -S tests/xr_math -B /tmp/xr_math && cmake --build /tmp/xr_math && ctest --test-dir /tmp/xr_math
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dah_xr_math.h"

static int checks, failed;

static void near_(const char *what, double got, double want, double tol)
{
    checks++;
    if (!(fabs(got - want) <= tol)) {
        failed++;
        printf("FAIL %s: got %.6f, want %.6f\n", what, got, want);
    }
}

typedef struct { double w, x, y, z; } Q;

static Q mul(Q a, Q b)
{
    return (Q){ a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
                a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
                a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w };
}
static Q conj_(Q q) { return (Q){ q.w, -q.x, -q.y, -q.z }; }
static Q axis(double x, double y, double z, double deg)
{
    double h = deg * M_PI / 360.0, n = sqrt(x * x + y * y + z * z);
    return (Q){ cos(h), sin(h) * x / n, sin(h) * y / n, sin(h) * z / n };
}
/* room point -> eye, OpenXR axes, metres */
static void into_eye(Q q, const double p[3], const double v[3], double out[3])
{
    Q r = mul(mul(conj_(q), (Q){ 0, v[0] - p[0], v[1] - p[1], v[2] - p[2] }), q);
    out[0] = r.x; out[1] = r.y; out[2] = r.z;
}

static DahXrPose pose(Q q, double x, double y, double z)
{
    return (DahXrPose){ (float)q.x, (float)q.y, (float)q.z, (float)q.w, (float)x, (float)y, (float)z };
}

static void apply(const float *m, const double g[3], double out[3])     /* v' = v * M */
{
    int j;
    for (j = 0; j < 3; j++)
        out[j] = g[0] * m[j] + g[1] * m[4 + j] + g[2] * m[8 + j] + m[12 + j];
}

static double rnd(double a, double b) { return a + (b - a) * rand() / RAND_MAX; }

static void by_hand(void)
{
    DahVrEye e;
    double g[3], o[3];
    DahXrPose p;
    int i;

    /* Head where the camera is: nothing moves. */
    p = pose(axis(0, 1, 0, 0), 0, 0, 0);
    dah_xr_eye(&p, -0.7f, 0.7f, 0.7f, -0.7f, 3.0f, &e);
    for (i = 0; i < 16; i++)
        near_("identity", e.from_camera[i], i % 5 == 0, 1e-6);

    /* The right eye is 0.03 m to the right; at 100 units a metre a point straight ahead is
     * then 3 units to its left, which in the game is +x. */
    p = pose(axis(0, 1, 0, 0), 0.03, 0, 0);
    dah_xr_eye(&p, -0.7f, 0.7f, 0.7f, -0.7f, 100.0f, &e);
    g[0] = 0; g[1] = 0; g[2] = 50;
    apply(e.from_camera, g, o);
    near_("right eye x", o[0], 3, 1e-5); near_("right eye y", o[1], 0, 1e-5); near_("right eye z", o[2], 50, 1e-5);

    /* Head turned 90 degrees left (+ about OpenXR's y): what was at the left is ahead. */
    p = pose(axis(0, 1, 0, 90), 0, 0, 0);
    dah_xr_eye(&p, -0.7f, 0.7f, 0.7f, -0.7f, 1.0f, &e);
    g[0] = 5; g[1] = 0; g[2] = 0;
    apply(e.from_camera, g, o);
    near_("turn left x", o[0], 0, 1e-5); near_("turn left z", o[2], 5, 1e-5);

    /* Looking up 90 degrees: what was above is ahead. Leaning forward 1 m: nearer. */
    p = pose(axis(1, 0, 0, 90), 0, 0, 0);
    dah_xr_eye(&p, -0.7f, 0.7f, 0.7f, -0.7f, 1.0f, &e);
    g[0] = 0; g[1] = 5; g[2] = 0;
    apply(e.from_camera, g, o);
    near_("look up z", o[2], 5, 1e-5);
    p = pose(axis(1, 0, 0, 0), 0, 0, -1);
    dah_xr_eye(&p, -0.7f, 0.7f, 0.7f, -0.7f, 10.0f, &e);
    g[1] = 0; g[2] = 50;
    apply(e.from_camera, g, o);
    near_("lean z", o[2], 40, 1e-5);

    /* A lopsided eye keeps its signs. */
    dah_xr_eye(&p, -0.9f, 0.6f, 0.8f, -0.95f, 10.0f, &e);
    near_("tan left", e.tan_left, tan(-0.9), 1e-5); near_("tan right", e.tan_right, tan(0.6), 1e-5);
    near_("tan up", e.tan_up, tan(0.8), 1e-5); near_("tan down", e.tan_down, tan(-0.95), 1e-5);
}

/* Any pose, any lopsided fov: the same picture coordinates (-1..1) both ways. */
static void random_views(void)
{
    int n, k;
    for (n = 0; n < 2000; n++) {
        Q q = axis(rnd(-1, 1), rnd(-1, 1), rnd(-1, 1) + 1e-3, rnd(-180, 180));
        double p[3] = { rnd(-2, 2), rnd(-2, 2), rnd(-2, 2) }, u = rnd(0.5, 200);
        double al = rnd(-1.1, -0.3), ar = rnd(0.3, 1.1), au = rnd(0.3, 1.1), ad = rnd(-1.1, -0.3);
        DahXrPose xp = pose(q, p[0], p[1], p[2]);
        DahVrEye e;
        dah_xr_eye(&xp, (float)al, (float)ar, (float)au, (float)ad, (float)u, &e);
        for (k = 0; k < 5; k++) {
            double v[3] = { rnd(-9, 9), rnd(-9, 9), rnd(-9, 9) }, x[3], g[3], o[3];
            double tx, ty, want_x, want_y, got_x, got_y;
            into_eye(q, p, v, x);
            if (x[2] > -0.5)
                continue;                               /* behind the eye */
            tx = x[0] / -x[2]; ty = x[1] / -x[2];        /* OpenXR: -z ahead, x right */
            want_x = 2 * (tx - tan(al)) / (tan(ar) - tan(al)) - 1;
            want_y = 2 * (ty - tan(ad)) / (tan(au) - tan(ad)) - 1;
            /* the same room point as the game holds it: x left, z ahead, game units */
            g[0] = -v[0] * u; g[1] = v[1] * u; g[2] = -v[2] * u;
            apply(e.from_camera, g, o);
            near_("depth", o[2] / u, -x[2], 1e-4);
            got_x = 2 * (-o[0] / o[2] - e.tan_left) / (e.tan_right - e.tan_left) - 1;
            got_y = 2 * (o[1] / o[2] - e.tan_down) / (e.tan_up - e.tan_down) - 1;
            near_("picture x", got_x, want_x, 2e-3 * (1 + fabs(want_x)));
            near_("picture y", got_y, want_y, 2e-3 * (1 + fabs(want_y)));
        }
    }
}

static void recentre(void)
{
    int n;
    for (n = 0; n < 500; n++) {
        double yaw = rnd(-179, 179), pitch = rnd(-80, 80), roll = rnd(-40, 40), d;
        Q q = mul(mul(axis(0, 1, 0, yaw), axis(1, 0, 0, pitch)), axis(0, 0, 1, roll));
        DahXrPose h = pose(q, 1, 2, 3), at, back, inv;
        dah_xr_upright(&h, &at);
        near_("upright x", at.qx, 0, 0); near_("upright z", at.qz, 0, 0);
        d = 2 * atan2(at.qy, at.qw) * 180 / M_PI - yaw;
        near_("yaw kept", remainder(d, 360), 0, 1e-2);
        near_("place", at.px + at.py * 10 + at.pz * 100, 321, 1e-4);
        /* seen from the new origin the head is at 0 with only pitch and roll left */
        inv = pose(axis(0, 1, 0, -yaw), 0, 0, 0);
        dah_xr_compose(&inv, &(DahXrPose){ h.qx, h.qy, h.qz, h.qw, 0, 0, 0 }, &back);
        {
            Q w = mul(axis(1, 0, 0, pitch), axis(0, 0, 1, roll));
            near_("rest", fabs(back.qx * w.x + back.qy * w.y + back.qz * w.z + back.qw * w.w), 1, 1e-5);
        }
    }
    /* Straight up and straight down keep the body's direction. */
    for (n = -1; n <= 1; n += 2) {
        DahXrPose h = pose(mul(axis(0, 1, 0, 30), axis(1, 0, 0, 90.0 * n)), 0, 0, 0), at;
        dah_xr_upright(&h, &at);
        near_("pole", 2 * atan2(at.qy, at.qw) * 180 / M_PI, 30, 0.1);
    }
}

int main(void)
{
    srand(1);
    by_hand();
    random_views();
    recentre();
    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
