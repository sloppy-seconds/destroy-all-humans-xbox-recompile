/*
 * The view: visibility tests against the camera's frustum. First found under
 * the zap gun's arc (each piece of the arc is tested before it is drawn).
 */
#include "readable.h"
#include "types/camera.h"

#include <stdbool.h>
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

/* ------------------------------------------------- is a box in view? */

#define VEC3_LENGTH_OF_VA     0x000D4E40u   /* registers: v; result on the x87 */
#define VEC3_SCALE_TO_VA      0x000D4A10u   /* registers: out, v; (float) */
#define VEC3_ADD_TO_VA        0x000D47B0u   /* registers: out, v: out += v */
#define VEC3_SUB_TO_VA        0x000D4820u   /* registers: out, a; (b): out = a - b */
#define BOX_TO_VIEW_VA        0x000D7490u   /* thiscall (out, matrix) */

/* A box in view space: which way each of its edges runs, half its length along each, and its
 * centre, kept one coordinate beside each edge (x with the first, y with the second ...). */
typedef struct { ViewVec3 along; float centre; } BoxEdge;
typedef struct { BoxEdge edges[3]; float half[3]; } ViewBox;
_Static_assert(sizeof(ViewBox) == 0x3C, "ViewBox layout");

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t  unknown_0x000[0x14];
    ViewVec3 normal;             /* +0x014 */
    float    far_x, far_y, far_z;    /* +0x020  a corner of the far rectangle */
    ViewVec3 to_far;             /* +0x02C */
    ViewVec3 face;               /* +0x038 */
    ViewVec3 row;                /* +0x044 */
    uint8_t  unknown_0x050[0x0C];
    ViewBox  box;                /* +0x05C */
    uint8_t  unknown_0x098[0x0C];
    ViewVec3 far_middle;         /* +0x0A4 */
    ViewVec3 centre;             /* +0x0B0 */
    uint8_t  unknown_0x0BC[0x50];
    float    distances[4];       /* +0x10C */
} BoxTestFrame;
_Static_assert(offsetof(BoxTestFrame, box) == 0x05C, "BoxTestFrame layout");
_Static_assert(offsetof(BoxTestFrame, far_middle) == 0x0A4, "BoxTestFrame layout");
_Static_assert(offsetof(BoxTestFrame, distances) == 0x10C, "BoxTestFrame layout");
_Static_assert(sizeof(BoxTestFrame) == 0x11C, "BoxTestFrame layout");

static uint32_t view_float_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

static float view_abs(float v) { return v >= 0.0f ? v : 0.0f - v; }

/* One coordinate c of the centre in view space: ((m1c y + m2c z) + x m0c) + m3c, on the x87. */
static float sphere_centre_across(const Sphere *s, const ViewMat4 *m, int column)
{
    const double yz = x87_add(x87_mul(m->m[1][column], s->y), x87_mul(m->m[2][column], s->z));
    return (float)x87_add(x87_add(yz, x87_mul(s->x, m->m[0][column])), m->m[3][column]);
}

/* The object's bounding sphere against the frustum: false when it is wholly outside, else
 * `flags` says whether it crosses the near distance, and a side plane or the far distance. */
static bool box_sphere_test(uint32_t view_va, const Sphere *sphere, const ViewMat4 *m, uint32_t *flags,
                            uint32_t frame_va)
{
    static const uint32_t rows[2] = { offsetof(ViewFrustum, planes_y), offsetof(ViewFrustum, planes_z) };
    const uint32_t distances_va = frame_va + (uint32_t)offsetof(BoxTestFrame, distances);
    const ViewFrustum *v = GUEST(const ViewFrustum, view_va);
    BoxTestFrame *f = GUEST(BoxTestFrame, frame_va);
    float z, radius, to_near, to_far;
    uint32_t centre[3];

    f->row = (ViewVec3){ m->m[0][0], m->m[0][1], m->m[0][2] };
    guest_thiscall(VEC3_LENGTH_OF_VA, frame_va + (uint32_t)offsetof(BoxTestFrame, row), 0, NULL);
    z = ((m->m[1][2] * sphere->y + m->m[2][2] * sphere->z) + sphere->x * m->m[0][2]) + m->m[3][2];
    radius = sphere->radius * (float)guest_pop_st0();
    to_near = v->near_z - z;
    to_far = v->far_z - z;
    if (to_near > radius || 0.0f - radius > to_far)
        return false;

    centre[0] = view_float_bits(sphere_centre_across(sphere, m, 0));
    centre[1] = view_float_bits(sphere_centre_across(sphere, m, 1));
    centre[2] = view_float_bits(z);
    guest_call(VEC4_SCALE_VA, distances_va, view_va + (uint32_t)offsetof(ViewFrustum, planes_x), 1, &centre[0]);
    guest_call(VEC4_ADD_SCALED_VA, distances_va, view_va + rows[0], 1, &centre[1]);
    guest_call(VEC4_ADD_SCALED_VA, distances_va, view_va + rows[1], 1, &centre[2]);
    for (int i = 0; i < 4; i++)
        if (0.0f - radius > f->distances[i])
            return false;
    *flags = 0;
    for (int i = 0; i < 4; i++)
        if (radius > f->distances[i])
            *flags = SPHERE_PARTLY_OUT;
    if (to_near > 0.0f - radius)
        *flags |= SPHERE_CROSSES_NEAR;
    if (radius > to_far)
        *flags |= SPHERE_PARTLY_OUT;
    return true;
}

/* How far a box reaches from its centre along a direction, from the three edges' (absolute)
 * lengths along it. */
static float box_reach(const ViewBox *box, const float along[3])
{
    return (view_abs(along[2]) * box->half[2] + view_abs(along[1]) * box->half[1]) + view_abs(along[0]) * box->half[0];
}

/* Whether a box is wholly on the outside of a side plane whose normal has a depth part and one
 * other part, for axis 0 (left and right) or 1 (top and bottom). */
static bool box_outside_plane(const ViewBox *box, int axis, float across, float depth)
{
    const float centre = across * box->edges[axis].centre + depth * box->edges[2].centre;
    float along[3];
    for (int i = 0; i < 3; i++) {
        const ViewVec3 *edge = &box->edges[i].along;
        along[i] = across * (axis == 0 ? edge->x : edge->y) + depth * edge->z;
    }
    return centre > box_reach(box, along);
}

/* The frustum is the same on both sides, so two of its planes give all four. The nearest depth
 * asked for is the eye's, not the near distance (kept). */
static bool box_outside_planes(const ViewBox *box, const ViewFrustum *v)
{
    const float x = 0.0f - v->planes_x[0], x_depth = 0.0f - v->planes_z[0];
    const float y = 0.0f - v->planes_y[1], y_depth = 0.0f - v->planes_z[1];
    const float depths[3] = { box->edges[0].along.z, box->edges[1].along.z, box->edges[2].along.z };
    const float reach = box_reach(box, depths), centre = box->edges[2].centre;

    return box_outside_plane(box, 1, y, y_depth) || box_outside_plane(box, 0, x, x_depth)
        || box_outside_plane(box, 1, 0.0f - y, y_depth) || box_outside_plane(box, 0, 0.0f - x, x_depth)
        || 0.0f - reach > centre || centre > reach + v->far_z;
}

/* Whether the whole frustum is in front of one face of the box, whose outward normal is n:
 *   n . (far_middle - middle of the face) > max(|n.x| far_x + |n.y| far_y, max(n.z, 0) far_z)
 * the right side being how far the far corners, or the eye, reach back from far_middle. */
static bool frustum_beyond_face(uint32_t frame_va, ViewVec3 n, float half)
{
    const uint32_t face_va = frame_va + (uint32_t)offsetof(BoxTestFrame, face);
    const uint32_t to_far_va = frame_va + (uint32_t)offsetof(BoxTestFrame, to_far);
    const uint32_t half_bits = view_float_bits(half);
    BoxTestFrame *f = GUEST(BoxTestFrame, frame_va);
    float corner, eye;

    f->normal = n;
    guest_call(VEC3_SCALE_TO_VA, face_va, frame_va + (uint32_t)offsetof(BoxTestFrame, normal), 1, &half_bits);
    guest_call(VEC3_ADD_TO_VA, face_va, frame_va + (uint32_t)offsetof(BoxTestFrame, centre), 0, NULL);
    corner = view_abs(n.y) * f->far_y + view_abs(n.x) * f->far_x;
    eye = f->far_z * (0.0f > n.z ? 0.0f : n.z);
    guest_call(VEC3_SUB_TO_VA, to_far_va, frame_va + (uint32_t)offsetof(BoxTestFrame, far_middle), 1, &face_va);
    return (f->to_far.z * n.z + f->to_far.y * n.y) + f->to_far.x * n.x > (eye > corner ? eye : corner);
}

static bool frustum_beyond_box(uint32_t frame_va, const ViewFrustum *v)
{
    BoxTestFrame *f = GUEST(BoxTestFrame, frame_va);
    const ViewBox box = f->box;

    f->centre = (ViewVec3){ box.edges[0].centre, box.edges[1].centre, box.edges[2].centre };
    f->far_middle = (ViewVec3){ 0.0f, 0.0f, v->far_z };
    f->far_x = ((0.0f - v->planes_z[0]) * v->far_z) / (0.0f - v->planes_x[0]);
    f->far_y = ((0.0f - v->planes_z[1]) * v->far_z) / (0.0f - v->planes_y[1]);
    f->far_z = v->far_z;
    for (int i = 0; i < 3; i++) {
        const ViewVec3 n = box.edges[i].along;
        if (frustum_beyond_face(frame_va, n, box.half[i])
            || frustum_beyond_face(frame_va, (ViewVec3){ 0.0f - n.x, 0.0f - n.y, 0.0f - n.z }, box.half[i]))
            return true;
    }
    return false;
}

/* 0x000DF0E0: is a drawn thing in view? Its bounding sphere is tried first; only when that
 * straddles the edge of the picture is its oriented box tried against the frustum, by looking
 * for a plane between the two: the frustum's sides, then the box's faces. `flags` is left alone
 * when the sphere alone says no. The frustum has to be symmetrical left to right and top to
 * bottom: a view with an off-centre projection would be cut wrongly. */
static bool frustum_box_test(uint32_t view_va, uint32_t box_va, uint32_t sphere_va, uint32_t matrix_va,
                             uint32_t *flags, uint32_t frame_va)
{
    const uint32_t arguments[2] = { frame_va + (uint32_t)offsetof(BoxTestFrame, box), matrix_va };
    const ViewFrustum *v = GUEST(const ViewFrustum, view_va);

    if (!box_sphere_test(view_va, GUEST(const Sphere, sphere_va), GUEST(const ViewMat4, matrix_va), flags, frame_va))
        return false;
    if (*flags == 0)
        return true;
    guest_thiscall(BOX_TO_VIEW_VA, box_va, 2, arguments);
    return !box_outside_planes(&GUEST(const BoxTestFrame, frame_va)->box, v) && !frustum_beyond_box(frame_va, v);
}

/* thiscall (box, sphere, matrix, flags out); al. */
void view_glue_frustum_box_test(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(BoxTestFrame);
    const uint32_t box = guest_arg(0), sphere = guest_arg(1), matrix = guest_arg(2), flags = guest_arg(3);
    bool in_view;
    g_esp = frame;
    in_view = frustum_box_test(g_ecx, box, sphere, matrix, GUEST(uint32_t, flags), frame);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (in_view ? 1u : 0u);
    guest_return(16);
}

int view_writes_frustum_box_test(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(3), sizeof(uint32_t));
}

/* 0x001A7480: append one 0x18-byte record, kind 0x11801, to a draw list.
 * The record holds the list's previous head, two values taken from a pair
 * (`pair`), and two caller values. The list's head is pointed at the new
 * record's start slot and its write position moves past the record. Returns
 * the new write position (eax). No bounds check (kept): the caller sized the
 * list. What the record is for is not yet known -- name its fields when it is. */
#define DRAW_RECORD_11801 0x11801u

typedef struct {
    uint32_t kind;               /* +0x00 */
    uint32_t previous_head;      /* +0x04  the list's head before this record */
    uint32_t arg_a;              /* +0x08 */
    uint32_t pair_first;         /* +0x0C */
    uint32_t pair_second;        /* +0x10 */
    uint32_t arg_b;              /* +0x14 */
} DrawRecord11801;
_Static_assert(sizeof(DrawRecord11801) == 0x18, "DrawRecord11801 layout");

typedef struct {
    uint32_t head;               /* +0x00 */
    uint32_t write_position;     /* +0x04  where the next record goes */
} DrawList;

static uint32_t draw_list_append_11801(DrawList *list, const uint32_t pair[2], uint32_t arg_a, uint32_t arg_b)
{
    uint32_t head = list->head;
    uint32_t first = pair[0], second = pair[1];
    DrawRecord11801 *rec = GUEST(DrawRecord11801, list->write_position);

    rec->pair_first = first;
    rec->arg_a = arg_a;
    rec->pair_second = second;
    rec->arg_b = arg_b;
    rec->kind = DRAW_RECORD_11801;
    rec->previous_head = head;
    list->write_position += (uint32_t)sizeof(DrawRecord11801);
    return list->write_position;
}

void view_glue_draw_list_append_11801(void)
{
    /* arguments: pair, list, arg_a, arg_b (cdecl) */
    g_eax = draw_list_append_11801(GUEST(DrawList, guest_arg(1)), GUEST(const uint32_t, guest_arg(0)),
                                   guest_arg(2), guest_arg(3));
    guest_return(0);
}

int view_writes_draw_list_append_11801(GuestRange *out, int max)
{
    uint32_t list = guest_arg(1);
    int n = add_write_range(out, max, 0, list, (uint32_t)sizeof(DrawList));
    return add_write_range(out, max, n, GUEST_U32(list + 4u), (uint32_t)sizeof(DrawRecord11801));
}

/* 0x000E1660: project a world point onto the screen. The point goes through the
 * view's matrix; when it is in front of the near distance the answer is true and
 * the screen position is
 *   ndc_x = (-1 / scale_x) * x / z        ndc_y = y / z * (-1 / scale_y)
 *   screen_x = (width / 2) * (ndc_x + 1)  screen_y = (ndc_y + 1) * (height / 2)
 * (SSE single precision, widths halved as signed integers); otherwise the screen
 * position is (0, 0) and the answer false. */
#define NEG_ONE_VA 0x002262E8u

typedef struct {
    uint8_t  unknown_0x00[0x50];
    float    world_to_view[16];  /* +0x50 */
    uint8_t  unknown_0x90[0x100 - 0x90];
    float    scale_x;            /* +0x100 */
    float    scale_y;            /* +0x104 */
    float    near_z;             /* +0x108 */
    uint8_t  unknown_0x10C[0x228 - 0x10C];
    int32_t  viewport_width;     /* +0x228 */
    int32_t  viewport_height;    /* +0x22C */
} ProjectingView;
_Static_assert(offsetof(ProjectingView, world_to_view) == 0x50, "ProjectingView layout");
_Static_assert(offsetof(ProjectingView, scale_x) == 0x100, "ProjectingView layout");
_Static_assert(offsetof(ProjectingView, near_z) == 0x108, "ProjectingView layout");
_Static_assert(offsetof(ProjectingView, viewport_width) == 0x228, "ProjectingView layout");

static bool view_project_point(const ProjectingView *v, uint32_t v_va, uint32_t point_va,
                               float screen[2], uint32_t local)
{
    uint32_t matrix_va = v_va + (uint32_t)offsetof(ProjectingView, world_to_view);
    const float *p = GUEST(const float, local);
    float neg_one = *GUEST(const float, NEG_ONE_VA);
    float inv_z, ndc_x, ndc_y;

    guest_call(VEC3_TRANSFORM_POINT_VA, local, point_va, 1, &matrix_va);
    if (!(p[2] > v->near_z)) {
        screen[0] = 0.0f;
        screen[1] = 0.0f;
        return false;
    }
    inv_z = 1.0f / p[2];
    ndc_x = ((neg_one / v->scale_x) * p[0]) * inv_z;
    ndc_y = (p[1] * inv_z) * (neg_one / v->scale_y);
    screen[0] = (float)(v->viewport_width >> 1) * (ndc_x + 1.0f);
    screen[1] = (ndc_y + 1.0f) * (float)(v->viewport_height >> 1);
    return true;
}

void view_glue_project_point(void)
{
    uint32_t entry = g_esp, out = guest_arg(0), point = guest_arg(1);
    /* the view-space copy of the point is a local of the original, below its pushes */
    g_esp = entry - 0x10u;
    bool in_front = view_project_point(GUEST(const ProjectingView, g_ecx), g_ecx, point,
                                       GUEST(float, out), entry - 0xCu);
    g_esp = entry;
    g_eax = (out & ~0xFFu) | (in_front ? 1u : 0u);
    guest_return(8);
}

int view_writes_project_point(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), 2 * sizeof(float));
}

/* 0x001A7800: build the two-body direction record of a pair of bodies for a
 * direction L (the frame's third row). Into `out` (two four-lane rows):
 *   first  = L turned by body 1's axes, or L itself when body 1's flag is set
 *   second = -L turned by body 2's axes, or -L itself when body 2's flag is set
 *   (turned: (axis0 L.x + axis1 L.y) + axis2 L.z, lane by lane, SSE)
 * then the weight of the pair in lane 3 of each row (x87, rounded each step):
 *   first.w  = 1 / (sum(first^2 body1.s + second^2 body2.s) + epsilon)
 *   second.w = -((((f1.z f0.z) + (f1.y f0.y)) + f1.x f0.x) * pair weight)
 * with f0, f1 the frame's first two rows. The draw list gets the one-dword
 * record 0x4040C and its head moves to the end of `out`. Returns out. */
#define ONE_VA            0x00225C28u
#define PAIR_EPSILON_VA   0x00240448u
#define SIGN_MASK_VA      0x00230E30u
#define DRAW_RECORD_4040C 0x0004040Cu

typedef struct { float v[4]; } VecLanes;
typedef struct { VecLanes row[3]; } FrameRows;            /* row 2 is the direction */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint8_t  keep_direction;     /* +0x0C */
    uint8_t  unknown_0x0D[0x30 - 0x0D];
    VecLanes inverse_mass;       /* +0x30 */
    uint8_t  unknown_0x40[0x50 - 0x40];
    VecLanes axis[3];            /* +0x50 */
} PairBody;
_Static_assert(offsetof(PairBody, keep_direction) == 0x0C, "PairBody layout");
_Static_assert(offsetof(PairBody, inverse_mass) == 0x30, "PairBody layout");
_Static_assert(offsetof(PairBody, axis) == 0x50, "PairBody layout");
typedef struct { uint32_t body[2]; uint32_t unknown_0x08; float weight; } PairBodies;
_Static_assert(offsetof(PairBodies, weight) == 0x0C, "PairBodies layout");
typedef struct { VecLanes row[2]; } PairRecord;

static VecLanes lanes_negate(VecLanes a)
{
    const uint32_t *mask = GUEST(const uint32_t, SIGN_MASK_VA);
    uint32_t bits[4];
    for (int i = 0; i < 4; i++) {
        memcpy(&bits[i], &a.v[i], sizeof bits[i]);
        bits[i] ^= mask[i];
    }
    memcpy(&a, bits, sizeof a);
    return a;
}

static VecLanes lanes_turn(const PairBody *b, VecLanes d)
{
    VecLanes r;
    for (int i = 0; i < 4; i++)
        r.v[i] = (b->axis[0].v[i] * d.v[0] + b->axis[1].v[i] * d.v[1]) + b->axis[2].v[i] * d.v[2];
    return r;
}

static uint32_t pair_record_build(const FrameRows *f, const PairBodies *pb, DrawList *list, uint32_t out_va)
{
    const PairBody *b0 = GUEST(const PairBody, pb->body[0]), *b1 = GUEST(const PairBody, pb->body[1]);
    PairRecord *out = GUEST(PairRecord, out_va);
    VecLanes dir = f->row[2], sum;
    float s, w;

    out->row[0] = b0->keep_direction ? dir : lanes_turn(b0, dir);
    out->row[1] = b1->keep_direction ? lanes_negate(dir) : lanes_turn(b1, lanes_negate(dir));
    for (int i = 0; i < 4; i++)
        sum.v[i] = out->row[0].v[i] * out->row[0].v[i] * b0->inverse_mass.v[i]
                 + out->row[1].v[i] * out->row[1].v[i] * b1->inverse_mass.v[i];
    s = sum.v[2] + (sum.v[1] + sum.v[0]);
    out->row[0].v[3] = (float)x87_div(*GUEST(const float, ONE_VA), x87_add(s, *GUEST(const float, PAIR_EPSILON_VA)));
    w = (float)x87_add(x87_add(x87_mul(f->row[1].v[2], f->row[0].v[2]), x87_mul(f->row[1].v[1], f->row[0].v[1])),
                       x87_mul(f->row[1].v[0], f->row[0].v[0]));
    out->row[1].v[3] = (float)-x87_mul(w, pb->weight);
    *GUEST(uint32_t, list->write_position) = DRAW_RECORD_4040C;
    list->head = out_va + (uint32_t)sizeof(PairRecord);
    list->write_position += sizeof(uint32_t);
    return out_va;
}

void view_glue_pair_record_build(void)
{
    uint32_t list = guest_arg(2);
    g_eax = pair_record_build(GUEST(const FrameRows, guest_arg(0)), GUEST(const PairBodies, guest_arg(1)),
                              GUEST(DrawList, list), GUEST_U32(list));
    guest_return(0);
}

int view_writes_pair_record_build(GuestRange *out, int max)
{
    uint32_t list = guest_arg(2);
    int n = add_write_range(out, max, 0, list, sizeof(DrawList));
    n = add_write_range(out, max, n, GUEST_U32(list), sizeof(PairRecord));
    return add_write_range(out, max, n, GUEST_U32(list + (uint32_t)offsetof(DrawList, write_position)), sizeof(uint32_t));
}

/* ------------------------------------------------- a vector mixed by mode */

/* The source of the mix (ecx): two mode words (1 selects a case), a vector for
 * case A, a base vector for case B, and the fallback vector for the rest. */
typedef struct {
    uint32_t mode_a;             /* +0x00 */
    uint32_t mode_b;             /* +0x04 */
    uint8_t  unknown_0x08[0x18];
    VecLanes case_a;             /* +0x20 */
    uint8_t  unknown_0x30[0xA0 - 0x30];
    VecLanes base;               /* +0xA0 */
    uint8_t  unknown_0xB0[0x130 - 0xB0];
    VecLanes fallback;           /* +0x130 */
} MixSource;
_Static_assert(offsetof(MixSource, case_a) == 0x20, "MixSource layout");
_Static_assert(offsetof(MixSource, base) == 0xA0, "MixSource layout");
_Static_assert(offsetof(MixSource, fallback) == 0x130, "MixSource layout");

/* What the mix writes: the negated input, the mixed vector, the input's lane 3
 * (the weight), and a float that says which case was taken. */
typedef struct {
    VecLanes negated;            /* +0x00 */
    VecLanes result;             /* +0x10 */
    float    weight;             /* +0x20 */
    float    unknown_0x24;       /* +0x24: 1.0 (case A), 0.0 (case B), 0.5 (other) */
} MixResult;
_Static_assert(sizeof(MixResult) == 0x28, "MixResult layout");

/* 0x0016B350: the mix: out.negated = -v and
 * out.weight = v's lane 3; then case A (mode_a == 1) gives the source's case_a;
 * case B (mode_b == 1) gives base + w * (-v), lane by lane, w = v's lane 3; the
 * other case gives the fallback. Reads and writes in the original's order. */
static void mode_mix_vector(MixResult *out, const MixSource *s, const VecLanes *v)
{
    VecLanes neg;
    out->weight = v->v[3];
    neg = lanes_negate(*v);
    out->negated = neg;
    if (s->mode_a == 1) {
        out->result = s->case_a;
        out->unknown_0x24 = 1.0f;
    } else if (s->mode_b == 1) {
        float w = v->v[3];
        for (int i = 0; i < 4; i++)
            out->result.v[i] = s->base.v[i] + w * neg.v[i];
        out->unknown_0x24 = 0.0f;
    } else {
        out->result = s->fallback;
        out->unknown_0x24 = 0.5f;
    }
}

/* Thiscall-like (ecx = the source), ret 12: stack arg 0 unused; arg 1 = the input
 * vector; arg 2 = the result. eax on return is the result pointer. */
void view_glue_mode_mix_vector(void)
{
    uint32_t out = guest_arg(2);
    mode_mix_vector(GUEST(MixResult, out), GUEST(const MixSource, g_ecx),
                    GUEST(const VecLanes, guest_arg(1)));
    g_eax = out;
    guest_return(12);
}

int view_writes_mode_mix_vector(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(2), sizeof(MixResult));
}

/* ---------------------------------------- a pair record that pushes 3 floats */

#define HALF_CONST_225C3C_VA 0x00225C3Cu   /* a float in the image, the k of the lane-3 scale */
#define DRAW_RECORD_4100A    0x0004100Au

typedef struct {
    uint32_t kind;               /* +0x00 */
    float    x;                  /* +0x04 */
    float    y;                  /* +0x08 */
    float    half;               /* +0x0C: 0.5 */
} DrawRecord4100A;
_Static_assert(sizeof(DrawRecord4100A) == 0x10, "DrawRecord4100A layout");

/* 0x001A8050: the pair's direction records for frame f, a variant of
 * pair_record_build. out.row[0] = f.row[0] kept or turned by body 0; out.row[1] =
 * -f.row[0] kept or turned by body 1 (as there); lane 3 of row 0 is (1 / (sum +
 * epsilon)) * k, with the same sum; then the draw list gets the record
 * {0x4100A, -w f.row1.x, -w f.row1.y, 0.5} and its head moves to the end of out;
 * lane 3 of row 1 is -w f.row1.z. w = -weight (the x87 chs). Products and
 * quotients are x87 single precision, rounded to float as stored (kept). */
static uint32_t pair_record_weighted(const FrameRows *f, const PairBodies *pb, DrawList *list, uint32_t out_va)
{
    const PairBody *b0 = GUEST(const PairBody, pb->body[0]), *b1 = GUEST(const PairBody, pb->body[1]);
    PairRecord *out = GUEST(PairRecord, out_va);
    VecLanes dir = f->row[0], sum;
    float s, w, rec_x, rec_y;

    out->row[0] = b0->keep_direction ? dir : lanes_turn(b0, dir);
    out->row[1] = b1->keep_direction ? lanes_negate(dir) : lanes_turn(b1, lanes_negate(dir));
    for (int i = 0; i < 4; i++)
        sum.v[i] = out->row[0].v[i] * out->row[0].v[i] * b0->inverse_mass.v[i]
                 + out->row[1].v[i] * out->row[1].v[i] * b1->inverse_mass.v[i];
    s = sum.v[2] + (sum.v[1] + sum.v[0]);
    out->row[0].v[3] = (float)x87_div(*GUEST(const float, ONE_VA), x87_add(s, *GUEST(const float, PAIR_EPSILON_VA)));

    w = -pb->weight;
    rec_x = (float)x87_mul(w, f->row[1].v[0]);
    rec_y = (float)x87_mul(w, f->row[1].v[1]);
    *GUEST(DrawRecord4100A, list->write_position) = (DrawRecord4100A){ DRAW_RECORD_4100A, rec_x, rec_y, 0.5f };
    list->write_position += (uint32_t)sizeof(DrawRecord4100A);
    list->head = out_va + (uint32_t)sizeof(PairRecord);
    out->row[1].v[3] = (float)x87_mul(w, f->row[1].v[2]);
    out->row[0].v[3] = (float)x87_mul(out->row[0].v[3], *GUEST(const float, HALF_CONST_225C3C_VA));
    return out_va;
}

/* Cdecl, 3 stack arguments, no pops (the original's plain ret); eax = out. */
void view_glue_pair_record_weighted(void)
{
    uint32_t list = guest_arg(2);
    uint32_t out_va = GUEST_U32(list);      /* the list's head: where the record goes */
    g_eax = pair_record_weighted(GUEST(const FrameRows, guest_arg(0)), GUEST(const PairBodies, guest_arg(1)),
                                 GUEST(DrawList, list), out_va);
    guest_return(0);
}

int view_writes_pair_record_weighted(GuestRange *out, int max)
{
    uint32_t list = guest_arg(2);
    const DrawList *l = GUEST(const DrawList, list);
    int n = add_write_range(out, max, 0, list, sizeof(DrawList));
    n = add_write_range(out, max, n, l->head, sizeof(PairRecord));
    return add_write_range(out, max, n, l->write_position, sizeof(DrawRecord4100A));
}

/* 0x001A00C0 / 0x001A0110: append a three-word record (a fixed tag, then two caller values)
 * to a command buffer: the buffer keeps the words in an array (+0xC8) and how many are used
 * (+0xC4); the used count moves on by three. Returns the used count from before. No bounds
 * check (kept). The two routines differ only in the tag. What the commands are for is not
 * yet known. */
#define COMMAND_TAG_C9FCFE2A 0xC9FCFE2Au
#define COMMAND_TAG_571FF221 0x571FF221u

typedef struct { uint32_t tag, value_a, value_b; } CommandRecord;

typedef struct {
    uint8_t  unknown_0x00[0xC4];
    uint32_t used;               /* +0xC4  words used */
    uint32_t words;              /* +0xC8  -> the word array */
} CommandBuffer;
_Static_assert(offsetof(CommandBuffer, used) == 0xC4, "CommandBuffer layout");
_Static_assert(offsetof(CommandBuffer, words) == 0xC8, "CommandBuffer layout");

static uint32_t command_append(CommandBuffer *buffer, uint32_t tag, uint32_t value_a, uint32_t value_b)
{
    uint32_t used = buffer->used;
    CommandRecord *record = GUEST(CommandRecord, buffer->words + used * (uint32_t)sizeof(uint32_t));

    record->tag = tag;
    record->value_a = value_a;
    record->value_b = value_b;
    buffer->used = used + (uint32_t)(sizeof(CommandRecord) / sizeof(uint32_t));
    return used;
}

/* thiscall, (value_a, value_b); ret 8; eax = the used count before */
void view_glue_command_append_c9fcfe2a(void)
{
    g_eax = command_append(GUEST(CommandBuffer, g_ecx), COMMAND_TAG_C9FCFE2A, guest_arg(0), guest_arg(1));
    guest_return(8);
}

void view_glue_command_append_571ff221(void)
{
    g_eax = command_append(GUEST(CommandBuffer, g_ecx), COMMAND_TAG_571FF221, guest_arg(0), guest_arg(1));
    guest_return(8);
}

int view_writes_command_append(GuestRange *out, int max)
{
    const CommandBuffer *buffer = GUEST(const CommandBuffer, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(CommandBuffer, used), sizeof(uint32_t));
    return add_write_range(out, max, n, buffer->words + buffer->used * (uint32_t)sizeof(uint32_t),
                           sizeof(CommandRecord));
}

/* ------------------------------------------------ 3D windows in the interface */

/* A 3D window: a rectangle of the interface that shows a small 3D scene of its own. While it is
 * drawn the shared camera is borrowed: 0x001A02D0 puts the camera's view and projection aside
 * here and its own in place, 0x001A0160 puts them back. */
#define DRAW_QUEUE_GLOBAL_VA    0x00251D6Cu
#define COMMAND_VALUE_VA        0x00233620u    /* 1048576.0f, the depth range of the picture */
#define COMMAND_TAG_END         0x342BF109u
#define ENTRY_POOL_ADD_VA       0x000E7000u    /* thiscall, six arguments */
#define MAT4_COPY_VA            0x000D6100u    /* (out, matrix) in registers */
#define MAT4_IDENTITY_VA        0x000D60A0u    /* (matrix) in a register */
#define DRAW_ENTRY_CAPACITY     0x800u
#define DRAW_ENTRY_SIZE         0x4Cu          /* sizeof PoolEntry (objects.c) */

typedef struct {
    uint8_t  unknown_0x00[0x48];
    uint32_t program;            /* +0x48  the commands new entries are drawn with */
    uint8_t  unknown_0x4C[0x14];
    uint32_t entries;            /* +0x60 */
    uint8_t  unknown_0x64[0x1E];
    uint16_t entry_count;        /* +0x82 */
    uint8_t  unknown_0x84[0x0E];
    uint8_t  view_serial;        /* +0x92  copied into each entry */
} DrawQueue;                     /* its command buffer is a CommandBuffer at the same address */
_Static_assert(offsetof(DrawQueue, program) == 0x48, "DrawQueue layout");
_Static_assert(offsetof(DrawQueue, entries) == 0x60, "DrawQueue layout");
_Static_assert(offsetof(DrawQueue, entry_count) == 0x82, "DrawQueue layout");
_Static_assert(offsetof(DrawQueue, view_serial) == 0x92, "DrawQueue layout");

/* D3DVIEWPORT8 */
typedef struct { int32_t x, y, width, height; float min_z, max_z; } ScreenViewport;
typedef struct { int32_t left, top, right, bottom; } ScreenRect;
typedef struct { float x, y, z, w; } ShaderConstant;

typedef struct {
    uint32_t vtable;
    float    left, top;                  /* +0x04  fractions of the screen */
    float    width, height;              /* +0x0C */
    float    scale_x, scale_y;           /* +0x14 */
    uint8_t  unknown_0x1C[0x130 - 0x1C];
    ScreenViewport screen_viewport;      /* +0x130  what was set before */
    ScreenViewport viewport;             /* +0x148  the window's own */
    ScreenRect     scissor;              /* +0x160 */
    ShaderConstant viewport_scale;       /* +0x170  the vertex programs' constants for it */
    ShaderConstant viewport_offset;      /* +0x180 */
    ViewMat4       saved_view;           /* +0x190  the shared camera's */
    ViewMat4       saved_projection;     /* +0x1D0 */
} DrawView;
_Static_assert(offsetof(DrawView, scale_y) == 0x18, "DrawView layout");
_Static_assert(offsetof(DrawView, screen_viewport) == 0x130, "DrawView layout");
_Static_assert(offsetof(DrawView, viewport) == 0x148, "DrawView layout");
_Static_assert(offsetof(DrawView, scissor) == 0x160, "DrawView layout");
_Static_assert(offsetof(DrawView, viewport_scale) == 0x170, "DrawView layout");
_Static_assert(offsetof(DrawView, saved_view) == 0x190, "DrawView layout");
_Static_assert(offsetof(DrawView, saved_projection) == 0x1D0, "DrawView layout");
_Static_assert(sizeof(DrawView) == 0x210, "DrawView layout");

static uint32_t draw_queue_va(void) { return GUEST_U32(DRAW_QUEUE_GLOBAL_VA); }

/* float to integer towards zero, as cvttss2si answers it */
static int32_t pixels_of(float f)
{
    return (f >= -2147483648.0f && f < 2147483648.0f) ? (int32_t)f : INT32_MIN;
}

/* 0x0019FE80: where a window lies on the screen, in pixels, and how large a unit is in it:
 *   scale_x' = width' x scale_x x 8
 *   scale_y' = ((screen width / screen height) x scale_y) x height' x 8
 * Answers whether it reaches past the right or the bottom edge of the screen. */
#define WINDOW_UNIT_SCALE_VA 0x002288F4u      /* 8.0f */

typedef struct { int32_t *left, *top, *width, *height; float *scale_x, *scale_y; } WindowPixels;

static bool window_pixels(const DrawView *window, const WindowPixels *out)
{
    const SharedCamera *screen = GUEST(const SharedCamera, shared_camera_va());
    const float one = *GUEST(const float, GAME_FLOAT_1_VA), unit = *GUEST(const float, WINDOW_UNIT_SCALE_VA);
    const float screen_width = (float)screen->viewport_width, screen_height = (float)screen->viewport_height;
    const bool past_edge = window->left + window->width > one || window->height + window->top > one;

    *out->left = pixels_of(window->left * screen_width);
    *out->top = pixels_of(window->top * screen_height);
    *out->width = pixels_of(screen_width * window->width);
    *out->height = pixels_of(window->height * screen_height);
    *out->scale_x = ((float)*out->width * window->scale_x) * unit;
    *out->scale_y = (((screen_width / screen_height) * window->scale_y) * (float)*out->height) * unit;
    return past_edge;
}

/* thiscall, six out pointers; the answer in al, the rest of eax as it came */
void view_glue_window_pixels(void)
{
    const WindowPixels out = {
        GUEST(int32_t, guest_arg(0)), GUEST(int32_t, guest_arg(1)), GUEST(int32_t, guest_arg(2)),
        GUEST(int32_t, guest_arg(3)), GUEST(float, guest_arg(4)), GUEST(float, guest_arg(5)),
    };
    const bool past_edge = window_pixels(GUEST(const DrawView, g_ecx), &out);
    g_eax = (g_eax & ~0xFFu) | (past_edge ? 1u : 0u);
    guest_return(24);
}

int view_writes_window_pixels(GuestRange *out, int max)
{
    int n = 0;
    for (unsigned i = 0; i < 6; i++)
        n = add_write_range(out, max, n, guest_arg(i), sizeof(uint32_t));
    return n;
}

/* 0x001A02D0: the start of a 3D window: work out its rectangle, and when any of it is on the
 * screen put the shared camera's view and projection aside and the window's in their place, and
 * start the draw queue on a new program: viewport, scissor rectangle and the two viewport
 * constants of the vertex programs. Everything queued until 0x001A0160 belongs to the window
 * (the queue's view_serial tells them apart). */
#define WINDOW_PIXELS_VA        0x0019FE80u
#define D3D_GET_VIEWPORT_VA     0x001DA7F0u    /* (out): copies it from the device object */
#define CAMERA_SET_VIEW_VA      0x001A0090u    /* thiscall (matrix): view and its inverse */
#define COMMAND_VIEWPORT_VA     0x001A0110u    /* thiscall (viewport, depth range) */
#define COMMAND_SCISSOR_VA      0x001A00C0u    /* thiscall (2, rectangle) */
#define COMMAND_CONSTANT_VA     0x000E8640u    /* thiscall (register - 0x60, values, count) */
#define CONSTANT_VIEWPORT_SCALE  0xFFFFFFA2u   /* register 2 */
#define CONSTANT_VIEWPORT_OFFSET 0xFFFFFFA1u   /* register 1 */
#define MINUS_TWO_VA            0x00230638u
#define TWO_VA                  0x00226194u
#define WINDOW_DEPTH_SCALE_VA   0x0023FFD0u    /* 1.010101 */
#define WINDOW_DEPTH_OFFSET_VA  0x0023FFCCu    /* -1.010101 */

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    int32_t  height;                     /* +0x18 */
    uint8_t  unknown_0x1C[0x10];
    int32_t  width;                      /* +0x2C */
    float    scale_x, scale_y;           /* +0x30 */
    int32_t  top, left;                  /* +0x38 */
    ViewMat4 view;                       /* +0x40 */
    ViewMat4 projection;                 /* +0x80 */
} WindowFrame;
_Static_assert(offsetof(WindowFrame, width) == 0x2C, "WindowFrame layout");
_Static_assert(offsetof(WindowFrame, left) == 0x3C, "WindowFrame layout");
_Static_assert(offsetof(WindowFrame, projection) == 0x80, "WindowFrame layout");
_Static_assert(sizeof(WindowFrame) == 0xC0, "WindowFrame layout");

/* The part of the window on the screen. A window past the left or top edge is moved in but
 * keeps its full size (kept): only the right and bottom edges cut it. */
static bool window_on_screen(const WindowFrame *f, ScreenViewport *part)
{
    const SharedCamera *screen = GUEST(const SharedCamera, shared_camera_va());

    if (f->left + f->width <= 0 || f->left >= screen->viewport_width
        || f->height + f->top <= 0 || f->top >= screen->viewport_height)
        return false;
    part->x = f->left < 0 ? 0 : f->left;
    part->y = f->top < 0 ? 0 : f->top;
    part->width = f->left + f->width > screen->viewport_width ? screen->viewport_width - f->left : f->width;
    part->height = f->top + f->height > screen->viewport_height ? screen->viewport_height - f->top : f->height;
    return true;
}

/* A point p of the window's own space (y towards the viewer, z up) has clip position
 *   x = -2 scale_x / width p.x,  y = 2 scale_y / height p.z,
 *   z = -1.0101 p.y - 1.0101,  w = 1 - p.y */
static void window_camera_set(uint32_t frame_va)
{
    const uint32_t view_va = frame_va + (uint32_t)offsetof(WindowFrame, view);
    const uint32_t projection_va = frame_va + (uint32_t)offsetof(WindowFrame, projection);
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    WindowFrame *f = GUEST(WindowFrame, frame_va);

    guest_thiscall(MAT4_IDENTITY_VA, view_va, 0, NULL);
    f->view.m[1][1] = 0.0f;
    f->view.m[2][2] = 0.0f;
    f->view.m[0][0] = one;
    f->view.m[2][1] = one;
    f->view.m[1][2] = *GUEST(const float, GAME_FLOAT_MINUS_1_VA);
    guest_thiscall(CAMERA_SET_VIEW_VA, shared_camera_va(), 1, &view_va);
    guest_thiscall(MAT4_IDENTITY_VA, projection_va, 0, NULL);
    f->projection.m[0][0] = (f->scale_x * *GUEST(const float, MINUS_TWO_VA)) / (float)f->width;
    f->projection.m[1][1] = (f->scale_y * *GUEST(const float, TWO_VA)) / (float)f->height;
    f->projection.m[2][2] = *GUEST(const float, WINDOW_DEPTH_SCALE_VA);
    f->projection.m[3][2] = *GUEST(const float, WINDOW_DEPTH_OFFSET_VA);
    f->projection.m[2][3] = one;
    guest_call(MAT4_COPY_VA, GUEST_U32(CAMERA_GLOBAL_COPY_VA) + (uint32_t)offsetof(SharedCamera, projection),
               projection_va, 0, NULL);
}

static void window_commands_queue(uint32_t window_va)
{
    static const uint32_t no_arguments[6] = { 0 };
    const uint32_t viewport_va = window_va + (uint32_t)offsetof(DrawView, viewport);
    const uint32_t scissor_va = window_va + (uint32_t)offsetof(DrawView, scissor);
    const uint32_t scale_va = window_va + (uint32_t)offsetof(DrawView, viewport_scale);
    const uint32_t offset_va = window_va + (uint32_t)offsetof(DrawView, viewport_offset);
    const ScreenViewport *part = GUEST(const ScreenViewport, viewport_va);
    CommandBuffer *commands = GUEST(CommandBuffer, draw_queue_va());
    const uint32_t program = commands->words + commands->used * (uint32_t)sizeof(uint32_t);
    const uint32_t viewport[2] = { viewport_va, 0x49800000u };       /* 1048576.0f */
    const uint32_t scissor[2] = { 2, scissor_va };
    const uint32_t scale[3] = { CONSTANT_VIEWPORT_SCALE, scale_va, 1 };
    const uint32_t offset[3] = { CONSTANT_VIEWPORT_OFFSET, offset_va, 1 };

    guest_thiscall(COMMAND_VIEWPORT_VA, draw_queue_va(), 2, viewport);
    *GUEST(ScreenRect, scissor_va) = (ScreenRect){ part->x, part->y, part->width + part->x, part->height + part->y };
    guest_thiscall(COMMAND_SCISSOR_VA, draw_queue_va(), 2, scissor);
    guest_thiscall(COMMAND_CONSTANT_VA, draw_queue_va(), 3, scale);
    guest_thiscall(COMMAND_CONSTANT_VA, draw_queue_va(), 3, offset);
    commands = GUEST(CommandBuffer, draw_queue_va());
    GUEST(uint32_t, commands->words)[commands->used] = COMMAND_TAG_END;
    commands->used++;
    GUEST(DrawQueue, draw_queue_va())->view_serial++;
    GUEST(DrawQueue, draw_queue_va())->program = program;
    guest_thiscall(ENTRY_POOL_ADD_VA, draw_queue_va(), 6, no_arguments);
}

static void window_view_begin(uint32_t window_va, uint32_t frame_va)
{
    const uint32_t saved_va = window_va + (uint32_t)offsetof(DrawView, screen_viewport);
    const uint32_t outs[6] = {
        frame_va + (uint32_t)offsetof(WindowFrame, left), frame_va + (uint32_t)offsetof(WindowFrame, top),
        frame_va + (uint32_t)offsetof(WindowFrame, width), frame_va + (uint32_t)offsetof(WindowFrame, height),
        frame_va + (uint32_t)offsetof(WindowFrame, scale_x), frame_va + (uint32_t)offsetof(WindowFrame, scale_y),
    };
    const WindowFrame *f = GUEST(const WindowFrame, frame_va);
    const float half = *GUEST(const float, GAME_FLOAT_HALF_VA);
    DrawView *window = GUEST(DrawView, window_va);
    float half_width, half_height;
    ScreenViewport part;

    guest_thiscall(D3D_GET_VIEWPORT_VA, saved_va, 1, &saved_va);
    guest_thiscall(WINDOW_PIXELS_VA, window_va, 6, outs);
    if (!window_on_screen(f, &part))
        return;
    half_width = (float)f->width * half;
    half_height = (float)f->height * half;
    window->viewport_scale = (ShaderConstant){ half_width, 0.0f - half_height, *GUEST(const float, COMMAND_VALUE_VA), 0.0f };
    window->viewport_offset = (ShaderConstant){ ((float)f->left + half_width) + half,
                                                ((float)f->top + half_height) + half, 0.0f, 0.0f };
    guest_call(MAT4_COPY_VA, window_va + (uint32_t)offsetof(DrawView, saved_view),
               shared_camera_va() + (uint32_t)offsetof(SharedCamera, view), 0, NULL);
    guest_call(MAT4_COPY_VA, window_va + (uint32_t)offsetof(DrawView, saved_projection),
               shared_camera_va() + (uint32_t)offsetof(SharedCamera, projection), 0, NULL);
    window_camera_set(frame_va);
    part.min_z = 0.0f;
    part.max_z = *GUEST(const float, GAME_FLOAT_1_VA);
    window->viewport = part;
    window_commands_queue(window_va);
}

/* thiscall, no arguments; the original aligns its frame to 16 */
void view_glue_window_view_begin(void)
{
    const uint32_t entry = g_esp;
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(WindowFrame);
    g_esp = frame;
    window_view_begin(g_ecx, frame);
    g_esp = entry;
    guest_return(0);
}

/* The window from its saved viewport on, the camera's three matrices, the queue's fields, the
 * fifteen command words, and the entry 0x000E7000 fills (none when the pool is full). A window
 * off the screen writes the saved viewport only. */
#define WINDOW_COMMAND_WORDS 15u

int view_writes_window_view_begin(GuestRange *out, int max)
{
    const uint32_t queue_va = draw_queue_va();
    const DrawQueue *queue = GUEST(const DrawQueue, queue_va);
    const CommandBuffer *commands = GUEST(const CommandBuffer, queue_va);

    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(DrawView, screen_viewport),
                            (uint32_t)(sizeof(DrawView) - offsetof(DrawView, screen_viewport)));
    n = add_write_range(out, max, n, shared_camera_va() + (uint32_t)offsetof(SharedCamera, projection), 3u * sizeof(ViewMat4));
    n = add_write_range(out, max, n, queue_va + (uint32_t)offsetof(DrawQueue, view_serial), sizeof(uint8_t));
    n = add_write_range(out, max, n, queue_va + (uint32_t)offsetof(DrawQueue, program), sizeof(uint32_t));
    n = add_write_range(out, max, n, queue_va + (uint32_t)offsetof(DrawQueue, entry_count), sizeof(uint16_t));
    n = add_write_range(out, max, n, queue_va + (uint32_t)offsetof(CommandBuffer, used), sizeof(uint32_t));
    n = add_write_range(out, max, n, commands->words + commands->used * (uint32_t)sizeof(uint32_t),
                        WINDOW_COMMAND_WORDS * (uint32_t)sizeof(uint32_t));
    if (queue->entry_count < DRAW_ENTRY_CAPACITY)
        n = add_write_range(out, max, n, queue->entries + queue->entry_count * DRAW_ENTRY_SIZE, DRAW_ENTRY_SIZE);
    return n;
}

/* ------------------------------------------- drawables that face the camera */

#define VEC3_CROSS_VA           0x000D5070u  /* registers: out, a; (b): out = a x b */
#define VEC3_NORMALIZE_VA       0x000D5010u  /* thiscall in place */
#define VEC3_SCALE_BY_VA        0x000D4A90u  /* thiscall in place; (float) */
#define FACING_SAVED_REGISTERS  16u          /* the original's four pushes: its whole frame */

/* The flags at +0x18 of a drawable that say which axis of the camera's frame it keeps. With none
 * of them it faces the camera squarely. (0x40, tested by the caller, says that it turns at all.) */
enum {
    FACING_KEEP_X = 0x0080,
    FACING_KEEP_Z_AS_Y = 0x0100,             /* its z axis is the frame's y */
    FACING_KEEP_Y_AS_Z = 0x0200,             /* its y axis is the frame's z */
};

typedef struct FacingDrawable {
    uint8_t unread_0x00[0x18];
    uint16_t facing;             /* +0x18 */
} FacingDrawable;

/* What is being drawn: its matrix from object to view space, and its node. */
typedef struct DrawItem {
    ViewMat4 object_to_view;     /* +0x00: m[3] is its place, seen from the eye */
    uint8_t unread_0x40[0x4C];
    uint32_t node;               /* +0x8C: a node, whose size is at +0x34 */
} DrawItem;

typedef struct SizedNode {
    uint8_t unread_0x00[0x34];
    float size;                  /* +0x34 */
} SizedNode;

_Static_assert(offsetof(FacingDrawable, facing) == 0x18, "facing flags");
_Static_assert(offsetof(DrawItem, node) == 0x8C, "item node");
_Static_assert(offsetof(SizedNode, size) == 0x34, "node size");

static uint32_t facing_float_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

static void axis_cross(uint32_t out_va, uint32_t a_va, uint32_t b_va)
{
    guest_call(VEC3_CROSS_VA, out_va, a_va, 1, &b_va);
}

static void axis_normalize(uint32_t axis_va)
{
    guest_thiscall(VEC3_NORMALIZE_VA, axis_va, 0, NULL);
}

static void axis_scale(uint32_t axis_va, float factor)
{
    const uint32_t bits = facing_float_bits(factor);
    guest_thiscall(VEC3_SCALE_BY_VA, axis_va, 1, &bits);
}

static void axis_copy(float to[4], const float from[4])
{
    memcpy(to, from, sizeof(ViewVec3));
}

/* The last column and the last row: only the item's place is taken over. */
static void facing_place(ViewMat4 *out, const DrawItem *item)
{
    out->m[2][3] = 0.0f;
    out->m[1][3] = 0.0f;
    out->m[0][3] = 0.0f;
    out->m[3][3] = *GUEST(const float, GAME_FLOAT_1_VA);
    for (int i = 0; i < 3; i++)
        out->m[3][i] = item->object_to_view.m[3][i];
}

/* The unit axis square to the kept one and to the direction from the eye. */
static void face_about(uint32_t place_va, uint32_t kept_va, uint32_t square_va)
{
    axis_cross(square_va, place_va, kept_va);
    axis_normalize(square_va);
}

/* Give both axes the length `size`; `square` is of unit length already. */
static void finish_axes(uint32_t square_va, uint32_t third_va, float size)
{
    axis_scale(square_va, size);
    axis_normalize(third_va);
    axis_scale(third_va, size);
}

/* 0x000EF3B0: the matrix, in the space of `frame` (the caller passes the view matrix, and again
 * the camera node's inverse), that turns a flat drawable towards the eye. The eye is that space's
 * origin, so the item's place in it is also the direction from the eye. One axis is kept from the
 * frame at its own length; the other two are made square to it and to that direction, and are as
 * long as the node's size. */
static void facing_matrix(const FacingDrawable *drawable, const DrawItem *item, uint32_t out_va,
                          const ViewMat4 *frame, uint32_t frame_va, float *size_slot)
{
    const uint32_t x_va = out_va + (uint32_t)offsetof(ViewMat4, m[0]);
    const uint32_t y_va = out_va + (uint32_t)offsetof(ViewMat4, m[1]);
    const uint32_t z_va = out_va + (uint32_t)offsetof(ViewMat4, m[2]);
    const uint32_t place_va = out_va + (uint32_t)offsetof(ViewMat4, m[3]);
    const float size = GUEST(const SizedNode, item->node)->size;
    ViewMat4 *out = GUEST(ViewMat4, out_va);
    uint16_t facing;

    *size_slot = size;                       /* the original keeps it in its own second argument */
    facing_place(out, item);
    facing = drawable->facing;

    if (facing & FACING_KEEP_X) {
        axis_copy(out->m[0], frame->m[0]);
        face_about(place_va, x_va, y_va);
        axis_cross(z_va, x_va, y_va);
        finish_axes(y_va, z_va, size);
    } else if (facing & FACING_KEEP_Z_AS_Y) {
        axis_copy(out->m[2], frame->m[1]);
        face_about(place_va, z_va, x_va);
        axis_cross(y_va, z_va, x_va);
        finish_axes(x_va, y_va, size);
    } else if (facing & FACING_KEEP_Y_AS_Z) {
        axis_copy(out->m[1], frame->m[2]);
        face_about(place_va, y_va, x_va);
        axis_cross(z_va, x_va, y_va);
        finish_axes(x_va, z_va, size);
    } else {
        axis_copy(out->m[2], out->m[3]);
        axis_normalize(z_va);
        axis_scale(z_va, 0.0f - size);
        axis_cross(x_va, frame_va + (uint32_t)offsetof(ViewMat4, m[2]), z_va);
        axis_normalize(x_va);
        axis_cross(y_va, z_va, x_va);
        axis_scale(x_va, size);
    }
}

/* thiscall (item, out, frame); the caller reads no result */
void view_glue_facing_matrix(void)
{
    const uint32_t entry = g_esp;
    const uint32_t item = guest_arg(0), out = guest_arg(1), frame = guest_arg(2);
    float *size_slot = GUEST(float, entry + 8u);
    g_esp = entry - FACING_SAVED_REGISTERS;
    facing_matrix(GUEST(const FacingDrawable, g_ecx), GUEST(const DrawItem, item), out,
                  GUEST(const ViewMat4, frame), frame, size_slot);
    g_esp = entry;
    guest_return(12);
}

int view_writes_facing_matrix(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(1), sizeof(ViewMat4));
}

/* 0x001A0160: the end of a 3D window inside the interface: put the main camera back. The
 * window's start (0x001A02D0) saved the camera's view matrix at +0x190 and projection at
 * +0x1D0. The draw queue gets a two-command program (the full viewport saved at +0x130, with
 * 1048576.0, then an end word) and one entry added while that program is its current one; then
 * the camera takes back its view, the view's inverse is worked out again, and it takes back its
 * projection. Returns the address the last copy went to. */
#define MAT4_INVERSE_RIGID_VA   0x000D69B0u    /* (out, matrix) in registers */

static uint32_t window_view_end(uint32_t view_va)
{
    static const uint32_t no_arguments[6] = { 0 };
    CommandBuffer *commands;
    uint32_t program, camera, to;

    GUEST(DrawQueue, draw_queue_va())->view_serial++;
    commands = GUEST(CommandBuffer, draw_queue_va());
    program = commands->words + commands->used * (uint32_t)sizeof(uint32_t);
    command_append(commands, COMMAND_TAG_571FF221, view_va + (uint32_t)offsetof(DrawView, screen_viewport),
                   GUEST_U32(COMMAND_VALUE_VA));
    commands = GUEST(CommandBuffer, draw_queue_va());
    GUEST(uint32_t, commands->words)[commands->used] = COMMAND_TAG_END;
    commands->used++;

    GUEST(DrawQueue, draw_queue_va())->program = program;
    guest_thiscall(ENTRY_POOL_ADD_VA, draw_queue_va(), 6, no_arguments);
    GUEST(DrawQueue, draw_queue_va())->program = 0;

    camera = GUEST_U32(CAMERA_GLOBAL_VA);
    to = camera + (uint32_t)offsetof(SharedCamera, view);
    guest_call(MAT4_COPY_VA, to, view_va + (uint32_t)offsetof(DrawView, saved_view), 0, NULL);
    guest_call(MAT4_INVERSE_RIGID_VA, camera + (uint32_t)offsetof(SharedCamera, inverse_view), to, 0, NULL);
    camera = GUEST_U32(CAMERA_GLOBAL_VA);
    return guest_call(MAT4_COPY_VA, camera + (uint32_t)offsetof(SharedCamera, projection),
                      view_va + (uint32_t)offsetof(DrawView, saved_projection), 0, NULL);
}

/* thiscall; ends in a jump to the last copy, a plain ret; eax = that copy's result */
void view_glue_window_view_end(void)
{
    g_eax = window_view_end(g_ecx);
    guest_return(0);
}

/* The queue's fields, four command words, the entry 0x000E7000 fills (none when the pool
 * is full: 0x000E9ED0 writes its entry only) and the camera's three matrices. */
int view_writes_window_view_end(GuestRange *out, int max)
{
    const uint32_t queue_va = draw_queue_va(), camera = GUEST_U32(CAMERA_GLOBAL_VA);
    const DrawQueue *queue = GUEST(const DrawQueue, queue_va);
    const CommandBuffer *commands = GUEST(const CommandBuffer, queue_va);

    int n = add_write_range(out, max, 0, queue_va + (uint32_t)offsetof(DrawQueue, view_serial), sizeof(uint8_t));
    n = add_write_range(out, max, n, queue_va + (uint32_t)offsetof(DrawQueue, program), sizeof(uint32_t));
    n = add_write_range(out, max, n, queue_va + (uint32_t)offsetof(DrawQueue, entry_count), sizeof(uint16_t));
    n = add_write_range(out, max, n, queue_va + (uint32_t)offsetof(CommandBuffer, used), sizeof(uint32_t));
    n = add_write_range(out, max, n, commands->words + commands->used * (uint32_t)sizeof(uint32_t),
                        sizeof(CommandRecord) + sizeof(uint32_t));
    if (queue->entry_count < DRAW_ENTRY_CAPACITY)
        n = add_write_range(out, max, n, queue->entries + queue->entry_count * DRAW_ENTRY_SIZE, DRAW_ENTRY_SIZE);
    return add_write_range(out, max, n, camera + (uint32_t)offsetof(SharedCamera, projection),
                           3u * sizeof(ViewMat4));
}

/* ------------------------------------------- the draw order of a nested model */

#define NESTED_ORDER_SCALE_VA   0x00226304u   /* 1.5f */
#define NESTED_ORDER_MIN_VA     0x00235024u   /* -64.0f */
#define NESTED_ORDER_MAX_VA     0x00234D34u   /* 64.0f */

/* The item being drawn, as this step uses it. */
typedef struct {
    uint8_t  unread_0x00[0x84];
    uint32_t state;              /* +0x84: NestedState *, the level being drawn */
    uint8_t  unread_0x88[0x6C];
    float    order;              /* +0xF4: moves the item in the depth order */
} NestedDrawItem;
typedef struct {
    uint8_t  unread_0x00[0x40];
    uint32_t inner;              /* +0x40: NestedState * of what it contains */
    uint8_t  unread_0x44[0x1C];
    float    distance;           /* +0x60: from the camera */
} NestedState;
typedef struct { uint8_t unread_0x00[0x84]; float half_size[3]; } NestedExtents;   /* +0x84 */
typedef struct {
    uint8_t  unread_0x00[0x14];
    uint32_t extents;            /* +0x14: NestedExtents * */
    uint8_t  unread_0x18[0x34];
    uint32_t inner;              /* +0x4C: the drawable it contains */
} NestedDrawable;
typedef struct { uint8_t unread_0x00[0x14]; uint32_t draw; } DrawableVtable;       /* +0x14: (item) */
_Static_assert(offsetof(NestedDrawItem, state) == 0x84, "NestedDrawItem layout");
_Static_assert(offsetof(NestedDrawItem, order) == 0xF4, "NestedDrawItem layout");
_Static_assert(offsetof(NestedState, inner) == 0x40, "NestedState layout");
_Static_assert(offsetof(NestedState, distance) == 0x60, "NestedState layout");
_Static_assert(offsetof(NestedDrawable, inner) == 0x4C, "NestedDrawable layout");

/* 0x000F70D0: draw what a drawable contains, from the contained state. The item's order comes
 * from the container's distance and its largest half size r, all in single precision:
 *   order = (0 - distance - r - r) / z * 1.5, held within -64 .. 64 (a NaN gives -64)
 * where z is the height part of the sun's direction (kept: a lens has its far distance at the
 * same offset, +0x30, which is probably what was meant). */
static void nested_draw(const NestedDrawable *self, uint32_t item_va)
{
    NestedDrawItem *item = GUEST(NestedDrawItem, item_va);
    const NestedState *state = GUEST(const NestedState, item->state);
    const float lowest = *GUEST(const float, NESTED_ORDER_MIN_VA);
    const float highest = *GUEST(const float, NESTED_ORDER_MAX_VA);

    item->state = state->inner;
    const float *half = GUEST(const NestedExtents, self->extents)->half_size;
    float r = half[2] > half[1] ? half[2] : half[1];
    r = r > half[0] ? r : half[0];
    const SunLight *sun = GUEST(const SunLight, GUEST(const SharedCamera, shared_camera_va())->sun);
    float order = ((0.0f - state->distance) - r) - r;
    order = (order / sun->direction.z) * *GUEST(const float, NESTED_ORDER_SCALE_VA);
    if (!(order > lowest))
        order = lowest;
    else if (order > highest)
        order = highest;
    item->order = order;
    guest_thiscall(GUEST(const DrawableVtable, GUEST_U32(self->inner))->draw, self->inner, 1, &item_va);
}

/* thiscall, one argument, a tail jump whose target pops it (ret 4); no result */
void view_glue_nested_draw(void)
{
    nested_draw(GUEST(const NestedDrawable, g_ecx), guest_arg(0));
    guest_return(4);
}

/* ------------------------------------------- a rectangle on the screen */

#define SCREEN_WIDTH_VA    0x00285D50u
#define SCREEN_HEIGHT_VA   0x00285D54u
#define SCREEN_QUAD_CORNERS 4u

/* A textured rectangle in pixels, with one colour along its top edge and one along its bottom. */
typedef struct {
    float x, y, width, height;   /* +0x00 */
    float u_left, v_top, u_right, v_bottom;   /* +0x10 */
    float top[3];                /* +0x20 */
    float bottom[3];             /* +0x2C */
    float alpha;                 /* +0x38 */
} GradientRect;
typedef struct { float x, y, u, v, colour[3], alpha; } ScreenCorner;
typedef struct { uint8_t unread_0x00[0x34]; uint32_t draw_corners; } CameraDrawVtable;   /* +0x34: (corners, count, material) */
_Static_assert(offsetof(GradientRect, alpha) == 0x38, "GradientRect layout");
_Static_assert(sizeof(ScreenCorner) == 0x20, "ScreenCorner size");

/* 0x000F89A0: draw a rectangle unless it lies wholly off the screen (a NaN in the test counts
 * as off). `corners_va` is room for the four corners: top left, top right, bottom left, bottom
 * right. */
static void screen_rect_draw(const GradientRect *rect, uint32_t material, uint32_t corners_va)
{
    const float screen_width = *GUEST(const float, SCREEN_WIDTH_VA);
    const float screen_height = *GUEST(const float, SCREEN_HEIGHT_VA);
    ScreenCorner *corner = GUEST(ScreenCorner, corners_va);

    if (!(rect->x + rect->width >= 0.0f) || !(screen_width > rect->x)
        || !(rect->height + rect->y >= 0.0f) || !(screen_height > rect->y))
        return;
    for (unsigned i = 0; i < SCREEN_QUAD_CORNERS; i++) {
        const bool right = i & 1u, low = i & 2u;
        corner[i].x = right ? rect->x + rect->width : rect->x;
        corner[i].y = low ? rect->height + rect->y : rect->y;
        corner[i].u = right ? rect->u_right : rect->u_left;
        corner[i].v = low ? rect->v_bottom : rect->v_top;
        memcpy(corner[i].colour, low ? rect->bottom : rect->top, sizeof corner[i].colour);
        corner[i].alpha = rect->alpha;
    }
    const uint32_t camera = shared_camera_va();
    const uint32_t arguments[3] = { corners_va, SCREEN_QUAD_CORNERS, material };
    guest_thiscall(GUEST(const CameraDrawVtable, GUEST_U32(camera))->draw_corners, camera, 3, arguments);
}

/* two arguments (ecx is not read), ret 8; the frame is the four corners; no result */
void view_glue_screen_rect_draw(void)
{
    const uint32_t entry = g_esp, corners = entry - SCREEN_QUAD_CORNERS * (uint32_t)sizeof(ScreenCorner);
    const uint32_t rect = guest_arg(0), material = guest_arg(1);
    g_esp = corners;
    screen_rect_draw(GUEST(const GradientRect, rect), material, corners);
    g_esp = entry;
    guest_return(8);
}

/* Both end in a drawing method, which fills the push buffer: checked with DAH_READABLE=trace,
 * never by running them twice. */
int view_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* ------------------------------------------- the loose quads, and an overlay */

/* 0x000B0F90: draw the quads gathered in the buffer at 0x00270904 (filled by 0x000B0DD0), if
 * there are any, with one material. */
#define LOOSE_QUADS_VA 0x00270904u
typedef struct { uint32_t vertices, unknown_0x04; int32_t count; } LooseQuads;          /* +0x00, +0x08 */
typedef struct { uint8_t unread_0x00[0x30]; uint32_t draw_quads; } CameraQuadsVtable;   /* +0x30: (vertices, count, material, 0) */
_Static_assert(offsetof(LooseQuads, count) == 0x08, "LooseQuads layout");
_Static_assert(offsetof(CameraQuadsVtable, draw_quads) == 0x30, "CameraQuadsVtable layout");

static void loose_quads_draw(uint32_t material)
{
    const LooseQuads *quads = GUEST(const LooseQuads, LOOSE_QUADS_VA);
    if (quads->count <= 0)
        return;
    const uint32_t camera = shared_camera_va();
    const uint32_t arguments[4] = { quads->vertices, (uint32_t)quads->count, material, 0 };
    guest_thiscall(GUEST(const CameraQuadsVtable, GUEST_U32(camera))->draw_quads, camera, 4, arguments);
}

/* the material comes in ecx; plain ret, one saved register; no result */
void view_glue_loose_quads_draw(void)
{
    const uint32_t entry = g_esp, material = g_ecx;
    g_esp = entry - 4u;
    loose_quads_draw(material);
    g_esp = entry;
    guest_return(0);
}

/* 0x0005FF00: draw an overlay while it is switched on (slot +0x18 of the vtable 0x0022A8D8;
 * the drawing, 0x0005FBD0, is not readable yet). */
#define OVERLAY_DRAW_VA 0x0005FBD0u   /* thiscall () */
typedef struct { uint8_t unread_0x000[0x534]; uint8_t is_on; } Overlay;                 /* +0x534 */
_Static_assert(offsetof(Overlay, is_on) == 0x534, "Overlay layout");

static void overlay_draw_if_on(uint32_t overlay)
{
    if (GUEST(const Overlay, overlay)->is_on)
        guest_thiscall(OVERLAY_DRAW_VA, overlay, 0, NULL);
}

void view_glue_overlay_draw_if_on(void)   /* thiscall, a tail jump, plain ret; no result */
{
    overlay_draw_if_on(g_ecx);
    guest_return(0);
}

/* ------------------------------------------- a mark on the round map */

#define ROUND_MAP_ZERO_VEC2_VA 0x00278BE4u   /* two 0.0 floats */
#define VIEW_VEC3_SUB_VA       0x000D4820u   /* registers: out, a; (b): a - b */
#define VIEW_VEC3_SCALE_VA     0x000D4A10u   /* registers: out, v; (s) */
#define VIEW_TURN_VA           0x000D6830u   /* registers: out, v; (matrix): the direction only */
#define VIEW_VEC2_LENGTH_VA    0x000D4E10u   /* register: v; the result is on the x87 stack */
#define VIEW_VEC2_NORMALIZE_VA 0x000D4FD0u   /* thiscall (v) */
#define VIEW_VEC2_SCALE_VA     0x000D49E0u   /* registers: out, v; (s) */
#define MARK_PICTURE_VA        0x000FD1D0u   /* thiscall (map), (name) -> GradientRect *, or 0 */
#define MARK_PICTURE_COPY_VA   0x000606D0u   /* thiscall (to), (from) */
#define MARK_DRAW_VA           0x000F89A0u   /* thiscall, unread; (rect, material): screen_rect_draw */

/* The map as it lies this frame. */
typedef struct {
    ViewMat4 turn;               /* +0x00  from the world to the map */
    ViewVec3 centre;             /* +0x40  in the world */
    float    screen_x, screen_y; /* +0x4C */
    float    scale;              /* +0x54  pixels per unit of the world */
    float    edge;               /* +0x58  the radius marks past the edge are put at */
    float    per_radius;         /* +0x5C  1 / the radius: a distance of 1 is the edge */
    float    fade;               /* +0x60  how fast marks fade in from the edge */
} RoundMapFrame;
typedef struct {
    uint32_t name;               /* +0x00  of its picture */
    float    reach;              /* +0x04  not drawn farther out than this; 1 is the edge */
    uint8_t  is_current;         /* +0x08  the one the game points to: one more scale at the edge */
} RoundMapMark;
typedef struct { float x, y; } MapScale;
typedef struct {
    uint8_t  unread_0x00[0x78];
    float    left, top;          /* +0x78 */
    uint8_t  unread_0x80[0x40];
    uint32_t material;           /* +0xC0 */
    uint8_t  unread_0xC4[8];
    float    fade_from;          /* +0xCC  marks start to fade out here */
    MapScale edge_scale;         /* +0xD0  a mark's size when it sticks to the edge */
    uint32_t unread_0xD8;
    MapScale current_scale;      /* +0xDC  and once more for the current one */
} RoundMap;
_Static_assert(offsetof(RoundMapFrame, centre) == 0x40, "RoundMapFrame layout");
_Static_assert(offsetof(RoundMapFrame, fade) == 0x60, "RoundMapFrame layout");
_Static_assert(offsetof(RoundMapMark, is_current) == 0x08, "RoundMapMark layout");
_Static_assert(offsetof(RoundMap, left) == 0x78, "RoundMap layout");
_Static_assert(offsetof(RoundMap, material) == 0xC0, "RoundMap layout");
_Static_assert(offsetof(RoundMap, edge_scale) == 0xD0, "RoundMap layout");
_Static_assert(offsetof(RoundMap, current_scale) == 0xDC, "RoundMap layout");

/* the original's stack: the callees are handed pointers into it */
typedef struct {
    ViewVec2     on_map;         /* +0x00  pixels from the map's middle */
    ViewVec3     turned;         /* +0x08 */
    ViewVec3     away;           /* +0x14  from the map's centre, in the world */
    GradientRect rect;           /* +0x20 */
} MarkFrame;
_Static_assert(offsetof(MarkFrame, turned) == 0x08, "MarkFrame layout");
_Static_assert(offsetof(MarkFrame, away) == 0x14, "MarkFrame layout");
_Static_assert(offsetof(MarkFrame, rect) == 0x20, "MarkFrame layout");
_Static_assert(sizeof(MarkFrame) == 0x5C, "MarkFrame size");
#define MARK_AT(frame, field) ((frame) + (uint32_t)offsetof(MarkFrame, field))

static uint32_t mark_float_bits(float f) { uint32_t u; memcpy(&u, &f, sizeof u); return u; }

/* where on the map the position is; returns its distance from the middle, the edge being 1 */
static float mark_place(uint32_t map_frame_va, uint32_t position, uint32_t frame)
{
    const RoundMapFrame *map = GUEST(const RoundMapFrame, map_frame_va);
    MarkFrame *f = GUEST(MarkFrame, frame);
    const uint32_t centre = map_frame_va + (uint32_t)offsetof(RoundMapFrame, centre);
    const uint32_t scale = mark_float_bits(map->scale);
    guest_call(VIEW_VEC3_SUB_VA, MARK_AT(frame, away), position, 1, &centre);
    guest_call(VIEW_TURN_VA, MARK_AT(frame, turned), MARK_AT(frame, away), 1, &map_frame_va);
    guest_call(VIEW_VEC3_SCALE_VA, MARK_AT(frame, turned), MARK_AT(frame, turned), 1, &scale);
    f->on_map = (ViewVec2){ f->turned.x, f->turned.y };
    guest_thiscall(VIEW_VEC2_LENGTH_VA, MARK_AT(frame, on_map), 0, NULL);
    return (float)x87_mul(guest_pop_st0(), map->per_radius);
}

/* the mark's picture, or a plain grey one when there is none of that name */
static void mark_picture(uint32_t map_va, uint32_t name, uint32_t rect_va)
{
    const ViewVec2 zero = *GUEST(const ViewVec2, ROUND_MAP_ZERO_VEC2_VA);
    *GUEST(GradientRect, rect_va) = (GradientRect){
        zero.x, zero.y, zero.x, zero.y, zero.x, zero.y, zero.x, zero.y,
        { 0.5f, 0.5f, 0.5f }, { 0.5f, 0.5f, 0.5f }, 1.0f,
    };
    const uint32_t picture = guest_thiscall(MARK_PICTURE_VA, map_va, 1, &name);
    if (picture)
        guest_thiscall(MARK_PICTURE_COPY_VA, rect_va, 1, &picture);
}

static void mark_rescale(GradientRect *rect, const MapScale *scale)
{
    rect->width = (float)x87_mul(rect->width, scale->x);
    rect->height = (float)x87_mul(rect->height, scale->y);
}

/* past the edge a mark has another size; near it, one that is not kept there fades */
static void mark_adjust(const RoundMap *map, const RoundMapFrame *lies, const RoundMapMark *mark,
                        float distance, GradientRect *rect)
{
    if (distance > *GUEST(const float, GAME_FLOAT_1_VA)) {
        mark_rescale(rect, &map->edge_scale);
        if (mark->is_current)
            mark_rescale(rect, &map->current_scale);
    } else if (mark->reach <= *GUEST(const float, GAME_FLOAT_1_VA) && distance > map->fade_from) {
        const double inside = x87_sub(*GUEST(const float, GAME_FLOAT_1_VA), distance);
        rect->alpha = (float)x87_mul(x87_mul(inside, lies->fade), rect->alpha);
    }
}

/* the left or top edge of a mark of this size, from the middle of the map and the mark's place on it */
static float mark_edge(float size, float middle, float map_origin, float on_map)
{
    const double half = x87_mul(size, *GUEST(const float, GAME_FLOAT_HALF_VA));
    return (float)x87_add(x87_add(x87_sub(middle, half), map_origin), on_map);
}

static void mark_draw(uint32_t map_va, uint32_t map_frame_va, uint32_t frame)
{
    const RoundMap *map = GUEST(const RoundMap, map_va);
    const RoundMapFrame *lies = GUEST(const RoundMapFrame, map_frame_va);
    MarkFrame *f = GUEST(MarkFrame, frame);
    const uint32_t arguments[2] = { MARK_AT(frame, rect), map->material };
    f->rect.x = mark_edge(f->rect.width, lies->screen_x, map->left, f->on_map.x);
    f->rect.y = mark_edge(f->rect.height, lies->screen_y, map->top, f->on_map.y);
    guest_thiscall(MARK_DRAW_VA, map_va, 2, arguments);
}

/* 0x00060890: draw one thing's mark on the round map: its place is turned and scaled to the map;
 * out of its reach nothing is drawn, past the map's edge it is put on the edge. The distance is
 * left in `kept`. */
static void round_map_mark(uint32_t map_va, uint32_t map_frame_va, uint32_t position, uint32_t mark_va,
                           float *kept, uint32_t frame)
{
    const RoundMapMark *mark = GUEST(const RoundMapMark, mark_va);
    const RoundMapFrame *lies = GUEST(const RoundMapFrame, map_frame_va);
    const uint32_t on_map = MARK_AT(frame, on_map);
    const float distance = mark_place(map_frame_va, position, frame);
    *kept = distance;
    if (!(distance <= mark->reach))
        return;
    if (distance > *GUEST(const float, GAME_FLOAT_1_VA)) {
        const uint32_t edge = mark_float_bits(lies->edge);
        guest_thiscall(VIEW_VEC2_NORMALIZE_VA, on_map, 0, NULL);
        guest_call(VIEW_VEC2_SCALE_VA, on_map, on_map, 1, &edge);
    }
    mark_picture(map_va, mark->name, MARK_AT(frame, rect));
    mark_adjust(GUEST(const RoundMap, map_va), lies, mark, distance, &GUEST(MarkFrame, frame)->rect);
    mark_draw(map_va, map_frame_va, frame);
}

/* thiscall (map as it lies, position, mark), ret 0xC; the frame and three saved registers below
 * it; the first argument's slot is reused for the distance; no result */
void view_glue_round_map_mark(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(MarkFrame);
    const uint32_t map_frame = guest_arg(0), position = guest_arg(1), mark = guest_arg(2);
    g_esp = frame - 12u;
    round_map_mark(g_ecx, map_frame, position, mark, GUEST(float, entry + 4u), frame);
    g_esp = entry;
    guest_return(12);
}

/* ---- parts of the HUD ---- */

/* 0x0005FA40: move the brightness of a bar's 40 segments towards lit or dark, once a frame:
 *     brightness += (target - brightness) * rate,   target = segment < round(value) ? 1 : 0
 * The frame time it is given is not used. */
#define ROUND_TO_INT_VA      0x000D4110u   /* (float) -> int, to the nearest */
#define ROUND_SCRATCH_VA     0x00278A54u   /* where that keeps the x87 control word */
enum { BAR_SEGMENTS = 40 };
typedef struct {
    uint8_t  unknown_0x000[0x3F0];
    uint32_t value;              /* +0x3F0  a float: how many segments are lit */
    uint32_t unknown_0x3F4;
    float    rate;               /* +0x3F8 */
    uint8_t  unknown_0x3FC[0x60];
    float    brightness[BAR_SEGMENTS];   /* +0x45C */
} SegmentBar;
_Static_assert(offsetof(SegmentBar, value) == 0x3F0, "SegmentBar layout");
_Static_assert(offsetof(SegmentBar, rate) == 0x3F8, "SegmentBar layout");
_Static_assert(offsetof(SegmentBar, brightness) == 0x45C, "SegmentBar layout");

static void segment_bar_step(SegmentBar *bar)
{
    const int32_t lit = (int32_t)guest_call(ROUND_TO_INT_VA, 0, 0, 1, &bar->value);
    for (int32_t i = 0; i < BAR_SEGMENTS; i++) {
        const double now = bar->brightness[i], missing = lit > i ? x87_sub(1.0, now) : -now;
        bar->brightness[i] = (float)x87_add(x87_mul(missing, bar->rate), now);
    }
}

/* thiscall, one argument (not read), ret 4, two saved registers; no result */
void view_glue_segment_bar_step(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    segment_bar_step(GUEST(SegmentBar, g_ecx));
    g_esp = entry;
    guest_return(4);
}

int view_writes_segment_bar_step(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, ROUND_SCRATCH_VA, sizeof(uint16_t));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SegmentBar, brightness), BAR_SEGMENTS * (uint32_t)sizeof(float));
}

/* 0x00061D90: put a HUD marker over a point of the world. In the mode B50FDF9F (the only one that
 * follows a point) it goes where the camera shows the point, or to (-100, -100), off the screen,
 * when that is behind; in every mode the marker is then sent its two events, 6 and 13. */
#define MARKER_FOLLOWS_POINT 0xB50FDF9Fu
#define VIEW_CAMERA_PLACE_VA 0x00250E60u   /* the address of the camera */
#define VIEW_PROJECT_VA      0x000E1660u   /* thiscall (out, point) -> is it in front: view_project_point */
#define OFF_THE_SCREEN       -100.0f
enum { MARKER_EVENT_PLACED = 6, MARKER_EVENT_LAST = 13 };
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t hear; } MarkerVtable;              /* +0x10: (event) */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x004[0x6C];
    float    x, y;               /* +0x070 */
    uint8_t  unknown_0x078[0x380];
    uint32_t mode;               /* +0x3F8 */
} WorldMarker;
_Static_assert(offsetof(WorldMarker, x) == 0x70, "WorldMarker layout");
_Static_assert(offsetof(WorldMarker, mode) == 0x3F8, "WorldMarker layout");
/* one place in the original's frame serves for the point on the screen and then for the events */
typedef union { struct { float x, y; } point; struct { uint32_t sender, event; } sent; } MarkerLocal;

static void marker_send(uint32_t marker, uint32_t event, uint32_t local_va)
{
    MarkerLocal *local = GUEST(MarkerLocal, local_va);
    local->sent.sender = marker;
    local->sent.event = event;
    guest_thiscall(GUEST(const MarkerVtable, GUEST(const WorldMarker, marker)->vtable)->hear, marker, 1, &local_va);
}

static void marker_put_over(uint32_t marker_va, uint32_t point, uint32_t local_va)
{
    WorldMarker *marker = GUEST(WorldMarker, marker_va);
    if (marker->mode == MARKER_FOLLOWS_POINT) {
        const uint32_t arguments[2] = { local_va, point };
        const MarkerLocal *local = GUEST(const MarkerLocal, local_va);
        const bool in_front = (uint8_t)guest_thiscall(VIEW_PROJECT_VA, GUEST_U32(VIEW_CAMERA_PLACE_VA), 2, arguments) != 0;
        marker->x = in_front ? local->point.x : OFF_THE_SCREEN;
        marker->y = in_front ? local->point.y : OFF_THE_SCREEN;
    }
    marker_send(marker_va, MARKER_EVENT_PLACED, local_va);
    marker_send(marker_va, MARKER_EVENT_LAST, local_va);
}

/* thiscall, one argument, ret 4, one saved register; no result */
void view_glue_marker_put_over(void)
{
    const uint32_t entry = g_esp, point = guest_arg(0);
    g_esp = entry - 12u;
    marker_put_over(g_ecx, point, entry - 8u);
    g_esp = entry;
    guest_return(4);
}

/* what the two routines below read of the game: the players' side of it */
#define HUD_GAME_PLACE_VA    0x0025FCECu   /* the address of an object that holds it at +0x38 */
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t players; } HudGame;                /* +0x38, may be 0 */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t player, third, second; } HudPlayers;   /* +0x30, +0x34, +0x38 */
typedef struct {
    uint8_t  unknown_0x000[0xBC];
    uint32_t health;             /* +0x0BC  the interface of its health; slot +0x08 is how much */
    uint8_t  unknown_0x0C0[0x78];
    uint32_t lock;               /* +0x138  HudLock * */
} HudPlayer;
_Static_assert(offsetof(HudPlayer, health) == 0xBC, "HudPlayer layout");
_Static_assert(offsetof(HudPlayer, lock) == 0x138, "HudPlayer layout");
typedef struct { uint8_t unknown_0x00[0x58]; uint32_t ability; } HudLock;                /* +0x58  HudAbility *, may be 0 */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x0C];
    uint32_t config;             /* +0x10 */
    uint32_t ammunition;         /* +0x14 */
    uint8_t  unknown_0x18[0x24];
    uint32_t reticle;            /* +0x3C  the id of its part of the HUD */
} HudAbility;
_Static_assert(offsetof(HudAbility, ammunition) == 0x14, "HudAbility layout");
_Static_assert(offsetof(HudAbility, reticle) == 0x3C, "HudAbility layout");

static uint32_t hud_players(void) { return GUEST(const HudGame, GUEST_U32(HUD_GAME_PLACE_VA))->players; }
static uint32_t hud_ability(uint32_t player)
{
    return GUEST(const HudLock, GUEST(const HudPlayer, player)->lock)->ability;
}

/* 0x00063000: the reticle a HUD page shows now: the one of the player's ability, if that has one
 * out (its slot +0x6C); otherwise, while what 0x0006BD30 looks for is active, the part A293FAEB;
 * otherwise none. */
#define HUD_FIND_PART_VA     0x000FD630u   /* thiscall (id) -> the part, or 0 */
#define HUD_ACTIVE_OBJECT_VA 0x0006BD30u   /* () -> the object, or 0: active_object_3c */
#define HUD_PART_FOR_ACTIVE  0xA293FAEBu
typedef struct { uint8_t unknown_0x00[0x6C]; uint32_t shows_reticle; } HudAbilityVtable; /* +0x6C: () -> bool */
_Static_assert(offsetof(HudAbilityVtable, shows_reticle) == 0x6C, "HudAbilityVtable layout");

static uint32_t hud_present_reticle(uint32_t page)
{
    const uint32_t players = hud_players(), for_active = HUD_PART_FOR_ACTIVE;
    if (!players)
        return 0;
    const uint32_t ability_va = hud_ability(GUEST(const HudPlayers, players)->player);
    const HudAbility *ability = GUEST(const HudAbility, ability_va);
    if (ability_va
        && (uint8_t)guest_thiscall(GUEST(const HudAbilityVtable, ability->vtable)->shows_reticle, ability_va, 0, NULL))
        return guest_thiscall(HUD_FIND_PART_VA, page, 1, &ability->reticle);
    if (!guest_call(HUD_ACTIVE_OBJECT_VA, 0, 0, 0, NULL))
        return 0;
    return guest_thiscall(HUD_FIND_PART_VA, page, 1, &for_active);
}

/* thiscall, plain ret, two saved registers. It writes nothing: the methods and the search read. */
void view_glue_hud_present_reticle(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = hud_present_reticle(g_ecx);
    g_esp = entry;
    guest_return(0);
}

int view_writes_nothing(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x00063090: the prompt a HUD page shows: the part for the player's ability or an active object if there
 * is one (0x00063000); else, for a player in character whose ship stands (state 0x258) within 1 of the
 * second of the players and a quarter of its height, the part `takeoff`, or 2B3D35CA when that one moves
 * at 1 or more. */
#define HUD_PRESENT_RETICLE_VA 0x00063000u  /* thiscall (): the part, or 0 */
#define HUD_STATE_NUMBER_VA    0x000817D0u  /* thiscall () */
#define HUD_SPEED_VA           0x00081830u  /* thiscall () -> ST0: slot +0x38 of what is at +0x130 */
#define HUD_VEC3_SUB_VA        0x000D4820u  /* registers: out, a; (b) */
#define HUD_SQRT_VA            0x000D4160u  /* stdcall (float) -> ST0 */
#define HUD_ABS_VA             0x000D41A0u
#define HUD_NEAR_HEIGHT_VA     0x00228ED8u  /* 0.25f */
#define HUD_CHARACTER_IN       0xCCDE9C0Eu  /* "in_character" */
#define HUD_PART_TAKEOFF       0x2E85B141u
#define HUD_PART_2B3D35CA      0x2B3D35CAu
enum { HUD_STATE_STANDING = 0x258 };
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t player_mode; } HudPlayersMode;             /* +0x1C */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t place_vtable; } HudPlaced;                 /* +0x18 */
typedef struct { ViewVec3 away, ship, other; } PromptFrame;
_Static_assert(sizeof(PromptFrame) == 0x24, "PromptFrame size");

/* where a thing is: slot 0 of its interface at +0x18 */
static uint32_t hud_place_of(uint32_t thing)
{
    const uint32_t place = thing + (uint32_t)offsetof(HudPlaced, place_vtable);
    return guest_thiscall(GUEST_U32(GUEST_U32(place)), place, 0, NULL);
}
static double hud_float_of(uint32_t va, float argument)
{
    const uint32_t bits = mark_float_bits(argument);
    guest_thiscall(va, 0, 1, &bits);
    return guest_pop_st0();
}

static uint32_t hud_present_prompt(uint32_t page, uint32_t frame)
{
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    PromptFrame *f = GUEST(PromptFrame, frame);
    const uint32_t shown = guest_thiscall(HUD_PRESENT_RETICLE_VA, page, 0, NULL);
    if (shown)
        return shown;
    const uint32_t players = hud_players();
    if (!players || GUEST_U32(GUEST(const HudPlayersMode, players)->player_mode) != HUD_CHARACTER_IN)
        return 0;
    const uint32_t ship = GUEST(const HudPlayers, players)->third, other = GUEST(const HudPlayers, players)->second;
    if (guest_thiscall(HUD_STATE_NUMBER_VA, ship, 0, NULL) != HUD_STATE_STANDING)
        return 0;
    f->other = *GUEST(const ViewVec3, hud_place_of(other));
    f->ship = *GUEST(const ViewVec3, hud_place_of(ship));
    const uint32_t ship_place = frame + (uint32_t)offsetof(PromptFrame, ship);
    guest_call(HUD_VEC3_SUB_VA, frame + (uint32_t)offsetof(PromptFrame, away),
               frame + (uint32_t)offsetof(PromptFrame, other), 1, &ship_place);
    const double flat = x87_add(x87_mul(f->away.y, f->away.y), x87_mul(f->away.x, f->away.x));
    if (!(hud_float_of(HUD_SQRT_VA, (float)flat) < one)
        || !(hud_float_of(HUD_ABS_VA, f->away.z) < *GUEST(const float, HUD_NEAR_HEIGHT_VA)))
        return 0;
    guest_thiscall(HUD_SPEED_VA, other, 0, NULL);
    const uint32_t part = guest_pop_st0() < one ? HUD_PART_TAKEOFF : HUD_PART_2B3D35CA;
    return guest_thiscall(HUD_FIND_PART_VA, page, 1, &part);
}

/* thiscall, plain ret; 0x24 bytes of locals and three saved registers; reached through a vtable
 * (0x0022ACD0, slot 5), whose callers take the part. The methods it asks have no known bound: declines. */
void view_glue_hud_present_prompt(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x30u;
    g_eax = hud_present_prompt(g_ecx, entry - 0x24u);
    g_esp = entry;
    guest_return(0);
}

/* 0x00061AB0: put the HUD's targets away: every page's `target` part is told, a reticle's state is brought
 * back to rest first, and no target is current. */
#define HUD_PART_TARGET          0xD6A8B702u  /* "target" */
#define HUD_KIND_RETICLE         0x92102CE7u
#define RETICLE_REST_VA          0x00062030u  /* thiscall () */
#define HUD_PART_SHOW_VA         0x000F9350u  /* thiscall (byte): pair_set_sync_direction */
enum { HUD_NO_TARGET = -1 };
typedef struct { uint32_t next, prev, page; } HudPageNode;
typedef struct {
    uint8_t  unknown_0x00[0x44];
    uint32_t pages;              /* +0x44  a ring of HudPageNode, this its head */
    uint8_t  unknown_0x48[0x68];
    uint32_t target;             /* +0xB0 */
    uint32_t unknown_0xB4;
    int32_t  target_index;       /* +0xB8 */
} HudTargets;
_Static_assert(offsetof(HudTargets, target) == 0xB0, "HudTargets layout");
_Static_assert(offsetof(HudTargets, target_index) == 0xB8, "HudTargets layout");

static void hud_targets_put_away(uint32_t targets_va)
{
    static const uint32_t named = HUD_PART_TARGET, kind = HUD_KIND_RETICLE, off = 0;
    HudTargets *targets = GUEST(HudTargets, targets_va);
    const uint32_t ring = targets_va + (uint32_t)offsetof(HudTargets, pages);
    for (uint32_t at = targets->pages; at != ring; at = GUEST(const HudPageNode, at)->next) {
        const uint32_t part = guest_thiscall(HUD_FIND_PART_VA, GUEST(const HudPageNode, at)->page, 1, &named);
        if (!part)
            continue;
        if ((uint8_t)guest_thiscall(GUEST_U32(GUEST_U32(part)), part, 1, &kind))
            guest_thiscall(RETICLE_REST_VA, part, 0, NULL);
        guest_thiscall(HUD_PART_SHOW_VA, part, 1, &off);
    }
    targets->target = 0;
    targets->target_index = HUD_NO_TARGET;
}

/* thiscall, plain ret, four saved registers; its one caller reads no result */
void view_glue_hud_targets_put_away(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    hud_targets_put_away(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00060CA0: draw everything the round map shows, each as one mark (0x00060890): north; the people who
 * are aware of the player or hypnotized; the script's groups; the landing zones in reach, or the ship; the
 * missions that can be started from where the player is; the script's regions and tags. */
#define ROUND_MAP_DRAWER_VA      0x00250E60u  /* an object whose slot +0x38 is called first */
#define ROUND_MAP_WORLD_VA       0x0025AB54u
#define ROUND_MAP_SCRIPTED_VA    0x0025B160u  /* what scripts put on it: RadarLists in script.c */
#define ROUND_MAP_FAR_VA         0x0022A9F8u  /* 10000.0f: how far away north is */
#define ROUND_MAP_MARK_VA        0x00060890u  /* thiscall (frame, position, mark) */
#define ROUND_MAP_HYPNOTIZED_VA  0x00016E80u  /* thiscall () -> al */
#define ROUND_MAP_IN_GROUP_VA    0x00111550u  /* thiscall on an id table: (group) -> al */
#define ROUND_MAP_SAME_BODY_VA   0x00082550u  /* thiscall on the players () -> al: +0x30 is +0x34 */
#define ROUND_MAP_ZONES_VA       0x0006ACE0u  /* () -> the ring of landing zones */
#define ROUND_MAP_ZONE_NOW_VA    0x0006ACB0u  /* () */
#define ROUND_MAP_MISSIONS_ON_VA 0x0006BD10u  /* () -> al */
#define ROUND_MAP_MISSIONS_VA    0x0006BD00u  /* () -> the ring of missions */
#define ROUND_MAP_MISSION_NOW_VA 0x0006BD20u  /* () */
#define ROUND_MAP_MISSION_DONE_VA 0x00070800u /* thiscall on the mission () -> al */
#define ROUND_MAP_TAGS_VA        0x00286774u
#define ROUND_MAP_TAG_FIND_VA    0x0010E3F0u  /* thiscall (hash) -> the tag, or 0 */
#define ROUND_MAP_PLACEMENTS_VA  0x0025B164u
#define ROUND_MAP_PLACEMENT_VA   0x00063E30u  /* thiscall (the id's address) -> the placement, or 0 */
#define ROUND_MAP_OBJECT_VA      0x00109F70u  /* register: the id's address -> the object, or 0 */
#define MARK_NORTH               0x7DED5669u
#define MARK_AWARE               0x02E1CB5Eu
#define MARK_HYPNOTIZED          0xE6FD3C1Cu
#define MARK_SHIP                0x0E997BF6u
#define MAP_KIND_PERSON          0x54473A6Eu
#define MAP_KIND_BUILDING        0xAB958B2Cu
#define MAP_STATE_FALLING        0x02670AF1u
#define MARK_ANY_DISTANCE        3.40282347e+38f
enum { MAP_FLAG_AWARE = 1 << 11, MAP_PLAYER_NEITHER = 0, MAP_PLAYER_ON_FOOT, MAP_PLAYER_IN_SHIP };

typedef struct { uint32_t next, prev, thing; } MapNode;
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t people; } RoundMapWorld;                   /* +0x1C  a ring */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x004[0x14];
    uint32_t place_vtable;       /* +0x018 */
    uint32_t config;             /* +0x01C */
    uint8_t  unknown_0x020[0x9C];
    uint32_t life_vtable;        /* +0x0BC  slot +0x48: is it dead */
    uint8_t  unknown_0x0C0[0x14];
    uint32_t state;              /* +0x0D4  of a building: a type's first word */
    uint8_t  unknown_0x0D8[0x54];
    uint32_t flags;              /* +0x12C */
} MapThing;
_Static_assert(offsetof(MapThing, life_vtable) == 0xBC, "MapThing layout");
_Static_assert(offsetof(MapThing, state) == 0xD4, "MapThing layout");
_Static_assert(offsetof(MapThing, flags) == 0x12C, "MapThing layout");
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t is_kind; } MapThingVtable;                 /* +0x1C  (kind) -> al */
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t is_dead; } MapLifeVtable;                  /* +0x48  () -> al */
typedef struct { uint8_t unknown_0x00[0x78]; uint32_t mark; float reach; } MapMarkConfig;        /* +0x78, +0x7C */
_Static_assert(offsetof(MapMarkConfig, mark) == 0x78, "MapMarkConfig layout");
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t config;             /* +0x1C  MapMarkConfig */
    uint8_t  unknown_0x20[0xA0];
    uint8_t  is_open;            /* +0xC0 */
    uint8_t  unknown_0xC1[0x13];
    uint32_t region;             /* +0xD4  MapRegion */
} MapZone;
_Static_assert(offsetof(MapZone, is_open) == 0xC0, "MapZone layout");
_Static_assert(offsetof(MapZone, region) == 0xD4, "MapZone layout");
typedef struct { uint8_t unknown_0x00[0x40]; ViewVec3 centre; } MapRegion;                       /* +0x40 */
typedef struct { uint8_t unknown_0x00[0x44]; uint32_t from; } MapMissionType;                    /* +0x44  MAP_PLAYER_... */
typedef struct { uint32_t type, giver; } MapMission;
typedef struct { uint32_t next, prev; RoundMapMark mark; uint32_t id, region; } MapScriptedNode;
_Static_assert(offsetof(MapScriptedNode, region) == 0x18, "MapScriptedNode layout");
typedef struct {
    uint32_t regions;            /* +0x00  rings of MapScriptedNode */
    uint8_t  unknown_0x04[0x20];
    uint32_t tags;               /* +0x24 */
    uint8_t  unknown_0x28[0x20];
    uint32_t groups;             /* +0x48 */
    uint8_t  unknown_0x4C[0x20];
    float    north_x, north_y;   /* +0x6C */
} MapScripted;
_Static_assert(offsetof(MapScripted, tags) == 0x24, "MapScripted layout");
_Static_assert(offsetof(MapScripted, groups) == 0x48, "MapScripted layout");
_Static_assert(offsetof(MapScripted, north_x) == 0x6C, "MapScripted layout");
typedef struct { uint8_t unknown_0x00[0x34]; uint32_t ship; } MapPlayers;                        /* +0x34 */
typedef struct { uint8_t unknown_0x00[4]; uint32_t members; } MapTagVtable;                      /* +0x04 */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t is_gone; uint32_t unknown_0x34, position; } MapPlacementVtable;
_Static_assert(offsetof(MapPlacementVtable, is_gone) == 0x30, "MapPlacementVtable layout");
_Static_assert(offsetof(MapPlacementVtable, position) == 0x38, "MapPlacementVtable layout");
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t begin; } MapDrawerVtable;                  /* +0x38 */
_Static_assert(offsetof(MapDrawerVtable, begin) == 0x38, "MapDrawerVtable layout");
typedef struct { uint8_t unknown_0x00[0xD8]; float ship_reach; } MapWithShip;                    /* +0xD8 */
_Static_assert(offsetof(MapWithShip, ship_reach) == offsetof(RoundMap, unread_0xD8), "MapWithShip layout");

/* the original's locals: two marks, one of them sharing its place with north's position */
typedef struct { RoundMapMark mark; union { RoundMapMark second; ViewVec3 north; } u; } MapDrawFrame;
_Static_assert(sizeof(MapDrawFrame) == 0x18, "MapDrawFrame size");
typedef struct { uint32_t map, map_frame, mark, second; } MapDraw;           /* the last two are the marks' addresses */

static void map_draw(const MapDraw *d, uint32_t position, uint32_t mark)
{
    const uint32_t arguments[3] = { d->map_frame, position, mark };
    guest_thiscall(ROUND_MAP_MARK_VA, d->map, 3, arguments);
}
static void map_mark_set(uint32_t mark_va, uint32_t name, float reach, bool is_current)
{
    RoundMapMark *mark = GUEST(RoundMapMark, mark_va);
    mark->name = name;
    mark->reach = reach;
    mark->is_current = is_current;
}
static bool map_ask(uint32_t va) { return (uint8_t)guest_call(va, 0, 0, 0, NULL) != 0; }
static uint32_t map_scripted(void) { return GUEST_U32(ROUND_MAP_SCRIPTED_VA); }
static uint32_t map_people(void) { return GUEST_U32(ROUND_MAP_WORLD_VA) + (uint32_t)offsetof(RoundMapWorld, people); }
static bool map_thing_is_dead(uint32_t thing)
{
    const uint32_t life = thing + (uint32_t)offsetof(MapThing, life_vtable);
    return (uint8_t)guest_thiscall(GUEST(const MapLifeVtable, GUEST_U32(life))->is_dead, life, 0, NULL) != 0;
}
static bool map_thing_is(uint32_t thing, uint32_t kind)
{
    return (uint8_t)guest_thiscall(GUEST(const MapThingVtable, GUEST(const MapThing, thing)->vtable)->is_kind,
                                   thing, 1, &kind) != 0;
}

static void map_draw_north(const MapDraw *d, uint32_t position)
{
    const float far_away = *GUEST(const float, ROUND_MAP_FAR_VA);
    const MapScripted *scripted = GUEST(const MapScripted, map_scripted());
    *GUEST(ViewVec3, position) = (ViewVec3){ (float)x87_mul(scripted->north_x, far_away),
                                             (float)x87_mul(scripted->north_y, far_away), 0.0f };
    map_mark_set(d->mark, MARK_NORTH, MARK_ANY_DISTANCE, false);
    map_draw(d, position, d->mark);
}

static void map_draw_people(const MapDraw *d)
{
    const uint32_t ring = map_people();
    for (uint32_t at = GUEST_U32(ring); at != ring; at = GUEST(const MapNode, at)->next) {
        const MapNode *node = GUEST(const MapNode, at);
        if (map_thing_is_dead(node->thing))
            continue;
        if (GUEST(const MapThing, node->thing)->flags & MAP_FLAG_AWARE) {
            map_mark_set(d->second, MARK_AWARE, MARK_ANY_DISTANCE, true);
            map_draw(d, hud_place_of(node->thing), d->second);
        }
        const uint32_t person = node->thing;
        if (person && map_thing_is(person, MAP_KIND_PERSON)
            && (uint8_t)guest_thiscall(ROUND_MAP_HYPNOTIZED_VA, person, 0, NULL)) {
            map_mark_set(d->mark, MARK_HYPNOTIZED, MARK_ANY_DISTANCE, true);
            map_draw(d, hud_place_of(person), d->mark);
        }
    }
}

/* the living of a group who are not aware of the player: those have their mark already */
static void map_draw_group(const MapDraw *d, uint32_t group_va)
{
    const uint32_t ring = map_people();
    for (uint32_t at = GUEST_U32(ring); at != ring; at = GUEST(const MapNode, at)->next) {
        const MapNode *node = GUEST(const MapNode, at);
        if ((GUEST(const MapThing, node->thing)->flags & MAP_FLAG_AWARE) || map_thing_is_dead(node->thing))
            continue;
        if ((uint8_t)guest_thiscall(ROUND_MAP_IN_GROUP_VA, GUEST(const MapThing, node->thing)->config, 1,
                                    &GUEST(const MapScriptedNode, group_va)->id))
            map_draw(d, hud_place_of(node->thing), group_va + (uint32_t)offsetof(MapScriptedNode, mark));
    }
}

static void map_draw_zones(const MapDraw *d)
{
    uint32_t at = GUEST_U32(guest_call(ROUND_MAP_ZONES_VA, 0, 0, 0, NULL));
    for (; at != guest_call(ROUND_MAP_ZONES_VA, 0, 0, 0, NULL); at = GUEST(const MapNode, at)->next) {
        const MapNode *node = GUEST(const MapNode, at);
        const MapZone *zone = GUEST(const MapZone, node->thing);
        if (!zone->is_open || !GUEST(const MapMarkConfig, zone->config)->mark)
            continue;
        const uint32_t zone_va = node->thing;
        const MapMarkConfig *config = GUEST(const MapMarkConfig, zone->config);
        const bool is_current = guest_call(ROUND_MAP_ZONE_NOW_VA, 0, 0, 0, NULL) == zone_va;
        map_mark_set(d->second, config->mark, config->reach, is_current);
        map_draw(d, GUEST(const MapZone, node->thing)->region + (uint32_t)offsetof(MapRegion, centre), d->second);
    }
}

/* for who has the ship's body the zones, else the ship; returns where that puts the player (MAP_PLAYER_...).
 * The first question is asked twice (kept). */
static uint32_t map_draw_zones_or_ship(const MapDraw *d)
{
    const uint32_t players = hud_players();
    if (!players)
        return MAP_PLAYER_NEITHER;
    if ((uint8_t)guest_thiscall(ROUND_MAP_SAME_BODY_VA, players, 0, NULL)) {
        map_draw_zones(d);
        return MAP_PLAYER_ON_FOOT;
    }
    if ((uint8_t)guest_thiscall(ROUND_MAP_SAME_BODY_VA, players, 0, NULL))
        return MAP_PLAYER_NEITHER;
    const uint32_t ship = GUEST(const MapPlayers, players)->ship;
    map_mark_set(d->second, MARK_SHIP, GUEST(const MapWithShip, d->map)->ship_reach, false);
    map_draw(d, hud_place_of(ship), d->second);
    return MAP_PLAYER_IN_SHIP;
}

static void map_draw_missions(const MapDraw *d, uint32_t player_is)
{
    uint32_t at = GUEST_U32(guest_call(ROUND_MAP_MISSIONS_VA, 0, 0, 0, NULL));
    for (; at != guest_call(ROUND_MAP_MISSIONS_VA, 0, 0, 0, NULL); at = GUEST(const MapNode, at)->next) {
        const MapNode *node = GUEST(const MapNode, at);
        const MapMission *mission = GUEST(const MapMission, node->thing);
        if (!mission->giver || !mission->type || GUEST(const MapMissionType, mission->type)->from != player_is)
            continue;
        if ((uint8_t)guest_thiscall(ROUND_MAP_MISSION_DONE_VA, node->thing, 0, NULL))
            continue;
        const uint32_t mission_va = node->thing, giver = GUEST(const MapMission, mission_va)->giver;
        const MapMarkConfig *config = GUEST(const MapMarkConfig, GUEST(const MapThing, giver)->config);
        if (!config->mark)
            continue;
        const bool is_current = guest_call(ROUND_MAP_MISSION_NOW_VA, 0, 0, 0, NULL) == mission_va;
        map_mark_set(d->second, config->mark, config->reach, is_current);
        map_draw(d, hud_place_of(giver), d->second);
    }
}

/* one object of a tag, unless it is gone or a building that is falling */
static void map_draw_tagged(const MapDraw *d, uint32_t id_va, uint32_t mark)
{
    const uint32_t placement = guest_thiscall(ROUND_MAP_PLACEMENT_VA, GUEST_U32(ROUND_MAP_PLACEMENTS_VA), 1, &id_va);
    if (!placement
        || (uint8_t)guest_thiscall(GUEST(const MapPlacementVtable, GUEST_U32(placement))->is_gone, placement, 0, NULL))
        return;
    const uint32_t object = guest_call(ROUND_MAP_OBJECT_VA, id_va, 0, 0, NULL);
    if (object && map_thing_is(object, MAP_KIND_BUILDING)) {
        const uint32_t state = GUEST(const MapThing, object)->state;
        if (state && GUEST_U32(state) == MAP_STATE_FALLING)
            return;
    }
    map_draw(d, guest_thiscall(GUEST(const MapPlacementVtable, GUEST_U32(placement))->position, placement, 0, NULL), mark);
}

static void map_draw_tag(const MapDraw *d, uint32_t node_va)
{
    const uint32_t tag = guest_thiscall(ROUND_MAP_TAG_FIND_VA, GUEST_U32(ROUND_MAP_TAGS_VA), 1,
                                        &GUEST(const MapScriptedNode, node_va)->id);
    if (!tag)
        return;
    const uint32_t ids = guest_thiscall(GUEST(const MapTagVtable, GUEST_U32(tag))->members, tag, 0, NULL);
    for (uint32_t i = 0; i != GUEST_U32(ids); i++)           /* how many, then the ids */
        map_draw_tagged(d, ids + (i + 1u) * (uint32_t)sizeof(uint32_t), node_va + (uint32_t)offsetof(MapScriptedNode, mark));
}

/* what the script put on the map: `list` is one of its rings, read again each time */
static void map_draw_scripted(const MapDraw *d, uint32_t list)
{
    uint32_t at = GUEST_U32(map_scripted() + list);
    for (; at != map_scripted() + list; at = GUEST(const MapScriptedNode, at)->next) {
        if (list == offsetof(MapScripted, groups))
            map_draw_group(d, at);
        else if (list == offsetof(MapScripted, tags))
            map_draw_tag(d, at);
        else
            map_draw(d, GUEST(const MapScriptedNode, at)->region + (uint32_t)offsetof(MapRegion, centre),
                     at + (uint32_t)offsetof(MapScriptedNode, mark));
    }
}

static void round_map_draw_marks(uint32_t map, uint32_t map_frame, uint32_t frame)
{
    const MapDraw d = { map, map_frame, frame + (uint32_t)offsetof(MapDrawFrame, mark), frame + (uint32_t)offsetof(MapDrawFrame, u) };
    const uint32_t drawer = GUEST_U32(ROUND_MAP_DRAWER_VA);
    guest_thiscall(GUEST(const MapDrawerVtable, GUEST_U32(drawer))->begin, drawer, 0, NULL);
    map_draw_north(&d, d.second);
    map_draw_people(&d);
    map_draw_scripted(&d, (uint32_t)offsetof(MapScripted, groups));
    const uint32_t player_is = map_draw_zones_or_ship(&d);
    if (map_ask(ROUND_MAP_MISSIONS_ON_VA))
        map_draw_missions(&d, player_is);
    map_draw_scripted(&d, (uint32_t)offsetof(MapScripted, regions));
    map_draw_scripted(&d, (uint32_t)offsetof(MapScripted, tags));
}

/* thiscall (the map's frame), ret 4; 0x20 bytes of locals and four saved registers; its one caller reads no
 * result. Drawing has no bound here: view_writes_decline. */
void view_glue_round_map_draw_marks(void)
{
    const uint32_t entry = g_esp, map_frame = guest_arg(0);
    g_esp = entry - 0x30u;
    round_map_draw_marks(g_ecx, map_frame, entry - 0x18u);
    g_esp = entry;
    guest_return(4);
}

/* 0x0006F440: should a part of the HUD show, by a comparison of one of the players' numbers with
 * one it holds? 2 for yes, 1 for no. The number is the player's health (D567B431) or the
 * ammunition of its ability (72572773; ammunition is a guess), unless a byte of the ability's
 * config says otherwise. */
#define COMPARE_FLOAT_VA     0x0006F340u   /* thiscall (float *) -> bool: stored_float_compare */
#define COMPARE_INT_VA       0x0006E2F0u   /* thiscall (int *) -> bool: stored_compare */
#define WATCHES_HEALTH       0xD567B431u
#define WATCHES_AMMUNITION   0x72572773u
enum { HUD_PART_HIDDEN = 1, HUD_PART_SHOWN = 2 };
typedef struct {
    uint8_t  unknown_0x00[0x9C];
    uint32_t watches;            /* +0x9C */
    uint32_t whose;              /* +0xA0  0, 1 or 2 */
    uint8_t  health_test[8];     /* +0xA4  a number and which comparison */
    uint8_t  ammunition_test[8]; /* +0xAC */
} HudCondition;
_Static_assert(offsetof(HudCondition, health_test) == 0xA4, "HudCondition layout");
_Static_assert(offsetof(HudCondition, ammunition_test) == 0xAC, "HudCondition layout");
typedef struct { uint8_t unknown_0x00[0x18]; uint8_t is_endless; } HudAbilityConfig;     /* +0x18 */
typedef struct { uint8_t unknown_0x00[8]; uint32_t amount; } HudHealthVtable;            /* +0x08: () -> float */

static uint32_t hud_condition_player(const HudCondition *condition)
{
    const uint32_t players_va = hud_players();
    const HudPlayers *players = GUEST(const HudPlayers, players_va);
    if (!players_va)
        return 0;
    return condition->whose == 0 ? players->player : condition->whose == 1 ? players->second
         : condition->whose == 2 ? players->third : 0;
}

static bool hud_condition_holds(uint32_t condition_va, uint32_t local_va)
{
    const HudCondition *condition = GUEST(const HudCondition, condition_va);
    const uint32_t player = hud_condition_player(condition);
    if (!player)
        return false;
    if (condition->watches == WATCHES_HEALTH) {
        const uint32_t health = player + (uint32_t)offsetof(HudPlayer, health);
        guest_thiscall(GUEST(const HudHealthVtable, GUEST_U32(health))->amount, health, 0, NULL);
        *GUEST(float, local_va) = (float)guest_pop_st0();
        return (uint8_t)guest_thiscall(COMPARE_FLOAT_VA, condition_va + (uint32_t)offsetof(HudCondition, health_test), 1, &local_va) != 0;
    }
    const uint32_t ability = condition->watches == WATCHES_AMMUNITION ? hud_ability(player) : 0;
    if (!ability || GUEST(const HudAbilityConfig, GUEST(const HudAbility, ability)->config)->is_endless)
        return false;
    GUEST_U32(local_va) = GUEST(const HudAbility, ability)->ammunition;
    return (uint8_t)guest_thiscall(COMPARE_INT_VA, condition_va + (uint32_t)offsetof(HudCondition, ammunition_test), 1, &local_va) != 0;
}

static uint32_t hud_condition_shows(uint32_t condition, uint32_t local_va)
{
    return hud_condition_holds(condition, local_va) ? HUD_PART_SHOWN : HUD_PART_HIDDEN;
}

/* thiscall, plain ret; the number is the only local, one saved register below it. It writes
 * nothing but that: what it calls only reads. */
void view_glue_hud_condition_shows(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = hud_condition_shows(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}
