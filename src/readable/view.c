/*
 * The view: visibility tests against the camera's frustum. First found under
 * the zap gun's arc (each piece of the arc is tested before it is drawn).
 */
#include "readable.h"

#include <string.h>

typedef struct { float x, y, z, radius; } Sphere;

/* The view's frustum, as far as the sphere test reads it: near and far
 * distances along view z, and four side planes stored by axis (the x
 * coefficients of all four, then the y ones, then the z ones). */
typedef struct {
    uint8_t unknown_0x000[0x108];
    float   near_z;              /* +0x108 */
    float   far_z;               /* +0x10C */
    uint8_t unknown_0x110[0x7C];
    float   planes_x[4];         /* +0x18C */
    float   planes_y[4];         /* +0x19C */
    float   planes_z[4];         /* +0x1AC */
} ViewFrustum;
_Static_assert(offsetof(ViewFrustum, near_z) == 0x108, "ViewFrustum.near_z");
_Static_assert(offsetof(ViewFrustum, planes_x) == 0x18C, "ViewFrustum.planes_x");
_Static_assert(offsetof(ViewFrustum, planes_z) == 0x1AC, "ViewFrustum.planes_z");

enum {
    SPHERE_CROSSES_NEAR = 1,     /* reaches past the near distance */
    SPHERE_PARTLY_OUT   = 2,     /* crosses a side plane or the far distance */
};

#define SCALAR_SQRT_VA        0x000D4160u
#define VEC3_TRANSFORM_POINT_VA 0x000D68C0u
#define VEC4_SCALE_VA         0x000D4A50u
#define VEC4_ADD_SCALED_VA    0x000D4B60u

/* 0x000DFED0: put a sphere into view space and test it. The radius is
 * scaled by the length of the matrix's first row. Returns 0 when the sphere
 * is wholly outside (past near or far, or behind a side plane); otherwise 1,
 * with `flags` saying how it straddles. `out` gets the view-space sphere.
 * The original leaves far - z and near - z in its first two argument slots;
 * `frame` is its esp after the prologue (where its calls go out from). */
static int frustum_sphere_test(const ViewFrustum *v, uint32_t v_va, uint32_t sphere_va,
                               uint32_t matrix_va, Sphere *out, uint32_t *flags, uint32_t entry)
{
    uint32_t frame = entry - 0x2Cu;
    uint32_t local = entry - 0x10u, planes = entry - 0x20u;
    const float *row0 = GUEST(const float, matrix_va);

    /* scale = |row 0|, squared in SSE */
    float sq = (row0[0] * row0[0] + row0[1] * row0[1]) + row0[2] * row0[2];
    uint32_t bits;
    memcpy(&bits, &sq, 4);
    g_esp = frame;
    guest_call(SCALAR_SQRT_VA, g_ecx, g_edx, 1, &bits);
    float radius = (float)x87_mul(guest_pop_st0(), *GUEST(const float, sphere_va + 12u));
    *GUEST(float, entry - 4u) = radius;
    g_esp = frame;
    guest_call(VEC3_TRANSFORM_POINT_VA, local, sphere_va, 1, &matrix_va);

    const Sphere *s = GUEST(const Sphere, local);        /* x, y, z, then the radius just stored */
    *out = *s;
    g_eax = GUEST_U32(entry - 4u);       /* the original loads the radius through eax */
    *flags = 0;
    float to_near = v->near_z - out->z, to_far = v->far_z - out->z;
    *GUEST(float, entry + 8u) = to_near;
    *GUEST(float, entry + 4u) = to_far;
    if (to_near > out->radius)
        return 0;
    if (0.0f - out->radius > to_far)
        return 0;

    /* the signed distance to each side plane, all four at once */
    uint32_t xyz[3];
    memcpy(xyz, out, 12);
    g_esp = frame;
    guest_call(VEC4_SCALE_VA, planes, v_va + (uint32_t)offsetof(ViewFrustum, planes_x), 1, &xyz[0]);
    g_esp = frame;
    guest_call(VEC4_ADD_SCALED_VA, planes, v_va + (uint32_t)offsetof(ViewFrustum, planes_y), 1, &xyz[1]);
    g_esp = frame;
    guest_call(VEC4_ADD_SCALED_VA, planes, v_va + (uint32_t)offsetof(ViewFrustum, planes_z), 1, &xyz[2]);
    const float *d = GUEST(const float, planes);

    float neg_r = 0.0f - out->radius;
    for (int i = 0; i < 4; i++)
        if (neg_r > d[i])
            return 0;
    for (int i = 0; i < 4; i++)
        if (out->radius > d[i]) {
            *flags |= SPHERE_PARTLY_OUT;
            break;
        }
    if (to_near > 0.0f - out->radius)
        *flags |= SPHERE_CROSSES_NEAR;
    if (to_far > 0.0f - out->radius)
        *flags |= SPHERE_PARTLY_OUT;
    return 1;
}

void view_glue_frustum_sphere_test(void)
{
    uint32_t entry = g_esp;
    uint32_t sphere = guest_arg(0), matrix = guest_arg(1), out = guest_arg(2), flags = guest_arg(3);
    int r = frustum_sphere_test(GUEST(const ViewFrustum, g_ecx), g_ecx, sphere, matrix,
                                GUEST(Sphere, out), GUEST(uint32_t, flags), entry);
    g_esp = entry;
    g_eax = (g_eax & 0xFFFFFF00u) | (uint32_t)r;
    guest_return(16);
}

int view_writes_frustum_sphere_test(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(2), sizeof(Sphere));
    return add_write_range(out, max, n, guest_arg(3), 4);
}
