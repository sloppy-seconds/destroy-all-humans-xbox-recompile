/*
 * Clipping a line segment against a convex volume given as a list of planes
 * (Cyrus-Beck): the volume's owner holds the plane array and its count.
 */
#include "readable.h"
#include <stdbool.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

typedef struct { float x, y, z, w; } ClipVec4;

/* A plane: its normal in x, y, z and its offset in w. */
typedef ClipVec4 ClipPlane;

typedef struct {
    uint8_t  unknown_0x00[0xD4];
    uint32_t planes;            /* +0xD4  ClipPlane * */
    int32_t  plane_count;       /* +0xD8 */
} ConvexVolume;
_Static_assert(offsetof(ConvexVolume, planes) == 0xD4, "ConvexVolume layout");
_Static_assert(offsetof(ConvexVolume, plane_count) == 0xD8, "ConvexVolume layout");

/* A segment's two ends: start at +0x00, end at +0x10. */
typedef struct { ClipVec4 start, end; } ClipSegment;

/* The clip result: the entry plane's normal (+0x00), an index slot set to -1 (+0x10),
 * and the fraction along the segment (+0x14), which holds the furthest allowed
 * fraction on the way in and the entry fraction on the way out. */
typedef struct {
    ClipVec4 plane;             /* +0x00 */
    int32_t  index;             /* +0x10 */
    float    fraction;          /* +0x14 */
} ClipResult;
_Static_assert(offsetof(ClipResult, fraction) == 0x14, "ClipResult layout");

/* a point's signed distance to a plane: (x*nx + y*ny) + (z*nz + w), single precision */
static float plane_distance(const ClipPlane *plane, const ClipVec4 *p)
{
    float x = plane->x * p->x, y = plane->y * p->y, z = plane->z * p->z;
    return (y + x) + (z + plane->w);
}

/* 0x001A6210: clip the segment against every plane of the volume, last plane first.
 * Each plane gives the distances da, db of the two ends; where they differ in sign
 * the crossing is at t = da / (da - db) (x87 single precision). A plane whose start
 * is outside (da < 0, or not a number) and end inside raises the entry fraction
 * (the largest t so far; ties take the later plane, and its normal is kept); a start
 * inside and end outside lowers the exit fraction (the smallest t). Both ends outside
 * skips the plane; both inside rejects the clip (kept: the original does).
 * The clip fails when the exit falls below the entry or no entry was found.
 * On success the result holds the entry plane's normal and the entry fraction. */
static bool convex_clip_segment(const ConvexVolume *volume, const ClipSegment *segment, ClipResult *result)
{
    const float zero = *GUEST(const float, GAME_FLOAT_0_VA);
    const ClipPlane *planes = GUEST(const ClipPlane, volume->planes);
    float entry = -1.0f, exit = result->fraction;
    ClipPlane entry_plane = { 0 };     /* only read once an entry was found */
    int32_t i = (int32_t)((uint32_t)volume->plane_count - 1u);

    for (; i >= 0; i--) {
        float da = plane_distance(&planes[i], &segment->start);
        float db = plane_distance(&planes[i], &segment->end);
        bool start_outside = da < zero || da != da;
        bool end_outside = db < zero || db != db;
        double t;
        if (!start_outside) {
            if (!end_outside)
                return false;
            t = x87_div(da, x87_sub(da, db));
            if (entry <= t) {
                entry = (float)t;
                entry_plane = planes[i];
            }
        } else {
            if (end_outside)
                continue;
            t = x87_div(da, x87_sub(da, db));
            if (!(exit < t))
                exit = (float)t;
        }
        if (exit < entry)
            return false;
    }
    if (entry < zero)
        return false;
    result->plane = entry_plane;
    result->fraction = entry;
    result->index = -1;
    return true;
}

/* thiscall, arguments (result byte, segment, clip result); eax ends as the result byte's
 * address (1 when the segment enters the volume) */
void clipping_glue_convex_clip_segment(void)
{
    uint32_t result_byte = guest_arg(0);
    *GUEST(uint8_t, result_byte) = convex_clip_segment(GUEST(const ConvexVolume, g_ecx),
                                                       GUEST(const ClipSegment, guest_arg(1)),
                                                       GUEST(ClipResult, guest_arg(2)));
    g_eax = result_byte;
    guest_return(12);
}

int clipping_writes_convex_clip_segment(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(0), 1);
    return add_write_range(out, max, n, guest_arg(2), sizeof(ClipResult));
}

/* 0x000B71E0 (slot +0x20 of the box shape's vtable 0x00230E90): where does the segment enter
 * a box centred on the origin? The box is its half extents. Along each axis the two faces
 * at +h and -h cut the segment at t = s / (s - e), where s and e are the signed distances of
 * the start and the end from the face: s = sign * start - h, e = sign * end - h. A face the
 * start is outside of raises the entry fraction, one it is inside of lowers the exit. */
typedef struct { uint8_t unknown_0x00[0x10]; float half[4]; } BoxShape;                /* +0x10 */
_Static_assert(offsetof(BoxShape, half) == 0x10, "BoxShape layout");
enum { AXIS_X = 1, AXIS_Y = 2, AXIS_Z = 4 };

/* which axes have the point at or beyond +h (or at or beyond -h, the other way) */
static uint32_t axes_above(const ClipVec4 *p, const float half[4])
{
    return (half[0] <= p->x ? AXIS_X : 0) | (half[1] <= p->y ? AXIS_Y : 0) | (half[2] <= p->z ? AXIS_Z : 0);
}

static uint32_t axes_below(const ClipVec4 *p, const float half[4])
{
    return (p->x <= -half[0] ? AXIS_X : 0) | (p->y <= -half[1] ? AXIS_Y : 0) | (p->z <= -half[2] ? AXIS_Z : 0);
}

typedef struct { float entry, exit; } ClipSpan;

/* One pass over the three faces of one sign, z first; false once the exit is before the
 * entry. `outside`: the faces either end is outside of; the normal is that of the last face
 * which raised the entry. */
static bool box_clip_faces(const float half[4], const ClipSegment *segment, float sign, uint32_t outside,
                           uint32_t start_outside, ClipSpan *span, float normal[4])
{
    const float *start = &segment->start.x, *end = &segment->end.x;
    for (int axis = 2; axis >= 0; axis--) {
        if (!(outside & (1u << axis)))
            continue;
        const double s = x87_add(x87_mul(sign, start[axis]), -half[axis]);
        const double e = x87_add(x87_mul(sign, end[axis]), -half[axis]);
        const double t = x87_div(s, x87_sub(s, e));
        if (start_outside & (1u << axis)) {
            if (t >= span->entry) {
                span->entry = (float)t;
                for (int i = 0; i < 4; i++)
                    normal[i] = 0.0f;
                normal[axis] = sign;
            }
        } else if (!(span->exit < t)) {
            span->exit = (float)t;
        }
        if (span->exit < span->entry)
            return false;
    }
    return true;
}

/* `normal` is the original's own local: it is copied out as it is when no face raised the entry */
static bool box_clip_segment(const BoxShape *box, const ClipSegment *segment, ClipResult *result, float normal[4])
{
    const uint32_t start_above = axes_above(&segment->start, box->half);
    const uint32_t start_below = axes_below(&segment->start, box->half);
    const uint32_t end_above = axes_above(&segment->end, box->half);
    const uint32_t end_below = axes_below(&segment->end, box->half);
    ClipSpan span = { 0.0f, result->fraction };

    if ((start_above & end_above) || (start_below & end_below))
        return false;                    /* both ends beyond the same face */
    if (!(start_above | start_below))
        return false;                    /* starts inside */
    if (!box_clip_faces(box->half, segment, *GUEST(const float, GAME_FLOAT_1_VA),
                        end_above | start_above, start_above, &span, normal)
        || !box_clip_faces(box->half, segment, *GUEST(const float, GAME_FLOAT_MINUS_1_VA),
                           start_below | end_below, start_below, &span, normal))
        return false;
    memcpy(&result->plane, normal, sizeof result->plane);
    result->fraction = span.entry;
    result->index = -1;
    return true;
}

/* thiscall, arguments (result byte, segment, clip result); ret 0xC; eax ends as the result
 * byte's address. The normal is the 16-byte aligned local 0x20 below the saved ebp. */
void clipping_glue_box_clip_segment(void)
{
    const uint32_t result_byte = guest_arg(0), normal = ((g_esp - 4u) & ~15u) - 0x20u;
    *GUEST(uint8_t, result_byte) = box_clip_segment(GUEST(const BoxShape, g_ecx),
                                                    GUEST(const ClipSegment, guest_arg(1)),
                                                    GUEST(ClipResult, guest_arg(2)), GUEST(float, normal));
    g_eax = result_byte;
    guest_return(12);
}

/* 0x000B74B0 (slot +0x24 of the convex shapes' vtables): cast a ray, given in the shape's own
 * space, and report a hit. The shape's clip routine (slot +0x20) looks no further than the
 * collector's nearest hit so far; the entry normal is turned into world space,
 * n = (column0 * x + column1 * y) + column2 * z, and the hit handed to the collector. */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t clip; } ConvexShapeVtable;       /* +0x20 */
_Static_assert(offsetof(ConvexShapeVtable, clip) == 0x20, "ConvexShapeVtable layout");
typedef struct { uint8_t unknown_0x00[0x20]; float column[3][4]; } ShapeTransform;     /* +0x20 */
_Static_assert(offsetof(ShapeTransform, column) == 0x20, "ShapeTransform layout");
typedef struct { uint32_t shape, key, transform; } RayCastBody;    /* +0x04 key, +0x08 ShapeTransform * */
typedef struct { uint32_t add_hit, add_point; } HitCollectorVtable;   /* (body, result); (contact point) */
typedef struct { uint32_t vtable; float nearest; } HitCollector;      /* +0x04  fraction of the nearest hit */

/* what the original keeps on its stack */
typedef struct {
    uint8_t    unknown_0x00[0x0F];
    uint8_t    hit;              /* +0x0F */
    ClipResult result;           /* +0x10 */
} RayCastFrame;
_Static_assert(offsetof(RayCastFrame, hit) == 0x0F, "RayCastFrame layout");
_Static_assert(offsetof(RayCastFrame, result) == 0x10, "RayCastFrame layout");

static void normal_to_world(ClipVec4 *n, const ShapeTransform *transform)
{
    const float (*c)[4] = transform->column;
    const float x = n->x, y = n->y, z = n->z;
    float turned[4];
    for (int i = 0; i < 4; i++)
        turned[i] = (c[0][i] * x + c[1][i] * y) + c[2][i] * z;
    *n = (ClipVec4){ turned[0], turned[1], turned[2], turned[3] };
}

static void convex_cast_ray(uint32_t shape_va, uint32_t segment_va, uint32_t body_va, uint32_t collector_va,
                            uint32_t frame_va)
{
    const uint32_t result_va = frame_va + (uint32_t)offsetof(RayCastFrame, result);
    const uint32_t clip_args[3] = { frame_va + (uint32_t)offsetof(RayCastFrame, hit), segment_va, result_va };
    const uint32_t hit_args[2] = { body_va, result_va };
    const HitCollector *collector = GUEST(const HitCollector, collector_va);
    const RayCastBody *body = GUEST(const RayCastBody, body_va);
    ClipResult *result = GUEST(ClipResult, result_va);
    const uint32_t clip = GUEST(const ConvexShapeVtable, *GUEST(const uint32_t, shape_va))->clip;

    result->fraction = collector->nearest;
    if (!*GUEST(const uint8_t, guest_thiscall(clip, shape_va, 3, clip_args)))
        return;
    result->index = (int32_t)body->key;
    normal_to_world(&result->plane, GUEST(const ShapeTransform, body->transform));
    guest_thiscall(GUEST(const HitCollectorVtable, collector->vtable)->add_hit, collector_va, 2, hit_args);
}

/* thiscall, (segment, body, collector); ret 0xC; no caller reads a result. The 16-byte
 * aligned frame is 0x30 bytes. */
void clipping_glue_convex_cast_ray(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x30u;
    const uint32_t shape = g_ecx, segment = guest_arg(0), body = guest_arg(1), collector = guest_arg(2);
    g_esp = frame;
    convex_cast_ray(shape, segment, body, collector, frame);
    g_esp = entry;
    guest_return(12);
}

/* The collectors there are, by the method they take a hit with, and what each stores. */
#define COLLECT_NEAREST_HIT_VA    0x0014A1D0u    /* add_hit:   the hit at +0x10, its body at +0x30 */
#define COLLECT_ROUND_HIT_VA      0x0015B8B0u    /* add_hit:   makes a contact point for `inner` */
#define COLLECT_NEAREST_POINT_VA  0x0014A220u    /* add_point: the point at +0x10, the bodies up to +0x40 */
#define COLLECT_NEAREST_PLAIN_VA  0x0014A2F0u    /* add_point: the point at +0x10 */
#define COLLECT_ALL_POINTS_VA     0x0014A3B0u    /* add_point: a list of points */
#define COLLECT_MIRRORED_VA       0x001655C0u    /* add_point: turned round, for the collector at +0x08 */
#define COLLECT_MIRRORED_MOVED_VA 0x00165640u    /* add_point: the same, the collector at +0x20 */

typedef struct { uint8_t unknown_0x00[0x44]; uint32_t inner; } RoundHitCollector;      /* +0x44 */
typedef struct { uint8_t unknown_0x00[0x08]; uint32_t inner; } MirroredCollector;      /* +0x08 */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t inner; } MirroredMovedCollector; /* +0x20 */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t points; int32_t count; uint32_t capacity; } PointList;
_Static_assert(offsetof(RoundHitCollector, inner) == 0x44, "RoundHitCollector layout");
_Static_assert(offsetof(PointList, count) == 0x14, "PointList layout");
enum { COLLECTED_POINT_BYTES = 0x30, COLLECTOR_CAPACITY_MASK = 0x7FFFFFFF, COLLECTOR_DEPTH_MAX = 4 };

/* what a collector's add_point stores; -1 for a list that must grow, or an unknown class */
static int point_collector_ranges(GuestRange *out, int max, int n, uint32_t collector, int depth)
{
    const uint32_t nearest = collector + (uint32_t)offsetof(HitCollector, nearest);
    const uint32_t method = GUEST(const HitCollectorVtable, GUEST(const HitCollector, collector)->vtable)->add_point;
    const PointList *list = GUEST(const PointList, collector);
    if (depth > COLLECTOR_DEPTH_MAX)
        return -1;
    switch (method) {
    case COLLECT_NEAREST_POINT_VA:
        return add_write_range(out, max, n, nearest, 0x3C);
    case COLLECT_NEAREST_PLAIN_VA:
        return add_write_range(out, max, n, nearest, 0x2C);
    case COLLECT_MIRRORED_VA:
        n = add_write_range(out, max, n, nearest, sizeof(float));
        return point_collector_ranges(out, max, n, GUEST(const MirroredCollector, collector)->inner, depth + 1);
    case COLLECT_MIRRORED_MOVED_VA:
        n = add_write_range(out, max, n, nearest, sizeof(float));
        return point_collector_ranges(out, max, n, GUEST(const MirroredMovedCollector, collector)->inner, depth + 1);
    case COLLECT_ALL_POINTS_VA:
        if (list->count == (int32_t)(list->capacity & COLLECTOR_CAPACITY_MASK))
            return -1;
        n = add_write_range(out, max, n, collector + (uint32_t)offsetof(PointList, count), sizeof(int32_t));
        return add_write_range(out, max, n, list->points + (uint32_t)list->count * COLLECTED_POINT_BYTES,
                               COLLECTED_POINT_BYTES);
    default:
        return -1;
    }
}

/* The clip routines write the frame only (0x000B71E0, 0x000B7A60, 0x000B8130, 0x00165800,
 * 0x0018D9A0, 0x001A6210); the rest is the collector's. */
int clipping_writes_convex_cast_ray(GuestRange *out, int max)
{
    const uint32_t collector = guest_arg(2);
    const uint32_t nearest = collector + (uint32_t)offsetof(HitCollector, nearest);
    switch (GUEST(const HitCollectorVtable, GUEST(const HitCollector, collector)->vtable)->add_hit) {
    case COLLECT_NEAREST_HIT_VA:
        return add_write_range(out, max, 0, nearest, 0x30);
    case COLLECT_ROUND_HIT_VA:
        return point_collector_ranges(out, max, add_write_range(out, max, 0, nearest, sizeof(float)),
                                      GUEST(const RoundHitCollector, collector)->inner, 0);
    default:
        return -1;
    }
}

/* 0x000B8130: where a segment enters a sphere about the origin. With s its start, d = end - start,
 * r2 = radius^2, B = d.s and D = |d|^2, the entry fraction t solves |s + t d|^2 = r2:
 *     n = -B - sqrt(B^2 - (|p|^2 - r2) D) + n0,   t = n / D
 * from p = s, n0 = 0; but when s is more than ten times the radius away along d (B^2 > 100 r2 D)
 * from the point of the line nearest the origin, p = s (1 - n0/D) + e n0/D with n0 = -B, and B = 0,
 * so that less is lost to rounding; there a segment shorter than the radius never hits.
 * Misses: going away (B >= 0), no root, or t outside 0..1. A NaN gets past the last two tests
 * (kept). On a hit the result holds the point's direction from the centre, -1 and t. */
typedef struct { uint8_t unknown_0x00[0x0C]; float radius; } SphereShape;                   /* +0x0C */
_Static_assert(offsetof(SphereShape, radius) == 0x0C, "SphereShape layout");
#define FAR_START_FACTOR 100.0f          /* 0x00229C44 */

/* (y + x) + z of the products */
static float clip_dot3(const ClipVec4 *a, const ClipVec4 *b)
{
    return (a->y * b->y + a->x * b->x) + a->z * b->z;
}

/* start (1 - t) + end t, all four lanes */
static ClipVec4 segment_point(const ClipSegment *s, float t)
{
    const float rest = 1.0f - t;
    ClipVec4 p;
    p.x = rest * s->start.x + t * s->end.x;
    p.y = rest * s->start.y + t * s->end.y;
    p.z = rest * s->start.z + t * s->end.z;
    p.w = rest * s->start.w + t * s->end.w;
    return p;
}

static bool sphere_clip_segment(const SphereShape *sphere, const ClipSegment *segment, ClipResult *result)
{
    const ClipVec4 *s = &segment->start, *e = &segment->end;
    const ClipVec4 d = { e->x - s->x, e->y - s->y, e->z - s->z, e->w - s->w };
    const float r2 = (float)x87_mul(sphere->radius, sphere->radius);
    const float along = clip_dot3(&d, s);
    if (along >= 0.0f)
        return false;
    const float length2 = clip_dot3(&d, &d);
    ClipVec4 p = *s;
    double b = along;
    float from = 0.0f;
    if (x87_mul(x87_mul(length2, r2), FAR_START_FACTOR) < x87_mul(along, along)) {
        if (length2 < r2)
            return false;
        from = -along;
        p = segment_point(segment, (float)x87_div(from, length2));
        b = 0.0;
    }
    const double square = x87_sub(x87_mul(b, b), x87_mul(x87_sub(clip_dot3(&p, &p), r2), length2));
    if (square <= 0.0)
        return false;
    const float n = (float)x87_add(x87_sub(-b, x87_round(sqrt(square))), from);
    if (n >= length2 || n < 0.0f)
        return false;
    result->fraction = (float)x87_div(n, length2);
    p = segment_point(segment, result->fraction);
    const float per_radius = (float)x87_div(1.0, sphere->radius);
    result->index = -1;
    result->plane = (ClipVec4){ per_radius * p.x, per_radius * p.y, per_radius * p.z, per_radius * p.w };
    return true;
}

/* thiscall (hit: a byte, segment, result); ret 0xC; eax = where the byte is */
void clipping_glue_sphere_clip_segment(void)
{
    const uint32_t hit = guest_arg(0);
    const bool entered = sphere_clip_segment(GUEST(const SphereShape, g_ecx), GUEST(const ClipSegment, guest_arg(1)),
                                             GUEST(ClipResult, guest_arg(2)));
    *GUEST(uint8_t, hit) = entered ? 1 : 0;
    g_eax = hit;
    guest_return(12);
}

int clipping_writes_sphere_clip_segment(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, guest_arg(0), 1);
    return add_write_range(out, max, n, guest_arg(2), sizeof(ClipResult));
}
