/*
 * Contact updates for physical bodies: a record that carries a new pair of 3-float
 * values for a body's sub-object, applied under flags.
 */
#include "readable.h"
#include "types/camera.h"
#include "types/simulation.h"

#include "types/heap.h"
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* The body's sub-object (+0x1C of the body). */
typedef struct {
    uint8_t unknown_0x00[0x14];
    float   first[3];           /* +0x14 */
    uint8_t unknown_0x20[0x10];
    float   second[3];          /* +0x30 */
    uint8_t unknown_0x3C[0x24];
    float   distance;           /* +0x60 */
} BodyDetail;
_Static_assert(offsetof(BodyDetail, first) == 0x14, "BodyDetail layout");
_Static_assert(offsetof(BodyDetail, second) == 0x30, "BodyDetail layout");
_Static_assert(offsetof(BodyDetail, distance) == 0x60, "BodyDetail layout");

#define BODY_FLAG_HAS_CONTACT  0x400u
#define BODY_FLAG_TRACK_DISTANCE 0x80u

typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t detail;            /* +0x1C  BodyDetail * */
    uint8_t  unknown_0x20[0x0C];
    uint32_t flags;             /* +0x2C */
    uint8_t  unknown_0x30[0x58];
    float    reference;         /* +0x88 */
} Body;
_Static_assert(offsetof(Body, detail) == 0x1C, "Body layout");
_Static_assert(offsetof(Body, flags) == 0x2C, "Body layout");
_Static_assert(offsetof(Body, reference) == 0x88, "Body layout");

#define CONTACT_REPLACES_VALUES 0x40u

typedef struct {
    uint32_t body;              /* +0x00  Body * */
    uint32_t active;            /* +0x04  0: no contact, the body's flag is just cleared */
    uint32_t options;           /* +0x08  CONTACT_REPLACES_VALUES in its low byte */
    float    first[3];          /* +0x0C */
    float    second[3];         /* +0x18 */
} ContactUpdate;
_Static_assert(offsetof(ContactUpdate, active) == 4, "ContactUpdate layout");
_Static_assert(offsetof(ContactUpdate, options) == 8, "ContactUpdate layout");
_Static_assert(offsetof(ContactUpdate, first) == 0x0C, "ContactUpdate layout");
_Static_assert(offsetof(ContactUpdate, second) == 0x18, "ContactUpdate layout");

/* 0x000F3010: apply a contact update to its body. With no contact the body's
 * HAS_CONTACT flag is cleared. Otherwise, when the update replaces the values, the
 * body's detail takes its two 3-float values and the flag is set, else the flag is
 * cleared. A body that tracks distance then gets detail.distance =
 * |body.reference - update.first[2]| (x87, rounded to single precision first; the
 * third float of the first value is read even when it was not copied). Returns whether
 * the distance was written, with the rounded difference in *difference (the original
 * holds it in its own argument slot). */
static bool contact_apply(const ContactUpdate *update, float *difference)
{
    Body *body = GUEST(Body, update->body);
    BodyDetail *detail;
    if (update->active == 0) {
        body->flags &= ~BODY_FLAG_HAS_CONTACT;
        return false;
    }
    detail = GUEST(BodyDetail, body->detail);
    if (update->options & CONTACT_REPLACES_VALUES) {
        for (int i = 0; i < 3; i++) {
            detail->first[i] = update->first[i];
            detail->second[i] = update->second[i];
        }
        body->flags |= BODY_FLAG_HAS_CONTACT;
    } else {
        body->flags &= ~BODY_FLAG_HAS_CONTACT;
    }
    if (!(body->flags & BODY_FLAG_TRACK_DISTANCE))
        return false;
    *difference = (float)x87_sub(body->reference, update->first[2]);
    detail->distance = fabsf(*difference);
    return true;
}

/* stdcall, one argument; its slot is used for the difference. eax ends as the
 * body when there is no contact, the difference's bits when the distance is
 * written, and the update itself otherwise. */
void contact_glue_apply(void)
{
    uint32_t update = guest_arg(0);
    float difference = 0.0f;
    uint32_t bits;
    if (contact_apply(GUEST(const ContactUpdate, update), &difference)) {
        memcpy(&bits, &difference, sizeof bits);
        GUEST_U32(g_esp + 4u) = bits;
        g_eax = bits;
    } else {
        g_eax = GUEST(const ContactUpdate, update)->active ? update : GUEST(const ContactUpdate, update)->body;
    }
    guest_return(4);
}

int contact_writes_apply(GuestRange *out, int max)
{
    const ContactUpdate *update = GUEST(const ContactUpdate, guest_arg(0));
    uint32_t body = update->body;
    int n = add_write_range(out, max, 0, body + (uint32_t)offsetof(Body, flags), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
    if (update->active) {
        uint32_t detail = GUEST(const Body, body)->detail;
        n = add_write_range(out, max, n, detail + (uint32_t)offsetof(BodyDetail, first), sizeof(float) * 3);
        n = add_write_range(out, max, n, detail + (uint32_t)offsetof(BodyDetail, second), sizeof(float) * 3);
        n = add_write_range(out, max, n, detail + (uint32_t)offsetof(BodyDetail, distance), sizeof(float));
    }
    return n;
}

/* 0x001685B0: does a contact manifold already have the contact point with this pair of ids?
 * The points are searched from the last one down. */
enum { MANIFOLD_POINT_MAX = 8 };

typedef struct { uint16_t id_a, id_b, unknown_0x04; } ManifoldPoint;
typedef struct {
    uint8_t       unknown_0x00[0x20];
    ManifoldPoint points[MANIFOLD_POINT_MAX];   /* +0x20 */
    uint32_t      unknown_0x50;
    int32_t       count;         /* +0x54 */
} ContactManifold;
_Static_assert(sizeof(ManifoldPoint) == 6, "ManifoldPoint layout");
_Static_assert(offsetof(ContactManifold, points) == 0x20, "ContactManifold layout");
_Static_assert(offsetof(ContactManifold, count) == 0x54, "ContactManifold layout");

static bool manifold_has_point(const ContactManifold *manifold, const ManifoldPoint *wanted)
{
    for (int32_t i = manifold->count - 1; i >= 0; i--)
        if (manifold->points[i].id_a == wanted->id_a && manifold->points[i].id_b == wanted->id_b)
            return true;
    return false;
}

/* thiscall, two arguments (the result byte, the point looked for); ret 8; eax = the result
 * byte's address */
void contact_glue_manifold_has_point(void)
{
    const uint32_t result = guest_arg(0);
    *GUEST(uint8_t, result) = manifold_has_point(GUEST(const ContactManifold, g_ecx),
                                                 GUEST(const ManifoldPoint, guest_arg(1)));
    g_eax = result;
    guest_return(8);
}

int contact_writes_manifold_has_point(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(uint8_t));
}

/* ---- a box against a box ----
 * The detector works in the frames of the two boxes, A and B. The separating axis it settles
 * on is numbered 0 to 2 (a face axis of A), 3 to 5 (a face axis of B) or above (an edge of
 * each); a feature point is what it knows about one point on that axis. The arithmetic is SSE,
 * four lanes at a time, single precision; the fourth lane is carried along like the others. */
typedef struct { float lane[4]; } BoxVector;

enum { BOX_LANES = 4, BOX_FACE_AXES_A = 3, BOX_FACE_AXES = 6 };

typedef struct {
    uint32_t  unknown_0x00[5];
    uint32_t  transform_a;       /* +0x14  BoxTransform *: A's frame in the world */
    uint32_t  transform_b;       /* +0x18  BoxTransform *: B's */
    uint32_t  unknown_0x1C;
    BoxVector half_a;            /* +0x20  half extents */
    BoxVector half_b;            /* +0x30 */
    BoxVector reach_a;           /* +0x40  the half extents grown by the tolerance */
    BoxVector reach_b;           /* +0x50 */
    float     tolerance;         /* +0x60 */
    float     edge_tolerance;    /* +0x64  0.01; what it limits is not known */
    uint32_t  unknown_0x68[2];
    BoxVector b_axis_in_a[3];    /* +0x70  B's axes in A's frame */
    BoxVector b_origin_in_a;     /* +0xA0 */
    BoxVector offset_in_a;       /* +0xB0  between the centres, along A's axes */
    BoxVector offset_in_b;       /* +0xC0  and along B's */
} BoxPair;
_Static_assert(offsetof(BoxPair, transform_a) == 0x14, "BoxPair layout");
_Static_assert(offsetof(BoxPair, half_a) == 0x20, "BoxPair layout");
_Static_assert(offsetof(BoxPair, reach_a) == 0x40, "BoxPair layout");
_Static_assert(offsetof(BoxPair, tolerance) == 0x60, "BoxPair layout");
_Static_assert(offsetof(BoxPair, b_axis_in_a) == 0x70, "BoxPair layout");
_Static_assert(offsetof(BoxPair, b_origin_in_a) == 0xA0, "BoxPair layout");
_Static_assert(offsetof(BoxPair, offset_in_b) == 0xC0, "BoxPair layout");

typedef struct { BoxVector axis[3]; BoxVector origin; } BoxTransform;

typedef struct {
    BoxVector in_a;              /* +0x00  a point in A's frame, or the normal for a pair of edges */
    BoxVector in_b;              /* +0x10  the same in B's */
    BoxVector normal;            /* +0x20 */
    float     sign;              /* +0x30  1 or -1: which way the axis points */
    uint32_t  depth;             /* +0x34  a float, moved as it is */
    uint16_t  axis;              /* +0x38  the axis number; for a pair of edges, A's edge axis */
    uint16_t  edge_axis_b;       /* +0x3A  B's edge axis */
} BoxFeature;
_Static_assert(offsetof(BoxFeature, sign) == 0x30, "BoxFeature layout");
_Static_assert(offsetof(BoxFeature, axis) == 0x38, "BoxFeature layout");
_Static_assert(offsetof(BoxFeature, edge_axis_b) == 0x3A, "BoxFeature layout");

typedef struct {
    uint16_t axis;
    uint16_t corner;             /* +0x02  bits 4-7: a corner of B; bit 11: the sign */
    uint16_t point_id;           /* +0x04 */
} BoxFeatureId;

typedef struct {
    BoxVector position;          /* +0x00  in the world; its fourth lane is the depth */
    BoxVector normal;            /* +0x10 */
    uint16_t  point_id;          /* +0x20 */
} BoxContactPoint;
_Static_assert(offsetof(BoxContactPoint, point_id) == 0x20, "BoxContactPoint layout");

enum { BOX_FEATURE_FRAMES_SIZE = 2 * sizeof(BoxVector) };

/* v * s, lane by lane */
static BoxVector box_scaled(const BoxVector *v, float s)
{
    BoxVector r;
    for (int i = 0; i < BOX_LANES; i++)
        r.lane[i] = v->lane[i] * s;
    return r;
}

static BoxVector box_sum(const BoxVector *a, const BoxVector *b)
{
    BoxVector r;
    for (int i = 0; i < BOX_LANES; i++)
        r.lane[i] = a->lane[i] + b->lane[i];
    return r;
}

/* A point through a frame: (x axis * p.x + y axis * p.y) + (z axis * p.z + origin) */
static BoxVector box_point_through(const BoxVector axis[3], const BoxVector *origin, const BoxVector *point)
{
    const BoxVector p = *point;
    const BoxVector x = box_scaled(&axis[0], p.lane[0]);
    const BoxVector y = box_scaled(&axis[1], p.lane[1]);
    const BoxVector z = box_scaled(&axis[2], p.lane[2]);
    const BoxVector xy = box_sum(&x, &y), zo = box_sum(&z, origin);
    return box_sum(&xy, &zo);
}

/* A direction through a frame: (x axis * d.x + y axis * d.y) + z axis * d.z */
static BoxVector box_direction_through(const BoxVector axis[3], const BoxVector *direction)
{
    const BoxVector d = *direction;
    const BoxVector x = box_scaled(&axis[0], d.lane[0]);
    const BoxVector y = box_scaled(&axis[1], d.lane[1]);
    const BoxVector z = box_scaled(&axis[2], d.lane[2]);
    const BoxVector xy = box_sum(&x, &y);
    return box_sum(&xy, &z);
}

/* 0x00157FA0: set up the test of one box against another: what the caller passes is kept, the
 * half extents are copied, and with the tolerance t
 *     reach_a = t + half_a,   reach_b = t + half_b      (all four lanes) */
#define BOX_EDGE_TOLERANCE 0.01f

typedef struct {
    uint32_t for_0x00[5];
    uint32_t transform_a;
    uint32_t half_a;             /* BoxVector * */
    uint32_t transform_b;
    uint32_t half_b;             /* BoxVector * */
    float    tolerance;
} BoxPairArgs;

static void box_pair_construct(BoxPair *pair, const BoxPairArgs *args)
{
    for (int i = 0; i < 5; i++)
        pair->unknown_0x00[i] = args->for_0x00[i];
    pair->transform_a = args->transform_a;
    pair->transform_b = args->transform_b;
    pair->half_a = *GUEST(const BoxVector, args->half_a);
    pair->half_b = *GUEST(const BoxVector, args->half_b);
    pair->tolerance = args->tolerance;
    pair->edge_tolerance = BOX_EDGE_TOLERANCE;
    for (int i = 0; i < BOX_LANES; i++) {
        pair->reach_a.lane[i] = args->tolerance + pair->half_a.lane[i];
        pair->reach_b.lane[i] = args->tolerance + pair->half_b.lane[i];
    }
}

/* thiscall, ten arguments (BoxPairArgs, the last a float by value); ret 0x28; eax = the object */
void contact_glue_box_pair_construct(void)
{
    const uint32_t self = g_ecx;
    const BoxPairArgs args = *GUEST(const BoxPairArgs, g_esp + 4u);
    box_pair_construct(GUEST(BoxPair, self), &args);
    g_eax = self;
    guest_return(sizeof(BoxPairArgs));
}

int contact_writes_box_pair_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, offsetof(BoxPair, unknown_0x68));
}

/* 0x001686E0: the direction of a separating axis in A's frame.
 *     axis 0-2:  0 everywhere but -sign on the axis the id names
 *     axis 3-5:  B's axis the id names, in A's frame, times -sign
 *     above:     the feature's own normal
 * The kind of axis is the feature's and the number the id's; nothing checks that they agree. */
static void box_axis_direction(const BoxPair *pair, BoxVector *out, const BoxFeatureId *id,
                               const BoxFeature *feature)
{
    if (feature->axis < BOX_FACE_AXES_A) {
        const uint32_t lane = id->axis;
        float *lanes = out->lane;
        *out = (BoxVector){ { 0.0f, 0.0f, 0.0f, 0.0f } };
        lanes[lane] = -x87_float_copy(feature->sign);
    } else if (feature->axis < BOX_FACE_AXES) {
        const BoxVector *b_axis = pair->b_axis_in_a;
        const float sign = -x87_float_copy(feature->sign);
        const int32_t which = (int32_t)id->axis - BOX_FACE_AXES_A;
        for (int i = 0; i < BOX_LANES; i++)
            out->lane[i] = sign * b_axis[which].lane[i];
    } else {
        *out = feature->normal;
    }
}

/* thiscall, four arguments (the direction, the id, the feature, one that is not read);
 * ret 0x10; no result (the caller overwrites eax) */
void contact_glue_box_axis_direction(void)
{
    box_axis_direction(GUEST(const BoxPair, g_ecx), GUEST(BoxVector, guest_arg(0)),
                       GUEST(const BoxFeatureId, guest_arg(1)), GUEST(const BoxFeature, guest_arg(2)));
    guest_return(16);
}

/* the direction, and the lane the id names wherever that falls */
int contact_writes_box_axis_direction(GuestRange *out, int max)
{
    const uint32_t direction = guest_arg(0);
    int n = add_write_range(out, max, 0, direction, sizeof(BoxVector));
    if (GUEST(const BoxFeature, guest_arg(2))->axis < BOX_FACE_AXES_A)
        n = add_write_range(out, max, n,
                            direction + GUEST(const BoxFeatureId, guest_arg(1))->axis * (uint32_t)sizeof(float),
                            sizeof(float));
    return n;
}

/* 0x00168830: how far apart the centres are along the cross products of one edge axis of A with
 * B's three axes, not normalised. With i and j the two other axes of A, d the offset between
 * the centres and e(k) = A's axis k along B's three axes:
 *     out = | d[j] * e(i) - d[i] * e(j) |        (the fourth lane works on zeros) */
static BoxVector box_a_axis_in_b(const BoxPair *pair, uint32_t axis)
{
    BoxVector r;
    for (int k = 0; k < 3; k++)
        r.lane[k] = x87_float_copy(pair->b_axis_in_a[k].lane[axis]);
    r.lane[3] = 0.0f;
    return r;
}

static void box_edge_offsets(const BoxPair *pair, BoxVector *out, uint32_t i, uint32_t j)
{
    const BoxVector along_i = box_a_axis_in_b(pair, i), along_j = box_a_axis_in_b(pair, j);
    const float offset_i = x87_float_copy(pair->offset_in_a.lane[i]);
    const float offset_j = x87_float_copy(pair->offset_in_a.lane[j]);

    for (int k = 0; k < BOX_LANES; k++)
        out->lane[k] = fabsf(offset_j * along_i.lane[k] - offset_i * along_j.lane[k]);
}

/* thiscall, three arguments (the result, two axis numbers); ret 0xC; eax = the result */
void contact_glue_box_edge_offsets(void)
{
    const uint32_t result = guest_arg(0);
    box_edge_offsets(GUEST(const BoxPair, g_ecx), GUEST(BoxVector, result), guest_arg(1), guest_arg(2));
    g_eax = result;
    guest_return(12);
}

int contact_writes_box_arg0_vector(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(BoxVector));
}

/* 0x001688F0: put a corner of B back from its feature id: the axis number and sign, and the
 * corner in both frames,
 *     in_b = half_b * the corner's signs,   in_a = in_b through B's frame in A
 * The sign is 1.0 with the id's high byte ORed onto its top bits: bit 11 makes it -1, and
 * bits 8 to 10, if ever set, would land in the exponent (kept). */
#define BOX_CORNER_SIGNS_VA 0x0023A7D0u   /* BoxVector per corner: 1 or -1, and 0 in the fourth lane */
#define BOX_ID_SIGN_BYTE 0xFF00u
enum { BOX_ID_SIGN_SHIFT = 20, BOX_ID_CORNER_SHIFT = 4, BOX_ID_CORNER_MASK = 15 };

static float box_id_sign(uint16_t corner_word)
{
    const float one = 1.0f;
    float sign;
    uint32_t bits;
    memcpy(&bits, &one, sizeof bits);
    bits |= (corner_word & BOX_ID_SIGN_BYTE) << BOX_ID_SIGN_SHIFT;
    memcpy(&sign, &bits, sizeof sign);
    return sign;
}

static void box_corner_feature(const BoxPair *pair, BoxFeature *feature, const BoxFeatureId *id)
{
    const BoxVector *corner_signs = GUEST(const BoxVector, BOX_CORNER_SIGNS_VA);
    const BoxVector *signs;

    feature->axis = id->axis;
    feature->sign = box_id_sign(id->corner);
    signs = &corner_signs[(id->corner >> BOX_ID_CORNER_SHIFT) & BOX_ID_CORNER_MASK];
    for (int i = 0; i < BOX_LANES; i++)
        feature->in_b.lane[i] = pair->half_b.lane[i] * signs->lane[i];
    feature->in_a = box_point_through(pair->b_axis_in_a, &pair->b_origin_in_a, &feature->in_b);
}

/* thiscall, two arguments (the feature, the id); ret 8; eax = the feature */
void contact_glue_box_corner_feature(void)
{
    const uint32_t feature = guest_arg(0);
    box_corner_feature(GUEST(const BoxPair, g_ecx), GUEST(BoxFeature, feature),
                       GUEST(const BoxFeatureId, guest_arg(1)));
    g_eax = feature;
    guest_return(8);
}

/* the two frames' vectors, the sign and the axis number of the feature in argument 0 */
int contact_writes_box_face_feature(GuestRange *out, int max)
{
    const uint32_t feature = guest_arg(0);
    int n = add_write_range(out, max, 0, feature, BOX_FEATURE_FRAMES_SIZE);
    n = add_write_range(out, max, n, feature + (uint32_t)offsetof(BoxFeature, sign), sizeof(float));
    return add_write_range(out, max, n, feature + (uint32_t)offsetof(BoxFeature, axis), sizeof(uint16_t));
}

/* 0x001689A0: the contact point of a corner of B on a face of A, in the world:
 *     position = the corner, from B's frame;   normal = A's axis the id names, times -sign
 * with the feature's depth in the position's fourth lane. Returns the depth's bits. */
static uint32_t box_contact_on_a(const BoxPair *pair, BoxContactPoint *out, const BoxFeatureId *id,
                                 const BoxFeature *feature)
{
    const uint32_t axis = id->axis;
    const BoxTransform *b = GUEST(const BoxTransform, pair->transform_b);
    const BoxVector *a_axis = GUEST(const BoxTransform, pair->transform_a)->axis;
    float sign;

    out->point_id = id->point_id;
    out->position = box_point_through(b->axis, &b->origin, &feature->in_b);
    sign = -x87_float_copy(feature->sign);
    for (int i = 0; i < BOX_LANES; i++)
        out->normal.lane[i] = sign * a_axis[axis].lane[i];
    memcpy(&out->position.lane[3], &feature->depth, sizeof feature->depth);
    return feature->depth;
}

/* thiscall, three arguments (the contact point, the id, the feature); ret 0xC; eax = the depth */
void contact_glue_box_contact_on_a(void)
{
    g_eax = box_contact_on_a(GUEST(const BoxPair, g_ecx), GUEST(BoxContactPoint, guest_arg(0)),
                             GUEST(const BoxFeatureId, guest_arg(1)), GUEST(const BoxFeature, guest_arg(2)));
    guest_return(12);
}

int contact_writes_box_contact_point(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0),
                           offsetof(BoxContactPoint, point_id) + sizeof(uint16_t));
}

/* 0x00168BB0: the contact point of two edges, in the world: the feature's point and normal,
 * both from A's frame, with the depth in the position's fourth lane. Returns A's transform. */
static uint32_t box_contact_on_edges(const BoxPair *pair, BoxContactPoint *out, const BoxFeatureId *id,
                                     const BoxFeature *feature)
{
    const uint32_t transform = pair->transform_a;
    const BoxTransform *a = GUEST(const BoxTransform, transform);

    out->point_id = id->point_id;
    out->position = box_point_through(a->axis, &a->origin, &feature->in_a);
    out->normal = box_direction_through(a->axis, &feature->normal);
    memcpy(&out->position.lane[3], &feature->depth, sizeof feature->depth);
    return transform;
}

/* thiscall, three arguments (the contact point, the id, the feature); ret 0xC; eax = A's
 * transform */
void contact_glue_box_contact_on_edges(void)
{
    g_eax = box_contact_on_edges(GUEST(const BoxPair, g_ecx), GUEST(BoxContactPoint, guest_arg(0)),
                                 GUEST(const BoxFeatureId, guest_arg(1)), GUEST(const BoxFeature, guest_arg(2)));
    guest_return(12);
}

/* 0x00169B70: the axis of a pair of edges: the cross product of A's edge axis (a unit axis of
 * its frame) and B's, turned to point along the offset between the centres,
 *     n = e x b;   n = -n when (n.z*d.z + (n.y*d.y + n.x*d.x)) < 0   (not for a NaN)
 * all four lanes negated, kept in A's frame and, dotted with B's three axes, in B's (there
 * the fourth lane repeats the third). Not normalised. */
static BoxVector box_cross(const BoxVector *a, const BoxVector *b)
{
    static const uint8_t next[BOX_LANES] = { 1, 2, 0, 3 }, after[BOX_LANES] = { 2, 0, 1, 3 };
    BoxVector r;
    for (int i = 0; i < BOX_LANES; i++)
        r.lane[i] = a->lane[next[i]] * b->lane[after[i]] - a->lane[after[i]] * b->lane[next[i]];
    return r;
}

static void box_edge_axis(const BoxPair *pair, BoxFeature *feature)
{
    const BoxVector *d = &pair->offset_in_a;
    BoxVector edge_a = { { 0.0f, 0.0f, 0.0f, 0.0f } };
    BoxVector n, in_b;
    float along;

    edge_a.lane[feature->axis] = 1.0f;
    n = box_cross(&edge_a, &pair->b_axis_in_a[feature->edge_axis_b]);
    along = n.lane[2] * d->lane[2] + (n.lane[1] * d->lane[1] + n.lane[0] * d->lane[0]);
    if (along < 0.0f)
        for (int i = 0; i < BOX_LANES; i++)
            n.lane[i] = -n.lane[i];
    for (int k = 0; k < 3; k++) {
        const float *axis = pair->b_axis_in_a[k].lane;
        in_b.lane[k] = (axis[0] * n.lane[0] + axis[1] * n.lane[1]) + axis[2] * n.lane[2];
    }
    in_b.lane[3] = in_b.lane[2];
    feature->in_a = n;
    feature->in_b = in_b;
}

/* thiscall, one argument (the feature); ret 4; no result (eax is residue the caller overwrites) */
void contact_glue_box_edge_axis(void)
{
    box_edge_axis(GUEST(const BoxPair, g_ecx), GUEST(BoxFeature, guest_arg(0)));
    guest_return(4);
}

int contact_writes_box_edge_axis(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), BOX_FEATURE_FRAMES_SIZE);
}

/* 0x00169890: the corner of B deepest behind a face axis of A. The sign points from the offset
 * between the centres (-1 when it is below 0, else 1, a NaN included); the corner starts as
 * half_b for -1 and -half_b for 1, and each lane is negated when
 *     (A's axis along B's axis k) + sign * nudge[k]
 * has its sign bit set. The nudge breaks ties: 1e-5 where the offset along B's axis is above 0,
 * else -1e-5 (0 in the fourth lane). The corner is kept in both frames. */
#define BOX_CORNER_NUDGE 1.0e-5f          /* 0x3727C5AC */

static void box_deepest_corner(const BoxPair *pair, BoxFeature *feature, uint32_t axis)
{
    static const BoxVector nudge_down = { { -BOX_CORNER_NUDGE, -BOX_CORNER_NUDGE, -BOX_CORNER_NUDGE, 0.0f } };
    const BoxVector along = box_a_axis_in_b(pair, axis);
    const bool below = pair->offset_in_a.lane[axis] < 0.0f;

    feature->axis = (uint16_t)axis;
    feature->sign = below ? -1.0f : 1.0f;
    for (int i = 0; i < BOX_LANES; i++) {
        const float nudge = 0.0f < pair->offset_in_b.lane[i] ? BOX_CORNER_NUDGE : nudge_down.lane[i];
        const float corner = below ? pair->half_b.lane[i] : -pair->half_b.lane[i];
        const float facing = along.lane[i] + feature->sign * nudge;
        feature->in_b.lane[i] = signbit(facing) ? -corner : corner;
    }
    feature->in_a = box_point_through(pair->b_axis_in_a, &pair->b_origin_in_a, &feature->in_b);
}

/* thiscall, two arguments (the feature, the axis number); ret 8; eax = the sign's bits */
void contact_glue_box_deepest_corner(void)
{
    BoxFeature *feature = GUEST(BoxFeature, guest_arg(0));
    box_deepest_corner(GUEST(const BoxPair, g_ecx), feature, guest_arg(1));
    memcpy(&g_eax, &feature->sign, sizeof g_eax);
    guest_return(8);
}

/* 0x0005D910: tell one side of a contact about it. Each body's owner is asked for (slot
 * +0x48 of its vtable, 0x0007D3E0). The message carries the other side's owner and a copy of
 * the contact; for the second body the copy is turned round (0x001347D0: bodies and ids
 * swapped, normal negated) so each side reads it as its own. Nothing is sent when the other
 * body has no owner; the receiver itself is not tested (kept). */
#define CONTACT_MESSAGE_INIT_VA 0x00111440u      /* thiscall (message), (id) */
#define CONTACT_MESSAGE_VTABLE  0x00229C38u
#define CONTACT_COPY_VA         0x00047260u      /* thiscall (to), (from) */
#define CONTACT_MIRROR_VA       0x001347D0u      /* thiscall (contact) */

typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t body[2];            /* +0x1C */
    uint16_t unknown_0x24;       /* and two bytes no copy moves */
    uint32_t unknown_0x28[2];
    float    speed;              /* +0x30  of one body relative to the other, at the point */
    float    normal_speed;       /* +0x34  its part along the normal, without a sign */
} ContactEvent;
_Static_assert(offsetof(ContactEvent, body) == 0x1C, "ContactEvent layout");
_Static_assert(offsetof(ContactEvent, speed) == 0x30, "ContactEvent layout");
_Static_assert(sizeof(ContactEvent) == 0x38, "ContactEvent layout");
typedef struct {
    uint32_t     vtable, id;     /* +0x00, +0x04 */
    uint32_t     other;          /* +0x08  the other side's game object */
    ContactEvent contact;        /* +0x0C */
} ContactMessage;
_Static_assert(offsetof(ContactMessage, contact) == 0x0C, "ContactMessage layout");

typedef struct { uint8_t unknown_0x00[0x48]; uint32_t owner; } ContactBodyVtable;      /* +0x48  () */
_Static_assert(offsetof(ContactBodyVtable, owner) == 0x48, "ContactBodyVtable layout");
typedef struct { uint8_t unknown_0x00[8]; uint32_t message; } ContactOwnerVtable;      /* +0x08  (message) */
_Static_assert(offsetof(ContactOwnerVtable, message) == 8, "ContactOwnerVtable layout");

static uint32_t contact_body_owner(uint32_t body)
{
    if (!body)
        return 0;
    return guest_thiscall(GUEST(const ContactBodyVtable, *GUEST(const uint32_t, body))->owner, body, 0, NULL);
}

static void contact_tell_side(uint32_t id, uint32_t contact_va, bool second_side, uint32_t message_va)
{
    const ContactEvent *contact = GUEST(const ContactEvent, contact_va);
    const uint32_t first = contact_body_owner(contact->body[0]);
    const uint32_t second = contact_body_owner(contact->body[1]);
    const uint32_t other = second_side ? first : second, receiver = second_side ? second : first;
    const uint32_t copy_va = message_va + (uint32_t)offsetof(ContactMessage, contact);
    ContactMessage *message = GUEST(ContactMessage, message_va);
    if (!other)
        return;
    guest_thiscall(CONTACT_MESSAGE_INIT_VA, message_va, 1, &id);
    message->vtable = CONTACT_MESSAGE_VTABLE;
    message->other = other;
    guest_thiscall(CONTACT_COPY_VA, copy_va, 1, &contact_va);
    if (second_side)
        guest_thiscall(CONTACT_MIRROR_VA, copy_va, 0, NULL);
    guest_thiscall(GUEST(const ContactOwnerVtable, *GUEST(const uint32_t, receiver))->message, receiver, 1, &message_va);
}

/* Registers: id in ecx, contact in edx; one stack argument of which the low byte is tested;
 * ret 4; no caller reads a result. The message is a local 0x14 bytes into the 0x58-byte frame.
 * The original also clears seven fields of the copy before copying over all of them. */
void contact_glue_tell_side(void)
{
    const uint32_t entry = g_esp, id = g_ecx, contact = g_edx;
    const bool second_side = (guest_arg(0) & 0xFFu) != 0;
    g_esp = entry - 0x58u;
    contact_tell_side(id, contact, second_side, entry - 0x58u + 0x14u);
    g_esp = entry;
    guest_return(4);
}

/* What the receiver does with the message is not bounded: always declined, checked against a
 * recording instead (DAH_READABLE=trace). */
int contact_writes_tell_side(GuestRange *out, int max)
{
    (void)out;
    (void)max;
    return -1;
}

/* 0x0005E100, 0x0005E150: two methods of a class with vtable 0x0022A820 (or one that has its slots): it keeps two
 * lists of bodies in itself. The first hands every body of one list on to 0x0012B2F0. The second asks each body of
 * the other list what it meets (0x001242E0 fills in a contact) and tells of what it met: a weapon through
 * 0x0005DDE0, any other body's owner with the message 6CDE767B. */
#define BODY_TAKE_VA            0x0012B2F0u      /* thiscall on a body: (handed on) */
#define BODY_FIND_CONTACT_VA    0x001242E0u      /* thiscall on a body: (contact) -> al */
#define CONTACT_TELL_SIDE_VA    0x0005D910u      /* registers: message id, contact; (second side): contact_tell_side */
#define CONTACT_TELL_FIRST_VA   0x0005DDE0u      /* (body, other body, contact): contact_tell_first */
#define MESSAGE_MET             0x6CDE767Bu
#define BODY_KIND_WEAPON        0x1DE7E3DAu
typedef struct {
    uint8_t  unknown_0x0000[0x38E4];
    int32_t  asked_count;        /* +0x38E4 */
    uint32_t asked[100];         /* +0x38E8 */
    int32_t  taking_count;       /* +0x3A78 */
    uint32_t taking[1];          /* +0x3A7C  as many as there are */
} BodyLists;
_Static_assert(offsetof(BodyLists, asked) == 0x38E8, "BodyLists layout");
_Static_assert(offsetof(BodyLists, taking) == 0x3A7C, "BodyLists layout");
typedef struct {
    uint8_t  unknown_0x00[0x48];
    uint32_t owner;              /* +0x48  () */
    uint8_t  unknown_0x4C[0x2C];
    uint32_t kind;               /* +0x78  () -> id */
} ListedBodyVtable;
_Static_assert(offsetof(ListedBodyVtable, owner) == 0x48, "ListedBodyVtable layout");
_Static_assert(offsetof(ListedBodyVtable, kind) == 0x78, "ListedBodyVtable layout");
/* A ContactEvent as it is before it is asked for: all but the place and the normal set to 0. */
typedef struct {
    float    place[3], normal[3];
    uint32_t unknown_0x18;
    uint32_t body[2];            /* +0x1C */
    uint16_t unknown_0x24;       /* the two bytes after it are left as they are */
    uint32_t unknown_0x28[4];
} EmptyContact;
_Static_assert(offsetof(EmptyContact, body) == offsetof(ContactEvent, body), "EmptyContact layout");
_Static_assert(sizeof(EmptyContact) == sizeof(ContactEvent), "EmptyContact layout");

static void bodies_take(uint32_t self, uint32_t handed_on)
{
    const BodyLists *lists = GUEST(const BodyLists, self);
    for (int32_t i = 0; i != lists->taking_count; i++)
        guest_thiscall(BODY_TAKE_VA, lists->taking[i], 1, &handed_on);
}

/* thiscall, one argument, ret 4, three saved registers; a method whose callers are not known, and nothing is left as
 * a result. What the bodies do with it is not bounded: contact_writes_decline. */
void contact_glue_bodies_take(void)
{
    const uint32_t entry = g_esp, handed_on = guest_arg(0);
    g_esp = entry - 12u;
    bodies_take(g_ecx, handed_on);
    g_esp = entry;
    guest_return(4);
}

static uint32_t listed_body_kind(uint32_t body)
{
    return guest_thiscall(GUEST(const ListedBodyVtable, GUEST_U32(body))->kind, body, 0, NULL);
}

static void contact_make_empty(EmptyContact *contact)
{
    contact->unknown_0x18 = 0;
    memset(contact->body, 0, sizeof contact->body);
    contact->unknown_0x24 = 0;
    memset(contact->unknown_0x28, 0, sizeof contact->unknown_0x28);
}

/* The owners of both bodies are asked for although nothing is done with them, and only the first side is told
 * (both kept). */
static void body_tell_met(uint32_t body, uint32_t contact_va, uint32_t copy_va)
{
    const uint32_t first_side = 0;
    guest_thiscall(CONTACT_COPY_VA, copy_va, 1, &contact_va);
    const uint32_t other = GUEST(const EmptyContact, contact_va)->body[1];
    guest_thiscall(GUEST(const ListedBodyVtable, GUEST_U32(body))->owner, body, 0, NULL);
    guest_thiscall(GUEST(const ListedBodyVtable, GUEST_U32(other))->owner, other, 0, NULL);
    GUEST(EmptyContact, copy_va)->body[1] = other;
    guest_call(CONTACT_TELL_SIDE_VA, MESSAGE_MET, copy_va, 1, &first_side);
}

static void bodies_ask_contacts(uint32_t self, uint32_t contact_va, uint32_t copy_va)
{
    const BodyLists *lists = GUEST(const BodyLists, self);
    const EmptyContact *contact = GUEST(const EmptyContact, contact_va);
    for (int32_t i = 0; i != lists->asked_count; i++) {
        contact_make_empty(GUEST(EmptyContact, contact_va));
        const uint32_t found = guest_thiscall(BODY_FIND_CONTACT_VA, lists->asked[i], 1, &contact_va);
        if (!(found & 0xFFu) || !contact->body[1])
            continue;
        if (listed_body_kind(lists->asked[i]) == BODY_KIND_WEAPON) {
            const uint32_t arguments[3] = { lists->asked[i], contact->body[1], contact_va };
            guest_thiscall(CONTACT_TELL_FIRST_VA, self, 3, arguments);
        } else {
            body_tell_met(lists->asked[i], contact_va, copy_va);
        }
    }
}

/* thiscall, plain ret; two contacts are the frame, with four saved registers below; a method whose callers are not
 * known, and nothing is left as a result. Those told write what they write: contact_writes_decline. */
void contact_glue_bodies_ask_contacts(void)
{
    const uint32_t entry = g_esp, copy = entry - (uint32_t)sizeof(EmptyContact);
    const uint32_t contact = copy - (uint32_t)sizeof(EmptyContact);
    g_esp = contact - 16u;
    bodies_ask_contacts(g_ecx, contact, copy);
    g_esp = entry;
    guest_return(0);
}

/* 0x0005E360, 0x0005E2E0: two bodies hit each other: tell both sides ("collide") and then do what the object does
 * with any contact (0x0005DD10). The second first asks whether one of the owners' objects is of the kind F6A6AE70,
 * the second owner's only if the first's is not, and does nothing with the answers (kept). */
#define CONTACT_AFTER_TELLING_VA 0x0005DD10u     /* thiscall (contact) */
#define MESSAGE_COLLIDE          0xD4247DF0u
#define KIND_ASKED_AT_CONTACT    0xF6A6AE70u
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t object; } ContactOwnerObjectVtable;    /* +0x10: () -> object or 0 */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t is_kind; } ContactObjectKindVtable;    /* +0x1C: (id) -> al */
_Static_assert(offsetof(ContactOwnerObjectVtable, object) == 0x10, "ContactOwnerObjectVtable layout");
_Static_assert(offsetof(ContactObjectKindVtable, is_kind) == 0x1C, "ContactObjectKindVtable layout");

static void contact_tell_both(uint32_t self, uint32_t contact_va)
{
    for (uint32_t second_side = 0; second_side < 2; second_side++)
        guest_call(CONTACT_TELL_SIDE_VA, MESSAGE_COLLIDE, contact_va, 1, &second_side);
    guest_thiscall(CONTACT_AFTER_TELLING_VA, self, 1, &contact_va);
}

static uint32_t listed_body_owner(uint32_t body)
{
    return guest_thiscall(GUEST(const ListedBodyVtable, GUEST_U32(body))->owner, body, 0, NULL);
}

static bool owner_object_is_asked_kind(uint32_t owner)
{
    const uint32_t kind = KIND_ASKED_AT_CONTACT;
    const uint32_t object = guest_thiscall(GUEST(const ContactOwnerObjectVtable, GUEST_U32(owner))->object, owner, 0, NULL);
    return object && (guest_thiscall(GUEST(const ContactObjectKindVtable, GUEST_U32(object))->is_kind, object, 1, &kind) & 0xFFu);
}

static void contact_tell_both_asking(uint32_t self, uint32_t contact_va)
{
    const ContactEvent *contact = GUEST(const ContactEvent, contact_va);
    const uint32_t first = listed_body_owner(contact->body[0]);
    const uint32_t second = listed_body_owner(contact->body[1]);
    if (!owner_object_is_asked_kind(first))
        owner_object_is_asked_kind(second);
    contact_tell_both(self, contact_va);
}

/* Both: thiscall (contact), ret 4, two and four saved registers; the one caller reads no result.
 * contact_writes_decline. */
void contact_glue_contact_tell_both(void)
{
    const uint32_t entry = g_esp, contact = guest_arg(0);
    g_esp = entry - 8u;
    contact_tell_both(g_ecx, contact);
    g_esp = entry;
    guest_return(4);
}

void contact_glue_contact_tell_both_asking(void)
{
    const uint32_t entry = g_esp, contact = guest_arg(0);
    g_esp = entry - 16u;
    contact_tell_both_asking(g_ecx, contact);
    g_esp = entry;
    guest_return(4);
}

/* 0x00134810: how fast two bodies meet at a contact point. v = velocity of a there - velocity
 * of b there (a side which is no moving body counts as still); speed = sqrt((v.y^2 + v.x^2) + v.z^2)
 * and normal_speed = |(v.y * n.y + v.x * n.x) + v.z * n.z|. */
#define CONTACT_FLOAT_ABS_VA 0x000D41A0u         /* (float), result on the x87 */
enum { CONTACT_SIDE_MOVES = 1 };

typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t kind;               /* +0x18  CONTACT_SIDE_MOVES: `body` is a rigid body */
    uint32_t unknown_0x1C;
    uint32_t body;               /* +0x20  ContactRigidBody * */
} ContactSide;
_Static_assert(offsetof(ContactSide, body) == 0x20, "ContactSide layout");
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t motion; } ContactRigidBody;        /* +0x3C */
_Static_assert(offsetof(ContactRigidBody, motion) == 0x3C, "ContactRigidBody layout");
typedef struct { uint8_t unknown_0x00[0x58]; uint32_t point_velocity; } ContactMotionVtable;   /* +0x58  (point, out) */
_Static_assert(offsetof(ContactMotionVtable, point_velocity) == 0x58, "ContactMotionVtable layout");
typedef struct { float x, y, z, w; } ContactVec4;

static void contact_side_velocity(const ContactSide *side, uint32_t point, uint32_t velocity_va)
{
    const uint32_t args[2] = { point, velocity_va };
    *GUEST(ContactVec4, velocity_va) = (ContactVec4){ 0.0f, 0.0f, 0.0f, 0.0f };
    if (side->kind != CONTACT_SIDE_MOVES)
        return;
    const uint32_t motion = GUEST(const ContactRigidBody, side->body)->motion;
    guest_thiscall(GUEST(const ContactMotionVtable, *GUEST(const uint32_t, motion))->point_velocity, motion, 2, args);
}

/* `velocities`: room for the two, in the original's frame */
static void contact_relative_speed(ContactEvent *contact, const ContactSide *a, const ContactSide *b,
                                   uint32_t point, const ContactVec4 *normal, uint32_t velocities)
{
    const uint32_t velocity_b = velocities + (uint32_t)sizeof(ContactVec4);
    contact_side_velocity(a, point, velocities);
    contact_side_velocity(b, point, velocity_b);
    const ContactVec4 *va = GUEST(const ContactVec4, velocities), *vb = GUEST(const ContactVec4, velocity_b);
    const float x = va->x - vb->x, y = va->y - vb->y, z = va->z - vb->z;
    contact->speed = sqrtf(z * z + (y * y + x * x));
    const float along = z * normal->z + (y * normal->y + x * normal->x);
    uint32_t bits;
    memcpy(&bits, &along, sizeof bits);
    guest_thiscall(CONTACT_FLOAT_ABS_VA, bits, 1, &bits);
    contact->normal_speed = (float)guest_pop_st0();
}

/* thiscall (the contact), (a, b, point, normal); ret 0x10; neither caller reads a result. The
 * 16-byte aligned frame is 0x40 bytes, the velocities 0x10 bytes into it. */
void contact_glue_relative_speed(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x40u;
    const uint32_t a = guest_arg(0), b = guest_arg(1), point = guest_arg(2), normal = guest_arg(3);
    ContactEvent *contact = GUEST(ContactEvent, g_ecx);
    g_esp = frame;
    contact_relative_speed(contact, GUEST(const ContactSide, a), GUEST(const ContactSide, b), point,
                           GUEST(const ContactVec4, normal), frame + 0x10u);
    g_esp = entry;
    guest_return(16);
}

/* every motion class has 0x000C0A60 for the velocity, which writes only the frame */
int contact_writes_relative_speed(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ContactEvent, speed), 2 * sizeof(float));
}

/* 0x0007D660: open a gap in an array of contacts kept in place (a count, then the contacts):
 * everything from `from` to the end moves up so that it starts at `to`, last one first, and
 * the count grows by the size of the gap. The caller (0x0007D600) fills the gap. */
typedef struct { int32_t count; ContactEvent contact[1]; } ContactArray;                 /* +0x04 */
_Static_assert(offsetof(ContactArray, contact) == 4, "ContactArray layout");
typedef struct { int32_t gap, constructed, assigned; } ContactMove;

/* The original counts the contacts moved past the old end (made there) and those moved
 * over old ones apart; a gap wider than the tail still moves a whole gap's worth (kept). Its test
 * for a new place at address 0 is left out: a place inside the array is never there. */
static ContactMove contact_move_sizes(const ContactArray *array, uint32_t array_va, uint32_t to, uint32_t from)
{
    const int32_t size = (int32_t)sizeof(ContactEvent), gap = (int32_t)(to - from) / size;
    const uint32_t end = array_va + (uint32_t)offsetof(ContactArray, contact) + (uint32_t)array->count * (uint32_t)size;
    const int32_t tail = (int32_t)(end - from) / size;
    const int32_t assigned = tail > 0 ? tail - gap : 0;
    return (ContactMove){ gap, tail > 0 ? tail - assigned : 0, assigned };
}

static void contact_array_open_gap(ContactArray *array, ContactMove move)
{
    const int32_t moved = move.constructed + (move.assigned > 0 ? move.assigned : 0);
    ContactEvent *last = array->contact + (array->count - 1);
    for (int32_t i = 0; i < moved; i++) {
        const ContactEvent *old = last - i;
        ContactEvent *new = last - i + move.gap;
        memcpy(new, old, offsetof(ContactEvent, unknown_0x24) + sizeof old->unknown_0x24);
        memcpy(new->unknown_0x28, old->unknown_0x28, sizeof *old - offsetof(ContactEvent, unknown_0x28));
    }
    array->count += move.gap;
}

/* how many contacts the unrolled copy loop (four a turn) does before its remainder loop */
static int32_t contact_unrolled_count(int32_t count) { return count >= 4 ? count & ~3 : 0; }

/* thiscall, (to, from); ret 8; the caller reads no result. The original keeps the number of
 * contacts moved over old ones in the first argument's slot, and in the second's how many its
 * last unrolled loop did (that of the assigned ones, else that of the made ones). It also tests
 * the address of each contact it makes for 0, which an address inside the array never is. */
void contact_glue_array_open_gap(void)
{
    ContactArray *array = GUEST(ContactArray, g_ecx);
    const ContactMove move = contact_move_sizes(array, g_ecx, guest_arg(0), guest_arg(1));
    contact_array_open_gap(array, move);
    GUEST_U32(g_esp + 4u) = (uint32_t)move.assigned;
    GUEST_U32(g_esp + 8u) = (uint32_t)contact_unrolled_count(move.assigned >= 4 ? move.assigned : move.constructed);
    guest_return(8);
}

int contact_writes_array_open_gap(GuestRange *out, int max)
{
    const ContactArray *array = GUEST(const ContactArray, g_ecx);
    const ContactMove move = contact_move_sizes(array, g_ecx, guest_arg(0), guest_arg(1));
    const int32_t moved = move.constructed + (move.assigned > 0 ? move.assigned : 0);
    const uint32_t size = (uint32_t)sizeof(ContactEvent);
    const uint32_t first = g_ecx + (uint32_t)offsetof(ContactArray, contact)
                           + (uint32_t)(array->count - moved + move.gap) * size;
    int n = add_write_range(out, max, 0, g_ecx, sizeof(int32_t));
    n = add_write_range(out, max, n, g_esp + 4u, 2 * sizeof(uint32_t));
    return moved > 0 ? add_write_range(out, max, n, first, (uint32_t)moved * size) : n;
}

/* ------------------------------------------------ sending a contact update */

#define MEM_FILL_VA 0x000D51D0u          /* registers: to, byte; (bytes) */
#define CONTACT_OPTION_LEVEL 0x1Fu       /* the low bits of ContactUpdate.options */
#define CONTACT_LEVELS 11u

/* Keeps the body it sends to and the level last sent. */
typedef struct {
    uint32_t body;               /* +0x00  Body *, whose model takes the update */
    uint8_t  unknown_0x04[0x0C];
    uint32_t level;              /* +0x10 */
} ContactSender;
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t model; } BodyWithModel;       /* +0x18 */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t apply_update; } ModelVtable;  /* +0x24: (ContactUpdate *) */
_Static_assert(sizeof(ContactUpdate) == 0x24, "ContactUpdate size");
_Static_assert(offsetof(ContactSender, level) == 0x10, "ContactSender layout");
_Static_assert(offsetof(BodyWithModel, model) == 0x18, "BodyWithModel layout");
_Static_assert(offsetof(ModelVtable, apply_update) == 0x24, "ModelVtable layout");

/* 0x001088D0: send a contact update to the body: the two vectors and the options when it is an
 * active one, else an update of zeroes. The body's model applies it. The options' level, read
 * back from the message, is kept; from 11 up it counts as 0. `message_va` is room for the
 * update. */
static void contact_send(ContactSender *sender, uint32_t active, uint32_t first_va, uint32_t second_va,
                         uint32_t options, uint32_t message_va)
{
    ContactUpdate *update = GUEST(ContactUpdate, message_va);
    if (active) {
        update->active = active;
        memcpy(update->first, GUEST(const float, first_va), sizeof update->first);
        memcpy(update->second, GUEST(const float, second_va), sizeof update->second);
        update->options = options;
    } else {
        const uint32_t bytes = sizeof(ContactUpdate);
        guest_call(MEM_FILL_VA, message_va, 0, 1, &bytes);
    }
    update->body = sender->body;
    const uint32_t model = GUEST(const BodyWithModel, update->body)->model;
    guest_thiscall(GUEST(const ModelVtable, GUEST_U32(model))->apply_update, model, 1, &message_va);
    const uint32_t level = update->options & CONTACT_OPTION_LEVEL;
    sender->level = level < CONTACT_LEVELS ? level : 0;
}

/* thiscall (active, first, second, options); ret 16; the frame is the message and one saved
 * register; no result */
void contact_glue_send(void)
{
    const uint32_t entry = g_esp, message = entry - (uint32_t)sizeof(ContactUpdate);
    const uint32_t active = guest_arg(0), first = guest_arg(1), second = guest_arg(2), options = guest_arg(3);
    g_esp = message - 4u;
    contact_send(GUEST(ContactSender, g_ecx), active, first, second, options, message);
    g_esp = entry;
    guest_return(16);
}

/* How the model classes apply an update: not at all, 0x000F0940 (apply_update_record) and
 * 0x000F3010 (contact_apply, above); the last two write the body's flags and its detail. */
#define APPLY_NOTHING_VA 0x000C7E80u
#define APPLY_RECORD_VA  0x000F0940u
#define APPLY_CONTACT_VA 0x000F3010u

int contact_writes_send(GuestRange *out, int max)
{
    const uint32_t body = GUEST(const ContactSender, g_ecx)->body;
    const uint32_t apply = GUEST(const ModelVtable, GUEST_U32(GUEST(const BodyWithModel, body)->model))->apply_update;
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ContactSender, level), sizeof(uint32_t));
    if (apply == APPLY_NOTHING_VA)
        return n;
    if (apply != APPLY_RECORD_VA && apply != APPLY_CONTACT_VA)
        return -1;
    n = add_write_range(out, max, n, body + (uint32_t)offsetof(Body, flags), sizeof(uint32_t));
    if (guest_arg(0)) {
        const uint32_t detail = GUEST(const Body, body)->detail;
        n = add_write_range(out, max, n, detail + (uint32_t)offsetof(BodyDetail, first), sizeof(float) * 3);
        n = add_write_range(out, max, n, detail + (uint32_t)offsetof(BodyDetail, second), sizeof(float) * 3);
        n = add_write_range(out, max, n, detail + (uint32_t)offsetof(BodyDetail, distance), sizeof(float));
    }
    return n;
}

/* ------------------------------------------------ an object hit: the update its body gets */

/* An object that can be hit, and the message of a hit. */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x24];
    uint32_t sender;             /* +0x28  ContactSender * */
} HitObject;
typedef struct { uint8_t unknown_0x00[0x88]; uint32_t clear_update; } HitObjectVtable;     /* +0x88  () */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    float    point[3];           /* +0x0C */
    uint8_t  unknown_0x18[8];
    uint32_t source;             /* +0x20  HitSource *, 0 when nothing made it */
    uint8_t  unknown_0x24[8];
    uint32_t options;            /* +0x2C  as ContactUpdate.options */
} HitMessage;
typedef struct {
    uint32_t vtable;
    uint32_t unknown_0x04;
    uint32_t kind;               /* +0x08 */
} HitSource;
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t attribute; } HitSourceVtable;         /* +0x3C  (number) */
_Static_assert(offsetof(HitObject, sender) == 0x28, "HitObject layout");
_Static_assert(offsetof(HitObjectVtable, clear_update) == 0x88, "HitObjectVtable layout");
_Static_assert(offsetof(HitMessage, source) == 0x20, "HitMessage layout");
_Static_assert(offsetof(HitMessage, options) == 0x2C, "HitMessage layout");
_Static_assert(offsetof(HitSource, kind) == 0x08, "HitSource layout");
_Static_assert(offsetof(HitSourceVtable, attribute) == 0x3C, "HitSourceVtable layout");

#define CONTACT_SEND_VA  0x001088D0u     /* thiscall (active, first, second, options) */
#define VEC3_NOWHERE_VA  0x00278BECu     /* three floats the game sets up when it starts */
#define HIT_CLEAR_VA     0x001098E0u
enum { HIT_ATTRIBUTE = 7, HIT_SOURCE_WITH_OPTIONS = 5 };

/* 0x001098E0 (slot +0x88 of 32 object classes): the object is no longer hit: its body gets the
 * update of zeroes. */
static void hit_object_clear(const HitObject *object)
{
    const uint32_t args[4] = { 0, VEC3_NOWHERE_VA, VEC3_NOWHERE_VA, 0 };
    guest_thiscall(CONTACT_SEND_VA, object->sender, 4, args);
}

/* thiscall, no arguments; plain ret; nothing saved; no result */
void contact_glue_hit_object_clear(void)
{
    hit_object_clear(GUEST(const HitObject, g_ecx));
    guest_return(0);
}

static uint32_t hit_source_attribute(uint32_t source_va)
{
    const uint32_t vtable = GUEST(const HitSource, source_va)->vtable, number = HIT_ATTRIBUTE;
    return guest_thiscall(GUEST(const HitSourceVtable, vtable)->attribute, source_va, 1, &number);
}

/* 0x00109870 (slot +0x84 of the same): the object is hit: its body gets the update with
 * attribute 7 of what hit it, the direction given and the point of the message. Only a source of
 * kind 5 passes its options on, but the level kept is always the message's. A hit without a
 * source, or by one without the attribute, clears the update. */
static void hit_object_take(uint32_t object_va, uint32_t message_va, uint32_t direction_va)
{
    const HitObject *object = GUEST(const HitObject, object_va);
    const HitMessage *message = GUEST(const HitMessage, message_va);
    const uint32_t source = message->source, sender = object->sender;

    if (!source || !hit_source_attribute(source)) {
        guest_thiscall(GUEST(const HitObjectVtable, object->vtable)->clear_update, object_va, 0, NULL);
        return;
    }
    uint32_t args[4] = { hit_source_attribute(source), direction_va,
                         message_va + (uint32_t)offsetof(HitMessage, point), 0 };
    if (GUEST(const HitSource, source)->kind == HIT_SOURCE_WITH_OPTIONS)
        args[3] = message->options;
    guest_thiscall(CONTACT_SEND_VA, sender, 4, args);
    GUEST(ContactSender, sender)->level = message->options & CONTACT_OPTION_LEVEL;
}

/* thiscall (message, direction); ret 8; four saved registers; no result */
void contact_glue_hit_object_take(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0), direction = guest_arg(1);
    g_esp = entry - 0x10u;
    hit_object_take(g_ecx, message, direction);
    g_esp = entry;
    guest_return(8);
}

/* What a send writes, an active one or not (contact_writes_send, for a sender named here). The
 * attribute methods are taken to be getters that write nothing. */
static int hit_send_ranges(GuestRange *out, int max, uint32_t sender_va, bool may_be_active)
{
    const uint32_t body_va = GUEST(const ContactSender, sender_va)->body;
    const uint32_t model = GUEST(const BodyWithModel, body_va)->model;
    const uint32_t apply = GUEST(const ModelVtable, GUEST_U32(model))->apply_update;
    const uint32_t detail = GUEST(const Body, body_va)->detail;
    int n = add_write_range(out, max, 0, sender_va + (uint32_t)offsetof(ContactSender, level), sizeof(uint32_t));
    if (apply == APPLY_NOTHING_VA)
        return n;
    if (apply != APPLY_RECORD_VA && apply != APPLY_CONTACT_VA)
        return -1;
    n = add_write_range(out, max, n, body_va + (uint32_t)offsetof(Body, flags), sizeof(uint32_t));
    if (!may_be_active || !detail)
        return n;
    n = add_write_range(out, max, n, detail + (uint32_t)offsetof(BodyDetail, first), sizeof(float) * 3);
    n = add_write_range(out, max, n, detail + (uint32_t)offsetof(BodyDetail, second), sizeof(float) * 3);
    return add_write_range(out, max, n, detail + (uint32_t)offsetof(BodyDetail, distance), sizeof(float));
}

int contact_writes_hit_object_clear(GuestRange *out, int max)
{
    return hit_send_ranges(out, max, GUEST(const HitObject, g_ecx)->sender, false);
}

int contact_writes_hit_object_take(GuestRange *out, int max)
{
    const HitObject *object = GUEST(const HitObject, g_ecx);
    if (GUEST(const HitObjectVtable, object->vtable)->clear_update != HIT_CLEAR_VA)
        return -1;
    return hit_send_ranges(out, max, object->sender, GUEST(const HitMessage, guest_arg(0))->source != 0);
}

/* ------------------------------------------------ which part of a shape was hit */

/* A shape as this lookup reads it: some kinds are made of parts, numbered by key, and some
 * hold another shape. */
typedef struct {
    uint32_t vtable;             /* +0x00  CollisionShapeVtable * */
    uint32_t unknown_0x04;
    uint32_t user_data;          /* +0x08 */
    uint32_t inner;              /* +0x0C  the shape it holds */
} CollisionShape;
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t kind;               /* +0x14  () -> kind */
    uint8_t  unknown_0x18[0x0C];
    uint32_t cast_ray;           /* +0x24  (ray, collidable, collector) */
    uint8_t  unknown_0x28[0x0C];
    uint32_t part;               /* +0x34  (key, buffer) -> shape */
} CollisionShapeVtable;
typedef struct { uint32_t shape; } ShapeReference;
_Static_assert(offsetof(CollisionShape, inner) == 0x0C, "CollisionShape layout");
_Static_assert(offsetof(CollisionShapeVtable, kind) == 0x14, "CollisionShapeVtable layout");
_Static_assert(offsetof(CollisionShapeVtable, cast_ray) == 0x24, "CollisionShapeVtable layout");
_Static_assert(offsetof(CollisionShapeVtable, part) == 0x34, "CollisionShapeVtable layout");

enum {                                   /* the kinds that lead to parts */
    SHAPE_PARTS_A = 2, SHAPE_PARTS_B = 10,          /* made of parts */
    SHAPE_HOLDS_PARTS_A = 3, SHAPE_HOLDS_PARTS_B = 19,  /* holds a shape made of parts */
    SHAPE_HOLDS_HOLDER = 20,                        /* holds a shape that holds one */
};
#define SHAPE_KEY_WHOLE  0xFFFFFFFFu     /* the hit was on the shape itself */
#define SHAPE_PART_BUFFER 0x100u         /* room a part may be built in */

/* 0x0012AC30: the user data of the shape a hit landed on: of the part the key names when the
 * shape has parts, else of the shape itself. */
static uint32_t shape_hit_user_data(const ShapeReference *of, uint32_t key, uint32_t buffer_va)
{
    const uint32_t shape_va = of->shape;
    const CollisionShape *shape = GUEST(const CollisionShape, shape_va);
    const uint32_t args[2] = { key, buffer_va };
    uint32_t parts_va;
    if (key == SHAPE_KEY_WHOLE)
        return shape->user_data;
    switch (guest_thiscall(GUEST(const CollisionShapeVtable, shape->vtable)->kind, shape_va, 0, NULL)) {
    case SHAPE_PARTS_A:
    case SHAPE_PARTS_B:
        parts_va = shape_va;
        break;
    case SHAPE_HOLDS_PARTS_A:
    case SHAPE_HOLDS_PARTS_B:
        parts_va = shape->inner;
        break;
    case SHAPE_HOLDS_HOLDER:
        parts_va = GUEST(const CollisionShape, shape->inner)->inner;
        break;
    default:
        return shape->user_data;
    }
    const uint32_t vtable = GUEST(const CollisionShape, parts_va)->vtable;
    const uint32_t part = guest_thiscall(GUEST(const CollisionShapeVtable, vtable)->part, parts_va, 2, args);
    return GUEST(const CollisionShape, part)->user_data;
}

/* The reference in ecx, the key in edx; plain ret; a frame aligned to 16 with the buffer at
 * its top. Nothing outside the frame is written: the part methods (0x00138990, 0x001642E0,
 * 0x00164CE0) build the part in the buffer. */
void contact_glue_shape_hit_user_data(void)
{
    const uint32_t entry = g_esp, buffer = ((entry - 4u) & ~15u) - SHAPE_PART_BUFFER;
    g_esp = buffer - 0x10u;
    g_eax = shape_hit_user_data(GUEST(const ShapeReference, g_ecx), g_edx, buffer);
    g_esp = entry;
    guest_return(0);
}

int contact_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* ------------------------------------------------ phantoms: volumes that list what is in them */

/* What two overlapping things are to the broad phase: a handle inside each world object. */
#define OVERLAP_KIND_PHANTOM 2u
typedef struct { uint32_t unknown_0x00[2]; uint32_t kind; } OverlapHandle;                    /* +0x08 */
typedef struct { uint32_t handle[2]; } OverlapPair;                                           /* OverlapHandle * */
typedef struct {
    uint8_t       unknown_0x00[0x10];
    OverlapHandle overlap;       /* +0x10 */
    uint32_t      unknown_0x1C;
    uint32_t      phantom;       /* +0x20  Phantom * */
} WorldObject;
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t overlap_begun;      /* +0x1C  (world object, a dword whose low byte is 0) */
    uint32_t overlap_ended;      /* +0x20  (world object) */
} PhantomVtable;
_Static_assert(offsetof(WorldObject, overlap) == 0x10, "WorldObject layout");
_Static_assert(offsetof(WorldObject, phantom) == 0x20, "WorldObject layout");
_Static_assert(offsetof(PhantomVtable, overlap_ended) == 0x20, "PhantomVtable layout");

typedef enum { OVERLAP_BEGUN, OVERLAP_ENDED } OverlapChange;

static uint32_t world_object_of(uint32_t handle_va)
{
    return handle_va ? handle_va - (uint32_t)offsetof(WorldObject, overlap) : 0;
}

/* If this side of the pair is a phantom, tell it what happened with the other side. Returns
 * whether it did, with the other object in *other_va. */
static bool overlap_tell(const OverlapPair *pair, int side, OverlapChange change, uint32_t *other_va)
{
    const uint32_t handle = pair->handle[side];
    if (GUEST(const OverlapHandle, handle)->kind != OVERLAP_KIND_PHANTOM)
        return false;
    const uint32_t phantom = GUEST(const WorldObject, world_object_of(handle))->phantom;
    const uint32_t other = world_object_of(pair->handle[1 - side]);
    const PhantomVtable *methods = GUEST(const PhantomVtable, GUEST_U32(phantom));
    /* a one-byte false, put in the low byte of a dword that held the phantom's address */
    const uint32_t args[2] = { other, phantom & ~0xFFu };
    *other_va = other;
    if (change == OVERLAP_BEGUN)
        guest_thiscall(methods->overlap_begun, phantom, 2, args);
    else
        guest_thiscall(methods->overlap_ended, phantom, 1, args);
    return true;
}

/* 0x000C6160: the broad phase found two things overlapping: each of them that is a phantom
 * hears of the other. */
static void overlap_begun(const OverlapPair *pair)
{
    uint32_t other;
    overlap_tell(pair, 0, OVERLAP_BEGUN, &other);
    overlap_tell(pair, 1, OVERLAP_BEGUN, &other);
}

/* Slots +0x04 and +0x08 of the broad phase's listener (vtable 0x00231644); its own object in
 * ecx is not read. One argument, the pair; ret 4; one saved register; no result. */
void contact_glue_overlap_begun(void)
{
    const uint32_t entry = g_esp, pair = guest_arg(0);
    g_esp = entry - 4u;
    overlap_begun(GUEST(const OverlapPair, pair));
    g_esp = entry;
    guest_return(4);
}

/* 0x000C61E0: the same for two things that no longer overlap. The second message is a tail
 * jump: it goes out from the caller's own frame, and the argument slot is left holding what
 * was sent. */
void contact_glue_overlap_ended(void)
{
    const uint32_t entry = g_esp, pair = guest_arg(0);
    uint32_t other;
    g_esp = entry - 4u;
    overlap_tell(GUEST(const OverlapPair, pair), 0, OVERLAP_ENDED, &other);
    g_esp = entry;
    if (overlap_tell(GUEST(const OverlapPair, pair), 1, OVERLAP_ENDED, &other))
        GUEST_U32(entry + 4u) = other;
    guest_return(4);
}

/* The phantoms' methods and the routines below hand over to code of many classes: checked with
 * DAH_READABLE=trace, never by running them twice. */
int contact_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

typedef struct { float lane[4]; } PhantomVec4;
typedef struct { PhantomVec4 low, high; } PhantomBounds;

/* A box-shaped phantom: its box, and the things whose boxes touch it. */
typedef struct {
    uint32_t      unknown_0x00[2];
    uint32_t      world;         /* +0x08  PhantomWorld * */
    uint8_t       unknown_0x0C[0x54];
    PhantomBounds bounds;        /* +0x60 */
    uint32_t      inside;        /* +0x80  Collidable *[] */
    int32_t       inside_count;  /* +0x84 */
} BoxPhantom;
typedef struct { uint8_t unknown_0x00[0xD0]; uint32_t filter; } PhantomWorld;                 /* +0xD0 */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t ray_part_filter; } CollisionFilter;     /* +0x10: an interface */
typedef struct { uint32_t shape; uint32_t key; uint32_t motion; } Collidable;                 /* +0x08  CollidableMotion * */
typedef struct { uint8_t unknown_0x00[0x20]; PhantomVec4 axis[3]; PhantomVec4 position; } CollidableMotion;   /* +0x20 */
_Static_assert(offsetof(BoxPhantom, bounds) == 0x60, "BoxPhantom layout");
_Static_assert(offsetof(BoxPhantom, inside) == 0x80, "BoxPhantom layout");
_Static_assert(offsetof(PhantomWorld, filter) == 0xD0, "PhantomWorld layout");
_Static_assert(offsetof(CollidableMotion, position) == 0x50, "CollidableMotion layout");

/* A ray as the world is asked, and as a shape is asked (in the shape's own space). */
typedef struct {
    PhantomVec4 from, to;
    uint8_t     filters_parts;   /* +0x20  ask the world's filter about the parts too */
    uint8_t     unknown_0x21[3];
    uint32_t    filter_info;     /* +0x24 */
} WorldRay;
typedef struct {
    PhantomVec4 from, to;
    uint32_t    filter_info;     /* +0x20 */
    uint32_t    part_filter;     /* +0x24  0 for none */
} ShapeRay;
_Static_assert(offsetof(WorldRay, filter_info) == 0x24, "WorldRay layout");
_Static_assert(sizeof(ShapeRay) == 0x28, "ShapeRay size");

/* A world point in a body's space, d = point - position and lane i = (x axis's term + y's) + z's
 * of axis i . d; the fourth lane repeats the third. */
static PhantomVec4 point_in_body(const CollidableMotion *body, const PhantomVec4 *point)
{
    float d[3];
    PhantomVec4 r;
    for (int i = 0; i < 3; i++)
        d[i] = point->lane[i] - body->position.lane[i];
    for (int i = 0; i < 3; i++) {
        const float *axis = body->axis[i].lane;
        r.lane[i] = (axis[0] * d[0] + axis[1] * d[1]) + axis[2] * d[2];
    }
    r.lane[3] = r.lane[2];
    return r;
}

/* 0x000C0350: cast a ray at everything inside a box phantom. Each thing with a shape is asked
 * with the ray in its own space; hits go to the collector. The number of things is read once,
 * the ray and each thing afresh. `local_va` is room for the shape's ray. */
static void box_phantom_cast_ray(const BoxPhantom *phantom, const WorldRay *ray, uint32_t collector, uint32_t local_va)
{
    ShapeRay *local = GUEST(ShapeRay, local_va);
    local->filter_info = ray->filter_info;
    local->part_filter = 0;
    if (ray->filters_parts) {
        const uint32_t filter = GUEST(const PhantomWorld, phantom->world)->filter;
        if (filter)
            local->part_filter = filter + (uint32_t)offsetof(CollisionFilter, ray_part_filter);
    }
    const uint32_t *inside = GUEST(const uint32_t, phantom->inside);
    const int32_t count = phantom->inside_count;
    for (int32_t i = 0; i < count; i++) {
        const Collidable *thing = GUEST(const Collidable, inside[i]);
        const uint32_t shape = thing->shape;
        if (!shape)
            continue;
        const CollidableMotion *body = GUEST(const CollidableMotion, thing->motion);
        local->from = point_in_body(body, &ray->from);
        local->to = point_in_body(body, &ray->to);
        const uint32_t args[3] = { local_va, inside[i], collector };
        const uint32_t vtable = GUEST(const CollisionShape, shape)->vtable;
        guest_thiscall(GUEST(const CollisionShapeVtable, vtable)->cast_ray, shape, 3, args);
    }
}

/* thiscall (ray, collector); ret 8; no result. The frame is aligned to 16: 0x30 bytes from the
 * shape's ray to its top, and 0x10 with the counter and the saved registers below. */
void contact_glue_box_phantom_cast_ray(void)
{
    const uint32_t entry = g_esp, local = ((entry - 4u) & ~15u) - 0x30u;
    const uint32_t ray = guest_arg(0), collector = guest_arg(1);
    g_esp = local - 0x10u;
    box_phantom_cast_ray(GUEST(const BoxPhantom, g_ecx), GUEST(const WorldRay, ray), collector, local);
    g_esp = entry;
    guest_return(8);
}

/* 0x000C0270: give a box phantom a new box and have the world take it over (0x000C71B0, not
 * readable yet). */
#define PHANTOM_BOUNDS_CHANGED_VA 0x000C71B0u   /* thiscall (PhantomBounds *) */

static void box_phantom_set_bounds(uint32_t phantom_va, uint32_t bounds_va)
{
    PhantomBounds *own = &GUEST(BoxPhantom, phantom_va)->bounds;
    const uint32_t own_va = phantom_va + (uint32_t)offsetof(BoxPhantom, bounds);
    own->low = GUEST(const PhantomBounds, bounds_va)->low;
    own->high = GUEST(const PhantomBounds, bounds_va)->high;
    guest_call(PHANTOM_BOUNDS_CHANGED_VA, phantom_va, bounds_va, 1, &own_va);
}

/* thiscall (bounds); a tail jump whose target pops the argument (ret 4), left holding the
 * address of the phantom's own box; no result */
void contact_glue_box_phantom_set_bounds(void)
{
    const uint32_t entry = g_esp, phantom = g_ecx;
    box_phantom_set_bounds(phantom, guest_arg(0));
    GUEST_U32(entry + 4u) = phantom + (uint32_t)offsetof(BoxPhantom, bounds);
    guest_return(4);
}

/* 0x000C0290, 0x000C02F0: tell a phantom's listeners, last one first, that an object entered it or
 * left it. The number of listeners is read once and the list anew for each; an empty place in it
 * is passed over. */
typedef struct {
    uint8_t  unknown_0x00[0x3C];
    uint32_t listeners;          /* +0x3C  PhantomListener *[] */
    int32_t  listener_count;     /* +0x40 */
} ListenedPhantom;
typedef struct { uint32_t object_entered, object_left; } PhantomListenerVtable;             /* (event) */
_Static_assert(offsetof(ListenedPhantom, listeners) == 0x3C, "ListenedPhantom layout");
_Static_assert(offsetof(ListenedPhantom, listener_count) == 0x40, "ListenedPhantom layout");

typedef struct {
    uint32_t phantom, object;
    uint8_t  was_inside;         /* +0x08  already in the phantom's list; the next three bytes are not set */
    uint8_t  unknown_0x09[3];
} PhantomLeaveEvent;
typedef struct {
    PhantomLeaveEvent what;
    uint32_t          keep_out;  /* +0x0C  a listener may change it: not 0 keeps the object off the list */
} PhantomEnterEvent;
_Static_assert(offsetof(PhantomEnterEvent, keep_out) == 0x0C, "PhantomEnterEvent layout");

static uint32_t phantom_listener_at(uint32_t phantom_va, int32_t index)
{
    return GUEST(const uint32_t, GUEST(const ListenedPhantom, phantom_va)->listeners)[index];
}

/* `event_va`: room for the event. Returns the answer, which starts as "already in the list". */
static uint32_t phantom_tell_entered(uint32_t phantom_va, uint32_t object, bool was_inside, uint32_t event_va)
{
    PhantomEnterEvent *event = GUEST(PhantomEnterEvent, event_va);
    event->what.phantom = phantom_va;
    event->what.object = object;
    event->keep_out = was_inside ? 1u : 0u;
    for (int32_t i = GUEST(const ListenedPhantom, phantom_va)->listener_count - 1; i >= 0; i--) {
        const uint32_t listener = phantom_listener_at(phantom_va, i);
        if (listener)
            guest_thiscall(GUEST(const PhantomListenerVtable, GUEST_U32(listener))->object_entered, listener, 1, &event_va);
    }
    return event->keep_out;
}

static void phantom_tell_left(uint32_t phantom_va, uint32_t object, uint32_t event_va)
{
    PhantomLeaveEvent *event = GUEST(PhantomLeaveEvent, event_va);
    event->phantom = phantom_va;
    event->object = object;
    for (int32_t i = GUEST(const ListenedPhantom, phantom_va)->listener_count - 1; i >= 0; i--) {
        const uint32_t listener = phantom_listener_at(phantom_va, i);
        if (listener)
            guest_thiscall(GUEST(const PhantomListenerVtable, GUEST_U32(listener))->object_left, listener, 1, &event_va);
    }
}

/* Both: thiscall (object, a dword whose low byte counts); ret 8; the frame is the event and two
 * saved registers. The byte goes into the event as it is, here. eax = the answer in the first;
 * no caller reads a result of the second. */
void contact_glue_phantom_tell_entered(void)
{
    const uint32_t entry = g_esp, event = entry - (uint32_t)sizeof(PhantomEnterEvent);
    const uint32_t object = guest_arg(0);
    const uint8_t was_inside = (uint8_t)guest_arg(1);
    g_esp = event - 8u;
    GUEST(PhantomEnterEvent, event)->what.was_inside = was_inside;
    g_eax = phantom_tell_entered(g_ecx, object, was_inside != 0, event);
    g_esp = entry;
    guest_return(8);
}

void contact_glue_phantom_tell_left(void)
{
    const uint32_t entry = g_esp, event = entry - (uint32_t)sizeof(PhantomLeaveEvent);
    const uint32_t object = guest_arg(0);
    const uint8_t was_inside = (uint8_t)guest_arg(1);
    g_esp = event - 8u;
    GUEST(PhantomLeaveEvent, event)->was_inside = was_inside;
    phantom_tell_left(g_ecx, object, event);
    g_esp = entry;
    guest_return(8);
}

/* 0x00123EE0: give the phantom round a moving thing the box from where it is to where it goes,
 *     low = min(to, from),  high = max(to, from)      per lane; `from` when either is a NaN
 * and with a margin   high += m,  low -= -1 * m,  where m = (margin, margin, margin, 0).
 * The low side is as written: it adds the margin, so that side moves in, not out (kept). */
#define PHANTOM_SET_BOUNDS_VA 0x000C0270u    /* thiscall (PhantomBounds *) */
typedef struct {
    uint8_t     unknown_0x00[0x20];
    uint32_t    phantom;         /* +0x20  BoxPhantom *, 0 when there is none */
    uint8_t     unknown_0x24[0x1C];
    PhantomVec4 from, to;        /* +0x40, +0x50 */
    uint8_t     unknown_0x60[0x61];
    uint8_t     has_margin;      /* +0xC1 */
    uint8_t     unknown_0xC2[2];
    float       margin;          /* +0xC4 */
} SweptMover;
_Static_assert(offsetof(SweptMover, from) == 0x40, "SweptMover layout");
_Static_assert(offsetof(SweptMover, has_margin) == 0xC1, "SweptMover layout");
_Static_assert(offsetof(SweptMover, margin) == 0xC4, "SweptMover layout");

static void swept_mover_fit_phantom(const SweptMover *mover, uint32_t bounds_va)
{
    PhantomBounds *bounds = GUEST(PhantomBounds, bounds_va);
    if (!mover->phantom)
        return;
    for (int i = 0; i < 4; i++) {
        const float from = mover->from.lane[i], to = mover->to.lane[i];
        bounds->low.lane[i] = to < from ? to : from;
        bounds->high.lane[i] = to > from ? to : from;
        if (mover->has_margin) {
            const float margin = i < 3 ? mover->margin : 0.0f;
            bounds->high.lane[i] = bounds->high.lane[i] + margin;
            bounds->low.lane[i] = bounds->low.lane[i] - -1.0f * margin;
        }
    }
    guest_thiscall(PHANTOM_SET_BOUNDS_VA, mover->phantom, 1, &bounds_va);
}

/* thiscall, no arguments; plain ret; neither caller reads a result. The 16-byte aligned frame is
 * 0x30 bytes, the box 0x10 bytes into it. */
void contact_glue_swept_mover_fit_phantom(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x30u;
    g_esp = frame;
    swept_mover_fit_phantom(GUEST(const SweptMover, g_ecx), frame + 0x10u);
    g_esp = entry;
    guest_return(0);
}

/* 0x0012BE00: a listener of the simulation (slot +8 of the vtable 0x002376D8): something with an
 * owner touched a body. A body whose velocity still holds the placeholder in x, y and z, with its
 * byte at +0x40 clear, is passed over. When both have an owner, the contact goes into the list of
 * this step's contacts; if the other thing is a rigid body with nothing at +0x58, the four floats
 * at +0x20 of the result become 0 first. */
#define VELOCITY_UNSET_VA       0x002305E0u          /* 0.0012345f */
#define CONTACT_GAP_VA          0x00228DC4u          /* 0.05f */
#define CONTACT_LIST_VA         0x00286888u          /* -> the list of this step's contacts */
#define NODE_ATTRIBUTE_VA       0x0012D350u          /* thiscall () -> game object */
#define TOUCHER_BODY_VA         0x00128B10u          /* thiscall () -> its rigid body */
#define AS_RIGID_BODY_VA        0x00051010u          /* thiscall () -> itself or 0 */
#define SHAPE_USER_DATA_VA      0x0012AC30u          /* registers: ShapeReference *, key */
#define RELATIVE_SPEED_VA       0x00134810u          /* thiscall (a, b, point, normal) */
#define CONTACT_LIST_APPEND_VA  0x00134620u          /* thiscall (ContactEvent *) */

typedef struct { uint32_t unknown_0x00, object; } Toucher;                                  /* +0x04 */
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t owner; } OwnedVtable;                 /* +0x48  () */
_Static_assert(offsetof(OwnedVtable, owner) == 0x48, "OwnedVtable layout");
typedef struct {
    float    position[4], normal[4];
    uint8_t  unknown_0x20[0x14];
    uint32_t body;               /* +0x34  TouchedBody * */
    uint8_t  unknown_0x38[0x30];
    uint32_t side;               /* +0x68  the touched ContactSide, whose first word is its shape */
    uint32_t shape_key;          /* +0x6C */
} TouchInfo;
_Static_assert(offsetof(TouchInfo, body) == 0x34, "TouchInfo layout");
_Static_assert(offsetof(TouchInfo, side) == 0x68, "TouchInfo layout");
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t node;               /* +0x0C  the start of the node that knows its game object */
    uint8_t  unknown_0x10[0x2C];
    uint32_t motion;             /* +0x3C */
    uint8_t  field_0x40;         /* +0x40 */
} TouchedBody;
_Static_assert(offsetof(TouchedBody, field_0x40) == 0x40, "TouchedBody layout");
typedef struct { uint8_t unknown_0x00[0x20]; float velocity[4]; } TouchedMotion;            /* +0x20 */
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t side; } ToucherBody;                  /* +0x0C  a ContactSide */
typedef struct { uint32_t unknown_0x00[2]; uint32_t user_data; } ShapeWithData;             /* +0x08 */
typedef struct { uint8_t unknown_0x00[0x58]; uint32_t field_0x58; } RigidObject;            /* +0x58 */
typedef struct { uint8_t unknown_0x00[0x20]; float field_0x20[4]; } TouchResult;            /* +0x20 */

typedef struct { float position[3], normal[3], gap; } ContactPlace;       /* how a ContactEvent starts */
_Static_assert(sizeof(ContactPlace) == offsetof(ContactEvent, body), "ContactPlace layout");
typedef struct { uint8_t unknown_0x00[0x14]; ContactArray contacts; } HoldsContacts;        /* +0x14 */
_Static_assert(offsetof(HoldsContacts, contacts) == 0x14, "HoldsContacts layout");
#define CONTACT_LIST_CAPACITY 0x100u

static uint32_t owner_of(uint32_t object_va)
{
    return guest_thiscall(GUEST(const OwnedVtable, GUEST_U32(object_va))->owner, object_va, 0, NULL);
}

static bool touched_body_has_no_velocity(const TouchedBody *body)
{
    const float unset = *GUEST(const float, VELOCITY_UNSET_VA);
    const float *velocity = GUEST(const TouchedMotion, body->motion)->velocity;
    return !body->field_0x40 && velocity[0] == unset && velocity[1] == unset && velocity[2] == unset;
}

/* `event_va`: room for the contact */
static void touch_fill_event(const Toucher *toucher, uint32_t info_va, uint32_t result_va, uint32_t own,
                             uint32_t other, uint32_t event_va)
{
    const TouchInfo *info = GUEST(const TouchInfo, info_va);
    ContactEvent *event = GUEST(ContactEvent, event_va);
    ContactPlace *place = GUEST(ContactPlace, event_va);
    memset(event, 0, sizeof *event);
    memcpy(place->position, info->position, sizeof place->position);
    memcpy(place->normal, info->normal, sizeof place->normal);
    place->gap = *GUEST(const float, CONTACT_GAP_VA);
    event->body[0] = own;
    event->body[1] = other;
    const uint32_t body = guest_thiscall(TOUCHER_BODY_VA, toucher->object, 0, NULL);
    const uint32_t own_side = body + (uint32_t)offsetof(ToucherBody, side), side = info->side;
    const uint32_t rigid = guest_thiscall(AS_RIGID_BODY_VA, other, 0, NULL);
    if (rigid && !GUEST(const RigidObject, rigid)->field_0x58)
        memset(GUEST(TouchResult, result_va)->field_0x20, 0, sizeof(float) * 4);
    event->unknown_0x28[0] = GUEST(const ShapeWithData, GUEST(const ToucherBody, body)->side)->user_data;
    event->unknown_0x28[1] = guest_call(SHAPE_USER_DATA_VA, side, info->shape_key, 0, NULL);
    const uint32_t args[4] = { own_side, side, info_va, info_va + (uint32_t)offsetof(TouchInfo, normal) };
    guest_thiscall(RELATIVE_SPEED_VA, event_va, 4, args);
}

static void body_touched(const Toucher *toucher, uint32_t info_va, uint32_t result_va, uint32_t event_va)
{
    const uint32_t body_va = GUEST(const TouchInfo, info_va)->body;
    if (touched_body_has_no_velocity(GUEST(const TouchedBody, body_va)))
        return;
    const uint32_t own = toucher->object;
    const uint32_t other = guest_thiscall(NODE_ATTRIBUTE_VA, body_va + (uint32_t)offsetof(TouchedBody, node), 0, NULL);
    if (!own || !other || !owner_of(own) || !owner_of(other))
        return;
    touch_fill_event(toucher, info_va, result_va, own, other, event_va);
    guest_thiscall(CONTACT_LIST_APPEND_VA, GUEST_U32(CONTACT_LIST_VA), 1, &event_va);
}

/* cdecl (toucher, not used, info, result); plain ret; a callback whose result nothing here shows
 * a use of. The 16-byte aligned frame is 0x64 bytes and three saved registers; the contact is
 * 0x38 bytes into it. */
void contact_glue_body_touched(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x70u;
    const uint32_t toucher = guest_arg(0), info = guest_arg(2), result = guest_arg(3);
    g_esp = frame;
    body_touched(GUEST(const Toucher, toucher), info, result, frame + 0x38u);
    g_esp = entry;
    guest_return(0);
}

/* the result's four floats, and the list's count and next place unless it is full (0x00134620) */
int contact_writes_body_touched(GuestRange *out, int max)
{
    const uint32_t result = guest_arg(3) + (uint32_t)offsetof(TouchResult, field_0x20);
    const uint32_t array_va = GUEST_U32(CONTACT_LIST_VA) + (uint32_t)offsetof(HoldsContacts, contacts);
    const uint32_t count = (uint32_t)GUEST(const ContactArray, array_va)->count;
    int n = add_write_range(out, max, 0, result, sizeof(float) * 4);
    if (count == CONTACT_LIST_CAPACITY)
        return n;
    n = add_write_range(out, max, n, array_va, sizeof(int32_t));
    return add_write_range(out, max, n, array_va + (uint32_t)offsetof(ContactArray, contact)
                                            + count * (uint32_t)sizeof(ContactEvent), sizeof(ContactEvent));
}

/* 0x000C44E0: may a group of bodies go to sleep? Two clocks run: each time the fast one passes its
 * interval the fast test of every body is asked, else each time the slow one passes its the slow
 * test. Every body is asked even when one has said no; one with nothing to ask says no. The fast
 * test must pass six times to count (the counter is not reset when it fails: kept), the slow one
 * once. */
typedef struct {
    uint8_t  unknown_0x00[0x30];
    float    fast_interval, slow_interval;   /* +0x30, +0x34  seconds */
} SleepSettings;
typedef struct {
    uint8_t  unknown_0x00[0x20];
    uint32_t settings;           /* +0x20  SleepSettings * */
    uint8_t  unknown_0x24[8];
    int8_t   passed;             /* +0x2C  fast tests passed */
    uint8_t  unknown_0x2D[7];
    float    fast_clock, slow_clock;         /* +0x34, +0x38 */
    uint32_t bodies;             /* +0x3C  SleepyBody *[] */
    int32_t  body_count;         /* +0x40 */
} SleepGroup;
typedef struct { uint8_t unknown_0x00[0x54]; uint32_t tester; } SleepyBody;                 /* +0x54 */
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t fast_test, slow_test;           /* +0x14, +0x18  (answer: a byte, body) -> answer */
} SleepTesterVtable;
_Static_assert(offsetof(SleepSettings, slow_interval) == 0x34, "SleepSettings layout");
_Static_assert(offsetof(SleepGroup, passed) == 0x2C, "SleepGroup layout");
_Static_assert(offsetof(SleepGroup, fast_clock) == 0x34, "SleepGroup layout");
_Static_assert(offsetof(SleepGroup, body_count) == 0x40, "SleepGroup layout");
_Static_assert(offsetof(SleepTesterVtable, fast_test) == 0x14, "SleepTesterVtable layout");
enum { SLEEP_FAST_TESTS = 5 };

/* `answer_va`: where each test puts its answer */
static bool sleep_group_all_pass(const SleepGroup *group, bool fast, uint32_t answer_va)
{
    bool all = true;
    for (int32_t i = 0; i < group->body_count; i++) {
        const uint32_t body = GUEST(const uint32_t, group->bodies)[i];
        const uint32_t tester = GUEST(const SleepyBody, body)->tester, args[2] = { answer_va, body };
        if (!tester) {
            all = false;
            continue;
        }
        const SleepTesterVtable *methods = GUEST(const SleepTesterVtable, GUEST_U32(tester));
        const uint32_t answer = guest_thiscall(fast ? methods->fast_test : methods->slow_test, tester, 2, args);
        if (!*GUEST(const uint8_t, answer))
            all = false;
    }
    return all;
}

static bool sleep_group_step(SleepGroup *group, float seconds, uint32_t answer_va)
{
    const SleepSettings *settings = GUEST(const SleepSettings, group->settings);
    group->fast_clock = (float)x87_add(seconds, group->fast_clock);
    group->slow_clock = (float)x87_add(group->slow_clock, seconds);
    if (group->fast_clock > settings->fast_interval) {
        group->fast_clock = (float)x87_sub(group->fast_clock, settings->fast_interval);
        if (!sleep_group_all_pass(group, true, answer_va))
            return false;
        if (group->passed < SLEEP_FAST_TESTS) {
            group->passed++;
            return false;
        }
        group->passed = 0;
        return true;
    }
    if (!(group->slow_clock > settings->slow_interval))
        return false;
    group->slow_clock = (float)x87_sub(group->slow_clock, settings->slow_interval);
    return sleep_group_all_pass(group, false, answer_va);
}

/* thiscall (result: a byte, seconds *); ret 8; eax = where the result is; three saved registers.
 * The second argument's slot is used for the slow clock and then for the tests' answers. */
void contact_glue_sleep_group_step(void)
{
    const uint32_t entry = g_esp, result = guest_arg(0), slot = entry + 8u;
    const float seconds = *GUEST(const float, guest_arg(1));
    SleepGroup *group = GUEST(SleepGroup, g_ecx);
    const float slow_clock = (float)x87_add(group->slow_clock, seconds);
    memcpy(GUEST(uint8_t, slot), &slow_clock, sizeof slow_clock);
    g_esp = entry - 0x0Cu;
    *GUEST(uint8_t, result) = sleep_group_step(group, seconds, slot) ? 1 : 0;
    g_esp = entry;
    g_eax = result;
    guest_return(8);
}

/* The tests there are: never (0x000C0BD0, vtable 0x00231B98), which writes its answer only, and
 * the ones that compare with where the body was (0x000C1190, 0x000C1260, vtable 0x00231C58),
 * which keep the new place and turn in the tester at +0x10 and at +0x30. */
#define SLEEP_NEVER_VA     0x000C0BD0u
#define SLEEP_FAST_TEST_VA 0x000C1190u
#define SLEEP_SLOW_TEST_VA 0x000C1260u
typedef struct { uint8_t unknown_0x00[0x10]; float fast_place[2][4], slow_place[2][4]; } PlaceTester;  /* +0x10, +0x30 */
_Static_assert(offsetof(PlaceTester, slow_place) == 0x30, "PlaceTester layout");

int contact_writes_sleep_group_step(GuestRange *out, int max)
{
    const SleepGroup *group = GUEST(const SleepGroup, g_ecx);
    const uint32_t clocks = g_ecx + (uint32_t)offsetof(SleepGroup, fast_clock);
    int n = add_write_range(out, max, 0, guest_arg(0), 1);
    n = add_write_range(out, max, n, g_esp + 8u, sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SleepGroup, passed), 1);
    n = add_write_range(out, max, n, clocks, 2 * sizeof(float));
    for (int32_t i = 0; i < group->body_count && n >= 0; i++) {
        const uint32_t tester = GUEST(const SleepyBody, GUEST(const uint32_t, group->bodies)[i])->tester;
        if (!tester)
            continue;
        const SleepTesterVtable *methods = GUEST(const SleepTesterVtable, GUEST_U32(tester));
        if (methods->fast_test == SLEEP_NEVER_VA && methods->slow_test == SLEEP_NEVER_VA)
            continue;
        if (methods->fast_test != SLEEP_FAST_TEST_VA || methods->slow_test != SLEEP_SLOW_TEST_VA)
            return -1;
        n = add_write_range(out, max, n, tester + (uint32_t)offsetof(PlaceTester, fast_place),
                            (uint32_t)(sizeof(PlaceTester) - offsetof(PlaceTester, fast_place)));
    }
    return n;
}

/* ------------------------------------------------ the walking character's surfaces */

#define WALK_FACES_UP_VA    0x00228B00u   /* 0.2f */
#define RSQRT_THREE_VA      0x00226190u   /* 3.0f */
#define WALK_EXTRA_PLANES   4             /* upright planes added in one call */

enum {                                    /* WalkState.flags */
    WALK_TOO_STEEP  = 0x01,               /* stands on something steeper than its limit */
    WALK_ON_GROUND  = 0x02,               /* touches something that faces up */
    WALK_IN_THE_AIR = 0x04,               /* touches nothing */
    WALK_WATCHES    = 0x08,               /* this routine does anything at all */
};

/* The listener part (+0x14) of a character's proxy (vtable 0x002376E8). */
typedef struct {
    uint8_t unknown_0x00[0x8C];
    float   slope_limit;         /* +0x8C  smallest upward part of a plane it can stand on */
    uint8_t unknown_0x90[0x0F];
    uint8_t flags;               /* +0x9F */
    float   floor_height;        /* +0xA0  highest level floor touched */
} WalkState;
typedef struct { float position[4]; float normal[4]; uint8_t unknown_0x20[0x10]; } WalkContact;
typedef struct { uint32_t contacts; int32_t count; } WalkContacts;       /* WalkContact * */
/* A plane the movement solver keeps the character out of. */
typedef struct {
    float    plane[4];           /* +0x00 */
    float    velocity[4];        /* +0x10 */
    float    friction;           /* +0x20 */
    float    friction_up;        /* +0x24 */
    float    friction_down;      /* +0x28 */
    float    friction_moving;    /* +0x2C */
    uint32_t priority;           /* +0x30 */
    uint8_t  unknown_0x34[0x0C];
} WalkPlane;
typedef struct {
    uint8_t  unknown_0x00[0x30];
    float    up[4];              /* +0x30 */
    uint8_t  unknown_0x40[8];
    uint32_t planes;             /* +0x48  WalkPlane * */
    int32_t  count;              /* +0x4C */
} WalkSolver;
_Static_assert(offsetof(WalkState, flags) == 0x9F, "WalkState layout");
_Static_assert(offsetof(WalkState, floor_height) == 0xA0, "WalkState layout");
_Static_assert(sizeof(WalkContact) == 0x30, "WalkContact size");
_Static_assert(sizeof(WalkPlane) == 0x40, "WalkPlane size");
_Static_assert(offsetof(WalkPlane, priority) == 0x30, "WalkPlane layout");
_Static_assert(offsetof(WalkSolver, count) == 0x4C, "WalkSolver layout");

/* the highest contact whose normal points straight up */
static void walk_note_floor(WalkState *walk, const WalkContacts *contacts)
{
    for (int32_t i = 0; i < contacts->count; i++) {
        const WalkContact *c = &GUEST(const WalkContact, contacts->contacts)[i];
        if (c->position[2] > walk->floor_height && c->normal[2] == 1.0f)
            walk->floor_height = c->position[2];
    }
}

/* Add an upright copy of a plane that is too steep to stand on, behind the last one: its normal
 * without the upward part, made one long with the reciprocal-square-root estimate and a Newton
 * step (len2 = z^2 + (y^2 + x^2), r = rsqrt(len2), k = (0.5 r)(3 - (len2 r) r)). The steep
 * plane's own friction is changed first, so the copy takes that over too. */
static void walk_add_upright_plane(WalkSolver *solver, WalkPlane *steep, float upward)
{
    const float half = *GUEST(const float, GAME_FLOAT_HALF_VA), three = *GUEST(const float, RSQRT_THREE_VA);
    WalkPlane *added = &GUEST(WalkPlane, solver->planes)[solver->count];
    const float down = 0.0f - upward;
    float v[4];

    steep->friction = 0.0f;
    steep->friction_moving = 0.0f;
    steep->friction_up = 1.0f;
    steep->friction_down = 0.0f;
    memcpy(added, steep, offsetof(WalkPlane, unknown_0x34));
    memset(added->velocity, 0, sizeof added->velocity);
    for (int i = 0; i < 4; i++)
        v[i] = added->plane[i] + down * solver->up[i];
    const float len2 = v[2] * v[2] + (v[1] * v[1] + v[0] * v[0]);
    const float r = sse_rsqrtss(len2);
    const float k = (half * r) * (three - (len2 * r) * r);
    added->friction_moving = 1.0f;
    added->friction = 0.0f;
    for (int i = 0; i < 4; i++)
        added->plane[i] = k * v[i];
    solver->count++;
}

/* 0x0012BBB0: before a walking character's step is solved, look at what it touches: note the
 * highest level floor (unless it stood on the ground last time) and whether it stands on
 * anything, and give every plane too steep to stand on an upright copy, four at most, so that
 * the character cannot climb it. A plane it can stand on gets full friction downhill. The number
 * of planes is read again each turn, so the copies are looked at as well. */
static void walk_look_at_surfaces(WalkState *walk, const WalkContacts *contacts, WalkSolver *solver)
{
    int added = 0;
    if (!(walk->flags & WALK_WATCHES))
        return;
    if (!(walk->flags & WALK_ON_GROUND))
        walk_note_floor(walk, contacts);
    walk->flags &= (uint8_t)~(WALK_TOO_STEEP | WALK_ON_GROUND);
    walk->flags = (uint8_t)((walk->flags & ~WALK_IN_THE_AIR) | (solver->count == 0 ? WALK_IN_THE_AIR : 0));
    for (int32_t i = 0; i < solver->count && added < WALK_EXTRA_PLANES; i++) {
        WalkPlane *p = &GUEST(WalkPlane, solver->planes)[i];
        const float upward = p->plane[2] * solver->up[2]
                           + (p->plane[1] * solver->up[1] + p->plane[0] * solver->up[0]);
        if (!(upward > *GUEST(const float, WALK_FACES_UP_VA)))
            continue;
        const bool too_steep = walk->slope_limit > upward;
        walk->flags |= WALK_ON_GROUND;
        if (too_steep) {
            walk->flags |= WALK_TOO_STEEP;
            walk_add_upright_plane(solver, p, upward);
            added++;
        } else {
            p->friction_down = 1.0f;
        }
    }
}

/* Slot 0 of the listener interface (vtable 0x002376D0). All three arguments, the object
 * included, are on the stack, and the caller pops them: plain ret; no result. */
void contact_glue_walk_look_at_surfaces(void)
{
    walk_look_at_surfaces(GUEST(WalkState, guest_arg(0)), GUEST(const WalkContacts, guest_arg(1)),
                          GUEST(WalkSolver, guest_arg(2)));
    guest_return(0);
}

/* The flags and the floor height; for each plane there is its frictions; and the planes that
 * may be added, up to the priority. */
int contact_writes_walk_look_at_surfaces(GuestRange *out, int max)
{
    const uint32_t walk = guest_arg(0), solver_va = guest_arg(2);
    const WalkSolver *solver = GUEST(const WalkSolver, solver_va);
    int n = add_write_range(out, max, 0, walk + (uint32_t)offsetof(WalkState, flags), 1);
    if (!(GUEST(const WalkState, walk)->flags & WALK_WATCHES))
        return n;
    n = add_write_range(out, max, n, walk + (uint32_t)offsetof(WalkState, floor_height), sizeof(float));
    if (solver->count <= 0)
        return n;
    n = add_write_range(out, max, n, solver_va + (uint32_t)offsetof(WalkSolver, count), sizeof(int32_t));
    return add_write_range(out, max, n, solver->planes,
                           (uint32_t)(solver->count + WALK_EXTRA_PLANES) * (uint32_t)sizeof(WalkPlane));
}

/* ------------------------------------------------ a listener's list of new contacts */

/* A listener collects a step's contacts and deals with them all at once. */
enum { LISTENER_CONTACTS = 256 };
typedef struct {
    uint32_t     vtable;         /* +0x0000 */
    uint8_t      unknown_0x0004[0x10];
    int32_t      count;          /* +0x0014 */
    ContactEvent contact[LISTENER_CONTACTS];   /* +0x0018 */
    int32_t      later_count;    /* +0x3818 */
    int32_t      later[1];       /* +0x381C  places in `contact` */
} ContactListener;
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t take; } ContactListenerVtable;   /* +0x1C: (contact) */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t hears_contacts;     /* +0x0C: () -> bool */
} ContactBodyVtable0C;
_Static_assert(offsetof(ContactListener, count) == 0x14, "ContactListener layout");
_Static_assert(offsetof(ContactListener, contact) == 0x18, "ContactListener layout");
_Static_assert(offsetof(ContactListener, later_count) == 0x3818, "ContactListener layout");
_Static_assert(offsetof(ContactListenerVtable, take) == 0x1C, "ContactListenerVtable layout");
_Static_assert(offsetof(ContactBodyVtable0C, hears_contacts) == 0x0C, "ContactBodyVtable0C layout");

/* the game's scratch memory: a stack of blocks */
#define SCRATCH_STACK_VA       0x00250AA4u
#define SCRATCH_COPY_VA        0x000D83A0u   /* thiscall (stack), (from, to, bytes, 1) */
#define SCRATCH_WAIT_VA        0x000E01D0u   /* thiscall (stack), (1, 1): does nothing */
#define CONTACT_LIST_CLEAR_VA  0x001345F0u   /* thiscall (listener) */
#define CONTACT_SCRATCH_BYTES  0x3810u       /* the count and the 256 contacts, rounded up */
typedef struct { uint32_t base, unknown_0x04, top; } ScratchStack;                     /* +0x00, +0x08 */

/* here neither body is ever 0 */
static uint32_t contact_owner_of(uint32_t body)
{
    return guest_thiscall(GUEST(const ContactBodyVtable, GUEST_U32(body))->owner, body, 0, NULL);
}

static uint32_t listener_copy_to_scratch(uint32_t listener_va)
{
    ScratchStack *scratch = GUEST(ScratchStack, SCRATCH_STACK_VA);
    const uint32_t top = scratch->top, wait[2] = { 1, 1 };
    const uint32_t copy[4] = { listener_va + (uint32_t)offsetof(ContactListener, count), scratch->base + top,
                               CONTACT_SCRATCH_BYTES, 1 };
    scratch->top = top + CONTACT_SCRATCH_BYTES;
    guest_thiscall(SCRATCH_COPY_VA, SCRATCH_STACK_VA, 4, copy);
    guest_thiscall(SCRATCH_WAIT_VA, SCRATCH_STACK_VA, 2, wait);
    return top;
}

static void listener_take_contacts(uint32_t listener_va)
{
    const ContactListener *listener = GUEST(const ContactListener, listener_va);
    for (int32_t i = 0; i < listener->count; i++) {
        const ContactEvent *contact = &listener->contact[i];
        const uint32_t contact_va = listener_va + (uint32_t)offsetof(ContactListener, contact)
                                    + (uint32_t)i * (uint32_t)sizeof(ContactEvent);
        if (contact_owner_of(contact->body[0]) && contact_owner_of(contact->body[1]))
            guest_thiscall(GUEST(const ContactListenerVtable, listener->vtable)->take, listener_va, 1, &contact_va);
    }
}

/* 0x0005E060: deal with the contacts collected so far: every one whose two bodies both belong to
 * something goes to the listener's own method, then the list is emptied. Slot +0x4C of the
 * vtable 0x0022A7D4. The list is copied to scratch memory first, where nothing reads it (kept). */
static void listener_flush(uint32_t listener_va)
{
    const uint32_t top = listener_copy_to_scratch(listener_va);
    listener_take_contacts(listener_va);
    guest_thiscall(CONTACT_LIST_CLEAR_VA, listener_va, 0, NULL);
    GUEST(ScratchStack, SCRATCH_STACK_VA)->top = top;
}

/* thiscall, plain ret; a local and three saved registers, a fourth in the loop; no result */
void contact_glue_listener_flush(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    listener_flush(g_ecx);
    g_esp = entry;
    guest_return(0);
}

static bool contact_body_hears(uint32_t body)
{
    return (uint8_t)guest_thiscall(GUEST(const ContactBodyVtable0C, GUEST_U32(body))->hears_contacts, body, 0, NULL) != 0;
}

/* Give one side of a contact the message contact_tell_side (above) sends, turned round for the
 * second side. `message_va` is room for it. */
#define CONTACT_BEGAN 0x34CAF8C9u
static void contact_tell_owner(uint32_t receiver, uint32_t other, uint32_t contact_va, bool turned, uint32_t message_va)
{
    const uint32_t id = CONTACT_BEGAN, copy_va = message_va + (uint32_t)offsetof(ContactMessage, contact);
    ContactMessage *message = GUEST(ContactMessage, message_va);
    guest_thiscall(CONTACT_MESSAGE_INIT_VA, message_va, 1, &id);
    message->vtable = CONTACT_MESSAGE_VTABLE;
    message->other = other;
    guest_thiscall(CONTACT_COPY_VA, copy_va, 1, &contact_va);
    if (turned)
        guest_thiscall(CONTACT_MIRROR_VA, copy_va, 0, NULL);
    guest_thiscall(GUEST(const ContactOwnerVtable, GUEST_U32(receiver))->message, receiver, 1, &message_va);
}

/* 0x0005E430: tell both owners about each contact put off until now, if both bodies have one and
 * as far as the body wants its contacts told; then empty that list. Slot +0x50 of the vtable
 * 0x0022A7D4. The list's length is read again after every contact. */
static void listener_tell_later(uint32_t listener_va, uint32_t first_message, uint32_t second_message)
{
    ContactListener *listener = GUEST(ContactListener, listener_va);
    for (int32_t i = 0; i != listener->later_count; i++) {
        const uint32_t contact_va = listener_va + (uint32_t)offsetof(ContactListener, contact)
                                    + (uint32_t)listener->later[i] * (uint32_t)sizeof(ContactEvent);
        const ContactEvent *contact = GUEST(const ContactEvent, contact_va);
        const uint32_t first = contact_owner_of(contact->body[0]);
        const uint32_t second = contact_owner_of(contact->body[1]);
        if (!first || !second)
            continue;
        if (contact_body_hears(contact->body[0]))
            contact_tell_owner(first, second, contact_va, false, first_message);
        if (contact_body_hears(contact->body[1]))
            contact_tell_owner(second, first, contact_va, true, second_message);
    }
    listener->later_count = 0;
}

/* thiscall, plain ret; 0x94 bytes of frame, which end in the two messages, and four saved
 * registers; no result. The original clears seven fields of each copy before copying over them,
 * and empties the list with the general "erase from here to there" loop, which has nothing to move. */
void contact_glue_listener_tell_later(void)
{
    const uint32_t entry = g_esp, first = entry - (uint32_t)sizeof(ContactMessage);
    g_esp = entry - 0xA4u;
    listener_tell_later(g_ecx, first, first - (uint32_t)sizeof(ContactMessage));
    g_esp = entry;
    guest_return(0);
}

/* ------------------------------------------------ the contact a prop shows */

#define CONTACT_SEND_VA    0x001088D0u    /* thiscall (instance): contact_send, above */
#define CONTACT_NOWHERE_VA 0x00278BECu    /* a vector of zeroes */
enum { BODY_ATTRIBUTE_CONTACT = 7 };

typedef struct { float point[3], normal[3]; } ContactEventPlace;                          /* how a ContactEvent starts */
_Static_assert(offsetof(ContactEventPlace, normal) == 0x0C, "ContactEventPlace layout");
typedef struct { uint32_t active, point, normal, options; } ContactSendArguments;
typedef struct { uint32_t next, prev, unknown_0x08[2], attachment; } PropRingLink;     /* +0x10 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t prop; } PropAttachmentVtable;    /* +0x18: () -> prop, or 0 */
typedef struct {
    uint32_t vtable;             /* +0x000  ContactPropVtable * */
    uint8_t  unknown_0x004[0x24];
    uint32_t instance;           /* +0x028  ContactSender * */
    uint8_t  unknown_0x02C[0x44];
    uint32_t attached;           /* +0x070  a ring of PropRingLink; this is its head */
    uint8_t  unknown_0x074[0x278];
    uint32_t vehicle;            /* +0x2EC  the player's only */
    uint8_t  unknown_0x2F0[0x0C];
    uint32_t vehicle_state;      /* +0x2FC  the player's only; 0 for none */
} ContactProp;
typedef struct {
    uint8_t  unknown_0x00[0x84];
    uint32_t show_contact;       /* +0x84: (contact, point) */
    uint32_t end_contact;        /* +0x88: () */
} ContactPropVtable;
typedef struct {
    uint8_t  unknown_0x00[0x3C];
    uint32_t attribute;          /* +0x3C: (which) */
    uint32_t unknown_0x40;
    uint32_t attribute_2;        /* +0x44: () */
} ContactBodyAttributes;
_Static_assert(offsetof(PropRingLink, attachment) == 0x10, "PropRingLink layout");
_Static_assert(offsetof(PropAttachmentVtable, prop) == 0x18, "PropAttachmentVtable layout");
_Static_assert(offsetof(ContactProp, instance) == 0x28, "ContactProp layout");
_Static_assert(offsetof(ContactProp, attached) == 0x70, "ContactProp layout");
_Static_assert(offsetof(ContactProp, vehicle) == 0x2EC, "ContactProp layout");
_Static_assert(offsetof(ContactProp, vehicle_state) == 0x2FC, "ContactProp layout");
_Static_assert(offsetof(ContactPropVtable, show_contact) == 0x84, "ContactPropVtable layout");
_Static_assert(offsetof(ContactBodyAttributes, attribute_2) == 0x44, "ContactBodyAttributes layout");

static void contact_send_to(uint32_t instance, const ContactSendArguments *a)
{
    const uint32_t arguments[4] = { a->active, a->point, a->normal, a->options };
    guest_thiscall(CONTACT_SEND_VA, instance, 4, arguments);
}

/* the same to every prop that hangs on this one */
static void contact_send_to_attached(uint32_t prop_va, const ContactSendArguments *a)
{
    const uint32_t head = prop_va + (uint32_t)offsetof(ContactProp, attached);
    for (uint32_t link = GUEST_U32(head); link != head; link = GUEST(const PropRingLink, link)->next) {
        const uint32_t attachment = GUEST(const PropRingLink, link)->attachment;
        const uint32_t prop = guest_thiscall(GUEST(const PropAttachmentVtable, GUEST_U32(attachment))->prop, attachment, 0, NULL);
        if (prop)
            contact_send_to(GUEST(const ContactProp, prop)->instance, a);
    }
}

static ContactSendArguments contact_send_arguments(uint32_t contact_va, uint32_t point, uint32_t active)
{
    return (ContactSendArguments){ active, point, contact_va + (uint32_t)offsetof(ContactEventPlace, normal),
                                   GUEST(const ContactEvent, contact_va)->unknown_0x28[1] };
}

static void prop_end_contact(uint32_t prop)
{
    guest_thiscall(GUEST(const ContactPropVtable, GUEST_U32(prop))->end_contact, prop, 0, NULL);
}

/* 0x00087770: show no contact any more: an update of nothing to the prop and all that hangs on
 * it. Slot +0x88 of the vtable 0x0022E5E0. */
static void prop_contact_ended(uint32_t prop)
{
    const ContactSendArguments nothing = { 0, CONTACT_NOWHERE_VA, CONTACT_NOWHERE_VA, 0 };
    contact_send_to(GUEST(const ContactProp, prop)->instance, &nothing);
    contact_send_to_attached(prop, &nothing);
}

/* thiscall, plain ret, two saved registers; no result */
void contact_glue_prop_contact_ended(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    prop_contact_ended(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* The two routines below ask the contact's second body whether it shows at all, and ask again
 * for the answer they send. */
static bool contact_second_shows(uint32_t contact_va, bool by_attribute_2)
{
    static const uint32_t which = BODY_ATTRIBUTE_CONTACT;
    const uint32_t body = GUEST(const ContactEvent, contact_va)->body[1];
    if (!body)
        return false;
    const ContactBodyAttributes *vtable = GUEST(const ContactBodyAttributes, GUEST_U32(body));
    return by_attribute_2 ? guest_thiscall(vtable->attribute_2, body, 0, NULL) != 0
                          : guest_thiscall(vtable->attribute, body, 1, &which) != 0;
}

/* 0x000876C0: show a contact on a prop and on all that hangs on it, if the second body has its
 * attribute 2; otherwise the prop's contact has ended. Slot +0x84 of the vtable 0x0022E5E0. */
static void prop_show_contact(uint32_t prop, uint32_t contact_va, uint32_t point)
{
    const uint32_t body = GUEST(const ContactEvent, contact_va)->body[1];
    const uint32_t active = guest_thiscall(GUEST(const ContactBodyAttributes, GUEST_U32(body))->attribute_2, body, 0, NULL);
    const ContactSendArguments a = contact_send_arguments(contact_va, point, active);
    contact_send_to(GUEST(const ContactProp, prop)->instance, &a);
    contact_send_to_attached(prop, &a);
}

/* thiscall (contact, point), ret 8; two locals, three saved registers and a fourth once the
 * contact is to be shown; the original then keeps the normal's address in the first argument's
 * slot; no result */
void contact_glue_prop_show_contact(void)
{
    const uint32_t entry = g_esp, prop = g_ecx, contact = guest_arg(0), point = guest_arg(1);
    g_esp = entry - 0x14u;
    if (contact_second_shows(contact, true)) {
        g_esp = entry - 0x18u;
        GUEST_U32(entry + 4u) = contact + (uint32_t)offsetof(ContactEventPlace, normal);
        prop_show_contact(prop, contact, point);
    } else {
        prop_end_contact(prop);
    }
    g_esp = entry;
    guest_return(8);
}

/* 0x0007ECF0: the player's own: as above, but the second body answers with its attribute 7, and
 * what the player rides or drives is told of the contact first. In two of the states of riding
 * the player's model gets the update twice (kept). Slot +0x84 of the vtable 0x0022C9F8. */
static uint32_t player_contact_active(uint32_t contact_va)
{
    static const uint32_t which = BODY_ATTRIBUTE_CONTACT;
    const uint32_t body = GUEST(const ContactEvent, contact_va)->body[1];
    return guest_thiscall(GUEST(const ContactBodyAttributes, GUEST_U32(body))->attribute, body, 1, &which);
}

static void player_show_contact(uint32_t player_va, uint32_t contact_va, uint32_t point, uint32_t active)
{
    const ContactProp *player = GUEST(const ContactProp, player_va);
    const uint32_t vehicle = player->vehicle_state ? player->vehicle : 0, instance = player->instance;
    const ContactSendArguments a = contact_send_arguments(contact_va, point, active);
    if (vehicle) {
        const uint32_t arguments[2] = { contact_va, point };
        guest_thiscall(GUEST(const ContactPropVtable, GUEST_U32(vehicle))->show_contact, vehicle, 2, arguments);
        if (player->vehicle_state == 1 || player->vehicle_state == 2)
            contact_send_to(instance, &a);
    }
    contact_send_to(instance, &a);
    contact_send_to_attached(player_va, &a);
}

/* thiscall (contact, point), ret 8; the frame as above; the original keeps the attribute in the
 * first argument's slot; no result */
void contact_glue_player_show_contact(void)
{
    const uint32_t entry = g_esp, player = g_ecx, contact = guest_arg(0), point = guest_arg(1);
    g_esp = entry - 0x14u;
    if (contact_second_shows(contact, false)) {
        g_esp = entry - 0x18u;
        const uint32_t active = player_contact_active(contact);
        GUEST_U32(entry + 4u) = active;
        player_show_contact(player, contact, point, active);
    } else {
        prop_end_contact(player);
    }
    g_esp = entry;
    guest_return(8);
}

/* ------------------------------------------------ things that react to being touched */

/* 0x00063BF0: have every thing in a list that the sweep is meant for try whether the sweep
 * touches it, and tell it which it was. A thing is prepared with the second argument first. */
typedef struct { int32_t count; uint32_t thing[1]; } TouchList;                        /* +0x04 */
typedef struct {
    uint32_t unknown_0x00;
    float    from[3];            /* +0x04 */
    float    to[3];              /* +0x10 */
    uint8_t  unknown_0x1C[8];
    uint32_t mask, wanted;       /* +0x24, +0x28  of a thing's flags */
} TouchSweep;
typedef struct { uint32_t vtable, flags; } TouchThing;
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t is_touched;         /* +0x0C: (from, to, size) -> bool */
    uint32_t unknown_0x10;
    uint32_t prepare;            /* +0x14: (x) */
    uint32_t unknown_0x18;
    uint32_t touched;            /* +0x1C: (whether the size is not 0, 0, 0) */
    uint32_t not_touched;        /* +0x20: () */
} TouchThingVtable;
_Static_assert(offsetof(TouchSweep, to) == 0x10, "TouchSweep layout");
_Static_assert(offsetof(TouchSweep, mask) == 0x24, "TouchSweep layout");
_Static_assert(offsetof(TouchThingVtable, is_touched) == 0x0C, "TouchThingVtable layout");
_Static_assert(offsetof(TouchThingVtable, not_touched) == 0x20, "TouchThingVtable layout");

static void touch_try(uint32_t sweep_va, uint32_t thing, uint32_t prepare, uint32_t size_bits, uint32_t has_size)
{
    const uint32_t test[3] = { sweep_va + (uint32_t)offsetof(TouchSweep, from),
                               sweep_va + (uint32_t)offsetof(TouchSweep, to), size_bits };
    const uint32_t touched[3] = { has_size, 0, 0 };
    const TouchThing *t = GUEST(const TouchThing, thing);
    guest_thiscall(GUEST(const TouchThingVtable, t->vtable)->prepare, thing, 1, &prepare);
    if ((uint8_t)guest_thiscall(GUEST(const TouchThingVtable, t->vtable)->is_touched, thing, 3, test))
        guest_thiscall(GUEST(const TouchThingVtable, t->vtable)->touched, thing, 3, touched);
    else
        guest_thiscall(GUEST(const TouchThingVtable, t->vtable)->not_touched, thing, 0, NULL);
}

static void touch_list_try(uint32_t sweep_va, const TouchList *list, uint32_t prepare, uint32_t size_bits, uint32_t has_size)
{
    const TouchSweep *sweep = GUEST(const TouchSweep, sweep_va);
    for (int32_t i = 0; i < list->count; i++) {
        const uint32_t thing = list->thing[i];
        if ((GUEST(const TouchThing, thing)->flags & sweep->mask) == sweep->wanted)
            touch_try(sweep_va, thing, prepare, size_bits, has_size);
    }
}

/* thiscall (list, x, size), ret 0xC; a local and four saved registers. The local's low byte says
 * whether the size is anything but 0 (a NaN is); its other three are left from the object's
 * address, and the original hands the whole word on. No result. */
void contact_glue_touch_list_try(void)
{
    const uint32_t entry = g_esp, sweep = g_ecx, list = guest_arg(0), prepare = guest_arg(1), size_bits = guest_arg(2);
    const bool has_size = *GUEST(const float, entry + 12u) != 0.0f;
    g_esp = entry - 0x14u;
    if (list)
        touch_list_try(sweep, GUEST(const TouchList, list), prepare, size_bits, (sweep & ~0xFFu) | (has_size ? 1u : 0u));
    g_esp = entry;
    guest_return(12);
}

/* 0x00064380: the same for things kept in a linked list. The i-th thing is found by walking from the
 * head each time, and the count is read again each time round. */
typedef struct { uint32_t next, unknown_0x04, thing; } TouchNode;                      /* +0x08 */
typedef struct { uint32_t head, unknown_0x04[2]; int32_t count; } TouchChain;          /* +0x0C */
_Static_assert(offsetof(TouchNode, thing) == 0x08, "TouchNode layout");
_Static_assert(offsetof(TouchChain, count) == 0x0C, "TouchChain layout");

static uint32_t touch_chain_thing(const TouchChain *chain, int32_t index)
{
    uint32_t node = chain->head;
    for (int32_t i = index; i != 0; i--)
        node = GUEST(const TouchNode, node)->next;
    return GUEST(const TouchNode, node)->thing;
}

static void touch_chain_try(uint32_t sweep_va, const TouchChain *chain, uint32_t prepare, uint32_t size_bits, uint32_t has_size)
{
    const TouchSweep *sweep = GUEST(const TouchSweep, sweep_va);
    for (int32_t i = 0; i < chain->count; i++) {
        const uint32_t thing = touch_chain_thing(chain, i);
        if ((GUEST(const TouchThing, thing)->flags & sweep->mask) == sweep->wanted)
            touch_try(sweep_va, thing, prepare, size_bits, has_size);
    }
}

/* thiscall (chain, x, size), ret 0xC; four saved registers. "Has a size" goes into the low byte of
 * the first argument's slot, whose other three bytes stay the chain's address, and the whole word is
 * handed on. The slot is not touched without a chain. No result. */
void contact_glue_touch_chain_try(void)
{
    const uint32_t entry = g_esp, sweep = g_ecx, chain = guest_arg(0), prepare = guest_arg(1), size_bits = guest_arg(2);
    if (chain) {
        const uint32_t has_size = (chain & ~0xFFu) | (*GUEST(const float, entry + 12u) != 0.0f ? 1u : 0u);
        GUEST_U32(entry + 4u) = has_size;
        g_esp = entry - 0x10u;
        touch_chain_try(sweep, GUEST(const TouchChain, chain), prepare, size_bits, has_size);
        g_esp = entry;
    }
    guest_return(12);
}

/* 0x00064DA0: have the things of a set of lists, and then those of the chain, try whether the sweep touches
 * them. Each list is with the size its things are tried at. */
#define TOUCH_LIST_TRY_VA  0x00063BF0u       /* thiscall on the sweep: (TouchList, prepare, size) */
#define TOUCH_CHAIN_TRY_VA 0x00064380u       /* thiscall on the sweep: (TouchChain, prepare, size) */
typedef struct {
    uint32_t key;
    uint32_t size;               /* +0x04 */
    uint8_t  unknown_0x08[8];
    uint32_t things;             /* +0x10  TouchList * */
} TouchGroup;
_Static_assert(offsetof(TouchGroup, things) == 0x10, "TouchGroup layout");
typedef struct {
    uint8_t  unknown_0x00[0x54];
    uint32_t group_count, group_capacity, groups;        /* +0x54, +0x58, +0x5C  TouchGroup *[] */
    uint32_t chain_size;         /* +0x60 */
    uint8_t  unknown_0x64[0x14];
    uint32_t chain;              /* +0x78  a TouchChain */
} TouchWorld;
_Static_assert(offsetof(TouchWorld, groups) == 0x5C, "TouchWorld layout");
_Static_assert(offsetof(TouchWorld, chain) == 0x78, "TouchWorld layout");

/* the vector is read again after each group: a thing that is told may change it */
static void touch_world_try(uint32_t sweep_va, uint32_t prepare)
{
    const TouchWorld *world = GUEST(const TouchWorld, sweep_va);
    for (uint32_t at = world->groups; at != world->groups + world->group_count * (uint32_t)sizeof(uint32_t);
         at += (uint32_t)sizeof(uint32_t)) {
        const TouchGroup *group = GUEST(const TouchGroup, GUEST_U32(at));
        const uint32_t list[3] = { group->things, prepare, group->size };
        guest_thiscall(TOUCH_LIST_TRY_VA, sweep_va, 3, list);
    }
    const uint32_t chain[3] = { sweep_va + (uint32_t)offsetof(TouchWorld, chain), prepare, world->chain_size };
    guest_thiscall(TOUCH_CHAIN_TRY_VA, sweep_va, 3, chain);
}

/* thiscall, one argument, ret 4, three saved registers; its caller reads no result. What a thing does
 * when it is told has no bound: contact_writes_decline. */
void contact_glue_touch_world_try(void)
{
    const uint32_t entry = g_esp, prepare = guest_arg(0);
    g_esp = entry - 12u;
    touch_world_try(g_ecx, prepare);
    g_esp = entry;
    guest_return(4);
}

/* ------------------------------------------------ the sweep along the camera's view */

/* 0x00064020, 0x00063A70: the first two steps of the frame (0x00065E00) of the object that tries which
 * things the camera's view touches. The same object as a TouchSweep, seen whole: `from` is the camera's
 * place and `to` the direction it looks in. While the camera moves little, a thing is not tried every
 * frame: the work is spread over four. */
#define SWEEP_WORLD_VA         0x00286768u
#define SWEEP_JUMP_VA          0x0022ADE0u    /* 2500.0f: a distance of 50, squared */
#define SWEEP_MOVED_VA         0x0022ADE8u    /* 400.0f: of 20 */
#define SWEEP_FRAMES_AFTER_JUMP 2
#define VEC3_DISTANCE_SQ_VA    0x000D4F40u    /* registers: a, b; the result on the x87 */
#define SWEEP_SUBTRACT_VA      0x000D4820u    /* registers: out, a; (b): out = a - b */
#define SWEEP_NORMALIZE_VA     0x000D5010u    /* thiscall () */
#define SWEEP_NO_PLACE         0x7F7FFFFFu    /* FLT_MAX: no camera place kept yet */
typedef struct {
    uint32_t unknown_0x00;
    ViewVec3 camera_place;       /* +0x04 */
    ViewVec3 view_direction;     /* +0x10 */
    int32_t  every_frame_left;   /* +0x1C  frames in which everything is still tried */
    int32_t  spread;             /* +0x20  frames the work is spread over: 1 or 4 */
    uint32_t turn_mask;          /* +0x24  3 while spread, else 0: a TouchSweep's mask */
    int32_t  turn;               /* +0x28  a TouchSweep's `wanted` */
    uint8_t  unknown_0x2C[0x20];
    uint32_t kinds;              /* +0x4C  what the focus lets be touched */
    uint8_t  unknown_0x50[4];
    int32_t  paced_count;        /* +0x54 */
    uint32_t unknown_0x58;
    uint32_t paced;              /* +0x5C  PacedThing *[] */
    float    pace;               /* +0x60 */
    int32_t  pace_wait;          /* +0x64 */
} ViewSweep;
typedef struct { uint32_t unknown_0x00; float pace; int32_t wait; } PacedThing;        /* +0x04, +0x08 */
typedef struct { uint8_t unknown_0x00[0x304C]; uint32_t cameras; } SweepWorld;         /* +0x304C */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t view; } SweepCameras;            /* +0x14  0: no camera */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t node; } SweepView;               /* +0x10  CameraNode * */
_Static_assert(offsetof(ViewSweep, every_frame_left) == 0x1C, "ViewSweep layout");
_Static_assert(offsetof(ViewSweep, turn_mask) == offsetof(TouchSweep, mask), "ViewSweep layout");
_Static_assert(offsetof(ViewSweep, kinds) == 0x4C, "ViewSweep layout");
_Static_assert(offsetof(ViewSweep, paced) == 0x5C, "ViewSweep layout");
_Static_assert(offsetof(ViewSweep, pace_wait) == 0x64, "ViewSweep layout");
_Static_assert(offsetof(SweepWorld, cameras) == 0x304C, "SweepWorld layout");

static uint32_t sweep_view(void)
{
    return GUEST(const SweepCameras, GUEST(const SweepWorld, GUEST_U32(SWEEP_WORLD_VA))->cameras)->view;
}

/* Spread the work, or do all of it this frame because the camera went far: more than 20 since the
 * last frame, or more than 50 and then two frames long. (A distance that is not a number is neither.) */
static void view_sweep_choose_spread(ViewSweep *sweep, double moved_sq)
{
    if (moved_sq > *GUEST(const float, SWEEP_JUMP_VA) && sweep->every_frame_left < SWEEP_FRAMES_AFTER_JUMP)
        sweep->every_frame_left = SWEEP_FRAMES_AFTER_JUMP;
    if (!(moved_sq > *GUEST(const float, SWEEP_MOVED_VA)) && sweep->every_frame_left <= 0) {
        sweep->spread = 4;
        sweep->turn_mask = 3;
        return;
    }
    sweep->every_frame_left--;
    sweep->spread = 1;
    sweep->turn_mask = 0;
    for (int32_t i = 0; i != sweep->paced_count; i++) {
        PacedThing *thing = GUEST(PacedThing, GUEST(const uint32_t, sweep->paced)[i]);
        thing->pace = 0.0f;
        thing->wait = sweep->spread;
    }
}

/* The next of the frames' turns; and the pace of each thing, and of the sweep itself, back to 0.75 once
 * its wait is over. */
static void view_sweep_take_turn(ViewSweep *sweep)
{
    if (++sweep->turn >= sweep->spread)
        sweep->turn = 0;
    for (int32_t i = 0; i != sweep->paced_count; i++) {
        PacedThing *thing = GUEST(PacedThing, GUEST(const uint32_t, sweep->paced)[i]);
        if (thing->wait > 0)
            thing->wait--;
        else
            thing->pace = 0.75f;
    }
    if (sweep->pace_wait > 0)
        sweep->pace_wait--;
    else
        sweep->pace = 0.75f;
}

/* `place_va`: room for the camera's place, read before anything else */
static void view_sweep_follow_camera(uint32_t sweep_va, uint32_t view_va, uint32_t place_va)
{
    ViewSweep *sweep = GUEST(ViewSweep, sweep_va);
    const uint32_t place_kept = sweep_va + (uint32_t)offsetof(ViewSweep, camera_place);
    const uint32_t direction = sweep_va + (uint32_t)offsetof(ViewSweep, view_direction);
    *GUEST(ViewVec3, place_va) = GUEST(const CameraNode, GUEST(const SweepView, view_va)->node)->position;
    if (GUEST_U32(place_kept) != SWEEP_NO_PLACE) {
        guest_call(VEC3_DISTANCE_SQ_VA, place_kept, place_va, 0, NULL);
        view_sweep_choose_spread(sweep, guest_pop_st0());
        view_sweep_take_turn(sweep);
    }
    sweep->camera_place = *GUEST(const ViewVec3, place_va);
    const uint32_t node_va = GUEST(const SweepView, view_va)->node;
    const uint32_t from = node_va + (uint32_t)offsetof(CameraNode, position);
    const uint32_t target = GUEST(const CameraNode, node_va)->lens + (uint32_t)offsetof(CameraLens, target);
    guest_call(SWEEP_SUBTRACT_VA, direction, target, 1, &from);
    guest_thiscall(SWEEP_NORMALIZE_VA, direction, 0, NULL);
}

/* thiscall, plain ret; four words of locals (the last three the camera's place) and four saved
 * registers; without a camera nothing happens; the caller reads no result */
void contact_glue_view_sweep_follow_camera(void)
{
    const uint32_t entry = g_esp, view = sweep_view();
    g_esp = entry - 0x20u;
    if (view)
        view_sweep_follow_camera(g_ecx, view, entry - 0x0Cu);
    g_esp = entry;
    guest_return(0);
}

/* The sweep's own fields up to the turn, its pace, and those of each thing. */
int contact_writes_view_sweep_follow_camera(GuestRange *out, int max)
{
    const ViewSweep *sweep = GUEST(const ViewSweep, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ViewSweep, camera_place),
                            (uint32_t)(offsetof(ViewSweep, unknown_0x2C) - offsetof(ViewSweep, camera_place)));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(ViewSweep, pace), sizeof(float) + sizeof(int32_t));
    for (int32_t i = 0; n >= 0 && i < sweep->paced_count; i++)
        n = add_write_range(out, max, n, GUEST(const uint32_t, sweep->paced)[i] + (uint32_t)offsetof(PacedThing, pace),
                            sizeof(float) + sizeof(int32_t));
    return n;
}

/* 0x00063A70: which kinds of thing may be touched: two bits by what the session's focus is, and the
 * word a global object asks for besides. */
#define SWEEP_SESSION_VA    0x0025FCECu
#define SWEEP_KINDS_VA      0x0025B140u
#define KIND_684CEB37_VA    0x00081A30u       /* thiscall () -> bool */
#define KIND_00679937_VA    0x00081A50u       /* thiscall () -> bool */
enum { SWEEP_KINDS_FOCUS_684CEB37 = 4, SWEEP_KINDS_FOCUS_00679937 = 8 };
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t focus; } SweepSession;           /* +0x38 */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t object; } SweepFocus;            /* +0x30 */
typedef struct { uint32_t unknown_0x00[2]; uint32_t kinds; } SweepKinds;               /* +0x08 */
_Static_assert(offsetof(SweepSession, focus) == 0x38, "SweepSession layout");
_Static_assert(offsetof(SweepFocus, object) == 0x30, "SweepFocus layout");

static void view_sweep_choose_kinds(ViewSweep *sweep)
{
    sweep->kinds = 0;
    const uint32_t focus_va = GUEST(const SweepSession, GUEST_U32(SWEEP_SESSION_VA))->focus;
    if (focus_va) {
        const SweepFocus *focus = GUEST(const SweepFocus, focus_va);
        if ((uint8_t)guest_thiscall(KIND_684CEB37_VA, focus->object, 0, NULL))
            sweep->kinds |= SWEEP_KINDS_FOCUS_684CEB37;
        if ((uint8_t)guest_thiscall(KIND_00679937_VA, focus->object, 0, NULL))
            sweep->kinds |= SWEEP_KINDS_FOCUS_00679937;
    }
    sweep->kinds |= GUEST(const SweepKinds, GUEST_U32(SWEEP_KINDS_VA))->kinds;
}

/* thiscall, plain ret; two saved registers; the caller reads no result */
void contact_glue_view_sweep_choose_kinds(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    view_sweep_choose_kinds(GUEST(ViewSweep, g_ecx));
    g_esp = entry;
    guest_return(0);
}

int contact_writes_view_sweep_choose_kinds(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ViewSweep, kinds), sizeof(uint32_t));
}

/* 0x00065B50: the third step: try the things whose turn it is and choose which of those that are touched
 * may show. The things tried join the list of touched ones (0x00065470, 0x00065540); each touched one that
 * is not of this frame's turn and is touched no longer leaves it. With more than the limit, the things are
 * weighed and put in order, and shown while their sizes fit (slot +0x40). Of the others those at work are
 * told to stop: all that are not of a type that is kept in the part that is still within the limit, and in
 * the rest all but the first five of a kept type. */
#define SWEEP_TRY_ARRAY_VA     0x00065470u    /* thiscall (things, dt, pace) */
#define SWEEP_TRY_RING_VA      0x00065540u    /* thiscall (ring, dt, pace) */
#define SWEEP_TOUCHED_ERASE_VA 0x000950C0u    /* thiscall on the vector: (first, last) */
#define SWEEP_TOUCHED_SORT_VA  0x00064500u    /* thiscall on the vector: (a comparison without state, first, last) */
#define SWEEP_THING_STOP       0x00800000u
enum { SWEEP_KEPT_BEYOND = 5 };
typedef struct {
    ViewSweep view;
    uint8_t   ring[0x10];        /* +0x68  things tried at the sweep's own pace */
    uint8_t   unknown_0x78[0x10];
    uint32_t  touched_count;     /* +0x88  with the next two, a vector */
    uint32_t  touched_room;
    uint32_t  touched;           /* +0x90  TouchedRecord[] */
} ViewSweepLists;
typedef struct { uint8_t unknown_0x00[0x50]; uint32_t limit; } ViewSweepLimit;         /* +0x50  int32_t * */
typedef struct { uint32_t thing; float weight, pace; } TouchedRecord;
typedef struct { uint32_t thing, weight, pace; } TouchedRecordBits;                    /* the same, to pass on */
typedef struct { uint32_t unknown_0x00; uint32_t pace, wait, things; } PacedThings;    /* +0x04 a float; +0x0C */
typedef struct {
    uint32_t vtable, turn, flags;
    uint8_t  unknown_0x0C[0x34];
    uint32_t owner;              /* +0x40 */
} SweepThing;
typedef struct {
    uint32_t unknown_0x00[3];
    uint32_t is_touched;         /* +0x0C  (place, direction, pace) -> al */
    uint32_t weigh;              /* +0x10  (place, direction) -> ST0 */
    uint32_t unknown_0x14[2];
    uint32_t show;               /* +0x1C  (at once: a byte, 0, 0) */
    uint32_t changed;            /* +0x20  () */
    uint32_t unknown_0x24[2];
    uint32_t is_at_work;         /* +0x2C  () -> al */
    uint32_t unknown_0x30[4];
    uint32_t size;               /* +0x40  () */
} SweepThingVtable;
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t type; } SweepThingOwner;         /* +0x28 */
typedef struct { uint32_t record; } SweepThingType;
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t flags; } SweepTypeRecord;        /* +0x2C */
enum { SWEEP_TYPE_KEPT = 1 << 6 };
_Static_assert(offsetof(ViewSweepLists, ring) == 0x68, "ViewSweepLists layout");
_Static_assert(offsetof(ViewSweepLists, touched) == 0x90, "ViewSweepLists layout");
_Static_assert(offsetof(SweepThing, owner) == 0x40, "SweepThing layout");
_Static_assert(offsetof(SweepThingVtable, is_at_work) == 0x2C, "SweepThingVtable layout");
_Static_assert(offsetof(SweepThingVtable, size) == 0x40, "SweepThingVtable layout");

static const SweepThingVtable *sweep_thing_methods(uint32_t thing)
{
    return GUEST(const SweepThingVtable, GUEST(const SweepThing, thing)->vtable);
}
static uint32_t touched_end(const ViewSweepLists *sweep)
{
    return sweep->touched + sweep->touched_count * (uint32_t)sizeof(TouchedRecord);
}
static uint32_t touched_vector(uint32_t sweep_va)
{
    return sweep_va + (uint32_t)offsetof(ViewSweepLists, touched_count);
}

static void view_sweep_try_things(uint32_t sweep_va, uint32_t dt)
{
    const ViewSweep *view = GUEST(const ViewSweep, sweep_va);
    for (uint32_t at = view->paced; at != view->paced + (uint32_t)view->paced_count * (uint32_t)sizeof(uint32_t);
         at += (uint32_t)sizeof(uint32_t)) {
        const PacedThings *row = GUEST(const PacedThings, GUEST_U32(at));
        const uint32_t arguments[3] = { row->things, dt, row->pace };
        guest_thiscall(SWEEP_TRY_ARRAY_VA, sweep_va, 3, arguments);
    }
    const uint32_t arguments[3] = { sweep_va + (uint32_t)offsetof(ViewSweepLists, ring), dt,
                                    GUEST_U32(sweep_va + (uint32_t)offsetof(ViewSweep, pace)) };
    guest_thiscall(SWEEP_TRY_RING_VA, sweep_va, 3, arguments);
}

static bool touched_still(uint32_t sweep_va, uint32_t record_va)
{
    const TouchedRecordBits *record = GUEST(const TouchedRecordBits, record_va);
    const ViewSweep *view = GUEST(const ViewSweep, sweep_va);
    if ((GUEST(const SweepThing, record->thing)->turn & view->turn_mask) == (uint32_t)view->turn)
        return true;                           /* it was tried just now */
    const uint32_t arguments[3] = { sweep_va + (uint32_t)offsetof(ViewSweep, camera_place),
                                    sweep_va + (uint32_t)offsetof(ViewSweep, view_direction),
                                    record->pace };
    return (uint8_t)guest_thiscall(sweep_thing_methods(record->thing)->is_touched, record->thing, 3, arguments) != 0;
}

static void view_sweep_drop_untouched(uint32_t sweep_va)
{
    const ViewSweepLists *sweep = GUEST(const ViewSweepLists, sweep_va);
    for (uint32_t at = sweep->touched; at != touched_end(sweep);) {
        const uint32_t thing = GUEST(const TouchedRecord, at)->thing;
        const uint32_t one[2] = { at, at + (uint32_t)sizeof(TouchedRecord) };
        if (touched_still(sweep_va, at)) {
            at += (uint32_t)sizeof(TouchedRecord);
            continue;
        }
        guest_thiscall(sweep_thing_methods(thing)->changed, thing, 0, NULL);
        guest_thiscall(SWEEP_TOUCHED_ERASE_VA, touched_vector(sweep_va), 2, one);
    }
}

/* at once when its pace is not 0. The byte is handed on in a register that still holds the compare's status
 * word and the high half of what was there before, `residue` (kept). */
static void touched_show(const TouchedRecord *record, uint32_t residue)
{
    const bool at_once = !(record->pace == *GUEST(const float, GAME_FLOAT_0_VA));
    x87_compare(record->pace, *GUEST(const float, GAME_FLOAT_0_VA));
    const uint32_t arguments[3] = { (residue & 0xFFFF0000u) | (x87_status_word() & 0xFF00u) | at_once, 0, 0 };
    guest_thiscall(sweep_thing_methods(record->thing)->show, record->thing, 3, arguments);
}
static bool touched_is_at_work(uint32_t thing)
{
    return (uint8_t)guest_thiscall(sweep_thing_methods(thing)->is_at_work, thing, 0, NULL) != 0;
}
static bool touched_type_is_kept(uint32_t thing)
{
    const uint32_t type = GUEST(const SweepThingOwner, GUEST(const SweepThing, thing)->owner)->type;
    return (GUEST(const SweepTypeRecord, GUEST(const SweepThingType, type)->record)->flags & SWEEP_TYPE_KEPT) != 0;
}
static void touched_stop(uint32_t thing)
{
    GUEST(SweepThing, thing)->flags |= SWEEP_THING_STOP;
    guest_thiscall(sweep_thing_methods(thing)->changed, thing, 0, NULL);
}

/* `slot` is the argument's place: the comparison's one byte, then the size shown so far, are kept there */
static void view_sweep_weigh(uint32_t sweep_va, uint32_t slot)
{
    const ViewSweepLists *sweep = GUEST(const ViewSweepLists, sweep_va);
    const uint32_t arguments[2] = { sweep_va + (uint32_t)offsetof(ViewSweep, camera_place),
                                    sweep_va + (uint32_t)offsetof(ViewSweep, view_direction) };
    for (uint32_t at = sweep->touched; at != touched_end(sweep); at += (uint32_t)sizeof(TouchedRecord)) {
        const uint32_t thing = GUEST(const TouchedRecord, at)->thing;
        guest_thiscall(sweep_thing_methods(thing)->weigh, thing, 2, arguments);
        GUEST(TouchedRecord, at)->weight = (float)guest_pop_st0();
    }
    const uint32_t sort[3] = { slot, 0, sweep->touched_count - 1u };
    *GUEST(uint8_t, slot) = 0;
    guest_thiscall(SWEEP_TOUCHED_SORT_VA, touched_vector(sweep_va), 3, sort);
}

/* returns the first record for which there is no room at all */
static uint32_t view_sweep_show_fitting(uint32_t sweep_va, int32_t *shown)
{
    const ViewSweepLists *sweep = GUEST(const ViewSweepLists, sweep_va);
    uint32_t at = sweep->touched;
    *shown = 0;
    for (; at != touched_end(sweep); at += (uint32_t)sizeof(TouchedRecord)) {
        const TouchedRecord *record = GUEST(const TouchedRecord, at);
        const uint32_t size = guest_thiscall(sweep_thing_methods(record->thing)->size, record->thing, 0, NULL);
        const int32_t with = (int32_t)(size + (uint32_t)*shown);
        const int32_t limit = *GUEST(const int32_t, GUEST(const ViewSweepLimit, sweep_va)->limit);
        if (with <= limit) {
            touched_show(record, (uint32_t)limit);
            *shown = with;
        } else if (*shown >= limit) {
            break;
        } else if (touched_is_at_work(record->thing) && !touched_type_is_kept(record->thing)) {
            touched_stop(record->thing);
        }
    }
    return at;
}

static void view_sweep_stop_rest(const ViewSweepLists *sweep, uint32_t from)
{
    int kept = 0;
    for (uint32_t at = from; at != touched_end(sweep); at += (uint32_t)sizeof(TouchedRecord)) {
        const TouchedRecord *record = GUEST(const TouchedRecord, at);
        if (!touched_is_at_work(record->thing))
            continue;
        if (touched_type_is_kept(record->thing) && kept < SWEEP_KEPT_BEYOND)
            kept++;
        else
            touched_stop(record->thing);
    }
}

static void view_sweep_show_all(const ViewSweepLists *sweep)
{
    uint32_t residue = touched_end(sweep);
    for (uint32_t at = sweep->touched; at != touched_end(sweep); at += (uint32_t)sizeof(TouchedRecord)) {
        touched_show(GUEST(const TouchedRecord, at), residue);
        residue = sweep->touched_count * 3u;   /* on the way to the end's address */
    }
}

static void view_sweep_touch(uint32_t sweep_va, uint32_t dt, uint32_t slot)
{
    const ViewSweepLists *sweep = GUEST(const ViewSweepLists, sweep_va);
    view_sweep_try_things(sweep_va, dt);
    if (sweep->touched_count == 0)
        return;
    view_sweep_drop_untouched(sweep_va);
    if ((int32_t)sweep->touched_count <= *GUEST(const int32_t, GUEST(const ViewSweepLimit, sweep_va)->limit)) {
        view_sweep_show_all(sweep);
        return;
    }
    view_sweep_weigh(sweep_va, slot);
    view_sweep_stop_rest(sweep, view_sweep_show_fitting(sweep_va, GUEST(int32_t, slot)));
}

/* thiscall (dt), ret 4; four saved registers; the caller 0x00065E00 reads no result. The things' methods
 * have no common bound: contact_writes_decline. */
void contact_glue_view_sweep_touch(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 16u;
    view_sweep_touch(g_ecx, dt, entry + 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x0005DD10: after a contact, for each side whose flags ask for it (0x200): when the other side's thing says
 * its own (slot +0x2C, then +0x04) may, hand that to this side's thing (0x0010A0C0, which makes something
 * at the thing's place). Only a physical object (kind 38082939) counts as a side's thing; whether there is one
 * on the receiving side is not tested (kept). */
#define CONTACT_THING_GIVE_VA    0x0010A0C0u     /* thiscall on the receiver: (what the other has) */
#define CONTACT_KIND_PHYSICAL    0x38082939u
enum { CONTACT_WANTS_OTHERS = 0x200 };
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t thing; } ContactOwnerThing;      /* +0x10  () */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t is_kind;            /* +0x1C  (kind) -> al */
    uint8_t  unknown_0x20[0x0C];
    uint32_t has;                /* +0x2C  () */
} ContactThingVtable;
typedef struct { uint32_t unknown_0x00, may; } ContactHadVtable;                       /* +0x04  () -> al */
_Static_assert(offsetof(ContactThingVtable, has) == 0x2C, "ContactThingVtable layout");
_Static_assert(offsetof(ContactEvent, unknown_0x28) == 0x28, "ContactEvent layout");

static uint32_t contact_physical_thing(uint32_t owner)
{
    static const uint32_t kind = CONTACT_KIND_PHYSICAL;
    if (!owner)
        return 0;
    const uint32_t thing = guest_thiscall(GUEST(const ContactOwnerThing, GUEST_U32(owner))->thing, owner, 0, NULL);
    if (!thing || !(uint8_t)guest_thiscall(GUEST(const ContactThingVtable, GUEST_U32(thing))->is_kind, thing, 1, &kind))
        return 0;
    return thing;
}
static void contact_give(uint32_t flags, uint32_t to, uint32_t from)
{
    if (!(flags & CONTACT_WANTS_OTHERS) || !from)
        return;
    const uint32_t had = guest_thiscall(GUEST(const ContactThingVtable, GUEST_U32(from))->has, from, 0, NULL);
    if ((uint8_t)guest_thiscall(GUEST(const ContactHadVtable, GUEST_U32(had))->may, had, 0, NULL))
        guest_thiscall(CONTACT_THING_GIVE_VA, to, 1, &had);
}

static void contact_exchange(const ContactEvent *event)
{
    const uint32_t owner_a = contact_owner_of(event->body[0]), owner_b = contact_owner_of(event->body[1]);
    const uint32_t a = contact_physical_thing(owner_a), b = contact_physical_thing(owner_b);
    contact_give(event->unknown_0x28[0], a, b);
    contact_give(event->unknown_0x28[1], b, a);
}

/* one stack argument (the contact), ret 4; ecx is not used; four saved registers; the callers read no result.
 * What is made has no bound: contact_writes_decline. */
void contact_glue_contact_exchange(void)
{
    const uint32_t entry = g_esp, event = guest_arg(0);
    g_esp = entry - 16u;
    contact_exchange(GUEST(const ContactEvent, event));
    g_esp = entry;
    guest_return(4);
}

/* 0x00133FB0: take a run of contacts out of an array kept in place (contact_array_open_gap's
 * counterpart): the contacts from `last` on move down to `first`, first one first, and the count
 * shrinks. As in the other, two bytes of each contact are not copied. */
typedef struct { int32_t index, gap, moved; } ContactClose;

static ContactClose contact_close_sizes(const ContactArray *array, uint32_t array_va, uint32_t first, uint32_t last)
{
    const int32_t size = (int32_t)sizeof(ContactEvent);
    const uint32_t start = array_va + (uint32_t)offsetof(ContactArray, contact);
    const uint32_t end = start + (uint32_t)array->count * (uint32_t)size;
    return (ContactClose){ (int32_t)(first - start) / size, (int32_t)(last - first) / size, (int32_t)(end - last) / size };
}

static int32_t contact_array_close_gap(ContactArray *array, ContactClose close)
{
    ContactEvent *to = array->contact + close.index;
    for (int32_t i = 0; i < close.moved; i++) {
        const ContactEvent *from = to + i + close.gap;
        memmove(to + i, from, offsetof(ContactEvent, unknown_0x24) + sizeof from->unknown_0x24);
        memmove(to[i].unknown_0x28, from->unknown_0x28, sizeof *from - offsetof(ContactEvent, unknown_0x28));
    }
    array->count -= close.gap;
    return array->count;
}

/* thiscall (first, last); ret 8; eax = the new count, which one caller leaves as its own. With four
 * contacts or more to move, the unrolled loop keeps its two counters in the argument slots: how many
 * contacts it moves, and the turns left, 0 in the end. */
void contact_glue_array_close_gap(void)
{
    ContactArray *array = GUEST(ContactArray, g_ecx);
    const ContactClose close = contact_close_sizes(array, g_ecx, guest_arg(0), guest_arg(1));
    g_eax = (uint32_t)contact_array_close_gap(array, close);
    if (contact_unrolled_count(close.moved) > 0) {
        GUEST_U32(g_esp + 4u) = (uint32_t)contact_unrolled_count(close.moved);
        GUEST_U32(g_esp + 8u) = 0;
    }
    guest_return(8);
}

int contact_writes_array_close_gap(GuestRange *out, int max)
{
    const ContactClose close = contact_close_sizes(GUEST(const ContactArray, g_ecx), g_ecx, guest_arg(0), guest_arg(1));
    const uint32_t size = (uint32_t)sizeof(ContactEvent);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(int32_t));
    n = add_write_range(out, max, n, g_esp + 4u, 2 * sizeof(uint32_t));
    return close.moved > 0 ? add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(ContactArray, contact)
                                             + (uint32_t)close.index * size, (uint32_t)close.moved * size) : n;
}

/* ------------------------------------------------ what is inside a phantom */

/* 0x000C04C0, 0x000C0530: something left or entered a box phantom: tell its listeners (0x000C02F0,
 * 0x000C0290) and keep its list of the things inside. */
#define PHANTOM_TELL_LEFT_VA    0x000C02F0u          /* thiscall (object, was it in the list) */
#define PHANTOM_TELL_ENTERED_VA 0x000C0290u          /* thiscall (object, was it in the list) -> keep it out? */
#define PHANTOM_LIST_DOUBLE_VA  0x000B9FA0u          /* cdecl (vector, element bytes) */
#define PHANTOM_LIST_CAPACITY   0x7FFFFFFFu          /* the top bit marks a block that is not the list's own */
typedef struct { uint32_t block; int32_t count; uint32_t capacity; } InsideList;       /* Collidable *[] */

static uint32_t phantom_inside_list(uint32_t phantom_va) { return phantom_va + (uint32_t)offsetof(BoxPhantom, inside); }

static int32_t inside_list_find(const InsideList *list, uint32_t object)
{
    const uint32_t *entry = GUEST(const uint32_t, list->block);
    for (int32_t i = 0; i < list->count; i++)
        if (entry[i] == object)
            return i;
    return -1;
}

/* The last thing in the list takes the place of the one that left. The listeners are told also when it
 * was not in the list. */
static void box_phantom_object_left(uint32_t phantom_va, uint32_t object)
{
    InsideList *list = GUEST(InsideList, phantom_inside_list(phantom_va));
    const uint32_t count = (uint32_t)list->count;
    const int32_t found = inside_list_find(list, object);
    const uint32_t tell[2] = { object, (count & ~0xFFu) | (found >= 0 ? 1u : 0u) };
    guest_thiscall(PHANTOM_TELL_LEFT_VA, phantom_va, 2, tell);
    if (found >= 0) {
        list->count--;
        GUEST(uint32_t, list->block)[found] = GUEST(const uint32_t, list->block)[list->count];
    }
}

/* `look` asks for the search whether it is in the list already; a listener may keep it out. */
static void box_phantom_object_entered(uint32_t phantom_va, uint32_t object, bool look)
{
    const uint32_t list_va = phantom_inside_list(phantom_va);
    InsideList *list = GUEST(InsideList, list_va);
    const bool was_inside = look && inside_list_find(list, object) >= 0;
    const uint32_t tell[2] = { object, (phantom_va & ~0xFFu) | (was_inside ? 1u : 0u) };
    if (guest_thiscall(PHANTOM_TELL_ENTERED_VA, phantom_va, 2, tell) || was_inside)
        return;
    if ((uint32_t)list->count == (list->capacity & PHANTOM_LIST_CAPACITY)) {
        const uint32_t args[2] = { list_va, (uint32_t)sizeof(uint32_t) };
        guest_thiscall(PHANTOM_LIST_DOUBLE_VA, (uint32_t)list->count, 2, args);
    }
    GUEST(uint32_t, list->block)[list->count] = object;
    list->count++;
}

/* thiscall (object); ret 4; three saved registers. Only the low byte of the second word handed on
 * counts; the other three are left from the list's length. No caller reads a result. */
void contact_glue_box_phantom_object_left(void)
{
    const uint32_t entry = g_esp, object = guest_arg(0);
    g_esp = entry - 0x0Cu;
    box_phantom_object_left(g_ecx, object);
    g_esp = entry;
    guest_return(4);
}

/* thiscall (object, a dword whose low byte counts); ret 8; a local and three saved registers. The
 * upper bytes handed on are the phantom's address, saved where the local is. No result. */
void contact_glue_box_phantom_object_entered(void)
{
    const uint32_t entry = g_esp, object = guest_arg(0);
    const bool look = (uint8_t)guest_arg(1) != 0;
    g_esp = entry - 0x10u;
    box_phantom_object_entered(g_ecx, object, look);
    g_esp = entry;
    guest_return(8);
}

/* 0x000AF620 and 0x000AF690 (slots +0x1C and +0x20 of the vtable 0x002305B8, a box phantom's class of the
 * game's): the same for a phantom that only takes in bodies (kind 1) with the byte at +0x40 clear. To come in,
 * a body must also have the placeholder still in x and y of the vector at +0x20 of its motion that
 * body_touched looks at. */
#define BASE_PHANTOM_ENTERED_VA 0x000C0530u          /* thiscall (object, look): box_phantom_object_entered */
#define BASE_PHANTOM_LEFT_VA    0x000C04C0u          /* thiscall (object): box_phantom_object_left */
#define PHANTOM_UNSET_VA        0x002305E0u          /* 0.0012345f */
enum { COLLIDABLE_IS_BODY = 1 };
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t kind;               /* +0x18 */
    uint32_t unknown_0x1C;
    uint32_t body;               /* +0x20  PhantomGuestBody * */
} PhantomGuest;
typedef struct {
    uint8_t  unknown_0x00[0x3C];
    uint32_t motion;             /* +0x3C  PhantomGuestMotion * */
    uint8_t  field_0x40;         /* +0x40 */
} PhantomGuestBody;
typedef struct { uint8_t unknown_0x00[0x20]; float vector_0x20[4]; } PhantomGuestMotion;
_Static_assert(offsetof(PhantomGuest, body) == 0x20, "PhantomGuest layout");
_Static_assert(offsetof(PhantomGuestBody, field_0x40) == 0x40, "PhantomGuestBody layout");

static const PhantomGuestBody *phantom_guest_body(uint32_t object)
{
    const PhantomGuest *guest = GUEST(const PhantomGuest, object);
    if (guest->kind != COLLIDABLE_IS_BODY)
        return NULL;
    const PhantomGuestBody *body = GUEST(const PhantomGuestBody, guest->body);
    return body->field_0x40 ? NULL : body;
}

static void body_phantom_object_entered(uint32_t phantom_va, uint32_t object)
{
    const PhantomGuestBody *body = phantom_guest_body(object);
    if (!body)
        return;
    const float *vector = GUEST(const PhantomGuestMotion, body->motion)->vector_0x20;
    const float unset = *GUEST(const float, PHANTOM_UNSET_VA);
    if (vector[0] != unset || vector[1] != unset)
        return;
    const uint32_t args[2] = { object, phantom_va & ~0xFFu };     /* the low byte: do not look for it in the list */
    guest_thiscall(BASE_PHANTOM_ENTERED_VA, phantom_va, 2, args);
}

static void body_phantom_object_left(uint32_t phantom_va, uint32_t object)
{
    if (phantom_guest_body(object))
        guest_thiscall(BASE_PHANTOM_LEFT_VA, phantom_va, 1, &object);
}

/* thiscall (object, unused); ret 8; no result; the 16-byte aligned frame is 0x1C bytes and a saved register.
 * The listeners are of many classes: contact_writes_decline. */
void contact_glue_body_phantom_object_entered(void)
{
    const uint32_t entry = g_esp, object = guest_arg(0);
    g_esp = ((entry - 4u) & ~15u) - 0x20u;
    body_phantom_object_entered(g_ecx, object);
    g_esp = entry;
    guest_return(8);
}

/* thiscall (object); ret 4; a jump on to the base's; no result. contact_writes_decline. */
void contact_glue_body_phantom_object_left(void)
{
    body_phantom_object_left(g_ecx, guest_arg(0));
    guest_return(4);
}

/* ------------------------------------------------ telling the simulation's listeners */

/* The simulation keeps lists of listeners for its events: the world has one per kind of event, and a
 * body two of its own. A teller asks them last one first: the count is read once, the block anew for
 * each. A listener that takes itself off the list meanwhile leaves a 0 in its place; those are passed
 * over, and closed up when all have been told. */
typedef struct { uint32_t listener; int32_t count; } ListenerList;                     /* pointers */
typedef struct { uint32_t method[4]; } SimulationListenerVtable;
_Static_assert(sizeof(ListenerList) == 8, "ListenerList layout");

static uint32_t listener_at(const ListenerList *list, int32_t index) { return GUEST(const uint32_t, list->listener)[index]; }

static void listener_tell(uint32_t listener, unsigned method, unsigned nargs, const uint32_t *args)
{
    if (listener)
        guest_thiscall(GUEST(const SimulationListenerVtable, GUEST_U32(listener))->method[method], listener, nargs, args);
}

static void listener_list_close_up(ListenerList *list)
{
    for (int32_t i = list->count - 1; i >= 0; i--) {
        if (listener_at(list, i))
            continue;
        list->count--;
        for (int32_t later = i; later < list->count; later++)
            GUEST(uint32_t, list->listener)[later] = listener_at(list, later + 1);
    }
}

static void listener_list_tell(ListenerList *list, unsigned method, unsigned nargs, const uint32_t *args)
{
    for (int32_t i = list->count - 1; i >= 0; i--)
        listener_tell(listener_at(list, i), method, nargs, args);
    listener_list_close_up(list);
}

/* the simulated world's lists */
typedef struct {
    uint8_t      unknown_0x00[0x48];
    ListenerList body_added;     /* +0x48 */
    uint8_t      unknown_0x50[0x28];
    ListenerList group;          /* +0x78  a group of bodies woke or went to sleep */
    uint8_t      unknown_0x80[4];
    ListenerList step_done;      /* +0x84 */
    uint8_t      unknown_0x8C[4];
    ListenerList collision_done; /* +0x90 */
    uint8_t      unknown_0x98[0x1C];
    ListenerList contact;        /* +0xB4 */
} ListenedWorld;
typedef struct {
    uint8_t      unknown_0x00[0x60];
    ListenerList contact;        /* +0x60 */
    uint8_t      unknown_0x68[8];
    ListenerList group;          /* +0x70 */
} ListenedBody;
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t body; } BodyEvent;                /* +0x10 */
_Static_assert(offsetof(ListenedWorld, body_added) == 0x48, "ListenedWorld layout");
_Static_assert(offsetof(ListenedWorld, group) == 0x78, "ListenedWorld layout");
_Static_assert(offsetof(ListenedWorld, step_done) == 0x84, "ListenedWorld layout");
_Static_assert(offsetof(ListenedWorld, collision_done) == 0x90, "ListenedWorld layout");
_Static_assert(offsetof(ListenedWorld, contact) == 0xB4, "ListenedWorld layout");
_Static_assert(offsetof(ListenedBody, contact) == 0x60, "ListenedBody layout");
_Static_assert(offsetof(ListenedBody, group) == 0x70, "ListenedBody layout");
_Static_assert(offsetof(BodyEvent, body) == 0x10, "BodyEvent layout");

/* 0x000C5890: a body was added to the world. */
static void world_tell_body_added(ListenedWorld *world, uint32_t body)
{
    listener_list_tell(&world->body_added, 3, 1, &body);
}

/* 0x000C5F10: the second half of a step is done (0x000BF040, which ends with this): the listeners at +0x84
 * and then the object the world has at +0xC0, if any, are told. `step`: the step's length and its inverse. */
#define WORLD_LAST_LISTENER_VA 0x000BB700u    /* thiscall () */
static void world_tell_step_done(uint32_t world_va, uint32_t step)
{
    const uint32_t args[2] = { world_va, step };
    listener_list_tell(&GUEST(ListenedWorld, world_va)->step_done, 1, 2, args);
    listener_tell(guest_thiscall(WORLD_LAST_LISTENER_VA, world_va, 0, NULL), 1, 2, args);
}

/* 0x000C5FB0: the same for the first half (0x000BEED0) and the listeners at +0x90. */
static void world_tell_collision_done(uint32_t world_va, uint32_t step)
{
    const uint32_t args[2] = { world_va, step };
    listener_list_tell(&GUEST(ListenedWorld, world_va)->collision_done, 1, 2, args);
}

/* 0x000C5C50: an event of two bodies that touch, for the world's own listeners: it names no body. */
static void world_tell_contact(ListenedWorld *world, uint32_t event_va)
{
    GUEST(BodyEvent, event_va)->body = 0;
    listener_list_tell(&world->contact, 2, 1, &event_va);
}

/* 0x000C3920: the same event for the listeners of one of the two, which it then names. */
static void body_tell_contact(uint32_t body_va, uint32_t event_va)
{
    GUEST(BodyEvent, event_va)->body = body_va;
    listener_list_tell(&GUEST(ListenedBody, body_va)->contact, 2, 1, &event_va);
}

/* 0x000C5D50, 0x000C5E30: a group of bodies woke up, or went to sleep: the world's listeners are told
 * of the group, then each body's of the body, which is read anew for each of them. The two messages are
 * the other way round for a body's listeners. */
static void group_tell(ListenedWorld *world, uint32_t group_va, unsigned world_method, unsigned body_method)
{
    const SleepGroup *group = GUEST(const SleepGroup, group_va);
    listener_list_tell(&world->group, world_method, 1, &group_va);
    for (int32_t i = 0; i < group->body_count; i++) {
        ListenerList *list = &GUEST(ListenedBody, GUEST(const uint32_t, group->bodies)[i])->group;
        for (int32_t k = list->count - 1; k >= 0; k--)
            listener_tell(listener_at(list, k), body_method, 1, &GUEST(const uint32_t, group->bodies)[i]);
        listener_list_close_up(list);
    }
}

static void group_tell_woke(ListenedWorld *world, uint32_t group_va)   { group_tell(world, group_va, 1, 2); }
static void group_tell_asleep(ListenedWorld *world, uint32_t group_va) { group_tell(world, group_va, 2, 1); }

/* All seven: cdecl, two arguments (the world or the body, then what the event is about); plain ret;
 * three saved registers, four for the two about groups; no caller reads a result. */
void contact_glue_world_tell_body_added(void)
{
    const uint32_t entry = g_esp, world = guest_arg(0), body = guest_arg(1);
    g_esp = entry - 0x0Cu;
    world_tell_body_added(GUEST(ListenedWorld, world), body);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_world_tell_step_done(void)
{
    const uint32_t entry = g_esp, world = guest_arg(0), step = guest_arg(1);
    g_esp = entry - 0x0Cu;
    world_tell_step_done(world, step);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_world_tell_collision_done(void)
{
    const uint32_t entry = g_esp, world = guest_arg(0), step = guest_arg(1);
    g_esp = entry - 0x0Cu;
    world_tell_collision_done(world, step);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_world_tell_contact(void)
{
    const uint32_t entry = g_esp, world = guest_arg(0), event = guest_arg(1);
    g_esp = entry - 0x0Cu;
    world_tell_contact(GUEST(ListenedWorld, world), event);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_body_tell_contact(void)
{
    const uint32_t entry = g_esp, body = guest_arg(0), event = guest_arg(1);
    g_esp = entry - 0x0Cu;
    body_tell_contact(body, event);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_group_tell_woke(void)
{
    const uint32_t entry = g_esp, world = guest_arg(0), group = guest_arg(1);
    g_esp = entry - 0x10u;
    group_tell_woke(GUEST(ListenedWorld, world), group);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_group_tell_asleep(void)
{
    const uint32_t entry = g_esp, world = guest_arg(0), group = guest_arg(1);
    g_esp = entry - 0x10u;
    group_tell_asleep(GUEST(ListenedWorld, world), group);
    g_esp = entry;
    guest_return(0);
}

/* More of the world's lists, and the three of a body that concern the body itself. Which event is which
 * follows from the one caller of each teller. */
typedef struct {
    uint8_t      unknown_0x00[0x3C];
    ListenerList action;         /* +0x3C */
    uint8_t      unknown_0x44[4];
    ListenerList body;           /* +0x48  ListenedWorld.body_added */
    uint8_t      unknown_0x50[4];
    ListenerList phantom;        /* +0x54 */
    uint8_t      unknown_0x5C[4];
    ListenerList constraint;     /* +0x60 */
    uint8_t      unknown_0x68[4];
    ListenerList end;            /* +0x6C */
} WorldMemberListeners;
typedef struct {
    uint8_t      unknown_0x00[0x7C];
    ListenerList listeners;      /* +0x7C */
    uint8_t      unknown_0x84[4];
    ListenerList constraints;    /* +0x88 */
    uint8_t      unknown_0x90[4];
    ListenerList actions;        /* +0x94 */
} AttachedBody;
_Static_assert(offsetof(WorldMemberListeners, action) == 0x3C, "WorldMemberListeners layout");
_Static_assert(offsetof(WorldMemberListeners, body) == 0x48, "WorldMemberListeners layout");
_Static_assert(offsetof(WorldMemberListeners, phantom) == 0x54, "WorldMemberListeners layout");
_Static_assert(offsetof(WorldMemberListeners, constraint) == 0x60, "WorldMemberListeners layout");
_Static_assert(offsetof(WorldMemberListeners, end) == 0x6C, "WorldMemberListeners layout");
_Static_assert(offsetof(AttachedBody, constraints) == 0x88, "AttachedBody layout");
_Static_assert(offsetof(AttachedBody, actions) == 0x94, "AttachedBody layout");

/* 0x000C57B0 (from 0x000BD600): an action was added to the world. */
static void world_tell_action_added(WorldMemberListeners *world, uint32_t action)
{
    listener_list_tell(&world->action, 2, 1, &action);
}

/* 0x000C5900 (from 0x000BEA50): a body was taken out of the world. */
static void world_tell_body_removed(WorldMemberListeners *world, uint32_t body)
{
    listener_list_tell(&world->body, 2, 1, &body);
}

/* 0x000C5970 (from 0x000BD700): a phantom was added. */
static void world_tell_phantom_added(WorldMemberListeners *world, uint32_t phantom)
{
    listener_list_tell(&world->phantom, 2, 1, &phantom);
}

/* 0x000C59E0 (from 0x000BD830): a phantom was taken out. */
static void world_tell_phantom_removed(WorldMemberListeners *world, uint32_t phantom)
{
    listener_list_tell(&world->phantom, 1, 1, &phantom);
}

/* 0x000C5A50 (from 0x000BC780): a constraint was added. */
static void world_tell_constraint_added(WorldMemberListeners *world, uint32_t constraint)
{
    listener_list_tell(&world->constraint, 2, 1, &constraint);
}

/* 0x000C5AC0 (from 0x000BC110): a constraint was taken out. */
static void world_tell_constraint_removed(WorldMemberListeners *world, uint32_t constraint)
{
    listener_list_tell(&world->constraint, 3, 1, &constraint);
}

/* 0x000C5CE0 (from 0x000BFA50): the world is about to be destroyed. */
static void world_tell_end(uint32_t world_va)
{
    listener_list_tell(&GUEST(WorldMemberListeners, world_va)->end, 1, 1, &world_va);
}

/* 0x000C5B30, 0x000C5BC0: two bodies got a contact point, or lost one: for the world's own listeners. */
static void world_tell_contact_point(ListenedWorld *world, uint32_t event_va, unsigned method)
{
    GUEST(BodyEvent, event_va)->body = 0;
    listener_list_tell(&world->contact, method, 1, &event_va);
}

static void world_tell_point_added(ListenedWorld *world, uint32_t event_va)   { world_tell_contact_point(world, event_va, 0); }
static void world_tell_point_removed(ListenedWorld *world, uint32_t event_va) { world_tell_contact_point(world, event_va, 1); }

/* 0x000C3840, 0x000C38B0: the same events for the listeners of one of the two bodies. */
static void body_tell_contact_point(uint32_t body_va, uint32_t event_va, unsigned method)
{
    GUEST(BodyEvent, event_va)->body = body_va;
    listener_list_tell(&GUEST(ListenedBody, body_va)->contact, method, 1, &event_va);
}

static void body_tell_point_added(uint32_t body_va, uint32_t event_va)   { body_tell_contact_point(body_va, event_va, 0); }
static void body_tell_point_removed(uint32_t body_va, uint32_t event_va) { body_tell_contact_point(body_va, event_va, 1); }

/* 0x000C3720 (from 0x000BB3F0) and 0x000C37B0 (from 0x000BEA50): a body is about to be destroyed, or was
 * taken out of the world: told to its listeners, then to its constraints and its actions, which listen
 * with the part of them at +0x08. Those two lists are read anew after each, count and all, since what is
 * told may take itself off. */
typedef struct { uint8_t unknown_0x00[8]; uint32_t listener; } AttachedToBody;           /* +0x08  a vtable */
_Static_assert(offsetof(AttachedToBody, listener) == 0x08, "AttachedToBody layout");

static void attached_tell(const ListenerList *list, unsigned method, uint32_t body_va)
{
    for (int32_t i = 0; i < list->count; i++) {
        const uint32_t attached = listener_at(list, i);
        if (attached)
            listener_tell(attached + (uint32_t)offsetof(AttachedToBody, listener), method, 1, &body_va);
    }
}

static void body_tell_own(uint32_t body_va, unsigned method)
{
    const AttachedBody *body = GUEST(const AttachedBody, body_va);
    for (int32_t i = body->listeners.count - 1; i >= 0; i--)
        listener_tell(listener_at(&body->listeners, i), method, 1, &body_va);
    attached_tell(&body->constraints, method, body_va);
    attached_tell(&body->actions, method, body_va);
}

static void body_tell_destroyed(uint32_t body_va) { body_tell_own(body_va, 1); }
static void body_tell_removed(uint32_t body_va)   { body_tell_own(body_va, 2); }

/* All cdecl with a plain ret, and no caller reads a result: two arguments and three saved registers, or
 * one argument and two saved registers. */
void contact_glue_world_tell_action_added(void)
{
    const uint32_t entry = g_esp, world = guest_arg(0), action = guest_arg(1);
    g_esp = entry - 0x0Cu;
    world_tell_action_added(GUEST(WorldMemberListeners, world), action);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_world_tell_body_removed(void)
{
    const uint32_t entry = g_esp, world = guest_arg(0), body = guest_arg(1);
    g_esp = entry - 0x0Cu;
    world_tell_body_removed(GUEST(WorldMemberListeners, world), body);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_world_tell_phantom_added(void)
{
    const uint32_t entry = g_esp, world = guest_arg(0), phantom = guest_arg(1);
    g_esp = entry - 0x0Cu;
    world_tell_phantom_added(GUEST(WorldMemberListeners, world), phantom);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_world_tell_phantom_removed(void)
{
    const uint32_t entry = g_esp, world = guest_arg(0), phantom = guest_arg(1);
    g_esp = entry - 0x0Cu;
    world_tell_phantom_removed(GUEST(WorldMemberListeners, world), phantom);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_world_tell_constraint_added(void)
{
    const uint32_t entry = g_esp, world = guest_arg(0), constraint = guest_arg(1);
    g_esp = entry - 0x0Cu;
    world_tell_constraint_added(GUEST(WorldMemberListeners, world), constraint);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_world_tell_constraint_removed(void)
{
    const uint32_t entry = g_esp, world = guest_arg(0), constraint = guest_arg(1);
    g_esp = entry - 0x0Cu;
    world_tell_constraint_removed(GUEST(WorldMemberListeners, world), constraint);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_world_tell_point_added(void)
{
    const uint32_t entry = g_esp, world = guest_arg(0), event = guest_arg(1);
    g_esp = entry - 0x0Cu;
    world_tell_point_added(GUEST(ListenedWorld, world), event);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_world_tell_point_removed(void)
{
    const uint32_t entry = g_esp, world = guest_arg(0), event = guest_arg(1);
    g_esp = entry - 0x0Cu;
    world_tell_point_removed(GUEST(ListenedWorld, world), event);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_body_tell_point_added(void)
{
    const uint32_t entry = g_esp, body = guest_arg(0), event = guest_arg(1);
    g_esp = entry - 0x0Cu;
    body_tell_point_added(body, event);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_body_tell_point_removed(void)
{
    const uint32_t entry = g_esp, body = guest_arg(0), event = guest_arg(1);
    g_esp = entry - 0x0Cu;
    body_tell_point_removed(body, event);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_world_tell_end(void)
{
    const uint32_t entry = g_esp, world = guest_arg(0);
    g_esp = entry - 8u;
    world_tell_end(world);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_body_tell_destroyed(void)
{
    const uint32_t entry = g_esp, body = guest_arg(0);
    g_esp = entry - 8u;
    body_tell_destroyed(body);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_body_tell_removed(void)
{
    const uint32_t entry = g_esp, body = guest_arg(0);
    g_esp = entry - 8u;
    body_tell_removed(body);
    g_esp = entry;
    guest_return(0);
}

/* ------------------------------------------------ steps of the simulation */

/* 0x001320A0: step the simulation (0x00131F70, not readable yet) by so many seconds. */
#define SIMULATION_VA      0x00286884u        /* holds the address of the object that steps it */
#define SIMULATION_STEP_VA 0x00131F70u        /* thiscall (seconds: float) */

static void simulation_step(uint32_t seconds_bits)
{
    guest_thiscall(SIMULATION_STEP_VA, GUEST_U32(SIMULATION_VA), 1, &seconds_bits);
}

/* one stack argument, handed on by a tail jump whose target pops it: ret 4; the caller reads no result */
void contact_glue_simulation_step(void)
{
    simulation_step(guest_arg(0));
    guest_return(4);
}

/* 0x000C5410: one step of the pairs of bodies close enough to touch: each pair that has a collision
 * agent has it find the contact points, and a pair with any hands them on to the agent's second part.
 * The points go into an array of up to 64 that lives only for this step. */
#define CONTACT_POINTS_CONSTRUCT_VA 0x000C49E0u      /* thiscall (count) */
#define CONTACT_POINTS_DESTROY_VA   0x000C4A80u      /* thiscall () */
#define CONTACT_POINTS_HANDLER_VA   0x001AB988u
#define CONTACT_POINTS_MOST         0x40u
#define PAIR_LINK_OFFSET            0x10u            /* a pair names each body by its part at +0x10 */
extern __thread uint32_t g_fs_base;
typedef struct { uint32_t data; int32_t count; uint32_t capacity, block, block_count; } StepContactPoints;
typedef struct { uint32_t linked[2]; uint32_t agent, unknown_0x0C; } StepBodyPair;    /* +0x08  StepAgent * */
typedef struct { uint8_t unknown_0x00[0x68]; uint32_t pairs; int32_t pair_count; } StepPairs;   /* +0x68, +0x6C */
typedef struct { uint32_t vtable, unknown_0x04, second; } StepAgent;                  /* +0x08 */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t find_points; } StepAgentVtable; /* +0x10  (a, b, step, points **) */
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t take_points; } StepTakerVtable; /* +0x0C  (the same) */
_Static_assert(sizeof(StepContactPoints) == 0x14, "StepContactPoints layout");
_Static_assert(sizeof(StepBodyPair) == 0x10, "StepBodyPair layout");
_Static_assert(offsetof(StepPairs, pair_count) == 0x6C, "StepPairs layout");
_Static_assert(offsetof(StepAgent, second) == 0x08, "StepAgent layout");
_Static_assert(offsetof(StepAgentVtable, find_points) == 0x10, "StepAgentVtable layout");
_Static_assert(offsetof(StepTakerVtable, take_points) == 0x0C, "StepTakerVtable layout");

/* `points_at`: a word that holds the points' address */
static void step_pair_collide(const StepBodyPair *pair, uint32_t step, uint32_t points_at)
{
    GUEST(StepContactPoints, GUEST_U32(points_at))->count = 0;
    const uint32_t args[4] = { pair->linked[0] - PAIR_LINK_OFFSET, pair->linked[1] - PAIR_LINK_OFFSET, step, points_at };
    const uint32_t agent = pair->agent;
    guest_thiscall(GUEST(const StepAgentVtable, GUEST(const StepAgent, agent)->vtable)->find_points, agent, 4, args);
    if (GUEST(const StepContactPoints, GUEST_U32(points_at))->count == 0)
        return;
    const uint32_t taker = GUEST(const StepAgent, pair->agent)->second;
    guest_thiscall(GUEST(const StepTakerVtable, GUEST_U32(taker))->take_points, taker, 4, args);
}

static void step_pairs_collide(const StepPairs *self, uint32_t step, uint32_t points_va, uint32_t points_at)
{
    const uint32_t most = CONTACT_POINTS_MOST;
    guest_thiscall(CONTACT_POINTS_CONSTRUCT_VA, points_va, 1, &most);
    const StepBodyPair *pair = GUEST(const StepBodyPair, self->pairs);
    const int32_t count = self->pair_count;
    GUEST_U32(points_at) = points_va;
    for (int32_t i = 0; i < count; i++)
        if (pair[i].agent)
            step_pair_collide(&pair[i], step, points_at);
    guest_thiscall(CONTACT_POINTS_DESTROY_VA, points_va, 0, NULL);
}

/* thiscall (step); ret 4; no result. The frame lies below a 16-byte boundary: an exception record
 * (state, handler, chain), linked into the thread's chain meanwhile, then the points, the word with
 * their address, and three saved registers. */
void contact_glue_step_pairs_collide(void)
{
    const uint32_t entry = g_esp, step = guest_arg(0), frame = (entry - 4u) & ~0xFu;
    const uint32_t chain = GUEST_U32(g_fs_base);
    GUEST_U32(frame - 0x04u) = 0xFFFFFFFFu;
    GUEST_U32(frame - 0x08u) = CONTACT_POINTS_HANDLER_VA;
    GUEST_U32(frame - 0x0Cu) = chain;
    GUEST_U32(g_fs_base) = frame - 0x0Cu;
    g_esp = frame - 0x50u;
    step_pairs_collide(GUEST(const StepPairs, g_ecx), step, frame - 0x24u, frame - 0x40u);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(4);
}

/* 0x000BB970: take an object out of the list at +0x108 wherever it is, giving up a reference each time;
 * the last one deletes it. The last entry fills the hole and is not looked at itself in this pass (as
 * written: kept). */
typedef struct { uint32_t object; int32_t count; } SharedObjectList;                      /* pointers */
typedef struct { uint8_t unknown_0x00[0x108]; SharedObjectList list; } HoldsObjects108;   /* +0x108 */
typedef struct { uint32_t vtable; uint16_t unknown_0x04, uses; } SharedPhysicsObject;  /* +0x06 */
typedef struct { uint32_t delete_self; } SharedPhysicsObjectVtable;                    /* +0x00  (1: free it) */
_Static_assert(offsetof(HoldsObjects108, list) == 0x108, "HoldsObjects108 layout");
_Static_assert(offsetof(SharedPhysicsObject, uses) == 6, "SharedPhysicsObject layout");

static uint32_t shared_object_at(const SharedObjectList *list, int32_t index) { return GUEST(const uint32_t, list->object)[index]; }

static int32_t shared_object_list_find(const SharedObjectList *list, uint32_t object_va)
{
    for (int32_t i = 0; i < list->count; i++)
        if (shared_object_at(list, i) == object_va)
            return i;
    return -1;
}

static void shared_object_list_drop(SharedObjectList *list, uint32_t object_va)
{
    const uint32_t free_it = 1;
    SharedPhysicsObject *object = GUEST(SharedPhysicsObject, object_va);
    for (int32_t i = 0; i < list->count; i++) {
        if (shared_object_at(list, i) != object_va)
            continue;
        const int32_t at = shared_object_list_find(list, object_va);
        list->count--;
        GUEST(uint32_t, list->object)[at] = shared_object_at(list, list->count);
        if (--object->uses == 0)
            guest_thiscall(GUEST(const SharedPhysicsObjectVtable, object->vtable)->delete_self, object_va, 1, &free_it);
    }
}

/* thiscall (object); ret 4; four saved registers when there is a list to go through; no result */
void contact_glue_shared_object_list_drop(void)
{
    const uint32_t entry = g_esp, object = guest_arg(0);
    g_esp = entry - 0x10u;
    shared_object_list_drop(&GUEST(HoldsObjects108, g_ecx)->list, object);
    g_esp = entry;
    guest_return(4);
}

/* ------------------------------------------------ what leaves a group of bodies */

typedef struct { uint8_t unknown_0x00[0x14]; uint32_t leave; } LeavingAgentVtable;    /* +0x14  () */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t leave; } LeavingTakerVtable;    /* +0x10  () */
_Static_assert(offsetof(LeavingAgentVtable, leave) == 0x14, "LeavingAgentVtable layout");
_Static_assert(offsetof(LeavingTakerVtable, leave) == 0x10, "LeavingTakerVtable layout");

/* 0x000C6470: the second part of a pair's agent hears that the pair is no more: it deletes itself. */
static void pair_taker_leave(uint32_t taker_va)
{
    static const uint32_t k_free_it = 1;
    if (taker_va)
        guest_thiscall(GUEST(const SharedPhysicsObjectVtable, GUEST_U32(taker_va))->delete_self, taker_va, 1, &k_free_it);
}

/* thiscall; plain ret; nothing saved. It stands in the vtables 0x002320A8 and 0x002320E0 at +0x10; no
 * result. */
void contact_glue_pair_taker_leave(void)
{
    pair_taker_leave(g_ecx);
    guest_return(0);
}

/* 0x000C3A90: a group of bodies loses a constraint: out of its list, what it needed of the solver off the
 * group's sums, and a reference, the last of which deletes it. A constraint that is not in the list takes
 * the others down over the word before the block (as written: kept). `needs_va`: room for what it needs. */
static int32_t constraint_place(const SimulationList *list, uint32_t constraint_va)
{
    for (int32_t i = 0; i < list->count; i++)
        if (GUEST(const uint32_t, list->block)[i] == constraint_va)
            return i;
    return -1;
}

static void island_constraint_left(uint32_t island_va, uint32_t constraint_va, uint32_t needs_va)
{
    static const uint32_t k_free_it = 1;
    SimulationIsland *island = GUEST(SimulationIsland, island_va);
    SimulationConstraint *constraint = GUEST(SimulationConstraint, constraint_va);
    const int32_t place = constraint_place(&island->constraints, constraint_va);
    island->constraints.count--;
    for (int32_t i = place; i < island->constraints.count; i++) {
        uint32_t *entry = GUEST(uint32_t, island->constraints.block + (uint32_t)i * (uint32_t)sizeof(uint32_t));
        entry[0] = entry[1];
    }
    guest_thiscall(GUEST(const SimulationConstraintVtable, constraint->vtable)->get_needs, constraint_va, 1, &needs_va);
    const uint32_t args[2] = { constraint_va, needs_va };
    guest_thiscall(GUEST(const SimulationIslandVtable, island->vtable)->needs_drop, island_va, 2, args);
    island->changed = 1;
    constraint->uses--;
    constraint->island = 0;
    if (constraint->uses == 0)
        guest_thiscall(GUEST(const SimulationConstraintVtable, constraint->vtable)->delete_self, constraint_va, 1, &k_free_it);
}

/* thiscall (constraint); ret 4; four words of its own and three saved registers; no result */
void contact_glue_island_constraint_left(void)
{
    const uint32_t entry = g_esp, constraint = guest_arg(0);
    g_esp = entry - 0x1Cu;
    island_constraint_left(g_ecx, constraint, entry - 0x10u);
    g_esp = entry;
    guest_return(4);
}

/* 0x000C3B20: two things are no longer near each other: the group forgets the pair. While the group goes
 * through its pairs in order (the pass keeps what it has read and written so far), the pair is looked for
 * ahead of it, the ones before it being kept. Otherwise it is in the list of pairs that wait of either
 * thing's group, or in the pairs of the group they are in. Pairs are told apart, and the pass ordered, by
 * the numbers of the things. */
typedef struct { uint32_t unknown_0x00, number; } LinkedThing;                       /* +0x04 */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t body; } LinkedOwner;            /* +0x20 */
typedef struct { uint32_t linked[2]; } LinkedPair;
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint8_t  changed;            /* +0x0C  SimulationIsland.changed */
    uint8_t  unknown_0x0D[0x73];
    uint32_t next, end, kept;    /* +0x80  the pass: StepBodyPair *, the last where the next kept one goes */
} IslandPairListener;
_Static_assert(offsetof(LinkedOwner, body) == 0x20, "LinkedOwner layout");
_Static_assert(offsetof(IslandPairListener, changed) + offsetof(SimulationIsland, pair_listener)
               == offsetof(SimulationIsland, changed), "IslandPairListener layout");
_Static_assert(offsetof(IslandPairListener, next) == 0x80, "IslandPairListener layout");

static uint32_t linked_number(uint32_t linked) { return GUEST(const LinkedThing, linked)->number; }

static uint32_t linked_island(uint32_t linked)
{
    const uint32_t owner = linked ? linked - PAIR_LINK_OFFSET : 0;
    return GUEST(const SimulationBody, GUEST(const LinkedOwner, owner)->body)->island;
}

static bool pair_is(const uint32_t *linked, const LinkedPair *pair)
{
    return linked_number(linked[0]) == linked_number(pair->linked[0]) && linked_number(linked[1]) == linked_number(pair->linked[1]);
}

static bool pair_comes_before(const uint32_t *linked, const LinkedPair *pair)
{
    const uint32_t first = linked_number(linked[0]), other = linked_number(pair->linked[0]);
    return first < other || (first == other && linked_number(linked[1]) < linked_number(pair->linked[1]));
}

static void pair_agent_leave(uint32_t agent)
{
    if (!agent)
        return;
    const uint32_t taker = GUEST(const StepAgent, agent)->second;
    guest_thiscall(GUEST(const LeavingAgentVtable, GUEST_U32(agent))->leave, agent, 0, NULL);
    guest_thiscall(GUEST(const LeavingTakerVtable, GUEST_U32(taker))->leave, taker, 0, NULL);
}

static bool island_pass_drop(IslandPairListener *pass, const LinkedPair *pair)
{
    uint32_t at = pass->next;
    while (at < pass->end && pair_comes_before(GUEST(const StepBodyPair, at)->linked, pair))
        at += (uint32_t)sizeof(StepBodyPair);
    if (at == pass->end || !pair_is(GUEST(const StepBodyPair, at)->linked, pair))
        return false;
    while (pass->next < at) {
        *GUEST(StepBodyPair, pass->kept) = *GUEST(const StepBodyPair, pass->next);
        pass->next += (uint32_t)sizeof(StepBodyPair);
        pass->kept += (uint32_t)sizeof(StepBodyPair);
    }
    pair_agent_leave(GUEST(const StepBodyPair, pass->next)->agent);
    pass->next += (uint32_t)sizeof(StepBodyPair);
    return true;
}

static bool island_waiting_drop(SimulationIsland *island, const LinkedPair *pair)
{
    LinkedPair *waiting = GUEST(LinkedPair, island->waiting.block);
    for (int32_t i = 0; i < island->waiting.count; i++) {
        if (!pair_is(waiting[i].linked, pair))
            continue;
        island->waiting.count--;
        waiting[i] = waiting[island->waiting.count];
        return true;
    }
    return false;
}

static void island_pairs_drop(SimulationIsland *island, const LinkedPair *pair)
{
    const StepBodyPair *pairs = GUEST(const StepBodyPair, island->pairs.block);
    int32_t i = 0;
    while (i < island->pairs.count && !pair_is(pairs[i].linked, pair))
        i++;
    if (i >= island->pairs.count)
        return;
    pair_agent_leave(pairs[i].agent);
    island->pairs.count--;
    for (; i < island->pairs.count; i++) {
        StepBodyPair *entry = &GUEST(StepBodyPair, island->pairs.block)[i];
        entry[0] = entry[1];
    }
}

/* `second_slot`: the argument's place, where the original keeps the second thing */
static void island_pair_left(uint32_t listener_va, uint32_t pair_va, uint32_t *second_slot)
{
    IslandPairListener *listener = GUEST(IslandPairListener, listener_va);
    const LinkedPair *pair = GUEST(const LinkedPair, pair_va);
    const uint32_t self = listener_va - (uint32_t)offsetof(SimulationIsland, pair_listener);
    listener->changed = 1;
    if (island_pass_drop(listener, pair)
        || island_waiting_drop(GUEST(SimulationIsland, linked_island(pair->linked[0])), pair))
        return;
    *second_slot = pair->linked[1];
    if (island_waiting_drop(GUEST(SimulationIsland, linked_island(pair->linked[1])), pair))
        return;
    uint32_t island = linked_island(pair->linked[0]);
    if (island == self)
        island = linked_island(pair->linked[1]);
    island_pairs_drop(GUEST(SimulationIsland, island), pair);
}

/* thiscall on the group's listening part (vtable 0x00232070, +0x08), (pair); ret 4; two words of its own
 * and four saved registers; no result */
void contact_glue_island_pair_left(void)
{
    const uint32_t entry = g_esp, pair = guest_arg(0);
    g_esp = entry - 0x18u;
    island_pair_left(g_ecx, pair, GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* 0x000C7870 (from 0x000C6800): two bodies in contact lose one of their contact points: its place is free
 * again (0xFF), the later points move down and the places that named them with them, and the group's sums
 * go down by what a point needs, or the whole contact with its last two (as written: kept). */
#define POINT_PLACE_FREE 0xFFu
#define CONTACT_CHANGED  5u                  /* two of the bits at +0x50 */
typedef struct {
    uint32_t unknown_0x00[6];
    uint16_t unknown_0x18;       /* +0x18 */
    uint16_t unknown_0x1A;
} ContactPointState;
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t island;             /* +0x14  SimulationConstraint.island */
    uint8_t  unknown_0x18[8];
    uint32_t place;              /* +0x20  uint8_t[]: which point each number stands for */
    int32_t  place_count;        /* +0x24 */
    uint8_t  unknown_0x28[0x10];
    int32_t  count_0x38;         /* +0x38  goes down with the points */
    uint8_t  unknown_0x3C[0x14];
    uint32_t flags;              /* +0x50 */
    uint8_t  unknown_0x54[0x3C];
    uint32_t points;             /* +0x90  ContactPointState[] */
    int32_t  point_count;        /* +0x94 */
} ContactConstraint;
_Static_assert(sizeof(ContactPointState) == 0x1C, "ContactPointState layout");
_Static_assert(offsetof(ContactConstraint, place) == 0x20, "ContactConstraint layout");
_Static_assert(offsetof(ContactConstraint, count_0x38) == 0x38, "ContactConstraint layout");
_Static_assert(offsetof(ContactConstraint, flags) == 0x50, "ContactConstraint layout");
_Static_assert(offsetof(ContactConstraint, point_count) == 0x94, "ContactConstraint layout");

static void contact_places_close_up(const ContactConstraint *contact, int32_t gone)
{
    for (int32_t i = contact->place_count - 1; i >= 0; i--) {
        uint8_t *place = &GUEST(uint8_t, contact->place)[i];
        if (*place != POINT_PLACE_FREE && *place > gone)
            --*place;
    }
}

static int32_t contact_point_take_out(ContactConstraint *contact, uint32_t number)
{
    uint8_t *place = &GUEST(uint8_t, contact->place)[number];
    const int32_t gone = *place, last = contact->point_count - 1;
    *place = POINT_PLACE_FREE;
    for (int32_t i = gone; i < last; i++) {
        ContactPointState *point = &GUEST(ContactPointState, contact->points)[i];
        point[0] = point[1];
    }
    GUEST(ContactPointState, contact->points)[gone].unknown_0x18 = 0;
    contact->point_count = last;
    contact->count_0x38--;
    contact_places_close_up(contact, gone);
    return gone;
}

/* `needs_va`: room for what the points need. Returns the place. */
static int32_t contact_point_remove(uint32_t contact_va, uint32_t number, uint32_t needs_va)
{
    static const SolverNeeds k_point = { { 0, 0x30, 4, 1 } }, k_last_two = { { 0, 0x50, 8, 2 } };
    ContactConstraint *contact = GUEST(ContactConstraint, contact_va);
    const bool last_two = contact->point_count == 2;
    const int32_t gone = contact_point_take_out(contact, number);
    *GUEST(SolverNeeds, needs_va) = last_two ? k_last_two : k_point;
    const uint32_t args[2] = { contact_va, needs_va }, island = contact->island;
    guest_thiscall(GUEST(const SimulationIslandVtable, GUEST_U32(island))->needs_drop, island, 2, args);
    contact->flags |= CONTACT_CHANGED;
    return gone;
}

/* thiscall (number: 16 bits); ret 4; four words of its own and three saved registers; the caller reads no
 * result. The point's place is left in the argument's slot. */
void contact_glue_contact_point_remove(void)
{
    const uint32_t entry = g_esp, number = guest_arg(0) & 0xFFFFu;
    const uint32_t gone_va = entry + 4u;
    g_esp = entry - 0x1Cu;
    GUEST_U32(gone_va) = (uint32_t)contact_point_remove(g_ecx, number, entry - 0x10u);
    g_esp = entry;
    guest_return(4);
}

/* 0x000C68F0 (vtable 0x002320E0, +0x0C; called from 0x000C5410 for each pair that touches): the contact
 * between two bodies takes this step's points: position and normal of each into its own record, a normal
 * that is off unit length by more than 0.01 made one again (in the caller's array). Now and then, by the
 * smaller of the two bodies' own numbers of steps, the contact is told to the world's listeners and to
 * those of the bodies. */
#define NORMAL_ERROR_VA            0x00226E38u    /* 0.01f */
#define WORLD_TELL_CONTACT_VA      0x000C5C50u    /* cdecl (world, event *) */
#define BODY_TELL_CONTACT_VA       0x000C3920u    /* cdecl (body, event *) */
typedef struct { uint32_t point; int32_t count; } StepPoints;                         /* StepContactPoint[] */
typedef struct {
    float    position[4], normal[4];         /* +0x00, +0x10 */
    uint16_t number;                         /* +0x20 */
    uint8_t  unknown_0x22[0x0E];
} StepContactPoint;
typedef struct { float position[4], normal[4]; } KeptContactPoint;
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t world;              /* +0x08  ListenedWorld * */
    int32_t  steps_to_telling;   /* +0x0C */
    uint8_t  unknown_0x10[0x20];
    uint32_t place;              /* +0x30  uint8_t[] (ContactConstraint.place, the constraint being at +0x10) */
    uint8_t  unknown_0x34[0x10];
    uint32_t points;             /* +0x44  KeptContactPoint[] */
} BodyContact;
typedef struct { uint32_t contact, thing[2], points, body; } BodyContactEvent;        /* +0x10  BodyEvent.body */
_Static_assert(sizeof(StepContactPoint) == 0x30, "StepContactPoint layout");
_Static_assert(offsetof(BodyContact, steps_to_telling) == 0x0C, "BodyContact layout");
_Static_assert(offsetof(BodyContact, place) == 0x30, "BodyContact layout");
_Static_assert(offsetof(BodyContact, points) == 0x44, "BodyContact layout");

static void step_point_normal_correct(float *normal)
{
    const float xy = normal[1] * normal[1] + normal[0] * normal[0], squared = normal[2] * normal[2] + xy;
    if (!(fabs(x87_sub(squared, 1.0)) > *GUEST(const float, NORMAL_ERROR_VA)))
        return;
    const float r = sse_rsqrtss(squared), k = (0.5f * r) * (3.0f - (squared * r) * r);
    for (int lane = 0; lane < 4; lane++)
        normal[lane] = k * normal[lane];
}

static void body_contact_keep_points(const BodyContact *contact, const StepPoints *points)
{
    StepContactPoint *point = GUEST(StepContactPoint, points->point);
    for (int32_t left = points->count; left > 0; left--, point++) {
        const uint8_t place = GUEST(const uint8_t, contact->place)[point->number];
        KeptContactPoint *kept = &GUEST(KeptContactPoint, contact->points)[place];
        step_point_normal_correct(point->normal);
        memcpy(kept->position, point->position, sizeof kept->position);
        memcpy(kept->normal, point->normal, sizeof kept->normal);
    }
}

static void body_contact_tell(uint32_t contact_va, const uint32_t *thing, uint32_t points_at, uint32_t event_va)
{
    BodyContact *contact = GUEST(BodyContact, contact_va);
    BodyContactEvent *event = GUEST(BodyContactEvent, event_va);
    const uint32_t body[2] = { GUEST(const LinkedOwner, thing[0])->body, GUEST(const LinkedOwner, thing[1])->body };
    const uint16_t wait_a = GUEST(const SimulationBody, body[0])->contact_wait;
    const uint16_t wait_b = GUEST(const SimulationBody, body[1])->contact_wait;
    contact->steps_to_telling = (wait_a < wait_b ? wait_a : wait_b) + 1;
    event->contact = contact_va;
    event->thing[0] = thing[0];
    event->thing[1] = thing[1];
    event->points = points_at;
    guest_thiscall(WORLD_TELL_CONTACT_VA, contact_va, 2, (const uint32_t[]){ contact->world, event_va });
    for (int i = 0; i < 2; i++)
        if (GUEST(const SimulationBody, body[i])->contact_listener_count)
            guest_thiscall(BODY_TELL_CONTACT_VA, 0, 2, (const uint32_t[]){ body[i], event_va });
}

static void body_contact_take_points(uint32_t contact_va, const uint32_t *thing, uint32_t points_at, uint32_t event_va)
{
    BodyContact *contact = GUEST(BodyContact, contact_va);
    body_contact_keep_points(contact, GUEST(const StepPoints, GUEST_U32(points_at)));
    if (--contact->steps_to_telling == 0)
        body_contact_tell(contact_va, thing, points_at, event_va);
}

/* thiscall (the two things, the step, where the points' address is); ret 0x10; no result. The frame lies
 * below a 16-byte boundary, the event in it. */
void contact_glue_body_contact_take_points(void)
{
    const uint32_t entry = g_esp, frame = (entry - 4u) & ~0xFu, points_at = guest_arg(3);
    const uint32_t thing[2] = { guest_arg(0), guest_arg(1) };
    g_esp = frame - 0x40u;
    body_contact_take_points(g_ecx, thing, points_at, frame - 0x20u);
    g_esp = entry;
    guest_return(0x10);
}

/* 0x000C5530 (from 0x000BD950, which finds out whether a group has come apart): which bodies of a group
 * hang together: a pair of places in the group's list for every two that an action, a constraint or a
 * contact joins. Fixed bodies are left out; of an action's bodies the first is paired with each other. */
#define PLACE_PAIRS_RESERVE_VA   0x000B9F30u /* cdecl (list, capacity, element bytes) */
#define PHYSICS_MEMORY_VA        0x00270A80u /* -> the memory manager */
#define ACTION_BODIES_TAG        0x12u
#define ACTION_BODIES_HANDLER_VA 0x001AB9A8u
#define LIST_NOT_OWN             0x80000000u
enum { ACTION_BODIES_INLINE = 10 };
typedef struct { uint32_t place[2]; } BodyPlacePair;
typedef struct { SimulationList bodies; uint32_t room[ACTION_BODIES_INLINE]; } ActionBodies;    /* +0x0C */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t get_bodies; } JoiningActionVtable;        /* +0x18  (list *) */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t release; } PhysicsMemoryVtable;           /* +0x14  (block, bytes, tag) */
_Static_assert(sizeof(ActionBodies) == 0x34, "ActionBodies layout");
_Static_assert(offsetof(JoiningActionVtable, get_bodies) == 0x18, "JoiningActionVtable layout");
_Static_assert(offsetof(PhysicsMemoryVtable, release) == 0x14, "PhysicsMemoryVtable layout");

static void body_places_join(uint32_t pairs_va, uint32_t first_va, uint32_t second_va)
{
    SimulationList *pairs = GUEST(SimulationList, pairs_va);
    const SimulationBody *first = GUEST(const SimulationBody, first_va), *second = GUEST(const SimulationBody, second_va);
    const int32_t count = pairs->count + 1, capacity = (int32_t)(pairs->capacity & ~LIST_NOT_OWN);
    if (first->fixed || second->fixed)
        return;
    if (capacity < count) {
        const int32_t twice = (int32_t)((uint32_t)capacity * 2u);
        const uint32_t args[3] = { pairs_va, (uint32_t)(count < twice ? twice : count), (uint32_t)sizeof(BodyPlacePair) };
        guest_thiscall(PLACE_PAIRS_RESERVE_VA, 0, 3, args);
    }
    BodyPlacePair *pair = &GUEST(BodyPlacePair, pairs->block)[count - 1];
    pairs->count = count;
    pair->place[0] = first->place;
    pair->place[1] = second->place;
}

static void action_bodies_join(uint32_t action, uint32_t pairs_va, uint32_t bodies_va)
{
    SimulationList *bodies = GUEST(SimulationList, bodies_va);
    int32_t first = 0;
    bodies->count = 0;
    guest_thiscall(GUEST(const JoiningActionVtable, GUEST_U32(action))->get_bodies, action, 1, &bodies_va);
    while (first < bodies->count && GUEST(const SimulationBody, GUEST(const uint32_t, bodies->block)[first])->fixed)
        first++;
    for (int32_t i = first + 1; i < bodies->count; i++)
        body_places_join(pairs_va, GUEST(const uint32_t, bodies->block)[first], GUEST(const uint32_t, bodies->block)[i]);
}

static void island_actions_join(const SimulationIsland *island, uint32_t pairs_va, uint32_t work_va)
{
    SimulationList *bodies = &GUEST(ActionBodies, work_va)->bodies;
    bodies->block = work_va + (uint32_t)offsetof(ActionBodies, room);
    bodies->count = 0;
    bodies->capacity = LIST_NOT_OWN | ACTION_BODIES_INLINE;
    for (int32_t i = 0; i < island->actions.count; i++)
        action_bodies_join(GUEST(const uint32_t, island->actions.block)[i], pairs_va, work_va);
    if (bodies->capacity & LIST_NOT_OWN)
        return;
    const uint32_t args[3] = { bodies->block, bodies->capacity * (uint32_t)sizeof(uint32_t), ACTION_BODIES_TAG };
    const uint32_t manager = GUEST_U32(PHYSICS_MEMORY_VA);
    guest_thiscall(GUEST(const PhysicsMemoryVtable, GUEST_U32(manager))->release, manager, 3, args);
}

/* Returns how many contacts it went through. */
static int32_t island_find_joins(const SimulationIsland *island, uint32_t pairs_va, uint32_t work_va)
{
    int32_t contacts = 0;
    GUEST(SimulationList, pairs_va)->count = 0;
    island_actions_join(island, pairs_va, work_va);
    for (int32_t i = 0; i < island->constraints.count; i++) {
        const uint32_t constraint = GUEST(const uint32_t, island->constraints.block)[i];
        const uint32_t *body = GUEST(const SimulationConstraint, constraint)->body;
        body_places_join(pairs_va, body[0], body[1]);
    }
    for (; contacts < island->pairs.count; contacts++) {
        const uint32_t *linked = GUEST(const StepBodyPair, island->pairs.block)[contacts].linked;
        const uint32_t owner[2] = { linked[0] - PAIR_LINK_OFFSET, linked[1] - PAIR_LINK_OFFSET };
        body_places_join(pairs_va, GUEST(const LinkedOwner, owner[0])->body, GUEST(const LinkedOwner, owner[1])->body);
    }
    return contacts;
}

/* thiscall (pairs); ret 4; the caller reads no result. The frame: an exception record, linked into the
 * thread's chain meanwhile, the action's bodies, three words and four saved registers. The argument's slot
 * is the original's counter. */
void contact_glue_island_find_joins(void)
{
    const uint32_t entry = g_esp, pairs = guest_arg(0), chain = GUEST_U32(g_fs_base), counter_va = entry + 4u;
    GUEST_U32(entry - 0x04u) = 0;
    GUEST_U32(entry - 0x08u) = ACTION_BODIES_HANDLER_VA;
    GUEST_U32(entry - 0x0Cu) = chain;
    GUEST_U32(g_fs_base) = entry - 0x0Cu;
    g_esp = entry - 0x58u;
    const int32_t contacts = island_find_joins(GUEST(const SimulationIsland, g_ecx), pairs, entry - 0x40u);
    GUEST_U32(counter_va) = (uint32_t)contacts;
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(4);
}

/* 0x000C2730 (slot +0x1C of the vtables 0x00231D10 and 0x00231D90): give a motion a mass: its method at
 * +0x20 is told the inverse. The original has no test for a mass of 0. */
#define ONE_FLOAT_VA            GAME_FLOAT_1_VA
#define MOTION_SET_INVERSE_MASS 0x000C2750u          /* thiscall (inverse mass): stores it twice */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t set_inverse_mass; } MassMotionVtable;    /* +0x20 */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x28];
    float    inverse_mass;       /* +0x2C */
    uint8_t  unknown_0x30[0xBC];
    float    inverse_mass_copy;  /* +0xEC */
} MassMotion;
_Static_assert(offsetof(MassMotionVtable, set_inverse_mass) == 0x20, "MassMotionVtable layout");
_Static_assert(offsetof(MassMotion, inverse_mass) == 0x2C, "MassMotion layout");
_Static_assert(offsetof(MassMotion, inverse_mass_copy) == 0xEC, "MassMotion layout");

static uint32_t motion_set_mass(uint32_t motion_va, float mass)
{
    const float inverse = (float)x87_div(*GUEST(const float, ONE_FLOAT_VA), mass);
    uint32_t bits;
    memcpy(&bits, &inverse, sizeof bits);
    return guest_thiscall(GUEST(const MassMotionVtable, GUEST_U32(motion_va))->set_inverse_mass, motion_va, 1, &bits);
}

/* thiscall (mass); ret 4; eax is what the method leaves */
void contact_glue_motion_set_mass(void)
{
    g_eax = motion_set_mass(g_ecx, *GUEST(const float, g_esp + 4u));
    guest_return(4);
}

/* -1 for a class with another method than the two known vtables have */
int contact_writes_motion_set_mass(GuestRange *out, int max)
{
    if (GUEST(const MassMotionVtable, GUEST_U32(g_ecx))->set_inverse_mass != MOTION_SET_INVERSE_MASS)
        return -1;
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(MassMotion, inverse_mass), sizeof(float));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(MassMotion, inverse_mass_copy), sizeof(float));
}

/* 0x000BA130: a body's mass: 1 / its motion's inverse mass, and 0 for a body that cannot be moved, whose
 * inverse mass is 0. */
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t motion; } MassBody;                      /* +0x3C  MassMotion * */
_Static_assert(offsetof(MassBody, motion) == 0x3C, "MassBody layout");

static double body_mass(const MassBody *body)
{
    const float inverse = GUEST(const MassMotion, body->motion)->inverse_mass;
    if (inverse == 0.0f)
        return 0.0;
    return x87_div(*GUEST(const float, ONE_FLOAT_VA), inverse);
}

/* thiscall; plain ret; the result in ST0 */
void contact_glue_body_mass(void)
{
    const double mass = body_mass(GUEST(const MassBody, g_ecx));
    guest_return(0);
    guest_return_st0(mass);
}

/* 0x000C0AC0 and 0x000C2770 (slots of the motions' vtables): push a motion: an impulse changes the
 * velocity (+0x40) by impulse x inverse mass, a force is added up (+0xF0) until the next step. All four
 * lanes, single precision. */
typedef struct {
    uint8_t  unknown_0x00[0x2C];
    float    inverse_mass;       /* +0x2C */
    uint8_t  unknown_0x30[0x10];
    float    velocity[4];        /* +0x40 */
    uint8_t  unknown_0x50[0xA0];
    float    force[4];           /* +0xF0 */
} PushedMotion;
_Static_assert(offsetof(PushedMotion, velocity) == 0x40, "PushedMotion layout");
_Static_assert(offsetof(PushedMotion, force) == 0xF0, "PushedMotion layout");

static void motion_apply_impulse(PushedMotion *motion, const float impulse[4])
{
    float velocity[4];
    for (int i = 0; i < 4; i++)
        velocity[i] = motion->velocity[i] + motion->inverse_mass * impulse[i];
    memcpy(motion->velocity, velocity, sizeof velocity);
}

static void motion_add_force(PushedMotion *motion, const float force[4])
{
    float sum[4];
    for (int i = 0; i < 4; i++)
        sum[i] = motion->force[i] + force[i];
    memcpy(motion->force, sum, sizeof sum);
}

/* both: thiscall (vector); ret 4; no static callers, so what is left in eax is kept too: the inverse mass, the
 * vector's address */
void contact_glue_motion_apply_impulse(void)
{
    PushedMotion *motion = GUEST(PushedMotion, g_ecx);
    motion_apply_impulse(motion, GUEST(const float, guest_arg(0)));
    memcpy(&g_eax, &motion->inverse_mass, sizeof g_eax);
    guest_return(4);
}

void contact_glue_motion_add_force(void)
{
    g_eax = guest_arg(0);
    motion_add_force(GUEST(PushedMotion, g_ecx), GUEST(const float, g_eax));
    guest_return(4);
}

int contact_writes_motion_velocity(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PushedMotion, velocity), 4u * (uint32_t)sizeof(float));
}

int contact_writes_motion_force(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PushedMotion, force), 4u * (uint32_t)sizeof(float));
}

/* 0x001329E0 (slot +0x9C of the physics-body vtables): let go of the simulation's entity: take the
 * listener off it, take it out of the world, take back the four values noted on it and give up the
 * reference; the last one deletes it. */
#define ENTITY_LISTENER_REMOVE_VA 0x000BB0F0u        /* thiscall (listener): from the list at +0x60 */
#define ENTITY_SECOND_REMOVE_VA   0x000BB0A0u        /* thiscall (its part at +4): from the list at +0x7C */
#define ENTITY_VALUE_TAKE_VA      0x000C3430u        /* thiscall (out, key) */
#define BODY_LISTENER_PART        4u
typedef struct {
    uint32_t vtable;             /* +0x00  EntityBodyVtable * */
    uint8_t  unknown_0x04[0x1C];
    uint32_t entity;             /* +0x20  SimulatedEntity * */
    uint8_t  unknown_0x24[0x30];
    uint32_t listener;           /* +0x54 */
} EntityBody;
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t set_in_world; } EntityBodyVtable;        /* +0x4C  (yes, 0) */
typedef struct { uint32_t key, value; } EntityValue;
typedef struct {
    SharedPhysicsObject shared;  /* +0x00 */
    uint8_t  unknown_0x08[0x28];
    uint32_t values;             /* +0x30  EntityValue[] */
    int32_t  value_count;        /* +0x34 */
} SimulatedEntity;
_Static_assert(offsetof(EntityBody, entity) == 0x20, "EntityBody layout");
_Static_assert(offsetof(EntityBody, listener) == 0x54, "EntityBody layout");
_Static_assert(offsetof(EntityBodyVtable, set_in_world) == 0x4C, "EntityBodyVtable layout");
_Static_assert(offsetof(SimulatedEntity, values) == 0x30, "SimulatedEntity layout");

static void entity_body_drop_listener(EntityBody *body)
{
    if (!body->listener)
        return;
    guest_thiscall(ENTITY_LISTENER_REMOVE_VA, body->entity, 1, &body->listener);
    const uint32_t part = body->listener ? body->listener + BODY_LISTENER_PART : 0;
    guest_thiscall(ENTITY_SECOND_REMOVE_VA, body->entity, 1, &part);
    body->listener = 0;
}

static void entity_value_drop(uint32_t entity_va, uint32_t key, uint32_t out_va)
{
    const SimulatedEntity *entity = GUEST(const SimulatedEntity, entity_va);
    const EntityValue *value = GUEST(const EntityValue, entity->values);
    const uint32_t args[2] = { out_va, key };
    for (int32_t i = 0; i < entity->value_count; i++)
        if (value[i].key == key) {
            guest_thiscall(ENTITY_VALUE_TAKE_VA, entity_va, 2, args);
            return;
        }
}

/* `out_va`: room for the values taken back, which are not looked at */
static void entity_body_release(uint32_t body_va, uint32_t out_va)
{
    static const uint32_t k_keys[4] = { 1, 4, 2, 3 }, k_no[2] = { 0, 0 }, k_free_it = 1;
    EntityBody *body = GUEST(EntityBody, body_va);
    entity_body_drop_listener(body);
    if (body->entity) {
        guest_thiscall(GUEST(const EntityBodyVtable, body->vtable)->set_in_world, body_va, 2, k_no);
        for (int i = 0; i < 4; i++)
            entity_value_drop(body->entity, k_keys[i], out_va);
        const uint32_t entity_va = body->entity;
        SharedPhysicsObject *entity = GUEST(SharedPhysicsObject, entity_va);
        if (--entity->uses == 0)
            guest_thiscall(GUEST(const SharedPhysicsObjectVtable, entity->vtable)->delete_self, entity_va, 1, &k_free_it);
    }
    body->entity = 0;
}

/* thiscall; plain ret; a local (the value taken back) and three saved registers; no result: what is left
 * in eax is the search's counter or whatever the last call left */
void contact_glue_entity_body_release(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    entity_body_release(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* ================================================ the game's physics bodies
 *
 * A body object of the game (15 classes, base vtable 0x002370A8) wraps one object of the simulation, at
 * +0x04 and again at +0x20 (an entity: something that moves) or +0x24 (a phantom: a volume that only
 * reports what is inside). All classes share one vtable layout. */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t is_keyframed;       /* +0x0C  () -> bool: moved by the game, not by forces */
    uint32_t is_fixed;           /* +0x10  () -> bool */
    uint32_t unknown_0x14;
    uint32_t set_position;       /* +0x18  (three floats *) */
    uint32_t get_position;       /* +0x1C  (three floats *) */
    uint8_t  unknown_0x20[0x14];
    uint32_t orientation;        /* +0x34  () -> four floats */
    uint32_t set_attribute;      /* +0x38  (value, key) */
    uint32_t attribute;          /* +0x3C  (key) */
    uint32_t set_attribute_2;    /* +0x40  (value) */
    uint8_t  unknown_0x44[8];
    uint32_t set_in_world;       /* +0x4C  (yes, 0) */
    uint32_t is_in_world;        /* +0x50  () -> bool */
    uint8_t  unknown_0x54[8];
    uint32_t set_filter;         /* +0x5C  (collision filter word) */
    uint32_t set_filter_group;   /* +0x60  (the word's top 21 bits) */
    uint32_t unknown_0x64;
    uint32_t set_layer;          /* +0x68  (name): the word's low 5 bits */
    uint8_t  unknown_0x6C[0x2C];
    uint32_t make;               /* +0x98  (a, b, classes hit, c, d): entity classes only */
    uint32_t release;            /* +0x9C  (): entity classes only */
} GameBodyVtable;
_Static_assert(offsetof(GameBodyVtable, set_position) == 0x18, "GameBodyVtable layout");
_Static_assert(offsetof(GameBodyVtable, orientation) == 0x34, "GameBodyVtable layout");
_Static_assert(offsetof(GameBodyVtable, set_in_world) == 0x4C, "GameBodyVtable layout");
_Static_assert(offsetof(GameBodyVtable, set_filter) == 0x5C, "GameBodyVtable layout");
_Static_assert(offsetof(GameBodyVtable, set_layer) == 0x68, "GameBodyVtable layout");
_Static_assert(offsetof(GameBodyVtable, make) == 0x98, "GameBodyVtable layout");
_Static_assert(offsetof(GameBodyVtable, release) == 0x9C, "GameBodyVtable layout");
#define GAME_BODY_BASE_VTABLE 0x002370A8u

static const GameBodyVtable *game_body_vtable(uint32_t body) { return GUEST(const GameBodyVtable, GUEST_U32(body)); }

/* give up one reference to an object of the simulation; the last one deletes it */
static void simulation_object_release(uint32_t object_va)
{
    static const uint32_t k_free_it = 1;
    SharedPhysicsObject *object = GUEST(SharedPhysicsObject, object_va);
    if (--object->uses == 0)
        guest_thiscall(GUEST(const SharedPhysicsObjectVtable, object->vtable)->delete_self, object_va, 1, &k_free_it);
}

/* ------------------------------------------------ the physics engine's own objects
 *
 * Memory for them comes from the engine's manager and goes back to it with its size and the number of the
 * kind of thing it was for. Every object counts its users and notes its size (SharedPhysicsObject). The
 * constructors and destructors keep an exception record, linked into the thread's chain meanwhile. */
#define ENGINE_SHAPE_KIND 0x22u
typedef struct {
    uint32_t unknown_0x00;
    uint32_t release_block;      /* +0x04  (block) */
    uint8_t  unknown_0x08[8];
    uint32_t take;               /* +0x10  (bytes, kind) */
    uint32_t release;            /* +0x14  (block, bytes, kind) */
} EngineMemoryVtable;
_Static_assert(offsetof(EngineMemoryVtable, take) == 0x10, "EngineMemoryVtable layout");
_Static_assert(offsetof(EngineMemoryVtable, release) == 0x14, "EngineMemoryVtable layout");
typedef struct { uint32_t vtable; uint16_t bytes, uses; } EngineObjectHead;

static const EngineMemoryVtable *engine_memory(uint32_t manager) { return GUEST(const EngineMemoryVtable, GUEST_U32(manager)); }

static uint32_t engine_memory_take(uint32_t bytes, uint32_t kind)
{
    const uint32_t manager = GUEST_U32(PHYSICS_MEMORY_VA);
    return guest_thiscall(engine_memory(manager)->take, manager, 2, (const uint32_t[]){ bytes, kind });
}

static void engine_memory_release(uint32_t block, uint32_t bytes, uint32_t kind)
{
    const uint32_t manager = GUEST_U32(PHYSICS_MEMORY_VA);
    guest_thiscall(engine_memory(manager)->release, manager, 3, (const uint32_t[]){ block, bytes, kind });
}

/* memory for an object, which starts with its size noted */
static uint32_t engine_object_take(uint32_t bytes, uint32_t kind)
{
    const uint32_t object = engine_memory_take(bytes, kind);
    GUEST(EngineObjectHead, object)->bytes = (uint16_t)bytes;
    return object;
}

/* The exception record at the original's place below `top`; returns the chain as it was. */
static uint32_t glue_engine_unwind_enter(uint32_t top, uint32_t state, uint32_t handler)
{
    const uint32_t chain = GUEST_U32(g_fs_base);
    GUEST_U32(top - 0x04u) = state;
    GUEST_U32(top - 0x08u) = handler;
    GUEST_U32(top - 0x0Cu) = chain;
    GUEST_U32(g_fs_base) = top - 0x0Cu;
    return chain;
}

static void glue_engine_unwind_leave(uint32_t entry, uint32_t chain)
{
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
}

/* 0x000B9010: destroy an object of the class 0x00231098, a table of blocks found by a key: every block goes
 * back to the manager, then the table's own. */
#define BLOCK_TABLE_VTABLE        0x00231098u
#define ENGINE_BASE_VTABLE        0x00230C9Cu
#define BLOCK_TABLE_FIRST_VA      0x000B9660u        /* thiscall on the table () -> place */
#define BLOCK_TABLE_NEXT_VA       0x000B96D0u        /* (place) -> the next one in use */
#define BLOCK_TABLE_IS_INSIDE_VA  0x000B9700u        /* (byte out, place) */
#define BLOCK_TABLE_AT_VA         0x000B9690u        /* (place) -> block */
#define BLOCK_TABLE_DESTROY_VA    0x000B9990u        /* () */
#define BLOCK_TABLE_HANDLER_VA    0x001AAFF3u
typedef struct { uint32_t vtable; uint16_t bytes, uses; uint8_t table[0x0C]; } BlockTableObject;       /* +0x08 */
_Static_assert(offsetof(BlockTableObject, table) == 0x08, "BlockTableObject layout");
_Static_assert(sizeof(BlockTableObject) == 0x14, "BlockTableObject layout");

static bool block_table_is_inside(uint32_t table, uint32_t place, uint32_t answer_va)
{
    guest_thiscall(BLOCK_TABLE_IS_INSIDE_VA, table, 2, (const uint32_t[]){ answer_va, place });
    return *GUEST(const uint8_t, answer_va) != 0;
}

static void block_table_object_destroy(uint32_t self, uint32_t answer_va)
{
    BlockTableObject *object = GUEST(BlockTableObject, self);
    const uint32_t table = self + (uint32_t)offsetof(BlockTableObject, table);
    object->vtable = BLOCK_TABLE_VTABLE;
    uint32_t place = guest_thiscall(BLOCK_TABLE_FIRST_VA, table, 0, NULL);
    while (block_table_is_inside(table, place, answer_va)) {
        const uint32_t block = guest_thiscall(BLOCK_TABLE_AT_VA, table, 1, &place);
        const uint32_t manager = GUEST_U32(PHYSICS_MEMORY_VA);
        guest_thiscall(engine_memory(manager)->release_block, manager, 1, &block);
        place = guest_thiscall(BLOCK_TABLE_NEXT_VA, table, 1, &place);
    }
    guest_thiscall(BLOCK_TABLE_DESTROY_VA, table, 0, NULL);
    object->vtable = ENGINE_BASE_VTABLE;
}

/* thiscall; plain ret; no result; under the record the object, a byte for the answers and three saved
 * registers. Other objects' memory is given back: contact_writes_decline, and so for the others here. */
void contact_glue_block_table_object_destroy(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t chain = glue_engine_unwind_enter(entry, 1, BLOCK_TABLE_HANDLER_VA);
    g_esp = entry - 0x20u;
    block_table_object_destroy(self, entry - 0x11u);
    glue_engine_unwind_leave(entry, chain);
    guest_return(0);
}

/* 0x000B90C0: make an empty one. Its address is in a table of the engine's (0x0024B62C). */
#define BLOCK_TABLE_CONSTRUCT_VA      0x000B8F90u    /* thiscall () -> itself */
#define BLOCK_TABLE_MAKE_HANDLER_VA   0x001AB00Bu
#define BLOCK_TABLE_KIND              0x13u

static uint32_t block_table_object_make(void)
{
    const uint32_t object = engine_object_take((uint32_t)sizeof(BlockTableObject), BLOCK_TABLE_KIND);
    return guest_thiscall(BLOCK_TABLE_CONSTRUCT_VA, object, 0, NULL);
}

/* no arguments; plain ret; eax = the object; under the record one local */
void contact_glue_block_table_object_make(void)
{
    const uint32_t entry = g_esp;
    const uint32_t chain = glue_engine_unwind_enter(entry, 0xFFFFFFFFu, BLOCK_TABLE_MAKE_HANDLER_VA);
    g_esp = entry - 0x10u;
    g_eax = block_table_object_make();
    glue_engine_unwind_leave(entry, chain);
    guest_return(0);
}

/* 0x000B9D40: print into one of the engine's strings. A string is the address of its characters; before
 * them are its length, its room and how many others share it. A shared or very short one is replaced
 * first; while the text does not fit, by a longer one. (The runtime is told half the room, as the original
 * does.) */
#define TEXT_FORMAT_INTO_VA 0x0013AE22u              /* cdecl vsnprintf (to, bytes, format, arguments) */
#define TEXT_KIND           0x11u
enum { TEXT_EXTRA = 0x0D, TEXT_LEAST = 0x33, TEXT_FIRST = 0xFF };
typedef struct { uint32_t length; int32_t room, sharers; } TextHead;
_Static_assert(sizeof(TextHead) == 0x0C, "TextHead layout");

static TextHead *text_head(uint32_t text) { return GUEST(TextHead, text - (uint32_t)sizeof(TextHead)); }

static void text_let_go(uint32_t text)
{
    TextHead *head = text_head(text);
    if (--head->sharers < 0)
        engine_memory_release(text - (uint32_t)sizeof(TextHead), (uint32_t)head->room + TEXT_EXTRA, TEXT_KIND);
}

static uint32_t text_make(uint32_t length, int32_t room)
{
    const uint32_t block = engine_memory_take((uint32_t)room + TEXT_EXTRA, TEXT_KIND);
    *GUEST(TextHead, block) = (TextHead){ .length = length, .room = room, .sharers = 0 };
    return block + (uint32_t)sizeof(TextHead);
}

static void text_print(uint32_t text_at, uint32_t format, uint32_t arguments_va)
{
    if (text_head(GUEST_U32(text_at))->sharers > 0 || text_head(GUEST_U32(text_at))->room + TEXT_EXTRA < TEXT_LEAST) {
        text_let_go(GUEST_U32(text_at));
        GUEST_U32(text_at) = text_make(TEXT_FIRST, TEXT_FIRST);
    }
    for (;;) {
        const uint32_t text = GUEST_U32(text_at);
        const int32_t bytes = text_head(text)->room + TEXT_EXTRA;
        const uint32_t print[4] = { text, (uint32_t)(bytes / 2), format, arguments_va };
        int32_t length = (int32_t)guest_thiscall(TEXT_FORMAT_INTO_VA, 0, 4, print);
        if (length >= 0 && length < bytes) {
            text_head(GUEST_U32(text_at))->length = (uint32_t)length;
            return;
        }
        text_let_go(GUEST_U32(text_at));
        if (length < 0)
            length = bytes * 2 > TEXT_FIRST ? bytes * 2 : TEXT_FIRST;
        GUEST_U32(text_at) = text_make((uint32_t)length, length < TEXT_LEAST ? TEXT_LEAST : length);
    }
}

/* cdecl (string *, format, what to print...); plain ret; four saved registers; its caller (0x0018DCC0)
 * reads no result */
void contact_glue_text_print(void)
{
    const uint32_t entry = g_esp, text_at = guest_arg(0), format = guest_arg(1);
    g_esp = entry - 0x10u;
    text_print(text_at, format, entry + 0x0Cu);
    g_esp = entry;
    guest_return(0);
}

/* 0x000BA160: give a body a turning rate; unless its group is one that is always awake, the group is woken
 * first. The rate goes to the body's motion. */
#define BODY_GROUP_FLAG_VA   0x000BAF50u             /* thiscall (byte out) -> where: the group's byte +0x29 */
#define BODY_WAKE_VA         0x000BAF70u             /* thiscall () */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t shape;              /* +0x0C  shared; may be 0 */
    uint8_t  unknown_0x10[0x2C];
    uint32_t motion;             /* +0x3C  EngineMotionVtable * first */
    uint8_t  unknown_0x40[4];
    uint32_t island;             /* +0x44 */
    uint8_t  unknown_0x48[0x0C];
    uint32_t sleeper;            /* +0x54  decides when the body may sleep; shared; may be 0 */
} EngineBody;
_Static_assert(offsetof(EngineBody, motion) == 0x3C, "EngineBody layout");
_Static_assert(offsetof(EngineBody, island) == 0x44, "EngineBody layout");
_Static_assert(offsetof(EngineBody, sleeper) == 0x54, "EngineBody layout");
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t set_mass;           /* +0x1C  (float) */
    uint8_t  unknown_0x20[0x0C];
    uint32_t set_inertia;        /* +0x2C  (3 x 4 floats *) */
    uint8_t  unknown_0x30[0x0C];
    uint32_t set_centre;         /* +0x3C  (4 floats *) */
    uint8_t  unknown_0x40[0x14];
    uint32_t set_turning;        /* +0x54  (4 floats *) */
} EngineMotionVtable;
_Static_assert(offsetof(EngineMotionVtable, set_inertia) == 0x2C, "EngineMotionVtable layout");
_Static_assert(offsetof(EngineMotionVtable, set_centre) == 0x3C, "EngineMotionVtable layout");
_Static_assert(offsetof(EngineMotionVtable, set_turning) == 0x54, "EngineMotionVtable layout");

static const EngineMotionVtable *engine_motion_vtable(uint32_t motion) { return GUEST(const EngineMotionVtable, GUEST_U32(motion)); }

static void body_set_turning(uint32_t self, uint32_t rate, uint32_t flag_va)
{
    const EngineBody *body = GUEST(const EngineBody, self);
    if (*GUEST(const uint8_t, guest_thiscall(BODY_GROUP_FLAG_VA, self, 1, &flag_va)) == 0 && body->island)
        guest_thiscall(BODY_WAKE_VA, self, 0, NULL);
    const uint32_t motion = body->motion;
    guest_thiscall(engine_motion_vtable(motion)->set_turning, motion, 1, &rate);
}

/* thiscall (4 floats *); ret 4; a byte and one saved register; its caller (0x0018D230) reads no result */
void contact_glue_body_set_turning(void)
{
    const uint32_t entry = g_esp, rate = guest_arg(0);
    g_esp = entry - 8u;
    body_set_turning(g_ecx, rate, entry - 1u);
    g_esp = entry;
    guest_return(4);
}

/* 0x000BA240: choose how a body falls asleep: never (the one shared object for that) or by looking at how
 * far it moves. Nothing changes when it is so already, or for another number. */
enum { SLEEPER_NEVER = 1, SLEEPER_BY_MOVEMENT = 2, MOVEMENT_SLEEPER_BYTES = 0x60 };
#define SLEEPER_KIND              0x26u
#define SLEEPER_NEVER_VA          0x00270B64u
#define MOVEMENT_SLEEPER_VA       0x000C1400u        /* thiscall (body) -> itself */
#define SLEEPER_HANDLER_VA        0x001AB0ABu
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t which; } SleeperVtable;          /* +0x1C  () */
_Static_assert(offsetof(SleeperVtable, which) == 0x1C, "SleeperVtable layout");

static void body_take_sleeper(EngineBody *body, uint32_t sleeper)
{
    if (body->sleeper)
        simulation_object_release(body->sleeper);
    body->sleeper = sleeper;
}

/* `memory_at`: a word that holds the new object's memory meanwhile */
static void body_set_sleeper(uint32_t self, uint32_t which, uint32_t memory_at)
{
    EngineBody *body = GUEST(EngineBody, self);
    const uint32_t now = body->sleeper;
    if (now && guest_thiscall(GUEST(const SleeperVtable, GUEST_U32(now))->which, now, 0, NULL) == which)
        return;
    if (which == SLEEPER_NEVER) {
        GUEST(SharedPhysicsObject, SLEEPER_NEVER_VA)->uses++;
        body_take_sleeper(body, SLEEPER_NEVER_VA);
    } else if (which == SLEEPER_BY_MOVEMENT) {
        const uint32_t memory = engine_object_take(MOVEMENT_SLEEPER_BYTES, SLEEPER_KIND);
        GUEST_U32(memory_at) = memory;
        const uint32_t sleeper = guest_thiscall(MOVEMENT_SLEEPER_VA, memory, 1, &self);
        if (sleeper)
            GUEST(SharedPhysicsObject, sleeper)->uses++;
        body_take_sleeper(body, sleeper);
        simulation_object_release(sleeper);
    }
}

/* thiscall (which); ret 4; no result; two saved registers; the argument's slot is used again */
void contact_glue_body_set_sleeper(void)
{
    const uint32_t entry = g_esp, self = g_ecx, which = guest_arg(0);
    const uint32_t chain = glue_engine_unwind_enter(entry, 0xFFFFFFFFu, SLEEPER_HANDLER_VA);
    g_esp = entry - 0x14u;
    body_set_sleeper(self, which, entry + 4u);
    glue_engine_unwind_leave(entry, chain);
    guest_return(4);
}

/* 0x000BA4F0: make the motion of a body: what holds its place, speed, mass and inertia. For
 * MOTION_BY_INERTIA the inertia decides between the ball and the box: when its three diagonal terms differ
 * by less than a tenth of their sum in all, the ball. All but the keyframed one are given inertia, centre
 * of mass and mass, in that order. */
enum {
    MOTION_BY_INERTIA = 1, MOTION_BALL = 2, MOTION_BALL_0x231570 = 3, MOTION_BOX = 4, MOTION_BOX_0x231D10 = 5,
    MOTION_KEYFRAMED = 6
};
#define MOTION_KIND             0x29u
#define MOTION_HANDLER_VA       0x001AB118u
#define INERTIA_SPREAD_VA       0x002262F8u          /* 0.1f */
typedef struct { uint32_t bytes, construct; } MotionClass;                             /* thiscall (position, turn) */
typedef struct { float term[3][4]; } EngineInertia;

static bool inertia_is_a_ball(const EngineInertia *inertia)
{
    const double a = inertia->term[0][0], b = inertia->term[1][1], c = inertia->term[2][2];
    const float sum = (float)x87_add(x87_add(c, b), a);
    const float b_c = (float)fabs(x87_sub(b, c)), a_c = (float)fabs(x87_sub(a, c));
    const double spread = x87_add(x87_add(fabs(x87_sub(a, b)), a_c), b_c);
    return spread < x87_mul(sum, *GUEST(const float, INERTIA_SPREAD_VA));
}

static MotionClass motion_class_of(uint32_t which, uint32_t inertia)
{
    static const MotionClass k_ball = { 0x100, 0x000BA440 }, k_box = { 0x110, 0x000C2860 };
    switch (which) {
    case MOTION_BY_INERTIA:    return inertia_is_a_ball(GUEST(const EngineInertia, inertia)) ? k_ball : k_box;
    case MOTION_BALL:          return k_ball;
    case MOTION_BALL_0x231570: return (MotionClass){ 0x100, 0x000BA4D0 };
    case MOTION_BOX:           return k_box;
    case MOTION_BOX_0x231D10:  return (MotionClass){ 0x110, 0x000C2380 };
    case MOTION_KEYFRAMED:     return (MotionClass){ 0xD0, 0x000C0CB0 };
    default:                   return (MotionClass){ 0xD0, 0x000C21C0 };
    }
}

typedef struct { uint32_t which, mass, inertia, centre; } MotionArguments;             /* on the stack */

static uint32_t engine_motion_make(MotionArguments *arguments, uint32_t position, uint32_t turn)
{
    const MotionArguments given = *arguments;
    const MotionClass class = motion_class_of(given.which, given.inertia);
    const uint32_t memory = engine_object_take(class.bytes, MOTION_KIND);
    arguments->which = memory;
    const uint32_t motion = guest_thiscall(class.construct, memory, 2, (const uint32_t[]){ position, turn });
    if (given.which != MOTION_KEYFRAMED) {
        guest_thiscall(engine_motion_vtable(motion)->set_inertia, motion, 1, &given.inertia);
        guest_thiscall(engine_motion_vtable(motion)->set_centre, motion, 1, &given.centre);
        guest_thiscall(engine_motion_vtable(motion)->set_mass, motion, 1, &given.mass);
    }
    return motion;
}

/* cdecl (which, mass, inertia, centre) with the turn (a quaternion *) in ecx and the position in edi; plain
 * ret; eax = the motion; under the record two locals and three saved registers. The first argument's slot
 * is used again. */
void contact_glue_engine_motion_make(void)
{
    const uint32_t entry = g_esp, turn = g_ecx, position = g_edi;
    const uint32_t chain = glue_engine_unwind_enter(entry, 0xFFFFFFFFu, MOTION_HANDLER_VA);
    g_esp = entry - 0x20u;
    g_eax = engine_motion_make(GUEST(MotionArguments, entry + 4u), position, turn);
    glue_engine_unwind_leave(entry, chain);
    guest_return(0);
}

/* 0x000BB290: destroy what a rigid body and a phantom have in common (class 0x002315F0): give up the shape
 * and the list of pairs at +0x30, then the base's destructor. */
#define ENGINE_THING_VTABLE     0x002315F0u
#define ENGINE_THING_HANDLER_VA 0x001AB1B3u
#define NAMED_BASE_DESTROY_VA   0x000B6DE0u          /* thiscall () */
#define ENGINE_LIST_KIND        0x12u
#define SIMULATION_PAIR_BYTES   8u
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[8];
    uint32_t shape;              /* +0x0C  shared; may be 0 */
    uint8_t  unknown_0x10[0x20];
    SimulationList pairs;        /* +0x30  8 bytes each */
} EngineThing;
_Static_assert(offsetof(EngineThing, pairs) == 0x30, "EngineThing layout");

static void engine_thing_destroy(uint32_t self)
{
    EngineThing *thing = GUEST(EngineThing, self);
    thing->vtable = ENGINE_THING_VTABLE;
    if (thing->shape)
        simulation_object_release(thing->shape);
    if (!(thing->pairs.capacity & LIST_NOT_OWN))
        engine_memory_release(thing->pairs.block, thing->pairs.capacity * SIMULATION_PAIR_BYTES, ENGINE_LIST_KIND);
    guest_thiscall(NAMED_BASE_DESTROY_VA, self, 0, NULL);
}

/* thiscall; plain ret; no result; under the record the object and one saved register */
void contact_glue_engine_thing_destroy(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t chain = glue_engine_unwind_enter(entry, 1, ENGINE_THING_HANDLER_VA);
    g_esp = entry - 0x14u;
    engine_thing_destroy(self);
    glue_engine_unwind_leave(entry, chain);
    guest_return(0);
}

/* 0x000BBDA0: the deleting destructor of a class whose own one is 0x001A72C0. Returns the object. */
#define SHAPE_PART_DESTROY_VA 0x001A72C0u            /* thiscall () */

static uint32_t shape_part_delete(uint32_t self, uint32_t flags)
{
    guest_thiscall(SHAPE_PART_DESTROY_VA, self, 0, NULL);
    if (flags & 1u)
        engine_memory_release(self, GUEST(const EngineObjectHead, self)->bytes, ENGINE_SHAPE_KIND);
    return self;
}

/* thiscall (flags: a byte); ret 4; one saved register */
void contact_glue_shape_part_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = shape_part_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

/* 0x000BBA40: send a ray, or whatever its description says, through the world; the hits go to the caller's
 * collector. The world is asked with an object of the class 0x00231664 between the two. */
#define WORLD_CAST_VA           0x001439A0u          /* thiscall on that object (tree, ray, filter, 0, collector) */
#define WORLD_CASTER_VTABLE     0x00231664u
#define WORLD_CAST_HANDLER_VA   0x001AB218u
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0x30]; uint32_t zero_0x34; uint8_t unknown_0x38[0x0C]; } WorldCaster;
_Static_assert(offsetof(WorldCaster, zero_0x34) == 0x34, "WorldCaster layout");
_Static_assert(sizeof(WorldCaster) == 0x44, "WorldCaster layout");
typedef struct {
    uint8_t  unknown_0x00[0xC4];
    uint32_t tree;               /* +0xC4  finds things by their boxes */
    uint32_t agents;             /* +0xC8  EngineAgentTable * */
    uint8_t  unknown_0xCC[4];
    uint32_t filter;             /* +0xD0  who collides with whom */
} CastWorld;
_Static_assert(offsetof(CastWorld, filter) == 0xD0, "CastWorld layout");

static uint32_t world_cast(const CastWorld *world, uint32_t ray, uint32_t collector, uint32_t caster_va)
{
    WorldCaster *caster = GUEST(WorldCaster, caster_va);
    caster->vtable = WORLD_CASTER_VTABLE;
    caster->zero_0x34 = 0;
    const uint32_t arguments[5] = { world->tree, ray, world->filter, 0, collector };
    return guest_thiscall(WORLD_CAST_VA, caster_va, 5, arguments);
}

/* thiscall (ray, collector); ret 8; eax is the callee's. The frame lies below a 16-byte boundary: the
 * record, then the object. */
void contact_glue_world_cast(void)
{
    const uint32_t entry = g_esp, ray = guest_arg(0), collector = guest_arg(1), frame = (entry - 4u) & ~0xFu;
    const uint32_t chain = glue_engine_unwind_enter(frame, 0, WORLD_CAST_HANDLER_VA);
    g_esp = frame - 0x50u;
    g_eax = world_cast(GUEST(const CastWorld, g_ecx), ray, collector, frame - 0x50u);
    glue_engine_unwind_leave(entry, chain);
    guest_return(8);
}

/* 0x000BBDD0: tell a new world what to do with a pair of things that meet: an object for each of the three
 * kinds of meeting. The world's table keeps them. */
#define MEETING_KIND_1_VA       0x000C6AE0u          /* thiscall (world) -> itself: vtable 0x002320D8 */
#define MEETING_KIND_2_VA       0x000C6480u          /* the same: vtable 0x002320C8 */
#define MEETING_3_VTABLE        0x0023167Cu
#define MEETING_3_SECOND_VTABLE 0x00231650u
#define MEETING_TABLE_SET_VA    0x00143D50u          /* thiscall on the table (object, kind of meeting) */
#define MEETING_KIND            0x1Du
#define MEETING_3_KIND          0x04u
#define WORLD_MEETINGS_HANDLER_VA 0x001AB246u
enum { MEETING_BYTES = 0x0C };
typedef struct { uint32_t vtable; uint16_t bytes, uses; uint32_t second_vtable, unknown_0x0C; } MeetingObject3;
_Static_assert(sizeof(MeetingObject3) == 0x10, "MeetingObject3 layout");

static uint32_t meeting_object_make(uint32_t construct, uint32_t world, uint32_t memory_at)
{
    const uint32_t memory = engine_object_take(MEETING_BYTES, MEETING_KIND);
    GUEST_U32(memory_at) = memory;
    return guest_thiscall(construct, memory, 1, &world);
}

static uint32_t meeting_object_3_make(void)
{
    const uint32_t made = engine_object_take((uint32_t)sizeof(MeetingObject3), MEETING_3_KIND);
    MeetingObject3 *object = GUEST(MeetingObject3, made);
    object->uses = 1;
    object->vtable = MEETING_3_VTABLE;
    object->second_vtable = MEETING_3_SECOND_VTABLE;
    return made;
}

static void world_set_up_meetings(uint32_t world, uint32_t memory_at)
{
    uint32_t made[3];
    made[0] = meeting_object_make(MEETING_KIND_1_VA, world, memory_at);
    made[1] = meeting_object_make(MEETING_KIND_2_VA, world, memory_at);
    made[2] = meeting_object_3_make();
    const uint32_t table = GUEST(const CastWorld, world)->agents;
    for (uint32_t i = 0; i < 3; i++)
        guest_thiscall(MEETING_TABLE_SET_VA, table, 2, (const uint32_t[]){ made[i], i + 1 });
    for (uint32_t i = 0; i < 3; i++)
        simulation_object_release(made[i]);
}

/* thiscall; plain ret; no result; under the record one local and four saved registers */
void contact_glue_world_set_up_meetings(void)
{
    const uint32_t entry = g_esp, world = g_ecx;
    const uint32_t chain = glue_engine_unwind_enter(entry, 0xFFFFFFFFu, WORLD_MEETINGS_HANDLER_VA);
    g_esp = entry - 0x20u;
    world_set_up_meetings(world, entry - 0x10u);
    glue_engine_unwind_leave(entry, chain);
    guest_return(0);
}

/* 0x000BCEE0 (a slot of the vtable at 0x002316B8): something overlaps the thing this listener belongs to:
 * the pair goes on the list of the other one's group, and that group on the listener's own list, once.
 * Fixed things are in no group. */
#define GROUP_PAIR_NOTE_VA      0x000BCF70u          /* thiscall on the group (pair *) */
#define ENGINE_LIST_GROW_VA     0x000B9FA0u          /* cdecl (list *, bytes of an element) */
typedef struct {
    uint32_t vtable;
    uint32_t thing;              /* +0x04  may be 0 */
    SimulationList groups;       /* +0x08  pointers */
} OverlapListener;
_Static_assert(offsetof(OverlapListener, groups) == 0x08, "OverlapListener layout");

static void engine_list_make_room(uint32_t list_va, uint32_t element_bytes)
{
    const SimulationList *list = GUEST(const SimulationList, list_va);
    if ((uint32_t)list->count == (list->capacity & ~LIST_NOT_OWN))
        guest_thiscall(ENGINE_LIST_GROW_VA, 0, 2, (const uint32_t[]){ list_va, element_bytes });
}

static bool engine_list_has(const SimulationList *list, uint32_t value)
{
    const uint32_t *entry = GUEST(const uint32_t, list->block);
    for (int32_t i = 0; i < list->count; i++)
        if (entry[i] == value)
            return true;
    return false;
}

static void engine_list_append(uint32_t list_va, uint32_t value)
{
    SimulationList *list = GUEST(SimulationList, list_va);
    engine_list_make_room(list_va, (uint32_t)sizeof(uint32_t));
    GUEST(uint32_t, list->block)[list->count] = value;
    list->count++;
}

static void overlap_listener_note(uint32_t self, uint32_t pair_va)
{
    const OverlapListener *listener = GUEST(const OverlapListener, self);
    const uint32_t *pair = GUEST(const uint32_t, pair_va), groups = self + (uint32_t)offsetof(OverlapListener, groups);
    const uint32_t own = listener->thing ? listener->thing + PAIR_LINK_OFFSET : 0;
    const uint32_t other = pair[0] == own ? pair[1] : pair[0];
    const uint32_t owner = other ? other - PAIR_LINK_OFFSET : 0;
    const SimulationBody *body = GUEST(const SimulationBody, GUEST(const LinkedOwner, owner)->body);
    if (body->fixed)
        return;
    const uint32_t group = body->island;
    guest_thiscall(GROUP_PAIR_NOTE_VA, group, 1, &pair_va);
    if (!engine_list_has(&listener->groups, group))
        engine_list_append(groups, group);
}

/* thiscall (pair *); ret 4; two saved registers when it calls; no result */
void contact_glue_overlap_listener_note(void)
{
    const uint32_t entry = g_esp, pair = guest_arg(0);
    g_esp = entry - 8u;
    overlap_listener_note(g_ecx, pair);
    g_esp = entry;
    guest_return(4);
}

/* The world of the engine and one of its groups of bodies, as far as the routines below use them. */
typedef struct {
    uint8_t  unknown_0x000[8];
    SimulationList groups;       /* +0x008  EngineGroup *[] */
    uint8_t  unknown_0x014[0xC4 - 0x14];
    uint32_t tree;               /* +0x0C4  EngineTreeVtable * first */
    uint32_t meetings;           /* +0x0C8 */
    uint32_t filter_user;        /* +0x0CC  word +0x04: the filter's part at +0x0C */
    uint32_t filter;             /* +0x0D0  shared; who collides with whom */
    uint8_t  unknown_0x0D4[0x120 - 0xD4];
    SimulationList phantoms;     /* +0x120 */
    int8_t   unknown_0x12C;      /* 1: constraints are taken out at once, else noted for later */
    uint8_t  unknown_0x12D[3];
    uint32_t next_number;        /* +0x130  for the next thing */
    uint32_t unknown_0x134;
    uint32_t pair_changes;       /* +0x138  EnginePairChanges * */
    uint8_t  unknown_0x13C[8];
    uint32_t filter_part;        /* +0x144  the filter's part at +0x0C again */
    uint8_t  unknown_0x148[0x234 - 0x148];
    uint32_t pairs_expected;     /* +0x234  room for the pairs of one thing coming or going */
    uint32_t phantom_pairs_expected;                                                  /* +0x238 */
} EngineWorld;
_Static_assert(offsetof(EngineWorld, tree) == 0xC4, "EngineWorld layout");
_Static_assert(offsetof(EngineWorld, filter) == 0xD0, "EngineWorld layout");
_Static_assert(offsetof(EngineWorld, unknown_0x12C) == 0x12C, "EngineWorld layout");
_Static_assert(offsetof(EngineWorld, pair_changes) == 0x138, "EngineWorld layout");
_Static_assert(offsetof(EngineWorld, filter_part) == 0x144, "EngineWorld layout");
_Static_assert(offsetof(EngineWorld, phantom_pairs_expected) == 0x238, "EngineWorld layout");

typedef struct {
    uint32_t vtable;             /* +0x00  SimulationIslandVtable * */
    uint32_t unknown_0x04;
    int32_t  largest_need;       /* +0x08  what the group's constraints need of the solver, in bytes */
    int32_t  needs[4];           /* +0x0C  sums; [2] (+0x14) also has what the bodies need */
    uint32_t pair_listener;      /* +0x1C */
    uint32_t world;              /* +0x20 */
    int32_t  place;              /* +0x24  in the world's list; -1: the group of the fixed bodies */
    uint8_t  changed;            /* +0x28 */
    uint8_t  awake;              /* +0x29 */
    uint8_t  unknown_0x2A[6];
    uint8_t  unknown_0x30;
    uint8_t  unknown_0x31[0x0B];
    SimulationList bodies;       /* +0x3C */
    uint8_t  unknown_0x48[4];
    SimulationList actions;      /* +0x4C */
    SimulationList constraints;  /* +0x58 */
    uint8_t  unknown_0x64[4];
    SimulationList pairs;        /* +0x68  StepBodyPair[] */
    SimulationList waiting;      /* +0x74  8 bytes each */
    uint8_t  unknown_0x80[0x18];
    uint32_t filter_user;        /* +0x98  while its pairs change: the world's */
    uint32_t pair_read, pair_read_end;                                                /* +0x9C, +0xA0 */
    uint32_t pair_write;         /* +0xA4 */
} EngineGroup;
_Static_assert(offsetof(EngineGroup, place) == 0x24, "EngineGroup layout");
_Static_assert(offsetof(EngineGroup, unknown_0x30) == 0x30, "EngineGroup layout");
_Static_assert(offsetof(EngineGroup, bodies) == offsetof(SimulationIsland, bodies), "EngineGroup layout");
_Static_assert(offsetof(EngineGroup, actions) == offsetof(SimulationIsland, actions), "EngineGroup layout");
_Static_assert(offsetof(EngineGroup, waiting) == offsetof(SimulationIsland, waiting), "EngineGroup layout");
_Static_assert(offsetof(EngineGroup, filter_user) == 0x98, "EngineGroup layout");
_Static_assert(offsetof(EngineGroup, pair_write) == 0xA4, "EngineGroup layout");
enum { FIXED_GROUP_PLACE = -1 };

/* Arrays that live for one call (StepContactPoints above is their layout). */
#define PAIR_ARRAY_CONSTRUCT_VA 0x000BCA80u          /* thiscall (room): 8 bytes each */
#define PAIR_ARRAY_DESTROY_VA   0x000BCB10u          /* thiscall () */
#define FULL_PAIR_ARRAY_CONSTRUCT_VA 0x000BCCE0u     /* the same for 16 bytes each */
#define FULL_PAIR_ARRAY_DESTROY_VA   0x000BCD70u
#define NUMBER_ARRAY_CONSTRUCT_VA 0x000BCBB0u        /* the same for 4 bytes each */
#define NUMBER_ARRAY_DESTROY_VA   0x000BCC40u
#define PAIRS_SORT_VA           0x00143950u          /* cdecl (pairs, count) */
#define PAIRS_CHANGE_VA         0x001436C0u          /* thiscall (new ones, count, ended ones, count, filter) */

static void pairs_sort(const StepContactPoints *pairs)
{
    guest_thiscall(PAIRS_SORT_VA, 0, 2, (const uint32_t[]){ pairs->data, (uint32_t)pairs->count });
}

/* The part of the filter that is asked about pairs. */
#define FILTER_PAIR_PART  0x08u
#define FILTER_THIRD_PART 0x0Cu
static uint32_t engine_part(uint32_t object, uint32_t part) { return object ? object + part : 0; }

static void world_change_pairs(const EngineWorld *world, uint32_t begun, uint32_t begun_count, uint32_t ended, uint32_t ended_count)
{
    const uint32_t arguments[5] = { begun, begun_count, ended, ended_count, engine_part(world->filter, FILTER_PAIR_PART) };
    guest_thiscall(PAIRS_CHANGE_VA, world->pair_changes, 5, arguments);
}

static void engine_tell(uint32_t routine, uint32_t whom, uint32_t what)
{
    guest_thiscall(routine, 0, 2, (const uint32_t[]){ whom, what });
}

typedef struct {
    uint32_t unknown_0x00;
    uint32_t add;                /* +0x04  (thing's link, box, pairs out) */
    uint32_t unknown_0x08;
    uint32_t remove;             /* +0x0C  (thing's link, pairs out) */
    uint32_t unknown_0x10;
    uint32_t move;               /* +0x14  (links, boxes, count, new pairs out, ended pairs out) */
} EngineTreeVtable;
_Static_assert(offsetof(EngineTreeVtable, move) == 0x14, "EngineTreeVtable layout");
static const EngineTreeVtable *engine_tree_vtable(uint32_t tree) { return GUEST(const EngineTreeVtable, GUEST_U32(tree)); }

/* A phantom: something that only hears what is near it. */
typedef struct {
    uint32_t vtable;
    uint16_t bytes, uses;
    uint32_t world;              /* +0x08  0 outside one */
    uint8_t  unknown_0x0C[0x14];
    uint32_t number;             /* +0x20  its LinkedThing (+0x1C) begins one word earlier */
    uint8_t  unknown_0x24[0x18];
    SimulationList near;         /* +0x3C  pointers */
} EnginePhantom;
_Static_assert(offsetof(EnginePhantom, number) == 0x20, "EnginePhantom layout");
_Static_assert(offsetof(EnginePhantom, near) == 0x3C, "EnginePhantom layout");
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t get_box; } EnginePhantomVtable;  /* +0x18  (box out) */
typedef struct { float low[4], high[4]; } EngineBox;
#define THING_OWNER_OFFSET 0x0Cu                      /* a thing's LinkedOwner; its link follows at PAIR_LINK_OFFSET */

static uint32_t thing_link(uint32_t thing) { return engine_part(thing + THING_OWNER_OFFSET, PAIR_LINK_OFFSET); }

/* 0x000BD700: put a phantom into the world: a number for it, its box into the tree, and what it overlaps
 * already is reported like any new pair. The world counts as a user. Returns the phantom. */
#define PHANTOM_ADDED_TELL_VA   0x000C5970u          /* cdecl (world, phantom) */
#define PHANTOM_REMOVED_TELL_VA 0x000C59E0u
#define PHANTOM_ADD_HANDLER_VA    0x001AB3D8u
#define PHANTOM_REMOVE_HANDLER_VA 0x001AB3F8u

static void world_add_phantom(uint32_t self, uint32_t phantom_va, uint32_t pairs_va, uint32_t box_va)
{
    EngineWorld *world = GUEST(EngineWorld, self);
    EnginePhantom *phantom = GUEST(EnginePhantom, phantom_va);
    const StepContactPoints *pairs = GUEST(const StepContactPoints, pairs_va);
    phantom->world = self;
    guest_thiscall(PAIR_ARRAY_CONSTRUCT_VA, pairs_va, 1, &world->pairs_expected);
    guest_thiscall(GUEST(const EnginePhantomVtable, phantom->vtable)->get_box, phantom_va, 1, &box_va);
    const uint32_t tree = world->tree, add[3] = { thing_link(phantom_va), box_va, pairs_va };
    guest_thiscall(engine_tree_vtable(tree)->add, tree, 3, add);
    phantom->number = world->next_number++;
    if (pairs->count) {
        pairs_sort(pairs);
        world_change_pairs(world, pairs->data, (uint32_t)pairs->count, 0, 0);
    }
    phantom->uses++;
    engine_list_append(self + (uint32_t)offsetof(EngineWorld, phantoms), phantom_va);
    engine_tell(PHANTOM_ADDED_TELL_VA, self, phantom_va);
    guest_thiscall(PAIR_ARRAY_DESTROY_VA, pairs_va, 0, NULL);
}

/* thiscall (phantom); ret 4; eax = the phantom. The frame lies below a 16-byte boundary: the record, the
 * box, the pairs, and three saved registers. */
void contact_glue_world_add_phantom(void)
{
    const uint32_t entry = g_esp, self = g_ecx, phantom = guest_arg(0), frame = (entry - 4u) & ~0xFu;
    const uint32_t chain = glue_engine_unwind_enter(frame, 0xFFFFFFFFu, PHANTOM_ADD_HANDLER_VA);
    g_esp = frame - 0x50u;
    world_add_phantom(self, phantom, frame - 0x44u, frame - 0x30u);
    glue_engine_unwind_leave(entry, chain);
    g_eax = phantom;
    guest_return(4);
}

/* The last one of the list takes the place of the one that leaves. One that is not in the list is taken to
 * be at -1 (kept). */
static void engine_list_drop(SimulationList *list, uint32_t value)
{
    uint32_t *entry = GUEST(uint32_t, list->block);
    int32_t at = 0;
    while (at < list->count && entry[at] != value)
        at++;
    if (at >= list->count)
        at = -1;
    list->count--;
    entry[at] = entry[list->count];
}

/* 0x000BD830: take a phantom out of the world again; everything it overlapped is reported as ended. */
static void world_remove_phantom(uint32_t self, uint32_t phantom_va, uint32_t pairs_va)
{
    EngineWorld *world = GUEST(EngineWorld, self);
    const StepContactPoints *pairs = GUEST(const StepContactPoints, pairs_va);
    guest_thiscall(PAIR_ARRAY_CONSTRUCT_VA, pairs_va, 1, &world->pairs_expected);
    const uint32_t tree = world->tree, remove[2] = { thing_link(phantom_va), pairs_va };
    guest_thiscall(engine_tree_vtable(tree)->remove, tree, 2, remove);
    if (pairs->count) {
        pairs_sort(pairs);
        world_change_pairs(world, 0, 0, pairs->data, (uint32_t)pairs->count);
    }
    engine_tell(PHANTOM_REMOVED_TELL_VA, self, phantom_va);
    GUEST(EnginePhantom, phantom_va)->world = 0;
    simulation_object_release(phantom_va);
    engine_list_drop(&world->phantoms, phantom_va);
    guest_thiscall(PAIR_ARRAY_DESTROY_VA, pairs_va, 0, NULL);
}

/* thiscall (phantom); ret 4; no result; under the record the pairs and three saved registers */
void contact_glue_world_remove_phantom(void)
{
    const uint32_t entry = g_esp, self = g_ecx, phantom = guest_arg(0);
    const uint32_t chain = glue_engine_unwind_enter(entry, 0xFFFFFFFFu, PHANTOM_REMOVE_HANDLER_VA);
    g_esp = entry - 0x2Cu;
    world_remove_phantom(self, phantom, entry - 0x20u);
    glue_engine_unwind_leave(entry, chain);
    guest_return(4);
}

/* 0x000C71B0: give a phantom a new box: the tree says which pairs begin and which end, and they are
 * reported. Things that have left the phantom's own list leave gaps, which are closed. */
#define PHANTOM_MOVE_HANDLER_VA 0x001ABA90u
#define POINTER_GAPS_CLOSE_VA   0x000C6FE0u          /* register eax: the list */

static void glue_pointer_gaps_close(uint32_t list_va)
{
    g_eax = list_va;
    guest_call(POINTER_GAPS_CLOSE_VA, 0, 0, 0, NULL);
}

static void phantom_move_in_world(uint32_t self, uint32_t box, uint32_t begun_va, uint32_t ended_va, uint32_t link_at)
{
    const EnginePhantom *phantom = GUEST(const EnginePhantom, self);
    const StepContactPoints *begun = GUEST(const StepContactPoints, begun_va), *ended = GUEST(const StepContactPoints, ended_va);
    guest_thiscall(PAIR_ARRAY_CONSTRUCT_VA, begun_va, 1, &GUEST(const EngineWorld, phantom->world)->phantom_pairs_expected);
    guest_thiscall(PAIR_ARRAY_CONSTRUCT_VA, ended_va, 1, &GUEST(const EngineWorld, phantom->world)->phantom_pairs_expected);
    GUEST_U32(link_at) = thing_link(self);
    const uint32_t tree = GUEST(const EngineWorld, phantom->world)->tree;
    guest_thiscall(engine_tree_vtable(tree)->move, tree, 5, (const uint32_t[]){ link_at, box, 1, begun_va, ended_va });
    if (begun->count || ended->count) {
        pairs_sort(begun);
        pairs_sort(ended);
        world_change_pairs(GUEST(const EngineWorld, phantom->world), begun->data, (uint32_t)begun->count, ended->data,
                           (uint32_t)ended->count);
        glue_pointer_gaps_close(self + (uint32_t)offsetof(EnginePhantom, near));
    }
    guest_thiscall(PAIR_ARRAY_DESTROY_VA, ended_va, 0, NULL);
    guest_thiscall(PAIR_ARRAY_DESTROY_VA, begun_va, 0, NULL);
}

/* thiscall (box *); ret 4; no result; outside a world nothing happens. Under the record the two arrays, the
 * word with the link, and one saved register. */
void contact_glue_phantom_move(void)
{
    const uint32_t entry = g_esp, self = g_ecx, box = guest_arg(0);
    const uint32_t chain = glue_engine_unwind_enter(entry, 0xFFFFFFFFu, PHANTOM_MOVE_HANDLER_VA);
    g_esp = entry - 0x3Cu;
    if (GUEST(const EnginePhantom, self)->world)
        phantom_move_in_world(self, box, entry - 0x20u, entry - 0x34u, entry - 0x38u);
    glue_engine_unwind_leave(entry, chain);
    guest_return(4);
}

/* 0x000BF900: give the world the object that says who collides with whom; without one, a new one that lets
 * everything collide (class 0x00231698). When asked, all things already there are looked at again. */
#define FILTER_CONSTRUCT_VA     0x000BBD20u          /* thiscall () -> itself */
#define WORLD_LOOK_AGAIN_VA     0x000BE960u          /* thiscall () */
enum { OPEN_FILTER_BYTES = 0x18 };
typedef struct { uint32_t unknown_0x00, filter_part; } EngineFilterUser;              /* +0x04 */

static void world_set_filter(uint32_t self, uint32_t filter, uint8_t look_again)
{
    EngineWorld *world = GUEST(EngineWorld, self);
    if (filter)
        GUEST(SharedPhysicsObject, filter)->uses++;
    else
        filter = guest_thiscall(FILTER_CONSTRUCT_VA, engine_object_take(OPEN_FILTER_BYTES, ENGINE_SHAPE_KIND), 0, NULL);
    simulation_object_release(world->filter);
    world->filter = filter;
    GUEST(EngineFilterUser, world->filter_user)->filter_part = engine_part(filter, FILTER_THIRD_PART);
    world->filter_part = engine_part(world->filter, FILTER_THIRD_PART);
    if (look_again)
        guest_thiscall(WORLD_LOOK_AGAIN_VA, self, 0, NULL);
}

/* thiscall (filter or 0, look again?: a byte); ret 8; two saved registers; no result */
void contact_glue_world_set_filter(void)
{
    const uint32_t entry = g_esp, filter = guest_arg(0);
    const uint8_t look_again = (uint8_t)guest_arg(1);
    g_esp = entry - 8u;
    world_set_filter(g_ecx, filter, look_again);
    g_esp = entry;
    guest_return(8);
}

/* ---- groups that join and come apart ---- */

/* room for `count` elements; a list that has to grow at least doubles */
static void engine_list_need(uint32_t list_va, int32_t count, uint32_t element_bytes)
{
    const int32_t room = (int32_t)(GUEST(const SimulationList, list_va)->capacity & ~LIST_NOT_OWN);
    if (room >= count)
        return;
    const int32_t twice = (int32_t)((uint32_t)room * 2u);
    const uint32_t arguments[3] = { list_va, (uint32_t)(count < twice ? twice : count), element_bytes };
    guest_thiscall(PLACE_PAIRS_RESERVE_VA, 0, 3, arguments);
}

/* the list with room for the other's elements too, its count raised already; returns the count before */
static int32_t engine_list_extend(uint32_t list_va, const SimulationList *by, uint32_t element_bytes)
{
    SimulationList *list = GUEST(SimulationList, list_va);
    const int32_t before = list->count, after = by->count + before;
    engine_list_need(list_va, after, element_bytes);
    list->count = after;
    return before;
}

#define GROUP_WAKE_VA         0x000BC2F0u            /* thiscall on the world (group) */
#define GROUP_PAIRS_MERGE_VA  0x000BDF70u            /* cdecl (list of the one that goes), register esi: the other's */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t island; } EngineAction;         /* +0x10 */

/* the pairs of both groups in one sorted list */
static void glue_group_pairs_merge(uint32_t into_list, uint32_t from_list)
{
    const uint32_t esi = g_esi;
    g_esi = into_list;
    guest_call(GROUP_PAIRS_MERGE_VA, 0, 0, 1, &from_list);
    g_esi = esi;
}

static void group_take_bodies(uint32_t into_va, const EngineGroup *from)
{
    EngineGroup *into = GUEST(EngineGroup, into_va);
    int32_t place = engine_list_extend(into_va + (uint32_t)offsetof(EngineGroup, bodies), &from->bodies, (uint32_t)sizeof(uint32_t));
    for (int32_t i = 0; i < from->bodies.count; i++, place++) {
        const uint32_t body = GUEST(const uint32_t, from->bodies.block)[i];
        GUEST(uint32_t, into->bodies.block)[place] = body;
        GUEST(SimulationBody, body)->island = into_va;
        GUEST(SimulationBody, body)->place = (uint32_t)place;
    }
}

/* `count_at`: a word where the original keeps the count before, for each of the three lists */
static void group_take_the_rest(uint32_t into_va, const EngineGroup *from, uint32_t count_at)
{
    EngineGroup *into = GUEST(EngineGroup, into_va);
    int32_t at = engine_list_extend(into_va + (uint32_t)offsetof(EngineGroup, actions), &from->actions, (uint32_t)sizeof(uint32_t));
    GUEST_U32(count_at) = (uint32_t)at;
    for (int32_t i = 0; i < from->actions.count; i++) {
        const uint32_t action = GUEST(const uint32_t, from->actions.block)[i];
        GUEST(uint32_t, into->actions.block)[at++] = action;
        GUEST(EngineAction, action)->island = into_va;
    }
    at = engine_list_extend(into_va + (uint32_t)offsetof(EngineGroup, constraints), &from->constraints, (uint32_t)sizeof(uint32_t));
    GUEST_U32(count_at) = (uint32_t)at;
    for (int32_t i = 0; i < from->constraints.count; i++) {
        const uint32_t constraint = GUEST(const uint32_t, from->constraints.block)[i];
        GUEST(uint32_t, into->constraints.block)[at++] = constraint;
        GUEST(SimulationConstraint, constraint)->island = into_va;
    }
    into->largest_need = into->largest_need > from->largest_need ? into->largest_need : from->largest_need;
    for (int i = 0; i < 4; i++)
        into->needs[i] = (int32_t)((uint32_t)into->needs[i] + (uint32_t)from->needs[i]);
    at = engine_list_extend(into_va + (uint32_t)offsetof(EngineGroup, waiting), &from->waiting, (uint32_t)sizeof(BodyPlacePair));
    GUEST_U32(count_at) = (uint32_t)at;
    for (int32_t i = 0; i < from->waiting.count; i++)
        GUEST(BodyPlacePair, into->waiting.block)[at++] = GUEST(const BodyPlacePair, from->waiting.block)[i];
}

/* the last group takes the place of the one that goes, which is deleted */
static void world_drop_group(EngineWorld *world, int32_t place, uint32_t group_va)
{
    static const uint32_t k_free_it = 1;
    uint32_t *group = GUEST(uint32_t, world->groups.block);
    group[place] = group[world->groups.count - 1];
    GUEST(EngineGroup, group[place])->place = place;
    world->groups.count--;
    guest_thiscall(GUEST(const SimulationIslandVtable, GUEST_U32(group_va))->delete_self, group_va, 1, &k_free_it);
}

/* 0x000BE260: join two groups of bodies: everything of the second goes into the first, and the second is
 * deleted. Both are woken first. Returns the first. */
static uint32_t world_join_groups(uint32_t self, uint32_t into_va, uint32_t from_va, uint32_t count_at)
{
    const uint32_t pairs = (uint32_t)offsetof(EngineGroup, pairs);
    EngineGroup *into = GUEST(EngineGroup, into_va);
    const EngineGroup *from = GUEST(const EngineGroup, from_va);
    if (into_va == from_va)
        return into_va;
    if (!into->awake)
        guest_thiscall(GROUP_WAKE_VA, self, 1, &into_va);
    if (!from->awake)
        guest_thiscall(GROUP_WAKE_VA, self, 1, &from_va);
    glue_group_pairs_merge(into_va + pairs, from_va + pairs);
    group_take_bodies(into_va, from);
    group_take_the_rest(into_va, from, count_at);
    into->changed = into->changed || from->changed;
    world_drop_group(GUEST(EngineWorld, self), from->place, from_va);
    return into_va;
}

/* thiscall (group that stays, group that goes); ret 8; eax = the first; one local and four saved registers.
 * The first argument's slot is used again. */
void contact_glue_world_join_groups(void)
{
    const uint32_t entry = g_esp, into = guest_arg(0), from = guest_arg(1);
    g_esp = entry - 0x14u;
    g_eax = world_join_groups(g_ecx, into, from, entry + 4u);
    g_esp = entry;
    guest_return(8);
}

/* 0x000BD950: groups that have lost something may have come apart: find the bodies that still hang together
 * and make a new group for every set but the first, with its share of the actions, constraints and pairs.
 * A group without bodies is deleted. */
#define JOINS_FIND_VA         0x000C5530u            /* thiscall on the group (pairs of places out) */
#define JOINED_SETS_POINT_VA  0x0001E3A0u            /* thiscall (numbers, sizes): the two words */
#define JOINED_SETS_FIND_VA   0x00180B70u            /* thiscall (pairs, how many bodies) */
#define JOINED_SETS_LIST_VA   0x00180D00u            /* thiscall (list of sets out) */
#define JOINED_SETS_FREE_VA   0x00180C70u            /* thiscall on that list () */
#define JOINED_SETS_END_VA    0x00029B30u            /* does nothing */
#define GROUP_CONSTRUCT_VA    0x000C4B20u            /* thiscall (world) -> itself */
#define GROUPS_SPLIT_HANDLER_VA 0x001AB457u
#define GROUP_KIND            0x2Du
#define ACTION_JOINS_MOST     4                       /* pairs an action is expected to give */
enum { GROUP_BYTES = 0xA8 };
typedef struct { uint32_t place; int32_t count, room; } JoinedSet;                    /* places in the group's list */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t solver_bytes; } MotionNeedsVtable;                /* +0x14  () */
typedef struct {                 /* the original's locals */
    uint8_t  unknown_0x00[0x1C];
    uint32_t memory;             /* +0x1C */
    SimulationList sets;         /* +0x20  JoinedSet[] */
    uint8_t  unknown_0x2C[8];
    uint32_t numbers_at, sizes_at, unknown_0x3C;     /* +0x34 */
    StepContactPoints joins;     /* +0x40 */
    SolverNeeds needs;           /* +0x54 */
    StepContactPoints numbers;   /* +0x64  for each body its set; -n for the first body of a set of n */
    StepContactPoints sizes;     /* +0x78 */
    ActionBodies action;         /* +0x8C */
} GroupSplitFrame;
_Static_assert(offsetof(GroupSplitFrame, sets) == 0x20, "GroupSplitFrame layout");
_Static_assert(offsetof(GroupSplitFrame, numbers_at) == 0x34, "GroupSplitFrame layout");
_Static_assert(offsetof(GroupSplitFrame, joins) == 0x40, "GroupSplitFrame layout");
_Static_assert(offsetof(GroupSplitFrame, numbers) == 0x64, "GroupSplitFrame layout");
_Static_assert(offsetof(GroupSplitFrame, action) == 0x8C, "GroupSplitFrame layout");
#define SPLIT_LOCAL(frame_va, member) ((frame_va) + (uint32_t)offsetof(GroupSplitFrame, member))

static bool group_is_fixed(uint32_t group_va) { return GUEST(const EngineGroup, group_va)->place == FIXED_GROUP_PLACE; }

static uint32_t split_group_make(uint32_t world_va, uint8_t kind_0x30, uint32_t frame_va)
{
    const EngineWorld *world = GUEST(const EngineWorld, world_va);
    const uint32_t memory = engine_object_take(GROUP_BYTES, GROUP_KIND);
    GUEST_U32(SPLIT_LOCAL(frame_va, memory)) = memory;
    const uint32_t made = guest_thiscall(GROUP_CONSTRUCT_VA, memory, 1, &world_va);
    engine_list_append(world_va + (uint32_t)offsetof(EngineWorld, groups), made);
    GUEST(EngineGroup, made)->place = world->groups.count - 1;
    GUEST(EngineGroup, made)->unknown_0x30 = kind_0x30;
    return made;
}

/* the bodies of one set, given to a new group; the old group's list still has them */
static void split_group_fill(uint32_t made_va, EngineGroup *old, const JoinedSet *set)
{
    EngineGroup *made = GUEST(EngineGroup, made_va);
    const uint32_t list = made_va + (uint32_t)offsetof(EngineGroup, bodies);
    if ((int32_t)(made->bodies.capacity & ~LIST_NOT_OWN) < set->count)
        guest_thiscall(PLACE_PAIRS_RESERVE_VA, 0, 3, (const uint32_t[]){ list, (uint32_t)set->count, (uint32_t)sizeof(uint32_t) });
    engine_list_need(list, set->count, (uint32_t)sizeof(uint32_t));
    made->bodies.count = set->count;
    for (int32_t i = 0; i < set->count; i++) {
        const uint32_t body = GUEST(const uint32_t, old->bodies.block)[GUEST(const uint32_t, set->place)[i]];
        const uint32_t motion = GUEST(const EngineBody, body)->motion;
        GUEST(SimulationBody, body)->island = made_va;
        GUEST(SimulationBody, body)->place = (uint32_t)i;
        const uint32_t bytes = guest_thiscall(GUEST(const MotionNeedsVtable, GUEST_U32(motion))->solver_bytes, motion, 0, NULL);
        old->needs[2] = (int32_t)((uint32_t)old->needs[2] - bytes);
        made->needs[2] = (int32_t)((uint32_t)made->needs[2] + bytes);
        GUEST(uint32_t, made->bodies.block)[i] = body;
    }
}

/* bodies that have a new group leave the old one's list */
static void split_group_keep_bodies(uint32_t group_va)
{
    SimulationList *bodies = &GUEST(EngineGroup, group_va)->bodies;
    uint32_t *entry = GUEST(uint32_t, bodies->block);
    for (int32_t i = 0; i < bodies->count;) {
        SimulationBody *body = GUEST(SimulationBody, entry[i]);
        if (body->island == group_va)
            body->place = (uint32_t)i++;
        else
            entry[i] = entry[--bodies->count];
    }
}

/* An action belongs to the group of the first of its bodies that is not fixed. */
static uint32_t split_action_group(uint32_t action, uint32_t frame_va)
{
    ActionBodies *list = GUEST(ActionBodies, SPLIT_LOCAL(frame_va, action));
    const uint32_t list_va = SPLIT_LOCAL(frame_va, action);
    list->bodies.block = list_va + (uint32_t)offsetof(ActionBodies, room);
    list->bodies.count = 0;
    list->bodies.capacity = LIST_NOT_OWN | 0x10u;
    guest_thiscall(GUEST(const JoiningActionVtable, GUEST_U32(action))->get_bodies, action, 1, &list_va);
    uint32_t group = 0;
    for (int32_t i = 0; i < list->bodies.count; i++) {
        group = GUEST(const SimulationBody, GUEST(const uint32_t, list->bodies.block)[i])->island;
        if (!group_is_fixed(group))
            break;
    }
    return group;
}

static void split_group_share_actions(uint32_t group_va, uint32_t frame_va)
{
    SimulationList *actions = &GUEST(EngineGroup, group_va)->actions;
    const SimulationList *bodies = &GUEST(const ActionBodies, SPLIT_LOCAL(frame_va, action))->bodies;
    for (int32_t i = actions->count - 1; i >= 0; i--) {
        const uint32_t owner = split_action_group(GUEST(const uint32_t, actions->block)[i], frame_va);
        const uint32_t action = GUEST(const uint32_t, actions->block)[i];
        GUEST(EngineAction, action)->island = owner;
        if (owner != group_va) {
            engine_list_append(owner + (uint32_t)offsetof(EngineGroup, actions), action);
            actions->count--;
            GUEST(uint32_t, actions->block)[i] = GUEST(const uint32_t, actions->block)[actions->count];
        }
        if (!(bodies->capacity & LIST_NOT_OWN))
            engine_memory_release(bodies->block, bodies->capacity * (uint32_t)sizeof(uint32_t), ACTION_BODIES_TAG);
    }
}

/* the needs of a constraint that moves are taken from the one group's sums and added to the other's */
static void split_group_share_constraints(uint32_t group_va, uint32_t needs_va)
{
    SimulationList *constraints = &GUEST(EngineGroup, group_va)->constraints;
    for (int32_t i = constraints->count - 1; i >= 0; i--) {
        const uint32_t moved = GUEST(const uint32_t, constraints->block)[i];
        SimulationConstraint *constraint = GUEST(SimulationConstraint, moved);
        uint32_t owner = GUEST(const SimulationBody, constraint->body[0])->island;
        if (group_is_fixed(owner))
            owner = GUEST(const SimulationBody, constraint->body[1])->island;
        if (owner == group_va)
            continue;
        constraints->count--;
        GUEST(uint32_t, constraints->block)[i] = GUEST(const uint32_t, constraints->block)[constraints->count];
        engine_list_append(owner + (uint32_t)offsetof(EngineGroup, constraints), moved);
        constraint->island = owner;
        guest_thiscall(GUEST(const SimulationConstraintVtable, constraint->vtable)->get_needs, moved, 1, &needs_va);
        const uint32_t change[2] = { moved, needs_va };
        guest_thiscall(GUEST(const SimulationIslandVtable, GUEST_U32(owner))->needs_add, owner, 2, change);
        guest_thiscall(GUEST(const SimulationIslandVtable, GUEST_U32(group_va))->needs_drop, group_va, 2, change);
    }
}

static uint32_t linked_body_group(uint32_t link)
{
    return GUEST(const SimulationBody, GUEST(const LinkedOwner, link - PAIR_LINK_OFFSET)->body)->island;
}

static void split_group_share_pairs(uint32_t group_va)
{
    const uint32_t list_va = group_va + (uint32_t)offsetof(EngineGroup, pairs), bytes = (uint32_t)sizeof(StepBodyPair);
    SimulationList *pairs = GUEST(SimulationList, list_va);
    int32_t kept = 0;
    for (int32_t i = 0; i < pairs->count; i++) {
        const StepBodyPair *pair = &GUEST(const StepBodyPair, pairs->block)[i];
        uint32_t owner = linked_body_group(pair->linked[0]);
        if (group_is_fixed(owner))
            owner = linked_body_group(pair->linked[1]);
        if (owner == group_va) {
            GUEST(StepBodyPair, pairs->block)[kept++] = *pair;
            continue;
        }
        SimulationList *others = &GUEST(EngineGroup, owner)->pairs;
        engine_list_make_room(owner + (uint32_t)offsetof(EngineGroup, pairs), bytes);
        GUEST(StepBodyPair, others->block)[others->count] = *pair;
        others->count++;
    }
    engine_list_need(list_va, kept, bytes);
    pairs->count = kept;
}

static void group_split_into_sets(uint32_t world_va, uint32_t group_va, uint32_t frame_va)
{
    EngineGroup *group = GUEST(EngineGroup, group_va);
    const uint32_t sets_va = SPLIT_LOCAL(frame_va, sets);
    SimulationList *sets = GUEST(SimulationList, sets_va);
    *sets = (SimulationList){ .block = 0, .count = 0, .capacity = LIST_NOT_OWN };
    guest_thiscall(JOINED_SETS_LIST_VA, SPLIT_LOCAL(frame_va, numbers_at), 1, &sets_va);
    for (int32_t i = 1; i < sets->count; i++) {
        const uint32_t made = split_group_make(world_va, group->unknown_0x30, frame_va);
        split_group_fill(made, group, &GUEST(const JoinedSet, sets->block)[i]);
    }
    split_group_keep_bodies(group_va);
    split_group_share_actions(group_va, frame_va);
    split_group_share_constraints(group_va, SPLIT_LOCAL(frame_va, needs));
    split_group_share_pairs(group_va);
    guest_thiscall(JOINED_SETS_FREE_VA, sets_va, 0, NULL);
}

static bool joined_in_one_set(const StepContactPoints *numbers)
{
    return *GUEST(const int32_t, numbers->data) == -numbers->count;
}

static void group_split(uint32_t world_va, uint32_t group_va, uint32_t frame_va)
{
    EngineGroup *group = GUEST(EngineGroup, group_va);
    const uint32_t joins = SPLIT_LOCAL(frame_va, joins), numbers = SPLIT_LOCAL(frame_va, numbers);
    const uint32_t sizes = SPLIT_LOCAL(frame_va, sizes), found = SPLIT_LOCAL(frame_va, numbers_at);
    const uint32_t most = (uint32_t)group->pairs.count + (uint32_t)group->actions.count * ACTION_JOINS_MOST
                        + (uint32_t)group->constraints.count;
    guest_thiscall(PAIR_ARRAY_CONSTRUCT_VA, joins, 1, &most);
    guest_thiscall(JOINS_FIND_VA, group_va, 1, &joins);
    guest_thiscall(NUMBER_ARRAY_CONSTRUCT_VA, numbers, 1, GUEST(const uint32_t, group_va + (uint32_t)offsetof(EngineGroup, bodies.count)));
    guest_thiscall(NUMBER_ARRAY_CONSTRUCT_VA, sizes, 1, GUEST(const uint32_t, joins + (uint32_t)offsetof(StepContactPoints, count)));
    guest_thiscall(JOINED_SETS_POINT_VA, found, 2, (const uint32_t[]){ numbers, sizes });
    guest_thiscall(JOINED_SETS_FIND_VA, found, 2, (const uint32_t[]){ joins, (uint32_t)group->bodies.count });
    if (!joined_in_one_set(GUEST(const StepContactPoints, GUEST(const GroupSplitFrame, frame_va)->numbers_at)))
        group_split_into_sets(world_va, group_va, frame_va);
    group->changed = 0;
    guest_thiscall(JOINED_SETS_END_VA, 0, 0, NULL);
    guest_thiscall(NUMBER_ARRAY_DESTROY_VA, sizes, 0, NULL);
    guest_thiscall(NUMBER_ARRAY_DESTROY_VA, numbers, 0, NULL);
    guest_thiscall(PAIR_ARRAY_DESTROY_VA, joins, 0, NULL);
}

static void world_split_groups(uint32_t self, uint32_t frame_va)
{
    EngineWorld *world = GUEST(EngineWorld, self);
    for (int32_t i = world->groups.count - 1; i >= 0; i--) {
        const uint32_t group_va = GUEST(const uint32_t, world->groups.block)[i];
        const EngineGroup *group = GUEST(const EngineGroup, group_va);
        if (group->bodies.count == 0)
            world_drop_group(world, i, group_va);
        else if (group->changed)
            group_split(self, group_va, frame_va);
    }
}

/* thiscall; plain ret; no result; the locals and four saved registers lie from entry - 0xE4 on */
void contact_glue_world_split_groups(void)
{
    const uint32_t entry = g_esp, self = g_ecx, frame = entry - 0xE4u;
    const uint32_t chain = glue_engine_unwind_enter(entry, 0xFFFFFFFFu, GROUPS_SPLIT_HANDLER_VA);
    g_esp = frame;
    world_split_groups(self, frame);
    glue_engine_unwind_leave(entry, chain);
    guest_return(0);
}

/* 0x000C4D50: a group's pairs change: the new and the ended ones, sorted, are worked into its sorted list.
 * While that goes on the group itself hears of each (its part at +0x1C, through the read and write places
 * +0x9C .. +0xA4) and writes the list anew into an array of the call. */
#define GROUP_PAIRS_HANDLER_VA  0x001AB928u
#define OWN_LISTENER_OFFSET     0x100u               /* the EnginePairChanges' own, in force otherwise */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t listener; } EnginePairChanges;  /* +0x24 */

static void group_pairs_begin(uint32_t self, uint32_t written)
{
    EngineGroup *group = GUEST(EngineGroup, self);
    const EngineWorld *world = GUEST(const EngineWorld, group->world);
    group->pair_read = group->pairs.block;
    group->pair_read_end = group->pairs.block + (uint32_t)group->pairs.count * (uint32_t)sizeof(StepBodyPair);
    group->pair_write = written;
    group->filter_user = world->filter_user;
    GUEST(EnginePairChanges, world->pair_changes)->listener = self + (uint32_t)offsetof(EngineGroup, pair_listener);
}

/* the pairs after the last change stay as they are */
static void group_pairs_finish(EngineGroup *group)
{
    const uint32_t changes = GUEST(const EngineWorld, group->world)->pair_changes;
    GUEST(EnginePairChanges, changes)->listener = changes + OWN_LISTENER_OFFSET;
    while (group->pair_read < group->pair_read_end) {
        *GUEST(StepBodyPair, group->pair_write) = *GUEST(const StepBodyPair, group->pair_read);
        group->pair_write += (uint32_t)sizeof(StepBodyPair);
        group->pair_read += (uint32_t)sizeof(StepBodyPair);
    }
}

static void group_pairs_store(SimulationList *pairs, const StepContactPoints *written)
{
    const uint32_t room = pairs->capacity & ~LIST_NOT_OWN, bytes = (uint32_t)sizeof(StepBodyPair);
    if ((int32_t)room < written->count) {
        if (!(pairs->capacity & LIST_NOT_OWN))
            engine_memory_release(pairs->block, room * bytes, ENGINE_LIST_KIND);
        pairs->block = engine_memory_take((uint32_t)written->count * bytes, ENGINE_LIST_KIND);
        pairs->capacity = (uint32_t)written->count;
    }
    pairs->count = written->count;
    for (int32_t i = 0; i < written->count; i++)
        GUEST(StepBodyPair, pairs->block)[i] = GUEST(const StepBodyPair, written->data)[i];
}

typedef struct { uint32_t begun, begun_count, ended, ended_count; } PairChanges;      /* the arguments */

static void group_change_pairs(uint32_t self, const PairChanges *changes, uint32_t written_va)
{
    EngineGroup *group = GUEST(EngineGroup, self);
    StepContactPoints *written = GUEST(StepContactPoints, written_va);
    guest_thiscall(PAIRS_SORT_VA, 0, 2, &changes->begun);
    guest_thiscall(PAIRS_SORT_VA, 0, 2, &changes->ended);
    const uint32_t most = (uint32_t)group->pairs.count + changes->begun_count;
    guest_thiscall(FULL_PAIR_ARRAY_CONSTRUCT_VA, written_va, 1, &most);
    group_pairs_begin(self, written->data);
    world_change_pairs(GUEST(const EngineWorld, group->world), changes->begun, changes->begun_count, changes->ended, changes->ended_count);
    group_pairs_finish(group);
    written->count = (int32_t)(group->pair_write - written->data) / (int32_t)sizeof(StepBodyPair);
    group_pairs_store(&group->pairs, written);
    guest_thiscall(FULL_PAIR_ARRAY_DESTROY_VA, written_va, 0, NULL);
}

/* thiscall (new pairs, count, ended pairs, count); ret 16; no result; nothing happens without any. Under
 * the record the array and four saved registers. */
void contact_glue_group_change_pairs(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const PairChanges changes = *GUEST(const PairChanges, entry + 4u);
    const uint32_t chain = glue_engine_unwind_enter(entry, 0xFFFFFFFFu, GROUP_PAIRS_HANDLER_VA);
    g_esp = entry - 0x30u;
    if (changes.begun_count || changes.ended_count)
        group_change_pairs(self, &changes, entry - 0x20u);
    glue_engine_unwind_leave(entry, chain);
    guest_return(16);
}

/* ---- contacts between two bodies ----
 *
 * Two bodies that touch share one object with all their contact points; at +0x10 it holds the constraint
 * the solver works on (class 0x0023291C), which is in the world only while there are points. */
#define CONTACT_POINTS_MAKE_HANDLER_VA 0x001ABA1Bu
#define CONTACT_PAIR_CONSTRUCT_VA      0x000C6C90u   /* thiscall (world, body, body) -> itself */
enum { CONTACT_PAIR_BYTES = 0x120, CONTACT_PAIR_MOST_POINTS = 0xFA };
typedef struct {
    uint32_t vtable;             /* +0x00  ContactPairVtable * */
    uint32_t unknown_0x04;
    uint32_t world;              /* +0x08 */
    uint32_t unknown_0x0C;
    SimulationConstraint constraint;                 /* +0x10 */
    uint8_t  unknown_0x2C[0xA4 - 0x2C];
    int32_t  point_count;        /* +0xA4 */
} ContactPair;
_Static_assert(offsetof(ContactPair, constraint) == 0x10, "ContactPair layout");
_Static_assert(offsetof(ContactPair, point_count) == 0xA4, "ContactPair layout");
typedef struct { uint32_t unknown_0x00, add_point, remove_point; } ContactPairVtable;  /* +0x04, +0x08  (number) */
typedef struct { uint32_t vtable; uint32_t unknown_0x04, world; } ContactPairMaker;    /* +0x08 */

/* 0x000C6D40 (slot +0x04 of the vtable 0x002320D8, one of the world's three objects for meetings): two
 * bodies begin to touch: make their contact object. */
static uint32_t contact_pair_make(const ContactPairMaker *maker, uint32_t owner_a, uint32_t owner_b, uint32_t memory_at)
{
    const uint32_t a = GUEST(const LinkedOwner, owner_a)->body, b = GUEST(const LinkedOwner, owner_b)->body;
    const uint32_t memory = engine_object_take(CONTACT_PAIR_BYTES, MEETING_KIND);
    GUEST_U32(memory_at) = memory;
    return guest_thiscall(CONTACT_PAIR_CONSTRUCT_VA, memory, 3, (const uint32_t[]){ maker->world, a, b });
}

/* thiscall (one's LinkedOwner, the other's, a third that is not read); ret 12; eax = the object; three saved
 * registers under the record. The first argument's slot is used again. */
void contact_glue_contact_pair_make(void)
{
    const uint32_t entry = g_esp, self = g_ecx, a = guest_arg(0), b = guest_arg(1);
    const uint32_t chain = glue_engine_unwind_enter(entry, 0xFFFFFFFFu, CONTACT_POINTS_MAKE_HANDLER_VA);
    g_esp = entry - 0x18u;
    g_eax = contact_pair_make(GUEST(const ContactPairMaker, self), a, b, entry + 4u);
    glue_engine_unwind_leave(entry, chain);
    guest_return(12);
}

/* 0x000C6800 (slot +0x08 of the vtable 0x002320E0): a contact point is gone: the listeners of the world and
 * of both bodies are told, and with the last point the constraint leaves the world, at once. */
#define POINT_REMOVED_TELL_VA      0x000C5BC0u       /* cdecl (world, event) */
#define BODY_POINT_REMOVED_TELL_VA 0x000C38B0u       /* cdecl (body, event) */
#define CONSTRAINT_POINT_DROP_VA   0x000C7870u       /* thiscall on the constraint (number) */
#define WORLD_CONSTRAINT_REMOVE_VA 0x000BC110u       /* thiscall (byte out: done?, constraint) */
typedef struct { uint16_t number, unknown_0x02; uint32_t pair, body[2], unknown_0x10; } PointRemovedEvent;
_Static_assert(sizeof(PointRemovedEvent) == 0x14, "PointRemovedEvent layout");

static void contact_pair_leave_world(uint32_t self, uint32_t done_at)
{
    const ContactPair *pair = GUEST(const ContactPair, self);
    const uint32_t arguments[2] = { done_at, self + (uint32_t)offsetof(ContactPair, constraint) };
    const int8_t before = GUEST(const EngineWorld, pair->world)->unknown_0x12C;
    GUEST(EngineWorld, pair->world)->unknown_0x12C = 0;
    guest_thiscall(WORLD_CONSTRAINT_REMOVE_VA, pair->world, 2, arguments);
    GUEST(EngineWorld, pair->world)->unknown_0x12C = before;
}

static void contact_pair_remove_point(uint32_t self, uint32_t number, uint32_t event_va, uint32_t done_at)
{
    const ContactPair *pair = GUEST(const ContactPair, self);
    PointRemovedEvent *event = GUEST(PointRemovedEvent, event_va);
    const uint32_t body[2] = { pair->constraint.body[0], pair->constraint.body[1] };
    event->number = (uint16_t)number;
    event->pair = self;
    event->body[0] = body[0];
    event->body[1] = body[1];
    engine_tell(POINT_REMOVED_TELL_VA, pair->world, event_va);
    for (int i = 0; i < 2; i++)
        if (GUEST(const SimulationBody, body[i])->contact_listener_count)
            engine_tell(BODY_POINT_REMOVED_TELL_VA, body[i], event_va);
    guest_thiscall(CONSTRAINT_POINT_DROP_VA, self + (uint32_t)offsetof(ContactPair, constraint), 1, &number);
    if (pair->point_count == 0)
        contact_pair_leave_world(self, done_at);
}

/* thiscall (number: 16 bits); ret 4; no result; the event and four saved registers. The answer of the last
 * call is written over the argument. */
void contact_glue_contact_pair_remove_point(void)
{
    const uint32_t entry = g_esp, number = guest_arg(0);
    g_esp = entry - 0x24u;
    contact_pair_remove_point(g_ecx, number, entry - 0x14u, entry + 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x000C6500 (slot +0x04 of the same vtable): two bodies touch at a new point. It is taken into the
 * constraint, with friction and bounce from both bodies' materials, unless a listener refuses it. Returns
 * its number, or -1. */
#define WORLD_CONSTRAINT_ADD_VA   0x000BC780u        /* thiscall (constraint) */
#define CONSTRAINT_POINT_NEW_VA   0x000C7A60u        /* thiscall (point * out, properties * out) -> number */
#define POINT_ADDED_TELL_VA       0x000C5B30u        /* cdecl (world, event) */
#define BODY_POINT_ADDED_TELL_VA  0x000C3840u        /* cdecl (body, event) */
#define NORMAL_LENGTH_SLACK_VA    0x00226E38u
#define BOUNCE_FACTOR_VA          0x00230458u
#define INVERSE_MASS_LEAST_VA     0x002320D4u
#define POINT_IMPULSE_FACTOR_VA   0x00228B00u        /* 0.2f */
typedef struct { float position[3], distance, normal[4]; } EnginePoint;
typedef struct { float impulse, bounce_speed, friction, bounce, unknown_0x10, aim, unknown_0x18; } EnginePointValues;
typedef struct { uint8_t unknown_0x00[0x30]; float factor; } EngineStep;               /* +0x30 */
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t parent; uint8_t unknown_0x10[0x10]; uint32_t body; } EngineCollidable;
typedef struct { uint8_t unknown_0x00[0x4C]; float friction, bounce; } EngineMaterialBody;                /* +0x4C */
typedef struct { uint8_t unknown_0x00[0x58]; uint32_t speed_at; } PointSpeedVtable;    /* +0x58  (place, speed out) */
_Static_assert(sizeof(EnginePoint) == 0x20, "EnginePoint layout");
_Static_assert(offsetof(EnginePointValues, aim) == 0x14, "EnginePointValues layout");
_Static_assert(offsetof(EngineCollidable, body) == 0x20, "EngineCollidable layout");
typedef struct {
    uint16_t number, unknown_0x02;
    uint32_t pair;               /* +0x04 */
    uint32_t collidable[2];      /* +0x08 */
    uint32_t unknown_0x10;
    uint32_t point, values;      /* +0x14, +0x18 */
    float    speed;              /* +0x1C  along the normal */
    int32_t  refused;            /* +0x20  a listener sets 1 */
} PointAddedEvent;
_Static_assert(offsetof(PointAddedEvent, refused) == 0x20, "PointAddedEvent layout");
typedef struct {                 /* the original's locals */
    uint8_t  unknown_0x00[0x14];
    uint32_t values;             /* +0x14 */
    uint8_t  unknown_0x18[8];
    uint32_t point;              /* +0x20 */
    uint8_t  unknown_0x24[0x0C];
    float    speed[2][4];        /* +0x30 */
    uint8_t  unknown_0x50[0x0C];
    PointAddedEvent event;       /* +0x5C */
} PointAddFrame;
_Static_assert(offsetof(PointAddFrame, speed) == 0x30, "PointAddFrame layout");
_Static_assert(offsetof(PointAddFrame, event) == 0x5C, "PointAddFrame layout");
_Static_assert(sizeof(PointAddFrame) == 0x80, "PointAddFrame size");
typedef struct { uint32_t collidable[2], step, point; } PointAddArguments;

static uint32_t collidable_body(uint32_t collidable)
{
    while (GUEST(const EngineCollidable, collidable)->parent)
        collidable = GUEST(const EngineCollidable, collidable)->parent;
    return GUEST(const EngineCollidable, collidable)->body;
}

static void body_speed_at(uint32_t body, uint32_t place, uint32_t speed_out)
{
    const uint32_t motion = GUEST(const EngineBody, body)->motion;
    guest_thiscall(GUEST(const PointSpeedVtable, GUEST_U32(motion))->speed_at, motion, 2, (const uint32_t[]){ place, speed_out });
}

static float point_dot3(const float a[3], const float b[3]) { return (a[1] * b[1] + a[0] * b[0]) + a[2] * b[2]; }

/* a normal that is not a unit vector is made one, with the SSE estimate and one step of Newton's method;
 * its fourth word is scaled with it */
static void point_normal_check(EnginePoint *point)
{
    const float square = point_dot3(point->normal, point->normal);
    if (!(fabs(x87_sub(square, 1.0)) > *GUEST(const float, NORMAL_LENGTH_SLACK_VA)))
        return;
    const float estimate = sse_rsqrtss(square);
    const float scale = (0.5f * estimate) * (3.0f - (square * estimate) * estimate);
    for (int i = 0; i < 4; i++)
        point->normal[i] = scale * point->normal[i];
}

static void point_values_mix(EnginePointValues *values, const EngineMaterialBody *a, const EngineMaterialBody *b)
{
    values->friction = (float)x87_round(sqrt(x87_mul(b->friction, a->friction)));
    values->bounce = (float)x87_round(sqrt(x87_mul(b->bounce, a->bounce)));
}

/* what the solver is to aim for: the speed after the bounce, and a first impulse */
static void point_values_finish(EnginePointValues *values, const EngineStep *step, float speed, float distance, const uint32_t body[2])
{
    const double bounce = x87_mul(x87_mul(x87_mul(values->bounce, step->factor), speed), *GUEST(const float, BOUNCE_FACTOR_VA));
    values->bounce_speed = (float)bounce;
    values->aim = (float)x87_add(bounce, distance);
    const float a = GUEST(const MassMotion, GUEST(const EngineBody, body[0])->motion)->inverse_mass;
    const float b = GUEST(const MassMotion, GUEST(const EngineBody, body[1])->motion)->inverse_mass;
    const double mass = x87_div(1.0, x87_add(x87_add(b, a), *GUEST(const float, INVERSE_MASS_LEAST_VA)));
    const double impulse = x87_mul(x87_mul(x87_add(values->bounce, 1.0), mass), speed);
    values->impulse = (float)x87_mul(impulse, *GUEST(const float, POINT_IMPULSE_FACTOR_VA));
}

static void point_added_tell(uint32_t self, const PointAddArguments *given, const uint32_t body[2], uint32_t number,
                             float speed, uint32_t frame_va)
{
    PointAddFrame *frame = GUEST(PointAddFrame, frame_va);
    const uint32_t event_va = frame_va + (uint32_t)offsetof(PointAddFrame, event);
    PointAddedEvent *event = &frame->event;
    event->number = (uint16_t)number;
    event->pair = self;
    event->collidable[0] = given->collidable[0];
    event->collidable[1] = given->collidable[1];
    event->point = frame->point;
    event->values = frame->values;
    event->speed = speed;
    event->refused = 0;
    engine_tell(POINT_ADDED_TELL_VA, GUEST(const ContactPair, self)->world, event_va);
    if (GUEST(const SimulationBody, body[0])->contact_listener_count)
        engine_tell(BODY_POINT_ADDED_TELL_VA, body[0], event_va);
    else if (GUEST(const SimulationBody, body[1])->contact_listener_count)
        engine_tell(BODY_POINT_ADDED_TELL_VA, body[1], event_va);
}

/* the new point's number; its place and values are left in the frame */
static uint32_t contact_pair_new_point(uint32_t self, uint32_t frame_va)
{
    const ContactPair *pair = GUEST(const ContactPair, self);
    const uint32_t constraint = self + (uint32_t)offsetof(ContactPair, constraint);
    if (pair->point_count == 0)
        guest_thiscall(WORLD_CONSTRAINT_ADD_VA, pair->world, 1, &constraint);
    const uint32_t out[2] = { frame_va + (uint32_t)offsetof(PointAddFrame, point), frame_va + (uint32_t)offsetof(PointAddFrame, values) };
    return guest_thiscall(CONSTRAINT_POINT_NEW_VA, constraint, 2, out);
}

/* how fast the second body moves away from the first at the point */
static float point_speed(const uint32_t body[2], uint32_t point_va, uint32_t frame_va)
{
    const uint32_t speed_va = frame_va + (uint32_t)offsetof(PointAddFrame, speed);
    const float (*speed)[4] = GUEST(const PointAddFrame, frame_va)->speed;
    body_speed_at(body[0], point_va, speed_va);
    body_speed_at(body[1], point_va, speed_va + (uint32_t)sizeof speed[0]);
    const float apart[3] = { speed[1][0] - speed[0][0], speed[1][1] - speed[0][1], speed[1][2] - speed[0][2] };
    return point_dot3(apart, GUEST(const EnginePoint, point_va)->normal);
}

/* returns the result register: the number in its low half */
static uint32_t contact_pair_add_point(uint32_t self, const PointAddArguments *given, uint32_t frame_va, uint32_t result)
{
    const PointAddFrame *frame = GUEST(const PointAddFrame, frame_va);
    EnginePoint *point = GUEST(EnginePoint, given->point);
    if (GUEST(const ContactPair, self)->point_count > CONTACT_PAIR_MOST_POINTS)
        return result | 0xFFFFu;
    const uint32_t body[2] = { collidable_body(given->collidable[0]), collidable_body(given->collidable[1]) };
    const uint32_t number = contact_pair_new_point(self, frame_va);
    const float speed = point_speed(body, given->point, frame_va);
    EnginePointValues *values = GUEST(EnginePointValues, frame->values);
    point_values_mix(values, GUEST(const EngineMaterialBody, body[0]), GUEST(const EngineMaterialBody, body[1]));
    point_normal_check(point);
    *GUEST(EnginePoint, frame->point) = *point;
    point_added_tell(self, given, body, number, speed, frame_va);
    if (frame->event.refused == 1) {
        const uint32_t remove = GUEST(const ContactPairVtable, GUEST_U32(self))->remove_point;
        return guest_thiscall(remove, self, 1, &number) | 0xFFFFu;
    }
    point_values_finish(values, GUEST(const EngineStep, given->step), speed, point->distance, body);
    return (frame->values & 0xFFFF0000u) | (number & 0xFFFFu);
}

/* thiscall (collidable, collidable, step, point *); ret 16; the result is ax; above it eax holds what was
 * there. The frame lies below a 16-byte boundary, three saved registers included. */
void contact_glue_contact_pair_add_point(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~0xFu) - (uint32_t)sizeof(PointAddFrame);
    const PointAddArguments given = *GUEST(const PointAddArguments, entry + 4u);
    g_esp = frame;
    g_eax = contact_pair_add_point(g_ecx, &given, frame, g_eax);
    g_esp = entry;
    guest_return(16);
}

/* 0x000C7D40: destroy a constraint (class 0x002328E0): both bodies forget it and are given up. */
#define CONSTRAINT_BASE_VTABLE        0x002328E0u
#define CONSTRAINT_BASE_SECOND_VTABLE 0x002328D0u
#define CONSTRAINT_LISTENER_VTABLE    0x00230588u
#define CONSTRAINT_HANDLER_VA         0x001ABB2Fu
#define BODY_CONSTRAINT_FORGET_VA     0x000BB050u    /* thiscall on the body (constraint) */

static void constraint_destroy(uint32_t self)
{
    SimulationConstraint *constraint = GUEST(SimulationConstraint, self);
    constraint->vtable = CONSTRAINT_BASE_VTABLE;
    constraint->listener = CONSTRAINT_BASE_SECOND_VTABLE;
    for (int i = 0; i < 2; i++) {
        if (!constraint->body[i])
            continue;
        guest_thiscall(BODY_CONSTRAINT_FORGET_VA, constraint->body[i], 1, &self);
        simulation_object_release(constraint->body[i]);
    }
    constraint->listener = CONSTRAINT_LISTENER_VTABLE;
    guest_thiscall(NAMED_BASE_DESTROY_VA, self, 0, NULL);
}

/* thiscall; plain ret; no result; under the record two locals and one saved register */
void contact_glue_constraint_destroy(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t chain = glue_engine_unwind_enter(entry, 1, CONSTRAINT_HANDLER_VA);
    g_esp = entry - 0x18u;
    constraint_destroy(self);
    glue_engine_unwind_leave(entry, chain);
    guest_return(0);
}

/* 0x000C7370: the settings of a sleeper that looks at how far a body moves (0x000C1130 takes them), with
 * their usual values. Returns the settings. */
#define SETTINGS_BASE_VA 0x000C72E0u                 /* thiscall () */
typedef struct { float value[5]; } SleeperSettings;

static void sleeper_settings_construct(uint32_t self)
{
    guest_thiscall(SETTINGS_BASE_VA, self, 0, NULL);
    *GUEST(SleeperSettings, self) = (SleeperSettings){ { -1.0f, 0.01f, 0.005f, 0.1f, 0.2f } };
}

/* thiscall; plain ret; eax = the settings; one saved register */
void contact_glue_sleeper_settings_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    sleeper_settings_construct(self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int contact_writes_sleeper_settings_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(SleeperSettings));
}

/* 0x000C74A0: solve one group's constraints for a step. Everything the solver reads is laid out in one
 * buffer: the bodies' accumulators, the constraints' rows, a word for each result, and the list of what to
 * do. Where the buffer is too short the part that does not fit goes to memory from the scratch stack.
 * The bodies fill in their accumulators, the constraints their rows, and after the solver the bodies read
 * their new speeds back. */
#define SOLVER_BUFFER_HOLDER_VA 0x00287264u          /* -> SolverBuffer */
#define SOLVER_RUN_VA           0x00172A50u          /* cdecl (info, list, accumulators, results) -> 1: done */
#define SOLVER_LIST_END         0x400u
enum { ACCUMULATOR_FIRST = 2, ACCUMULATOR_LAST = 3, FIXED_ACCUMULATOR_BYTES = 0x80, ACCUMULATORS_EXTRA = 0x90 };
typedef struct { uint32_t unknown_0x00[2], start, bytes; uint8_t in_use; } SolverBuffer;   /* +0x08, +0x0C, +0x10 */
_Static_assert(offsetof(SolverBuffer, in_use) == 0x10, "SolverBuffer layout");
typedef struct {
    uint32_t vtable, unknown_0x04;
    uint32_t cursor;             /* +0x08 */
    int32_t  left;               /* +0x0C */
    uint32_t unknown_0x10;
    uint32_t start;              /* +0x14 */
} EngineScratch;
_Static_assert(offsetof(EngineScratch, start) == 0x14, "EngineScratch layout");
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t take_chunk, drop_chunk; } EngineScratchVtable;      /* +0x24 (bytes), +0x28 (block, bytes) */
typedef struct {
    uint32_t unknown_0x00[2];
    uint32_t largest_rows;       /* +0x08  one constraint's */
    uint32_t rows;               /* +0x0C  bytes */
    uint32_t list;               /* +0x10  bytes */
    uint32_t accumulators;       /* +0x14  bytes */
    int32_t  results;            /* +0x18 */
} SolverSizes;                   /* an EngineGroup's needs */
_Static_assert(offsetof(SolverSizes, results) == 0x18, "SolverSizes layout");
typedef struct {
    uint32_t step, info, query, second, sizes, bodies, body_count, constraints, constraint_count;
} SolverArguments;
typedef struct {
    uint32_t end;                /* of the buffer, or of the block taken last */
    uint32_t block;              /* that block; 0: none */
    uint32_t accumulators, rows, rows_limit, more_rows, results, list;
} SolverLayout;
typedef struct { uint32_t rows, list, rows_limit; } SolverCursors;                     /* handed to the constraints */
typedef struct { uint32_t accumulator[2]; } SolverQuery;
typedef struct { uint8_t kind, unknown_0x01[0x0F]; uint8_t zero[0x70]; } FixedAccumulator;
_Static_assert(sizeof(FixedAccumulator) == FIXED_ACCUMULATOR_BYTES, "FixedAccumulator size");
typedef struct { uint32_t unknown_0x00[2], accumulator_offset; } SolverMotion;         /* +0x08 */
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t to_solver, from_solver; } SolverMotionVtable;       /* +0x0C, +0x10 */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t add_rows; } SolverConstraintVtable;                 /* +0x24  (query, cursors) */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t for_bodies; } SolverInfo;        /* +0x20 */

static uint32_t engine_scratch_round(uint32_t bytes) { return (bytes + 15u) & ~15u; }

static uint32_t engine_scratch_take(uint32_t bytes)
{
    const uint32_t rounded = engine_scratch_round(bytes), scratch_va = GUEST_U32(PHYSICS_MEMORY_VA);
    EngineScratch *scratch = GUEST(EngineScratch, scratch_va);
    if ((int32_t)rounded > scratch->left)
        return guest_thiscall(GUEST(const EngineScratchVtable, scratch->vtable)->take_chunk, scratch_va, 1, &rounded);
    const uint32_t block = scratch->cursor;
    scratch->cursor += rounded;
    scratch->left -= (int32_t)rounded;
    return block;
}

static void engine_scratch_give_back(uint32_t block, uint32_t bytes)
{
    const uint32_t rounded = engine_scratch_round(bytes), scratch_va = GUEST_U32(PHYSICS_MEMORY_VA);
    EngineScratch *scratch = GUEST(EngineScratch, scratch_va);
    if (rounded != 0 && (block == scratch->start || scratch->start == 0)) {
        guest_thiscall(GUEST(const EngineScratchVtable, scratch->vtable)->drop_chunk, scratch_va, 2, (const uint32_t[]){ block, rounded });
        return;
    }
    scratch->cursor -= rounded;
    scratch->left += (int32_t)rounded;
}

static void solver_layout_from(SolverLayout *layout, const SolverSizes *sizes, uint32_t start)
{
    layout->accumulators = start;
    layout->rows = start + sizes->accumulators + ACCUMULATORS_EXTRA;
    layout->rows_limit = layout->rows + sizes->rows;
    layout->results = layout->rows_limit;
}

static void solver_layout_take(SolverLayout *layout, uint32_t bytes)
{
    layout->block = engine_scratch_take(bytes);
    layout->end = layout->block + bytes;
}

/* The three ways out when the buffer is too short: everything anew; the results and the list; or those and
 * the rows from a constraint on that might not fit any more. */
static void solver_layout_make(SolverLayout *layout, const SolverSizes *sizes)
{
    SolverBuffer *buffer = GUEST(SolverBuffer, GUEST_U32(SOLVER_BUFFER_HOLDER_VA));
    const uint32_t result_bytes = (uint32_t)sizes->results * 4u + 8u, start = buffer->start;
    const uint32_t after_rows = result_bytes + sizes->list + 4u;
    buffer->in_use = 1;
    *layout = (SolverLayout){ .end = start + buffer->bytes };
    solver_layout_from(layout, sizes, start);
    while (layout->results + after_rows > layout->end) {
        if (layout->rows >= layout->end) {
            solver_layout_take(layout, layout->results + after_rows - start);
            solver_layout_from(layout, sizes, layout->block);
        } else if (layout->rows_limit < layout->end) {
            solver_layout_take(layout, after_rows);
            layout->results = layout->block;
        } else {
            const uint32_t more = sizes->largest_rows * 2u - layout->end + sizes->rows + layout->rows;
            layout->rows_limit = layout->end - sizes->largest_rows;
            solver_layout_take(layout, more + after_rows);
            layout->more_rows = layout->block;
            layout->results = layout->block + more;
        }
    }
    layout->list = layout->results + result_bytes;
}

/* the fixed bodies share the first accumulator, which stays 0 but for its kind */
static void solver_fill_accumulators(const SolverLayout *layout, const SolverArguments *given)
{
    const uint32_t *body = GUEST(const uint32_t, given->bodies);
    uint32_t accumulator = layout->accumulators + FIXED_ACCUMULATOR_BYTES;
    FixedAccumulator *fixed = GUEST(FixedAccumulator, layout->accumulators);
    fixed->kind = ACCUMULATOR_FIRST;
    memset(fixed->zero, 0, sizeof fixed->zero);
    for (uint32_t i = 0; i < given->body_count; i++) {
        const uint32_t motion = GUEST(const EngineBody, body[i])->motion;
        GUEST(SolverMotion, motion)->accumulator_offset = accumulator - layout->accumulators;
        const uint32_t arguments[3] = { given->step, given->second, accumulator };
        accumulator = guest_thiscall(GUEST(const SolverMotionVtable, GUEST_U32(motion))->to_solver, motion, 3, arguments);
    }
    *GUEST(uint8_t, accumulator) = ACCUMULATOR_LAST;
}

static uint32_t solver_accumulator_of(uint32_t body, uint32_t accumulators)
{
    return GUEST(const SolverMotion, GUEST(const EngineBody, body)->motion)->accumulator_offset + accumulators;
}

static void solver_fill_rows(const SolverLayout *layout, const SolverArguments *given, uint32_t cursors_va)
{
    const uint32_t *constraint = GUEST(const uint32_t, given->constraints);
    SolverCursors *cursors = GUEST(SolverCursors, cursors_va);
    SolverQuery *query = GUEST(SolverQuery, given->query);
    *cursors = (SolverCursors){ .rows = layout->rows, .list = layout->list, .rows_limit = layout->rows_limit };
    for (uint32_t i = 0; i < given->constraint_count; i++) {
        const uint32_t *body = GUEST(const SimulationConstraint, constraint[i])->body;
        query->accumulator[0] = solver_accumulator_of(body[0], layout->accumulators);
        query->accumulator[1] = solver_accumulator_of(body[1], layout->accumulators);
        if (cursors->rows >= cursors->rows_limit) {
            cursors->rows = layout->more_rows;
            cursors->rows_limit = 0xFFFFFFFFu;
        }
        guest_thiscall(GUEST(const SolverConstraintVtable, GUEST_U32(constraint[i]))->add_rows, constraint[i], 2,
                       (const uint32_t[]){ given->query, cursors_va });
    }
    GUEST_U32(cursors->list) = SOLVER_LIST_END;
}

static void solver_read_back(const SolverLayout *layout, const SolverArguments *given)
{
    const uint32_t *body = GUEST(const uint32_t, given->bodies);
    const uint32_t for_bodies = GUEST(const SolverInfo, given->info)->for_bodies;
    uint32_t accumulator = layout->accumulators + FIXED_ACCUMULATOR_BYTES;
    for (uint32_t i = 0; i < given->body_count; i++) {
        const uint32_t motion = GUEST(const EngineBody, body[i])->motion;
        const uint32_t arguments[3] = { given->step, for_bodies, accumulator };
        accumulator = guest_thiscall(GUEST(const SolverMotionVtable, GUEST_U32(motion))->from_solver, motion, 3, arguments);
    }
}

static void constraints_solve(const SolverArguments *given, uint32_t cursors_va)
{
    const SolverSizes *sizes = GUEST(const SolverSizes, given->sizes);
    SolverLayout layout;
    solver_layout_make(&layout, sizes);
    solver_fill_accumulators(&layout, given);
    solver_fill_rows(&layout, given, cursors_va);
    for (int32_t i = 0; i < sizes->results; i++)
        GUEST(uint32_t, layout.results)[i] = 0;
    const uint32_t run[4] = { given->info, layout.list, layout.accumulators, layout.results };
    if (guest_thiscall(SOLVER_RUN_VA, 0, 4, run) == 1)
        solver_read_back(&layout, given);
    GUEST(SolverBuffer, GUEST_U32(SOLVER_BUFFER_HOLDER_VA))->in_use = 0;
    if (layout.block)
        engine_scratch_give_back(layout.block, layout.end - layout.block);
}

/* cdecl, nine arguments; plain ret; its caller (0x000C4430) uses no result. The frame lies below a 16-byte
 * boundary, three saved registers included. */
void contact_glue_constraints_solve(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~0xFu) - 0x40u;
    const SolverArguments given = *GUEST(const SolverArguments, entry + 4u);
    g_esp = frame;
    constraints_solve(&given, frame + 0x1Cu);
    g_esp = entry;
    guest_return(0);
}

/* ------------------------------------------------ the shapes of bodies
 *
 * The method that makes a class's shape (slot +0x90 of the phantom classes): memory from the engine's
 * manager, its size noted at +0x04, then the shape's constructor. */
#define SHAPE_MEMORY_VA       0x00270A80u    /* -> the manager */
#define SHAPE_MEMORY_KIND     0x22u
#define SHAPE_MEMORY_TAKE_VA  0x00181520u    /* the only manager's method: the game's allocation + 16 bytes */
#define SHAPE_MEMORY_EXTRA    0x10u
#define BOX_CONSTRUCT_VA      0x000B7370u    /* thiscall (half sizes *, radius) -> itself */
#define CAPSULE_CONSTRUCT_VA  0x000B7950u    /* thiscall (end *, end *, radius) -> itself */
#define SPHERE_CONSTRUCT_VA   0x000B8320u    /* thiscall (radius) -> itself */
#define CORNERS_CONSTRUCT_VA  0x00163BA0u    /* thiscall (ShapeCorners *) -> itself */
#define BOX_RADIUS_VA         0x0024B600u    /* 0.05f */
#define CAPSULE_LEAN_VA       0x002594F4u    /* 0.01f */
#define CAPSULE_DROP_VA       0x00228B00u    /* 0.2f */
#define CAPSULE_TOP_VA        0x002379FCu    /* -0.2f */
#define MINUS_HALF_VA         0x002262FCu
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t take; } ShapeMemoryVtable;       /* +0x10  (bytes, kind) */
typedef struct { uint32_t vtable; uint16_t bytes, uses; } ShapeHead;                   /* +0x04, +0x06 */
_Static_assert(offsetof(ShapeMemoryVtable, take) == 0x10, "ShapeMemoryVtable layout");
_Static_assert(offsetof(ShapeHead, uses) == 6, "ShapeHead layout");
enum { BOX_BYTES = 0x20, CAPSULE_BYTES = 0x30, SPHERE_BYTES = 0x10, CORNERS_BYTES = 0x90, CORNERS_MOST = 8 };

typedef struct { uint32_t unknown_0x00; uint32_t corners; int32_t count; } ShapeCorners;        /* +0x04, +0x08 */
typedef struct {
    uint8_t  unknown_0x00[0x5C];
    float    half_size[3];       /* +0x5C  box (0x00237460) */
} BoxBody;
typedef struct {
    uint8_t  unknown_0x00[0x5C];
    float    radius;             /* +0x5C  sphere (0x00237D90), capsule (0x00237968) */
    float    height;             /* +0x60  capsule */
    uint8_t  axis;               /* +0x64  capsule */
} RoundBody;
typedef struct { uint8_t unknown_0x00[0x5C]; ShapeCorners corners; } CorneredBody;     /* 0x0022C7A0, 0x00237F00 */
_Static_assert(offsetof(BoxBody, half_size) == 0x5C, "BoxBody layout");
_Static_assert(offsetof(RoundBody, axis) == 0x64, "RoundBody layout");
_Static_assert(offsetof(CorneredBody, corners) == 0x5C, "CorneredBody layout");
enum { CAPSULE_AXIS_Y = 1, CAPSULE_AXIS_X = 2 };       /* any other: z */

static uint32_t shape_take_memory(uint32_t bytes)
{
    const uint32_t manager = GUEST_U32(SHAPE_MEMORY_VA), args[2] = { bytes, SHAPE_MEMORY_KIND };
    return guest_thiscall(GUEST(const ShapeMemoryVtable, GUEST_U32(manager))->take, manager, 2, args);
}

static uint32_t shape_block(uint32_t bytes)
{
    const uint32_t shape = shape_take_memory(bytes);
    GUEST(ShapeHead, shape)->bytes = (uint16_t)bytes;
    return shape;
}

/* 0x00128A90: a box. `sizes_va`: room for four floats */
static uint32_t box_body_shape(const BoxBody *body, uint32_t sizes_va)
{
    const uint32_t shape = shape_block(BOX_BYTES);
    const uint32_t args[2] = { sizes_va, GUEST_U32(BOX_RADIUS_VA) };
    float *sizes = GUEST(float, sizes_va);
    memcpy(sizes, body->half_size, sizeof body->half_size);
    sizes[3] = 0.0f;
    return guest_thiscall(BOX_CONSTRUCT_VA, shape, 2, args);
}

/* The ends of the capsule in the original's frame: each axis has a pair of its own there. */
typedef struct { float lane[4]; } CapsuleEnd;
typedef struct { CapsuleEnd second, first; } CapsuleEnds;
typedef struct { uint8_t unknown_0x00[0x10]; CapsuleEnds z, x, y; } CapsuleFrame;
_Static_assert(offsetof(CapsuleFrame, x) == 0x30, "CapsuleFrame layout");
_Static_assert(sizeof(CapsuleFrame) == 0x70, "CapsuleFrame layout");

/* 0x00131630: a capsule. With h the height and t = 0.01 * h * 0.5, a slight slant, its ends are
 *     x:   (-0.5 h, t, t)         (0.5 h, -t, -t)
 *     y:   (t, -h - 0.2, t)       (-t, -0.2, -t)
 *     z:   (t, t, 0)              (-t, -t, h) */
static uint32_t capsule_body_shape(const RoundBody *body, uint32_t frame_va)
{
    CapsuleFrame *frame = GUEST(CapsuleFrame, frame_va);
    const float t = *GUEST(const float, CAPSULE_LEAN_VA) * body->height * *GUEST(const float, GAME_FLOAT_HALF_VA);
    const uint8_t axis = body->axis;
    const uint32_t shape = shape_block(CAPSULE_BYTES);
    const float h = body->height, minus_t = 0.0f - t;
    uint32_t radius, ends_va;
    memcpy(&radius, &body->radius, sizeof radius);
    if (axis == CAPSULE_AXIS_Y) {
        ends_va = frame_va + (uint32_t)offsetof(CapsuleFrame, y);
        frame->y.second = (CapsuleEnd){ { minus_t, *GUEST(const float, CAPSULE_TOP_VA), minus_t, 0.0f } };
        frame->y.first = (CapsuleEnd){ { t, (0.0f - h) - *GUEST(const float, CAPSULE_DROP_VA), t, 0.0f } };
    } else if (axis == CAPSULE_AXIS_X) {
        ends_va = frame_va + (uint32_t)offsetof(CapsuleFrame, x);
        frame->x.second = (CapsuleEnd){ { h * *GUEST(const float, GAME_FLOAT_HALF_VA), minus_t, minus_t, 0.0f } };
        frame->x.first = (CapsuleEnd){ { h * *GUEST(const float, MINUS_HALF_VA), t, t, 0.0f } };
    } else {
        ends_va = frame_va + (uint32_t)offsetof(CapsuleFrame, z);
        frame->z.second = (CapsuleEnd){ { minus_t, minus_t, h, 0.0f } };
        frame->z.first = (CapsuleEnd){ { t, t, 0.0f, 0.0f } };
    }
    const uint32_t args[3] = { ends_va + (uint32_t)offsetof(CapsuleEnds, first),
                               ends_va + (uint32_t)offsetof(CapsuleEnds, second), radius };
    return guest_thiscall(CAPSULE_CONSTRUCT_VA, shape, 3, args);
}

/* 0x00134A80: a sphere */
static uint32_t sphere_body_shape(const RoundBody *body)
{
    const uint32_t shape = shape_block(SPHERE_BYTES);
    uint32_t radius;
    memcpy(&radius, &body->radius, sizeof radius);
    return guest_thiscall(SPHERE_CONSTRUCT_VA, shape, 1, &radius);
}

/* 0x00134FB0: a shape with the body's corners. The block has room for eight; nothing here checks that (kept). */
static uint32_t cornered_body_shape(uint32_t body_va)
{
    const uint32_t corners = body_va + (uint32_t)offsetof(CorneredBody, corners);
    return guest_thiscall(CORNERS_CONSTRUCT_VA, shape_block(CORNERS_BYTES), 1, &corners);
}

/* All four: thiscall, no arguments; plain ret; eax = the shape. The first two have a 16-byte aligned
 * frame of 0x1C and 0x6C bytes and a saved register, the others one saved register. */
void contact_glue_box_body_shape(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x20u;
    g_esp = frame;
    g_eax = box_body_shape(GUEST(const BoxBody, g_ecx), frame + 0x10u);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_capsule_body_shape(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x70u;
    g_esp = frame;
    g_eax = capsule_body_shape(GUEST(const RoundBody, g_ecx), frame);
    g_esp = entry;
    guest_return(0);
}

void contact_glue_sphere_body_shape(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = sphere_body_shape(GUEST(const RoundBody, g_ecx));
    g_esp = entry;
    guest_return(0);
}

void contact_glue_cornered_body_shape(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = cornered_body_shape(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* The allocation with its block, which each constructor stays inside; -1 for another manager and where
 * memory_alloc_16_object_writes declines (the heap has to grow). */
static int shape_memory_ranges(GuestRange *out, int max, uint32_t bytes)
{
    if (GUEST(const ShapeMemoryVtable, GUEST_U32(GUEST_U32(SHAPE_MEMORY_VA)))->take != SHAPE_MEMORY_TAKE_VA)
        return -1;
    return memory_alloc_16_object_writes(out, max, 0, bytes + SHAPE_MEMORY_EXTRA);
}

int contact_writes_box_body_shape(GuestRange *out, int max)     { return shape_memory_ranges(out, max, BOX_BYTES); }
int contact_writes_capsule_body_shape(GuestRange *out, int max) { return shape_memory_ranges(out, max, CAPSULE_BYTES); }
int contact_writes_sphere_body_shape(GuestRange *out, int max)  { return shape_memory_ranges(out, max, SPHERE_BYTES); }

/* more corners than the block has room for: -1 */
int contact_writes_cornered_body_shape(GuestRange *out, int max)
{
    if (GUEST(const CorneredBody, g_ecx)->corners.count > CORNERS_MOST)
        return -1;
    return shape_memory_ranges(out, max, CORNERS_BYTES);
}

/* 0x00132B00: join a shape and a second object (named by its part at +0x08) in a new object of the class
 * 0x00237AF4, which takes over the caller's reference to the shape. A second object of 0 is still
 * counted, at address 6 (kept). */
#define SHAPE_PAIR_VTABLE 0x00237AF4u
#define SHAPE_SECOND_PART 8u
typedef struct {
    ShapeHead head;
    uint32_t  user_data;         /* +0x08 */
    uint32_t  shape, second;     /* +0x0C, +0x10 */
} ShapePair;
_Static_assert(sizeof(ShapePair) == 0x14, "ShapePair layout");

static uint32_t shape_pair_make(uint32_t shape, uint32_t second)
{
    const uint32_t pair_va = shape_block((uint32_t)sizeof(ShapePair));
    ShapePair *pair = GUEST(ShapePair, pair_va);
    pair->second = second ? second + SHAPE_SECOND_PART : 0;
    pair->shape = shape;
    pair->head.uses = 1;
    pair->user_data = 0;
    pair->head.vtable = SHAPE_PAIR_VTABLE;
    GUEST(ShapeHead, pair->second)->uses++;
    GUEST(ShapeHead, pair->shape)->uses++;
    simulation_object_release(shape);
    return pair_va;
}

/* registers: the shape in ecx, the second object in edx; plain ret; eax = the pair; three saved registers */
void contact_glue_shape_pair_make(void)
{
    const uint32_t entry = g_esp, shape = g_ecx, second = g_edx;
    g_esp = entry - 0x0Cu;
    g_eax = shape_pair_make(shape, second);
    g_esp = entry;
    guest_return(0);
}

/* The new object and the two counts. The shape would be deleted only if it came with a count of 0, which
 * no constructor leaves: -1. */
int contact_writes_shape_pair_make(GuestRange *out, int max)
{
    const uint32_t uses = (uint32_t)offsetof(ShapeHead, uses);
    if (GUEST(const ShapeHead, g_ecx)->uses == 0)
        return -1;
    int n = shape_memory_ranges(out, max, (uint32_t)sizeof(ShapePair));
    n = add_write_range(out, max, n, g_ecx + uses, sizeof(uint16_t));
    return add_write_range(out, max, n, (g_edx ? g_edx + SHAPE_SECOND_PART : 0) + uses, sizeof(uint16_t));
}

/* ------------------------------------------------ phantom bodies */

/* 0x00129930: construct a phantom body (base class 0x00237540) of a kind, without its phantom: no turn,
 * its place at the origin and an empty list with room for seven. */
#define PHANTOM_BODY_VTABLE      0x00237540u
#define PHANTOM_BODY_PART_VTABLE 0x00237EF4u
#define ORIGIN_VA                0x00278BECu     /* three floats */
#define NO_TURN_VA               0x002509CCu     /* four floats: 0, 0, 0, 1 */
#define PHANTOM_ALLOC_VA         HEAP_ALLOC_16_VA
enum { PHANTOM_INSIDE_CAPACITY = 7 };
typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t simulated;          /* +0x04 */
    uint32_t kind;               /* +0x08 */
    uint32_t unknown_0x0C;
    uint8_t  has_offset;         /* +0x10 */
    uint8_t  unknown_0x11[3];
    uint32_t offset[3];          /* +0x14  floats, as bits */
    uint32_t part_vtable;        /* +0x20  the part that hears what enters and leaves */
    uint32_t phantom;            /* +0x24 */
    uint32_t unknown_0x28;
    uint32_t position[3];        /* +0x2C */
    uint32_t orientation[4];     /* +0x38 */
    uint32_t unknown_0x48;
    uint32_t inside_count, inside_capacity, inside;   /* +0x4C */
    uint32_t unknown_0x58;
} PhantomBody;
_Static_assert(offsetof(PhantomBody, part_vtable) == 0x20, "PhantomBody layout");
_Static_assert(offsetof(PhantomBody, orientation) == 0x38, "PhantomBody layout");
_Static_assert(offsetof(PhantomBody, inside) == 0x54, "PhantomBody layout");
_Static_assert(sizeof(PhantomBody) == 0x5C, "PhantomBody layout");

static void phantom_body_construct(PhantomBody *body, uint32_t kind, uint32_t second)
{
    const uint32_t bytes = PHANTOM_INSIDE_CAPACITY * (uint32_t)sizeof(uint32_t);
    body->vtable = PHANTOM_BODY_VTABLE;
    body->simulated = 0;
    body->kind = kind;
    body->unknown_0x0C = 0;
    body->has_offset = 0;
    memcpy(body->offset, GUEST(const uint32_t, ORIGIN_VA), sizeof body->offset);
    body->part_vtable = PHANTOM_BODY_PART_VTABLE;
    body->phantom = 0;
    body->unknown_0x28 = second;
    memcpy(body->position, GUEST(const uint32_t, ORIGIN_VA), sizeof body->position);
    memcpy(body->orientation, GUEST(const uint32_t, NO_TURN_VA), sizeof body->orientation);
    body->unknown_0x48 = 0;
    body->inside_count = 0;
    body->inside_capacity = PHANTOM_INSIDE_CAPACITY;
    body->inside = guest_thiscall(PHANTOM_ALLOC_VA, second, 1, &bytes);
    body->unknown_0x58 = 0;
}

/* thiscall (kind, a second word); ret 8; eax = the body; two saved registers. The second word is still in
 * ecx when the memory is asked for. */
void contact_glue_phantom_body_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, kind = guest_arg(0), second = guest_arg(1);
    g_esp = entry - 8u;
    phantom_body_construct(GUEST(PhantomBody, self), kind, second);
    g_esp = entry;
    g_eax = self;
    guest_return(8);
}

int contact_writes_phantom_body_construct(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(PhantomBody));
    return memory_alloc_16_writes(out, max, n, PHANTOM_INSIDE_CAPACITY * (uint32_t)sizeof(uint32_t));
}

/* 0x00128E60 (slot +0x8C of the phantom classes): let go of the phantom, as entity_body_release does with
 * an entity: out of the world, the four values noted on it taken back, the reference given up.
 * `out_va`: room for the values taken back, which are not looked at. */
static void phantom_body_release(uint32_t body_va, uint32_t out_va)
{
    static const uint32_t k_keys[4] = { 1, 4, 2, 3 }, k_no[2] = { 0, 0 };
    PhantomBody *body = GUEST(PhantomBody, body_va);
    if (body->phantom) {
        guest_thiscall(game_body_vtable(body_va)->set_in_world, body_va, 2, k_no);
        for (int i = 0; i < 4; i++)
            entity_value_drop(body->phantom, k_keys[i], out_va);
        simulation_object_release(body->phantom);
    }
    body->phantom = 0;
}

/* thiscall; plain ret; a local and two saved registers; no result: what is left in eax is a search's
 * counter or what the last call left */
void contact_glue_phantom_body_release(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x0Cu;
    phantom_body_release(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* 0x0007D390: construct the volume the player and others test places with (vtable 0x0022C7A0): a phantom body
 * of kind 6 with a shape of corners (0x00135110), and what it belongs to. */
#define CORNER_BODY_CONSTRUCT_VA 0x00135110u     /* thiscall (second word) */
#define PLACE_TEST_BODY_VTABLE   0x0022C7A0u
typedef struct { PhantomBody body; uint8_t corners[0x10]; uint32_t owner; } PlaceTestBody;                 /* +0x6C */
_Static_assert(offsetof(PlaceTestBody, owner) == 0x6C, "PlaceTestBody layout");

static void place_test_body_construct(uint32_t body_va, uint32_t owner)
{
    static const uint32_t k_second = 1;
    PlaceTestBody *body = GUEST(PlaceTestBody, body_va);
    guest_thiscall(CORNER_BODY_CONSTRUCT_VA, body_va, 1, &k_second);
    body->owner = owner;
    body->body.vtable = PLACE_TEST_BODY_VTABLE;
    body->body.part_vtable = PHANTOM_BODY_PART_VTABLE;
}

/* thiscall (owner); ret 4; eax = the body; one saved register */
void contact_glue_place_test_body_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, owner = guest_arg(0);
    g_esp = entry - 4u;
    place_test_body_construct(self, owner);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* 0x00135110 writes the phantom body and its room for seven, and the four words of its corners (0x00163C70) */
int contact_writes_place_test_body_construct(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(PlaceTestBody));
    return memory_alloc_16_writes(out, max, n, PHANTOM_INSIDE_CAPACITY * (uint32_t)sizeof(uint32_t));
}

/* 0x00128A40: destroy a box volume (vtable 0x00237460): it becomes the base class, whose destructor
 * (0x00129A40, not readable yet) does the work. */
#define BOX_BODY_VTABLE         0x00237460u
#define PHANTOM_BODY_DESTROY_VA 0x00129A40u      /* thiscall () */

static void box_body_destroy(uint32_t body_va)
{
    PhantomBody *body = GUEST(PhantomBody, body_va);
    body->vtable = BOX_BODY_VTABLE;
    body->part_vtable = PHANTOM_BODY_PART_VTABLE;
    guest_thiscall(PHANTOM_BODY_DESTROY_VA, body_va, 0, NULL);
}

/* thiscall; the destructor is a tail jump with a plain ret; neither caller reads a result */
void contact_glue_box_body_destroy(void)
{
    box_body_destroy(g_ecx);
    guest_return(0);
}

/* 0x00128DE0: is anything inside a phantom body? The phantom is asked with a collector that only
 * notes that it was told of something. */
#define ANY_HIT_VTABLE 0x00237520u
typedef struct { uint32_t vtable; uint8_t was_hit; uint8_t unknown_0x05[3]; } AnyHitCollector;
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t find_touching; } PhantomFindVtable;       /* +0x30  (collector) */
_Static_assert(offsetof(PhantomFindVtable, find_touching) == 0x30, "PhantomFindVtable layout");

static bool phantom_body_touches(const PhantomBody *body, uint32_t collector_va)
{
    AnyHitCollector *collector = GUEST(AnyHitCollector, collector_va);
    const uint32_t phantom = body->phantom;
    collector->vtable = ANY_HIT_VTABLE;
    collector->was_hit = 0;
    guest_thiscall(GUEST(const PhantomFindVtable, GUEST_U32(phantom))->find_touching, phantom, 1, &collector_va);
    return collector->was_hit != 0;
}

/* thiscall; plain ret; the frame is the collector. The answer is al, which is all both callers look at. */
void contact_glue_phantom_body_touches(void)
{
    const uint32_t entry = g_esp, collector = entry - (uint32_t)sizeof(AnyHitCollector);
    g_esp = collector;
    const bool touches = phantom_body_touches(GUEST(const PhantomBody, g_ecx), collector);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (touches ? 1u : 0u);
    guest_return(0);
}

/* ------------------------------------------------ entity bodies */

typedef struct {
    uint8_t  unknown_0x00[0x2C];
    float    inverse_mass;       /* +0x2C */
    uint32_t orientation[4];     /* +0x30  floats, as bits */
    uint8_t  unknown_0x40[0x70];
    uint32_t centre[4];          /* +0xB0 */
} EntityMotion;
_Static_assert(offsetof(EntityMotion, orientation) == 0x30, "EntityMotion layout");
_Static_assert(offsetof(EntityMotion, centre) == 0xB0, "EntityMotion layout");
typedef struct {
    SharedPhysicsObject shared;  /* +0x00 */
    uint8_t  unknown_0x08[0x34];
    uint32_t motion;             /* +0x3C  EntityMotion * */
    uint8_t  unknown_0x40[0x1C];
    uint16_t contact_wait;       /* +0x5C  steps between two messages about a contact */
    uint8_t  unknown_0x5E[2];
    uint32_t listeners;          /* +0x60  pointers */
    int32_t  listener_count;     /* +0x64 */
} MovingEntity;
_Static_assert(offsetof(MovingEntity, motion) == 0x3C, "MovingEntity layout");
_Static_assert(offsetof(MovingEntity, contact_wait) == 0x5C, "MovingEntity layout");
_Static_assert(offsetof(MovingEntity, listener_count) == 0x64, "MovingEntity layout");

static const EntityMotion *entity_motion(uint32_t entity) { return GUEST(const EntityMotion, GUEST(const MovingEntity, entity)->motion); }

/* 1 / the inverse mass; 0 for an inverse of 0, a body too heavy to move */
static float motion_mass(const EntityMotion *motion)
{
    const float inverse = motion->inverse_mass;
    return inverse == 0.0f ? 0.0f : *GUEST(const float, GAME_FLOAT_1_VA) / inverse;
}

/* 0x000755B0: give an entity a velocity: wake the group it sleeps in, then tell its motion. The method is the
 * motion class's slot +0x50, which the callers give (0, 0, 0) to stop what +0x40 of the motion, its linear
 * velocity, says is moving. */
#define ENTITY_GROUP_AWAKE_VA 0x000BAF50u        /* thiscall (where the byte goes) -> that address */
#define ENTITY_GROUP_WAKE_VA  0x000BAF70u        /* thiscall () */
typedef struct { uint8_t unknown_0x00[0x44]; uint32_t group; } GroupedEntity;            /* +0x44  0 for none */
_Static_assert(offsetof(GroupedEntity, group) == 0x44, "GroupedEntity layout");
typedef struct { uint8_t unknown_0x00[0x50]; uint32_t set_velocity; } EntityMotionVtable;                  /* +0x50  (float[4]) */
_Static_assert(offsetof(EntityMotionVtable, set_velocity) == 0x50, "EntityMotionVtable layout");

static void entity_wake_and_set_velocity(uint32_t entity, uint32_t velocity, uint32_t awake_va)
{
    const uint32_t awake = guest_thiscall(ENTITY_GROUP_AWAKE_VA, entity, 1, &awake_va);
    if (!*GUEST(const uint8_t, awake) && GUEST(const GroupedEntity, entity)->group)
        guest_thiscall(ENTITY_GROUP_WAKE_VA, entity, 0, NULL);
    const uint32_t motion = GUEST(const MovingEntity, entity)->motion;
    guest_thiscall(GUEST(const EntityMotionVtable, GUEST_U32(motion))->set_velocity, motion, 1, &velocity);
}

/* thiscall, one argument, ret 4; one local, whose last byte is the answer's, and one saved register; the callers
 * read no result. Those told that a group wakes write what they write: contact_writes_decline. */
void contact_glue_entity_wake_and_set_velocity(void)
{
    const uint32_t entry = g_esp, velocity = guest_arg(0);
    g_esp = entry - 8u;
    entity_wake_and_set_velocity(g_ecx, velocity, entry - 1u);
    g_esp = entry;
    guest_return(4);
}

/* 0x0012C4E0: a body's mass; of one that the game moves, the mass it had before (its motion of then is
 * kept aside); 0 when it has no motion. */
#define ENTITY_SAVED_MOTION_VA 0x000BA420u       /* thiscall () -> the motion kept aside, or 0 */

static float entity_body_mass(uint32_t body_va)
{
    const bool keyframed = (guest_thiscall(game_body_vtable(body_va)->is_keyframed, body_va, 0, NULL) & 0xFFu) != 0;
    const uint32_t entity = GUEST(const EntityBody, body_va)->entity;
    const uint32_t motion = keyframed ? guest_thiscall(ENTITY_SAVED_MOTION_VA, entity, 0, NULL)
                                      : GUEST(const MovingEntity, entity)->motion;
    return motion ? motion_mass(GUEST(const EntityMotion, motion)) : *GUEST(const float, GAME_FLOAT_0_VA);
}

/* thiscall; plain ret; the mass on the x87 stack; a local and a saved register. Nothing is written: the
 * classes' methods only look at the motion's kind. */
void contact_glue_entity_body_mass(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    const float mass = entity_body_mass(g_ecx);
    g_esp = entry;
    guest_return_st0(mass);
    guest_return(0);
}

/* 0x00132770 (slot +0x20 of the entity classes): where the body is, noted in the body: the entity's
 * centre, less the body's own offset turned by its orientation:  p = centre - rotate(offset, q).
 * Without an entity the place noted last is used, and the offset taken off it again (kept). */
#define TURN_VECTOR_VA 0x000D5D30u               /* registers: out, vector; (four floats *) */
typedef struct {
    uint32_t vtable, simulated;  /* +0x00, +0x04 */
    uint32_t unknown_0x08[2];
    uint8_t  has_offset;         /* +0x10 */
    uint8_t  unknown_0x11[3];
    uint32_t offset[3];          /* +0x14 */
    uint32_t entity;             /* +0x20 */
    uint32_t unknown_0x24;
    uint32_t position[3];        /* +0x28 */
    uint32_t orientation[4];     /* +0x34  refreshed by the method that gives it */
} PlacedBody;
_Static_assert(offsetof(PlacedBody, offset) == 0x14, "PlacedBody layout");
_Static_assert(offsetof(PlacedBody, position) == 0x28, "PlacedBody layout");
_Static_assert(offsetof(PlacedBody, orientation) == 0x34, "PlacedBody layout");

/* `turned_va`: room for the turned offset; returns the address of the position */
static uint32_t entity_body_place(uint32_t body_va, uint32_t turned_va)
{
    PlacedBody *body = GUEST(PlacedBody, body_va);
    const uint32_t position = body_va + (uint32_t)offsetof(PlacedBody, position);
    if (body->entity)
        memcpy(body->position, entity_motion(body->entity)->centre, sizeof body->position);
    if (body->has_offset) {
        const uint32_t orientation = guest_thiscall(game_body_vtable(body_va)->orientation, body_va, 0, NULL);
        guest_call(TURN_VECTOR_VA, turned_va, body_va + (uint32_t)offsetof(PlacedBody, offset), 1, &orientation);
        guest_call(SWEEP_SUBTRACT_VA, position, position, 1, &turned_va);
    }
    return position;
}

/* thiscall; plain ret; eax = the position; the 16-byte aligned frame is 0x1C bytes and a saved register,
 * the turned offset 0x10 bytes into it */
void contact_glue_entity_body_place(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x20u;
    g_esp = frame;
    g_eax = entity_body_place(g_ecx, frame + 0x10u);
    g_esp = entry;
    guest_return(0);
}

/* the position, and the orientation: all six classes with this method have 0x00133220 for it */
int contact_writes_entity_body_place(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PlacedBody, position),
                           (uint32_t)(sizeof(PlacedBody) - offsetof(PlacedBody, position)));
}

/* 0x00133270: destroy the common part of the entity classes: let go of the entity and become the base class. */
#define ENTITY_BODY_VTABLE     0x00237B20u
#define ENTITY_BODY_RELEASE_VA 0x001329E0u       /* thiscall () */

static void entity_body_destroy(uint32_t body_va)
{
    EntityBody *body = GUEST(EntityBody, body_va);
    body->vtable = ENTITY_BODY_VTABLE;
    guest_thiscall(ENTITY_BODY_RELEASE_VA, body_va, 0, NULL);
    body->vtable = GAME_BODY_BASE_VTABLE;
}

/* thiscall; plain ret; one saved register; no caller reads a result */
void contact_glue_entity_body_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    entity_body_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0012AAE0 (slot +0x54 of every class): set the collision filter from its three parts, packed by the
 * table of collision layers (0x00136330): (b << 6 | c & 63) << 5 | the number of the layer named a. */
#define LAYER_TABLE_GET_VA   0x00132050u         /* () -> the table */
#define FILTER_PACK_VA       0x00136330u         /* thiscall (three words) -> the filter word */
#define CLASSES_HIT_VA       0x00136220u         /* thiscall (string) -> a bit for each class named */

static void body_set_filter_parts(uint32_t body_va, const uint32_t parts[3])
{
    const GameBodyVtable *methods = game_body_vtable(body_va);
    const uint32_t table = guest_thiscall(LAYER_TABLE_GET_VA, 0, 0, NULL);
    const uint32_t filter = guest_thiscall(FILTER_PACK_VA, table, 3, parts);
    guest_thiscall(methods->set_filter, body_va, 1, &filter);
}

/* thiscall, three arguments; ret 0xC; two saved registers. The method leaves no result. */
void contact_glue_body_set_filter_parts(void)
{
    const uint32_t entry = g_esp, parts[3] = { guest_arg(0), guest_arg(1), guest_arg(2) };
    g_esp = entry - 8u;
    body_set_filter_parts(g_ecx, parts);
    g_esp = entry;
    guest_return(0x0C);
}

/* 0x001324F0 (slot +0x94 of the entity classes): make the body, with the classes it hits given as a string
 * of their letters. The other four arguments are passed on. */
typedef struct { uint32_t first, second, classes, fourth, fifth; } BodyMakeArguments;

static void body_make_with_classes(uint32_t body_va, BodyMakeArguments a)
{
    const GameBodyVtable *methods = game_body_vtable(body_va);
    const uint32_t table = guest_thiscall(LAYER_TABLE_GET_VA, 0, 0, NULL);
    const uint32_t mask = guest_thiscall(CLASSES_HIT_VA, table, 1, &a.classes);
    const uint32_t args[5] = { a.first, a.second, mask, a.fourth, a.fifth };
    guest_thiscall(methods->make, body_va, 5, args);
}

/* thiscall, five arguments; ret 0x14; two saved registers */
void contact_glue_body_make_with_classes(void)
{
    const uint32_t entry = g_esp;
    const BodyMakeArguments a = { guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3), guest_arg(4) };
    g_esp = entry - 8u;
    body_make_with_classes(g_ecx, a);
    g_esp = entry;
    guest_return(0x14);
}

/* 0x00136CD0: a character's body (class 0x00238180) forgets the shapes it uses and lets go of its entity. */
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0x88]; uint32_t used; } CharacterBody;   /* +0x8C */
_Static_assert(offsetof(CharacterBody, used) == 0x8C, "CharacterBody layout");

static void character_body_clear(uint32_t body_va)
{
    const GameBodyVtable *methods = game_body_vtable(body_va);
    GUEST(CharacterBody, body_va)->used = 0;
    guest_thiscall(methods->release, body_va, 0, NULL);
}

/* thiscall; the method is a tail jump with a plain ret; neither caller reads a result */
void contact_glue_character_body_clear(void)
{
    character_body_clear(g_ecx);
    guest_return(0);
}

/* ------------------------------------------------ a limb: a body object over someone else's entity
 *
 * Class 0x002377C8. The part from +0x24 on is laid out unlike the other entity bodies' (PlacedBody). */
#define LIMB_VTABLE 0x002377C8u
#define LIMB_ATTRIBUTE_ITSELF 4u                 /* the entity's attribute that names its body object */
typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t simulated;          /* +0x04  the entity again */
    uint8_t  unknown_0x08[0x18];
    uint32_t entity;             /* +0x20  MovingEntity * */
    uint16_t contact_wait;       /* +0x24 */
    uint8_t  unknown_0x26[2];
    float    mass;               /* +0x28 */
    uint32_t position[3];        /* +0x2C  floats, as bits */
    uint32_t orientation[4];     /* +0x38 */
    uint32_t listener;           /* +0x48  the first of the entity's */
} Limb;
_Static_assert(offsetof(Limb, entity) == 0x20, "Limb layout");
_Static_assert(offsetof(Limb, mass) == 0x28, "Limb layout");
_Static_assert(offsetof(Limb, orientation) == 0x38, "Limb layout");
_Static_assert(offsetof(Limb, listener) == 0x48, "Limb layout");

static bool limb_answers(uint32_t limb_va, uint32_t method)
{
    return (guest_thiscall(method, limb_va, 0, NULL) & 0xFFu) != 0;
}

/* 0x0012CE60: put a limb over an entity: the old one's reference is given up, the new one's taken, and
 * what the limb keeps is read off it: the listener, the mass (1 when it does not move by itself), where
 * it is and how it is turned. The limb's contact wait goes to the entity. */
static void limb_set_entity(uint32_t limb_va, uint32_t entity)
{
    Limb *limb = GUEST(Limb, limb_va);
    if (entity == limb->entity)
        return;
    if (limb->entity)
        simulation_object_release(limb->entity);
    limb->entity = entity;
    limb->simulated = entity;
    if (!entity)
        return;
    GUEST(MovingEntity, entity)->shared.uses++;
    limb->listener = 0;
    const MovingEntity *own = GUEST(const MovingEntity, limb->entity);
    if (own->listener_count > 0)
        limb->listener = GUEST_U32(own->listeners);
    const bool moved = limb_answers(limb_va, game_body_vtable(limb_va)->is_keyframed)
                       || limb_answers(limb_va, game_body_vtable(limb_va)->is_fixed);
    limb->mass = moved ? *GUEST(const float, GAME_FLOAT_1_VA) : motion_mass(entity_motion(limb->entity));
    GUEST(MovingEntity, limb->entity)->contact_wait = limb->contact_wait;
    memcpy(limb->position, entity_motion(limb->entity)->centre, sizeof limb->position);
    memcpy(limb->orientation, entity_motion(limb->entity)->orientation, sizeof limb->orientation);
}

/* thiscall (entity); ret 4; two saved registers; no caller reads a result */
void contact_glue_limb_set_entity(void)
{
    const uint32_t entry = g_esp, entity = guest_arg(0);
    g_esp = entry - 8u;
    limb_set_entity(g_ecx, entity);
    g_esp = entry;
    guest_return(4);
}

/* 0x0012C6F0: destroy a limb. The entity leaves the world only when this limb is the one it names as its
 * body object: many limbs are made for a moment over an entity that has another. */
static void limb_destroy(uint32_t limb_va)
{
    static const uint32_t k_itself = LIMB_ATTRIBUTE_ITSELF, k_no[2] = { 0, 0 };
    Limb *limb = GUEST(Limb, limb_va);
    const GameBodyVtable *class_methods = GUEST(const GameBodyVtable, LIMB_VTABLE);
    limb->vtable = LIMB_VTABLE;
    if (limb->entity) {
        if (guest_thiscall(class_methods->attribute, limb_va, 1, &k_itself) == limb_va)
            guest_thiscall(game_body_vtable(limb_va)->set_in_world, limb_va, 2, k_no);
        simulation_object_release(limb->entity);
    }
    limb->entity = 0;
    limb->vtable = GAME_BODY_BASE_VTABLE;
}

/* thiscall; plain ret; one saved register; no caller reads a result */
void contact_glue_limb_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    limb_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* ------------------------------------------------ what stands in for a thing in the simulation
 *
 * A character or a ragdoll has a stand-in object (vtables 0x00235CA8 and 0x002371E0, 0x002376E8,
 * 0x00237FA8; ragdolls 0x00237368, 0x00237880, 0x00237C18) that hands calls on to its bodies. */
#define SET_MASS_VA             0x001325B0u      /* thiscall (mass) */
#define SET_VELOCITY_VA         0x00075880u      /* thiscall (three floats *) */
#define LIMB_SET_VELOCITY_VA    0x0012CF70u      /* thiscall (three floats *) */
#define LIMB_SET_SPIN_VA        0x0012D0D0u      /* thiscall (three floats *) */
#define BODY_SET_OWNER_LAYER_VA 0x001376B0u      /* thiscall (owner, layer name) */
#define STEP_SECONDS_VA         0x00132140u      /* () -> on the x87 */
#define SCALE_VECTOR_VA         0x000D4A10u      /* registers: out, vector; (factor) */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x14];
    uint32_t body;               /* +0x18 */
    uint32_t second_body;        /* +0x1C  0x00235CA8 and 0x002371E0 only; may be 0 */
} StandIn;
_Static_assert(offsetof(StandIn, body) == 0x18, "StandIn layout");
typedef struct { uint8_t unknown_0x00[0x90]; uint32_t set_velocity; } StandInVtable;    /* +0x90  (three floats *) */
_Static_assert(offsetof(StandInVtable, set_velocity) == 0x90, "StandInVtable layout");

static bool body_is_made(uint32_t body) { return GUEST(const PlacedBody, body)->simulated != 0; }

/* 0x00124870 (slot +0x24): the character's body gets a mass, once it is made. */
static void stand_in_set_mass(const StandIn *stand_in, uint32_t mass_bits)
{
    if (body_is_made(stand_in->body))
        guest_thiscall(SET_MASS_VA, stand_in->body, 1, &mass_bits);
}

/* 0x00125020 (slot +0x90): the same with a velocity. */
static void stand_in_set_velocity(const StandIn *stand_in, uint32_t velocity)
{
    if (body_is_made(stand_in->body))
        guest_thiscall(SET_VELOCITY_VA, stand_in->body, 1, &velocity);
}

/* 0x00135A20, 0x00135A40 (slots +0x90, +0x98 of 0x00237FA8): the velocity and the spin of a limb. */
static void limb_stand_in_set_velocity(const StandIn *stand_in, uint32_t velocity)
{
    guest_thiscall(LIMB_SET_VELOCITY_VA, stand_in->body, 1, &velocity);
}

static void limb_stand_in_set_spin(const StandIn *stand_in, uint32_t spin)
{
    guest_thiscall(LIMB_SET_SPIN_VA, stand_in->body, 1, &spin);
}

/* All four: thiscall, one argument, handed on by a tail jump whose target pops it: ret 4; no result. */
void contact_glue_stand_in_set_mass(void)          { stand_in_set_mass(GUEST(const StandIn, g_ecx), guest_arg(0)); guest_return(4); }
void contact_glue_stand_in_set_velocity(void)      { stand_in_set_velocity(GUEST(const StandIn, g_ecx), guest_arg(0)); guest_return(4); }
void contact_glue_limb_stand_in_set_velocity(void) { limb_stand_in_set_velocity(GUEST(const StandIn, g_ecx), guest_arg(0)); guest_return(4); }
void contact_glue_limb_stand_in_set_spin(void)     { limb_stand_in_set_spin(GUEST(const StandIn, g_ecx), guest_arg(0)); guest_return(4); }

/* 0x00124A70, 0x00124AA0, 0x00124B30 (slots +0x34, +0x1C, +0x20): the filter group, an attribute, the
 * attribute 2: for both bodies, the first one once it is made. */
static void stand_in_set_filter_group(const StandIn *stand_in, uint32_t group)
{
    const uint32_t body = stand_in->body;
    if (body_is_made(body))
        guest_thiscall(game_body_vtable(body)->set_filter_group, body, 1, &group);
    const uint32_t second = stand_in->second_body;
    if (second)
        guest_thiscall(game_body_vtable(second)->set_filter_group, second, 1, &group);
}

static void stand_in_set_attribute(const StandIn *stand_in, uint32_t value, uint32_t key)
{
    const uint32_t body = stand_in->body, args[2] = { value, key };
    if (body_is_made(body))
        guest_thiscall(game_body_vtable(body)->set_attribute, body, 2, args);
    const uint32_t second = stand_in->second_body;
    if (second)
        guest_thiscall(game_body_vtable(second)->set_attribute, second, 2, args);
}

static void stand_in_set_attribute_2(const StandIn *stand_in, uint32_t value)
{
    const uint32_t body = stand_in->body;
    if (body_is_made(body))
        guest_thiscall(game_body_vtable(body)->set_attribute_2, body, 1, &value);
    const uint32_t second = stand_in->second_body;
    if (second)
        guest_thiscall(game_body_vtable(second)->set_attribute_2, second, 1, &value);
}

/* thiscall (one argument); ret 4; two saved registers; no result */
void contact_glue_stand_in_set_filter_group(void)
{
    const uint32_t entry = g_esp, group = guest_arg(0);
    g_esp = entry - 8u;
    stand_in_set_filter_group(GUEST(const StandIn, g_ecx), group);
    g_esp = entry;
    guest_return(4);
}

/* thiscall (value, key); ret 8; three saved registers; no result */
void contact_glue_stand_in_set_attribute(void)
{
    const uint32_t entry = g_esp, value = guest_arg(0), key = guest_arg(1);
    g_esp = entry - 0x0Cu;
    stand_in_set_attribute(GUEST(const StandIn, g_ecx), value, key);
    g_esp = entry;
    guest_return(8);
}

/* as the first */
void contact_glue_stand_in_set_attribute_2(void)
{
    const uint32_t entry = g_esp, value = guest_arg(0);
    g_esp = entry - 8u;
    stand_in_set_attribute_2(GUEST(const StandIn, g_ecx), value);
    g_esp = entry;
    guest_return(4);
}

/* 0x0012B690 (slot +0x18 of 0x002376E8): hand the owner and the layer on to the plain routine. */
static void proxy_set_owner_layer(uint32_t proxy, uint32_t owner, uint32_t layer)
{
    const uint32_t args[2] = { owner, layer };
    guest_thiscall(BODY_SET_OWNER_LAYER_VA, proxy, 2, args);
}

/* a tail jump whose target pops both arguments: ret 8 */
void contact_glue_proxy_set_owner_layer(void)
{
    proxy_set_owner_layer(g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}

/* 0x0012B3D0 (slot +0x48 of 0x002376E8): bring the character to a place: at once, or with the speed that
 * takes it there in one step:  v = (place - position) * (1 / step). */
typedef struct { uint32_t velocity[3], position[3]; } ProxyMoveFrame;          /* floats, as bits */
_Static_assert(offsetof(ProxyMoveFrame, position) == 0x0C, "ProxyMoveFrame layout");

/* `factor`: where the original keeps the factor */
static void proxy_move_to(uint32_t proxy_va, uint32_t place, bool at_once, uint32_t frame_va, float *factor)
{
    const uint32_t body = GUEST(const StandIn, proxy_va)->body;
    if (at_once) {
        guest_thiscall(game_body_vtable(body)->set_position, body, 1, &place);
        return;
    }
    const uint32_t velocity = frame_va + (uint32_t)offsetof(ProxyMoveFrame, velocity);
    const uint32_t position = frame_va + (uint32_t)offsetof(ProxyMoveFrame, position);
    uint32_t bits;
    memcpy(GUEST(ProxyMoveFrame, frame_va)->velocity, GUEST(const uint32_t, place), 3 * sizeof(uint32_t));
    guest_thiscall(game_body_vtable(body)->get_position, body, 1, &position);
    guest_call(SWEEP_SUBTRACT_VA, velocity, velocity, 1, &position);
    guest_call(STEP_SECONDS_VA, velocity, velocity, 0, NULL);
    *factor = (float)x87_div(*GUEST(const float, GAME_FLOAT_1_VA), guest_pop_st0());
    memcpy(&bits, factor, sizeof bits);
    guest_call(SCALE_VECTOR_VA, velocity, velocity, 1, &bits);
    guest_thiscall(GUEST(const StandInVtable, GUEST_U32(proxy_va))->set_velocity, proxy_va, 1, &velocity);
}

/* thiscall (three floats *, a dword whose low byte counts); ret 8; no result. The frame is the two vectors
 * and a saved register; the factor is kept in the second argument's slot. */
void contact_glue_proxy_move_to(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(ProxyMoveFrame);
    const uint32_t place = guest_arg(0);
    const bool at_once = (guest_arg(1) & 0xFFu) != 0;
    g_esp = frame - 4u;
    proxy_move_to(g_ecx, place, at_once, frame, GUEST(float, entry + 8u));
    g_esp = entry;
    guest_return(8);
}

/* A ragdoll is one body while it stands and a list of limbs once it has fallen apart. */
typedef struct {
    uint8_t  unknown_0x00[0x58];
    uint32_t whole;              /* +0x58  0: use the limbs */
    uint8_t  unknown_0x5C[0x2C];
    uint32_t limbs;              /* +0x88  pointers */
    uint32_t limb_count;         /* +0x8C */
} RagdollBodies;
_Static_assert(offsetof(RagdollBodies, whole) == 0x58, "RagdollBodies layout");
_Static_assert(offsetof(RagdollBodies, limb_count) == 0x8C, "RagdollBodies layout");
#define ATTRIBUTE_OWNER 1u

/* 0x0012E960 (slot +0x18 of the ragdolls): the owner and the collision layer, for the body or each limb.
 * The body is found again between the two calls. */
static void body_at_set_owner_layer(uint32_t place, uint32_t owner, uint32_t layer)
{
    const uint32_t args[2] = { owner, ATTRIBUTE_OWNER };
    guest_thiscall(game_body_vtable(GUEST_U32(place))->set_attribute, GUEST_U32(place), 2, args);
    guest_thiscall(game_body_vtable(GUEST_U32(place))->set_layer, GUEST_U32(place), 1, &layer);
}

static uint32_t ragdoll_limbs_end(const RagdollBodies *bodies) { return bodies->limbs + bodies->limb_count * (uint32_t)sizeof(uint32_t); }

static void ragdoll_set_owner_layer(uint32_t ragdoll_va, uint32_t owner, uint32_t layer)
{
    const RagdollBodies *bodies = GUEST(const RagdollBodies, ragdoll_va);
    if (bodies->whole) {
        body_at_set_owner_layer(ragdoll_va + (uint32_t)offsetof(RagdollBodies, whole), owner, layer);
        return;
    }
    for (uint32_t limb = bodies->limbs; limb != ragdoll_limbs_end(bodies); limb += (uint32_t)sizeof(uint32_t))
        body_at_set_owner_layer(limb, owner, layer);
}

/* thiscall (owner, layer name); ret 8; no result; one saved register, or four in the loop over the limbs */
void contact_glue_ragdoll_set_owner_layer(void)
{
    const uint32_t entry = g_esp, owner = guest_arg(0), layer = guest_arg(1);
    g_esp = entry - 0x10u;
    ragdoll_set_owner_layer(g_ecx, owner, layer);
    g_esp = entry;
    guest_return(8);
}

/* 0x0012EE70 (slot +0x44 of the ragdolls): is it in the world? Its body, or its first limb, says. */
static uint32_t ragdoll_is_in_world(const RagdollBodies *bodies)
{
    const uint32_t body = bodies->whole ? bodies->whole : GUEST_U32(bodies->limbs);
    return guest_thiscall(game_body_vtable(body)->is_in_world, body, 0, NULL);
}

/* thiscall; a tail jump with a plain ret; eax is the method's: al the answer, above it what the method
 * left (0x0012AED0 of the entity bodies and the limbs loads eax itself). Nothing is written. */
void contact_glue_ragdoll_is_in_world(void)
{
    g_eax = ragdoll_is_in_world(GUEST(const RagdollBodies, g_ecx));
    guest_return(0);
}

/* ------------------------------------------------ this step's contacts: one contact, and the list's end */

/* 0x00134920: fill in a contact from the two sides and the point of the simulation: where, the normal, the
 * gap, both game objects (each known by its outermost side), the shapes' user data and the speed. */
#define SIDE_OBJECT_VA 0x00133E80u               /* thiscall () -> game object */
typedef struct {
    uint32_t shape;              /* +0x00 */
    uint16_t shape_key;          /* +0x04 */
    uint8_t  unknown_0x06[6];
    uint32_t parent;             /* +0x0C  the side this one is part of, or 0 */
} NestedSide;
_Static_assert(offsetof(NestedSide, parent) == 0x0C, "NestedSide layout");
typedef struct { uint32_t position[3], gap, normal[4]; } SimulationContactPoint;       /* floats, as bits */
_Static_assert(offsetof(SimulationContactPoint, normal) == 0x10, "SimulationContactPoint layout");

static uint32_t outermost_side(uint32_t side)
{
    while (GUEST(const NestedSide, side)->parent)
        side = GUEST(const NestedSide, side)->parent;
    return side;
}

static uint32_t side_user_data(uint32_t side)
{
    return GUEST(const ShapeWithData, GUEST(const NestedSide, side)->shape)->user_data;
}

static void contact_event_fill(uint32_t event_va, uint32_t first, uint32_t second, uint32_t point_va)
{
    ContactEvent *event = GUEST(ContactEvent, event_va);
    ContactPlace *place = GUEST(ContactPlace, event_va);
    const SimulationContactPoint *point = GUEST(const SimulationContactPoint, point_va);
    event->body[0] = guest_thiscall(SIDE_OBJECT_VA, outermost_side(first), 0, NULL);
    event->body[1] = guest_thiscall(SIDE_OBJECT_VA, outermost_side(second), 0, NULL);
    memcpy(place->normal, point->normal, sizeof place->normal);
    memcpy(place->position, point->position, sizeof place->position);
    memcpy(&place->gap, &point->gap, sizeof place->gap);
    event->unknown_0x24 = GUEST(const NestedSide, second)->shape_key;
    event->unknown_0x28[0] = side_user_data(first);
    event->unknown_0x28[1] = side_user_data(second);
    const uint32_t args[4] = { outermost_side(first), outermost_side(second), point_va,
                               point_va + (uint32_t)offsetof(SimulationContactPoint, normal) };
    guest_thiscall(RELATIVE_SPEED_VA, event_va, 4, args);
}

/* thiscall (side, side, point); ret 0xC; eax = the contact; four saved registers */
void contact_glue_contact_event_fill(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t first = guest_arg(0), second = guest_arg(1), point = guest_arg(2);
    g_esp = entry - 0x10u;
    contact_event_fill(self, first, second, point);
    g_esp = entry;
    g_eax = self;
    guest_return(0x0C);
}

int contact_writes_contact_event_fill(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(ContactEvent));
}

/* 0x001346F0: destroy the list of this step's contacts: empty its four arrays, kept in place, then the
 * base class (0x00133E00, not readable yet). */
#define CONTACT_LIST_VTABLE         0x00237D4Cu
#define CONTACT_LIST_VTABLE_0x04    0x00237D3Cu
#define CONTACT_LIST_VTABLE_0x08    0x00237D0Cu
#define INLINE_DWORDS_ERASE_VA      0x00133F50u  /* thiscall (first, last) */
#define INLINE_CONTACTS_ERASE_VA    0x00133FB0u  /* thiscall (first, last) */
#define CONTACT_LIST_BASE_DESTROY_VA 0x00133E00u /* thiscall () */
typedef struct { int32_t count; uint32_t item[1]; } InlineArray;                       /* +0x04 */
typedef struct {
    uint32_t     vtable, vtable_0x04, vtable_0x08;
    uint8_t      unknown_0x0C[8];
    int32_t      contact_count;                  /* +0x0014 */
    ContactEvent contact[LISTENER_CONTACTS];     /* +0x0018 */
    int32_t      later_count;                    /* +0x3818 */
    int32_t      later[50];
    int32_t      count_0x38E4;                   /* +0x38E4 */
    uint32_t     item_0x38E8[100];
    int32_t      count_0x3A78;                   /* +0x3A78 */
} ContactListParts;
_Static_assert(offsetof(ContactListParts, later_count) == 0x3818, "ContactListParts layout");
_Static_assert(offsetof(ContactListParts, count_0x38E4) == 0x38E4, "ContactListParts layout");
_Static_assert(offsetof(ContactListParts, count_0x3A78) == 0x3A78, "ContactListParts layout");

static void inline_array_empty(uint32_t array_va, uint32_t item_bytes, uint32_t erase_va)
{
    const uint32_t first = array_va + (uint32_t)offsetof(InlineArray, item);
    const uint32_t all[2] = { first, first + (uint32_t)GUEST(const InlineArray, array_va)->count * item_bytes };
    guest_thiscall(erase_va, array_va, 2, all);
}

static void contact_list_empty(uint32_t list_va)
{
    const uint32_t dword = (uint32_t)sizeof(uint32_t);
    ContactListParts *list = GUEST(ContactListParts, list_va);
    list->vtable = CONTACT_LIST_VTABLE;
    list->vtable_0x04 = CONTACT_LIST_VTABLE_0x04;
    list->vtable_0x08 = CONTACT_LIST_VTABLE_0x08;
    inline_array_empty(list_va + (uint32_t)offsetof(ContactListParts, count_0x3A78), dword, INLINE_DWORDS_ERASE_VA);
    inline_array_empty(list_va + (uint32_t)offsetof(ContactListParts, count_0x38E4), dword, INLINE_DWORDS_ERASE_VA);
    inline_array_empty(list_va + (uint32_t)offsetof(ContactListParts, later_count), dword, INLINE_DWORDS_ERASE_VA);
    inline_array_empty(list_va + (uint32_t)offsetof(ContactListParts, contact_count), (uint32_t)sizeof(ContactEvent),
                       INLINE_CONTACTS_ERASE_VA);
}

static void contact_list_destroy_base(uint32_t list_va) { guest_thiscall(CONTACT_LIST_BASE_DESTROY_VA, list_va, 0, NULL); }

/* thiscall; two saved registers, gone again when the base's destructor is jumped to; neither caller reads
 * a result */
void contact_glue_contact_list_destroy(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 8u;
    contact_list_empty(self);
    g_esp = entry;
    contact_list_destroy_base(self);
    guest_return(0);
}

/* ------------------------------------------------ the end of the level's physics
 *
 * 0x0005D3F0 takes the level's objects down; these three of its steps are the physics. */
#define RAGDOLL_KEEPER_VA       0x00286880u      /* -> RagdollKeeper (memory.c) */
#define SIMULATION_CLOSE_VA     0x0025A828u      /* holds a routine's address: () */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t delete_self; } RagdollKeeperVtable;       /* +0x24  (1: free it) */
_Static_assert(offsetof(RagdollKeeperVtable, delete_self) == 0x24, "RagdollKeeperVtable layout");

/* 0x00132180: the keeper of the ragdolls */
static void ragdoll_keeper_delete(void)
{
    static const uint32_t k_free_it = 1;
    const uint32_t keeper = GUEST_U32(RAGDOLL_KEEPER_VA);
    if (keeper)
        guest_thiscall(GUEST(const RagdollKeeperVtable, GUEST_U32(keeper))->delete_self, keeper, 1, &k_free_it);
    *GUEST(uint32_t, RAGDOLL_KEEPER_VA) = 0;
}

/* no arguments; plain ret; the caller reads no result */
void contact_glue_ragdoll_keeper_delete(void)
{
    ragdoll_keeper_delete();
    guest_return(0);
}

/* 0x00133E50: the list of contacts, counted by its part at +0x08. There is no test for a missing one. */
#define CONTACT_LIST_COUNTED_PART 8u
static void contact_list_release(void)
{
    simulation_object_release(GUEST_U32(CONTACT_LIST_VA) + CONTACT_LIST_COUNTED_PART);
    *GUEST(uint32_t, CONTACT_LIST_VA) = 0;
}

/* as above */
void contact_glue_contact_list_release(void)
{
    contact_list_release();
    guest_return(0);
}

/* 0x00131AE0: destroy the object behind 0x00286884, which steps the simulation: its layer table and the
 * things it shares go first, then its memory, and the simulation's library is closed. */
typedef struct {
    uint32_t world;              /* +0x00  shared; may be 0 */
    uint32_t shared_0x04;        /* +0x04  shared */
    uint32_t owned_0x08;         /* +0x08  this object's own; may be 0 */
    uint32_t layers;             /* +0x0C  shared; may be 0 */
    float    step_seconds;       /* +0x10 */
    uint8_t  unknown_0x14;
    uint8_t  owns_memory;        /* +0x15 */
    uint8_t  unknown_0x16[2];
    uint32_t memory;             /* +0x18 */
} SimulationOwner;
_Static_assert(offsetof(SimulationOwner, owns_memory) == 0x15, "SimulationOwner layout");
_Static_assert(offsetof(SimulationOwner, memory) == 0x18, "SimulationOwner layout");

static void simulation_owner_empty(const SimulationOwner *owner)
{
    static const uint32_t k_free_it = 1;
    if (owner->owned_0x08)
        guest_thiscall(GUEST(const SharedPhysicsObjectVtable, GUEST_U32(owner->owned_0x08))->delete_self,
                       owner->owned_0x08, 1, &k_free_it);
    simulation_object_release(owner->shared_0x04);
    if (owner->layers)
        simulation_object_release(owner->layers);
    if (owner->world)
        simulation_object_release(owner->world);
    if (owner->owns_memory)
        game_free(owner->memory);
}

static void simulation_close(void) { guest_thiscall(GUEST_U32(SIMULATION_CLOSE_VA), 0, 0, NULL); }

/* thiscall; one saved register, gone again at the last call, a tail jump with a plain ret; the caller reads
 * no result */
void contact_glue_simulation_owner_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    simulation_owner_empty(GUEST(const SimulationOwner, g_ecx));
    g_esp = entry;
    simulation_close();
    guest_return(0);
}

/* 0x00131B50: give the scripts their "Ragdoll" table (SetPoolSizes, SetGenericPoolSizes). */
#define RAGDOLL_TABLE_NAME_VA 0x00237ACCu        /* "Ragdoll" */
#define RAGDOLL_TABLE_OPEN_VA 0x00125A60u        /* registers: script state, name */

static void ragdoll_table_open(uint32_t script)
{
    guest_call(RAGDOLL_TABLE_OPEN_VA, script, RAGDOLL_TABLE_NAME_VA, 0, NULL);
}

/* the script state in ecx; a tail jump with a plain ret; the caller reads no result */
void contact_glue_ragdoll_table_open(void)
{
    ragdoll_table_open(g_ecx);
    guest_return(0);
}


/* The simulated world's groups of bodies. A group is asleep or awake and has a place in one of two lists; the
 * bodies that never move are all in one more, which has no place. */
#define WORLD_WAKE_ISLAND_VA       0x000BC2F0u    /* thiscall (island) */
#define WORLD_NOTE_JOIN_VA         0x000BC730u    /* thiscall (body, body): their groups are to be made one */
#define WORLD_DROP_OBJECT_VA       0x000BB970u    /* thiscall (object) */
#define ISLAND_BODY_REMOVE_VA      0x000C3A30u    /* thiscall (body) */
#define ISLAND_CONSTRAINT_ADD_VA   0x000C46A0u    /* thiscall (constraint) */
#define ISLAND_ACTION_ADD_VA       0x000C4710u    /* thiscall (action) */
#define ENTITY_LISTS_CLOSE_UP_VA   0x000BBC50u    /* thiscall () */
#define TELL_CONSTRAINT_ADDED_VA   0x000C5A50u    /* cdecl (world, constraint) */
#define TELL_CONSTRAINT_REMOVED_VA 0x000C5AC0u    /* cdecl (world, constraint) */
#define TELL_ACTION_ADDED_VA       0x000C57B0u    /* cdecl (world, action) */
#define WORD_LIST_DOUBLE_VA        0x000B9FA0u    /* cdecl (list, element size): room for twice as many */
enum { ISLAND_WITHOUT_PLACE = -1 };
typedef struct {
    uint8_t  unknown_0x00[0x24];
    int32_t  place;              /* +0x24  in the world's list; -1: the group of what never moves */
    uint8_t  unknown_0x28;
    uint8_t  awake;              /* +0x29 */
} IslandStanding;
typedef struct {
    uint8_t        unknown_0x000[8];
    SimulationList awake;        /* +0x008  SimulationIsland *[] */
    SimulationList asleep;       /* +0x014 */
    uint8_t        unknown_0x020[0x0C];
    uint32_t       fixed_island; /* +0x02C */
    uint8_t        unknown_0x030[0xCC];
    SimulationList leaving;      /* +0x0FC  constraints to take out when the world is open again */
    uint8_t        unknown_0x108[0x0C];
    SimulationList entities;     /* +0x114  whose lists of listeners have holes to close */
    uint8_t        unknown_0x120[0x0C];
    uint8_t        closed;       /* +0x12C  1: in the middle of a step */
} IslandWorld;
typedef struct { uint8_t unknown_0x00[8]; uint32_t world; } BodyOfWorld;                /* +0x08 */
_Static_assert(offsetof(IslandStanding, awake) == 0x29, "IslandStanding layout");
_Static_assert(offsetof(IslandWorld, fixed_island) == 0x2C, "IslandWorld layout");
_Static_assert(offsetof(IslandWorld, leaving) == 0xFC, "IslandWorld layout");
_Static_assert(offsetof(IslandWorld, entities) == 0x114, "IslandWorld layout");
_Static_assert(offsetof(IslandWorld, closed) == 0x12C, "IslandWorld layout");

static uint32_t body_island(uint32_t body) { return GUEST(const SimulationBody, body)->island; }

static bool island_has_place(uint32_t island)
{
    return GUEST(const IslandStanding, island)->place != ISLAND_WITHOUT_PLACE;
}

static void island_wake_if_asleep(uint32_t world, uint32_t island)
{
    if (!GUEST(const IslandStanding, island)->awake)
        guest_thiscall(WORLD_WAKE_ISLAND_VA, world, 1, &island);
}

static void shared_object_let_go(uint32_t object)
{
    static const uint32_t k_free_it = 1;
    SharedPhysicsObject *shared = GUEST(SharedPhysicsObject, object);
    if (--shared->uses == 0)
        guest_thiscall(GUEST(const SharedPhysicsObjectVtable, shared->vtable)->delete_self, object, 1, &k_free_it);
}

/* 0x000BAF70: a body is made to move again: the world forgets it as one of its noted objects, and its group,
 * if asleep, wakes. Nothing for a body in no world. */
static void body_activate(uint32_t body)
{
    const uint32_t world = GUEST(const BodyOfWorld, body)->world;
    if (!world)
        return;
    guest_thiscall(WORLD_DROP_OBJECT_VA, world, 1, &body);
    const uint32_t island = body_island(body);
    if (!GUEST(const IslandStanding, island)->awake && island_has_place(island))
        guest_thiscall(WORLD_WAKE_ISLAND_VA, GUEST(const BodyOfWorld, body)->world, 1, &island);
}

/* thiscall; plain ret; one saved register; no caller reads a result. Listeners hear of the group that wakes:
 * contact_writes_decline. */
void contact_glue_body_activate(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    body_activate(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000BC040: a body leaves the world: it is taken out of its group; a group left empty goes too, the last of
 * its list taking its place. Then the entities noted meanwhile close up their lists and are let go. */
static void island_list_take_out(SimulationList *list, const IslandStanding *island)
{
    uint32_t *islands = GUEST(uint32_t, list->block);
    islands[island->place] = islands[list->count - 1];
    const int32_t place = island->place;
    GUEST(IslandStanding, GUEST(const uint32_t, list->block)[place])->place = place;
    list->count--;
}

static void world_entities_close_up(IslandWorld *world)
{
    for (int32_t i = 0; i < world->entities.count; i++) {
        guest_thiscall(ENTITY_LISTS_CLOSE_UP_VA, GUEST(const uint32_t, world->entities.block)[i], 0, NULL);
        shared_object_let_go(GUEST(const uint32_t, world->entities.block)[i]);
    }
    world->entities.count = 0;
}

static void world_body_take_out(uint32_t world_va, uint32_t body)
{
    static const uint32_t k_free_it = 1;
    IslandWorld *world = GUEST(IslandWorld, world_va);
    const uint32_t island = body_island(body);
    GUEST(BodyOfWorld, body)->world = 0;
    guest_thiscall(ISLAND_BODY_REMOVE_VA, island, 1, &body);
    if (island_has_place(island) && GUEST(const SimulationIsland, island)->bodies.count == 0) {
        const IslandStanding *standing = GUEST(const IslandStanding, island);
        island_list_take_out(standing->awake ? &world->awake : &world->asleep, standing);
        guest_thiscall(GUEST(const SimulationIslandVtable, GUEST_U32(island))->delete_self, island, 1, &k_free_it);
    }
    world_entities_close_up(world);
}

/* thiscall (body); ret 4; two saved registers; neither caller reads a result. The group and the entities are
 * freed through their classes: contact_writes_decline. */
void contact_glue_world_body_take_out(void)
{
    const uint32_t entry = g_esp, body = guest_arg(0);
    g_esp = entry - 8u;
    world_body_take_out(g_ecx, body);
    g_esp = entry;
    guest_return(4);
}

/* 0x000BC110: take a constraint out of the world. In the middle of a step it is only noted, with a reference,
 * and the answer is 0. */
static void constraint_note_leaving(uint32_t leaving_va, uint32_t constraint)
{
    SimulationList *leaving = GUEST(SimulationList, leaving_va);
    if (leaving->count == (int32_t)(leaving->capacity & ~LIST_NOT_OWN)) {
        const uint32_t args[2] = { leaving_va, (uint32_t)sizeof(uint32_t) };
        guest_call(WORD_LIST_DOUBLE_VA, 0, 0, 2, args);
    }
    GUEST(uint32_t, leaving->block)[leaving->count] = constraint;
    leaving->count++;
    GUEST(SimulationConstraint, constraint)->uses++;
}

static bool world_constraint_take_out(uint32_t world_va, uint32_t constraint)
{
    IslandWorld *world = GUEST(IslandWorld, world_va);
    if (world->closed == 1) {
        constraint_note_leaving(world_va + (uint32_t)offsetof(IslandWorld, leaving), constraint);
        return false;
    }
    const uint32_t *body = GUEST(const SimulationConstraint, constraint)->body;
    uint32_t island = body_island(body[0]);
    if (!island_has_place(island))
        island = body_island(body[1]);
    const uint32_t told[2] = { world_va, constraint };
    guest_call(TELL_CONSTRAINT_REMOVED_VA, 0, 0, 2, told);
    guest_thiscall(GUEST(const SimulationIslandVtable, GUEST_U32(island))->constraint_left, island, 1, &constraint);
    return true;
}

/* thiscall (answer *, constraint); ret 8; up to two saved registers; eax = where the answer went. The world's
 * listeners are of many classes: contact_writes_decline. */
void contact_glue_world_constraint_take_out(void)
{
    const uint32_t entry = g_esp, answer = guest_arg(0), constraint = guest_arg(1);
    g_esp = entry - 8u;
    *GUEST(uint8_t, answer) = world_constraint_take_out(g_ecx, constraint);
    g_esp = entry;
    g_eax = answer;
    guest_return(8);
}

/* 0x000BC780: put a constraint in the world: in the group of its first body, or of the second when the first
 * never moves; two groups that move are to become one. The group wakes. */
static void world_constraint_add(uint32_t world, uint32_t constraint)
{
    const uint32_t *body = GUEST(const SimulationConstraint, constraint)->body;
    const uint32_t first = body_island(body[0]), second = body_island(body[1]);
    const uint32_t fixed = GUEST(const IslandWorld, world)->fixed_island;
    const uint32_t island = first == fixed ? second : first;
    if (first != fixed && second != fixed && first != second)
        guest_thiscall(WORLD_NOTE_JOIN_VA, world, 2, body);
    guest_thiscall(ISLAND_CONSTRAINT_ADD_VA, island, 1, &constraint);
    island_wake_if_asleep(world, island);
    const uint32_t told[2] = { world, constraint };
    guest_call(TELL_CONSTRAINT_ADDED_VA, 0, 0, 2, told);
}

/* thiscall (constraint); ret 4; four saved registers; eax = the constraint. contact_writes_decline, as above. */
void contact_glue_world_constraint_add(void)
{
    const uint32_t entry = g_esp, constraint = guest_arg(0);
    g_esp = entry - 0x10u;
    world_constraint_add(g_ecx, constraint);
    g_esp = entry;
    g_eax = constraint;
    guest_return(4);
}

/* 0x000BD600: put an action (something that acts on bodies at every step) in the world, with a reference: in
 * the group of the first of its bodies that moves, which wakes; the groups of the others are to join it. */
#define WORLD_ACTION_HANDLER_VA 0x001AB3B8u
enum { WORLD_ACTION_ROOM = 4 };
typedef struct { SimulationList bodies; uint32_t room[WORLD_ACTION_ROOM]; } WorldActionBodies;          /* +0x0C */
typedef struct { uint32_t vtable; uint16_t bytes, uses; uint32_t unknown_0x08, world; } WorldAction;    /* +0x0C */
_Static_assert(sizeof(WorldActionBodies) == 0x1C, "WorldActionBodies layout");
_Static_assert(offsetof(WorldAction, world) == 0x0C, "WorldAction layout");

/* `first`: the body whose group has the action, 0 when none has it yet. Returns it. */
static uint32_t world_action_take_body(uint32_t world, uint32_t action, uint32_t first, uint32_t body)
{
    const uint32_t island = body_island(body);
    if (!island_has_place(island))
        return first;
    if (!first) {
        guest_thiscall(ISLAND_ACTION_ADD_VA, island, 1, &action);
        island_wake_if_asleep(world, island);
        return body;
    }
    if (body_island(first) != island) {
        const uint32_t pair[2] = { first, body };
        guest_thiscall(WORLD_NOTE_JOIN_VA, world, 2, pair);
    }
    return first;
}

static void world_action_bodies_free(const SimulationList *bodies)
{
    if (bodies->capacity & LIST_NOT_OWN)
        return;
    const uint32_t args[3] = { bodies->block, bodies->capacity * (uint32_t)sizeof(uint32_t), ACTION_BODIES_TAG };
    const uint32_t manager = GUEST_U32(PHYSICS_MEMORY_VA);
    guest_thiscall(GUEST(const PhysicsMemoryVtable, GUEST_U32(manager))->release, manager, 3, args);
}

/* `work_va`: room for the list of bodies. Returns how many bodies it went through. */
static int32_t world_action_add(uint32_t world, uint32_t action_va, uint32_t work_va)
{
    WorldAction *action = GUEST(WorldAction, action_va);
    SimulationList *bodies = &GUEST(WorldActionBodies, work_va)->bodies;
    uint32_t first = 0;
    int32_t i = 0;
    action->uses++;
    bodies->block = work_va + (uint32_t)offsetof(WorldActionBodies, room);
    bodies->count = 0;
    bodies->capacity = LIST_NOT_OWN | WORLD_ACTION_ROOM;
    guest_thiscall(GUEST(const JoiningActionVtable, action->vtable)->get_bodies, action_va, 1, &work_va);
    action->world = world;
    for (; i < bodies->count; i++)
        first = world_action_take_body(world, action_va, first, GUEST(const uint32_t, bodies->block)[i]);
    const uint32_t told[2] = { world, action_va };
    guest_call(TELL_ACTION_ADDED_VA, 0, 0, 2, told);
    world_action_bodies_free(bodies);
    return i;
}

/* thiscall (action); ret 4; eax = the action. The frame: an exception record, linked into the thread's chain
 * meanwhile, the list of bodies with room for four, up to four saved registers. The argument's slot is the
 * original's counter. contact_writes_decline: listeners again. */
void contact_glue_world_action_add(void)
{
    const uint32_t entry = g_esp, action = guest_arg(0), chain = GUEST_U32(g_fs_base), counter_va = entry + 4u;
    GUEST_U32(entry - 0x04u) = 0;
    GUEST_U32(entry - 0x08u) = WORLD_ACTION_HANDLER_VA;
    GUEST_U32(entry - 0x0Cu) = chain;
    GUEST_U32(g_fs_base) = entry - 0x0Cu;
    g_esp = entry - 0x38u;
    GUEST_U32(counter_va) = (uint32_t)world_action_add(g_ecx, action, entry - 0x28u);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    g_eax = action;
    guest_return(4);
}

/* 0x000C6C90 (from 0x000C6D40): construct the contact between two bodies: the constraint inside it (+0x10)
 * starts empty and takes the two bodies. */
#define BODY_CONTACT_VTABLE       0x002320E0u
#define BODY_CONTACT_HANDLER_VA   0x001ABA03u
#define CONTACT_CONSTRAINT_NEW_VA 0x000C7BE0u     /* thiscall () */
#define CONSTRAINT_FIRST_BODY_VA  0x000C7DE0u     /* thiscall (body) */
#define CONSTRAINT_SECOND_BODY_VA 0x000C7E30u     /* thiscall (body) */
#define BODY_CONTACT_CONSTRAINT   0x10u           /* BodyContact: the ContactConstraint inside */

static void body_contact_construct(uint32_t self, uint32_t world, const uint32_t *bodies, uint32_t frame_state_va)
{
    BodyContact *contact = GUEST(BodyContact, self);
    const uint32_t constraint = self + BODY_CONTACT_CONSTRAINT;
    GUEST_U32(self) = BODY_CONTACT_VTABLE;
    guest_thiscall(CONTACT_CONSTRAINT_NEW_VA, constraint, 0, NULL);
    GUEST_U32(frame_state_va) = 1;                /* from here on an exception destroys the constraint too */
    contact->world = world;
    guest_thiscall(CONSTRAINT_FIRST_BODY_VA, constraint, 1, &bodies[0]);
    guest_thiscall(CONSTRAINT_SECOND_BODY_VA, constraint, 1, &bodies[1]);
    contact->steps_to_telling = 1;
}

/* thiscall (world, body, body); ret 0xC; eax = the object. The frame: an exception record, the object, two
 * saved registers. The bodies' lists of constraints grow: contact_writes_decline. */
void contact_glue_body_contact_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, world = guest_arg(0), chain = GUEST_U32(g_fs_base);
    const uint32_t bodies[2] = { guest_arg(1), guest_arg(2) };
    GUEST_U32(entry - 0x04u) = 0;
    GUEST_U32(entry - 0x08u) = BODY_CONTACT_HANDLER_VA;
    GUEST_U32(entry - 0x0Cu) = chain;
    GUEST_U32(entry - 0x10u) = self;
    GUEST_U32(g_fs_base) = entry - 0x0Cu;
    g_esp = entry - 0x18u;
    body_contact_construct(self, world, bodies, entry - 4u);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    g_eax = self;
    guest_return(12);
}

/* 0x000C6DB0 (through a table of functions): are two things left alone by each other: 1 when either of their
 * bodies never moves or is moved by hand (its motion says 6). */
enum { MOTION_KIND_BY_HAND = 6 };
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t get_kind; } KindMotionVtable;                      /* +0x18 */
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t motion; uint8_t fixed; } KindMotionBody;           /* +0x3C */
_Static_assert(offsetof(KindMotionVtable, get_kind) == 0x18, "KindMotionVtable layout");
_Static_assert(offsetof(KindMotionBody, fixed) == 0x40, "KindMotionBody layout");

static bool body_moved_by_hand(const KindMotionBody *body)
{
    return guest_thiscall(GUEST(const KindMotionVtable, GUEST_U32(body->motion))->get_kind, body->motion, 0, NULL)
           == MOTION_KIND_BY_HAND;
}

static bool things_leave_alone(const LinkedOwner *a, const LinkedOwner *b)
{
    const KindMotionBody *first = GUEST(const KindMotionBody, a->body), *second = GUEST(const KindMotionBody, b->body);
    return first->fixed || second->fixed || body_moved_by_hand(first) || body_moved_by_hand(second);
}

/* a member function without use of its object (answer *, thing, thing); ret 0xC; one saved register; eax =
 * where the answer went */
void contact_glue_things_leave_alone(void)
{
    const uint32_t entry = g_esp, answer = guest_arg(0);
    const LinkedOwner *a = GUEST(const LinkedOwner, guest_arg(1)), *b = GUEST(const LinkedOwner, guest_arg(2));
    g_esp = entry - 4u;
    *GUEST(uint8_t, answer) = things_leave_alone(a, b);
    g_esp = entry;
    g_eax = answer;
    guest_return(12);
}

int contact_writes_things_leave_alone(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(uint8_t));     /* the motions' methods write nothing */
}

/* 0x000C7D20 (vtable 0x0023290C, the part of a contact constraint at +8 that hears of its bodies): a body goes:
 * the constraint leaves its group, if it is in one. */
static void constraint_leave_island(uint32_t constraint, uint32_t constraint_at)
{
    const uint32_t island = GUEST(const SimulationConstraint, constraint)->island;
    if (!island)
        return;
    GUEST_U32(constraint_at) = constraint;
    guest_thiscall(GUEST(const SimulationIslandVtable, GUEST_U32(island))->constraint_left, island, 1, &constraint);
}

/* thiscall (body, not read); ret 4, or a jump to the group's method, which also takes one argument: the
 * constraint, put in the slot of the one given. No result. contact_writes_decline. */
void contact_glue_constraint_leave_island(void)
{
    constraint_leave_island(g_ecx - (uint32_t)offsetof(SimulationConstraint, listener), g_esp + 4u);
    guest_return(4);
}

/* 0x000C7A60 (from 0x000C6500): the constraint between two touching bodies gets one more point: the solver is
 * told what it needs (the first two needed as much as they do when they go, 0x000C7870, and 0xB0 plus 0x30
 * for each point before it), a record is added at the end of one list, and its state goes to the same number
 * in the other. */
#define CONTACT_POINT_ADDED      6u               /* two of the bits at +0x50 */
#define CONTACT_PLACE_TAKE_VA    0x000C7A00u      /* thiscall (point): the first free place now names it */
typedef struct {
    uint8_t        unknown_0x00[0x20];
    SimulationList places;       /* +0x20  uint8_t[] */
    uint8_t        unknown_0x2C[8];
    SimulationList kept;         /* +0x34  KeptContactPoint[] */
    uint8_t        unknown_0x40[0x50];
    SimulationList points;       /* +0x90  ContactPointState[] */
} ContactPointLists;
_Static_assert(offsetof(ContactPointLists, kept) == 0x34, "ContactPointLists layout");
_Static_assert(offsetof(ContactPointLists, points) == offsetof(ContactConstraint, points), "ContactPointLists layout");

static void contact_list_reserve(uint32_t list_va, int32_t count, uint32_t element_bytes)
{
    const SimulationList *list = GUEST(const SimulationList, list_va);
    const int32_t capacity = (int32_t)(list->capacity & ~LIST_NOT_OWN), twice = (int32_t)((uint32_t)capacity * 2u);
    if (capacity >= count)
        return;
    const uint32_t args[3] = { list_va, (uint32_t)(count < twice ? twice : count), element_bytes };
    guest_call(PLACE_PAIRS_RESERVE_VA, 0, 0, 3, args);
}

/* Returns the address of the new state, at `number`. */
static uint32_t contact_point_state_insert(uint32_t points_va, int32_t number)
{
    SimulationList *points = GUEST(SimulationList, points_va);
    const int32_t last = points->count;
    contact_list_reserve(points_va, last + 1, (uint32_t)sizeof(ContactPointState));
    ContactPointState *state = GUEST(ContactPointState, points->block);
    for (int32_t i = last; i > number; i--)
        state[i] = state[i - 1];
    points->count = last + 1;
    state[number].unknown_0x00[0] = 0;
    state[number].unknown_0x00[1] = 0;
    state[number].unknown_0x18 = number > 0 && state[number - 1].unknown_0x18 == 0;
    return points->block + (uint32_t)number * (uint32_t)sizeof(ContactPointState);
}

/* `needs_va`: room for what the point needs. Returns the place (the callee's result). */
static uint32_t contact_point_add(uint32_t contact_va, uint32_t needs_va, uint32_t *kept_at, uint32_t *state_at)
{
    ContactConstraint *contact = GUEST(ContactConstraint, contact_va);
    ContactPointLists *lists = GUEST(ContactPointLists, contact_va);
    const bool second = contact->point_count == 1;
    const uint32_t rows = (uint32_t)contact->point_count * 0x30u + 0xB0u;
    *GUEST(SolverNeeds, needs_va) = second ? (SolverNeeds){ { rows, 0x50, 8, 2 } } : (SolverNeeds){ { rows, 0x30, 4, 1 } };
    const uint32_t args[2] = { contact_va, needs_va }, island = contact->island;
    guest_thiscall(GUEST(const SimulationIslandVtable, GUEST_U32(island))->needs_add, island, 2, args);
    contact->flags |= CONTACT_POINT_ADDED;

    const int32_t number = lists->kept.count;
    contact_list_reserve(contact_va + (uint32_t)offsetof(ContactPointLists, kept), number + 1, (uint32_t)sizeof(KeptContactPoint));
    lists->kept.count = number + 1;
    const uint32_t kept = lists->kept.block + (uint32_t)number * (uint32_t)sizeof(KeptContactPoint);
    const uint32_t state = contact_point_state_insert(contact_va + (uint32_t)offsetof(ContactPointLists, points), number);
    *kept_at = kept;
    *state_at = state;
    const uint32_t point = (uint32_t)number;
    return guest_thiscall(CONTACT_PLACE_TAKE_VA, contact_va + (uint32_t)offsetof(ContactPointLists, places), 1, &point);
}

/* thiscall (KeptContactPoint **, ContactPointState **); ret 8; nine words of its own and four saved registers;
 * eax = the place. The lists may move to new blocks: contact_writes_decline. */
void contact_glue_contact_point_add(void)
{
    const uint32_t entry = g_esp;
    uint32_t *kept_at = GUEST(uint32_t, guest_arg(0)), *state_at = GUEST(uint32_t, guest_arg(1));
    g_esp = entry - 0x34u;
    const uint32_t place = contact_point_add(g_ecx, entry - 0x10u, kept_at, state_at);
    g_esp = entry;
    g_eax = place;
    guest_return(8);
}

/* 0x000C4750 (vtable of the part of a group at +0x1C): two things came near each other. While the group goes
 * through its pairs in order (0x000C3B20 is the other half), the new pair goes in at its place, unless it is
 * there already. The group of a body from outside wakes and is to join this one, or, if it is not being
 * stepped now, keeps the pair for later. What works on the pair comes from two tables, by a small number of
 * each body and by the kinds of the two shapes. */
#define ISLAND_PAIR_WAIT_VA 0x000C4600u           /* thiscall (LinkedPair *) */
enum { PAIR_TAKER_ROW = 8, PAIR_AGENT_ROW = 32 };
typedef struct {
    uint32_t unknown_0x00[3];
    uint32_t taker_maker[PAIR_TAKER_ROW * PAIR_TAKER_ROW];                     /* +0x00C  by the bodies' numbers */
    uint8_t  unknown_0x10C[0x80];
    uint32_t agent_maker[PAIR_AGENT_ROW * PAIR_AGENT_ROW];                     /* +0x18C  by the shapes' kinds */
} PairMakers;
typedef struct { uint8_t unknown_0x00[0x7C]; uint32_t makers_at; } MakingListener;     /* +0x7C  -> PairMakers * */
typedef struct { uint8_t unknown_0x00[4]; uint32_t make; } TakerMakerVtable;           /* +0x04  (thing, thing, makers) */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t get_kind; } KindShapeVtable;     /* +0x14 */
typedef struct { uint32_t shape; uint8_t unknown_0x04[0x1C]; uint32_t body; } ShapedThing;                /* +0x20 */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t world; uint8_t unknown_0x24[0x0C]; uint8_t stepped; } PairIsland;
typedef struct { uint8_t unknown_0x00[0x48]; int8_t number; } NumberedBody;            /* +0x48 */
typedef struct { uint8_t unknown_0x00[0x250]; uint32_t filter; } FilteringWorld;       /* +0x250 */
typedef struct { uint8_t unknown_0x00[4]; uint32_t passes; } PairFilterVtable;         /* +0x04  (answer *, thing, thing) */
_Static_assert(offsetof(PairMakers, agent_maker) == 0x18C, "PairMakers layout");
_Static_assert(offsetof(ShapedThing, body) == offsetof(LinkedOwner, body), "ShapedThing layout");
_Static_assert(offsetof(PairIsland, stepped) == 0x30, "PairIsland layout");
_Static_assert(offsetof(NumberedBody, number) == 0x48, "NumberedBody layout");

/* moves the pass on to the new pair's place; true when the pair is there already */
static bool island_pass_seek(IslandPairListener *pass, const SimulationIsland *island, const LinkedPair *pair)
{
    while (pass->next < pass->end && pair_comes_before(GUEST(const StepBodyPair, pass->next)->linked, pair)) {
        *GUEST(StepBodyPair, pass->kept) = *GUEST(const StepBodyPair, pass->next);
        pass->next += (uint32_t)sizeof(StepBodyPair);
        pass->kept += (uint32_t)sizeof(StepBodyPair);
    }
    return island->pairs.count != 0 && pass->next != pass->end
           && pair_is(GUEST(const StepBodyPair, pass->next)->linked, pair);
}

/* Bodies of two groups: true when the other group keeps the pair for later. */
static bool island_pair_from_outside(uint32_t island_va, const uint32_t *body, uint32_t pair_va)
{
    const uint32_t first = body_island(body[0]), second = body_island(body[1]);
    if (first == second)
        return false;
    const uint32_t other = first == island_va ? second : first, world_at = island_va + (uint32_t)offsetof(PairIsland, world);
    if (island_has_place(other))
        island_wake_if_asleep(GUEST_U32(world_at), other);
    if (!GUEST(const PairIsland, other)->stepped) {
        guest_thiscall(ISLAND_PAIR_WAIT_VA, other, 1, &pair_va);
        return true;
    }
    if (!GUEST(const SimulationBody, body[0])->fixed && !GUEST(const SimulationBody, body[1])->fixed)
        guest_thiscall(WORLD_NOTE_JOIN_VA, GUEST_U32(world_at), 2, body);
    return false;
}

static uint32_t thing_shape_kind(uint32_t thing)
{
    const uint32_t shape = GUEST(const ShapedThing, thing)->shape;
    return guest_thiscall(GUEST(const KindShapeVtable, GUEST_U32(shape))->get_kind, shape, 0, NULL);
}

/* Returns the taker; `makers_slot`: where the original keeps the tables' address meanwhile. */
static uint32_t pair_agent_make(uint32_t makers_at_va, const uint32_t *thing, const uint32_t *body, StepBodyPair *entry,
                                uint32_t *makers_slot)
{
    const uint32_t row = (uint32_t)(int32_t)GUEST(const NumberedBody, body[0])->number;
    const uint32_t column = (uint32_t)(int32_t)GUEST(const NumberedBody, body[1])->number;
    uint32_t makers_at = GUEST_U32(makers_at_va);
    const uint32_t maker = GUEST(const PairMakers, GUEST_U32(makers_at))->taker_maker[row * PAIR_TAKER_ROW + column];
    const uint32_t made_for[3] = { thing[0], thing[1], makers_at };
    const uint32_t taker = guest_thiscall(GUEST(const TakerMakerVtable, GUEST_U32(maker))->make, maker, 3, made_for);
    makers_at = GUEST_U32(makers_at_va);
    const uint32_t makers = GUEST_U32(makers_at);
    *makers_slot = makers;
    const uint32_t first = thing_shape_kind(thing[0]), second = thing_shape_kind(thing[1]);
    const uint32_t args[4] = { thing[0], thing[1], makers_at, taker };
    entry->agent = guest_call(GUEST(const PairMakers, makers)->agent_maker[first * PAIR_AGENT_ROW + second], 0, 0, 4, args);
    return taker;
}

static bool body_does_not_answer(uint32_t body_va)
{
    const KindMotionBody *body = GUEST(const KindMotionBody, body_va);
    return body_moved_by_hand(body) || body->fixed;
}

/* The pair's last word: 0 when the world's filter lets the two push each other, -1 when it does not or
 * neither can be pushed. `slot_va`: the second body, then the filter's answer. */
static uint32_t pair_push_word(uint32_t world_va, const uint32_t *thing, uint32_t slot_va)
{
    const uint32_t first = GUEST(const ShapedThing, thing[0])->body, second = GUEST(const ShapedThing, thing[1])->body;
    GUEST_U32(slot_va) = second;
    if (body_does_not_answer(first) && body_does_not_answer(second))
        return UINT32_MAX;
    const uint32_t filter = GUEST(const FilteringWorld, world_va)->filter, args[3] = { slot_va, thing[0], thing[1] };
    const uint32_t answer = guest_thiscall(GUEST(const PairFilterVtable, GUEST_U32(filter))->passes, filter, 3, args);
    return *GUEST(const uint8_t, answer) ? 0u : UINT32_MAX;
}

static void island_pair_entered(uint32_t listener_va, uint32_t pair_va, uint32_t slot_va)
{
    const uint32_t island_va = listener_va - (uint32_t)offsetof(SimulationIsland, pair_listener);
    const LinkedPair *pair = GUEST(const LinkedPair, pair_va);
    IslandPairListener *pass = GUEST(IslandPairListener, listener_va);
    if (island_pass_seek(pass, GUEST(const SimulationIsland, island_va), pair))
        return;
    StepBodyPair *entry = GUEST(StepBodyPair, pass->kept);
    const uint32_t thing[2] = { pair->linked[0] - PAIR_LINK_OFFSET, pair->linked[1] - PAIR_LINK_OFFSET };   /* never 0 here */
    entry->linked[0] = thing[0] + PAIR_LINK_OFFSET;
    entry->linked[1] = thing[1] + PAIR_LINK_OFFSET;
    const uint32_t body[2] = { GUEST(const ShapedThing, thing[0])->body, GUEST(const ShapedThing, thing[1])->body };
    if (island_pair_from_outside(island_va, body, pair_va))
        return;
    const uint32_t makers_at_va = listener_va + (uint32_t)offsetof(MakingListener, makers_at);
    const uint32_t taker = pair_agent_make(makers_at_va, thing, body, entry, GUEST(uint32_t, slot_va));
    if (entry->agent && GUEST(const StepAgent, entry->agent)->second) {
        entry->unknown_0x0C = pair_push_word(GUEST(const PairIsland, island_va)->world, thing, slot_va);
    } else {
        entry->agent = 0;
        guest_thiscall(GUEST(const LeavingTakerVtable, GUEST_U32(taker))->leave, taker, 0, NULL);
    }
    pass->kept += (uint32_t)sizeof(StepBodyPair);
}

/* thiscall (LinkedPair *); ret 4; three words of its own and four saved registers; no result. The argument's
 * slot is used again (pair_agent_make, pair_push_word). The agents are allocated: contact_writes_decline. */
void contact_glue_island_pair_entered(void)
{
    const uint32_t entry = g_esp, pair = guest_arg(0);
    g_esp = entry - 0x1Cu;
    island_pair_entered(g_ecx, pair, entry + 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x000BDF70 (from 0x000BE260, two groups become one): put the pairs of one group among those of another, both
 * in the order of the things' numbers; a pair that both have stays once and the second one's agent goes. The
 * first list's pairs are first copied to a scratch array. */
#define PAIR_SCRATCH_CONSTRUCT_VA 0x000BCCE0u     /* thiscall (count) */
#define PAIR_SCRATCH_DESTROY_VA   0x000BCD70u     /* thiscall () */
#define PAIRS_MERGE_HANDLER_VA    0x001AB478u
typedef struct {
    uint32_t vtable, unknown_0x04;
    uint32_t cursor;             /* +0x08  the next free byte */
    int32_t  left;               /* +0x0C */
    uint32_t chunk;              /* +0x10 */
    uint32_t start;              /* +0x14 */
} PairScratchManager;
typedef struct { int32_t old, more, out, twice; } PairMerge;    /* how far each list is, and pairs found in both */
_Static_assert(offsetof(PairScratchManager, start) == 0x14, "PairScratchManager layout");

static const StepBodyPair *step_pair_at(const SimulationList *list, int32_t i)
{
    return &GUEST(const StepBodyPair, list->block)[i];
}

static bool step_pair_before(const StepBodyPair *a, const StepBodyPair *b)
{
    const LinkedPair other = { { b->linked[0], b->linked[1] } };
    return pair_comes_before(a->linked, &other);
}

static bool step_pair_same(const StepBodyPair *a, const StepBodyPair *b)
{
    const LinkedPair other = { { b->linked[0], b->linked[1] } };
    return pair_is(a->linked, &other);
}

static void step_pair_list_reserve(uint32_t list_va, int32_t count)
{
    contact_list_reserve(list_va, count, (uint32_t)sizeof(StepBodyPair));
}

static void step_pairs_copy(SimulationList *to, const SimulationList *from)
{
    for (int32_t i = 0; i < from->count; i++)
        GUEST(StepBodyPair, to->block)[i] = *step_pair_at(from, i);
}

static PairMerge step_pairs_interleave(const SimulationList *list, const SimulationList *old, const SimulationList *more)
{
    PairMerge at = { 0, 0, 0, 0 };
    while (at.old < old->count && at.more < more->count) {
        const StepBodyPair *a = step_pair_at(old, at.old), *b = step_pair_at(more, at.more);
        StepBodyPair *out = &GUEST(StepBodyPair, list->block)[at.out];
        if (step_pair_before(a, b)) {
            *out = *a;
            at.old++;
            at.out++;
        } else if (step_pair_same(a, b)) {
            pair_agent_leave(b->agent);
            at.more++;
            at.twice++;
        } else {
            *out = *b;
            at.more++;
            at.out++;
        }
    }
    return at;
}

static void step_pairs_rest(const SimulationList *list, int32_t out, const SimulationList *from, int32_t i)
{
    for (; i < from->count; i++, out++)
        GUEST(StepBodyPair, list->block)[out] = *step_pair_at(from, i);
}

/* `scratch_va`: room for the scratch array */
static void step_pairs_merge(uint32_t list_va, const SimulationList *more, uint32_t scratch_va)
{
    SimulationList *list = GUEST(SimulationList, list_va), *old = GUEST(SimulationList, scratch_va);
    const uint32_t wanted = (uint32_t)list->count;
    guest_thiscall(PAIR_SCRATCH_CONSTRUCT_VA, scratch_va, 1, &wanted);
    const int32_t count = list->count;
    step_pair_list_reserve(scratch_va, count);
    old->count = count;
    step_pairs_copy(old, list);
    const int32_t both = more->count + list->count;
    step_pair_list_reserve(list_va, both);
    list->count = both;

    const PairMerge at = step_pairs_interleave(list, old, more);
    const int32_t merged = old->count - at.twice + more->count;
    step_pair_list_reserve(list_va, merged);
    list->count = merged;
    if (at.old == old->count)
        step_pairs_rest(list, at.out, more, at.more);
    else
        step_pairs_rest(list, at.out, old, at.old);
    guest_thiscall(PAIR_SCRATCH_DESTROY_VA, scratch_va, 0, NULL);
}

/* esi = the first list, one cdecl argument, the second; plain ret; no result. The frame: an exception record,
 * the scratch array, six more words, three saved registers. */
void contact_glue_step_pairs_merge(void)
{
    const uint32_t entry = g_esp, list = g_esi, more = guest_arg(0), chain = GUEST_U32(g_fs_base);
    GUEST_U32(entry - 0x04u) = 0;
    GUEST_U32(entry - 0x08u) = PAIRS_MERGE_HANDLER_VA;
    GUEST_U32(entry - 0x0Cu) = chain;
    GUEST_U32(g_fs_base) = entry - 0x0Cu;
    g_esp = entry - 0x44u;
    step_pairs_merge(list, GUEST(const SimulationList, more), entry - 0x20u);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}

static bool step_pairs_have_same(const SimulationList *list, const SimulationList *more)
{
    int32_t i = 0, j = 0;
    while (i < list->count && j < more->count) {
        const StepBodyPair *a = step_pair_at(list, i), *b = step_pair_at(more, j);
        if (step_pair_before(a, b))
            i++;
        else if (step_pair_same(a, b))
            return true;
        else
            j++;
    }
    return false;
}

/* The list and its block, the scratch stack's words and the part of it the copy lies in. -1 when the list has
 * to move to a larger block, the scratch stack to another chunk, or a pair is in both (its agent is freed). */
int contact_writes_step_pairs_merge(GuestRange *out, int max)
{
    const SimulationList *list = GUEST(const SimulationList, g_esi), *more = GUEST(const SimulationList, guest_arg(0));
    const uint32_t manager_va = GUEST_U32(PHYSICS_MEMORY_VA);
    const PairScratchManager *manager = GUEST(const PairScratchManager, manager_va);
    const int32_t both = list->count + more->count;
    const uint32_t copied = (uint32_t)list->count * (uint32_t)sizeof(StepBodyPair);
    if ((int32_t)(list->capacity & ~LIST_NOT_OWN) < both || (int32_t)copied > manager->left)
        return -1;
    if (copied && (manager->start == 0 || manager->start == manager->cursor))
        return -1;                                    /* the first piece of a chunk: giving it back frees the chunk */
    if (step_pairs_have_same(list, more))
        return -1;
    int n = add_write_range(out, max, 0, g_esi, sizeof(SimulationList));
    n = add_write_range(out, max, n, manager_va + (uint32_t)offsetof(PairScratchManager, cursor), 2 * sizeof(uint32_t));
    if (both)
        n = add_write_range(out, max, n, list->block, (uint32_t)both * (uint32_t)sizeof(StepBodyPair));
    return copied ? add_write_range(out, max, n, manager->cursor, copied) : n;
}


/* 0x00124820: a character's stand-in (vtable 0x002371E0; StandIn, above) gives up its body, if that has been made,
 * and its second one. */
#define CHARACTER_BODY_CLEAR_VA   0x00136CD0u    /* thiscall () */
#define STAND_IN_BASE_DESTROY_VA  0x00137690u    /* thiscall () */
#define CHARACTER_STAND_IN_VTABLE 0x002371E0u
typedef struct { uint8_t unknown_0x00[8]; uint32_t delete_object; } HeldBodyVtable;       /* +0x08  (free it too) */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t unknown_0x14; } StandInWithBody;    /* cleared with the body */
_Static_assert(offsetof(HeldBodyVtable, delete_object) == 0x08, "HeldBodyVtable layout");
_Static_assert(offsetof(StandInWithBody, unknown_0x14) == 0x14, "StandInWithBody layout");

static void held_body_delete(uint32_t body)
{
    const uint32_t free_it = 1;
    guest_thiscall(GUEST(const HeldBodyVtable, GUEST_U32(body))->delete_object, body, 1, &free_it);
}

static void stand_in_drop_bodies(uint32_t stand_in_va)
{
    StandIn *stand_in = GUEST(StandIn, stand_in_va);
    if (stand_in->body && body_is_made(stand_in->body)) {
        GUEST(StandInWithBody, stand_in_va)->unknown_0x14 = 0;
        guest_thiscall(CHARACTER_BODY_CLEAR_VA, stand_in->body, 0, NULL);
        if (stand_in->body)
            held_body_delete(stand_in->body);
        stand_in->body = 0;
    }
    if (stand_in->second_body) {
        held_body_delete(stand_in->second_body);
        stand_in->second_body = 0;
    }
}

/* thiscall, plain ret, one saved register; no caller reads a result. Deleting the bodies: contact_writes_decline. */
void contact_glue_stand_in_drop_bodies(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    stand_in_drop_bodies(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00124EE0: its destructor: the same, then a body that was never made goes too. */
static void stand_in_destroy(uint32_t stand_in_va)
{
    StandIn *stand_in = GUEST(StandIn, stand_in_va);
    stand_in->vtable = CHARACTER_STAND_IN_VTABLE;
    stand_in_drop_bodies(stand_in_va);
    if (stand_in->body)
        held_body_delete(stand_in->body);
    stand_in->body = 0;
}

/* thiscall, two saved registers; ends in a jump to the destructor of the class under it (plain ret), with the
 * stack as it was. No caller reads a result. contact_writes_decline. */
void contact_glue_stand_in_destroy(void)
{
    const uint32_t entry = g_esp, stand_in = g_ecx;
    g_esp = entry - 8u;
    stand_in_destroy(stand_in);
    g_esp = entry;
    guest_thiscall(STAND_IN_BASE_DESTROY_VA, stand_in, 0, NULL);
    guest_return(0);
}


/* 0x0012EC20 (slot +0x34 of the ragdolls): the group of collision filters, for the body or each limb. */
static void body_set_filter_group(uint32_t body, uint32_t group)
{
    guest_thiscall(game_body_vtable(body)->set_filter_group, body, 1, &group);
}

static void ragdoll_set_filter_group(const RagdollBodies *bodies, uint32_t group)
{
    if (bodies->whole) {
        body_set_filter_group(bodies->whole, group);
        return;
    }
    for (uint32_t limb = bodies->limbs; limb != ragdoll_limbs_end(bodies); limb += (uint32_t)sizeof(uint32_t))
        body_set_filter_group(GUEST_U32(limb), group);
}

/* thiscall (group); ret 4; no result; three saved registers in the loop, none left at the jump to the body's
 * own method */
void contact_glue_ragdoll_set_filter_group(void)
{
    const uint32_t entry = g_esp, group = guest_arg(0);
    const RagdollBodies *bodies = GUEST(const RagdollBodies, g_ecx);
    g_esp = bodies->whole ? entry : entry - 0x0Cu;
    ragdoll_set_filter_group(bodies, group);
    g_esp = entry;
    guest_return(4);
}

/* ------------------------------------------------ phantom bodies of the four shapes, and their end */

/* 0x00128950, 0x001289F0; 0x00134A10; 0x001314C0; 0x00135110: construct a phantom body that is a box, a sphere,
 * a capsule or a set of corners. The shape itself is made later, from what is noted here. */
#define PHANTOM_BODY_CONSTRUCT_VA 0x00129930u    /* thiscall (kind, a second word) */
#define SPHERE_BODY_VTABLE        0x00237D90u
#define CAPSULE_BODY_VTABLE       0x00237968u
#define CORNERED_BODY_VTABLE      0x00237F00u
#define SHAPE_CORNERS_CONSTRUCT_VA 0x00163C70u   /* thiscall () */
enum { PHANTOM_IS_BOX = 1, PHANTOM_IS_SPHERE = 2, PHANTOM_IS_CAPSULE = 3, PHANTOM_IS_CORNERS = 6 };

static void phantom_shape_construct(uint32_t body_va, uint32_t kind, uint32_t second, uint32_t vtable)
{
    const uint32_t args[2] = { kind, second };
    guest_thiscall(PHANTOM_BODY_CONSTRUCT_VA, body_va, 2, args);
    GUEST(PhantomBody, body_va)->vtable = vtable;
    GUEST(PhantomBody, body_va)->part_vtable = PHANTOM_BODY_PART_VTABLE;
}

/* `size`: three floats; whole sizes are halved, half sizes are taken as they are */
static void box_body_construct(uint32_t body_va, const uint32_t *size, bool is_half, uint32_t second)
{
    const float half = 0.5f;
    uint32_t half_bits;
    const uint32_t half_size = body_va + (uint32_t)offsetof(BoxBody, half_size);
    phantom_shape_construct(body_va, PHANTOM_IS_BOX, second, BOX_BODY_VTABLE);
    memcpy(GUEST(uint32_t, half_size), size, 3 * sizeof(uint32_t));
    memcpy(&half_bits, &half, sizeof half_bits);
    if (!is_half)
        guest_call(SCALE_VECTOR_VA, half_size, half_size, 1, &half_bits);
}

static void sphere_body_construct(uint32_t body_va, float radius, uint32_t second)
{
    phantom_shape_construct(body_va, PHANTOM_IS_SPHERE, second, SPHERE_BODY_VTABLE);
    GUEST(RoundBody, body_va)->radius = radius;
}

static void capsule_body_construct(uint32_t body_va, float radius, float height, uint32_t second, uint8_t axis)
{
    RoundBody *body = GUEST(RoundBody, body_va);
    phantom_shape_construct(body_va, PHANTOM_IS_CAPSULE, second, CAPSULE_BODY_VTABLE);
    body->radius = radius;
    body->height = height;
    body->axis = axis;
}

static void cornered_body_construct(uint32_t body_va, uint32_t second)
{
    phantom_shape_construct(body_va, PHANTOM_IS_CORNERS, second, CORNERED_BODY_VTABLE);
    guest_thiscall(SHAPE_CORNERS_CONSTRUCT_VA, body_va + (uint32_t)offsetof(CorneredBody, corners), 0, NULL);
}

/* All five: thiscall; eax = the body; one saved register. */
/* (x, y, z, a byte: these are half sizes, second word); ret 0x14 */
void contact_glue_box_body_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, second = guest_arg(4);
    const uint32_t size[3] = { guest_arg(0), guest_arg(1), guest_arg(2) };
    const bool is_half = (guest_arg(3) & 0xFFu) != 0;
    g_esp = entry - 4u;
    box_body_construct(self, size, is_half, second);
    g_esp = entry;
    g_eax = self;
    guest_return(0x14);
}

/* (three floats *, the byte, second word); ret 0xC */
void contact_glue_box_body_construct_from(void)
{
    const uint32_t entry = g_esp, self = g_ecx, size = guest_arg(0), second = guest_arg(2);
    const bool is_half = (guest_arg(1) & 0xFFu) != 0;
    g_esp = entry - 4u;
    box_body_construct(self, GUEST(const uint32_t, size), is_half, second);
    g_esp = entry;
    g_eax = self;
    guest_return(0x0C);
}

/* (radius, second word); ret 8 */
void contact_glue_sphere_body_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, second = guest_arg(1);
    const float radius = *GUEST(const float, entry + 4u);
    g_esp = entry - 4u;
    sphere_body_construct(self, radius, second);
    g_esp = entry;
    g_eax = self;
    guest_return(8);
}

/* (radius, height, second word, a byte: the axis); ret 0x10 */
void contact_glue_capsule_body_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, second = guest_arg(2), axis = guest_arg(3);
    const float radius = *GUEST(const float, entry + 4u), height = *GUEST(const float, entry + 8u);
    g_esp = entry - 4u;
    capsule_body_construct(self, radius, height, second, (uint8_t)axis);
    g_esp = entry;
    g_eax = self;
    guest_return(0x10);
}

/* (second word); ret 4 */
void contact_glue_cornered_body_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, second = guest_arg(0);
    g_esp = entry - 4u;
    cornered_body_construct(self, second);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* the body, its list's block, and the words after the body that each shape has */
enum { CORNERS_PART_BYTES = 0x10 };              /* a ShapeCorners and its capacity (0x00163C70) */
static int phantom_shape_writes(GuestRange *out, int max, uint32_t more_bytes)
{
    const int n = contact_writes_phantom_body_construct(out, max);
    return add_write_range(out, max, n, g_ecx + (uint32_t)sizeof(PhantomBody), more_bytes);
}
int contact_writes_box_body_construct(GuestRange *out, int max)      { return phantom_shape_writes(out, max, sizeof(float) * 3); }
int contact_writes_sphere_body_construct(GuestRange *out, int max)   { return phantom_shape_writes(out, max, sizeof(float)); }
int contact_writes_capsule_body_construct(GuestRange *out, int max)  { return phantom_shape_writes(out, max, sizeof(float) * 2 + 1); }
int contact_writes_cornered_body_construct(GuestRange *out, int max) { return phantom_shape_writes(out, max, CORNERS_PART_BYTES); }

/* 0x00129A40: destroy a phantom body: its phantom goes, then the list of what is inside. */
#define PHANTOM_BODY_RELEASE_VA 0x00128E60u      /* thiscall () */
#define INSIDE_LIST_ERASE_VA    0x00011C50u      /* thiscall (first, last) on the list at +0x4C */

static void phantom_body_destroy(uint32_t body_va)
{
    PhantomBody *body = GUEST(PhantomBody, body_va);
    body->vtable = PHANTOM_BODY_VTABLE;
    body->part_vtable = PHANTOM_BODY_PART_VTABLE;
    guest_thiscall(PHANTOM_BODY_RELEASE_VA, body_va, 0, NULL);
    const uint32_t all[2] = { body->inside, body->inside + body->inside_count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(INSIDE_LIST_ERASE_VA, body_va + (uint32_t)offsetof(PhantomBody, inside_count), 2, all);
    game_free(body->inside);
    body->vtable = GAME_BODY_BASE_VTABLE;
}

/* thiscall; plain ret; two saved registers; no caller reads a result */
void contact_glue_phantom_body_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    phantom_body_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* ------------------------------------------------ a limb's mass, place and speed limits */

/* 0x0012C340, 0x0012C480, 0x0012CE10 (slots +0x20, +0x30, +0x34 of the limbs): where a limb is, noted in the
 * limb, less its offset turned with it; how it is turned, copied out or noted. */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint8_t  has_offset;         /* +0x10 */
    uint8_t  unknown_0x11[3];
    uint32_t offset[3];          /* +0x14  floats, as bits */
} OffsetLimb;
_Static_assert(offsetof(OffsetLimb, offset) == 0x14, "OffsetLimb layout");

static uint32_t limb_note_position(uint32_t limb_va, uint32_t turned_va)
{
    Limb *limb = GUEST(Limb, limb_va);
    const uint32_t position = limb_va + (uint32_t)offsetof(Limb, position);
    memcpy(limb->position, entity_motion(limb->entity)->centre, sizeof limb->position);
    if (GUEST(const OffsetLimb, limb_va)->has_offset) {
        const uint32_t orientation = guest_thiscall(game_body_vtable(limb_va)->orientation, limb_va, 0, NULL);
        guest_call(TURN_VECTOR_VA, turned_va, limb_va + (uint32_t)offsetof(OffsetLimb, offset), 1, &orientation);
        guest_call(SWEEP_SUBTRACT_VA, position, position, 1, &turned_va);
    }
    return position;
}

/* thiscall; plain ret; eax = the position. The 16-byte aligned frame is 0x18 bytes and two saved registers;
 * the turned offset is 0x14 bytes into it. */
void contact_glue_limb_note_position(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x20u;
    g_esp = frame;
    const uint32_t position = limb_note_position(g_ecx, frame + 0x14u);
    g_esp = entry;
    g_eax = position;
    guest_return(0);
}

/* what a limb keeps of its place: the orientation too, which asking for it notes */
int contact_writes_limb_note_position(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(Limb, position),
                           offsetof(Limb, listener) - offsetof(Limb, position));
}

static void limb_orientation(const Limb *limb, uint32_t *out)
{
    memcpy(out, entity_motion(limb->entity)->orientation, sizeof limb->orientation);
}

/* thiscall (out); ret 4; eax = out */
void contact_glue_limb_orientation(void)
{
    const uint32_t out = guest_arg(0);
    limb_orientation(GUEST(const Limb, g_ecx), GUEST(uint32_t, out));
    g_eax = out;
    guest_return(4);
}

int contact_writes_limb_orientation(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(float) * 4);
}

/* thiscall; plain ret; eax = the orientation kept */
void contact_glue_limb_note_orientation(void)
{
    Limb *limb = GUEST(Limb, g_ecx);
    limb_orientation(limb, limb->orientation);
    g_eax = g_ecx + (uint32_t)offsetof(Limb, orientation);
    guest_return(0);
}

int contact_writes_limb_note_orientation(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(Limb, orientation), sizeof(float) * 4);
}

/* 0x0012C530, 0x0012C550: two numbers of the limb's entity (0x0012F950 and 0x0012F8F0 give them to a whole
 * ragdoll). `value`: a float's bits. 0x0012C650: how many steps to wait between two messages about a contact;
 * the limb keeps it for its next entity. */
typedef struct {
    uint8_t  unknown_0x00[0x4C];
    uint32_t value_0x4C, value_0x50;             /* floats, as bits */
} TunedEntity;
_Static_assert(offsetof(TunedEntity, value_0x50) == 0x50, "TunedEntity layout");

static void limb_set_entity_4c(const Limb *limb, uint32_t value) { GUEST(TunedEntity, limb->entity)->value_0x4C = value; }
static void limb_set_entity_50(const Limb *limb, uint32_t value) { GUEST(TunedEntity, limb->entity)->value_0x50 = value; }

static void limb_set_contact_wait(Limb *limb, uint16_t steps)
{
    limb->contact_wait = steps;
    if (limb->entity)
        GUEST(MovingEntity, limb->entity)->contact_wait = steps;
}

/* All three: thiscall (a value); ret 4; no caller reads a result. */
void contact_glue_limb_set_entity_4c(void) { limb_set_entity_4c(GUEST(const Limb, g_ecx), guest_arg(0)); guest_return(4); }
void contact_glue_limb_set_entity_50(void) { limb_set_entity_50(GUEST(const Limb, g_ecx), guest_arg(0)); guest_return(4); }
void contact_glue_limb_set_contact_wait(void)
{
    limb_set_contact_wait(GUEST(Limb, g_ecx), (uint16_t)guest_arg(0));
    guest_return(4);
}

int contact_writes_limb_set_entity_4c(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GUEST(const Limb, g_ecx)->entity + (uint32_t)offsetof(TunedEntity, value_0x4C), sizeof(float));
}

int contact_writes_limb_set_entity_50(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GUEST(const Limb, g_ecx)->entity + (uint32_t)offsetof(TunedEntity, value_0x50), sizeof(float));
}

int contact_writes_limb_set_contact_wait(GuestRange *out, int max)
{
    const uint32_t entity = GUEST(const Limb, g_ecx)->entity;
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(Limb, contact_wait), sizeof(uint16_t));
    return entity ? add_write_range(out, max, n, entity + (uint32_t)offsetof(MovingEntity, contact_wait), sizeof(uint16_t)) : n;
}

/* 0x0012C570, 0x0012C5B0: two more of the entity's motion, or, while the game moves the limb, of the motion
 * kept aside for afterwards; nothing for a limb without. 0x00135A70, 0x00135A80 (slots +0xA4 and +0xA8 of
 * 0x00237FA8): the same for a thing of one body, which holds a limb. */
#define LIMB_MOTION_SET_14_VA 0x0012C570u        /* thiscall (float) */
#define LIMB_MOTION_SET_18_VA 0x0012C5B0u
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t value_0x14, value_0x18;             /* floats, as bits */
    uint8_t  unknown_0x1C[4];
    uint32_t mass_place[4];      /* +0x20  the centre of mass and the inverse mass */
} TunedMotion;
_Static_assert(offsetof(TunedMotion, value_0x18) == 0x18, "TunedMotion layout");
_Static_assert(offsetof(TunedMotion, mass_place) == 0x20, "TunedMotion layout");
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t limb; } HoldsLimb;               /* +0x18 */
_Static_assert(offsetof(HoldsLimb, limb) == 0x18, "HoldsLimb layout");

/* the motion that is in force when forces move the limb; 0 for none */
static uint32_t limb_own_motion(uint32_t limb_va)
{
    const Limb *limb = GUEST(const Limb, limb_va);
    if (limb_answers(limb_va, game_body_vtable(limb_va)->is_keyframed))
        return guest_thiscall(ENTITY_SAVED_MOTION_VA, limb->entity, 0, NULL);
    return GUEST(const MovingEntity, limb->entity)->motion;
}

static void limb_motion_set_14(uint32_t limb_va, uint32_t value)
{
    const uint32_t motion = GUEST(const Limb, limb_va)->entity ? limb_own_motion(limb_va) : 0;
    if (motion)
        GUEST(TunedMotion, motion)->value_0x14 = value;
}

static void limb_motion_set_18(uint32_t limb_va, uint32_t value)
{
    const uint32_t motion = GUEST(const Limb, limb_va)->entity ? limb_own_motion(limb_va) : 0;
    if (motion)
        GUEST(TunedMotion, motion)->value_0x18 = value;
}

/* Both: thiscall (float); ret 4; one saved register; no caller reads a result. */
void contact_glue_limb_motion_set_14(void)
{
    const uint32_t entry = g_esp, value = guest_arg(0);
    g_esp = entry - 4u;
    limb_motion_set_14(g_ecx, value);
    g_esp = entry;
    guest_return(4);
}

void contact_glue_limb_motion_set_18(void)
{
    const uint32_t entry = g_esp, value = guest_arg(0);
    g_esp = entry - 4u;
    limb_motion_set_18(g_ecx, value);
    g_esp = entry;
    guest_return(4);
}

static void held_limb_motion_set_14(const HoldsLimb *thing, uint32_t value) { guest_thiscall(LIMB_MOTION_SET_14_VA, thing->limb, 1, &value); }
static void held_limb_motion_set_18(const HoldsLimb *thing, uint32_t value) { guest_thiscall(LIMB_MOTION_SET_18_VA, thing->limb, 1, &value); }

/* Both are tail jumps to those two: (float), ret 4. */
void contact_glue_held_limb_motion_set_14(void) { held_limb_motion_set_14(GUEST(const HoldsLimb, g_ecx), guest_arg(0)); guest_return(4); }
void contact_glue_held_limb_motion_set_18(void) { held_limb_motion_set_18(GUEST(const HoldsLimb, g_ecx), guest_arg(0)); guest_return(4); }

/* The one float; and the limb's entity word, which is not written, for the paths that do nothing. Which motion
 * it is follows from what the two kinds' methods return: 0x000C0DA0 is the kind of a motion that the game
 * drives, and that motion has the one kept aside at +0xC0 (0x000BB700). */
#define LIMB_IS_KEYFRAMED_VA      0x0012C5F0u    /* the only is_keyframed of the entity bodies and limbs */
#define DRIVEN_MOTION_KIND_VA     0x000C0DA0u    /* () -> 6 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t kind; } MotionKindVtable;        /* +0x18 */
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0xBC]; uint32_t kept_aside; } DrivenMotion;   /* +0xC0 */
_Static_assert(offsetof(DrivenMotion, kept_aside) == 0xC0, "DrivenMotion layout");

static int limb_motion_writes(GuestRange *out, int max, uint32_t limb_va, uint32_t field)
{
    const uint32_t entity = GUEST(const Limb, limb_va)->entity;
    const int n = add_write_range(out, max, 0, limb_va + (uint32_t)offsetof(Limb, entity), sizeof(uint32_t));
    if (!entity)
        return n;
    if (game_body_vtable(limb_va)->is_keyframed != LIMB_IS_KEYFRAMED_VA)
        return -1;
    uint32_t motion = GUEST(const MovingEntity, entity)->motion;
    const DrivenMotion *driven = GUEST(const DrivenMotion, motion);
    if (GUEST(const MotionKindVtable, driven->vtable)->kind == DRIVEN_MOTION_KIND_VA)
        motion = driven->kept_aside;
    return motion ? add_write_range(out, max, n, motion + field, sizeof(float)) : n;
}

int contact_writes_limb_motion_set_14(GuestRange *out, int max) { return limb_motion_writes(out, max, g_ecx, (uint32_t)offsetof(TunedMotion, value_0x14)); }
int contact_writes_limb_motion_set_18(GuestRange *out, int max) { return limb_motion_writes(out, max, g_ecx, (uint32_t)offsetof(TunedMotion, value_0x18)); }

int contact_writes_held_limb_motion_set_14(GuestRange *out, int max)
{
    return limb_motion_writes(out, max, GUEST(const HoldsLimb, g_ecx)->limb, (uint32_t)offsetof(TunedMotion, value_0x14));
}

int contact_writes_held_limb_motion_set_18(GuestRange *out, int max)
{
    return limb_motion_writes(out, max, GUEST(const HoldsLimb, g_ecx)->limb, (uint32_t)offsetof(TunedMotion, value_0x18));
}

/* 0x0012C190: give a limb another mass. How it resists turning is scaled with it; the centre stays. The limb
 * keeps the number also when it has no motion. */
#define MASS_CHANGE_VA 0x000C8680u               /* cdecl (new mass / old, MassProperties *) */
typedef struct {
    float    volume, mass;       /* +0x00  the volume is left 0 */
    uint8_t  unknown_0x08[8];
    uint32_t centre[4];          /* +0x10 */
    float    inertia[12];        /* +0x20  three rows */
} MassProperties;
_Static_assert(offsetof(MassProperties, inertia) == 0x20, "MassProperties layout");
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t set_mass;           /* +0x1C  (float) */
    uint8_t  unknown_0x20[4];
    uint32_t get_inertia;        /* +0x24  (three rows *) */
    uint8_t  unknown_0x28[4];
    uint32_t set_inertia;        /* +0x2C  (three rows *) */
    uint8_t  unknown_0x30[0x0C];
    uint32_t set_centre;         /* +0x3C  (four floats *) */
} MotionMassVtable;
_Static_assert(offsetof(MotionMassVtable, get_inertia) == 0x24, "MotionMassVtable layout");
_Static_assert(offsetof(MotionMassVtable, set_centre) == 0x3C, "MotionMassVtable layout");

static const MotionMassVtable *motion_mass_vtable(uint32_t motion) { return GUEST(const MotionMassVtable, GUEST_U32(motion)); }

/* 0x000C8680 scales the old mass and inertia in the properties; what comes out is given back to the motion. */
static void motion_change_mass(uint32_t motion, float mass, uint32_t properties_va)
{
    MassProperties *properties = GUEST(MassProperties, properties_va);
    const uint32_t centre = properties_va + (uint32_t)offsetof(MassProperties, centre);
    const uint32_t inertia = properties_va + (uint32_t)offsetof(MassProperties, inertia);
    uint32_t scale[2] = { 0, properties_va };
    properties->volume = properties->mass = 0.0f;
    memset(properties->inertia, 0, sizeof properties->inertia);
    memcpy(properties->centre, GUEST(const TunedMotion, motion)->mass_place, sizeof properties->centre);
    guest_thiscall(motion_mass_vtable(motion)->get_inertia, motion, 1, &inertia);
    const float old = motion_mass(GUEST(const EntityMotion, motion)), factor = mass / old;
    properties->mass = old;
    memcpy(&scale[0], &factor, sizeof factor);
    guest_thiscall(MASS_CHANGE_VA, 0, 2, scale);
    guest_thiscall(motion_mass_vtable(motion)->set_centre, motion, 1, &centre);
    memcpy(&scale[0], &properties->mass, sizeof properties->mass);
    guest_thiscall(motion_mass_vtable(motion)->set_mass, motion, 1, scale);
    guest_thiscall(motion_mass_vtable(motion)->set_inertia, motion, 1, &inertia);
}

static void limb_set_mass(uint32_t limb_va, float mass, uint32_t properties_va)
{
    const uint32_t motion = limb_own_motion(limb_va);
    if (motion)
        motion_change_mass(motion, mass, properties_va);
    GUEST(Limb, limb_va)->mass = mass;
}

/* thiscall (float); ret 4; no caller reads a result. The 16-byte aligned frame is 0x58 bytes and two saved
 * registers; the properties are 0x10 bytes into it. */
void contact_glue_limb_set_mass(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x60u;
    const float mass = *GUEST(const float, entry + 4u);
    g_esp = frame;
    limb_set_mass(g_ecx, mass, frame + 0x10u);
    g_esp = entry;
    guest_return(4);
}

/* 0x00135190 (slot +0x24 of 0x00237FA8, a thing of one body): the same for its limb. `mass`: a float's bits */
#define LIMB_SET_MASS_VA 0x0012C190u

static void held_limb_set_mass(const HoldsLimb *thing, uint32_t mass) { guest_thiscall(LIMB_SET_MASS_VA, thing->limb, 1, &mass); }

/* a tail jump: (float), ret 4 */
void contact_glue_held_limb_set_mass(void) { held_limb_set_mass(GUEST(const HoldsLimb, g_ecx), guest_arg(0)); guest_return(4); }

/* 0x00135670: the thing's owner, for the thing and as an attribute of its body. */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t body;               /* +0x18 */
    uint8_t  unknown_0x1C[0x14];
    uint32_t owner;              /* +0x30 */
} OwnedStandIn;
_Static_assert(offsetof(OwnedStandIn, owner) == 0x30, "OwnedStandIn layout");

static void one_body_set_owner(OwnedStandIn *thing, uint32_t owner)
{
    const uint32_t args[2] = { owner, ATTRIBUTE_OWNER };
    thing->owner = owner;
    guest_thiscall(game_body_vtable(thing->body)->set_attribute, thing->body, 2, args);
}

/* thiscall (owner); ret 4; no caller reads a result */
void contact_glue_one_body_set_owner(void)
{
    one_body_set_owner(GUEST(OwnedStandIn, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x0012D3D0: how many constraints hold a limb's entity. Not counted: those of kind 0xB, those of kind 0xC
 * unless their byte at +0x2C is 0, and, when asked so, those that are in no group. */
enum { CONSTRAINT_KIND_B = 0x0B, CONSTRAINT_KIND_C = 0x0C };
typedef struct {
    uint8_t  unknown_0x00[0x88];
    uint32_t constraints;        /* +0x88  addresses, some 0 */
    int32_t  constraint_count;   /* +0x8C */
} ConstrainedEntity;
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x10];
    uint32_t group;              /* +0x14 */
    uint8_t  unknown_0x18[0x14];
    uint8_t  flag_0x2C;
} EntityConstraint;
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t kind; } EntityConstraintVtable;   /* +0x20  () */
_Static_assert(offsetof(ConstrainedEntity, constraint_count) == 0x8C, "ConstrainedEntity layout");
_Static_assert(offsetof(EntityConstraint, group) == 0x14, "EntityConstraint layout");
_Static_assert(offsetof(EntityConstraint, flag_0x2C) == 0x2C, "EntityConstraint layout");
_Static_assert(offsetof(EntityConstraintVtable, kind) == 0x20, "EntityConstraintVtable layout");

static uint32_t limb_constraint(const Limb *limb, int32_t index)
{
    return GUEST(const uint32_t, GUEST(const ConstrainedEntity, limb->entity)->constraints)[index];
}

static uint32_t limb_constraint_kind(const Limb *limb, int32_t index)
{
    const uint32_t constraint = limb_constraint(limb, index);
    const uint32_t vtable = GUEST(const EntityConstraint, constraint)->vtable;
    return guest_thiscall(GUEST(const EntityConstraintVtable, vtable)->kind, constraint, 0, NULL);
}

static bool limb_constraint_counts(const Limb *limb, int32_t index, bool only_grouped)
{
    const uint32_t constraint = limb_constraint(limb, index);
    if (!constraint || (only_grouped && !GUEST(const EntityConstraint, constraint)->group))
        return false;
    if (limb_constraint_kind(limb, index) == CONSTRAINT_KIND_C
        && !GUEST(const EntityConstraint, limb_constraint(limb, index))->flag_0x2C)
        return true;
    return limb_constraint_kind(limb, index) != CONSTRAINT_KIND_B
           && limb_constraint_kind(limb, index) != CONSTRAINT_KIND_C;
}

static uint32_t limb_constraint_count(const Limb *limb, bool only_grouped)
{
    uint32_t count = 0;
    for (int32_t i = 0; i < GUEST(const ConstrainedEntity, limb->entity)->constraint_count; i++)
        if (limb_constraint_counts(limb, i, only_grouped))
            count++;
    return count;
}

/* thiscall (a byte: leave out those in no group); ret 4; four saved registers. The kind methods only return a
 * number: nothing is written. */
void contact_glue_limb_constraint_count(void)
{
    const uint32_t entry = g_esp;
    const bool only_grouped = (guest_arg(0) & 0xFFu) != 0;
    g_esp = entry - 0x10u;
    const uint32_t count = limb_constraint_count(GUEST(const Limb, g_ecx), only_grouped);
    g_esp = entry;
    g_eax = count;
    guest_return(4);
}

/* 0x00132100: the simulation's gravity. */
typedef struct { uint8_t unknown_0x00[0xE0]; float gravity[3]; } GravityWorld;         /* +0xE0 */
_Static_assert(offsetof(GravityWorld, gravity) == 0xE0, "GravityWorld layout");

static void simulation_gravity(float *out)
{
    const SimulationOwner *simulation = GUEST(const SimulationOwner, GUEST_U32(SIMULATION_VA));
    memcpy(out, GUEST(const GravityWorld, simulation->world)->gravity, sizeof(float) * 3);
}

/* `out` in ecx; plain ret; no caller reads a result */
void contact_glue_simulation_gravity(void)
{
    simulation_gravity(GUEST(float, g_ecx));
    guest_return(0);
}

int contact_writes_simulation_gravity(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(float) * 3); }

/* 0x00134510: hear of a contact point of the simulation: add a contact between two game objects to this
 * step's list, and its number to the list for later when neither is fixed and the game moves at least one.
 * A full list takes no more. */
#define CONTACT_EVENT_FILL_VA   0x00134920u      /* thiscall (side, side, point) */
#define CONTACT_INSERT_VA       0x0007D600u      /* thiscall (place *, place, contact) */
#define LATER_APPEND_VA         0x00134340u      /* thiscall (place *, value *) */
enum { LATER_CONTACTS = 50 };
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t side[2];            /* +0x08 */
    uint8_t  unknown_0x10[4];
    uint32_t point;              /* +0x14  SimulationContactPoint * */
} ContactPointEvent;
_Static_assert(offsetof(ContactPointEvent, point) == 0x14, "ContactPointEvent layout");
typedef struct {
    uint8_t      saved[0x10];    /* four registers */
    uint32_t     later_place;    /* +0x10 */
    ContactEvent contact;        /* +0x14 */
} ContactHeardFrame;
_Static_assert(offsetof(ContactHeardFrame, contact) == 0x14, "ContactHeardFrame layout");
_Static_assert(sizeof(ContactHeardFrame) == 0x4C, "ContactHeardFrame size");

/* `scratch`: a word the insertion's place and then the contact's number are put in */
static void contact_list_add(uint32_t list_va, uint32_t contact_va, uint32_t scratch)
{
    const int32_t count = GUEST(const ContactListParts, list_va)->contact_count;
    const uint32_t end = list_va + (uint32_t)offsetof(ContactListParts, contact) + (uint32_t)count * (uint32_t)sizeof(ContactEvent);
    const uint32_t args[3] = { scratch, end, contact_va };
    guest_thiscall(CONTACT_INSERT_VA, list_va + (uint32_t)offsetof(ContactListParts, contact_count), 3, args);
}

static bool contact_waits(const ContactEvent *contact)
{
    if (limb_answers(contact->body[1], game_body_vtable(contact->body[1])->is_fixed)
        || limb_answers(contact->body[0], game_body_vtable(contact->body[0])->is_fixed))
        return false;
    return limb_answers(contact->body[1], game_body_vtable(contact->body[1])->is_keyframed)
           || limb_answers(contact->body[0], game_body_vtable(contact->body[0])->is_keyframed);
}

static void contact_point_heard(uint32_t list_va, const ContactPointEvent *event, uint32_t frame_va, uint32_t scratch)
{
    const ContactListParts *list = GUEST(const ContactListParts, list_va);
    const uint32_t contact = frame_va + (uint32_t)offsetof(ContactHeardFrame, contact);
    if (list->contact_count == LISTENER_CONTACTS)
        return;
    const uint32_t first = guest_thiscall(NODE_ATTRIBUTE_VA, event->side[0], 0, NULL);
    const uint32_t second = guest_thiscall(NODE_ATTRIBUTE_VA, event->side[1], 0, NULL);
    if (!first || !second)
        return;
    const uint32_t args[3] = { event->side[0], event->side[1], event->point };
    guest_thiscall(CONTACT_EVENT_FILL_VA, contact, 3, args);
    contact_list_add(list_va, contact, scratch);
    if (list->later_count == LATER_CONTACTS || !contact_waits(GUEST(const ContactEvent, contact)))
        return;
    const uint32_t later[2] = { frame_va + (uint32_t)offsetof(ContactHeardFrame, later_place), scratch };
    GUEST_U32(scratch) = (uint32_t)list->contact_count - 1u;
    guest_thiscall(LATER_APPEND_VA, list_va + (uint32_t)offsetof(ContactListParts, later_count), 2, later);
}

/* thiscall (event); ret 4; a frame of 0x3C bytes and four saved registers. The argument's slot is the scratch
 * word. The slot has no result. */
void contact_glue_contact_point_heard(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(ContactHeardFrame), event = guest_arg(0);
    g_esp = frame;
    contact_point_heard(g_ecx, GUEST(const ContactPointEvent, event), frame, entry + 4u);
    g_esp = entry;
    guest_return(4);
}

/* the argument's slot, both counts and the next place of both lists; a full list has no next place */
int contact_writes_contact_point_heard(GuestRange *out, int max)
{
    const ContactListParts *list = GUEST(const ContactListParts, g_ecx);
    const uint32_t later = g_ecx + (uint32_t)offsetof(ContactListParts, later);
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(ContactListParts, contact_count), sizeof(int32_t));
    if (list->contact_count == LISTENER_CONTACTS)
        return n;
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(ContactListParts, contact)
                                         + (uint32_t)list->contact_count * (uint32_t)sizeof(ContactEvent), sizeof(ContactEvent));
    if (list->later_count == LATER_CONTACTS)
        return n;
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(ContactListParts, later_count), sizeof(int32_t));
    return add_write_range(out, max, n, later + (uint32_t)list->later_count * (uint32_t)sizeof(uint32_t), sizeof(uint32_t));
}

/* 0x00136600, 0x00136D40 (slot +0x08 of 0x002380C0 and 0x00238180): destroy an entity body of two classes; bit
 * 0 of the flags frees it. The second, a character's, has a list of shapes of its own. */
#define THING_BODY_VTABLE      0x002380C0u
#define CHARACTER_BODY_VTABLE_238180 0x00238180u
#define ENTITY_BODY_END_VA     0x00133270u       /* thiscall () */
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0x84]; uint32_t shapes; } BodyWithShapes;     /* +0x88 */
_Static_assert(offsetof(BodyWithShapes, shapes) == 0x88, "BodyWithShapes layout");

static uint32_t thing_body_delete(uint32_t body_va, uint32_t flags)
{
    GUEST_U32(body_va) = THING_BODY_VTABLE;
    guest_thiscall(ENTITY_BODY_END_VA, body_va, 0, NULL);
    return memory_finish_delete(body_va, flags);
}

static uint32_t character_body_delete(uint32_t body_va, uint32_t flags)
{
    BodyWithShapes *body = GUEST(BodyWithShapes, body_va);
    const uint32_t shapes = body->shapes;
    body->vtable = CHARACTER_BODY_VTABLE_238180;
    game_free(shapes);
    body->shapes = 0;
    guest_thiscall(ENTITY_BODY_END_VA, body_va, 0, NULL);
    return memory_finish_delete(body_va, flags);
}

/* Both: thiscall (flags); ret 4; eax = the object; one saved register. */
void contact_glue_thing_body_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    const uint32_t result = thing_body_delete(self, flags);
    g_esp = entry;
    g_eax = result;
    guest_return(4);
}

void contact_glue_character_body_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    const uint32_t result = character_body_delete(self, flags);
    g_esp = entry;
    g_eax = result;
    guest_return(4);
}

/* 0x00136F10: give a compound body one more shape, moved and turned: the shape is wrapped in a transform, which
 * takes over its reference and its user data. A shape whose user data has a bit of 0x240 and not 0x20 is
 * wrapped once more in a pair with this step's contact list, which then hears of its contacts; the rest go
 * the usual way. Returns the number of shapes. */
#define TRANSFORM_SHAPE_CONSTRUCT_VA 0x00165160u /* thiscall (shape) */
#define PLACED_QUAT_TO_MATRIX_VA     0x000B8690u /* thiscall (rows), (quaternion) */
#define SHAPE_PAIR_MAKE_VA           0x00132B00u /* registers: shape, listener */
#define COMPOUND_ADD_PART_VA         0x00136E70u /* thiscall (shape, word) */
#define COMPOUND_WORDS_ALLOC_VA      0x0006B6F0u /* cdecl (bytes) */
enum { SHAPE_REPORTS_ITSELF = 0x240, SHAPE_REPORTS_NOT = 0x20, COMPOUND_WORDS_BYTES = 0xCC };
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[4];
    uint32_t user_data;          /* +0x08 */
    uint32_t unknown_0x0C;
    uint32_t rows[12];           /* +0x10  the turn */
    uint32_t position[4];        /* +0x40 */
} TransformShape;
_Static_assert(sizeof(TransformShape) == 0x50, "TransformShape size");
typedef struct {
    uint8_t  unknown_0x00[0x88];
    uint32_t shapes;             /* +0x88  addresses */
    uint32_t count;              /* +0x8C */
    uint32_t words;              /* +0x90  a count and as many words, 0 until the first shape */
} CompoundBodyShapes;
_Static_assert(offsetof(CompoundBodyShapes, words) == 0x90, "CompoundBodyShapes layout");
typedef struct {
    uint8_t  unknown_0x00[0x0C]; /* the saved registers */
    uint32_t word_place;         /* +0x0C */
    uint32_t quaternion[4];      /* +0x10 */
    uint32_t position[4];        /* +0x20 */
    uint32_t rows[12];           /* +0x30 */
    uint8_t  unknown_0x60[0x10];
} TransformShapeFrame;
_Static_assert(sizeof(TransformShapeFrame) == 0x70, "TransformShapeFrame size");
typedef struct { uint32_t shape, position, quaternion, word_va; } CompoundShapeArguments;

static uint32_t transform_shape_make(const CompoundShapeArguments *a, uint32_t frame_va)
{
    TransformShapeFrame *frame = GUEST(TransformShapeFrame, frame_va);
    const uint32_t quaternion = frame_va + (uint32_t)offsetof(TransformShapeFrame, quaternion);
    const uint32_t block = shape_take_memory((uint32_t)sizeof(TransformShape));
    const uint32_t made = block ? guest_thiscall(TRANSFORM_SHAPE_CONSTRUCT_VA, block, 1, &a->shape) : 0;
    TransformShape *transform = GUEST(TransformShape, made);
    memcpy(frame->position, GUEST(const uint32_t, a->position), 3 * sizeof(uint32_t));
    frame->position[3] = 0;
    memcpy(frame->quaternion, GUEST(const uint32_t, a->quaternion), sizeof frame->quaternion);
    guest_thiscall(PLACED_QUAT_TO_MATRIX_VA, frame_va + (uint32_t)offsetof(TransformShapeFrame, rows), 1, &quaternion);
    memcpy(transform->rows, frame->rows, sizeof transform->rows);
    memcpy(transform->position, frame->position, sizeof transform->position);
    transform->user_data = GUEST(const ShapeWithData, a->shape)->user_data;
    return made;
}

static void compound_body_words_make(CompoundBodyShapes *body)
{
    static const uint32_t k_bytes = COMPOUND_WORDS_BYTES;
    const uint32_t words = guest_thiscall(COMPOUND_WORDS_ALLOC_VA, 0, 1, &k_bytes);
    if (words)
        GUEST_U32(words) = 0;
    body->words = words;
}

static uint32_t compound_body_add_shape(uint32_t body_va, const CompoundShapeArguments *a, uint32_t frame_va)
{
    CompoundBodyShapes *body = GUEST(CompoundBodyShapes, body_va);
    const uint32_t transform = transform_shape_make(a, frame_va);
    const ShapeWithData *made = GUEST(const ShapeWithData, transform);
    simulation_object_release(a->shape);
    if (!(made->user_data & SHAPE_REPORTS_ITSELF) || (made->user_data & SHAPE_REPORTS_NOT)) {
        const uint32_t usual[2] = { transform, GUEST_U32(a->word_va) };
        return guest_thiscall(COMPOUND_ADD_PART_VA, body_va, 2, usual);
    }
    const uint32_t pair = guest_call(SHAPE_PAIR_MAKE_VA, transform, GUEST_U32(CONTACT_LIST_VA), 0, NULL);
    GUEST(ShapeWithData, pair)->user_data = made->user_data;
    GUEST(uint32_t, body->shapes)[body->count] = pair;
    body->count++;
    if (!body->words)
        compound_body_words_make(body);
    const uint32_t append[2] = { frame_va + (uint32_t)offsetof(TransformShapeFrame, word_place), a->word_va };
    guest_thiscall(LATER_APPEND_VA, body->words, 2, append);
    return body->count;
}

/* thiscall (shape, three floats *, quaternion *, a word that goes with the shape); ret 0x10. The 16-byte
 * aligned frame is 0x64 bytes and three saved registers. The word is read where it was passed. */
void contact_glue_compound_body_add_shape(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(TransformShapeFrame);
    const CompoundShapeArguments a = { guest_arg(0), guest_arg(1), guest_arg(2), entry + 0x10u };
    g_esp = frame;
    const uint32_t count = compound_body_add_shape(self, &a, frame);
    g_esp = entry;
    g_eax = count;
    guest_return(0x10);
}

/* ------------------------------------------------ ragdolls: poses between the drawn skeleton and the bodies
 *
 * A ragdoll stands between the skeleton that is drawn (bones, in the model's space) and the bodies of the
 * simulation (one a limb, in the world's). Poses go to and fro as arrays of transforms, made for the moment
 * in the memory manager's stack of short-lived blocks. */

/* ------------------------------------------------ poses and the arrays they are made of */

typedef struct {
    uint32_t position[4];        /* +0x00  floats, as bits; the fourth is 0 */
    uint32_t orientation[4];     /* +0x10  a quaternion */
} PoseTransform;
_Static_assert(sizeof(PoseTransform) == 0x20, "PoseTransform size");

#define POSE_ARRAY_NOT_OWN 0x80000000u           /* in `capacity`: the block is not the array's to free */
typedef struct {
    uint32_t data;               /* +0x00 */
    int32_t  count;              /* +0x04 */
    uint32_t capacity;           /* +0x08  elements, and POSE_ARRAY_NOT_OWN */
} PoseArray;
_Static_assert(sizeof(PoseArray) == 0x0C, "PoseArray size");

/* 0x00237334: for each bone the number of the bone it hangs on, -1 for none */
typedef struct {
    uint32_t  vtable;
    uint16_t  unknown_0x04, unknown_0x06;        /* +0x06  1 at first: a count of uses */
    PoseArray parents;           /* +0x08  int16_t */
} BoneParents;
_Static_assert(sizeof(BoneParents) == 0x14, "BoneParents size");

/* 0x0023733C: which bone each limb is, and a byte that says to leave the limb out */
typedef struct {
    uint32_t  vtable;            /* PoseMapperVtable * */
    uint16_t  unknown_0x04, unknown_0x06;
    PoseArray bones;             /* +0x08  int32_t */
    PoseArray left_out;          /* +0x14  bytes */
} PoseMapper;
_Static_assert(offsetof(PoseMapper, left_out) == 0x14, "PoseMapper layout");
typedef struct {
    uint32_t delete_self;
    uint32_t bones_to_limbs;     /* +0x04  (bone pose, limb pose *) */
    uint32_t limbs_to_bones;     /* +0x08  (limb pose, bone pose *) */
} PoseMapperVtable;

/* 0x00237338: the transforms of a skeleton's bones */
typedef struct {
    uint32_t  vtable;
    uint16_t  unknown_0x04, unknown_0x06;
    uint32_t  skeleton;          /* +0x08  BoneParents * */
    PoseArray transforms;        /* +0x0C  PoseTransform */
} BonePose;
_Static_assert(offsetof(BonePose, transforms) == 0x0C, "BonePose layout");

/* ------------------------------------------------ the memory manager */

#define POSE_MEMORY_VA        0x00270A80u        /* -> PoseMemory */
#define POSE_MEMORY_KIND      0x12u
#define POSE_MEMORY_TAKE_VA   0x00181520u        /* the only manager's methods */
#define POSE_MEMORY_GIVE_VA   0x00181540u
#define POSE_STACK_OPEN_VA    0x000B8D40u
#define POSE_STACK_CLOSE_VA   0x000B8DB0u
#define POSE_ARRAY_RESERVE_VA 0x000B9F30u        /* cdecl (array, capacity, element bytes) */
typedef struct {
    uint32_t vtable;             /* PoseMemoryVtable * */
    uint32_t unknown_0x04;
    uint32_t next;               /* +0x08  the short-lived blocks' stack: its free end */
    int32_t  left;               /* +0x0C  bytes */
    uint32_t chunk;              /* +0x10  what is to be freed */
    uint32_t base;               /* +0x14  the first block of this chunk; 0 when there is no chunk */
} PoseMemory;
_Static_assert(offsetof(PoseMemory, base) == 0x14, "PoseMemory layout");
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t take;               /* +0x10  (bytes, kind) -> block */
    uint32_t give;               /* +0x14  (block, bytes, kind) */
    uint8_t  unknown_0x18[0x0C];
    uint32_t stack_open;         /* +0x24  (bytes) -> block: from a new chunk */
    uint32_t stack_close;        /* +0x28  (block, bytes): back to the chunk before */
} PoseMemoryVtable;
_Static_assert(offsetof(PoseMemoryVtable, take) == 0x10, "PoseMemoryVtable layout");
_Static_assert(offsetof(PoseMemoryVtable, stack_open) == 0x24, "PoseMemoryVtable layout");

/* what the chunk before is remembered by, at the start of a new one */
typedef struct { uint32_t next, left, chunk, base; } PoseChunkHead;
enum { POSE_CHUNK_LEAST = 0x1000, POSE_BLOCK_EXTRA = 0x10 };     /* the manager's `take` asks for 16 bytes more */

static const PoseMemoryVtable *pose_memory_vtable(uint32_t memory_va)
{
    return GUEST(const PoseMemoryVtable, GUEST(const PoseMemory, memory_va)->vtable);
}

static uint32_t pose_memory_take(uint32_t bytes)
{
    const uint32_t memory = GUEST_U32(POSE_MEMORY_VA), args[2] = { bytes, POSE_MEMORY_KIND };
    return guest_thiscall(pose_memory_vtable(memory)->take, memory, 2, args);
}

static void pose_memory_give(uint32_t block, uint32_t bytes)
{
    const uint32_t memory = GUEST_U32(POSE_MEMORY_VA), args[3] = { block, bytes, POSE_MEMORY_KIND };
    guest_thiscall(pose_memory_vtable(memory)->give, memory, 3, args);
}

static bool pose_memory_is_known(void)
{
    const PoseMemoryVtable *methods = pose_memory_vtable(GUEST_U32(POSE_MEMORY_VA));
    return methods->take == POSE_MEMORY_TAKE_VA && methods->give == POSE_MEMORY_GIVE_VA
           && methods->stack_open == POSE_STACK_OPEN_VA && methods->stack_close == POSE_STACK_CLOSE_VA;
}

static int32_t pose_array_room(const PoseArray *array) { return (int32_t)(array->capacity & ~POSE_ARRAY_NOT_OWN); }

/* room for `count` elements: at least twice what there was */
static void pose_array_reserve(uint32_t array_va, int32_t count, uint32_t element_bytes)
{
    const int32_t room = pose_array_room(GUEST(const PoseArray, array_va)), twice = (int32_t)((uint32_t)room * 2u);
    const uint32_t args[3] = { array_va, (uint32_t)(count >= twice ? count : twice), element_bytes };
    if (room < count)
        guest_thiscall(POSE_ARRAY_RESERVE_VA, 0, 3, args);
}

/* Make an array a copy of another. The old elements are not kept when it has to grow. */
static void pose_array_assign(PoseArray *to, const PoseArray *from, uint32_t element_bytes)
{
    const int32_t room = pose_array_room(to);
    if (room < from->count) {
        if (!(to->capacity & POSE_ARRAY_NOT_OWN))
            pose_memory_give(to->data, (uint32_t)room * element_bytes);
        to->data = pose_memory_take((uint32_t)from->count * element_bytes);
        to->capacity = (uint32_t)from->count;
    }
    to->count = from->count;
    for (int32_t i = 0, count = from->count; i < count; i++) {
        const uint32_t at = (uint32_t)i * element_bytes;
        memcpy(GUEST(uint8_t, to->data + at), GUEST(const uint8_t, from->data + at), element_bytes);
    }
}

/* 0x00127140: construct a skeleton's list of parents from an array of them. */
#define BONE_PARENTS_VTABLE 0x00237334u

static void bone_parents_construct(BoneParents *list, const PoseArray *parents)
{
    list->unknown_0x06 = 1;
    list->vtable = BONE_PARENTS_VTABLE;
    list->parents.data = 0;
    list->parents.count = 0;
    list->parents.capacity = POSE_ARRAY_NOT_OWN;
    pose_array_assign(&list->parents, parents, (uint32_t)sizeof(int16_t));
}

/* thiscall (array); ret 4; eax = the list; two saved registers */
void ragdoll_glue_bone_parents_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, parents = guest_arg(0);
    g_esp = entry - 8u;
    bone_parents_construct(GUEST(BoneParents, self), GUEST(const PoseArray, parents));
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* The object and one allocation, with its block; nothing is freed, the array starts out empty. -1 for
 * another manager and where the heap has to grow (memory_alloc_16_object_writes). */
int ragdoll_writes_bone_parents_construct(GuestRange *out, int max)
{
    const int32_t count = GUEST(const PoseArray, guest_arg(0))->count;
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(BoneParents));
    if (count <= 0)
        return n;
    if (!pose_memory_is_known())
        return -1;
    return memory_alloc_16_object_writes(out, max, n, (uint32_t)count * (uint32_t)sizeof(int16_t) + POSE_BLOCK_EXTRA);
}

/* 0x00127860, 0x001278F0, 0x001276F0: copy a list of parents, a mapper, a pose: all but the class word. */
static void bone_parents_assign(BoneParents *to, const BoneParents *from)
{
    to->unknown_0x04 = from->unknown_0x04;
    to->unknown_0x06 = from->unknown_0x06;
    pose_array_assign(&to->parents, &from->parents, (uint32_t)sizeof(int16_t));
}

static void pose_mapper_assign(PoseMapper *to, const PoseMapper *from)
{
    to->unknown_0x04 = from->unknown_0x04;
    to->unknown_0x06 = from->unknown_0x06;
    pose_array_assign(&to->bones, &from->bones, (uint32_t)sizeof(int32_t));
    pose_array_assign(&to->left_out, &from->left_out, (uint32_t)sizeof(uint8_t));
}

static void bone_pose_assign(BonePose *to, const BonePose *from)
{
    to->unknown_0x04 = from->unknown_0x04;
    to->unknown_0x06 = from->unknown_0x06;
    to->skeleton = from->skeleton;
    pose_array_assign(&to->transforms, &from->transforms, (uint32_t)sizeof(PoseTransform));
}

/* All three: thiscall (the other one); ret 4; eax = the object. Two saved registers, three for a pose. */
void ragdoll_glue_bone_parents_assign(void)
{
    const uint32_t entry = g_esp, self = g_ecx, from = guest_arg(0);
    g_esp = entry - 8u;
    bone_parents_assign(GUEST(BoneParents, self), GUEST(const BoneParents, from));
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

void ragdoll_glue_pose_mapper_assign(void)
{
    const uint32_t entry = g_esp, self = g_ecx, from = guest_arg(0);
    g_esp = entry - 8u;
    pose_mapper_assign(GUEST(PoseMapper, self), GUEST(const PoseMapper, from));
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

void ragdoll_glue_bone_pose_assign(void)
{
    const uint32_t entry = g_esp, self = g_ecx, from = guest_arg(0);
    g_esp = entry - 0x0Cu;
    bone_pose_assign(GUEST(BonePose, self), GUEST(const BonePose, from));
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* A free with an allocation after it, for a mapper twice: no one entry state names them. The other
 * routines with this one call methods of classes that are not bounded. */
int ragdoll_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x00127B80, 0x00127BF0: an empty array with room for a number of transforms from the stack of short-lived
 * blocks, and its end. */
typedef struct {
    PoseArray array;             /* +0x00 */
    uint32_t  block;             /* +0x0C */
    int32_t   count;             /* +0x10  transforms there is room for */
} ShortLivedPose;
_Static_assert(sizeof(ShortLivedPose) == 0x14, "ShortLivedPose size");
enum { POSE_STACK_ALIGN = 0x10 };

static int32_t short_lived_bytes(int32_t count)
{
    return (int32_t)(((uint32_t)count * (uint32_t)sizeof(PoseTransform) + (POSE_STACK_ALIGN - 1u))
                     & ~(POSE_STACK_ALIGN - 1u));
}

static uint32_t short_lived_take(int32_t count)
{
    const uint32_t memory_va = GUEST_U32(POSE_MEMORY_VA), bytes = (uint32_t)short_lived_bytes(count);
    PoseMemory *memory = GUEST(PoseMemory, memory_va);
    if ((int32_t)bytes > memory->left)
        return guest_thiscall(pose_memory_vtable(memory_va)->stack_open, memory_va, 1, &bytes);
    const uint32_t block = memory->next;
    memory->next = block + bytes;
    memory->left -= (int32_t)bytes;
    return block;
}

static void short_lived_pose_construct(ShortLivedPose *pose, int32_t count)
{
    pose->array.data = 0;
    pose->array.count = 0;
    pose->array.capacity = POSE_ARRAY_NOT_OWN;
    const uint32_t block = short_lived_take(count);
    pose->array.data = block;
    pose->block = block;
    pose->count = count;
    pose->array.capacity = (uint32_t)count | POSE_ARRAY_NOT_OWN;
}

/* thiscall (count); ret 4; eax = the pose; two saved registers */
void ragdoll_glue_short_lived_pose_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const int32_t count = (int32_t)guest_arg(0);
    g_esp = entry - 8u;
    short_lived_pose_construct(GUEST(ShortLivedPose, self), count);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* the manager's four words about its chunk: next, left, chunk, base */
static int pose_stack_ranges(GuestRange *out, int max, int n)
{
    return add_write_range(out, max, n, GUEST_U32(POSE_MEMORY_VA) + (uint32_t)offsetof(PoseMemory, next),
                           sizeof(PoseMemory) - offsetof(PoseMemory, next));
}

/* The pose and the manager's words. When the chunk is full also the allocation of a new one, declared with
 * its block, whose head is written; -1 only where memory_alloc_16_object_writes declines. */
int ragdoll_writes_short_lived_pose_construct(GuestRange *out, int max)
{
    const PoseMemory *memory = GUEST(const PoseMemory, GUEST_U32(POSE_MEMORY_VA));
    const int32_t bytes = short_lived_bytes((int32_t)guest_arg(0));
    int n = add_write_range(out, max, 0, g_ecx, sizeof(ShortLivedPose));
    n = pose_stack_ranges(out, max, n);
    if (bytes <= memory->left)
        return n;
    if (!pose_memory_is_known())
        return -1;
    const uint32_t chunk = (uint32_t)(bytes > POSE_CHUNK_LEAST ? bytes : POSE_CHUNK_LEAST);
    return memory_alloc_16_object_writes(out, max, n, chunk + (uint32_t)sizeof(PoseChunkHead) + POSE_BLOCK_EXTRA);
}

/* does the block go back by closing the chunk? When it is the chunk's first, or there is no chunk */
static bool short_lived_closes_chunk(const ShortLivedPose *pose, const PoseMemory *memory)
{
    return short_lived_bytes(pose->count) != 0 && (pose->block == memory->base || memory->base == 0);
}

static void short_lived_pose_destroy(const ShortLivedPose *pose)
{
    const uint32_t memory_va = GUEST_U32(POSE_MEMORY_VA), bytes = (uint32_t)short_lived_bytes(pose->count);
    PoseMemory *memory = GUEST(PoseMemory, memory_va);
    if (short_lived_closes_chunk(pose, memory)) {
        const uint32_t args[2] = { pose->block, bytes };
        guest_thiscall(pose_memory_vtable(memory_va)->stack_close, memory_va, 2, args);
    } else {
        memory->next -= bytes;
        memory->left += (int32_t)bytes;
    }
    if (!(pose->array.capacity & POSE_ARRAY_NOT_OWN))
        pose_memory_give(pose->array.data, (uint32_t)pose_array_room(&pose->array) * (uint32_t)sizeof(PoseTransform));
}

/* thiscall; plain ret; two saved registers; no caller reads a result */
void ragdoll_glue_short_lived_pose_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    short_lived_pose_destroy(GUEST(const ShortLivedPose, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* The manager's words, and up to two frees: the chunk, and the array's own block when it outgrew the room. */
int ragdoll_writes_short_lived_pose_destroy(GuestRange *out, int max)
{
    const ShortLivedPose *pose = GUEST(const ShortLivedPose, g_ecx);
    const PoseMemory *memory = GUEST(const PoseMemory, GUEST_U32(POSE_MEMORY_VA));
    const bool closes = short_lived_closes_chunk(pose, memory);
    const uint32_t own = pose->array.capacity & POSE_ARRAY_NOT_OWN ? 0 : pose->array.data;
    const uint32_t chunk = closes ? memory->base - (uint32_t)sizeof(PoseChunkHead) : 0;
    const int n = pose_stack_ranges(out, max, 0);
    if (!pose_memory_is_known())
        return -1;
    if (own && chunk)
        return memory_free_two_writes(out, max, n, chunk, own);
    return own || chunk ? memory_free_writes(out, max, n, own ? own : chunk) : n;
}

/* ------------------------------------------------ the ragdoll */

typedef struct {
    uint32_t unknown_0x00;
    uint32_t name;               /* +0x04  the CRC of its name */
    uint8_t  unknown_0x08[0x18];
    uint32_t position[3];        /* +0x20  floats, as bits */
    uint8_t  unknown_0x2C[0x14];
    uint32_t orientation[4];     /* +0x40 */
    uint8_t  unknown_0x50[0xA0];
} SkeletonBone;
_Static_assert(offsetof(SkeletonBone, position) == 0x20, "SkeletonBone layout");
_Static_assert(offsetof(SkeletonBone, orientation) == 0x40, "SkeletonBone layout");
_Static_assert(sizeof(SkeletonBone) == 0xF0, "SkeletonBone size");
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t bones; } DrawnSkeleton;          /* +0x4C  SkeletonBone[] */
_Static_assert(offsetof(DrawnSkeleton, bones) == 0x4C, "DrawnSkeleton layout");

/* how hard the ragdoll pulls one limb towards a pose; which number is which is not known */
typedef struct { float gain[3], limit[2]; } LimbPull;
_Static_assert(sizeof(LimbPull) == 0x14, "LimbPull size");

/* 0x00237368, and 0x00237C18, which can pull its limbs towards a pose (+0x188 on) */
typedef struct {
    uint32_t  vtable;
    uint8_t   unknown_0x04[0x14];
    uint32_t  entities;          /* +0x18  addresses */
    uint32_t  entity_count;      /* +0x1C */
    uint8_t   unknown_0x20[0x40];
    uint32_t  position[3];       /* +0x60  floats, as bits: where its owner is */
    uint32_t  orientation[4];    /* +0x6C */
    uint8_t   unknown_0x7C[0x0C];
    uint32_t  limbs;             /* +0x88  addresses of body objects */
    uint8_t   unknown_0x8C[8];
    uint32_t  class_name;        /* +0x94  a CRC */
    uint8_t   unknown_0x98[4];
    uint8_t   is_made;           /* +0x9C */
    uint8_t   unknown_0x9D[0x0B];
    uint32_t  motor;             /* +0xA8 */
    uint8_t   unknown_0xAC[0x28];
    PoseMapper mapper;           /* +0xD4 */
    uint8_t   unknown_0xF4[0x1C];
    uint32_t  owner;             /* +0x110  PlacedOwner * */
    uint32_t  skeleton;          /* +0x114  DrawnSkeleton * */
    uint8_t   unknown_0x118[4];
    uint32_t  limb_count;        /* +0x11C */
    uint32_t  bone_count;        /* +0x120 */
    uint8_t   unknown_0x124[0x24];
    PoseArray corrections;       /* +0x148  for each bone the address of a matrix, or 0 */
    uint8_t   moves_bones;       /* +0x154  the pose's positions count, not only its turns */
    uint8_t   has_root;          /* +0x155  bone 1 stays in place and the owner is moved instead */
    uint8_t   unknown_0x156[0x0A];
    uint32_t  saved_position[3];     /* +0x160  where the owner is to be put */
    uint32_t  saved_orientation[4];  /* +0x16C */
    uint8_t   unknown_0x17C[0x0C];
    uint32_t  pulls;             /* +0x188  LimbPull[limb_count] */
    uint32_t  pull_rate;         /* +0x18C  a float; the motor is handed 1 / this */
} Ragdoll;
_Static_assert(offsetof(Ragdoll, position) == 0x60, "Ragdoll layout");
_Static_assert(offsetof(Ragdoll, limbs) == 0x88, "Ragdoll layout");
_Static_assert(offsetof(Ragdoll, class_name) == 0x94, "Ragdoll layout");
_Static_assert(offsetof(Ragdoll, is_made) == 0x9C, "Ragdoll layout");
_Static_assert(offsetof(Ragdoll, motor) == 0xA8, "Ragdoll layout");
_Static_assert(offsetof(Ragdoll, mapper) == 0xD4, "Ragdoll layout");
_Static_assert(offsetof(Ragdoll, owner) == 0x110, "Ragdoll layout");
_Static_assert(offsetof(Ragdoll, limb_count) == 0x11C, "Ragdoll layout");
_Static_assert(offsetof(Ragdoll, corrections) == 0x148, "Ragdoll layout");
_Static_assert(offsetof(Ragdoll, moves_bones) == 0x154, "Ragdoll layout");
_Static_assert(offsetof(Ragdoll, saved_position) == 0x160, "Ragdoll layout");
_Static_assert(offsetof(Ragdoll, saved_orientation) == 0x16C, "Ragdoll layout");
_Static_assert(offsetof(Ragdoll, pulls) == 0x188, "Ragdoll layout");
_Static_assert(offsetof(Ragdoll, pull_rate) == 0x18C, "Ragdoll layout");

/* the part of a character or a thing that knows where it is */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t place; } PlacedOwner;            /* +0x18  that part's vtable */
_Static_assert(offsetof(PlacedOwner, place) == 0x18, "PlacedOwner layout");
typedef struct {
    uint32_t position;           /* +0x00  () -> three floats */
    uint32_t orientation;        /* +0x04  () -> four floats */
    uint32_t set_position;       /* +0x08  (three floats *, 1) */
    uint32_t set_orientation;    /* +0x0C  (four floats *, 1) */
} OwnerPlaceVtable;
#define OWNER_POSITION_VA    0x00011F20u         /* the only method of all the classes: an address in the owner's node */
#define OWNER_ORIENTATION_VA 0x00011F30u

/* of a limb's body object (class 0x002377C8, contact.c) */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t get_position;       /* +0x1C  (three floats *) */
    uint32_t position;           /* +0x20  () -> three floats */
    uint8_t  unknown_0x24[0x0C];
    uint32_t get_orientation;    /* +0x30  (four floats *) */
    uint32_t orientation;        /* +0x34  () -> four floats */
} LimbPlaceVtable;
_Static_assert(offsetof(LimbPlaceVtable, position) == 0x20, "LimbPlaceVtable layout");
_Static_assert(offsetof(LimbPlaceVtable, get_orientation) == 0x30, "LimbPlaceVtable layout");
#define LIMB_GET_POSITION_VA    0x0012C3E0u
#define LIMB_POSITION_VA        0x0012C340u
#define LIMB_GET_ORIENTATION_VA 0x0012C480u
#define LIMB_ORIENTATION_VA     0x0012CE10u
/* what a limb keeps of the answers */
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t position[3], orientation[4]; } LimbKeptPlace;
_Static_assert(offsetof(LimbKeptPlace, orientation) == 0x38, "LimbKeptPlace layout");

#define RAGDOLL_ORIGIN_VA  0x00278BECu           /* three floats */
#define RAGDOLL_NO_TURN_VA 0x002509CCu           /* four floats: 0, 0, 0, 1 */
#define MATRIX_FROM_PLACE_VA 0x000D5FD0u         /* thiscall (matrix), (position, quaternion, scale) */
#define MATRIX_INVERSE_VA  0x000D6110u           /* registers: out, matrix */
#define MATRIX_MULTIPLY_VA 0x000D6480u           /* registers: out, a; (b) */
#define MATRIX_TO_QUAT_VA  0x000D5710u           /* registers: out, matrix */
#define QUAT_TO_MATRIX_VA  0x000D58C0u           /* registers: out, quaternion */
#define QUAT_NORMALIZE_VA  0x000D5CC0u           /* thiscall (quaternion) */
typedef struct { float row[4][4]; } RagdollMatrix;

static const OwnerPlaceVtable *owner_place_vtable(uint32_t owner)
{
    return GUEST(const OwnerPlaceVtable, GUEST(const PlacedOwner, owner)->place);
}
static uint32_t owner_place(uint32_t owner) { return owner + (uint32_t)offsetof(PlacedOwner, place); }

static uint32_t first_limb(const Ragdoll *ragdoll) { return GUEST_U32(ragdoll->limbs); }
static const LimbPlaceVtable *limb_place_vtable(uint32_t limb) { return GUEST(const LimbPlaceVtable, GUEST_U32(limb)); }

static uint32_t bone_address(const Ragdoll *ragdoll, uint32_t index)
{
    return GUEST(const DrawnSkeleton, ragdoll->skeleton)->bones + index * (uint32_t)sizeof(SkeletonBone);
}

/* 0x00126190: put the owner where the ragdoll was saved to be. The ragdoll notes only the position (kept). */
static void ragdoll_put_owner_back(uint32_t ragdoll_va)
{
    Ragdoll *ragdoll = GUEST(Ragdoll, ragdoll_va);
    const uint32_t position[2] = { ragdoll_va + (uint32_t)offsetof(Ragdoll, saved_position), 1 };
    const uint32_t orientation[2] = { ragdoll_va + (uint32_t)offsetof(Ragdoll, saved_orientation), 1 };
    memcpy(ragdoll->position, ragdoll->saved_position, sizeof ragdoll->position);
    guest_thiscall(owner_place_vtable(ragdoll->owner)->set_position, owner_place(ragdoll->owner), 2, position);
    guest_thiscall(owner_place_vtable(ragdoll->owner)->set_orientation, owner_place(ragdoll->owner), 2, orientation);
}

/* thiscall; plain ret; one saved register; no caller reads a result */
void ragdoll_glue_put_owner_back(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    ragdoll_put_owner_back(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x001261E0, 0x001261F0, 0x00126200: ask the motor for the limbs' pose; turn a pose of the bones into one of
 * the limbs and back. */
typedef struct { uint8_t unknown_0x00[8]; uint32_t limb_pose; } RagdollMotorVtable;    /* +0x08  (pose *) */
_Static_assert(offsetof(RagdollMotorVtable, limb_pose) == 8, "RagdollMotorVtable layout");

static void ragdoll_limb_pose(const Ragdoll *ragdoll, uint32_t pose)
{
    guest_thiscall(GUEST(const RagdollMotorVtable, GUEST_U32(ragdoll->motor))->limb_pose, ragdoll->motor, 1, &pose);
}

static void ragdoll_bones_to_limbs(uint32_t ragdoll_va, uint32_t bone_pose, uint32_t limb_pose)
{
    const uint32_t mapper = ragdoll_va + (uint32_t)offsetof(Ragdoll, mapper), args[2] = { bone_pose, limb_pose };
    guest_thiscall(GUEST(const PoseMapperVtable, GUEST_U32(mapper))->bones_to_limbs, mapper, 2, args);
}

static void ragdoll_limbs_to_bones(uint32_t ragdoll_va, uint32_t limb_pose, uint32_t bone_pose)
{
    const uint32_t mapper = ragdoll_va + (uint32_t)offsetof(Ragdoll, mapper), args[2] = { limb_pose, bone_pose };
    guest_thiscall(GUEST(const PoseMapperVtable, GUEST_U32(mapper))->limbs_to_bones, mapper, 2, args);
}

/* Tail jumps whose targets pop the caller's arguments: one for the motor (0x00189730, ret 4), two for the
 * mapper (0x00189E70 and 0x00189FA0, ret 8). The caller, 0x00133B70, reads no result. */
void ragdoll_glue_limb_pose(void)      { ragdoll_limb_pose(GUEST(const Ragdoll, g_ecx), guest_arg(0)); guest_return(4); }
void ragdoll_glue_bones_to_limbs(void) { ragdoll_bones_to_limbs(g_ecx, guest_arg(0), guest_arg(1)); guest_return(8); }
void ragdoll_glue_limbs_to_bones(void) { ragdoll_limbs_to_bones(g_ecx, guest_arg(0), guest_arg(1)); guest_return(8); }

/* 0x00126210, 0x00126230 (slots +0x4C, +0x54): where the ragdoll's owner is, and how it is turned. */
static void ragdoll_position(const Ragdoll *ragdoll, uint32_t *out)
{
    for (int i = 0; i < 3; i++)
        out[i] = ragdoll->position[i];
}

static void ragdoll_orientation(const Ragdoll *ragdoll, uint32_t *out)
{
    for (int i = 0; i < 4; i++)
        out[i] = ragdoll->orientation[i];
}

/* thiscall (out); ret 4; eax = out */
void ragdoll_glue_position(void)
{
    const uint32_t out = guest_arg(0);
    ragdoll_position(GUEST(const Ragdoll, g_ecx), GUEST(uint32_t, out));
    g_eax = out;
    guest_return(4);
}

void ragdoll_glue_orientation(void)
{
    const uint32_t out = guest_arg(0);
    ragdoll_orientation(GUEST(const Ragdoll, g_ecx), GUEST(uint32_t, out));
    g_eax = out;
    guest_return(4);
}

int ragdoll_writes_position(GuestRange *out, int max)    { return add_write_range(out, max, 0, guest_arg(0), 3 * sizeof(uint32_t)); }
int ragdoll_writes_orientation(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(0), 4 * sizeof(uint32_t)); }

/* 0x00126300: where the owner has to stand for bone 1 of the skeleton to be where the first limb's body is:
 *     owner = inverse(bone 1 in the model) * (the limb in the world)
 * Nothing is done for a skeleton of one bone. */
typedef struct {
    uint8_t       unknown_0x00[0x14];
    float         scale[3];      /* +0x14 */
    RagdollMatrix owner;         /* +0x20 */
    RagdollMatrix bone;          /* +0x60 */
    RagdollMatrix limb;          /* +0xA0 */
    RagdollMatrix bone_inverse;  /* +0xE0 */
} OwnerPlaceFrame;
_Static_assert(offsetof(OwnerPlaceFrame, owner) == 0x20, "OwnerPlaceFrame layout");
_Static_assert(sizeof(OwnerPlaceFrame) == 0x120, "OwnerPlaceFrame size");

static void owner_place_matrix(uint32_t frame_va, uint32_t matrix, uint32_t position, uint32_t orientation)
{
    const uint32_t args[3] = { position, orientation, frame_va + (uint32_t)offsetof(OwnerPlaceFrame, scale) };
    float *scale = GUEST(OwnerPlaceFrame, frame_va)->scale;
    scale[0] = scale[1] = scale[2] = *GUEST(const float, GAME_FLOAT_1_VA);
    guest_thiscall(MATRIX_FROM_PLACE_VA, matrix, 3, args);
}

static void ragdoll_owner_place(const Ragdoll *ragdoll, uint32_t position, uint32_t orientation, uint32_t frame_va)
{
    const uint32_t owner = frame_va + (uint32_t)offsetof(OwnerPlaceFrame, owner);
    const uint32_t bone = frame_va + (uint32_t)offsetof(OwnerPlaceFrame, bone);
    const uint32_t limb = frame_va + (uint32_t)offsetof(OwnerPlaceFrame, limb);
    const uint32_t bone_inverse = frame_va + (uint32_t)offsetof(OwnerPlaceFrame, bone_inverse);
    if (ragdoll->bone_count <= 1)
        return;
    const uint32_t root = bone_address(ragdoll, 1);
    owner_place_matrix(frame_va, bone, root + (uint32_t)offsetof(SkeletonBone, position),
                       root + (uint32_t)offsetof(SkeletonBone, orientation));
    guest_call(MATRIX_INVERSE_VA, bone_inverse, bone, 0, NULL);
    guest_thiscall(limb_place_vtable(first_limb(ragdoll))->get_position, first_limb(ragdoll), 1, &position);
    guest_thiscall(limb_place_vtable(first_limb(ragdoll))->get_orientation, first_limb(ragdoll), 1, &orientation);
    owner_place_matrix(frame_va, limb, position, orientation);
    guest_call(MATRIX_MULTIPLY_VA, owner, bone_inverse, 1, &limb);
    memcpy(GUEST(uint32_t, position), GUEST(const OwnerPlaceFrame, frame_va)->owner.row[3], 3 * sizeof(uint32_t));
    guest_call(MATRIX_TO_QUAT_VA, orientation, owner, 0, NULL);
}

/* thiscall (three floats *, four floats *); ret 8. The 16-byte aligned frame is 0x118 bytes and two saved
 * registers. 0x00133B70 reads no result; 0x00128920, the other caller, hands up what is left in eax, for a
 * slot (+0x64) whose other method, 0x00133B70, has no result either. */
void ragdoll_glue_owner_place(void)
{
    const uint32_t entry = g_esp, self = g_ecx, position = guest_arg(0), orientation = guest_arg(1);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(OwnerPlaceFrame);
    g_esp = frame;
    ragdoll_owner_place(GUEST(const Ragdoll, self), position, orientation, frame);
    g_esp = entry;
    guest_return(8);
}

/* The two results, and the orientation that a limb keeps when it is asked for its position (0x0012C3E0 of
 * class 0x002377C8, the class of every limb seen; -1 for another). */
int ragdoll_writes_owner_place(GuestRange *out, int max)
{
    const Ragdoll *ragdoll = GUEST(const Ragdoll, g_ecx);
    int n = add_write_range(out, max, 0, guest_arg(0), 3 * sizeof(uint32_t));
    n = add_write_range(out, max, n, guest_arg(1), 4 * sizeof(uint32_t));
    if (ragdoll->bone_count <= 1)
        return n;
    const uint32_t limb = first_limb(ragdoll);
    const LimbPlaceVtable *methods = limb_place_vtable(limb);
    if (methods->get_position != LIMB_GET_POSITION_VA || methods->get_orientation != LIMB_GET_ORIENTATION_VA
        || methods->orientation != LIMB_ORIENTATION_VA)
        return -1;
    return add_write_range(out, max, n, limb + (uint32_t)offsetof(LimbKeptPlace, orientation), 4 * sizeof(uint32_t));
}

/* Some bones of one class of character are modelled the other way round than their limbs: their turn gets a
 * correction, a matrix, on the way in and out. Both routines below have the two matrices at the same place. */
typedef struct {
    uint8_t       unknown_0x00[0x14];
    uint32_t      read_turn[4];      /* +0x14  0x00126EF0 */
    uint8_t       unknown_0x24[0x0C];
    RagdollMatrix turn;              /* +0x30 */
    RagdollMatrix corrected;         /* +0x70 */
} CorrectionFrame;
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t set_turn[4]; } CorrectionFrameSet;  /* +0x20  0x00126410 */
_Static_assert(offsetof(CorrectionFrame, read_turn) == 0x14, "CorrectionFrame layout");
_Static_assert(offsetof(CorrectionFrame, turn) == 0x30, "CorrectionFrame layout");
_Static_assert(sizeof(CorrectionFrame) == 0xB0, "CorrectionFrame size");
_Static_assert(offsetof(CorrectionFrameSet, set_turn) == 0x20, "CorrectionFrameSet layout");

/* `turn_va`: the quaternion, changed in place:  turn = normalize(correction * turn) */
static void bone_turn_correct(const Ragdoll *ragdoll, uint32_t index, uint32_t turn_va, uint32_t frame_va)
{
    const uint32_t turn = frame_va + (uint32_t)offsetof(CorrectionFrame, turn);
    const uint32_t corrected = frame_va + (uint32_t)offsetof(CorrectionFrame, corrected);
    if (GUEST(const uint32_t, ragdoll->corrections.data)[index]) {
        guest_call(QUAT_TO_MATRIX_VA, turn, turn_va, 0, NULL);
        guest_call(MATRIX_MULTIPLY_VA, corrected, GUEST(const uint32_t, ragdoll->corrections.data)[index], 1, &turn);
        guest_call(MATRIX_TO_QUAT_VA, turn_va, corrected, 0, NULL);
    }
    guest_thiscall(QUAT_NORMALIZE_VA, turn_va, 0, NULL);
}

/* 0x00126410: give a pose of the bones to the drawn skeleton. Bone 0 stays at the origin; so does bone 1 of a
 * ragdoll with a root, whose place the ragdoll notes from the first limb's body. */
static void bone_to_origin(uint32_t bone_va)
{
    SkeletonBone *bone = GUEST(SkeletonBone, bone_va);
    memcpy(bone->position, GUEST(const uint32_t, RAGDOLL_ORIGIN_VA), sizeof bone->position);
    memcpy(bone->orientation, GUEST(const uint32_t, RAGDOLL_NO_TURN_VA), sizeof bone->orientation);
}

static void ragdoll_note_limb_place(Ragdoll *ragdoll)
{
    uint32_t answer = guest_thiscall(limb_place_vtable(first_limb(ragdoll))->position, first_limb(ragdoll), 0, NULL);
    memcpy(ragdoll->position, GUEST(const uint32_t, answer), sizeof ragdoll->position);
    answer = guest_thiscall(limb_place_vtable(first_limb(ragdoll))->orientation, first_limb(ragdoll), 0, NULL);
    memcpy(ragdoll->orientation, GUEST(const uint32_t, answer), sizeof ragdoll->orientation);
}

static void ragdoll_pose_to_bones(Ragdoll *ragdoll, const PoseArray *pose, uint32_t frame_va)
{
    const uint32_t turn_va = frame_va + (uint32_t)offsetof(CorrectionFrameSet, set_turn);
    uint32_t *turn = GUEST(uint32_t, turn_va), first = 1;
    bone_to_origin(bone_address(ragdoll, 0));
    if (ragdoll->has_root) {
        bone_to_origin(bone_address(ragdoll, 1));
        ragdoll_note_limb_place(ragdoll);
        first = 2;
    }
    for (uint32_t i = first; i < (uint32_t)pose->count; i++) {
        SkeletonBone *bone = GUEST(SkeletonBone, bone_address(ragdoll, i));
        memcpy(turn, GUEST(const PoseTransform, pose->data)[i].orientation, sizeof bone->orientation);
        bone_turn_correct(ragdoll, i, turn_va, frame_va);
        if (ragdoll->moves_bones)
            memcpy(bone->position, GUEST(const PoseTransform, pose->data)[i].position, sizeof bone->position);
        memcpy(bone->orientation, turn, sizeof bone->orientation);
    }
}

/* thiscall (array of transforms); ret 4. The 16-byte aligned frame is 0xA4 bytes and three saved registers. No
 * caller reads a result (0x001338B0, slot +0x5C, hands it up; the slot is 0x00029B30 in the other classes,
 * which does nothing). */
void ragdoll_glue_pose_to_bones(void)
{
    const uint32_t entry = g_esp, self = g_ecx, pose = guest_arg(0);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(CorrectionFrame);
    g_esp = frame;
    ragdoll_pose_to_bones(GUEST(Ragdoll, self), GUEST(const PoseArray, pose), frame);
    g_esp = entry;
    guest_return(4);
}

static int bone_place_ranges(GuestRange *out, int max, int n, uint32_t bone)
{
    return add_write_range(out, max, n, bone + (uint32_t)offsetof(SkeletonBone, position),
                           offsetof(SkeletonBone, unknown_0x50) - offsetof(SkeletonBone, position));
}

static int ragdoll_place_ranges(GuestRange *out, int max, int n, uint32_t ragdoll_va)
{
    return add_write_range(out, max, n, ragdoll_va + (uint32_t)offsetof(Ragdoll, position),
                           offsetof(Ragdoll, unknown_0x7C) - offsetof(Ragdoll, position));
}

/* Each bone's place; with a root the ragdoll's own and what the first limb keeps of its answers (class
 * 0x002377C8, -1 for another). */
int ragdoll_writes_pose_to_bones(GuestRange *out, int max)
{
    const Ragdoll *ragdoll = GUEST(const Ragdoll, g_ecx);
    const uint32_t count = (uint32_t)GUEST(const PoseArray, guest_arg(0))->count, first = ragdoll->has_root ? 2 : 1;
    int n = 0;
    for (uint32_t i = 0; i < first || i < count; i++)
        if ((n = bone_place_ranges(out, max, n, bone_address(ragdoll, i))) < 0)
            return -1;
    if (!ragdoll->has_root)
        return n;
    const uint32_t limb = first_limb(ragdoll);
    const LimbPlaceVtable *methods = limb_place_vtable(limb);
    if (methods->position != LIMB_POSITION_VA || methods->orientation != LIMB_ORIENTATION_VA)
        return -1;
    n = ragdoll_place_ranges(out, max, n, g_ecx);
    return add_write_range(out, max, n, limb + (uint32_t)offsetof(LimbKeptPlace, position),
                           sizeof(LimbKeptPlace) - offsetof(LimbKeptPlace, position));
}

/* 0x00126EF0: read the pose of the bones off the drawn skeleton. Transform 0 is where the owner is, noted in
 * the ragdoll too; transform 1 of a ragdoll with a root is no turn at the origin. */
static void ragdoll_note_owner_place(Ragdoll *ragdoll)
{
    uint32_t answer = guest_thiscall(owner_place_vtable(ragdoll->owner)->position, owner_place(ragdoll->owner), 0, NULL);
    memcpy(ragdoll->position, GUEST(const uint32_t, answer), sizeof ragdoll->position);
    answer = guest_thiscall(owner_place_vtable(ragdoll->owner)->orientation, owner_place(ragdoll->owner), 0, NULL);
    memcpy(ragdoll->orientation, GUEST(const uint32_t, answer), sizeof ragdoll->orientation);
}

static void pose_transform_set(PoseTransform *transform, const uint32_t *position, const uint32_t *orientation)
{
    memcpy(transform->position, position, 3 * sizeof(uint32_t));
    transform->position[3] = 0;
    memcpy(transform->orientation, orientation, sizeof transform->orientation);
}

static void ragdoll_pose_from_bones(Ragdoll *ragdoll, uint32_t pose_va, uint32_t frame_va)
{
    PoseArray *pose = GUEST(PoseArray, pose_va);
    CorrectionFrame *frame = GUEST(CorrectionFrame, frame_va);
    const int32_t bones = (int32_t)ragdoll->bone_count;
    uint32_t position[3], first = 1;
    pose_array_reserve(pose_va, bones, (uint32_t)sizeof(PoseTransform));
    pose->count = bones;
    ragdoll_note_owner_place(ragdoll);
    pose_transform_set(GUEST(PoseTransform, pose->data), ragdoll->position, ragdoll->orientation);
    if (ragdoll->has_root) {
        PoseTransform *root = &GUEST(PoseTransform, pose->data)[1];
        memset(root, 0, sizeof *root);
        root->orientation[3] = GUEST_U32(GAME_FLOAT_1_VA);
        first = 2;
    }
    for (uint32_t i = first; i < (uint32_t)pose->count; i++) {
        const SkeletonBone *bone = GUEST(const SkeletonBone, bone_address(ragdoll, i));
        memcpy(position, bone->position, sizeof position);
        memcpy(frame->read_turn, bone->orientation, sizeof frame->read_turn);
        bone_turn_correct(ragdoll, i, frame_va + (uint32_t)offsetof(CorrectionFrame, read_turn), frame_va);
        pose_transform_set(&GUEST(PoseTransform, pose->data)[i], position, frame->read_turn);
    }
}

/* thiscall (array of transforms *); ret 4; the frame as above; no caller reads a result */
void ragdoll_glue_pose_from_bones(void)
{
    const uint32_t entry = g_esp, self = g_ecx, pose = guest_arg(0);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(CorrectionFrame);
    g_esp = frame;
    ragdoll_pose_from_bones(GUEST(Ragdoll, self), pose, frame);
    g_esp = entry;
    guest_return(4);
}

/* The array's count and transforms, and the ragdoll's own place. -1 when the array has to grow, which the
 * callers rule out by making it with room for all bones (0x00127B80), and for an owner of another kind. */
int ragdoll_writes_pose_from_bones(GuestRange *out, int max)
{
    const Ragdoll *ragdoll = GUEST(const Ragdoll, g_ecx);
    const uint32_t pose_va = guest_arg(0), first = ragdoll->has_root ? 2 : 1;
    const PoseArray *pose = GUEST(const PoseArray, pose_va);
    const uint32_t transforms = ragdoll->bone_count > first ? ragdoll->bone_count : first;
    const OwnerPlaceVtable *methods = owner_place_vtable(ragdoll->owner);
    if (pose_array_room(pose) < (int32_t)ragdoll->bone_count || methods->position != OWNER_POSITION_VA
        || methods->orientation != OWNER_ORIENTATION_VA)
        return -1;
    int n = add_write_range(out, max, 0, pose_va, sizeof(PoseArray));
    n = ragdoll_place_ranges(out, max, n, g_ecx);
    return add_write_range(out, max, n, pose->data, transforms * (uint32_t)sizeof(PoseTransform));
}

/* 0x00127790: find the bones that need a correction: two, known by name, of one class of character. */
#define CORRECTED_CLASS         0x98C0517Fu      /* CRCs; the names are not known */
#define CORRECTED_BONE_1        0xFBE65802u
#define CORRECTED_BONE_2        0xE1A14C3Bu
#define CORRECTION_1_VA         0x002593C0u      /* a matrix: x and y turned round */
#define CORRECTION_2_VA         0x00259380u      /* a matrix: x and z turned round */

static void corrections_resize(uint32_t corrections_va, int32_t old_count, int32_t count)
{
    const PoseArray *corrections = GUEST(const PoseArray, corrections_va);
    if (count <= old_count)
        return;
    pose_array_reserve(corrections_va, count, (uint32_t)sizeof(uint32_t));
    for (int32_t i = old_count; i < count; i++)
        GUEST(uint32_t, corrections->data)[i] = 0;
}

static void ragdoll_find_corrections(uint32_t ragdoll_va)
{
    Ragdoll *ragdoll = GUEST(Ragdoll, ragdoll_va);
    const int32_t bones = (int32_t)ragdoll->bone_count;
    corrections_resize(ragdoll_va + (uint32_t)offsetof(Ragdoll, corrections), ragdoll->corrections.count, bones);
    ragdoll->corrections.count = bones;
    for (uint32_t i = 0; i < ragdoll->bone_count; i++) {
        const uint32_t name = GUEST(const SkeletonBone, bone_address(ragdoll, i))->name;
        uint32_t *correction = &GUEST(uint32_t, ragdoll->corrections.data)[i];
        if (*correction)
            *correction = 0;
        if (ragdoll->class_name != CORRECTED_CLASS)
            continue;
        if (name == CORRECTED_BONE_1)
            *correction = CORRECTION_1_VA;
        else if (name == CORRECTED_BONE_2)
            *correction = CORRECTION_2_VA;
    }
}

/* thiscall; plain ret; four saved registers; neither caller reads a result. The array grows once for each
 * ragdoll, at its first call: ragdoll_writes_decline. */
void ragdoll_glue_find_corrections(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    ragdoll_find_corrections(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x001337D0: every limb is pulled with full strength again. */
#define PULL_LIMIT_VA 0x0022A9F8u                /* 10000.0f */

static void ragdoll_reset_pulls(const Ragdoll *ragdoll)
{
    const float one = *GUEST(const float, GAME_FLOAT_1_VA), limit = *GUEST(const float, PULL_LIMIT_VA);
    for (uint32_t i = 0; i < ragdoll->limb_count; i++) {
        LimbPull *pull = &GUEST(LimbPull, ragdoll->pulls)[i];
        pull->gain[0] = pull->gain[1] = pull->gain[2] = one;
        pull->limit[0] = pull->limit[1] = limit;
    }
}

/* thiscall; plain ret; both callers put their own result in eax */
void ragdoll_glue_reset_pulls(void)
{
    ragdoll_reset_pulls(GUEST(const Ragdoll, g_ecx));
    guest_return(0);
}

/* the array; and its address, which is not written, for a ragdoll without limbs */
int ragdoll_writes_reset_pulls(GuestRange *out, int max)
{
    const Ragdoll *ragdoll = GUEST(const Ragdoll, g_ecx);
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(Ragdoll, pulls), sizeof(uint32_t));
    if (ragdoll->limb_count > READABLE_SNAP_BYTES / sizeof(LimbPull))
        return -1;
    return add_write_range(out, max, n, ragdoll->pulls, ragdoll->limb_count * (uint32_t)sizeof(LimbPull));
}

/* 0x001338D0 (slot +0x58 of 0x00237C18): start from the pose on the screen, as the plain ragdoll does. */
#define RAGDOLL_START_VA 0x00127E50u             /* thiscall () */

static void pulled_ragdoll_start(uint32_t ragdoll) { guest_thiscall(RAGDOLL_START_VA, ragdoll, 0, NULL); }

/* a tail jump with a plain ret; the slot's callers read no result */
void ragdoll_glue_pulled_start(void)
{
    pulled_ragdoll_start(g_ecx);
    guest_return(0);
}

/* 0x001338E0 (slot +0x60 of the same): how fast the limbs are pulled. `rate`: a float's bits */
static void ragdoll_set_pull_rate(Ragdoll *ragdoll, uint32_t rate) { ragdoll->pull_rate = rate; }

/* thiscall (float); ret 4; eax is left alone */
void ragdoll_glue_set_pull_rate(void)
{
    ragdoll_set_pull_rate(GUEST(Ragdoll, g_ecx), guest_arg(0));
    guest_return(4);
}

int ragdoll_writes_set_pull_rate(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(Ragdoll, pull_rate), sizeof(uint32_t));
}

/* 0x0012D7F0 (slot +0x0C of the ragdolls): has it been made? */
static uint8_t ragdoll_is_made(const Ragdoll *ragdoll) { return ragdoll->is_made; }

/* thiscall; plain ret; the byte in al, the rest of eax is the caller's */
void ragdoll_glue_is_made(void)
{
    g_eax = (g_eax & ~0xFFu) | ragdoll_is_made(GUEST(const Ragdoll, g_ecx));
    guest_return(0);
}

int ragdoll_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x0012FE80 (slot +0xAC of the ragdolls): is the simulation's object behind a body one of the ragdoll's?
 * *place = where the search stopped. */
typedef struct { uint32_t vtable, simulated; } BodyOfRagdoll;                          /* +0x04 */

static bool ragdoll_has_entity(const Ragdoll *ragdoll, const BodyOfRagdoll *body, uint32_t *place)
{
    const uint32_t end = ragdoll->entities + ragdoll->entity_count * (uint32_t)sizeof(uint32_t);
    for (*place = ragdoll->entities; *place != end; *place += (uint32_t)sizeof(uint32_t))
        if (GUEST_U32(*place) == body->simulated)
            return true;
    return false;
}

/* thiscall (body object); ret 4; the answer in al, above it the place where the search stopped */
void ragdoll_glue_has_entity(void)
{
    uint32_t place;
    const bool found = ragdoll_has_entity(GUEST(const Ragdoll, g_ecx), GUEST(const BodyOfRagdoll, guest_arg(0)), &place);
    g_eax = (place & ~0xFFu) | (found ? 1u : 0u);
    guest_return(4);
}

/* 0x00135520 (slot +0x64 of 0x00237FA8, a thing that is one body): the owner goes where the body is, and the
 * bone the body stands for goes back to the origin. Only for a body that forces move. */
#define MARK_UP_TREE_VA 0x000E27D0u              /* thiscall (flags): on the node and those above it */
enum { BONE_HAS_MOVED = 2 };
typedef struct {
    uint32_t vtable;             /* OneBodyStandInVtable * */
    uint8_t  unknown_0x04[0x14];
    uint32_t body;               /* +0x18 */
    uint8_t  unknown_0x1C[0x14];
    uint32_t owner;              /* +0x30  PlacedOwner *, may be 0 */
    uint32_t bone;               /* +0x34  SkeletonBone *, may be 0 */
} OneBodyStandIn;
_Static_assert(offsetof(OneBodyStandIn, body) == 0x18, "OneBodyStandIn layout");
_Static_assert(offsetof(OneBodyStandIn, bone) == 0x34, "OneBodyStandIn layout");
typedef struct { uint8_t unknown_0x00[0x6C]; uint32_t moves_freely; } OneBodyStandInVtable;     /* +0x6C  () -> bool */
_Static_assert(offsetof(OneBodyStandInVtable, moves_freely) == 0x6C, "OneBodyStandInVtable layout");

static void one_body_owner_follow(const OneBodyStandIn *thing)
{
    const OwnerPlaceVtable *methods = owner_place_vtable(thing->owner);
    uint32_t args[2] = { 0, 1 };
    args[0] = guest_thiscall(limb_place_vtable(thing->body)->position, thing->body, 0, NULL);
    guest_thiscall(methods->set_position, owner_place(thing->owner), 2, args);
    methods = owner_place_vtable(thing->owner);
    args[0] = guest_thiscall(limb_place_vtable(thing->body)->orientation, thing->body, 0, NULL);
    guest_thiscall(methods->set_orientation, owner_place(thing->owner), 2, args);
}

static void one_body_follow(uint32_t thing_va)
{
    static const uint32_t k_moved = BONE_HAS_MOVED;
    const OneBodyStandIn *thing = GUEST(const OneBodyStandIn, thing_va);
    if (!(guest_thiscall(GUEST(const OneBodyStandInVtable, thing->vtable)->moves_freely, thing_va, 0, NULL) & 0xFFu))
        return;
    if (!thing->owner)
        return;
    one_body_owner_follow(thing);
    if (!thing->bone)
        return;
    bone_to_origin(thing->bone);
    guest_thiscall(MARK_UP_TREE_VA, thing->bone, 1, &k_moved);
}

/* thiscall; plain ret; one saved register, two while the owner is moved; the slot has no result */
void ragdoll_glue_one_body_follow(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    one_body_follow(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00135690 (slot +0x0C of the same): has it been made? */
typedef struct { uint8_t unknown_0x00[0x2C]; uint8_t is_made; } OneBodyMade;           /* +0x2C */
_Static_assert(offsetof(OneBodyMade, is_made) == 0x2C, "OneBodyMade layout");
static uint8_t one_body_is_made(const OneBodyMade *thing) { return thing->is_made; }

/* thiscall; plain ret; the byte in al, the rest of eax is the caller's */
void ragdoll_glue_one_body_is_made(void)
{
    g_eax = (g_eax & ~0xFFu) | one_body_is_made(GUEST(const OneBodyMade, g_ecx));
    guest_return(0);
}

/* 0x000B8510 (capsule), 0x000B85F0 (sphere): make a copy of a shape in new memory: the first of the four routines
 * in the tables at 0x00231020 and 0x00231058 that the physics keeps for each kind of shape. */
#define CAPSULE_COPY_CONSTRUCT_VA 0x000B8000u /* thiscall (capsule *) -> itself */
#define SPHERE_COPY_CONSTRUCT_VA  0x000B8380u /* thiscall (sphere *) -> itself */
#define CAPSULE_COPY_HANDLER_VA   0x001AAF4Bu
#define SPHERE_COPY_HANDLER_VA    0x001AAF8Bu
static uint32_t capsule_shape_copy(uint32_t from) { return guest_thiscall(CAPSULE_COPY_CONSTRUCT_VA, shape_block(CAPSULE_BYTES), 1, &from); }
static uint32_t sphere_shape_copy(uint32_t from)  { return guest_thiscall(SPHERE_COPY_CONSTRUCT_VA, shape_block(SPHERE_BYTES), 1, &from); }

/* The exception record both put on the chain, over one word that keeps the new shape for the handler */
static uint32_t glue_shape_copy_frame_enter(uint32_t entry, uint32_t handler)
{
    const uint32_t chain = GUEST_U32(g_fs_base);
    GUEST_U32(entry - 0x04u) = 0xFFFFFFFFu;
    GUEST_U32(entry - 0x08u) = handler;
    GUEST_U32(entry - 0x0Cu) = chain;
    GUEST_U32(entry - 0x10u) = g_ecx;
    GUEST_U32(g_fs_base) = entry - 0x0Cu;
    g_esp = entry - 0x10u;
    return chain;
}

/* cdecl (the shape to copy); plain ret; eax = the copy */
void contact_glue_capsule_shape_copy(void)
{
    const uint32_t entry = g_esp, from = guest_arg(0), chain = glue_shape_copy_frame_enter(entry, CAPSULE_COPY_HANDLER_VA);
    g_eax = capsule_shape_copy(from);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}

void contact_glue_sphere_shape_copy(void)
{
    const uint32_t entry = g_esp, from = guest_arg(0), chain = glue_shape_copy_frame_enter(entry, SPHERE_COPY_HANDLER_VA);
    g_eax = sphere_shape_copy(from);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}


/* ------------------------------------------------ moving the simulation's entities and the limbs over them
 *
 * All of these wake the entity's group first (0x000BAF70) and then hand the vector to its motion. */
#define ENTITY_IS_AWAKE_VA 0x000BAF50u           /* thiscall (answer *) -> answer *; an entity in no group is not */
#define ENTITY_WAKE_VA     0x000BAF70u           /* thiscall () */
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t world;              /* +0x08  0: not in one */
    uint8_t  unknown_0x0C[0x30];
    uint32_t motion;             /* +0x3C */
    uint8_t  stays_in_world;     /* +0x40  not 0: not to be moved while it is in the world */
    uint8_t  unknown_0x41[3];
    uint32_t group;              /* +0x44  0 for none */
} PushedEntity;
_Static_assert(offsetof(PushedEntity, world) == 0x08, "PushedEntity layout");
_Static_assert(offsetof(PushedEntity, motion) == 0x3C, "PushedEntity layout");
_Static_assert(offsetof(PushedEntity, group) == 0x44, "PushedEntity layout");

/* what a motion can be told; each takes the address of four floats */
typedef struct {
    uint8_t  unknown_0x00[0x40];
    uint32_t set_position;       /* +0x40 */
    uint32_t set_orientation;    /* +0x44 */
    uint8_t  unknown_0x48[8];
    uint32_t set_velocity;       /* +0x50 */
    uint32_t set_spin;           /* +0x54 */
    uint32_t unknown_0x58;
    uint32_t add_impulse;        /* +0x5C */
    uint8_t  unknown_0x60[0x0C];
    uint32_t add_force;          /* +0x6C */
    uint32_t add_torque;         /* +0x70 */
} PushedMotionVtable;
_Static_assert(offsetof(PushedMotionVtable, set_velocity) == 0x50, "PushedMotionVtable layout");
_Static_assert(offsetof(PushedMotionVtable, add_impulse) == 0x5C, "PushedMotionVtable layout");
_Static_assert(offsetof(PushedMotionVtable, add_torque) == 0x70, "PushedMotionVtable layout");

static const PushedMotionVtable *pushed_motion_vtable(uint32_t entity_va)
{
    return GUEST(const PushedMotionVtable, GUEST_U32(GUEST(const PushedEntity, entity_va)->motion));
}

/* `answer_va`: room for one byte */
static void entity_wake(uint32_t entity_va, uint32_t answer_va)
{
    const PushedEntity *entity = GUEST(const PushedEntity, entity_va);
    const uint32_t answer = guest_thiscall(ENTITY_IS_AWAKE_VA, entity_va, 1, &answer_va);
    if (!*GUEST(const uint8_t, answer) && entity->group)
        guest_thiscall(ENTITY_WAKE_VA, entity_va, 0, NULL);
}

static void entity_tell_motion(uint32_t entity_va, uint32_t method, uint32_t vector)
{
    guest_thiscall(method, GUEST(const PushedEntity, entity_va)->motion, 1, &vector);
}

static bool entity_may_be_placed(const PushedEntity *entity) { return !entity->stays_in_world || !entity->world; }

/* 0x001246A0: turn an entity with a torque. */
static void entity_add_torque(uint32_t entity, uint32_t torque, uint32_t answer_va)
{
    entity_wake(entity, answer_va);
    entity_tell_motion(entity, pushed_motion_vtable(entity)->add_torque, torque);
}

/* 0x00126150: give an entity an impulse at its centre. */
static void entity_add_impulse(uint32_t entity, uint32_t impulse, uint32_t answer_va)
{
    entity_wake(entity, answer_va);
    entity_tell_motion(entity, pushed_motion_vtable(entity)->add_impulse, impulse);
}

/* 0x0012BFC0, 0x0012C010: put an entity somewhere, and turn it. It wakes even when it may not be moved. */
static void entity_set_position(uint32_t entity, uint32_t position, uint32_t answer_va)
{
    entity_wake(entity, answer_va);
    if (entity_may_be_placed(GUEST(const PushedEntity, entity)))
        entity_tell_motion(entity, pushed_motion_vtable(entity)->set_position, position);
}

static void entity_set_orientation(uint32_t entity, uint32_t orientation, uint32_t answer_va)
{
    entity_wake(entity, answer_va);
    if (entity_may_be_placed(GUEST(const PushedEntity, entity)))
        entity_tell_motion(entity, pushed_motion_vtable(entity)->set_orientation, orientation);
}

/* All four: thiscall (four floats *); ret 4; no caller reads a result. A local, whose last byte takes the
 * answer, and one saved register. The entity's group wakes: contact_writes_decline. */
void contact_glue_entity_add_torque(void)
{
    const uint32_t entry = g_esp, torque = guest_arg(0);
    g_esp = entry - 8u;
    entity_add_torque(g_ecx, torque, entry - 1u);
    g_esp = entry;
    guest_return(4);
}

void contact_glue_entity_add_impulse(void)
{
    const uint32_t entry = g_esp, impulse = guest_arg(0);
    g_esp = entry - 8u;
    entity_add_impulse(g_ecx, impulse, entry - 1u);
    g_esp = entry;
    guest_return(4);
}

void contact_glue_entity_set_position(void)
{
    const uint32_t entry = g_esp, position = guest_arg(0);
    g_esp = entry - 8u;
    entity_set_position(g_ecx, position, entry - 1u);
    g_esp = entry;
    guest_return(4);
}

void contact_glue_entity_set_orientation(void)
{
    const uint32_t entry = g_esp, orientation = guest_arg(0);
    g_esp = entry - 8u;
    entity_set_orientation(g_ecx, orientation, entry - 1u);
    g_esp = entry;
    guest_return(4);
}

/* 0x0012C670: push an entity with a force at its centre. A line from the centre, as long as the force, is
 * shown to whoever draws the simulation. */
#define DEBUG_LINES_VA       0x002873F8u         /* -> what the lines are given to */
#define DEBUG_LINES_TAG_VA   0x002873F4u
#define DEBUG_LINE_ADD_VA    0x0018CBE0u         /* thiscall (from, to, colour, tag) */
#define FORCE_LINE_COLOUR    0xFFFF0000u         /* red */
typedef struct {
    uint8_t     saved_and_answer[0x10];          /* two registers; the last byte is room for an answer */
    PhantomVec4 to, from;        /* +0x10, +0x20 */
} ForceFrame;
_Static_assert(offsetof(ForceFrame, from) == 0x20, "ForceFrame layout");

static void entity_add_force(uint32_t entity, uint32_t force_va, uint32_t frame_va)
{
    ForceFrame *frame = GUEST(ForceFrame, frame_va);
    const float *force = GUEST(const float, force_va);
    const uint32_t line[4] = { frame_va + (uint32_t)offsetof(ForceFrame, from), frame_va + (uint32_t)offsetof(ForceFrame, to),
                               FORCE_LINE_COLOUR, GUEST_U32(DEBUG_LINES_TAG_VA) };
    memcpy(&frame->from, GUEST(const EntityMotion, GUEST(const PushedEntity, entity)->motion)->centre, sizeof frame->from);
    for (int i = 0; i < 4; i++)
        frame->to.lane[i] = frame->from.lane[i] + force[i];
    guest_thiscall(DEBUG_LINE_ADD_VA, GUEST_U32(DEBUG_LINES_VA), 4, line);
    entity_wake(entity, frame_va + (uint32_t)offsetof(ForceFrame, to) - 1u);
    entity_tell_motion(entity, pushed_motion_vtable(entity)->add_force, force_va);
}

/* thiscall (four floats *); ret 4; no caller reads a result. The frame is aligned to 16 bytes. */
void contact_glue_entity_add_force(void)
{
    const uint32_t entry = g_esp, force = guest_arg(0);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(ForceFrame);
    g_esp = frame;
    entity_add_force(g_ecx, force, frame);
    g_esp = entry;
    guest_return(4);
}

/* 0x0012CF70, 0x0012D0D0, 0x0012D230: a limb's velocity, how fast it turns, and a torque on it; the last not
 * for a limb the game moves itself. Three floats come in, and go on to the entity with a 0 after them. */
typedef struct {
    uint8_t  saved_and_answer[0x10];             /* a register; the last byte is room for an answer */
    uint32_t vector[4];          /* +0x10  floats, as bits */
} LimbPushFrame;
_Static_assert(sizeof(LimbPushFrame) == 0x20, "LimbPushFrame size");

/* Makes the vector and wakes the entity. Returns the vector's address. */
static uint32_t limb_push_prepare(uint32_t entity, const uint32_t *three, uint32_t frame_va)
{
    LimbPushFrame *frame = GUEST(LimbPushFrame, frame_va);
    const uint32_t vector_va = frame_va + (uint32_t)offsetof(LimbPushFrame, vector);
    memcpy(frame->vector, three, 3 * sizeof(uint32_t));
    frame->vector[3] = 0;
    entity_wake(entity, vector_va - 1u);
    return vector_va;
}

static void limb_set_velocity(const Limb *limb, const uint32_t *velocity, uint32_t frame_va)
{
    const uint32_t entity = limb->entity, vector = limb_push_prepare(entity, velocity, frame_va);
    entity_tell_motion(entity, pushed_motion_vtable(entity)->set_velocity, vector);
}

static void limb_set_spin(const Limb *limb, const uint32_t *spin, uint32_t frame_va)
{
    const uint32_t entity = limb->entity, vector = limb_push_prepare(entity, spin, frame_va);
    entity_tell_motion(entity, pushed_motion_vtable(entity)->set_spin, vector);
}

static void limb_add_torque(uint32_t limb_va, const uint32_t *torque, uint32_t frame_va)
{
    if (limb_answers(limb_va, game_body_vtable(limb_va)->is_keyframed))
        return;
    const uint32_t entity = GUEST(const Limb, limb_va)->entity, vector = limb_push_prepare(entity, torque, frame_va);
    entity_tell_motion(entity, pushed_motion_vtable(entity)->add_torque, vector);
}

static uint32_t limb_push_frame(uint32_t entry) { return ((entry - 4u) & ~15u) - (uint32_t)sizeof(LimbPushFrame); }

/* All three: thiscall (three floats *); ret 4; no caller reads a result; a frame aligned to 16 bytes. */
void contact_glue_limb_set_velocity(void)
{
    const uint32_t entry = g_esp, frame = limb_push_frame(entry), velocity = guest_arg(0);
    g_esp = frame;
    limb_set_velocity(GUEST(const Limb, g_ecx), GUEST(const uint32_t, velocity), frame);
    g_esp = entry;
    guest_return(4);
}

void contact_glue_limb_set_spin(void)
{
    const uint32_t entry = g_esp, frame = limb_push_frame(entry), spin = guest_arg(0);
    g_esp = frame;
    limb_set_spin(GUEST(const Limb, g_ecx), GUEST(const uint32_t, spin), frame);
    g_esp = entry;
    guest_return(4);
}

void contact_glue_limb_add_torque(void)
{
    const uint32_t entry = g_esp, frame = limb_push_frame(entry), torque = guest_arg(0);
    g_esp = frame;
    limb_add_torque(g_ecx, GUEST(const uint32_t, torque), frame);
    g_esp = entry;
    guest_return(4);
}

/* ------------------------------------------------ one number for a whole ragdoll
 *
 * 0x0012F950, 0x0012F8F0, 0x0012F9B0, 0x0012FA10 (slots +0xA0, +0x9C, +0xA4, +0xA8 of the ragdolls): the
 * limb's method (0x0012C530, 0x0012C550, 0x0012C570, 0x0012C5B0) for the one body, or for every limb. */
#define LIMB_SET_ENTITY_4C_VA 0x0012C530u        /* thiscall (float) */
#define LIMB_SET_ENTITY_50_VA 0x0012C550u

static void ragdoll_tell_limbs(const RagdollBodies *bodies, uint32_t limb_method, uint32_t value)
{
    if (bodies->whole) {
        guest_thiscall(limb_method, bodies->whole, 1, &value);
        return;
    }
    for (uint32_t limb = bodies->limbs; limb != ragdoll_limbs_end(bodies); limb += (uint32_t)sizeof(uint32_t))
        guest_thiscall(limb_method, GUEST_U32(limb), 1, &value);
}

static void ragdoll_set_entity_4c(const RagdollBodies *bodies, uint32_t value) { ragdoll_tell_limbs(bodies, LIMB_SET_ENTITY_4C_VA, value); }
static void ragdoll_set_entity_50(const RagdollBodies *bodies, uint32_t value) { ragdoll_tell_limbs(bodies, LIMB_SET_ENTITY_50_VA, value); }
static void ragdoll_set_motion_14(const RagdollBodies *bodies, uint32_t value) { ragdoll_tell_limbs(bodies, LIMB_MOTION_SET_14_VA, value); }
static void ragdoll_set_motion_18(const RagdollBodies *bodies, uint32_t value) { ragdoll_tell_limbs(bodies, LIMB_MOTION_SET_18_VA, value); }

/* All four: thiscall (float); ret 4; no result. Three saved registers in the loop; for the one body a tail
 * jump, whose callee does not look at the stack above its argument. */
void ragdoll_glue_set_entity_4c(void)
{
    const uint32_t entry = g_esp, value = guest_arg(0);
    g_esp = entry - 0x0Cu;
    ragdoll_set_entity_4c(GUEST(const RagdollBodies, g_ecx), value);
    g_esp = entry;
    guest_return(4);
}

void ragdoll_glue_set_entity_50(void)
{
    const uint32_t entry = g_esp, value = guest_arg(0);
    g_esp = entry - 0x0Cu;
    ragdoll_set_entity_50(GUEST(const RagdollBodies, g_ecx), value);
    g_esp = entry;
    guest_return(4);
}

void ragdoll_glue_set_motion_14(void)
{
    const uint32_t entry = g_esp, value = guest_arg(0);
    g_esp = entry - 0x0Cu;
    ragdoll_set_motion_14(GUEST(const RagdollBodies, g_ecx), value);
    g_esp = entry;
    guest_return(4);
}

void ragdoll_glue_set_motion_18(void)
{
    const uint32_t entry = g_esp, value = guest_arg(0);
    g_esp = entry - 0x0Cu;
    ragdoll_set_motion_18(GUEST(const RagdollBodies, g_ecx), value);
    g_esp = entry;
    guest_return(4);
}

/* The one float of each limb's entity or motion; and the ragdoll's word for the one body, which is not written,
 * for a ragdoll without limbs. */
typedef int (*LimbWrites)(GuestRange *out, int max, uint32_t limb, uint32_t field);

static int limb_entity_writes(GuestRange *out, int max, uint32_t limb, uint32_t field)
{
    return add_write_range(out, max, 0, GUEST(const Limb, limb)->entity + field, sizeof(float));
}

static int ragdoll_limbs_writes(GuestRange *out, int max, LimbWrites limb_writes, uint32_t field)
{
    const RagdollBodies *bodies = GUEST(const RagdollBodies, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(RagdollBodies, whole), sizeof(uint32_t));
    if (bodies->whole) {
        const int more = limb_writes(out + n, max - n, bodies->whole, field);
        return more < 0 ? -1 : n + more;
    }
    for (uint32_t limb = bodies->limbs; limb != ragdoll_limbs_end(bodies); limb += (uint32_t)sizeof(uint32_t)) {
        const int more = limb_writes(out + n, max - n, GUEST_U32(limb), field);
        if (more < 0)
            return -1;
        n += more;
    }
    return n;
}

int ragdoll_writes_set_entity_4c(GuestRange *out, int max) { return ragdoll_limbs_writes(out, max, limb_entity_writes, (uint32_t)offsetof(TunedEntity, value_0x4C)); }
int ragdoll_writes_set_entity_50(GuestRange *out, int max) { return ragdoll_limbs_writes(out, max, limb_entity_writes, (uint32_t)offsetof(TunedEntity, value_0x50)); }
int ragdoll_writes_set_motion_14(GuestRange *out, int max) { return ragdoll_limbs_writes(out, max, limb_motion_writes, (uint32_t)offsetof(TunedMotion, value_0x14)); }
int ragdoll_writes_set_motion_18(GuestRange *out, int max) { return ragdoll_limbs_writes(out, max, limb_motion_writes, (uint32_t)offsetof(TunedMotion, value_0x18)); }

/* 0x0012F770, 0x0012F830 (slots +0x8C, +0x94): the velocity of a ragdoll, and how fast it turns: its one
 * body's, or its first limb's; none (three zeros) while nothing of the ragdoll is awake. */
#define LIMB_GET_VELOCITY_VA 0x0012D050u         /* thiscall (three floats *) */
#define LIMB_GET_SPIN_VA     0x0012D1B0u
typedef struct { uint8_t unknown_0x00[0x70]; uint32_t is_awake; } RagdollAwakeVtable;  /* +0x70  () -> bool */
_Static_assert(offsetof(RagdollAwakeVtable, is_awake) == 0x70, "RagdollAwakeVtable layout");

static void ragdoll_ask_limb(uint32_t ragdoll_va, uint32_t limb_method, uint32_t out)
{
    const RagdollBodies *bodies = GUEST(const RagdollBodies, ragdoll_va);
    if (!limb_answers(ragdoll_va, GUEST(const RagdollAwakeVtable, GUEST_U32(ragdoll_va))->is_awake)) {
        memcpy(GUEST(uint32_t, out), GUEST(const uint32_t, RAGDOLL_ORIGIN_VA), 3 * sizeof(uint32_t));
        return;
    }
    guest_thiscall(limb_method, bodies->whole ? bodies->whole : GUEST_U32(bodies->limbs), 1, &out);
}

static void ragdoll_velocity(uint32_t ragdoll, uint32_t out) { ragdoll_ask_limb(ragdoll, LIMB_GET_VELOCITY_VA, out); }
static void ragdoll_spin(uint32_t ragdoll, uint32_t out)     { ragdoll_ask_limb(ragdoll, LIMB_GET_SPIN_VA, out); }

/* Both: thiscall (out); ret 4; eax = out, also from the limb's methods; one saved register. */
void ragdoll_glue_velocity(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0);
    g_esp = entry - 4u;
    ragdoll_velocity(g_ecx, out);
    g_esp = entry;
    g_eax = out;
    guest_return(4);
}

void ragdoll_glue_spin(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0);
    g_esp = entry - 4u;
    ragdoll_spin(g_ecx, out);
    g_esp = entry;
    g_eax = out;
    guest_return(4);
}

/* ------------------------------------------------ a ragdoll's limbs and what joins them */

/* Of a ragdoll: what the simulation has of it, and which limbs it does without. */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t looked_at;          /* +0x0C  the limb a search is at; the first otherwise */
    uint8_t  unknown_0x10[0x14];
    uint32_t constraints;        /* +0x24  EntityConstraint *[] */
    uint32_t constraint_count;   /* +0x28 */
    uint32_t unknown_0x2C;
    uint32_t actions;            /* +0x30  WorldAction *[] */
    uint32_t action_count;       /* +0x34 */
    uint8_t  unknown_0x38[0x44];
    float    mass;               /* +0x7C  all limbs together */
    uint8_t  unknown_0x80[8];
    uint32_t limbs;              /* +0x88  Limb *[] */
    uint32_t limb_count;         /* +0x8C */
    uint8_t  unknown_0x90[0x7C];
    uint8_t  is_joined;          /* +0x10C  the joints go into the world with the limbs */
    uint8_t  unknown_0x10D[0x23];
    uint32_t left_out;           /* +0x130  bytes, one for each limb */
} RagdollJoints;
_Static_assert(offsetof(RagdollJoints, looked_at) == 0x0C, "RagdollJoints layout");
_Static_assert(offsetof(RagdollJoints, constraints) == 0x24, "RagdollJoints layout");
_Static_assert(offsetof(RagdollJoints, actions) == 0x30, "RagdollJoints layout");
_Static_assert(offsetof(RagdollJoints, mass) == 0x7C, "RagdollJoints layout");
_Static_assert(offsetof(RagdollJoints, limbs) == 0x88, "RagdollJoints layout");
_Static_assert(offsetof(RagdollJoints, is_joined) == 0x10C, "RagdollJoints layout");
_Static_assert(offsetof(RagdollJoints, left_out) == 0x130, "RagdollJoints layout");
enum { WORD = sizeof(uint32_t) };

static uint32_t joints_limbs_end(const RagdollJoints *r)       { return r->limbs + r->limb_count * WORD; }
static uint32_t joints_constraints_end(const RagdollJoints *r) { return r->constraints + r->constraint_count * WORD; }
static uint32_t joints_actions_end(const RagdollJoints *r)     { return r->actions + r->action_count * WORD; }
static bool joints_limb_left_out(const RagdollJoints *r, uint32_t i) { return GUEST(const uint8_t, r->left_out)[i] != 0; }

/* 0x001267B0 (slot +0x24 of the ragdolls): another mass for the whole. Every limb's mass is scaled alike, and
 * the ragdoll's is added up again from what the limbs then answer. */
#define LIMB_MASS_VA 0x0012C4E0u                 /* thiscall (); on the x87 */

static double limb_ask_mass(uint32_t limb)
{
    guest_thiscall(LIMB_MASS_VA, limb, 0, NULL);
    return guest_pop_st0();
}

static void ragdoll_set_mass(RagdollJoints *ragdoll, float mass)
{
    const float factor = mass / ragdoll->mass;
    uint32_t i = 0;
    ragdoll->mass = 0.0f;
    for (uint32_t at = ragdoll->limbs; at != joints_limbs_end(ragdoll); at += WORD, i++) {
        if (joints_limb_left_out(ragdoll, i))
            continue;
        const float limb_mass = (float)x87_mul(limb_ask_mass(GUEST_U32(at)), factor);
        uint32_t bits;
        memcpy(&bits, &limb_mass, sizeof bits);
        guest_thiscall(LIMB_SET_MASS_VA, GUEST_U32(at), 1, &bits);
        ragdoll->mass = (float)x87_add(limb_ask_mass(GUEST_U32(at)), ragdoll->mass);
    }
}

/* thiscall (float); ret 4; no result; three saved registers. The factor is kept in the argument's slot. */
void ragdoll_glue_set_mass(void)
{
    const uint32_t entry = g_esp;
    RagdollJoints *ragdoll = GUEST(RagdollJoints, g_ecx);
    const float mass = *GUEST(const float, entry + 4u);
    *GUEST(float, entry + 4u) = mass / ragdoll->mass;
    g_esp = entry - 0x0Cu;
    ragdoll_set_mass(ragdoll, mass);
    g_esp = entry;
    guest_return(4);
}

/* 0x00126840, 0x0012EC80 (slot +0x40 of two classes of ragdoll): put the ragdoll in the simulation's world or
 * take it out: its one body; or its limbs, its constraints and its actions. */
#define SIMULATION_WORLD_VA          0x00132020u /* () -> the world */
#define WORLD_CONSTRAINT_TAKE_OUT_VA 0x000BC110u /* thiscall (answer *, constraint) */
#define WORLD_CONSTRAINT_ADD_VA      0x000BC780u /* thiscall (constraint) */
#define WORLD_ACTION_TAKE_OUT_VA     0x000BB6A0u /* thiscall (action) */
#define WORLD_ACTION_ADD_VA          0x000BD600u /* thiscall (action) */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t inner; } WrappingConstraint;     /* +0x20  of kind C: the constraint inside */
_Static_assert(offsetof(WrappingConstraint, inner) == 0x20, "WrappingConstraint layout");

static void body_set_in_world(uint32_t body, uint32_t yes)
{
    const uint32_t args[2] = { yes, 0 };
    guest_thiscall(game_body_vtable(body)->set_in_world, body, 2, args);
}

/* `answer_va`: a word that takes the world's answer, which is not looked at */
static void world_let_constraint_go(uint32_t constraint, uint32_t answer_va)
{
    const uint32_t args[2] = { answer_va, constraint };
    guest_thiscall(WORLD_CONSTRAINT_TAKE_OUT_VA, guest_thiscall(SIMULATION_WORLD_VA, 0, 0, NULL), 2, args);
}

static uint32_t constraint_group(uint32_t constraint) { return GUEST(const EntityConstraint, constraint)->group; }

static uint32_t constraint_kind(uint32_t constraint)
{
    const uint32_t vtable = GUEST(const EntityConstraint, constraint)->vtable;
    return guest_thiscall(GUEST(const EntityConstraintVtable, vtable)->kind, constraint, 0, NULL);
}

static void ragdoll_leave_world(const RagdollJoints *ragdoll, uint32_t answer_va)
{
    for (uint32_t at = ragdoll->constraints; at != joints_constraints_end(ragdoll); at += WORD)
        if (constraint_group(GUEST_U32(at)))
            world_let_constraint_go(GUEST_U32(at), answer_va);
    for (uint32_t at = ragdoll->actions; at != joints_actions_end(ragdoll); at += WORD) {
        const uint32_t action = GUEST_U32(at);
        if (GUEST(const WorldAction, action)->world)
            guest_thiscall(WORLD_ACTION_TAKE_OUT_VA, guest_thiscall(SIMULATION_WORLD_VA, 0, 0, NULL), 1, &action);
    }
    for (uint32_t at = ragdoll->limbs; at != joints_limbs_end(ragdoll); at += WORD)
        body_set_in_world(GUEST_U32(at), 0);
}

/* The constraints and actions that are not in the world yet. A constraint inside another that the world has on
 * its own as well is taken out. */
static void ragdoll_join_limbs(const RagdollJoints *ragdoll, uint32_t answer_va)
{
    for (uint32_t at = ragdoll->constraints; at != joints_constraints_end(ragdoll); at += WORD) {
        const uint32_t constraint = GUEST_U32(at);
        if (!constraint_group(constraint))
            guest_thiscall(WORLD_CONSTRAINT_ADD_VA, guest_thiscall(SIMULATION_WORLD_VA, 0, 0, NULL), 1, &constraint);
    }
    for (uint32_t at = ragdoll->constraints; at != joints_constraints_end(ragdoll); at += WORD) {
        if (constraint_kind(GUEST_U32(at)) != CONSTRAINT_KIND_C)
            continue;
        const uint32_t inner = GUEST(const WrappingConstraint, GUEST_U32(at))->inner;
        if (constraint_group(inner))
            world_let_constraint_go(inner, answer_va);
    }
    for (uint32_t at = ragdoll->actions; at != joints_actions_end(ragdoll); at += WORD) {
        const uint32_t action = GUEST_U32(at);
        if (!GUEST(const WorldAction, action)->world)
            guest_thiscall(WORLD_ACTION_ADD_VA, guest_thiscall(SIMULATION_WORLD_VA, 0, 0, NULL), 1, &action);
    }
}

/* The first class: always done as asked; limbs left out stay out. */
static void ragdoll_set_in_world(uint32_t ragdoll_va, uint32_t yes, uint32_t answer_va)
{
    const RagdollJoints *ragdoll = GUEST(const RagdollJoints, ragdoll_va);
    const uint32_t whole = GUEST(const RagdollBodies, ragdoll_va)->whole;
    uint32_t i = 0;
    if (whole) {
        body_set_in_world(whole, yes);
        return;
    }
    if (!(yes & 0xFFu)) {
        ragdoll_leave_world(ragdoll, answer_va);
        return;
    }
    for (uint32_t at = ragdoll->limbs; at != joints_limbs_end(ragdoll); at += WORD, i++)
        if (!joints_limb_left_out(ragdoll, i))
            body_set_in_world(GUEST_U32(at), 1);
    if (ragdoll->is_joined)
        ragdoll_join_limbs(ragdoll, answer_va);
}

/* The other class: only when it is not so already, and with every limb. The answer has to be 1 to take it
 * out, and 0 to put it in. */
typedef struct { uint8_t unknown_0x00[0x44]; uint32_t is_in_world; } RagdollWorldVtable;        /* +0x44  () -> bool */
_Static_assert(offsetof(RagdollWorldVtable, is_in_world) == 0x44, "RagdollWorldVtable layout");

static uint8_t ragdoll_ask_in_world(uint32_t ragdoll_va)
{
    return (uint8_t)guest_thiscall(GUEST(const RagdollWorldVtable, GUEST_U32(ragdoll_va))->is_in_world, ragdoll_va, 0, NULL);
}

static void full_ragdoll_set_in_world(uint32_t ragdoll_va, uint32_t yes, uint32_t answer_va)
{
    const RagdollJoints *ragdoll = GUEST(const RagdollJoints, ragdoll_va);
    const uint32_t whole = GUEST(const RagdollBodies, ragdoll_va)->whole;
    const uint8_t wanted = (uint8_t)yes;
    if (whole) {
        body_set_in_world(whole, yes);
    } else if (wanted == 0) {
        if (ragdoll_ask_in_world(ragdoll_va) == 1)
            ragdoll_leave_world(ragdoll, answer_va);
    } else if (wanted == 1 && ragdoll_ask_in_world(ragdoll_va) == 0) {
        for (uint32_t at = ragdoll->limbs; at != joints_limbs_end(ragdoll); at += WORD)
            body_set_in_world(GUEST_U32(at), 1);
        ragdoll_join_limbs(ragdoll, answer_va);
    }
}

/* Both: thiscall (a dword whose low byte counts, a second one that is not used); ret 8; the slot's callers read
 * no result. Two or three saved registers. The world's answers go into the first argument's slot. */
void ragdoll_glue_set_in_world(void)
{
    const uint32_t entry = g_esp, yes = guest_arg(0);
    g_esp = entry - 0x0Cu;
    ragdoll_set_in_world(g_ecx, yes, entry + 4u);
    g_esp = entry;
    guest_return(8);
}

/* for the one body this is a tail jump, made with the second argument's slot set to 0 */
void ragdoll_glue_full_set_in_world(void)
{
    const uint32_t entry = g_esp, yes = guest_arg(0);
    if (GUEST(const RagdollBodies, g_ecx)->whole)
        GUEST_U32(entry + 8u) = 0;
    g_esp = entry - 8u;
    full_ragdoll_set_in_world(g_ecx, yes, entry + 4u);
    g_esp = entry;
    guest_return(8);
}

/* 0x001300A0 (from 0x00019C5D): one number for all of a ragdoll's joints of two kinds; what it does there is
 * not known. The first kind just keeps it, the second (0x001848C0) tells whoever solves the joint. */
#define JOINT_KIND_7_SET_VA 0x001848C0u          /* thiscall (float) */
enum { JOINT_KIND_2 = 2, JOINT_KIND_7 = 7 };
typedef struct { uint8_t unknown_0x00[0xD0]; uint32_t value; } JointOfKind2;           /* +0xD0  a float, as bits */
_Static_assert(offsetof(JointOfKind2, value) == 0xD0, "JointOfKind2 layout");

static void ragdoll_set_joint_value(const RagdollJoints *ragdoll, uint32_t value)
{
    for (uint32_t at = ragdoll->constraints; at != joints_constraints_end(ragdoll); at += WORD) {
        const uint32_t kind = constraint_kind(GUEST_U32(at));
        if (kind == JOINT_KIND_2)
            GUEST(JointOfKind2, GUEST_U32(at))->value = value;
        else if (kind == JOINT_KIND_7)
            guest_thiscall(JOINT_KIND_7_SET_VA, GUEST_U32(at), 1, &value);
    }
}

/* thiscall (float); ret 4; its caller reads no result; three saved registers */
void ragdoll_glue_set_joint_value(void)
{
    const uint32_t entry = g_esp, value = guest_arg(0);
    g_esp = entry - 0x0Cu;
    ragdoll_set_joint_value(GUEST(const RagdollJoints, g_ecx), value);
    g_esp = entry;
    guest_return(4);
}

/* 0x00130100 (slot +0xC0 of the ragdolls): do all limbs answer yes to 0x001378C0, which looks at the limb
 * noted in the ragdoll? The first is noted again afterwards; a ragdoll without limbs says no. */
#define NOTED_LIMB_ASK_VA 0x001378C0u            /* thiscall () -> bool */

static bool ragdoll_all_limbs_answer(uint32_t ragdoll_va)
{
    RagdollJoints *ragdoll = GUEST(RagdollJoints, ragdoll_va);
    bool yes = false;
    for (uint32_t at = ragdoll->limbs; at != joints_limbs_end(ragdoll); at += WORD) {
        ragdoll->looked_at = GUEST_U32(at);
        yes = limb_answers(ragdoll_va, NOTED_LIMB_ASK_VA);
        if (!yes)
            break;
    }
    ragdoll->looked_at = GUEST_U32(ragdoll->limbs);
    return yes;
}

/* thiscall; plain ret; the answer in al only; two saved registers */
void ragdoll_glue_all_limbs_answer(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    const bool yes = ragdoll_all_limbs_answer(g_ecx);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (yes ? 1u : 0u);
    guest_return(0);
}

int ragdoll_writes_all_limbs_answer(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(RagdollJoints, looked_at), sizeof(uint32_t));
}

/* 0x00133900 (slot +0xB8 of 0x00237C18): the character goes into another state, and with it the strength its
 * ragdoll is pulled with: none at all (0x00133840), or the first two limbs loose and the rest at three
 * quarters. 0x001339E0 (slot +0xBC): it leaves the state: full strength (0x001337D0). Both answer yes. */
#define RAGDOLL_LET_GO_VA      0x00133840u       /* thiscall () */
#define RAGDOLL_RESET_PULLS_VA 0x001337D0u       /* thiscall () */
#define PULL_LOOSE_LIMIT_VA    0x00229C44u       /* 100.0f */
#define PULL_PART_VA           0x002294A8u       /* 0.75f */
enum { RAGDOLL_STATES = 9, LOOSE_LIMBS = 2 };
typedef enum { PULL_AS_BEFORE, PULL_NONE, PULL_PART } RagdollPull;
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t state; } RagdollStateMessage;    /* +0x14 */
_Static_assert(offsetof(RagdollStateMessage, state) == 0x14, "RagdollStateMessage layout");
static const uint8_t k_state_pull[RAGDOLL_STATES] = {
    PULL_NONE, PULL_NONE, PULL_NONE, PULL_PART, PULL_PART, PULL_AS_BEFORE, PULL_AS_BEFORE, PULL_PART, PULL_PART,
};

static void ragdoll_pull_in_part(const Ragdoll *ragdoll)
{
    const float limit = *GUEST(const float, PULL_LOOSE_LIMIT_VA), part = *GUEST(const float, PULL_PART_VA);
    for (uint32_t i = 0; i < ragdoll->limb_count; i++) {
        LimbPull *pull = &GUEST(LimbPull, ragdoll->pulls)[i];
        pull->gain[0] = 0.0f;
        pull->gain[1] = pull->gain[2] = i < LOOSE_LIMBS ? 0.0f : part;
        pull->limit[0] = pull->limit[1] = limit;
    }
}

static bool ragdoll_enter_state(uint32_t ragdoll_va, const RagdollStateMessage *message)
{
    const uint8_t pull = message->state < RAGDOLL_STATES ? k_state_pull[message->state] : PULL_AS_BEFORE;
    if (pull == PULL_NONE)
        guest_thiscall(RAGDOLL_LET_GO_VA, ragdoll_va, 0, NULL);
    else if (pull == PULL_PART)
        ragdoll_pull_in_part(GUEST(const Ragdoll, ragdoll_va));
    return true;
}

static bool ragdoll_leave_state(uint32_t ragdoll_va)
{
    guest_thiscall(RAGDOLL_RESET_PULLS_VA, ragdoll_va, 0, NULL);
    return true;
}

/* Both: thiscall (message); ret 4; the answer in al only. The second does not look at its message. */
void ragdoll_glue_enter_state(void)
{
    const bool done = ragdoll_enter_state(g_ecx, GUEST(const RagdollStateMessage, guest_arg(0)));
    g_eax = (g_eax & ~0xFFu) | (done ? 1u : 0u);
    guest_return(4);
}

void ragdoll_glue_leave_state(void)
{
    const bool done = ragdoll_leave_state(g_ecx);
    g_eax = (g_eax & ~0xFFu) | (done ? 1u : 0u);
    guest_return(4);
}

/* 0x001339F0 (slot +0xD8 of 0x00237C18): make what pulls the limbs towards a pose. */
#define RAGDOLL_MOTOR_CONSTRUCT_VA 0x0018EB60u   /* thiscall (RagdollMotorInfo *) -> itself */
#define RAGDOLL_MOTOR_KIND 0x0Bu
enum { RAGDOLL_MOTOR_BYTES = 0x38 };
typedef struct {
    uint32_t entity_count;
    uint32_t unknown_0x04;       /* 0 here */
    uint32_t entities;           /* +0x08  0 when there are none */
    uint32_t second_list;        /* +0x0C  the same */
    uint32_t unknown_0x10;       /* 0 here */
    uint32_t pulls;              /* +0x14 */
} RagdollMotorInfo;
_Static_assert(sizeof(RagdollMotorInfo) == 0x18, "RagdollMotorInfo size");
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t second_list; int32_t second_count; } RagdollSecondList;    /* +0x3C */
_Static_assert(offsetof(RagdollSecondList, second_count) == 0x40, "RagdollSecondList layout");

static bool ragdoll_make_motor(uint32_t ragdoll_va, uint32_t info_va)
{
    Ragdoll *ragdoll = GUEST(Ragdoll, ragdoll_va);
    const RagdollSecondList *more = GUEST(const RagdollSecondList, ragdoll_va);
    const uint32_t manager = GUEST_U32(POSE_MEMORY_VA), args[2] = { RAGDOLL_MOTOR_BYTES, RAGDOLL_MOTOR_KIND };
    *GUEST(RagdollMotorInfo, info_va) = (RagdollMotorInfo){
        .entity_count = ragdoll->entity_count,
        .entities = ragdoll->entity_count ? ragdoll->entities : 0,
        .second_list = more->second_count > 0 ? more->second_list : 0,
        .pulls = ragdoll->pulls,
    };
    const uint32_t block = guest_thiscall(pose_memory_vtable(manager)->take, manager, 2, args);
    GUEST(ShapeHead, block)->bytes = RAGDOLL_MOTOR_BYTES;
    const uint32_t motor = guest_thiscall(RAGDOLL_MOTOR_CONSTRUCT_VA, block, 1, &info_va);
    ragdoll->motor = motor;
    return motor != 0;
}

/* thiscall; plain ret; the answer in al only. The frame is the information and two saved registers. */
void ragdoll_glue_make_motor(void)
{
    const uint32_t entry = g_esp, info = entry - (uint32_t)sizeof(RagdollMotorInfo);
    g_esp = info - 8u;
    const bool made = ragdoll_make_motor(g_ecx, info);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (made ? 1u : 0u);
    guest_return(0);
}

/* 0x00133B70 (slot +0x64 of 0x00237C18): the skeleton takes the ragdoll's pose, while the limbs are pulled
 * towards the pose the animation gives:
 *     the bones' pose is read off the skeleton,
 *     and, while a limb is awake, turned into one of the limbs and handed to the motor;
 *     the limbs' pose, from the simulation, is turned back into one of the bones,
 *     put on the skeleton, and the owner's place worked out from it. */
#define RAGDOLL_POSE_FROM_BONES_VA 0x00126EF0u   /* thiscall (PoseArray *) */
#define RAGDOLL_POSE_TO_BONES_VA   0x00126410u   /* thiscall (PoseArray *) */
#define RAGDOLL_LIMB_POSE_VA       0x001261E0u   /* thiscall (BonePose *) */
#define RAGDOLL_BONES_TO_LIMBS_VA  0x001261F0u   /* thiscall (bones, limbs) */
#define RAGDOLL_LIMBS_TO_BONES_VA  0x00126200u   /* thiscall (limbs, bones) */
#define RAGDOLL_OWNER_PLACE_VA     0x00126300u   /* thiscall (three floats *, four floats *) */
#define BONE_POSE_CONSTRUCT_VA     0x00189BD0u   /* thiscall (BoneParents *, PoseArray *) */
#define BONE_POSE_DESTROY_VA       0x00189CC0u   /* thiscall () */
#define SHORT_LIVED_POSE_CONSTRUCT_VA 0x00127B80u        /* thiscall (count) */
#define SHORT_LIVED_POSE_DESTROY_VA   0x00127BF0u        /* thiscall () */
typedef struct {
    uint8_t     unknown_0x000[0xAC];
    BoneParents limb_parents;    /* +0xAC */
    BoneParents bone_parents;    /* +0xC0 */
    uint8_t     unknown_0x0D4[0xBC];
    PoseArray   bone_transforms; /* +0x190  PoseTransform */
    uint8_t     unknown_0x19C[8];
    uint8_t     has_bone_pose;   /* +0x1A4 */
} PulledRagdoll;
_Static_assert(offsetof(PulledRagdoll, bone_parents) == 0xC0, "PulledRagdoll layout");
_Static_assert(offsetof(PulledRagdoll, bone_transforms) == 0x190, "PulledRagdoll layout");
_Static_assert(offsetof(PulledRagdoll, has_bone_pose) == 0x1A4, "PulledRagdoll layout");
typedef struct {
    uint32_t      saved[2];
    ShortLivedPose limb_transforms;  /* +0x08 */
    BonePose      limbs;         /* +0x1C */
    BonePose      bones;         /* +0x34 */
} PulledPoseFrame;
_Static_assert(offsetof(PulledPoseFrame, limbs) == 0x1C, "PulledPoseFrame layout");
_Static_assert(sizeof(PulledPoseFrame) == 0x4C, "PulledPoseFrame size");
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t pull_to; } PullingMotorVtable;   /* +0x0C  (pose *, float) */
_Static_assert(offsetof(PullingMotorVtable, pull_to) == 0x0C, "PullingMotorVtable layout");

static void pose_over_transforms(uint32_t pose, uint32_t parents, uint32_t transforms)
{
    const uint32_t args[2] = { parents, transforms };
    guest_thiscall(BONE_POSE_CONSTRUCT_VA, pose, 2, args);
}

static void ragdoll_pull_to_pose(uint32_t ragdoll_va, uint32_t bone_pose, uint32_t limb_pose)
{
    const Ragdoll *ragdoll = GUEST(const Ragdoll, ragdoll_va);
    const uint32_t poses[2] = { bone_pose, limb_pose };
    const uint32_t rate = ragdoll_va + (uint32_t)offsetof(Ragdoll, pull_rate);
    uint32_t pull[2] = { limb_pose, 0 };
    guest_thiscall(RAGDOLL_BONES_TO_LIMBS_VA, ragdoll_va, 2, poses);
    const float how_much = *GUEST(const float, GAME_FLOAT_1_VA) / *GUEST(const float, rate);
    memcpy(&pull[1], &how_much, sizeof how_much);
    guest_thiscall(GUEST(const PullingMotorVtable, GUEST_U32(ragdoll->motor))->pull_to, ragdoll->motor, 2, pull);
}

/* the bones' pose, and an empty one with room for the limbs' */
static void pulled_poses_open(uint32_t ragdoll_va, uint32_t frame_va)
{
    const Ragdoll *ragdoll = GUEST(const Ragdoll, ragdoll_va);
    const uint32_t limb_transforms = frame_va + (uint32_t)offsetof(PulledPoseFrame, limb_transforms);
    const uint32_t bone_transforms = ragdoll_va + (uint32_t)offsetof(PulledRagdoll, bone_transforms);
    guest_thiscall(RAGDOLL_POSE_FROM_BONES_VA, ragdoll_va, 1, &bone_transforms);
    GUEST(PulledRagdoll, ragdoll_va)->has_bone_pose = 1;
    pose_over_transforms(frame_va + (uint32_t)offsetof(PulledPoseFrame, bones),
                         ragdoll_va + (uint32_t)offsetof(PulledRagdoll, bone_parents), bone_transforms);
    guest_thiscall(SHORT_LIVED_POSE_CONSTRUCT_VA, limb_transforms, 1, &ragdoll->limb_count);
    const int32_t limbs = (int32_t)ragdoll->limb_count;
    pose_array_reserve(limb_transforms, limbs, (uint32_t)sizeof(PoseTransform));
    GUEST(PoseArray, limb_transforms)->count = limbs;
    pose_over_transforms(frame_va + (uint32_t)offsetof(PulledPoseFrame, limbs),
                         ragdoll_va + (uint32_t)offsetof(PulledRagdoll, limb_parents), limb_transforms);
}

static void pulled_ragdoll_follow(uint32_t ragdoll_va, uint32_t frame_va)
{
    const uint32_t limbs = frame_va + (uint32_t)offsetof(PulledPoseFrame, limbs);
    const uint32_t bones = frame_va + (uint32_t)offsetof(PulledPoseFrame, bones);
    const uint32_t transforms = bones + (uint32_t)offsetof(BonePose, transforms), back[2] = { limbs, bones };
    const uint32_t place[2] = { ragdoll_va + (uint32_t)offsetof(Ragdoll, saved_position),
                                ragdoll_va + (uint32_t)offsetof(Ragdoll, saved_orientation) };
    pulled_poses_open(ragdoll_va, frame_va);
    if (limb_answers(ragdoll_va, GUEST(const RagdollAwakeVtable, GUEST_U32(ragdoll_va))->is_awake))
        ragdoll_pull_to_pose(ragdoll_va, bones, limbs);
    guest_thiscall(RAGDOLL_LIMB_POSE_VA, ragdoll_va, 1, &limbs);
    guest_thiscall(RAGDOLL_LIMBS_TO_BONES_VA, ragdoll_va, 2, back);
    guest_thiscall(RAGDOLL_POSE_TO_BONES_VA, ragdoll_va, 1, &transforms);
    guest_thiscall(RAGDOLL_OWNER_PLACE_VA, ragdoll_va, 2, place);
    guest_thiscall(BONE_POSE_DESTROY_VA, limbs, 0, NULL);
    guest_thiscall(SHORT_LIVED_POSE_DESTROY_VA, frame_va + (uint32_t)offsetof(PulledPoseFrame, limb_transforms), 0, NULL);
    guest_thiscall(BONE_POSE_DESTROY_VA, bones, 0, NULL);
}

/* thiscall; plain ret; the slot has no result */
void ragdoll_glue_pulled_follow(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(PulledPoseFrame);
    g_esp = frame;
    pulled_ragdoll_follow(g_ecx, frame);
    g_esp = entry;
    guest_return(0);
}

/* 0x0012E630 (slot +0x64 of 0x00237880): the same for a ragdoll that is not pulled and knows the bone of each
 * limb: every bone goes where its limb's body is. The ragdoll's own place is that of its root bone; a bone
 * under another is placed relative to it:
 *     place = limb's place * M,  turn = limb's turn (x) turn of M,
 *     M = what 0x00013F00 gives for the root times what it gives for the bone above.
 * A limb the game moves is passed over with its bone; for a limb without a bone the search stays at that empty
 * place in the list (kept), so that no later limb gets a bone either. */
#define LIMB_ENTITY_VA      0x0012C4D0u          /* thiscall () -> its entity */
#define NODE_INVERSE_VA     0x00013F00u          /* thiscall () -> the inverse of the node's matrix, made when it is old */
#define PLACE_BY_MATRIX_VA  0x000D68C0u          /* registers: out, place; (matrix) */
#define TURN_BY_TURN_VA     0x000D5A00u          /* registers: out, a; (b) */
#define ROOT_BONE_NAME      0x11BBF9B2u          /* CRCs; the names are not known */
#define PLACED_BY_ITSELF    0x212D6FAEu          /* the bones under this one are placed without it */
typedef struct {
    uint8_t  unknown_0x00[0x48];
    uint32_t bones;              /* +0x48  FollowingBone *[], one for each limb */
    uint8_t  unknown_0x4C[8];
    uint32_t root_bone;          /* +0x54 */
} RagdollBones;
_Static_assert(offsetof(RagdollBones, bones) == 0x48, "RagdollBones layout");
_Static_assert(offsetof(RagdollBones, root_bone) == 0x54, "RagdollBones layout");
typedef struct { uint32_t unknown_0x00, name, above; } FollowingBone;                  /* +0x08 */
typedef struct {
    uint8_t       unknown_0x00[0x18];
    uint32_t      centre[3];     /* +0x18  floats, as bits */
    uint32_t      place[3];      /* +0x24 */
    uint32_t      turn[4];       /* +0x30 */
    uint32_t      matrix_turn[4];        /* +0x40 */
    RagdollMatrix matrix;        /* +0x50 */
} BoneFollowFrame;
_Static_assert(offsetof(BoneFollowFrame, turn) == 0x30, "BoneFollowFrame layout");
_Static_assert(sizeof(BoneFollowFrame) == 0x90, "BoneFollowFrame size");

static uint32_t limb_bone(uint32_t ragdoll_va, uint32_t index)
{
    return GUEST(const uint32_t, GUEST(const RagdollBones, ragdoll_va)->bones)[index];
}

static void ragdoll_stand_at(Ragdoll *ragdoll, const uint32_t *centre, const uint32_t *turn)
{
    memcpy(ragdoll->position, centre, sizeof ragdoll->position);
    memcpy(ragdoll->orientation, turn, sizeof ragdoll->orientation);
}

static void bone_stand_at(uint32_t bone, uint32_t place_va, uint32_t turn_va)
{
    memcpy(GUEST(SkeletonBone, bone)->position, GUEST(const uint32_t, place_va), 3 * sizeof(uint32_t));
    memcpy(GUEST(SkeletonBone, bone)->orientation, GUEST(const uint32_t, turn_va), 4 * sizeof(uint32_t));
}

static void bone_follow_under(uint32_t ragdoll_va, uint32_t index, const uint32_t *centre, uint32_t frame_va)
{
    BoneFollowFrame *frame = GUEST(BoneFollowFrame, frame_va);
    const uint32_t matrix = frame_va + (uint32_t)offsetof(BoneFollowFrame, matrix);
    const uint32_t place = frame_va + (uint32_t)offsetof(BoneFollowFrame, place);
    const uint32_t turn = frame_va + (uint32_t)offsetof(BoneFollowFrame, turn);
    const uint32_t matrix_turn = frame_va + (uint32_t)offsetof(BoneFollowFrame, matrix_turn);
    const uint32_t above = guest_thiscall(NODE_INVERSE_VA, GUEST(const FollowingBone, limb_bone(ragdoll_va, index))->above, 0, NULL);
    const uint32_t root = guest_thiscall(NODE_INVERSE_VA, GUEST(const RagdollBones, ragdoll_va)->root_bone, 0, NULL);
    guest_call(MATRIX_MULTIPLY_VA, matrix, root, 1, &above);
    memcpy(frame->centre, centre, sizeof frame->centre);
    guest_call(PLACE_BY_MATRIX_VA, place, frame_va + (uint32_t)offsetof(BoneFollowFrame, centre), 1, &matrix);
    memcpy(GUEST(SkeletonBone, limb_bone(ragdoll_va, index))->position, frame->place, sizeof frame->place);
    guest_call(MATRIX_TO_QUAT_VA, matrix_turn, matrix, 0, NULL);
    guest_call(TURN_BY_TURN_VA, turn, matrix_turn, 1, &turn);
    memcpy(GUEST(SkeletonBone, limb_bone(ragdoll_va, index))->orientation, frame->turn, sizeof frame->turn);
}

static bool bone_is_under_another(const FollowingBone *bone)
{
    return bone->above && GUEST(const FollowingBone, bone->above)->name != PLACED_BY_ITSELF;
}

static void bone_follow_limb(uint32_t ragdoll_va, uint32_t index, uint32_t limb, uint32_t frame_va)
{
    static const uint32_t k_moved = BONE_HAS_MOVED;
    BoneFollowFrame *frame = GUEST(BoneFollowFrame, frame_va);
    const uint32_t entity = guest_thiscall(LIMB_ENTITY_VA, limb, 0, NULL);
    const uint32_t centre_va = GUEST(const MovingEntity, entity)->motion + (uint32_t)offsetof(EntityMotion, centre);
    const uint32_t turn_va = frame_va + (uint32_t)offsetof(BoneFollowFrame, turn);
    memcpy(frame->turn, entity_motion(guest_thiscall(LIMB_ENTITY_VA, limb, 0, NULL))->orientation, sizeof frame->turn);
    const uint32_t bone = limb_bone(ragdoll_va, index), *centre = GUEST(const uint32_t, centre_va);
    if (GUEST(const FollowingBone, bone)->name == ROOT_BONE_NAME) {
        ragdoll_stand_at(GUEST(Ragdoll, ragdoll_va), centre, frame->turn);
        bone_stand_at(bone, RAGDOLL_ORIGIN_VA, RAGDOLL_NO_TURN_VA);
    } else if (bone == GUEST(const RagdollBones, ragdoll_va)->root_bone) {
        ragdoll_stand_at(GUEST(Ragdoll, ragdoll_va), centre, frame->turn);
    } else if (bone_is_under_another(GUEST(const FollowingBone, bone))) {
        bone_follow_under(ragdoll_va, index, centre, frame_va);
    } else {
        bone_stand_at(bone, centre_va, turn_va);
    }
    guest_thiscall(MARK_UP_TREE_VA, limb_bone(ragdoll_va, index), 1, &k_moved);
}

static void boned_ragdoll_follow(uint32_t ragdoll_va, uint32_t frame_va)
{
    const RagdollBodies *bodies = GUEST(const RagdollBodies, ragdoll_va);
    uint32_t index = 0;
    for (uint32_t at = bodies->limbs; at != ragdoll_limbs_end(bodies); at += WORD) {
        const uint32_t limb = GUEST_U32(at);
        if (limb_answers(limb, game_body_vtable(limb)->is_keyframed)) {
            index++;
        } else if (limb_bone(ragdoll_va, index)) {
            bone_follow_limb(ragdoll_va, index, limb, frame_va);
            index++;
        }
    }
}

/* thiscall; plain ret; the slot has no result; a frame aligned to 16 bytes, with three saved registers in it */
void ragdoll_glue_boned_follow(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(BoneFollowFrame);
    g_esp = frame;
    boned_ragdoll_follow(g_ecx, frame);
    g_esp = entry;
    guest_return(0);
}

/* ------------------------------------------------ moving and making phantom bodies */

/* 0x00128FB0, 0x00129100 (slots +0x18, +0x2C of the phantom classes): put a phantom body somewhere, and turn
 * it. The body keeps the numbers; its phantom follows only while it is in the world. A body with an offset is
 * kept at the place plus the offset turned with it. */
#define PHANTOM_BODY_VEC3_ADD_VA  0x000D4770u    /* registers: out, a; (b) */
#define PHANTOM_SET_POSITION_VA   0x00183590u    /* thiscall (four floats *) */
#define PHANTOM_SET_TRANSFORM_VA  0x00183520u    /* thiscall (PhantomTransform *) */
typedef struct { uint32_t rows[12], position[4]; } PhantomTransform;                   /* floats, as bits */
typedef struct { uint8_t unknown_0x00[0x80]; PhantomTransform transform; } PlacedPhantom;       /* +0x80 */
_Static_assert(offsetof(PlacedPhantom, transform) == 0x80, "PlacedPhantom layout");
typedef struct { uint32_t saved[4], vector[4]; } PhantomPositionFrame;                 /* +0x10 */
typedef struct { uint32_t saved[4], turn[4]; PhantomTransform transform; } PhantomTurnFrame;    /* +0x10, +0x20 */
_Static_assert(sizeof(PhantomPositionFrame) == 0x20, "PhantomPositionFrame size");
_Static_assert(sizeof(PhantomTurnFrame) == 0x60, "PhantomTurnFrame size");

static bool phantom_body_shows(uint32_t body_va)
{
    return GUEST(const PhantomBody, body_va)->phantom && limb_answers(body_va, game_body_vtable(body_va)->is_in_world);
}

static void phantom_body_set_position(uint32_t body_va, const uint32_t *position, uint32_t frame_va)
{
    PhantomBody *body = GUEST(PhantomBody, body_va);
    PhantomPositionFrame *frame = GUEST(PhantomPositionFrame, frame_va);
    const uint32_t vector = frame_va + (uint32_t)offsetof(PhantomPositionFrame, vector);
    const uint32_t place = body_va + (uint32_t)offsetof(PhantomBody, position);
    for (int i = 0; i < 3; i++)
        body->position[i] = position[i];
    if (body->has_offset) {
        const uint32_t turn = guest_thiscall(game_body_vtable(body_va)->orientation, body_va, 0, NULL);
        guest_call(TURN_VECTOR_VA, vector, body_va + (uint32_t)offsetof(PhantomBody, offset), 1, &turn);
        guest_call(PHANTOM_BODY_VEC3_ADD_VA, place, place, 1, &vector);
    }
    if (!phantom_body_shows(body_va))
        return;
    memcpy(frame->vector, body->position, sizeof body->position);
    frame->vector[3] = 0;
    guest_thiscall(PHANTOM_SET_POSITION_VA, body->phantom, 1, &vector);
}

static void phantom_body_set_orientation(uint32_t body_va, const uint32_t *orientation, uint32_t frame_va)
{
    PhantomBody *body = GUEST(PhantomBody, body_va);
    PhantomTurnFrame *frame = GUEST(PhantomTurnFrame, frame_va);
    const uint32_t turn = frame_va + (uint32_t)offsetof(PhantomTurnFrame, turn);
    const uint32_t transform = frame_va + (uint32_t)offsetof(PhantomTurnFrame, transform);
    for (int i = 0; i < 4; i++)
        body->orientation[i] = orientation[i];
    guest_thiscall(QUAT_NORMALIZE_VA, body_va + (uint32_t)offsetof(PhantomBody, orientation), 0, NULL);
    if (!phantom_body_shows(body_va))
        return;
    frame->transform = GUEST(const PlacedPhantom, body->phantom)->transform;
    memcpy(frame->turn, body->orientation, sizeof frame->turn);
    guest_thiscall(PLACED_QUAT_TO_MATRIX_VA, transform, 1, &turn);
    guest_thiscall(PHANTOM_SET_TRANSFORM_VA, body->phantom, 1, &transform);
}

/* Both: thiscall (three or four floats *); ret 4; no result; a frame aligned to 16 bytes with two saved
 * registers in it. */
void contact_glue_phantom_body_set_position(void)
{
    const uint32_t entry = g_esp, position = guest_arg(0);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(PhantomPositionFrame);
    g_esp = frame;
    phantom_body_set_position(g_ecx, GUEST(const uint32_t, position), frame);
    g_esp = entry;
    guest_return(4);
}

void contact_glue_phantom_body_set_orientation(void)
{
    const uint32_t entry = g_esp, orientation = guest_arg(0);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(PhantomTurnFrame);
    g_esp = frame;
    phantom_body_set_orientation(g_ecx, GUEST(const uint32_t, orientation), frame);
    g_esp = entry;
    guest_return(4);
}

/* 0x0012A7E0: make a phantom body's phantom round a shape, whose reference it takes over. What it is made from
 * is written down in a block that is given back afterwards. */
#define PHANTOM_INFO_CONSTRUCT_VA  0x00184260u   /* thiscall () -> itself */
#define PHANTOM_CONSTRUCT_VA       0x001840E0u   /* thiscall (PhantomInfo *) -> itself: class 0x0023DA4C */
#define PHANTOM_CONSTRUCT_KIND_2_VA 0x00183C10u  /* the same for class 0x0023DA08 */
#define PHANTOM_LISTENER_ADD_VA    0x000C70B0u   /* thiscall (the part that hears) */
enum { PHANTOM_BODY_KIND_2 = 2, PHANTOM_INFO_KIND = 6, PHANTOM_BLOCK_KIND = 0x2C, PHANTOM_BLOCK_BYTES = 0xD0,
       PHANTOM_VALUE_BYTES = 8, PHANTOM_VALUES_KIND = 0x12, PHANTOM_ATTRIBUTE_3 = 3, PHANTOM_ATTRIBUTE_ITSELF = 4 };
typedef struct {
    uint32_t filter;
    uint32_t shape;              /* +0x04 */
    uint32_t unknown_0x08;
    uint32_t values;             /* +0x0C  the block of a list of pairs */
    uint32_t value_count;
    uint32_t value_capacity;     /* +0x14  its top bit: the block is not the list's own */
    uint32_t unknown_0x18[2];
    uint32_t rows[12];           /* +0x20 */
    uint32_t position[4];        /* +0x50 */
} PhantomInfo;
_Static_assert(offsetof(PhantomInfo, value_capacity) == 0x14, "PhantomInfo layout");
_Static_assert(sizeof(PhantomInfo) == 0x60, "PhantomInfo size");
typedef struct { uint32_t take, give; } PhantomInfoMemoryVtable;                       /* +0x00  (bytes, kind), +0x04  (block) */
typedef struct { uint32_t shape, layer, classes, fourth; } PhantomMakeArguments;

static uint32_t phantom_info_make(const PhantomBody *body, const PhantomMakeArguments *a, uint32_t vector_va)
{
    static const uint32_t k_block[2] = { sizeof(PhantomInfo), PHANTOM_INFO_KIND };
    const uint32_t manager = GUEST_U32(SHAPE_MEMORY_VA);
    const uint32_t block = guest_thiscall(GUEST(const PhantomInfoMemoryVtable, GUEST_U32(manager))->take, manager, 2, k_block);
    const uint32_t info_va = block ? guest_thiscall(PHANTOM_INFO_CONSTRUCT_VA, block, 0, NULL) : 0;
    const uint32_t parts[3] = { a->layer, a->classes, 0 };
    PhantomInfo *info = GUEST(PhantomInfo, info_va);
    info->shape = a->shape;
    memcpy(info->position, body->position, sizeof body->position);
    info->position[3] = 0;
    memcpy(GUEST(uint32_t, vector_va), body->orientation, sizeof body->orientation);
    guest_thiscall(PLACED_QUAT_TO_MATRIX_VA, info_va + (uint32_t)offsetof(PhantomInfo, rows), 1, &vector_va);
    info->filter = guest_thiscall(FILTER_PACK_VA, guest_thiscall(LAYER_TABLE_GET_VA, 0, 0, NULL), 3, parts);
    return info_va;
}

static uint32_t phantom_from_info(uint32_t kind, uint32_t info)
{
    static const uint32_t k_block[2] = { PHANTOM_BLOCK_BYTES, PHANTOM_BLOCK_KIND };
    const uint32_t manager = GUEST_U32(SHAPE_MEMORY_VA);
    const uint32_t block = guest_thiscall(GUEST(const ShapeMemoryVtable, GUEST_U32(manager))->take, manager, 2, k_block);
    GUEST(ShapeHead, block)->bytes = PHANTOM_BLOCK_BYTES;
    return guest_thiscall(kind == PHANTOM_BODY_KIND_2 ? PHANTOM_CONSTRUCT_KIND_2_VA : PHANTOM_CONSTRUCT_VA, block, 1, &info);
}

static void phantom_info_free(uint32_t info_va)
{
    const PhantomInfo *info = GUEST(const PhantomInfo, info_va);
    if (!(info->value_capacity & LIST_NOT_OWN)) {
        const uint32_t args[3] = { info->values, info->value_capacity * PHANTOM_VALUE_BYTES, PHANTOM_VALUES_KIND };
        const uint32_t manager = GUEST_U32(SHAPE_MEMORY_VA);
        guest_thiscall(GUEST(const PhysicsMemoryVtable, GUEST_U32(manager))->release, manager, 3, args);
    }
    const uint32_t manager = GUEST_U32(SHAPE_MEMORY_VA);
    guest_thiscall(GUEST(const PhantomInfoMemoryVtable, GUEST_U32(manager))->give, manager, 1, &info_va);
}

static void phantom_body_make(uint32_t body_va, const PhantomMakeArguments *a, uint32_t vector_va)
{
    PhantomBody *body = GUEST(PhantomBody, body_va);
    const uint32_t itself[2] = { body_va, PHANTOM_ATTRIBUTE_ITSELF }, third[2] = { 0, PHANTOM_ATTRIBUTE_3 };
    const uint32_t part = body_va + (uint32_t)offsetof(PhantomBody, part_vtable);
    const uint32_t info = phantom_info_make(body, a, vector_va);
    body->unknown_0x48 = a->fourth;
    body->phantom = phantom_from_info(body->unknown_0x28, info);
    phantom_info_free(info);
    simulation_object_release(a->shape);
    body->simulated = body->phantom;
    guest_thiscall(game_body_vtable(body_va)->set_attribute, body_va, 2, itself);
    guest_thiscall(game_body_vtable(body_va)->set_attribute, body_va, 2, third);
    guest_thiscall(PHANTOM_LISTENER_ADD_VA, body->phantom, 1, &part);
}

/* thiscall (shape, layer, classes hit, a word that is kept); ret 0x10; no caller reads a result. The frame is
 * aligned to 16 bytes: three saved registers and a vector, 0x10 bytes into it. contact_writes_decline; and not to
 * be compared with DAH_READABLE=trace, which would write the block of information after it is freed. */
void contact_glue_phantom_body_make(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x20u;
    const PhantomMakeArguments a = { guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3) };
    g_esp = frame;
    phantom_body_make(g_ecx, &a, frame + 0x10u);
    g_esp = entry;
    guest_return(0x10);
}

/* 0x0012AAB0 (slot +0x58 of the game's bodies): what a body is to collisions, with the layer given by its name
 * (0x001362D0). */
#define FILTER_PACK_NAMED_VA 0x001362D0u         /* thiscall (layer's name, two words) -> the filter word */

static void body_set_filter_named(uint32_t body_va, const uint32_t parts[3])
{
    const GameBodyVtable *methods = game_body_vtable(body_va);
    const uint32_t table = guest_thiscall(LAYER_TABLE_GET_VA, 0, 0, NULL);
    const uint32_t filter = guest_thiscall(FILTER_PACK_NAMED_VA, table, 3, parts);
    guest_thiscall(methods->set_filter, body_va, 1, &filter);
}

/* thiscall, three arguments; ret 0xC; two saved registers. The method leaves no result. */
void contact_glue_body_set_filter_named(void)
{
    const uint32_t entry = g_esp, parts[3] = { guest_arg(0), guest_arg(1), guest_arg(2) };
    g_esp = entry - 8u;
    body_set_filter_named(g_ecx, parts);
    g_esp = entry;
    guest_return(0x0C);
}

/* 0x00131600 (slot +8 of 0x00237968): the deleting destructor of a phantom body that is a capsule. */
static uint32_t capsule_body_delete(uint32_t body_va, uint32_t flags)
{
    PhantomBody *body = GUEST(PhantomBody, body_va);
    body->vtable = CAPSULE_BODY_VTABLE;
    body->part_vtable = PHANTOM_BODY_PART_VTABLE;
    guest_thiscall(PHANTOM_BODY_DESTROY_VA, body_va, 0, NULL);
    return memory_finish_delete(body_va, flags);
}

/* thiscall (flags); ret 4; eax = the body; one saved register */
void contact_glue_capsule_body_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    const uint32_t result = capsule_body_delete(self, flags);
    g_esp = entry;
    g_eax = result;
    guest_return(4);
}

/* ------------------------------------------------ a compound body's shapes
 *
 * 0x0012AFE0, 0x001319A0, 0x00134C70: give a compound body a box, a sphere, a capsule. The shape is made here and
 * gets its user data; 0x00136F10 places it. */
#define COMPOUND_ADD_SHAPE_VA 0x00136F10u        /* thiscall (shape, position, quaternion, word) */
#define UPRIGHT_LEAN_VA       0x002596D8u        /* 0.01f */
typedef struct { uint32_t body, position, quaternion, word, user_data; } CompoundPlace;

static uint32_t compound_place_shape(const CompoundPlace *place, uint32_t shape)
{
    const uint32_t args[4] = { shape, place->position, place->quaternion, place->word };
    GUEST(ShapeWithData, shape)->user_data = place->user_data;
    return guest_thiscall(COMPOUND_ADD_SHAPE_VA, place->body, 4, args);
}

/* A length without its sign; `half`: it is half of it already. */
static float box_side(uint32_t size_va, bool half)
{
    guest_thiscall(CONTACT_FLOAT_ABS_VA, 0, 1, GUEST(const uint32_t, size_va));
    const float size = (float)guest_pop_st0();
    return half ? size : *GUEST(const float, GAME_FLOAT_HALF_VA) * size;
}

/* The box is made smaller by the margin that the simulation adds round every shape; a side that would be nothing
 * or less is as long as the margin. The sizes are taken z, y, x. */
static uint32_t compound_add_box(const CompoundPlace *place, uint32_t sizes, bool half, float margin, uint32_t sizes_va)
{
    const uint32_t args[2] = { sizes_va, GUEST_U32(BOX_RADIUS_VA) };
    float side[3];
    for (int i = 2; i >= 0; i--) {
        side[i] = box_side(sizes + (uint32_t)i * (uint32_t)sizeof(float), half) - margin;
        if (side[i] <= 0.0f)
            side[i] = margin;
    }
    memcpy(GUEST(float, sizes_va), side, sizeof side);
    GUEST(float, sizes_va)[3] = 0.0f;
    return compound_place_shape(place, guest_thiscall(BOX_CONSTRUCT_VA, shape_block(BOX_BYTES), 2, args));
}

static uint32_t compound_add_sphere(const CompoundPlace *place, uint32_t radius)
{
    return compound_place_shape(place, guest_thiscall(SPHERE_CONSTRUCT_VA, shape_block(SPHERE_BYTES), 1, &radius));
}

/* It stands along z, its middle at the place, and leans by a hundredth. */
static uint32_t compound_add_capsule(const CompoundPlace *place, uint32_t radius, float height, uint32_t ends_va)
{
    CapsuleEnds *ends = GUEST(CapsuleEnds, ends_va);
    const float lean = *GUEST(const float, UPRIGHT_LEAN_VA), minus_lean = 0.0f - lean;
    const uint32_t shape = shape_block(CAPSULE_BYTES);
    const uint32_t args[3] = { ends_va + (uint32_t)offsetof(CapsuleEnds, first),
                               ends_va + (uint32_t)offsetof(CapsuleEnds, second), radius };
    ends->second = (CapsuleEnd){ { minus_lean, minus_lean, height * *GUEST(const float, MINUS_HALF_VA), 0.0f } };
    ends->first = (CapsuleEnd){ { lean, lean, height * *GUEST(const float, GAME_FLOAT_HALF_VA), 0.0f } };
    return compound_place_shape(place, guest_thiscall(CAPSULE_CONSTRUCT_VA, shape, 3, args));
}

/* All three: the body in ecx, the position in edx; eax = the number of shapes. Frames aligned to 16 bytes, but the
 * sphere's, which is two saved registers.
 * (quaternion, three sizes *, a byte: they are halves, user data, word, margin); ret 0x18 */
void contact_glue_compound_add_box(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x40u, sizes = guest_arg(1);
    const CompoundPlace place = { g_ecx, g_edx, guest_arg(0), guest_arg(4), guest_arg(3) };
    const bool half = (guest_arg(2) & 0xFFu) != 0;
    const float margin = *GUEST(const float, entry + 0x18u);
    g_esp = frame;
    g_eax = compound_add_box(&place, sizes, half, margin, frame + 0x20u);
    g_esp = entry;
    guest_return(0x18);
}

/* (quaternion, radius, user data, word); ret 0x10 */
void contact_glue_compound_add_sphere(void)
{
    const uint32_t entry = g_esp, radius = guest_arg(1);
    const CompoundPlace place = { g_ecx, g_edx, guest_arg(0), guest_arg(3), guest_arg(2) };
    g_esp = entry - 8u;
    g_eax = compound_add_sphere(&place, radius);
    g_esp = entry;
    guest_return(0x10);
}

/* (quaternion, radius, height, user data, word); ret 0x14 */
void contact_glue_compound_add_capsule(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x30u, radius = guest_arg(1);
    const CompoundPlace place = { g_ecx, g_edx, guest_arg(0), guest_arg(4), guest_arg(3) };
    const float height = *GUEST(const float, entry + 0x0Cu);
    g_esp = frame;
    g_eax = compound_add_capsule(&place, radius, height, frame + 0x10u);
    g_esp = entry;
    guest_return(0x14);
}

/* ------------------------------------------------ driven to a place
 *
 * 0x0012C890, 0x00132E20: give a limb's entity the velocity, or the spin, that takes it to a place, or a turn, in
 * so many seconds. Nothing for a limb without an entity or whose entity is in no world. */
#define ENTITY_DRIVE_POSITION_VA 0x0018D120u     /* cdecl (four floats *, 1 / seconds, entity) */
#define ENTITY_DRIVE_TURN_VA     0x0018D230u     /* the same */

/* `target_va`: the four floats */
static void limb_drive(const Limb *limb, uint32_t routine, uint32_t target_va, float seconds)
{
    const float rate = *GUEST(const float, GAME_FLOAT_1_VA) / seconds;
    uint32_t args[3] = { target_va, 0, limb->entity };
    memcpy(&args[1], &rate, sizeof rate);
    guest_thiscall(routine, 0, 3, args);
}

static bool limb_can_be_driven(const Limb *limb)
{
    return limb->entity && GUEST(const PushedEntity, limb->entity)->world;
}

static void limb_drive_to_position(const Limb *limb, const uint32_t *position, float seconds, uint32_t target_va)
{
    uint32_t *target = GUEST(uint32_t, target_va);
    if (!limb_can_be_driven(limb))
        return;
    memcpy(target, position, 3 * sizeof(uint32_t));
    target[3] = 0;
    limb_drive(limb, ENTITY_DRIVE_POSITION_VA, target_va, seconds);
}

static void limb_drive_to_turn(const Limb *limb, const uint32_t *turn, float seconds, uint32_t target_va)
{
    if (!limb_can_be_driven(limb))
        return;
    memcpy(GUEST(uint32_t, target_va), turn, 4 * sizeof(uint32_t));
    limb_drive(limb, ENTITY_DRIVE_TURN_VA, target_va, seconds);
}

/* Both: thiscall (three or four floats *, seconds); ret 8; no caller reads a result. The frame is the four floats,
 * aligned to 16 bytes. */
void contact_glue_limb_drive_to_position(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x10u, position = guest_arg(0);
    const float seconds = *GUEST(const float, entry + 8u);
    g_esp = frame;
    limb_drive_to_position(GUEST(const Limb, g_ecx), GUEST(const uint32_t, position), seconds, frame);
    g_esp = entry;
    guest_return(8);
}

void contact_glue_limb_drive_to_turn(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x10u, turn = guest_arg(0);
    const float seconds = *GUEST(const float, entry + 8u);
    g_esp = frame;
    limb_drive_to_turn(GUEST(const Limb, g_ecx), GUEST(const uint32_t, turn), seconds, frame);
    g_esp = entry;
    guest_return(8);
}

/* ------------------------------------------------ the character's proxy: a capsule that is moved, not pushed */

#define PROXY_VTABLE              0x002376E8u
#define PROXY_LISTENER_VTABLE     0x002376D0u    /* the part at +0x14 */
#define PROXY_LISTENER_BASE_VTABLE 0x002376B8u
#define PROXY_INTEGRATE_VA        0x0018BAA0u    /* thiscall (StepTimes *) */
#define PROXY_FORGET_CONTACTS_VA  0x0018B580u    /* thiscall () */
#define LISTENERS_ADD_VA          0x00134450u    /* thiscall (listener) */
#define LISTENERS_REMOVE_VA       0x001344C0u    /* thiscall (listener) */
#define STAND_IN_BASE_CONSTRUCT_VA 0x00137640u   /* thiscall (kind) -> itself */
#define STAND_IN_BASE_VTABLE       0x00238238u
#define PROXY_SETTINGS_CONSTRUCT_VA 0x0018CB80u  /* thiscall () -> itself */

typedef struct {
    uint32_t vtable, kind, is_in_world, active_body;
} StandInBase;
_Static_assert(sizeof(StandInBase) == 16, "StandInBase layout");

static uint32_t stand_in_base_construct(uint32_t owner, uint32_t kind)
{
    StandInBase *base = GUEST(StandInBase, owner);
    base->kind = kind;
    base->vtable = STAND_IN_BASE_VTABLE;
    base->is_in_world = 0;
    base->active_body = 0;
    return owner;
}

void contact_glue_stand_in_base_construct(void)
{
    const uint32_t entry = g_esp, kind = guest_arg(0);
    g_eax = stand_in_base_construct(g_ecx, kind);
    g_esp = entry;
    guest_return(4);
}

int contact_writes_stand_in_base_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(StandInBase));
}
#define CAPSULE_BODY_CONSTRUCT_VA 0x001314C0u    /* thiscall (radius, height, second word, axis) -> itself */
#define VECTOR_LENGTH_SQUARED_VA  0x000D4EA0u    /* thiscall (); on the x87 */
#define LEAST_SPEED_SQUARED_VA    0x002376A0u    /* 1e-6f */
#define MINUS_FLOAT_MAX_VA        0x00227D24u
#define FLOAT_MAX_VA              0x002376B0u
enum { PROXY_KIND = 4, PROXY_BODY_BYTES = 0x68, CAPSULE_BODY_WORD = 1, CAPSULE_LIST_BYTES = 0x1C };
typedef struct {
    uint32_t vtable, kind;       /* +0x00 */
    uint32_t is_in_world;        /* +0x08  0 or 1 */
    uint32_t active_body;        /* +0x0C */
    uint32_t unknown_0x10;
    uint32_t listener_vtable;    /* +0x14 */
    uint32_t body;               /* +0x18  PhantomBody *: a capsule */
    uint32_t unknown_0x1C;
    uint8_t  settings[0x60];     /* +0x20 */
    uint32_t simulated;          /* +0x80  the simulation's proxy; 0: the body is just moved */
    uint32_t velocity[3];        /* +0x84  floats, as bits */
    uint32_t orientation[4];     /* +0x90 */
    uint32_t value_0xA0;         /* +0xA0  0.75f at first */
    uint32_t unknown_0xA4;
    uint32_t value_0xA8, value_0xAC;     /* the greatest float and 1.0f at first */
    uint8_t  unknown_0xB0;
    uint8_t  is_simulated;       /* +0xB1 */
    uint8_t  unknown_0xB2;
    uint8_t  flags_0xB3;         /* four bits */
    uint32_t value_0xB4;         /* the least float, again at every step */
} CharacterProxy;
_Static_assert(offsetof(CharacterProxy, settings) == 0x20, "CharacterProxy layout");
_Static_assert(offsetof(CharacterProxy, simulated) == 0x80, "CharacterProxy layout");
_Static_assert(offsetof(CharacterProxy, value_0xA0) == 0xA0, "CharacterProxy layout");
_Static_assert(offsetof(CharacterProxy, is_simulated) == 0xB1, "CharacterProxy layout");
_Static_assert(sizeof(CharacterProxy) == 0xB8, "CharacterProxy layout");
typedef struct { float seconds, rate; } StepTimes;

/* 0x0012B2F0: move a proxy for one step: the simulation does it, or, for one that is not simulated or not in the
 * world, the body is set to  position + velocity * seconds  when it moves at all. */
static void proxy_step(uint32_t proxy_va, uint32_t seconds_bits, uint32_t frame_va)
{
    CharacterProxy *proxy = GUEST(CharacterProxy, proxy_va);
    const uint32_t velocity = proxy_va + (uint32_t)offsetof(CharacterProxy, velocity);
    proxy->value_0xB4 = GUEST_U32(MINUS_FLOAT_MAX_VA);
    if (proxy->is_simulated && proxy->is_in_world) {
        StepTimes *times = GUEST(StepTimes, frame_va);
        memcpy(&times->seconds, &seconds_bits, sizeof times->seconds);
        times->rate = *GUEST(const float, GAME_FLOAT_1_VA) / times->seconds;
        guest_thiscall(PROXY_INTEGRATE_VA, proxy->simulated, 1, &frame_va);
        return;
    }
    guest_thiscall(VECTOR_LENGTH_SQUARED_VA, velocity, 0, NULL);
    if (!(guest_pop_st0() > (double)*GUEST(const float, LEAST_SPEED_SQUARED_VA)))
        return;
    memcpy(GUEST(uint32_t, frame_va), proxy->velocity, sizeof proxy->velocity);
    guest_call(SCALE_VECTOR_VA, frame_va, frame_va, 1, &seconds_bits);
    const uint32_t position = guest_thiscall(limb_place_vtable(proxy->body)->position, proxy->body, 0, NULL);
    guest_call(PHANTOM_BODY_VEC3_ADD_VA, frame_va, frame_va, 1, &position);
    guest_thiscall(game_body_vtable(proxy->body)->set_position, proxy->body, 1, &frame_va);
}

/* thiscall (seconds); ret 4; its caller reads no result. The frame: three floats, two saved registers. */
void contact_glue_proxy_step(void)
{
    const uint32_t entry = g_esp, seconds = guest_arg(0);
    g_esp = entry - 0x14u;
    proxy_step(g_ecx, seconds, entry - 0x0Cu);
    g_esp = entry;
    guest_return(4);
}

/* 0x0018A4F0: the shape phantom a simulation proxy keeps. */
typedef struct {
    uint8_t unknown_0x00[0x30];
    uint32_t shape;                               /* +0x30  CollisionShape * */
} SimulatedProxy;
_Static_assert(offsetof(SimulatedProxy, shape) == 0x30, "SimulatedProxy layout");

static uint32_t simulated_proxy_shape(const SimulatedProxy *proxy)
{
    return proxy->shape;
}

/* thiscall; plain ret; eax = the shape phantom. */
void contact_glue_simulated_proxy_shape(void)
{
    g_eax = simulated_proxy_shape(GUEST(const SimulatedProxy, g_ecx));
    guest_return(0);
}

/* 0x0012B4F0 (slot +0x24 of 0x002376B8): a proxy ran into another one. Its owner hears of the other's. */
#define SIMULATED_SHAPE_VA    0x0018A4F0u        /* thiscall () -> the shape phantom of a simulated proxy */
#define SHAPE_PHANTOM_SIDE    0x0Cu              /* in it: the side the simulation knows a body by */
#define SIDE_BODY_VA          0x0012D350u        /* thiscall () -> the game's body, or 0 */
#define PROXIES_MET_MESSAGE   0xEFF3476Au
typedef struct { uint32_t vtable, body; } ProxyListener;                               /* +0x04  CharacterProxy: +0x14 */
typedef struct { uint32_t vtable, id, other; } ProxiesMetMessage;

static uint32_t simulated_proxy_body(uint32_t simulated)
{
    const uint32_t phantom = guest_thiscall(SIMULATED_SHAPE_VA, simulated, 0, NULL);
    return guest_thiscall(SIDE_BODY_VA, phantom + SHAPE_PHANTOM_SIDE, 0, NULL);
}

static void proxies_met(const ProxyListener *listener, uint32_t simulated, uint32_t other, uint32_t message_va)
{
    static const uint32_t k_id = PROXIES_MET_MESSAGE;
    ProxiesMetMessage *message = GUEST(ProxiesMetMessage, message_va);
    const uint32_t body = simulated_proxy_body(simulated), other_body = simulated_proxy_body(other);
    if (!body || !other_body)
        return;
    const uint32_t other_owner = contact_body_owner(other_body);
    guest_thiscall(CONTACT_MESSAGE_INIT_VA, message_va, 1, &k_id);
    message->vtable = CONTACT_MESSAGE_VTABLE;
    message->other = other_owner;
    const uint32_t owner = contact_body_owner(listener->body);
    guest_thiscall(GUEST(const ContactOwnerVtable, GUEST_U32(owner))->message, owner, 1, &message_va);
}

/* cdecl (listener, the simulated proxy, the other); plain ret; no result. The message is the frame, with one saved
 * register under it. */
void contact_glue_proxies_met(void)
{
    const uint32_t entry = g_esp, listener = guest_arg(0), simulated = guest_arg(1), other = guest_arg(2);
    const uint32_t message = entry - (uint32_t)sizeof(ProxiesMetMessage);
    g_esp = message - 4u;
    proxies_met(GUEST(const ProxyListener, listener), simulated, other, message);
    g_esp = entry;
    guest_return(0);
}

/* 0x0012B610 (slot +0x40 of 0x002376E8): put a proxy in the world, among those that hear of its contacts, or take
 * it out. Nothing when it is so already. */
static void proxy_leave_world(uint32_t proxy_va)
{
    CharacterProxy *proxy = GUEST(CharacterProxy, proxy_va);
    proxy->is_in_world = 0;
    guest_thiscall(LISTENERS_REMOVE_VA, GUEST_U32(CONTACT_LIST_VA), 1, &proxy_va);
    body_set_in_world(proxy->active_body, 0);
    guest_thiscall(PROXY_FORGET_CONTACTS_VA, proxy->simulated, 0, NULL);
}

static void proxy_set_in_world(uint32_t proxy_va, uint32_t yes)
{
    CharacterProxy *proxy = GUEST(CharacterProxy, proxy_va);
    if (!(yes & 0xFFu)) {
        if (proxy->is_in_world == 1)
            proxy_leave_world(proxy_va);
    } else if (!proxy->is_in_world) {
        proxy->is_in_world = 1;
        guest_thiscall(LISTENERS_ADD_VA, GUEST_U32(CONTACT_LIST_VA), 1, &proxy_va);
        body_set_in_world(proxy->active_body, yes);
    }
}

/* thiscall (a dword whose low byte counts, a second one that is not used); ret 8; no result; two saved registers */
void contact_glue_proxy_set_in_world(void)
{
    const uint32_t entry = g_esp, yes = guest_arg(0);
    g_esp = entry - 8u;
    proxy_set_in_world(g_ecx, yes);
    g_esp = entry;
    guest_return(8);
}

/* 0x0012B6C0: construct a proxy with its capsule, which is 1 long and 1 thick; it is not simulated yet. */
static void proxy_construct_fields(CharacterProxy *proxy)
{
    memcpy(proxy->velocity, GUEST(const uint32_t, RAGDOLL_ORIGIN_VA), sizeof proxy->velocity);
    proxy->simulated = 0;
    proxy->orientation[0] = proxy->orientation[1] = proxy->orientation[3] = 0;
    proxy->orientation[2] = GUEST_U32(GAME_FLOAT_1_VA);
    proxy->value_0xA0 = GUEST_U32(PULL_PART_VA);
    proxy->unknown_0xA4 = 0;
    proxy->value_0xA8 = GUEST_U32(FLOAT_MAX_VA);
    proxy->value_0xAC = GUEST_U32(GAME_FLOAT_1_VA);
    proxy->is_simulated = 0;
    proxy->unknown_0xB2 = 0;
    proxy->flags_0xB3 &= 0xF0;
    proxy->value_0xB4 = GUEST_U32(MINUS_FLOAT_MAX_VA);
}

static void proxy_construct(uint32_t proxy_va)
{
    static const uint32_t k_kind = PROXY_KIND, k_bytes = PROXY_BODY_BYTES;
    static const float k_one = 1.0f;
    CharacterProxy *proxy = GUEST(CharacterProxy, proxy_va);
    uint32_t capsule[4] = { 0, 0, CAPSULE_BODY_WORD, 0 };
    guest_thiscall(STAND_IN_BASE_CONSTRUCT_VA, proxy_va, 1, &k_kind);
    proxy->vtable = PROXY_VTABLE;
    proxy->listener_vtable = PROXY_LISTENER_VTABLE;
    proxy->body = 0;
    guest_thiscall(PROXY_SETTINGS_CONSTRUCT_VA, proxy_va + (uint32_t)offsetof(CharacterProxy, settings), 0, NULL);
    proxy_construct_fields(proxy);
    memcpy(&capsule[0], &k_one, sizeof k_one);
    capsule[1] = capsule[0];
    const uint32_t block = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &k_bytes);
    proxy->body = block ? guest_thiscall(CAPSULE_BODY_CONSTRUCT_VA, block, 4, capsule) : 0;
    proxy->active_body = proxy->body;
}

/* thiscall; plain ret; eax = the proxy; two saved registers */
void contact_glue_proxy_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 8u;
    proxy_construct(self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int memory_alloc_run_writes(GuestRange *out, int max, int n, const uint32_t *bytes, int count, uint32_t *made);  /* memory.c */

/* The proxy, and two allocations one after another: the capsule's body and that body's list. */
int contact_writes_proxy_construct(GuestRange *out, int max)
{
    static const uint32_t k_bytes[2] = { PROXY_BODY_BYTES, CAPSULE_LIST_BYTES };
    uint32_t made[2];
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(CharacterProxy));
    return memory_alloc_run_writes(out, max, n, k_bytes, 2, made);
}

/* 0x0012B890: destroy a proxy: out of the world, its reference to the simulation's proxy given up, its body
 * deleted. */
static void proxy_destroy(uint32_t proxy_va)
{
    CharacterProxy *proxy = GUEST(CharacterProxy, proxy_va);
    proxy->vtable = PROXY_VTABLE;
    proxy->listener_vtable = PROXY_LISTENER_VTABLE;
    proxy->is_simulated = 0;
    if (proxy->is_in_world == 1)
        proxy_leave_world(proxy_va);
    if (proxy->simulated)
        simulation_object_release(proxy->simulated);
    proxy->simulated = 0;
    if (proxy->body)
        held_body_delete(proxy->body);
}

/* thiscall, one saved register; ends in a jump to the destructor of the class under it (plain ret), with the
 * stack as it was. Neither caller reads a result. contact_writes_decline. */
void contact_glue_proxy_destroy(void)
{
    const uint32_t entry = g_esp, proxy = g_ecx;
    g_esp = entry - 4u;
    proxy_destroy(proxy);
    g_esp = entry;
    guest_thiscall(STAND_IN_BASE_DESTROY_VA, proxy, 0, NULL);
    guest_return(0);
}

/* 0x00124E40: construct a character's stand-in (vtable 0x002371E0) with its body, a block of 0x98 bytes, whose
 * constructor (0x00136C40) takes one more of 200. */
#define STAND_IN_BODY_CONSTRUCT_VA 0x00136C40u   /* thiscall (flag) -> itself */
enum { CHARACTER_STAND_IN_KIND = 3, STAND_IN_BODY_BYTES = 0x98, STAND_IN_BODY_LIST_BYTES = 200 };
typedef struct {
    uint32_t vtable, kind, unknown_0x08;
    uint32_t active_body;        /* +0x0C */
    uint32_t unknown_0x10, unknown_0x14;
    uint32_t body, second_body;  /* +0x18, +0x1C */
    uint32_t unknown_0x20;
    uint8_t  body_flag;          /* +0x24 */
} CharacterStandInParts;
_Static_assert(offsetof(CharacterStandInParts, body) == 0x18, "CharacterStandInParts layout");
_Static_assert(offsetof(CharacterStandInParts, body_flag) == 0x24, "CharacterStandInParts layout");

static void character_stand_in_construct(uint32_t stand_in_va, uint8_t body_flag)
{
    static const uint32_t k_kind = CHARACTER_STAND_IN_KIND, k_bytes = STAND_IN_BODY_BYTES;
    CharacterStandInParts *stand_in = GUEST(CharacterStandInParts, stand_in_va);
    guest_thiscall(STAND_IN_BASE_CONSTRUCT_VA, stand_in_va, 1, &k_kind);
    stand_in->vtable = CHARACTER_STAND_IN_VTABLE;
    stand_in->unknown_0x14 = 0;
    stand_in->body = 0;
    stand_in->second_body = 0;
    stand_in->body_flag = body_flag;
    const uint32_t block = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &k_bytes), flag = stand_in->body_flag;
    stand_in->body = block ? guest_thiscall(STAND_IN_BODY_CONSTRUCT_VA, block, 1, &flag) : 0;
    stand_in->active_body = stand_in->body;
}

/* thiscall (a byte for the body's constructor); ret 4; eax = the stand-in; one saved register */
void contact_glue_character_stand_in_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flag = guest_arg(0);
    g_esp = entry - 4u;
    character_stand_in_construct(self, (uint8_t)flag);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

int contact_writes_character_stand_in_construct(GuestRange *out, int max)
{
    static const uint32_t k_bytes[2] = { STAND_IN_BODY_BYTES, STAND_IN_BODY_LIST_BYTES };
    uint32_t made[2];
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)offsetof(CharacterStandInParts, unknown_0x10));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(CharacterStandInParts, unknown_0x14), 3 * sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(CharacterStandInParts, body_flag), 1);
    return memory_alloc_run_writes(out, max, n, k_bytes, 2, made);
}

/* 0x00135A90: construct the stand-in of a thing that is one body (vtable 0x00237FA8): a limb is made over the
 * entity, whose reference is taken over. */
#define ONE_BODY_VTABLE          0x00237FA8u
#define ONE_BODY_LISTENER_VTABLE 0x00237FA4u
#define LIMB_CONSTRUCT_VA        0x0012C060u     /* thiscall () -> itself */
#define LIMB_SET_ENTITY_VA       0x0012CE60u     /* thiscall (entity) */
enum { ONE_BODY_KIND = 9, LIMB_BYTES = 0x4C };
typedef struct {
    uint32_t  vtable, kind, unknown_0x08;
    uint32_t  active_body;       /* +0x0C */
    uint32_t  unknown_0x10;
    uint32_t  listener_vtable;   /* +0x14 */
    uint32_t  body;              /* +0x18  Limb * */
    PoseArray list;              /* +0x1C  the caller's block */
    uint32_t  unknown_0x28;
    uint8_t   is_made;           /* +0x2C */
    uint8_t   unknown_0x2D[3];
    uint32_t  owner, bone;       /* +0x30, +0x34 */
} OneBodyParts;
_Static_assert(offsetof(OneBodyParts, list) == 0x1C, "OneBodyParts layout");
_Static_assert(offsetof(OneBodyParts, owner) == 0x30, "OneBodyParts layout");
typedef struct { uint32_t entity, count, list, word, owner; } OneBodyArguments;

static uint32_t limb_make(void)
{
    static const uint32_t k_bytes = LIMB_BYTES;
    const uint32_t block = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &k_bytes);
    return block ? guest_thiscall(LIMB_CONSTRUCT_VA, block, 0, NULL) : 0;
}

static void one_body_construct(uint32_t thing_va, const OneBodyArguments *a)
{
    static const uint32_t k_kind = ONE_BODY_KIND;
    OneBodyParts *thing = GUEST(OneBodyParts, thing_va);
    guest_thiscall(STAND_IN_BASE_CONSTRUCT_VA, thing_va, 1, &k_kind);
    thing->vtable = ONE_BODY_VTABLE;
    thing->listener_vtable = ONE_BODY_LISTENER_VTABLE;
    thing->body = 0;
    thing->list = (PoseArray){ a->list, (int32_t)a->count, a->count | POSE_ARRAY_NOT_OWN };
    thing->unknown_0x28 = a->word;
    thing->is_made = 0;
    thing->owner = a->owner;
    thing->bone = 0;
    thing->body = limb_make();
    guest_thiscall(LIMB_SET_ENTITY_VA, thing->body, 1, &a->entity);
    const uint32_t itself[2] = { thing->body, LIMB_ATTRIBUTE_ITSELF };
    guest_thiscall(game_body_vtable(thing->body)->set_attribute, thing->body, 2, itself);
    thing->active_body = thing->body;
    simulation_object_release(a->entity);
}

/* thiscall (entity, count, list, word, owner); ret 0x14; eax = the thing; two saved registers. The limb's
 * attribute may grow a list of the entity's: ragdoll_writes_decline. */
void ragdoll_glue_one_body_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const OneBodyArguments a = { guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3), guest_arg(4) };
    g_esp = entry - 8u;
    one_body_construct(self, &a);
    g_esp = entry;
    g_eax = self;
    guest_return(0x14);
}

/* 0x00132150 (from 0x0005CE51): make the keeper of the ragdolls. */
#define RAGDOLL_KEEPER_CONSTRUCT_VA 0x00125C70u  /* thiscall () -> itself */
enum { RAGDOLL_KEEPER_BYTES = 0x28 };

static uint32_t ragdoll_keeper_make(void)
{
    static const uint32_t k_bytes = RAGDOLL_KEEPER_BYTES;
    const uint32_t block = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &k_bytes);
    const uint32_t keeper = block ? guest_thiscall(RAGDOLL_KEEPER_CONSTRUCT_VA, block, 0, NULL) : 0;
    *GUEST(uint32_t, RAGDOLL_KEEPER_VA) = keeper;
    return keeper;
}

/* no arguments; plain ret; eax = the keeper; no frame. Nine allocations: contact_writes_decline. */
void contact_glue_ragdoll_keeper_make(void)
{
    g_eax = ragdoll_keeper_make();
    guest_return(0);
}

/* 0x001242E0: where does a moving thing hit something on its way (SweptMover, above)? One with a margin has a routine
 * of its own (0x00123F90). For the rest a ray is cast from where it is to where it goes, at whatever is inside its
 * phantom. With f the part of the way,  point = from * (1 - f) + to * f. */
#define MOVER_FIT_PHANTOM_VA  0x00123EE0u        /* thiscall () */
#define MOVER_HIT_THICK_VA    0x00123F90u        /* thiscall (MoverHit *) -> bool */
#define VEC3_HAS_NO_NAN_VA    0x000B8B00u        /* thiscall (answer *) -> answer * */
#define PHANTOM_CAST_RAY_VA   0x000C0350u        /* thiscall (WorldRay *, collector) */
#define HIT_USER_DATA_VA      0x0012AC30u        /* registers: side, part -> user data */
#define FOUR_ONES_VA          0x00230690u
typedef struct {
    uint8_t  unknown_0x00[0x70];
    uint32_t unknown_0x70;       /* the collector starts here */
    float    least;              /* +0x74 */
    uint8_t  unknown_0x78[8];
    uint32_t normal[3];          /* +0x80  floats, as bits */
    uint32_t unknown_0x8C;
    uint16_t part;               /* +0x90 */
    uint8_t  unknown_0x92[2];
    float    fraction;           /* +0x94 */
    uint8_t  unknown_0x98[8];
    uint32_t side;               /* +0xA0  what was hit; 0 for nothing */
    uint8_t  unknown_0xA4[0x18];
    float    length;             /* +0xBC  of the way */
} MoverRay;
_Static_assert(offsetof(MoverRay, normal) == 0x80, "MoverRay layout");
_Static_assert(offsetof(MoverRay, fraction) == 0x94, "MoverRay layout");
_Static_assert(offsetof(MoverRay, side) == 0xA0, "MoverRay layout");
_Static_assert(offsetof(MoverRay, length) == 0xBC, "MoverRay layout");
#define MOVER_COLLECTOR ((uint32_t)offsetof(MoverRay, unknown_0x70))
typedef struct {
    float    point[3];
    uint32_t normal[3];          /* +0x0C  floats, as bits */
    float    distance;           /* +0x18 */
    uint32_t mover;              /* +0x1C */
    uint32_t body;               /* +0x20  the game's body that was hit */
    uint16_t part;               /* +0x24 */
    uint8_t  unknown_0x26[2];
    uint32_t unknown_0x28;       /* 0 */
    uint32_t user_data;          /* +0x2C  of the shape */
} MoverHit;
_Static_assert(offsetof(MoverHit, part) == 0x24, "MoverHit layout");
_Static_assert(sizeof(MoverHit) == 0x30, "MoverHit size");

static bool mover_is_finite(uint32_t mover_va, uint32_t place, uint32_t answer_va)
{
    return *GUEST(const uint8_t, guest_thiscall(VEC3_HAS_NO_NAN_VA, mover_va + place, 1, &answer_va)) != 0;
}

static void mover_cast_ray(uint32_t mover_va, uint32_t answer_va)
{
    MoverRay *ray = GUEST(MoverRay, mover_va);
    const uint32_t from = (uint32_t)offsetof(SweptMover, from), to = (uint32_t)offsetof(SweptMover, to);
    const uint32_t args[2] = { mover_va + from, mover_va + MOVER_COLLECTOR };
    guest_thiscall(MOVER_FIT_PHANTOM_VA, mover_va, 0, NULL);
    ray->side = 0;
    ray->fraction = ray->least = *GUEST(const float, GAME_FLOAT_1_VA);
    if (mover_is_finite(mover_va, from, answer_va) && mover_is_finite(mover_va, to, answer_va))
        guest_thiscall(PHANTOM_CAST_RAY_VA, GUEST(const SweptMover, mover_va)->phantom, 2, args);
}

static bool mover_hit_fill(uint32_t mover_va, MoverHit *hit)
{
    const MoverRay *ray = GUEST(const MoverRay, mover_va);
    const SweptMover *mover = GUEST(const SweptMover, mover_va);
    const float *ones = GUEST(const float, FOUR_ONES_VA);
    hit->mover = mover_va;
    hit->body = guest_thiscall(SIDE_BODY_VA, ray->side, 0, NULL);
    if (!hit->body)
        return false;
    hit->distance = ray->length * ray->fraction;
    memcpy(hit->normal, ray->normal, sizeof hit->normal);
    for (int i = 0; i < 3; i++)
        hit->point[i] = (ones[i] - ray->fraction) * mover->from.lane[i] + ray->fraction * mover->to.lane[i];
    hit->part = ray->part;
    hit->unknown_0x28 = 0;
    hit->user_data = guest_call(HIT_USER_DATA_VA, ray->side, hit->part, 0, NULL);
    return true;
}

static bool mover_find_hit(uint32_t mover_va, uint32_t hit_va, uint32_t answer_va)
{
    const SweptMover *mover = GUEST(const SweptMover, mover_va);
    if (!mover->phantom || !GUEST(const BoxPhantom, mover->phantom)->world)
        return false;
    if (mover->has_margin)
        return (guest_thiscall(MOVER_HIT_THICK_VA, mover_va, 1, &hit_va) & 0xFFu) != 0;
    mover_cast_ray(mover_va, answer_va);
    return GUEST(const MoverRay, mover_va)->side && mover_hit_fill(mover_va, GUEST(MoverHit, hit_va));
}

/* thiscall (MoverHit *); ret 4; the answer in al only, 0 or 1 (0x00123F90's as well). A frame aligned to 16 bytes: three
 * saved registers, a byte for an answer, the point. The fit and the ray are other classes' methods:
 * contact_writes_decline. */
void contact_glue_mover_find_hit(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x20u, hit = guest_arg(0);
    g_esp = frame;
    const bool found = mover_find_hit(g_ecx, hit, frame + 0x0Fu);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (found ? 1u : 0u);
    guest_return(4);
}

typedef struct {
    uint8_t unknown_0x00[0x38];
    uint32_t words;
} ShapeListWords;
_Static_assert(offsetof(ShapeListWords, words) == 0x38, "ShapeListWords layout");
enum { SHAPE_LIST_WORD_BYTES = 4 };

static uint32_t shape_list_word_store(uint32_t owner, uint32_t index, uint32_t word)
{
    const ShapeListWords *list = GUEST(const ShapeListWords, owner);
    const uint32_t table = list->words;
    GUEST_U32(table + index * (uint32_t)SHAPE_LIST_WORD_BYTES) = word;
    return table;
}

void contact_glue_shape_list_word_store(void)
{
    const uint32_t entry = g_esp;
    const uint32_t index = guest_arg(0), word = guest_arg(1);
    const uint32_t table = shape_list_word_store(g_ecx, index, word);
    g_esp = entry;
    g_eax = table;
    guest_return(8);
}

int contact_writes_shape_list_word_store(GuestRange *out, int max)
{
    const ShapeListWords *list = GUEST(const ShapeListWords, g_ecx);
    const uint32_t address = list->words + guest_arg(0) * (uint32_t)SHAPE_LIST_WORD_BYTES;
    return add_write_range(out, max, 0, address, (uint32_t)SHAPE_LIST_WORD_BYTES);
}

/* 0x00136DF0 (slot +0xA0 of 0x00238180): the shape of a compound body: a list of the shapes it was given, each with its
 * word. The list takes over the references. */
#define SHAPE_LIST_CONSTRUCT_VA 0x00138BD0u      /* thiscall (shapes, count) -> itself */
#define SHAPE_LIST_WORD_VA      0x00138B80u      /* thiscall (index, word) */
enum { SHAPE_LIST_BYTES = 0x94 };
typedef struct { uint32_t count, word[1]; } CompoundWords;       /* as many as `count` */

static uint32_t compound_body_shape(uint32_t body_va)
{
    const CompoundBodyShapes *body = GUEST(const CompoundBodyShapes, body_va);
    const uint32_t block = shape_block(SHAPE_LIST_BYTES);
    const uint32_t shapes[2] = { body->shapes, body->count };
    const uint32_t list = guest_thiscall(SHAPE_LIST_CONSTRUCT_VA, block, 2, shapes);
    for (uint32_t i = 0; i < body->count; i++) {
        const uint32_t args[2] = { i, GUEST(const CompoundWords, body->words)->word[i] };
        guest_thiscall(SHAPE_LIST_WORD_VA, list, 2, args);
        simulation_object_release(GUEST(const uint32_t, body->shapes)[i]);
    }
    return list;
}

/* thiscall; plain ret; eax = the shape; three saved registers. It is made in new memory and the old ones may be deleted:
 * contact_writes_decline. */
void contact_glue_compound_body_shape(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x0Cu;
    const uint32_t shape = compound_body_shape(g_ecx);
    g_esp = entry;
    g_eax = shape;
    guest_return(0);
}

/* 0x00136470 (slot +0xA0 of 0x002380C0): the shape of a body that is a mesh of triangles, with the search tree over them
 * read from the bytes that came with the model. */
#define MESH_SHAPE_CONSTRUCT_VA 0x00138B50u      /* thiscall (number) -> itself */
#define MESH_SHAPE_WORDS_VA     0x00138920u      /* thiscall (list): copies a word of each thing on it */
#define MESH_SHAPE_ADD_PART_VA  0x00164640u      /* thiscall (part *) */
#define MEMORY_READER_CONSTRUCT_VA 0x001813C0u   /* thiscall (bytes *, count, whose they are) */
#define MEMORY_READER_DESTROY_VA   0x00181330u   /* thiscall () */
#define ARCHIVE_CONSTRUCT_VA    0x00182AA0u      /* thiscall (reader, bytes the other way round) */
#define ARCHIVE_DESTROY_VA      0x00182930u      /* thiscall () */
#define TREE_CODE_READ_VA       0x0018F170u      /* cdecl (archive) -> the tree */
#define TREE_CODE_FINISH_VA     0x00163D30u      /* thiscall (bytes) */
#define TREE_CODE_RELEASE_VA    0x00163D10u      /* thiscall () */
#define TREE_SHAPE_CONSTRUCT_VA 0x00164070u      /* thiscall (shape, tree) -> itself */
enum { MESH_SHAPE_BYTES = 0x80, MESH_SHAPE_NUMBER = 12, TREE_SHAPE_BYTES = 0x14, READER_BYTES_NOT_ITS_OWN = 2 };
typedef struct {
    uint8_t  unknown_0x00[0x88];
    uint8_t  part[0x30];         /* +0x88  where the triangles are */
    uint32_t tree_bytes;         /* +0xB8  the saved tree */
    uint32_t tree_count;         /* +0xBC */
    uint32_t value;              /* +0xC0  the shape gets it; what it is is not known */
    uint32_t things;             /* +0xC4  a list, only until the shape is made */
} MeshBody;
_Static_assert(offsetof(MeshBody, tree_bytes) == 0xB8, "MeshBody layout");
_Static_assert(offsetof(MeshBody, things) == 0xC4, "MeshBody layout");
typedef struct { uint8_t unknown_0x00[0x78]; uint32_t value; } MeshShape;              /* +0x78 */
_Static_assert(offsetof(MeshShape, value) == 0x78, "MeshShape layout");
/* the original's frame; both objects are longer than what is known of them */
typedef struct {
    uint8_t  unknown_0x00[0x0C]; /* the saved registers */
    uint32_t archive[4];         /* +0x0C */
    uint32_t reader[7];          /* +0x1C */
} TreeReadFrame;
_Static_assert(offsetof(TreeReadFrame, reader) == 0x1C, "TreeReadFrame layout");
_Static_assert(sizeof(TreeReadFrame) == 0x38, "TreeReadFrame size");

static uint32_t mesh_body_triangles(uint32_t body_va)
{
    static const uint32_t k_number = MESH_SHAPE_NUMBER;
    MeshBody *body = GUEST(MeshBody, body_va);
    const uint32_t block = shape_take_memory(MESH_SHAPE_BYTES), part = body_va + (uint32_t)offsetof(MeshBody, part);
    const uint32_t mesh = block ? guest_thiscall(MESH_SHAPE_CONSTRUCT_VA, block, 1, &k_number) : 0;
    const uint32_t things = body->things;
    guest_thiscall(MESH_SHAPE_WORDS_VA, mesh, 1, &things);
    GUEST(MeshShape, mesh)->value = body->value;
    guest_thiscall(MESH_SHAPE_ADD_PART_VA, mesh, 1, &part);
    return mesh;
}

static uint32_t mesh_body_shape(uint32_t body_va, uint32_t frame_va)
{
    MeshBody *body = GUEST(MeshBody, body_va);
    const uint32_t archive = frame_va + (uint32_t)offsetof(TreeReadFrame, archive);
    const uint32_t reader = frame_va + (uint32_t)offsetof(TreeReadFrame, reader);
    const uint32_t mesh = mesh_body_triangles(body_va);
    const uint32_t source[3] = { body->tree_bytes, body->tree_count, READER_BYTES_NOT_ITS_OWN }, read[2] = { reader, 0 };
    body->things = 0;
    guest_thiscall(MEMORY_READER_CONSTRUCT_VA, reader, 3, source);
    guest_thiscall(ARCHIVE_CONSTRUCT_VA, archive, 2, read);
    const uint32_t tree = guest_thiscall(TREE_CODE_READ_VA, 0, 1, &archive);
    const uint32_t count = body->tree_count;
    guest_thiscall(TREE_CODE_FINISH_VA, tree, 1, &count);
    const uint32_t made_of[2] = { mesh, tree };
    const uint32_t shape = guest_thiscall(TREE_SHAPE_CONSTRUCT_VA, shape_block(TREE_SHAPE_BYTES), 2, made_of);
    simulation_object_release(mesh);
    guest_thiscall(TREE_CODE_RELEASE_VA, tree, 0, NULL);
    guest_thiscall(ARCHIVE_DESTROY_VA, archive, 0, NULL);
    guest_thiscall(MEMORY_READER_DESTROY_VA, reader, 0, NULL);
    return shape;
}

/* thiscall; plain ret; eax = the shape; 0x2C bytes of locals and three saved registers. Everything it makes is in new
 * memory: contact_writes_decline. */
void contact_glue_mesh_body_shape(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(TreeReadFrame);
    g_esp = frame;
    const uint32_t shape = mesh_body_shape(g_ecx, frame);
    g_esp = entry;
    g_eax = shape;
    guest_return(0);
}

/* 0x00128040: work out which bone of the drawn skeleton each limb of a ragdoll is, by name, and from that the two lists
 * of parents and the mapper that takes a pose from one to the other. A limb hangs on the nearest limb above its bone. */
#define RAGDOLL_FIND_CORRECTIONS_VA 0x00127790u  /* thiscall (): ragdoll_find_corrections */
#define BONE_NUMBER_VA          0x000E17E0u      /* thiscall on the skeleton (name) -> the bone's number, or -1 */
#define PARENTS_CONSTRUCT_VA    0x00127140u      /* thiscall (array of int16_t) -> itself */
#define PARENTS_ASSIGN_VA       0x00127860u      /* thiscall (other) */
#define MAPPER_CONSTRUCT_VA     0x00189D30u      /* thiscall (bones, bytes: leave out) -> itself */
#define MAPPER_ASSIGN_VA        0x001278F0u      /* thiscall (other) */
enum { LIMB_ATTRIBUTE_BONE_NAME = 5, NO_BONE = -1 };
typedef struct {
    uint8_t     unknown_0x000[0x88];
    uint32_t    limbs;           /* +0x088 */
    uint32_t    limb_count;      /* +0x08C  the bodies there are */
    uint8_t     unknown_0x090[0x1C];
    BoneParents limb_parents;    /* +0x0AC */
    BoneParents bone_parents;    /* +0x0C0 */
    PoseMapper  mapper;          /* +0x0D4 */
    uint8_t     unknown_0x0F4[0x20];
    uint32_t    skeleton;        /* +0x114  DrawnSkeleton * */
    uint8_t     unknown_0x118[4];
    int32_t     limbs_wanted;    /* +0x11C */
    int32_t     bone_count;      /* +0x120 */
    PoseArray   bone_of_limb;    /* +0x124  int32_t, -1: none */
    PoseArray   left_out;        /* +0x130  bytes */
    PoseArray   limb_of_bone;    /* +0x13C  int16_t, -1: none */
} RagdollMaps;
_Static_assert(offsetof(RagdollMaps, limb_parents) == 0x0AC, "RagdollMaps layout");
_Static_assert(offsetof(RagdollMaps, mapper) == 0x0D4, "RagdollMaps layout");
_Static_assert(offsetof(RagdollMaps, skeleton) == 0x114, "RagdollMaps layout");
_Static_assert(offsetof(RagdollMaps, limb_of_bone) == 0x13C, "RagdollMaps layout");
/* the original's frame */
typedef struct {
    uint8_t   unknown_0x00[0x20];
    PoseArray limb_parents;      /* +0x20  int16_t */
    PoseArray bone_parents;      /* +0x2C  int16_t */
    union { BoneParents parents; PoseMapper mapper; } made;      /* +0x38  one after the other */
} RagdollMapsFrame;
_Static_assert(offsetof(RagdollMapsFrame, made) == 0x38, "RagdollMapsFrame layout");
_Static_assert(sizeof(RagdollMapsFrame) == 0x58, "RagdollMapsFrame size");

static uint32_t maps_field(uint32_t ragdoll_va, size_t offset) { return ragdoll_va + (uint32_t)offset; }

static int16_t *map_words(PoseArray *array) { return GUEST(int16_t, array->data); }

static void map_resize(uint32_t array_va, int32_t count, uint32_t element_bytes)
{
    pose_array_reserve(array_va, count, element_bytes);
    GUEST(PoseArray, array_va)->count = count;
}

/* give back what an array holds, `element_bytes` each, unless it is not its own */
static void map_array_end(const PoseArray *array, uint32_t element_bytes)
{
    if (!(array->capacity & POSE_ARRAY_NOT_OWN))
        pose_memory_give(array->data, (uint32_t)pose_array_room(array) * element_bytes);
}

static void map_array_clear(PoseArray *array)
{
    array->data = 0;
    array->count = 0;
    array->capacity = POSE_ARRAY_NOT_OWN;
}

/* The arrays as long as they have to be; what is new says none, and leaves nothing out. */
static void ragdoll_maps_resize(uint32_t ragdoll_va, uint32_t frame_va)
{
    RagdollMaps *maps = GUEST(RagdollMaps, ragdoll_va);
    int32_t count = maps->limbs_wanted, old = maps->bone_of_limb.count;
    if (count > old)
        pose_array_reserve(maps_field(ragdoll_va, offsetof(RagdollMaps, bone_of_limb)), count, (uint32_t)sizeof(int32_t));
    for (; old < count; old++)
        GUEST(int32_t, maps->bone_of_limb.data)[old] = NO_BONE;
    maps->bone_of_limb.count = count;
    count = maps->limbs_wanted;
    old = maps->left_out.count;
    if (count > old)
        pose_array_reserve(maps_field(ragdoll_va, offsetof(RagdollMaps, left_out)), count, (uint32_t)sizeof(uint8_t));
    for (; old < count; old++)
        GUEST(uint8_t, maps->left_out.data)[old] = 0;
    maps->left_out.count = count;
    map_resize(maps_field(ragdoll_va, offsetof(RagdollMaps, limb_of_bone)), maps->bone_count, (uint32_t)sizeof(int16_t));
    map_resize(maps_field(frame_va, offsetof(RagdollMapsFrame, bone_parents)), maps->bone_count, (uint32_t)sizeof(int16_t));
    map_resize(maps_field(frame_va, offsetof(RagdollMapsFrame, limb_parents)), maps->limbs_wanted, (uint32_t)sizeof(int16_t));
}

static int32_t map_bone_number(const RagdollMaps *maps, uint32_t node)
{
    const uint32_t name = GUEST(const FollowingBone, node)->name;
    return (int32_t)guest_thiscall(BONE_NUMBER_VA, maps->skeleton, 1, &name);
}

/* the number of the limb with a bone's name, or -1 */
static int32_t map_find_limb(const RagdollMaps *maps, uint32_t name)
{
    static const uint32_t k_which = LIMB_ATTRIBUTE_BONE_NAME;
    int32_t number = 0;
    for (uint32_t at = maps->limbs; at != maps->limbs + maps->limb_count * (uint32_t)sizeof(uint32_t);
         at += (uint32_t)sizeof(uint32_t), number++) {
        const uint32_t limb = GUEST_U32(at);
        if (guest_thiscall(game_body_vtable(limb)->attribute, limb, 1, &k_which) == name)
            return number;
    }
    return NO_BONE;
}

/* The nearest limb above a bone, or -1. A bone above that the skeleton does not have is looked up as number -1, the word
 * before the array (kept). */
static int16_t map_limb_above(RagdollMaps *maps, uint32_t bone_va)
{
    for (uint32_t above = GUEST(const FollowingBone, bone_va)->above; above; above = GUEST(const FollowingBone, above)->above) {
        const int32_t number = map_bone_number(maps, above);
        const int16_t limb = map_words(&maps->limb_of_bone)[number];
        if (limb != NO_BONE)
            return limb;
    }
    return NO_BONE;
}

static void ragdoll_map_bone(uint32_t ragdoll_va, uint32_t index, RagdollMapsFrame *frame)
{
    RagdollMaps *maps = GUEST(RagdollMaps, ragdoll_va);
    const uint32_t bone_va = GUEST(const DrawnSkeleton, maps->skeleton)->bones + index * (uint32_t)sizeof(SkeletonBone);
    const int16_t limb = (int16_t)map_find_limb(maps, GUEST(const FollowingBone, bone_va)->name);
    if (limb != NO_BONE) {
        GUEST(uint32_t, GUEST(const RagdollBones, ragdoll_va)->bones)[limb] = bone_va;
        GUEST(uint32_t, maps->bone_of_limb.data)[limb] = index;
    }
    map_words(&maps->limb_of_bone)[index] = limb;
    if (limb != NO_BONE)
        map_words(&frame->limb_parents)[limb] = map_limb_above(maps, bone_va);
    const uint32_t above = GUEST(const FollowingBone, bone_va)->above;
    map_words(&frame->bone_parents)[index] = above ? (int16_t)map_bone_number(maps, above) : (int16_t)NO_BONE;
}

/* A list of parents of the ragdoll becomes the one worked out, which is given back. */
static void ragdoll_take_parents(uint32_t to, uint32_t array_va, uint32_t frame_va)
{
    const uint32_t made_va = maps_field(frame_va, offsetof(RagdollMapsFrame, made));
    const uint32_t made = guest_thiscall(PARENTS_CONSTRUCT_VA, made_va, 1, &array_va);
    guest_thiscall(PARENTS_ASSIGN_VA, to, 1, &made);
    map_array_end(&GUEST(const BoneParents, made_va)->parents, (uint32_t)sizeof(int16_t));
    map_array_end(GUEST(const PoseArray, array_va), (uint32_t)sizeof(int16_t));
    map_array_clear(GUEST(PoseArray, array_va));
}

static void ragdoll_take_mapper(uint32_t ragdoll_va, uint32_t frame_va)
{
    const uint32_t made_va = maps_field(frame_va, offsetof(RagdollMapsFrame, made));
    const uint32_t args[2] = { maps_field(ragdoll_va, offsetof(RagdollMaps, bone_of_limb)),
                               maps_field(ragdoll_va, offsetof(RagdollMaps, left_out)) };
    const uint32_t made = guest_thiscall(MAPPER_CONSTRUCT_VA, made_va, 2, args);
    guest_thiscall(MAPPER_ASSIGN_VA, maps_field(ragdoll_va, offsetof(RagdollMaps, mapper)), 1, &made);
    map_array_end(&GUEST(const PoseMapper, made_va)->left_out, (uint32_t)sizeof(uint8_t));
    map_array_end(&GUEST(const PoseMapper, made_va)->bones, (uint32_t)sizeof(int32_t));
}

static void ragdoll_make_maps(uint32_t ragdoll_va, uint32_t frame_va)
{
    RagdollMapsFrame *frame = GUEST(RagdollMapsFrame, frame_va);
    const RagdollMaps *maps = GUEST(const RagdollMaps, ragdoll_va);
    guest_thiscall(RAGDOLL_FIND_CORRECTIONS_VA, ragdoll_va, 0, NULL);
    map_array_clear(&frame->bone_parents);
    map_array_clear(&frame->limb_parents);
    ragdoll_maps_resize(ragdoll_va, frame_va);
    for (uint32_t i = 0; i < (uint32_t)maps->bone_count; i++)
        ragdoll_map_bone(ragdoll_va, i, frame);
    ragdoll_take_parents(maps_field(ragdoll_va, offsetof(RagdollMaps, bone_parents)),
                         maps_field(frame_va, offsetof(RagdollMapsFrame, bone_parents)), frame_va);
    ragdoll_take_parents(maps_field(ragdoll_va, offsetof(RagdollMaps, limb_parents)),
                         maps_field(frame_va, offsetof(RagdollMapsFrame, limb_parents)), frame_va);
    ragdoll_take_mapper(ragdoll_va, frame_va);
}

/* thiscall; plain ret; al = 1, always; 0x48 bytes of locals and four saved registers. The original ends both arrays once
 * more, which does nothing to an empty one. It fills blocks that it gives back before it returns:
 * ragdoll_writes_decline. */
void ragdoll_glue_make_maps(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(RagdollMapsFrame);
    g_esp = frame;
    ragdoll_make_maps(g_ecx, frame);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | 1u;
    guest_return(0);
}

/* 0x00130650: construct a ragdoll of limbs (class 0x00237880) over the entities of a saved simulation. Each entity gets a
 * limb, unless it has one; with bones given, an entity that is no bone's is dropped again. */
#define LIMBED_RAGDOLL_VTABLE    0x00237880u
#define LIMBED_LISTENER_VTABLE   0x00237878u
#define RAGDOLL_VALUE_0X98_VA    0x00226E0Cu     /* a float; what it is is not known */
#define ZERO_PLACE_VA            0x00270A70u     /* four floats */
#define QUAT_OF_ROWS_VA          0x000B8870u     /* thiscall (rows): the quaternion of a matrix */
#define RAGDOLL_DROP_ENTITY_VA   0x0012DDA0u     /* thiscall (entity, 1) */
enum { LIMB_ATTRIBUTE_WHICH_BONE = 9 };          /* which of the bones of its name, from 1; 0 is the first too */
enum { BONE_IS_ANOTHER = 0x32 };                 /* a smaller word in the list of bones is the number of another there */
typedef struct { uint32_t position[4], orientation[4]; } EntityPlace;
_Static_assert(sizeof(EntityPlace) == 0x20, "EntityPlace size");
typedef struct {
    uint32_t  vtable, kind, unknown_0x08;
    uint32_t  looked_at;         /* +0x0C */
    uint32_t  unknown_0x10;
    uint32_t  listener_vtable;   /* +0x14  what its constraints tell things to */
    PoseArray entities;          /* +0x18  the three lists are the caller's */
    PoseArray constraints;       /* +0x24 */
    PoseArray actions;           /* +0x30 */
    PoseArray places;            /* +0x3C  EntityPlace[]: where the entities were when they were saved */
    PoseArray bones;             /* +0x48  FollowingBone *[] */
    uint32_t  root_bone;         /* +0x54 */
    uint32_t  whole;             /* +0x58 */
    uint32_t  unknown_0x5C;
    uint32_t  position[3];       /* +0x60 */
    uint32_t  orientation[4];    /* +0x6C */
    float     mass;              /* +0x7C */
    float     unknown_0x80;
    uint32_t  unknown_0x84;
    PoseArray limbs;             /* +0x88  Limb *[] */
    uint32_t  unknown_0x94;
    uint32_t  value_0x98;
    uint8_t   is_made;           /* +0x9C */
} LimbedRagdoll;
_Static_assert(offsetof(LimbedRagdoll, entities) == 0x18, "LimbedRagdoll layout");
_Static_assert(offsetof(LimbedRagdoll, bones) == 0x48, "LimbedRagdoll layout");
_Static_assert(offsetof(LimbedRagdoll, mass) == 0x7C, "LimbedRagdoll layout");
_Static_assert(offsetof(LimbedRagdoll, limbs) == 0x88, "LimbedRagdoll layout");
_Static_assert(offsetof(LimbedRagdoll, is_made) == 0x9C, "LimbedRagdoll layout");
typedef struct {
    int32_t  bone_count;
    uint32_t bones;              /* FollowingBone *[], some 0, some below BONE_IS_ANOTHER */
    uint32_t entity_count, entities, constraint_count, constraints, action_count, actions;
    uint32_t saved_places;       /* SavedPlaces *, or 0 */
    uint32_t kind;
} LimbedRagdollArguments;
typedef struct {
    uint32_t entity;
    uint8_t  unknown_0x04[0x0C];
    uint32_t rows[12];           /* +0x10 */
    uint32_t position[4];        /* +0x40 */
} SavedPlace;
_Static_assert(sizeof(SavedPlace) == 0x50, "SavedPlace size");
typedef struct { uint32_t unknown_0x00[2], places; int32_t count; } SavedPlaces;       /* +0x08, +0x0C */
/* a constraint of kind C: what the ragdoll sets on it */
typedef struct {
    uint8_t  unknown_0x00[0x2D];
    uint8_t  flag_0x2D;
    uint8_t  unknown_0x2E[2];
    uint32_t listener;           /* +0x30 */
} ListenedConstraint;
_Static_assert(offsetof(ListenedConstraint, listener) == 0x30, "ListenedConstraint layout");
/* where the walk over the entities is: an entity that is dropped takes no place */
typedef struct { uint32_t entity_at; uint32_t index; } LimbedWalk;

static PoseArray caller_list(uint32_t data, uint32_t count)
{
    return (PoseArray){ data, (int32_t)count, count | POSE_ARRAY_NOT_OWN };
}

static PoseArray full_list(uint32_t count, uint32_t element_bytes)
{
    return (PoseArray){ pose_memory_take(count * element_bytes), (int32_t)count, count };
}

static void limbed_ragdoll_fields(LimbedRagdoll *ragdoll, const LimbedRagdollArguments *a)
{
    ragdoll->vtable = LIMBED_RAGDOLL_VTABLE;
    ragdoll->listener_vtable = LIMBED_LISTENER_VTABLE;
    ragdoll->entities = caller_list(a->entities, a->entity_count);
    ragdoll->constraints = caller_list(a->constraints, a->constraint_count);
    ragdoll->actions = caller_list(a->actions, a->action_count);
    ragdoll->places = full_list(a->entity_count, (uint32_t)sizeof(EntityPlace));
    ragdoll->bones = full_list(a->entity_count, (uint32_t)sizeof(uint32_t));
    ragdoll->whole = 0;
    memcpy(ragdoll->position, GUEST(const uint32_t, RAGDOLL_ORIGIN_VA), sizeof ragdoll->position);
    memcpy(ragdoll->orientation, GUEST(const uint32_t, RAGDOLL_NO_TURN_VA), sizeof ragdoll->orientation);
    ragdoll->mass = 0.0f;
    ragdoll->unknown_0x80 = 0.0f;
    ragdoll->limbs = (PoseArray){ 0, 0, POSE_ARRAY_NOT_OWN };
    ragdoll->value_0x98 = GUEST_U32(RAGDOLL_VALUE_0X98_VA);
    ragdoll->is_made = 0;
    if (a->bone_count > 0)
        ragdoll->root_bone = GUEST_U32(a->bones);
}

/* The constraints of kind C get the ragdoll's listener; the ones inside them are not to be in the world on their own. */
static void limbed_ragdoll_listen(uint32_t ragdoll_va, uint32_t answer_va)
{
    const RagdollJoints *joints = GUEST(const RagdollJoints, ragdoll_va);
    for (uint32_t at = joints->constraints; at != joints_constraints_end(joints); at += WORD) {
        if (constraint_kind(GUEST_U32(at)) != CONSTRAINT_KIND_C)
            continue;
        ListenedConstraint *constraint = GUEST(ListenedConstraint, GUEST_U32(at));
        const uint32_t inner = GUEST(const WrappingConstraint, GUEST_U32(at))->inner;
        constraint->flag_0x2D = 0;
        constraint->listener = ragdoll_va + (uint32_t)offsetof(LimbedRagdoll, listener_vtable);
        if (constraint_group(inner))
            world_let_constraint_go(inner, answer_va);
    }
}

/* the limb an entity names as its own, or 0 */
static uint32_t entity_own_limb(uint32_t entity_va)
{
    const SimulatedEntity *entity = GUEST(const SimulatedEntity, entity_va);
    const EntityValue *values = GUEST(const EntityValue, entity->values);
    for (int32_t i = 0; i < entity->value_count; i++)
        if (values[i].key == LIMB_ATTRIBUTE_ITSELF)
            return values[i].value;
    return 0;
}

static uint32_t entity_new_limb(uint32_t entity_va)
{
    const uint32_t limb = limb_make(), itself[2] = { limb, LIMB_ATTRIBUTE_ITSELF };
    guest_thiscall(LIMB_SET_ENTITY_VA, limb, 1, &entity_va);
    guest_thiscall(game_body_vtable(limb)->set_attribute, limb, 2, itself);
    return limb;
}

static void limbed_ragdoll_add_limb(uint32_t ragdoll_va, uint32_t limb)
{
    LimbedRagdoll *ragdoll = GUEST(LimbedRagdoll, ragdoll_va);
    const uint32_t grow[2] = { ragdoll_va + (uint32_t)offsetof(LimbedRagdoll, limbs), WORD };
    if (ragdoll->limbs.count == pose_array_room(&ragdoll->limbs))
        guest_thiscall(WORD_LIST_DOUBLE_VA, 0, 2, grow);
    GUEST(uint32_t, ragdoll->limbs.data)[ragdoll->limbs.count] = limb;
    ragdoll->limbs.count++;
    guest_thiscall(LIMB_MASS_VA, limb, 0, NULL);
    ragdoll->mass = (float)x87_add(guest_pop_st0(), ragdoll->mass);
}

static const SavedPlace *saved_place_of(const SavedPlaces *saved, uint32_t entity)
{
    const SavedPlace *places = GUEST(const SavedPlace, saved->places);
    for (int32_t i = 0; i < saved->count; i++)
        if (places[i].entity == entity)
            return &places[i];
    return NULL;
}

/* Note where an entity was when it was saved: at the origin, not turned, when nobody says. Without saved places the list
 * is emptied. (The original has a call there to make room for more, on a test that is never true.) */
static void limbed_ragdoll_note_place(LimbedRagdoll *ragdoll, const LimbedWalk *walk, uint32_t saved_va)
{
    if (!saved_va) {
        ragdoll->places.count = 0;
        return;
    }
    const uint32_t place_va = ragdoll->places.data + walk->index * (uint32_t)sizeof(EntityPlace);
    const SavedPlaces *saved = GUEST(const SavedPlaces, saved_va);
    const SavedPlace *known = saved_place_of(saved, GUEST_U32(walk->entity_at));
    EntityPlace *place = GUEST(EntityPlace, place_va);
    if (!known) {
        memcpy(place->position, GUEST(const uint32_t, ZERO_PLACE_VA), sizeof place->position);
        memset(place->orientation, 0, sizeof place->orientation);
        place->orientation[3] = GUEST_U32(GAME_FLOAT_1_VA);
        return;
    }
    const uint32_t number = (uint32_t)(known - GUEST(const SavedPlace, saved->places));
    const uint32_t rows = saved->places + number * (uint32_t)sizeof(SavedPlace) + (uint32_t)offsetof(SavedPlace, rows);
    memcpy(place->position, known->position, sizeof place->position);
    guest_thiscall(QUAT_OF_ROWS_VA, place_va + (uint32_t)offsetof(EntityPlace, orientation), 1, &rows);
}

static uint32_t limb_attribute(uint32_t limb, uint32_t which)
{
    return guest_thiscall(game_body_vtable(limb)->attribute, limb, 1, &which);
}

/* The bone a limb is for, by name; of several with one name the limb says which. 0: none, or one that stands for another
 * in the list (kept: the limb is dropped then). */
static uint32_t limb_find_bone(uint32_t limb, const LimbedRagdollArguments *a)
{
    const uint32_t *bones = GUEST(const uint32_t, a->bones);
    int32_t before = (int32_t)limb_attribute(limb, LIMB_ATTRIBUTE_WHICH_BONE);
    if (before > 0)
        before--;
    for (int32_t i = 0; i < a->bone_count; i++) {
        const uint32_t word = bones[i];
        if (word == 0 || word == BONE_IS_ANOTHER)
            continue;
        const bool is_another = word < BONE_IS_ANOTHER;
        const uint32_t name = GUEST(const FollowingBone, is_another ? bones[word] : word)->name;
        if (name == limb_attribute(limb, LIMB_ATTRIBUTE_BONE_NAME) && before-- == 0)
            return is_another ? 0 : bones[i];
    }
    return 0;
}

/* The limb of the entity the walk is at. False: it is for no bone, and the ragdoll does without the entity. */
static bool limbed_ragdoll_take_entity(uint32_t ragdoll_va, const LimbedWalk *walk, const LimbedRagdollArguments *a)
{
    LimbedRagdoll *ragdoll = GUEST(LimbedRagdoll, ragdoll_va);
    const uint32_t own = entity_own_limb(GUEST_U32(walk->entity_at));
    const uint32_t limb = own ? own : entity_new_limb(GUEST_U32(walk->entity_at));
    limbed_ragdoll_add_limb(ragdoll_va, limb);
    limbed_ragdoll_note_place(ragdoll, walk, a->saved_places);
    if (a->bone_count <= 0)
        return true;
    GUEST(uint32_t, ragdoll->bones.data)[walk->index] = 0;
    const uint32_t bone = limb_find_bone(limb, a);
    GUEST(uint32_t, ragdoll->bones.data)[walk->index] = bone;
    if (bone)
        return true;
    const uint32_t drop[2] = { GUEST_U32(walk->entity_at), 1 };
    guest_thiscall(RAGDOLL_DROP_ENTITY_VA, ragdoll_va, 2, drop);
    if (!own)
        held_body_delete(limb);
    return false;
}

static void limbed_ragdoll_construct(uint32_t ragdoll_va, const LimbedRagdollArguments *a, uint32_t answer_va)
{
    LimbedRagdoll *ragdoll = GUEST(LimbedRagdoll, ragdoll_va);
    guest_thiscall(STAND_IN_BASE_CONSTRUCT_VA, ragdoll_va, 1, &a->kind);
    limbed_ragdoll_fields(ragdoll, a);
    limbed_ragdoll_listen(ragdoll_va, answer_va);
    ragdoll->mass = 0.0f;
    LimbedWalk walk = { ragdoll->entities.data, 0 };
    while (walk.entity_at != ragdoll->entities.data + (uint32_t)ragdoll->entities.count * WORD) {
        if (!limbed_ragdoll_take_entity(ragdoll_va, &walk, a))
            continue;
        walk.entity_at += WORD;
        walk.index++;
    }
    ragdoll->looked_at = GUEST_U32(ragdoll->limbs.data);
}

/* thiscall, ten arguments, ret 0x28; eax = the ragdoll. A frame aligned to 16 bytes, 0x24 bytes of locals and three saved
 * registers; the world's answer goes into a byte of it. It makes limbs and counts references to them:
 * ragdoll_writes_decline. */
void ragdoll_glue_limbed_ragdoll_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, frame = ((entry - 4u) & ~15u) - 0x30u;
    const LimbedRagdollArguments a = {
        .bone_count = (int32_t)guest_arg(0), .bones = guest_arg(1), .entity_count = guest_arg(2), .entities = guest_arg(3),
        .constraint_count = guest_arg(4), .constraints = guest_arg(5), .action_count = guest_arg(6), .actions = guest_arg(7),
        .saved_places = guest_arg(8), .kind = guest_arg(9),
    };
    g_esp = frame;
    limbed_ragdoll_construct(self, &a, frame + 0x17u);
    g_esp = entry;
    g_eax = self;
    guest_return(0x28);
}

/* 0x0012D960: read a simulation that was saved with a model: its rigid bodies, constraints and actions, as many as the
 * caller has asked for, the shapes they use and the places the bodies were in. Every one is made known by its name, and
 * the references among them are put right at the end. */
#define SAVED_FILE_CONSTRUCT_VA  0x00187BD0u     /* thiscall (reader, what the format keeps) -> itself */
#define SAVED_FILE_DESTROY_VA    0x00187C60u     /* thiscall () */
#define SAVED_FORMAT_NEXT_VA     0x00188730u     /* thiscall (file *) -> SavedThing *, or 0 at the end */
#define SAVED_FORMAT_MAKE_VA     0x00188680u     /* thiscall (thing, 0) -> the object, or 0 */
#define SAVED_CLASS_IS_VA        0x000B9170u     /* thiscall on a class (answer *, class): that one or made from it? */
#define SAVED_NAMES_VA           0x00132040u     /* () -> the objects read so far, by name */
#define SAVED_NAMES_ADD_VA       0x00187E10u     /* thiscall (object, name) */
#define SAVED_NAMES_CONNECT_VA   0x00187D50u     /* thiscall () */
#define BODY_HAS_VALUE_VA        0x00123760u     /* thiscall (answer *, key) */
#define BODY_VALUE_SET_VA        0x0012AD60u     /* thiscall on a limb (value, key) */
#define LIMB_DESTROY_VA          0x0012C6F0u     /* thiscall () */
#define NAME_CRC_VA              0x000D54A0u     /* registers: string, seed -> the CRC */
#define THICK_SHAPE_CONSTRUCT_VA 0x0018DA50u     /* thiscall (shape, body, float) -> itself */
#define CLASS_CONSTRAINT_VA      0x00270C34u     /* "hkConstraint" */
#define CLASS_ACTION_VA          0x00270C0Cu     /* "hkAction" */
#define CLASS_SHAPE_VA           0x00270974u     /* "hkShape" */
#define CLASS_RIGID_BODY_VA      0x00270B14u     /* "hkRigidBody" */
#define CLASS_BODY_PLACES_VA     0x002873FCu     /* "hkSerializedDisplayRbTransforms": SavedPlaces */
#define THICK_SHAPE_NUMBER_BITS  0x40A33333u     /* 5.1f */
enum { SAVED_THING_IS_OBJECT = 2, THICK_SHAPE_BYTES = 0x40 };
enum { SHAPE_KIND_THICK_FIRST = 4, SHAPE_KIND_THICK_LAST = 8 };
typedef struct {
    uint32_t vtable;             /* +0x00 there: (1): delete it */
    uint32_t unknown_0x04, kind; /* +0x08  SAVED_THING_... */
    uint32_t name;               /* +0x0C  a string */
    uint32_t unknown_0x10;
    uint32_t class_va;           /* +0x14 */
} SavedThing;
_Static_assert(offsetof(SavedThing, class_va) == 0x14, "SavedThing layout");
typedef struct { uint32_t unknown_0x00[2], kept; } SavedFormat;                        /* +0x08 */
typedef struct { uint32_t unknown_0x00, find; } SavedNamesVtable;                      /* +0x04  (name, object *) */
typedef struct { uint32_t unknown_0x00[5], kind; } ShapeKindVtable;                    /* +0x14  () */
typedef struct { uint32_t unknown_0x00[3], shape; } ShapedEntity;                      /* +0x0C */
enum { SAVED_NAMES_FOUND = 1 };
/* one of the caller's lists; at first the count says how many it wants */
typedef struct { uint32_t things_va, count_va; int32_t most; } SavedList;
typedef struct {
    uint32_t  format, places_out;        /* the last may be 0 */
    SavedList bodies, constraints, actions;
    bool      thicken;           /* the round shapes of bodies are put in another */
} SavedSimulation;
/* the original's frame */
typedef struct {
    uint8_t  unknown_0x00[0x10]; /* the saved registers */
    uint8_t  answer[8];          /* +0x10  each question has a byte of its own */
    uint8_t  unknown_0x18[0x0C];
    uint32_t found;              /* +0x24  not looked at */
    uint32_t file[5];            /* +0x28 */
    uint32_t reader[7];          /* +0x3C */
    uint8_t  limb[LIMB_BYTES];   /* +0x58 */
} SavedSimulationFrame;
_Static_assert(offsetof(SavedSimulationFrame, limb) == 0x58, "SavedSimulationFrame layout");
_Static_assert(sizeof(SavedSimulationFrame) == 0xA4, "SavedSimulationFrame size");
enum { ANSWER_SHAPE = 2, ANSWER_BODY, ANSWER_ACTION, ANSWER_NAMED, ANSWER_CONSTRAINT, ANSWER_PLACES };

static uint32_t saved_frame_at(uint32_t frame_va, size_t offset) { return frame_va + (uint32_t)offset; }

static uint32_t saved_answer(uint32_t frame_va, uint32_t which)
{
    return frame_va + (uint32_t)offsetof(SavedSimulationFrame, answer) + which;
}

static void saved_list_open(SavedList *list)
{
    const int32_t wanted = (int32_t)GUEST_U32(list->count_va);
    const uint32_t bytes = (uint32_t)wanted * WORD;
    list->most = 0;
    if (wanted <= 0)
        return;
    list->most = wanted;
    GUEST_U32(list->things_va) = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &bytes);
    GUEST_U32(list->count_va) = 0;
}

static bool saved_list_has_room(const SavedList *list) { return (int32_t)GUEST_U32(list->count_va) < list->most; }

static bool saved_list_put(const SavedList *list, uint32_t object)
{
    const uint32_t things = GUEST_U32(list->things_va);
    if (!things)
        return false;
    GUEST(uint32_t, things)[(int32_t)GUEST_U32(list->count_va)] = object;
    return true;
}

static bool saved_thing_is(const SavedThing *thing, uint32_t class_va, uint32_t answer_va)
{
    const uint32_t args[2] = { answer_va, thing->class_va };
    return *GUEST(const uint8_t, guest_thiscall(SAVED_CLASS_IS_VA, class_va, 2, args)) != 0;
}

static uint32_t saved_thing_make(uint32_t format, uint32_t thing_va)
{
    const uint32_t args[2] = { thing_va, 0 };
    return guest_thiscall(SAVED_FORMAT_MAKE_VA, format, 2, args);
}

static uint32_t saved_names(void) { return guest_thiscall(SAVED_NAMES_VA, 0, 0, NULL); }

/* A body without a name of its own gets the thing's, through a limb made for the moment. */
static void saved_body_name(uint32_t body, const SavedThing *thing, uint32_t frame_va)
{
    const uint32_t limb = saved_frame_at(frame_va, offsetof(SavedSimulationFrame, limb));
    const uint32_t ask[2] = { saved_answer(frame_va, ANSWER_NAMED), LIMB_ATTRIBUTE_BONE_NAME };
    if (*GUEST(const uint8_t, guest_thiscall(BODY_HAS_VALUE_VA, body, 2, ask)))
        return;
    guest_thiscall(LIMB_CONSTRUCT_VA, limb, 0, NULL);
    guest_thiscall(LIMB_SET_ENTITY_VA, limb, 1, &body);
    const uint32_t set[2] = { guest_call(NAME_CRC_VA, thing->name, 0, 0, NULL), LIMB_ATTRIBUTE_BONE_NAME };
    guest_thiscall(BODY_VALUE_SET_VA, limb, 2, set);
    guest_thiscall(LIMB_DESTROY_VA, limb, 0, NULL);
}

static int32_t entity_shape_kind(const ShapedEntity *entity)
{
    return (int32_t)guest_thiscall(GUEST(const ShapeKindVtable, GUEST_U32(entity->shape))->kind, entity->shape, 0, NULL);
}

static void saved_body_thicken(uint32_t body)
{
    ShapedEntity *entity = GUEST(ShapedEntity, body);
    if (entity_shape_kind(entity) < SHAPE_KIND_THICK_FIRST || entity_shape_kind(entity) > SHAPE_KIND_THICK_LAST)
        return;
    const uint32_t block = shape_block(THICK_SHAPE_BYTES), args[3] = { entity->shape, body, THICK_SHAPE_NUMBER_BITS };
    const uint32_t shape = guest_thiscall(THICK_SHAPE_CONSTRUCT_VA, block, 3, args);
    simulation_object_release(entity->shape);
    entity->shape = shape;
}

static uint32_t saved_body_take(const SavedSimulation *saved, uint32_t thing_va, uint32_t frame_va)
{
    const uint32_t body = saved_thing_make(saved->format, thing_va);
    if (saved_list_put(&saved->bodies, body)) {
        saved_body_name(body, GUEST(const SavedThing, thing_va), frame_va);
        GUEST_U32(saved->bodies.count_va)++;
        if (saved->thicken)
            saved_body_thicken(body);
    }
    if (body)
        GUEST(SharedPhysicsObject, body)->uses++;
    return body;
}

static uint32_t saved_constraint_take(const SavedSimulation *saved, uint32_t thing_va)
{
    const uint32_t constraint = saved_thing_make(saved->format, thing_va);
    if (saved_list_put(&saved->constraints, constraint))
        GUEST_U32(saved->constraints.count_va)++;
    if (constraint) {
        GUEST(SharedPhysicsObject, constraint)->uses++;
        GUEST(EntityConstraint, constraint)->group = 0;
    }
    return constraint;
}

static uint32_t saved_action_take(const SavedSimulation *saved, uint32_t thing_va)
{
    const uint32_t action = saved_thing_make(saved->format, thing_va);
    if (saved_list_put(&saved->actions, action))
        GUEST_U32(saved->actions.count_va)++;
    if (action) {
        GUEST(SharedPhysicsObject, action)->uses++;
        GUEST(WorldAction, action)->world = 0;
    }
    return action;
}

/* A shape is made when its name is known already; what it is made into is not noted. */
static void saved_shape_take(const SavedSimulation *saved, uint32_t thing_va, uint32_t frame_va)
{
    const uint32_t names = saved_names();
    const uint32_t args[2] = { GUEST(const SavedThing, thing_va)->name, saved_frame_at(frame_va, offsetof(SavedSimulationFrame, found)) };
    if (guest_thiscall(GUEST(const SavedNamesVtable, GUEST_U32(names))->find, names, 2, args) == SAVED_NAMES_FOUND)
        saved_thing_make(saved->format, thing_va);
}

/* Make one saved object, if it is of a class that is wanted: the object, when its name is to be noted, or 0. */
static uint32_t saved_object_take(const SavedSimulation *saved, uint32_t thing_va, uint32_t frame_va)
{
    const SavedThing *thing = GUEST(const SavedThing, thing_va);
    if (saved_thing_is(thing, CLASS_CONSTRAINT_VA, saved_answer(frame_va, ANSWER_CONSTRAINT)) && saved_list_has_room(&saved->constraints))
        return saved_constraint_take(saved, thing_va);
    if (saved_thing_is(thing, CLASS_ACTION_VA, saved_answer(frame_va, ANSWER_ACTION)) && saved_list_has_room(&saved->actions))
        return saved_action_take(saved, thing_va);
    if (saved_thing_is(thing, CLASS_SHAPE_VA, saved_answer(frame_va, ANSWER_SHAPE))) {
        saved_shape_take(saved, thing_va, frame_va);
        return 0;
    }
    if (saved_thing_is(thing, CLASS_RIGID_BODY_VA, saved_answer(frame_va, ANSWER_BODY)) && saved_list_has_room(&saved->bodies))
        return saved_body_take(saved, thing_va, frame_va);
    if (!saved_thing_is(thing, CLASS_BODY_PLACES_VA, saved_answer(frame_va, ANSWER_PLACES)))
        return 0;
    const uint32_t places = saved_thing_make(saved->format, thing_va);
    if (saved->places_out)
        GUEST_U32(saved->places_out) = places;
    return places;
}

static uint32_t saved_file_next(uint32_t format, uint32_t file) { return guest_thiscall(SAVED_FORMAT_NEXT_VA, format, 1, &file); }

static void saved_things_read(const SavedSimulation *saved, uint32_t thing_va, uint32_t frame_va)
{
    static const uint32_t k_free_it = 1;
    const uint32_t file = saved_frame_at(frame_va, offsetof(SavedSimulationFrame, file));
    for (; thing_va; thing_va = saved_file_next(saved->format, file)) {
        const SavedThing *thing = GUEST(const SavedThing, thing_va);
        const uint32_t object = thing->kind == SAVED_THING_IS_OBJECT ? saved_object_take(saved, thing_va, frame_va) : 0;
        if (object) {
            const uint32_t args[2] = { object, thing->name };
            guest_thiscall(SAVED_NAMES_ADD_VA, saved_names(), 2, args);
        }
        guest_thiscall(GUEST_U32(thing->vtable), thing_va, 1, &k_free_it);
    }
}

static void saved_simulation_read(SavedSimulation *saved, uint32_t bytes, uint32_t count, uint32_t frame_va)
{
    const uint32_t file = saved_frame_at(frame_va, offsetof(SavedSimulationFrame, file));
    const uint32_t reader = saved_frame_at(frame_va, offsetof(SavedSimulationFrame, reader));
    const uint32_t source[3] = { bytes, count, READER_BYTES_NOT_ITS_OWN };
    guest_thiscall(MEMORY_READER_CONSTRUCT_VA, reader, 3, source);
    const uint32_t made_of[2] = { reader, GUEST(const SavedFormat, saved->format)->kept };
    guest_thiscall(SAVED_FILE_CONSTRUCT_VA, file, 2, made_of);
    const uint32_t first = saved_file_next(saved->format, file);
    GUEST_U32(saved->bodies.things_va) = 0;
    GUEST_U32(saved->constraints.things_va) = 0;
    GUEST_U32(saved->actions.things_va) = 0;
    saved_list_open(&saved->bodies);
    saved_list_open(&saved->constraints);
    saved_list_open(&saved->actions);
    saved_things_read(saved, first, frame_va);
    guest_thiscall(SAVED_NAMES_CONNECT_VA, saved_names(), 0, NULL);
    guest_thiscall(SAVED_FILE_DESTROY_VA, file, 0, NULL);
    guest_thiscall(MEMORY_READER_DESTROY_VA, reader, 0, NULL);
}

/* ecx = the bytes, edx = how many, and nine arguments: the format; where the places go; the lists of bodies, constraints
 * and actions with their counts; whether to thicken (a byte). ret 0x24; no caller reads a result. 0x94 bytes of locals and
 * four saved registers. Everything it makes is in new memory: ragdoll_writes_decline. */
void ragdoll_glue_saved_simulation_read(void)
{
    const uint32_t entry = g_esp, bytes = g_ecx, count = g_edx, frame = entry - (uint32_t)sizeof(SavedSimulationFrame);
    SavedSimulation saved = {
        .format = guest_arg(0), .places_out = guest_arg(1), .bodies = { guest_arg(2), guest_arg(3), 0 },
        .constraints = { guest_arg(4), guest_arg(5), 0 }, .actions = { guest_arg(6), guest_arg(7), 0 },
        .thicken = (guest_arg(8) & 0xFFu) != 0,
    };
    g_esp = frame;
    saved_simulation_read(&saved, bytes, count, frame);
    g_esp = entry;
    guest_return(0x24);
}


/* ------------------------------------------------ putting bodies somewhere */

#define ENTITY_SET_POSITION_VA    0x0012BFC0u    /* thiscall on the entity (four floats *) */
#define ENTITY_SET_ORIENTATION_VA 0x0012C010u    /* thiscall on the entity (four floats *) */
#define ENTITY_IMPULSE_CENTRE_VA  0x0012C670u    /* thiscall on the entity (four floats *) */
#define ENTITY_WAKE_AND_GO_VA     0x000755B0u    /* thiscall on the entity (velocity) */
#define BODY_MOVE_TOWARDS_VA      0x0012C890u    /* thiscall on the body object (three floats *, seconds) */
#define BODY_TURN_TOWARDS_VA      0x00132E20u    /* thiscall on the body object (four floats *, seconds) */
#define ENTITY_TURN_TOWARDS_VA    0x0018D230u    /* cdecl (four floats *, turns a second, entity) */
#define PLACE_VEC3_ADD_VA         0x000D4770u    /* registers: out, a; (b) */
#define STANDSTILL_VA             0x00270A70u    /* four floats: 0 */
enum { MOTION_FIXED = 7, PLACED_KIND_NOT_MOVED = 2 };
typedef struct { uint8_t unknown_0x00[8]; uint32_t world; } SimulatedThing;               /* +0x08  0: not in it */
_Static_assert(offsetof(SimulatedThing, world) == 8, "SimulatedThing layout");
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t kind;               /* +0x18  () -> number */
    uint8_t  unknown_0x1C[0x4C];
    uint32_t impulse_at;         /* +0x68  (impulse, point: four floats each) */
} LimbMotionVtable;
_Static_assert(offsetof(LimbMotionVtable, kind) == 0x18, "LimbMotionVtable layout");
_Static_assert(offsetof(LimbMotionVtable, impulse_at) == 0x68, "LimbMotionVtable layout");
typedef struct { PlacedBody body; uint8_t unknown_0x44[0x14]; uint32_t kind; } PlacedKindBody;             /* +0x58 */
_Static_assert(offsetof(PlacedKindBody, kind) == 0x58, "PlacedKindBody layout");
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t set_orientation; } BodyTurnVtable;                   /* +0x2C  (four floats *) */
_Static_assert(offsetof(BodyTurnVtable, set_orientation) == 0x2C, "BodyTurnVtable layout");
/* the 16-byte aligned frame of these routines: one or two vectors, and the byte the wake test asks for */
typedef struct {
    uint8_t  saved[0x0F];
    uint8_t  awake;              /* +0x0F */
    uint32_t vector[4];          /* +0x10  floats, as bits */
    uint32_t second[4];          /* +0x20  0x0012C790 only */
} PlacingFrame;
_Static_assert(offsetof(PlacingFrame, awake) == 0x0F, "PlacingFrame layout");
_Static_assert(offsetof(PlacingFrame, second) == 0x20, "PlacingFrame layout");
#define PLACING_FRAME_ONE 0x20u                  /* the frame with one vector */

static uint32_t placing_frame(uint32_t entry, uint32_t bytes) { return ((entry - 4u) & ~15u) - bytes; }

/* three floats and a w of 0 */
static void point_with_no_w(uint32_t *to, const uint32_t *from)
{
    memcpy(to, from, 3 * sizeof *to);
    to[3] = 0;
}

/* wake the group an entity sleeps in, as entity_wake_and_set_velocity does first */
static void limb_entity_wake(uint32_t entity, uint32_t awake_va)
{
    if (*GUEST(const uint8_t, guest_thiscall(ENTITY_GROUP_AWAKE_VA, entity, 1, &awake_va)) == 0
        && GUEST(const GroupedEntity, entity)->group)
        guest_thiscall(ENTITY_GROUP_WAKE_VA, entity, 0, NULL);
}

static const LimbMotionVtable *limb_motion_vtable(uint32_t motion) { return GUEST(const LimbMotionVtable, GUEST_U32(motion)); }

/* 0x0012C790: push a limb, at a point or at its centre; not one that the game moves. */
static void limb_push(uint32_t limb_va, uint32_t impulse, uint32_t point, bool at_point, uint32_t frame_va)
{
    PlacingFrame *frame = GUEST(PlacingFrame, frame_va);
    const uint32_t impulse_va = frame_va + (uint32_t)offsetof(PlacingFrame, second);
    if (limb_answers(limb_va, game_body_vtable(limb_va)->is_keyframed))
        return;
    const uint32_t entity = GUEST(const Limb, limb_va)->entity;
    point_with_no_w(frame->second, GUEST(const uint32_t, impulse));
    if (!at_point) {
        guest_thiscall(ENTITY_IMPULSE_CENTRE_VA, entity, 1, &impulse_va);
        return;
    }
    point_with_no_w(frame->vector, GUEST(const uint32_t, point));
    limb_entity_wake(entity, frame_va + (uint32_t)offsetof(PlacingFrame, awake));
    const uint32_t motion = GUEST(const MovingEntity, entity)->motion;
    const uint32_t args[2] = { impulse_va, frame_va + (uint32_t)offsetof(PlacingFrame, vector) };
    guest_thiscall(limb_motion_vtable(motion)->impulse_at, motion, 2, args);
}

/* thiscall (three floats *, three floats *, a dword whose low byte counts); ret 0xC; no caller reads a result */
void contact_glue_limb_push(void)
{
    const uint32_t entry = g_esp, frame = placing_frame(entry, (uint32_t)sizeof(PlacingFrame));
    const uint32_t impulse = guest_arg(0), point = guest_arg(1);
    const bool at_point = (guest_arg(2) & 0xFFu) != 0;
    g_esp = frame;
    limb_push(g_ecx, impulse, point, at_point, frame);
    g_esp = entry;
    guest_return(0x0C);
}

/* note where a body object is to be: the place, and its offset turned with it added */
static void body_note_position(uint32_t body_va, uint32_t position_va, uint32_t from, uint32_t turned_va)
{
    memcpy(GUEST(uint32_t, position_va), GUEST(const uint32_t, from), 3 * sizeof(uint32_t));
    if (!GUEST(const OffsetLimb, body_va)->has_offset)
        return;
    const uint32_t orientation = guest_thiscall(game_body_vtable(body_va)->orientation, body_va, 0, NULL);
    guest_call(TURN_VECTOR_VA, turned_va, body_va + (uint32_t)offsetof(OffsetLimb, offset), 1, &orientation);
    guest_call(PLACE_VEC3_ADD_VA, position_va, position_va, 1, &turned_va);
}

/* the same for how it is turned, made one long */
static void body_note_orientation(uint32_t orientation_va, uint32_t from)
{
    memcpy(GUEST(uint32_t, orientation_va), GUEST(const uint32_t, from), 4 * sizeof(uint32_t));
    guest_thiscall(QUAT_NORMALIZE_VA, orientation_va, 0, NULL);
}

static void entity_put_at(uint32_t entity, uint32_t position_va, uint32_t vector_va)
{
    point_with_no_w(GUEST(uint32_t, vector_va), GUEST(const uint32_t, position_va));
    guest_thiscall(ENTITY_SET_POSITION_VA, entity, 1, &vector_va);
}

static void entity_turn_to(uint32_t entity, uint32_t orientation_va, uint32_t vector_va)
{
    memcpy(GUEST(uint32_t, vector_va), GUEST(const uint32_t, orientation_va), 4 * sizeof(uint32_t));
    guest_thiscall(ENTITY_SET_ORIENTATION_VA, entity, 1, &vector_va);
}

/* have the body object arrive at its noted position a step from now */
static void body_move_in_a_step(uint32_t body_va, uint32_t position_va)
{
    const float seconds = (float)guest_call_float(STEP_SECONDS_VA);
    uint32_t args[2] = { position_va, 0 };
    memcpy(&args[1], &seconds, sizeof seconds);
    guest_thiscall(BODY_MOVE_TOWARDS_VA, body_va, 2, args);
}

/* an entity in the world whose motion cannot move */
static bool entity_is_fixed(uint32_t entity)
{
    if (!GUEST(const SimulatedThing, entity)->world)
        return false;
    const uint32_t motion = GUEST(const MovingEntity, entity)->motion;
    return guest_thiscall(limb_motion_vtable(motion)->kind, motion, 0, NULL) == MOTION_FIXED;
}

/* 0x0012C9E0: put a limb somewhere, at once or within the next step. */
static void limb_move_to(uint32_t limb_va, uint32_t place, bool at_once, uint32_t vector_va)
{
    const Limb *limb = GUEST(const Limb, limb_va);
    const uint32_t position = limb_va + (uint32_t)offsetof(Limb, position);
    body_note_position(limb_va, position, place, vector_va);
    if (entity_is_fixed(limb->entity))
        return;
    if (at_once)
        entity_put_at(limb->entity, position, vector_va);
    else
        body_move_in_a_step(limb_va, position);
}

/* thiscall (three floats *, a dword whose low byte counts); ret 8; no caller reads a result */
void contact_glue_limb_move_to(void)
{
    const uint32_t entry = g_esp, frame = placing_frame(entry, PLACING_FRAME_ONE), place = guest_arg(0);
    const bool at_once = (guest_arg(1) & 0xFFu) != 0;
    g_esp = frame;
    limb_move_to(g_ecx, place, at_once, frame + (uint32_t)offsetof(PlacingFrame, vector));
    g_esp = entry;
    guest_return(8);
}

/* 0x0012CC50: turn a limb, at once or by a spin that takes it there. */
static void limb_turn_to(uint32_t limb_va, uint32_t turn, bool at_once, uint32_t vector_va)
{
    static const uint32_t k_turns_a_second = 0x42055556u;   /* 33.33f */
    const Limb *limb = GUEST(const Limb, limb_va);
    const uint32_t orientation = limb_va + (uint32_t)offsetof(Limb, orientation);
    body_note_orientation(orientation, turn);
    if (entity_is_fixed(limb->entity))
        return;
    if (at_once) {
        entity_turn_to(limb->entity, orientation, vector_va);
    } else if (limb->entity && GUEST(const SimulatedThing, limb->entity)->world) {
        const uint32_t args[3] = { vector_va, k_turns_a_second, limb->entity };
        memcpy(GUEST(uint32_t, vector_va), limb->orientation, sizeof limb->orientation);
        guest_call(ENTITY_TURN_TOWARDS_VA, 0, 0, 3, args);
    }
}

/* thiscall (four floats *, a dword whose low byte counts); ret 8; no caller reads a result */
void contact_glue_limb_turn_to(void)
{
    const uint32_t entry = g_esp, frame = placing_frame(entry, PLACING_FRAME_ONE), turn = guest_arg(0);
    const bool at_once = (guest_arg(1) & 0xFFu) != 0;
    g_esp = frame;
    limb_turn_to(g_ecx, turn, at_once, frame + (uint32_t)offsetof(PlacingFrame, vector));
    g_esp = entry;
    guest_return(8);
}

static bool placed_body_moves(const PlacedKindBody *body) { return body->body.entity && body->kind != PLACED_KIND_NOT_MOVED; }

/* 0x00132E90 (slot +0x18 of the entity classes): put the body somewhere and stop it. */
static void entity_body_put_at(uint32_t body_va, uint32_t place, uint32_t frame_va)
{
    const PlacedKindBody *body = GUEST(const PlacedKindBody, body_va);
    const uint32_t position = body_va + (uint32_t)offsetof(PlacedBody, position);
    const uint32_t vector = frame_va + (uint32_t)offsetof(PlacingFrame, vector);
    static const uint32_t k_standstill = STANDSTILL_VA;
    body_note_position(body_va, position, place, vector);
    if (!placed_body_moves(body))
        return;
    entity_put_at(body->body.entity, position, vector);
    const uint32_t entity = body->body.entity;
    limb_entity_wake(entity, frame_va + (uint32_t)offsetof(PlacingFrame, awake));
    const uint32_t motion = GUEST(const MovingEntity, entity)->motion;
    guest_thiscall(GUEST(const EntityMotionVtable, GUEST_U32(motion))->set_velocity, motion, 1, &k_standstill);
}

/* thiscall (three floats *); ret 4; the slot has no result */
void contact_glue_entity_body_put_at(void)
{
    const uint32_t entry = g_esp, frame = placing_frame(entry, PLACING_FRAME_ONE), place = guest_arg(0);
    g_esp = frame;
    entity_body_put_at(g_ecx, place, frame);
    g_esp = entry;
    guest_return(4);
}

/* 0x00132F60: the same, or have it arrive there within the next step. */
static void entity_body_move_to(uint32_t body_va, uint32_t place, bool at_once, uint32_t vector_va)
{
    static const uint32_t k_standstill = STANDSTILL_VA;
    const PlacedKindBody *body = GUEST(const PlacedKindBody, body_va);
    const uint32_t position = body_va + (uint32_t)offsetof(PlacedBody, position);
    body_note_position(body_va, position, place, vector_va);
    if (!placed_body_moves(body))
        return;
    if (at_once) {
        entity_put_at(body->body.entity, position, vector_va);
        guest_thiscall(ENTITY_WAKE_AND_GO_VA, body->body.entity, 1, &k_standstill);
    } else {
        body_move_in_a_step(body_va, position);
    }
}

/* thiscall (three floats *, a dword whose low byte counts); ret 8; no caller reads a result */
void contact_glue_entity_body_move_to(void)
{
    const uint32_t entry = g_esp, frame = placing_frame(entry, PLACING_FRAME_ONE), place = guest_arg(0);
    const bool at_once = (guest_arg(1) & 0xFFu) != 0;
    g_esp = frame;
    entity_body_move_to(g_ecx, place, at_once, frame + (uint32_t)offsetof(PlacingFrame, vector));
    g_esp = entry;
    guest_return(8);
}

/* 0x00133100 (slot +0x2C of the entity classes): turn the body.
 * 0x00133180: the same, or by a spin that takes 0.03 seconds. */
static void entity_body_turn_to(uint32_t body_va, uint32_t turn, bool at_once, uint32_t vector_va)
{
    static const uint32_t k_seconds = 0x3CF5C28Fu;          /* 0.03f */
    const PlacedKindBody *body = GUEST(const PlacedKindBody, body_va);
    const uint32_t orientation = body_va + (uint32_t)offsetof(PlacedBody, orientation);
    body_note_orientation(orientation, turn);
    if (!placed_body_moves(body))
        return;
    if (at_once)
        entity_turn_to(body->body.entity, orientation, vector_va);
    else
        guest_thiscall(BODY_TURN_TOWARDS_VA, body_va, 2, (const uint32_t[]){ orientation, k_seconds });
}

/* thiscall (four floats *); ret 4; the slot has no result */
void contact_glue_entity_body_set_orientation(void)
{
    const uint32_t entry = g_esp, frame = placing_frame(entry, PLACING_FRAME_ONE), turn = guest_arg(0);
    g_esp = frame;
    entity_body_turn_to(g_ecx, turn, true, frame + (uint32_t)offsetof(PlacingFrame, vector));
    g_esp = entry;
    guest_return(4);
}

/* thiscall (four floats *, a dword whose low byte counts); ret 8; no caller reads a result */
void contact_glue_entity_body_turn_to(void)
{
    const uint32_t entry = g_esp, frame = placing_frame(entry, PLACING_FRAME_ONE), turn = guest_arg(0);
    const bool at_once = (guest_arg(1) & 0xFFu) != 0;
    g_esp = frame;
    entity_body_turn_to(g_ecx, turn, at_once, frame + (uint32_t)offsetof(PlacingFrame, vector));
    g_esp = entry;
    guest_return(8);
}

/* 0x00128F50 (slot +0x4C of the phantom classes): put the phantom into the world or take it out. One that
 * goes in is then put where the body was last. */
#define PHYSICS_WORLD_GET_VA    0x00132020u      /* () -> the world */
#define WORLD_ADD_PHANTOM_VA    0x000BD700u      /* thiscall (phantom) */
#define WORLD_REMOVE_PHANTOM_VA 0x000BD830u      /* thiscall (phantom) */

/* the phantom is on the stack already when the original asks for the world */
static void world_phantom_call(uint32_t method, uint32_t phantom)
{
    guest_thiscall(method, guest_thiscall(PHYSICS_WORLD_GET_VA, 0, 0, NULL), 1, &phantom);
}

static void phantom_body_set_in_world(uint32_t body_va, bool in_world)
{
    const uint32_t position = body_va + (uint32_t)offsetof(PhantomBody, position);
    const uint32_t orientation = body_va + (uint32_t)offsetof(PhantomBody, orientation);
    const uint32_t phantom = GUEST(const PhantomBody, body_va)->phantom;
    const bool is_in = GUEST(const SimulatedThing, phantom)->world != 0;
    if (in_world && !is_in) {
        world_phantom_call(WORLD_ADD_PHANTOM_VA, phantom);
        guest_thiscall(game_body_vtable(body_va)->set_position, body_va, 1, &position);
        guest_thiscall(GUEST(const BodyTurnVtable, GUEST_U32(body_va))->set_orientation, body_va, 1, &orientation);
    } else if (!in_world && is_in) {
        world_phantom_call(WORLD_REMOVE_PHANTOM_VA, phantom);
    }
}

/* thiscall (a dword whose low byte counts, one not used); ret 8; the slot has no result */
void contact_glue_phantom_body_set_in_world(void)
{
    const uint32_t entry = g_esp;
    const bool in_world = (guest_arg(0) & 0xFFu) != 0;
    g_esp = entry - 4u;
    phantom_body_set_in_world(g_ecx, in_world);
    g_esp = entry;
    guest_return(8);
}

/* 0x0012A970, 0x0012A9A0: make the entity of a phantom class from the shape the class gives; the classes it
 * hits are a mask, or a string of their letters. */
#define BODY_MAKE_WITH_SHAPE_VA 0x0012A7E0u      /* thiscall (shape, layer, classes hit, kept) */
typedef struct { uint8_t unknown_0x00[0x90]; uint32_t shape; } BodyShapeVtable;        /* +0x90  () -> shape */
_Static_assert(offsetof(BodyShapeVtable, shape) == 0x90, "BodyShapeVtable layout");

static uint32_t body_shape(uint32_t body_va)
{
    return guest_thiscall(GUEST(const BodyShapeVtable, GUEST_U32(body_va))->shape, body_va, 0, NULL);
}

static void body_make_from_shape(uint32_t body_va, uint32_t layer, uint32_t classes, uint32_t kept)
{
    const uint32_t args[4] = { body_shape(body_va), layer, classes, kept };
    guest_thiscall(BODY_MAKE_WITH_SHAPE_VA, body_va, 4, args);
}

static void body_make_from_shape_with_classes(uint32_t body_va, uint32_t layer, uint32_t classes, uint32_t kept)
{
    uint32_t args[4] = { body_shape(body_va), layer, 0, kept };
    args[2] = guest_thiscall(CLASSES_HIT_VA, guest_thiscall(LAYER_TABLE_GET_VA, 0, 0, NULL), 1, &classes);
    guest_thiscall(BODY_MAKE_WITH_SHAPE_VA, body_va, 4, args);
}

/* thiscall, three arguments; ret 0xC; no caller reads a result */
void contact_glue_body_make_from_shape(void)
{
    const uint32_t entry = g_esp, layer = guest_arg(0), classes = guest_arg(1), kept = guest_arg(2);
    g_esp = entry - 4u;
    body_make_from_shape(g_ecx, layer, classes, kept);
    g_esp = entry;
    guest_return(0x0C);
}

void contact_glue_body_make_from_shape_with_classes(void)
{
    const uint32_t entry = g_esp, layer = guest_arg(0), classes = guest_arg(1), kept = guest_arg(2);
    g_esp = entry - 8u;
    body_make_from_shape_with_classes(g_ecx, layer, classes, kept);
    g_esp = entry;
    guest_return(0x0C);
}

/* ------------------------------------------------ a moving thing's phantom: made and given back */

/* 0x00124460: give a swept mover the phantom of the box from where it is to where it goes, and put it into
 * the world. */
#define PHANTOM_DESCRIPTION_INIT_VA 0x000C0820u  /* thiscall () -> itself */
#define BOX_PHANTOM_CONSTRUCT_VA    0x000C0660u  /* thiscall (description) -> itself */
enum { BOX_PHANTOM_BYTES = 0x90, PHANTOM_KIND = 0x2C, DESCRIBED_ELEMENT_BYTES = 8, PHANTOM_VALUE_OWNER = 4, PHANTOM_VALUE_LAST = 3 };
typedef struct {
    uint32_t  filter;            /* +0x00  the collision filter word */
    uint8_t   unknown_0x04[8];
    PoseArray list;              /* +0x0C  8 bytes each */
    uint8_t   unknown_0x18[8];
    PhantomBounds bounds;        /* +0x20 */
} PhantomDescription;
_Static_assert(offsetof(PhantomDescription, list) == 0x0C, "PhantomDescription layout");
_Static_assert(offsetof(PhantomDescription, bounds) == 0x20, "PhantomDescription layout");
typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t simulated;          /* +0x04  the phantom again */
    uint8_t  unknown_0x08[0x5C];
    uint32_t filter;             /* +0x64 */
    uint8_t  unknown_0x68[8];
    uint32_t collector_vtable;   /* +0x70 */
    uint8_t  unknown_0x74[0x4C];
    uint8_t  in_contact_list;    /* +0xC0 */
} SweptMoverParts;
_Static_assert(offsetof(SweptMoverParts, filter) == 0x64, "SweptMoverParts layout");
_Static_assert(offsetof(SweptMoverParts, collector_vtable) == 0x70, "SweptMoverParts layout");
_Static_assert(offsetof(SweptMoverParts, in_contact_list) == 0xC0, "SweptMoverParts layout");

static void swept_mover_note(uint32_t mover_va, uint32_t value, uint32_t key)
{
    const uint32_t args[2] = { value, key };
    guest_thiscall(game_body_vtable(mover_va)->set_attribute, mover_va, 2, args);
}

static void swept_mover_make_phantom(uint32_t mover_va, uint32_t layer, uint32_t classes, uint32_t description_va)
{
    SweptMover *mover = GUEST(SweptMover, mover_va);
    SweptMoverParts *parts = GUEST(SweptMoverParts, mover_va);
    PhantomDescription *description = GUEST(PhantomDescription, description_va);
    const uint32_t filter[3] = { layer, classes, 0 };
    guest_thiscall(PHANTOM_DESCRIPTION_INIT_VA, description_va, 0, NULL);
    for (int i = 0; i < 4; i++) {
        const float from = mover->from.lane[i], to = mover->to.lane[i];
        description->bounds.low.lane[i] = to < from ? to : from;
        description->bounds.high.lane[i] = to > from ? to : from;
    }
    parts->filter = guest_thiscall(FILTER_PACK_VA, guest_thiscall(LAYER_TABLE_GET_VA, 0, 0, NULL), 3, filter);
    description->filter = parts->filter;
    const uint32_t block = engine_object_take(BOX_PHANTOM_BYTES, PHANTOM_KIND);
    mover->phantom = guest_thiscall(BOX_PHANTOM_CONSTRUCT_VA, block, 1, &description_va);
    parts->simulated = mover->phantom;
    swept_mover_note(mover_va, mover_va, PHANTOM_VALUE_OWNER);
    swept_mover_note(mover_va, 0, PHANTOM_VALUE_LAST);
    world_phantom_call(WORLD_ADD_PHANTOM_VA, mover->phantom);
    if (!(description->list.capacity & POSE_ARRAY_NOT_OWN))
        engine_memory_release(description->list.data, description->list.capacity * DESCRIBED_ELEMENT_BYTES, POSE_MEMORY_KIND);
}

/* thiscall, two arguments; ret 8; no caller reads a result. The 16-byte aligned frame is 0x4C bytes and a
 * saved register; the description is 0x10 bytes into it. */
void contact_glue_swept_mover_make_phantom(void)
{
    const uint32_t entry = g_esp, frame = placing_frame(entry, 0x50u);
    const uint32_t layer = guest_arg(0), classes = guest_arg(1);
    g_esp = frame;
    swept_mover_make_phantom(g_ecx, layer, classes, frame + 0x10u);
    g_esp = entry;
    guest_return(8);
}

/* 0x00123DC0: destroy a swept mover: out of the list of contacts, its phantom out of the world, the values
 * noted on the phantom taken back, its reference given up. `out_va`: room for the values. */
#define SWEPT_MOVER_VTABLE      0x00237140u
#define SWEPT_COLLECTOR_VTABLE  0x00237090u
#define CONTACT_LIST_FORGET_VA  0x00134400u      /* thiscall (mover) */

static void swept_mover_destroy(uint32_t mover_va, uint32_t out_va)
{
    static const uint32_t k_keys[4] = { 1, 4, 2, 3 };
    SweptMover *mover = GUEST(SweptMover, mover_va);
    SweptMoverParts *parts = GUEST(SweptMoverParts, mover_va);
    parts->vtable = SWEPT_MOVER_VTABLE;
    if (parts->in_contact_list == 1) {
        guest_thiscall(CONTACT_LIST_FORGET_VA, GUEST_U32(CONTACT_LIST_VA), 1, &mover_va);
        parts->in_contact_list = 0;
    }
    world_phantom_call(WORLD_REMOVE_PHANTOM_VA, mover->phantom);
    for (int i = 0; i < 4; i++)
        entity_value_drop(mover->phantom, k_keys[i], out_va);
    if (mover->phantom)
        simulation_object_release(mover->phantom);
    mover->phantom = 0;
    parts->collector_vtable = SWEPT_COLLECTOR_VTABLE;
    parts->vtable = GAME_BODY_BASE_VTABLE;
}

/* thiscall; plain ret; a local and two saved registers; no caller reads a result */
void contact_glue_swept_mover_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x0Cu;
    swept_mover_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* ------------------------------------------------ a ragdoll as a whole: placed, stopped, made */

static void ragdoll_limbs_tell(const RagdollBodies *bodies, uint32_t method, uint32_t vector)
{
    for (uint32_t limb = bodies->limbs; limb != ragdoll_limbs_end(bodies); limb += (uint32_t)sizeof(uint32_t))
        guest_thiscall(method, GUEST_U32(limb), 1, &vector);
}

/* 0x001266A0, 0x00126720 (slots +0x48, +0x50 of 0x00237368 and 0x00237C18): note where the owner is, also as
 * the place it is to be put back to, and bring the limbs to rest. */
static void ragdoll_set_position(uint32_t ragdoll_va, const uint32_t *position, bool stop)
{
    Ragdoll *ragdoll = GUEST(Ragdoll, ragdoll_va);
    memcpy(ragdoll->saved_position, position, sizeof ragdoll->saved_position);
    memcpy(ragdoll->position, position, sizeof ragdoll->position);
    if (stop)
        ragdoll_limbs_tell(GUEST(const RagdollBodies, ragdoll_va), LIMB_SET_VELOCITY_VA, RAGDOLL_ORIGIN_VA);
}

static void ragdoll_set_orientation(uint32_t ragdoll_va, const uint32_t *orientation, bool stop)
{
    Ragdoll *ragdoll = GUEST(Ragdoll, ragdoll_va);
    memcpy(ragdoll->saved_orientation, orientation, sizeof ragdoll->saved_orientation);
    memcpy(ragdoll->orientation, orientation, sizeof ragdoll->orientation);
    if (stop)
        ragdoll_limbs_tell(GUEST(const RagdollBodies, ragdoll_va), LIMB_SET_SPIN_VA, RAGDOLL_ORIGIN_VA);
}

/* thiscall (floats *, a dword whose low byte counts); ret 8; the slots have no result; one saved register, two
 * while the limbs are told */
void ragdoll_glue_set_position(void)
{
    const uint32_t entry = g_esp, position = guest_arg(0);
    const bool stop = (guest_arg(1) & 0xFFu) != 0;
    g_esp = entry - 8u;
    ragdoll_set_position(g_ecx, GUEST(const uint32_t, position), stop);
    g_esp = entry;
    guest_return(8);
}

void ragdoll_glue_set_orientation(void)
{
    const uint32_t entry = g_esp, orientation = guest_arg(0);
    const bool stop = (guest_arg(1) & 0xFFu) != 0;
    g_esp = entry - 8u;
    ragdoll_set_orientation(g_ecx, GUEST(const uint32_t, orientation), stop);
    g_esp = entry;
    guest_return(8);
}

/* 0x0012EE90, 0x0012EF10 (the same slots of 0x00237880): one that is a single body puts or turns that. */
static void plain_ragdoll_set_position(uint32_t ragdoll_va, uint32_t position, bool stop)
{
    const RagdollBodies *bodies = GUEST(const RagdollBodies, ragdoll_va);
    if (bodies->whole) {
        guest_thiscall(game_body_vtable(bodies->whole)->set_position, bodies->whole, 1, &position);
        return;
    }
    memcpy(GUEST(Ragdoll, ragdoll_va)->position, GUEST(const uint32_t, position), 3 * sizeof(uint32_t));
    if (stop)
        ragdoll_limbs_tell(bodies, LIMB_SET_VELOCITY_VA, RAGDOLL_ORIGIN_VA);
}

static void plain_ragdoll_set_orientation(uint32_t ragdoll_va, uint32_t orientation, bool stop)
{
    const RagdollBodies *bodies = GUEST(const RagdollBodies, ragdoll_va);
    if (bodies->whole) {
        guest_thiscall(GUEST(const BodyTurnVtable, GUEST_U32(bodies->whole))->set_orientation, bodies->whole, 1, &orientation);
        return;
    }
    memcpy(GUEST(Ragdoll, ragdoll_va)->orientation, GUEST(const uint32_t, orientation), 4 * sizeof(uint32_t));
    if (stop)
        ragdoll_limbs_tell(bodies, LIMB_SET_SPIN_VA, RAGDOLL_ORIGIN_VA);
}

/* as the two above */
void ragdoll_glue_plain_set_position(void)
{
    const uint32_t entry = g_esp, position = guest_arg(0);
    const bool stop = (guest_arg(1) & 0xFFu) != 0;
    g_esp = entry - 8u;
    plain_ragdoll_set_position(g_ecx, position, stop);
    g_esp = entry;
    guest_return(8);
}

void ragdoll_glue_plain_set_orientation(void)
{
    const uint32_t entry = g_esp, orientation = guest_arg(0);
    const bool stop = (guest_arg(1) & 0xFFu) != 0;
    g_esp = entry - 8u;
    plain_ragdoll_set_orientation(g_ecx, orientation, stop);
    g_esp = entry;
    guest_return(8);
}

/* 0x0012F7D0, 0x0012F890 (slots +0x90, +0x98 of the ragdolls): a velocity, a spin for the one body or for
 * every limb. */
static void ragdoll_tell_vector(const RagdollBodies *bodies, uint32_t method, uint32_t vector)
{
    if (bodies->whole)
        guest_thiscall(method, bodies->whole, 1, &vector);
    else
        ragdoll_limbs_tell(bodies, method, vector);
}

/* thiscall (three floats *); ret 4; the slots have no result; a tail jump for the one body, else up to three
 * saved registers */
void ragdoll_glue_set_velocity(void)
{
    const uint32_t entry = g_esp, velocity = guest_arg(0);
    g_esp = entry - 0x0Cu;
    ragdoll_tell_vector(GUEST(const RagdollBodies, g_ecx), LIMB_SET_VELOCITY_VA, velocity);
    g_esp = entry;
    guest_return(4);
}

void ragdoll_glue_set_spin(void)
{
    const uint32_t entry = g_esp, spin = guest_arg(0);
    g_esp = entry - 0x0Cu;
    ragdoll_tell_vector(GUEST(const RagdollBodies, g_ecx), LIMB_SET_SPIN_VA, spin);
    g_esp = entry;
    guest_return(4);
}

/* 0x00125C10: a character needs its ragdoll no longer: the keeper takes back the kind that its state says it
 * has. The state is asked again when it is not one of the first two. */
#define KEEPER_TAKE_BACK_VA         0x001258C0u  /* thiscall (character) */
#define KEEPER_TAKE_BACK_GENERIC_VA 0x00125950u  /* thiscall (character, the plainer model) */
enum { STATE_RAGDOLL = 6, STATE_RAGDOLL_TOO = 8, STATE_GENERIC_RAGDOLL = 9 };
typedef struct { uint8_t unknown_0x00[0xC0]; uint32_t states; } StatefulCharacter;     /* +0xC0  that part's vtable */
_Static_assert(offsetof(StatefulCharacter, states) == 0xC0, "StatefulCharacter layout");
typedef struct { uint8_t unknown_0x00[8]; uint32_t current; } CharacterStatesVtable;   /* +0x08  () -> CharacterState * */
_Static_assert(offsetof(CharacterStatesVtable, current) == 8, "CharacterStatesVtable layout");
typedef struct { uint32_t unknown_0x00, kind; } CharacterState;

static uint32_t character_state_kind(uint32_t character)
{
    const uint32_t states = character + (uint32_t)offsetof(StatefulCharacter, states);
    const uint32_t state = guest_thiscall(GUEST(const CharacterStatesVtable, GUEST_U32(states))->current, states, 0, NULL);
    return GUEST(const CharacterState, state)->kind;
}

static void ragdoll_keeper_take_back(uint32_t keeper, uint32_t character)
{
    const uint32_t kind = character_state_kind(character);
    if (kind == STATE_RAGDOLL || kind == STATE_RAGDOLL_TOO)
        guest_thiscall(KEEPER_TAKE_BACK_VA, keeper, 1, &character);
    else if (character_state_kind(character) == STATE_GENERIC_RAGDOLL)
        guest_thiscall(KEEPER_TAKE_BACK_GENERIC_VA, keeper, 2, (const uint32_t[]){ character, 1 });
}

/* thiscall (character); ret 4; three saved registers; no caller reads a result */
void ragdoll_glue_keeper_take_back(void)
{
    const uint32_t entry = g_esp, character = guest_arg(0);
    g_esp = entry - 0x0Cu;
    ragdoll_keeper_take_back(g_ecx, character);
    g_esp = entry;
    guest_return(4);
}

/* A new ragdoll's parts that `Ragdoll` leaves out: what the constructor clears. */
typedef struct {
    uint32_t    vtable;
    uint8_t     unknown_0x04[0x10];
    uint32_t    listener_vtable; /* +0x14 */
    uint32_t    entities;        /* +0x18  addresses */
    int32_t     entity_count;    /* +0x1C */
    uint8_t     unknown_0x20[0x34];
    uint32_t    name;            /* +0x54  the first word of what the owner is drawn from */
    uint8_t     unknown_0x58[0x48];
    uint32_t    part_vtable[2];  /* +0xA0  the first hears of contacts (0x00126C10) */
    uint32_t    motor;           /* +0xA8 */
    BoneParents limb_parents;    /* +0xAC  for each limb the limb it hangs on */
    BoneParents bone_parents;    /* +0xC0 */
    PoseMapper  mapper;          /* +0xD4 */
    BonePose    pose;            /* +0xF4 */
    uint8_t     flag_0x10C;
    uint8_t     unknown_0x10D[3];
    uint32_t    owner;           /* +0x110 */
    uint32_t    skeleton;        /* +0x114 */
    uint32_t    unknown_0x118;
    uint32_t    limb_count;      /* +0x11C */
    uint32_t    bone_count;      /* +0x120 */
    PoseArray   unknown_0x124, unknown_0x130, unknown_0x13C, corrections;              /* the last at +0x148 */
    uint8_t     moves_bones;     /* +0x154 */
    uint8_t     has_root;        /* +0x155 */
    uint8_t     unknown_0x156[6];
    uint32_t    unknown_0x15C;
    uint32_t    saved_position[3];      /* +0x160 */
    uint32_t    saved_orientation[4];   /* +0x16C */
} RagdollParts;
_Static_assert(offsetof(RagdollParts, name) == 0x54, "RagdollParts layout");
_Static_assert(offsetof(RagdollParts, part_vtable) == 0xA0, "RagdollParts layout");
_Static_assert(offsetof(RagdollParts, limb_parents) == 0xAC, "RagdollParts layout");
_Static_assert(offsetof(RagdollParts, mapper) == 0xD4, "RagdollParts layout");
_Static_assert(offsetof(RagdollParts, pose) == 0xF4, "RagdollParts layout");
_Static_assert(offsetof(RagdollParts, flag_0x10C) == 0x10C, "RagdollParts layout");
_Static_assert(offsetof(RagdollParts, unknown_0x124) == 0x124, "RagdollParts layout");
_Static_assert(offsetof(RagdollParts, corrections) == 0x148, "RagdollParts layout");
_Static_assert(offsetof(RagdollParts, unknown_0x15C) == 0x15C, "RagdollParts layout");
_Static_assert(offsetof(RagdollParts, saved_orientation) == 0x16C, "RagdollParts layout");
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t drawn; } DrawnOwner;             /* +0x28  DrawnModel * */
_Static_assert(offsetof(DrawnOwner, drawn) == 0x28, "DrawnOwner layout");
typedef struct { uint32_t name; uint8_t unknown_0x04[0x24]; uint32_t skeleton; } DrawnModel;               /* +0x28 */
_Static_assert(offsetof(DrawnModel, skeleton) == 0x28, "DrawnModel layout");
typedef struct { uint8_t unknown_0x00[0x48]; uint16_t bone_count; } CountedSkeleton;   /* +0x48 */
_Static_assert(offsetof(CountedSkeleton, bone_count) == 0x48, "CountedSkeleton layout");

static const DrawnModel *owner_model(uint32_t owner) { return GUEST(const DrawnModel, GUEST(const DrawnOwner, owner)->drawn); }

/* 0x001287A0: hand a ragdoll to an owner, and match its limbs with that one's bones. */
#define RAGDOLL_MATCH_BONES_VA 0x00128040u       /* thiscall () */

static void ragdoll_set_owner(uint32_t ragdoll_va, uint32_t owner)
{
    RagdollParts *ragdoll = GUEST(RagdollParts, ragdoll_va);
    ragdoll->name = owner_model(owner)->name;
    ragdoll->skeleton = owner_model(owner)->skeleton;
    ragdoll->bone_count = GUEST(const CountedSkeleton, ragdoll->skeleton)->bone_count;
    ragdoll->owner = owner;
    guest_thiscall(RAGDOLL_MATCH_BONES_VA, ragdoll_va, 0, NULL);
}

/* thiscall (owner); ret 4; no caller reads what the last call leaves in eax */
void ragdoll_glue_set_owner(void)
{
    const uint32_t owner = guest_arg(0);
    ragdoll_set_owner(g_ecx, owner);
    guest_return(4);
}

/* 0x00127260: construct a ragdoll for an owner (class 0x00237368) over the plain one: no bones matched yet. */
#define RAGDOLL_VTABLE            0x00237368u
#define RAGDOLL_LISTENER_VTABLE   0x00237878u
#define RAGDOLL_PART_VTABLE       0x00237358u
#define RAGDOLL_PART_2_VTABLE     0x00237348u
#define POSE_MAPPER_VTABLE_VA     0x0023733Cu
#define BONE_POSE_VTABLE_VA       0x00237338u
#define PLAIN_RAGDOLL_CONSTRUCT_VA 0x00130650u   /* thiscall, ten arguments */
/* what a ragdoll is made of; which kind of thing the extras are is not known */
typedef struct { uint32_t limb_count, entities, constraint_count, constraints, extra_count, extras, first, kind; } RagdollMakings;
_Static_assert(sizeof(RagdollMakings) == 0x20, "RagdollMakings layout");

/* `name_count` names at `names`: the first becomes the ragdoll's */
static uint32_t plain_ragdoll_construct(uint32_t ragdoll_va, uint32_t name_count, uint32_t names, const RagdollMakings *makings)
{
    uint32_t args[10] = { name_count, names };
    memcpy(&args[2], makings, sizeof *makings);
    return guest_thiscall(PLAIN_RAGDOLL_CONSTRUCT_VA, ragdoll_va, 10, args);
}

static void pose_array_clear(PoseArray *array) { *array = (PoseArray){ 0, 0, POSE_ARRAY_NOT_OWN }; }

/* an array that owns its block, of no bytes */
static void pose_array_take_none(PoseArray *array) { *array = (PoseArray){ engine_memory_take(0, POSE_MEMORY_KIND), 0, 0 }; }

static void bone_parents_clear(BoneParents *list)
{
    list->unknown_0x06 = 1;
    list->vtable = BONE_PARENTS_VTABLE;
    pose_array_clear(&list->parents);
}

static void ragdoll_construct(uint32_t ragdoll_va, uint32_t owner, const RagdollMakings *makings)
{
    RagdollParts *ragdoll = GUEST(RagdollParts, ragdoll_va);
    plain_ragdoll_construct(ragdoll_va, 0, 0, makings);
    ragdoll->vtable = RAGDOLL_VTABLE;
    ragdoll->listener_vtable = RAGDOLL_LISTENER_VTABLE;
    ragdoll->part_vtable[0] = RAGDOLL_PART_VTABLE;
    ragdoll->part_vtable[1] = RAGDOLL_PART_2_VTABLE;
    ragdoll->motor = 0;
    bone_parents_clear(&ragdoll->limb_parents);
    bone_parents_clear(&ragdoll->bone_parents);
    ragdoll->mapper.vtable = POSE_MAPPER_VTABLE_VA;
    pose_array_clear(&ragdoll->mapper.bones);
    pose_array_clear(&ragdoll->mapper.left_out);
    ragdoll->pose.unknown_0x06 = 1;
    ragdoll->pose.vtable = BONE_POSE_VTABLE_VA;
    ragdoll->pose.skeleton = 0;
    pose_array_clear(&ragdoll->pose.transforms);
    ragdoll->flag_0x10C = 1;
    ragdoll->owner = owner;
    ragdoll->skeleton = owner_model(owner)->skeleton;
    ragdoll->unknown_0x118 = 0;
    pose_array_take_none(&ragdoll->unknown_0x124);
    pose_array_clear(&ragdoll->unknown_0x130);
    pose_array_take_none(&ragdoll->unknown_0x13C);
    pose_array_take_none(&ragdoll->corrections);
    ragdoll->moves_bones = 0;
    ragdoll->has_root = 0;
    ragdoll->unknown_0x15C = 0;
    memcpy(ragdoll->saved_position, GUEST(const uint32_t, RAGDOLL_ORIGIN_VA), sizeof ragdoll->saved_position);
    memcpy(ragdoll->saved_orientation, GUEST(const uint32_t, RAGDOLL_NO_TURN_VA), sizeof ragdoll->saved_orientation);
    ragdoll->name = owner_model(owner)->name;
    ragdoll->limb_count = makings->limb_count;
    ragdoll->bone_count = GUEST(const CountedSkeleton, ragdoll->skeleton)->bone_count;
}

/* thiscall (owner, eight words); ret 0x24; eax = the ragdoll; four saved registers */
void ragdoll_glue_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, owner = guest_arg(0);
    const RagdollMakings makings = { guest_arg(1), guest_arg(2), guest_arg(3), guest_arg(4),
                                     guest_arg(5), guest_arg(6), guest_arg(7), guest_arg(8) };
    g_esp = entry - 0x10u;
    ragdoll_construct(self, owner, &makings);
    g_esp = entry;
    g_eax = self;
    guest_return(0x24);
}

/* ------------------------------------------------ ragdolls out of the game's data
 *
 * A ragdoll's file holds its bodies, its constraints and more; reading it (0x0012D960) makes them all. */
#define RESOURCES_GET_VA       0x000DAAF0u       /* () -> the resources */
#define PHYSICS_WORLD_CHILD_VA 0x00132030u       /* () -> what the file is read into */
#define RAGDOLL_FILE_READ_VA   0x0012D960u       /* registers: data, size; (nine words); takes them off */
#define RAGDOLL_FILE_KIND      0x3D9D5BCEu       /* a CRC */
#define MACHINE_FILE_KIND      0x6FDA925Du       /* "machine" */
enum { PLAIN_RAGDOLL_BYTES = 0xA0, RAGDOLL_KIND_NAMED = 5 };
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t find; } ResourcesVtable;         /* +0x10  (kind, name) */
_Static_assert(offsetof(ResourcesVtable, find) == 0x10, "ResourcesVtable layout");
typedef struct { uint32_t data, size, entity_count, constraint_count, extra_count; } RagdollFile;

static uint32_t ragdoll_file_find(uint32_t name)
{
    static const uint32_t k_kinds[2] = { RAGDOLL_FILE_KIND, MACHINE_FILE_KIND };
    for (int i = 0; i < 2; i++) {
        const uint32_t resources = guest_thiscall(RESOURCES_GET_VA, 0, 0, NULL), args[2] = { k_kinds[i], name };
        const uint32_t file = guest_thiscall(GUEST(const ResourcesVtable, GUEST_U32(resources))->find, resources, 2, args);
        if (file)
            return file;
    }
    return 0;
}

/* where the reader puts what it made: addresses of words */
typedef struct { uint32_t first, entities, entity_count, constraints, constraint_count, extras, extra_count; } RagdollReadPlaces;

static void ragdoll_file_read(const RagdollFile *file, const RagdollReadPlaces *to)
{
    uint32_t args[9] = { 0 };
    memcpy(&args[1], to, sizeof *to);
    args[0] = guest_thiscall(PHYSICS_WORLD_CHILD_VA, 0, 0, NULL);
    guest_call(RAGDOLL_FILE_READ_VA, file->data, file->size, 9, args);
}

/* 0x00130D80: make a plain ragdoll from a file, with a list of names. */
typedef struct {
    uint8_t  saved[0x10];        /* four registers */
    uint32_t first;              /* +0x10 */
    uint32_t extras, extra_count;            /* +0x14 */
    uint32_t constraints, constraint_count;  /* +0x1C */
    uint32_t entities;           /* +0x24 */
    uint32_t return_address;
    uint32_t entity_count;       /* +0x2C  the argument's slot */
} RagdollReadFrame;
_Static_assert(offsetof(RagdollReadFrame, constraints) == 0x1C, "RagdollReadFrame layout");
_Static_assert(offsetof(RagdollReadFrame, entity_count) == 0x2C, "RagdollReadFrame layout");
typedef struct { uint8_t unknown_0x00[0x94]; uint32_t class_name; } NamedRagdoll;      /* +0x94 */
_Static_assert(offsetof(NamedRagdoll, class_name) == 0x94, "NamedRagdoll layout");

/* Without memory the name is still written, to the address 0x94 (kept). */
static uint32_t ragdoll_from_file(uint32_t name_count, uint32_t names, uint32_t name, uint32_t frame_va)
{
    static const uint32_t k_bytes = PLAIN_RAGDOLL_BYTES;
    RagdollReadFrame *read = GUEST(RagdollReadFrame, frame_va);
    const uint32_t file_va = ragdoll_file_find(name);
    if (!file_va)
        return 0;
    const RagdollFile *file = GUEST(const RagdollFile, file_va);
    read->constraint_count = file->constraint_count;
    read->entity_count = file->entity_count;
    read->first = read->entities = read->constraints = read->extras = 0;
    read->extra_count = file->extra_count;
    const RagdollReadPlaces places = {
        frame_va + (uint32_t)offsetof(RagdollReadFrame, first),       frame_va + (uint32_t)offsetof(RagdollReadFrame, entities),
        frame_va + (uint32_t)offsetof(RagdollReadFrame, entity_count), frame_va + (uint32_t)offsetof(RagdollReadFrame, constraints),
        frame_va + (uint32_t)offsetof(RagdollReadFrame, constraint_count), frame_va + (uint32_t)offsetof(RagdollReadFrame, extras),
        frame_va + (uint32_t)offsetof(RagdollReadFrame, extra_count) };
    ragdoll_file_read(file, &places);
    if (!read->entity_count)
        return 0;
    uint32_t ragdoll = guest_call(HEAP_ALLOC_16_VA, 0, 0, 1, &k_bytes);
    if (ragdoll) {
        const RagdollMakings makings = { read->entity_count, read->entities, read->constraint_count, read->constraints,
                                         read->extra_count, read->extras, read->first, RAGDOLL_KIND_NAMED };
        ragdoll = plain_ragdoll_construct(ragdoll, name_count, names, &makings);
    }
    GUEST(NamedRagdoll, ragdoll)->class_name = name;
    return ragdoll;
}

/* registers: how many names in ecx, the names in edx; (name of the file); ret 4; eax = the ragdoll or 0 */
void ragdoll_glue_from_file(void)
{
    const uint32_t entry = g_esp, frame = entry + 4u - (uint32_t)offsetof(RagdollReadFrame, entity_count);
    const uint32_t name_count = g_ecx, names = g_edx, name = guest_arg(0);
    g_esp = frame;
    const uint32_t ragdoll = ragdoll_from_file(name_count, names, name, frame);
    g_esp = entry;
    g_eax = ragdoll;
    guest_return(4);
}

/* 0x00135BF0: make the ragdoll that is a single body: of the bodies in the file the one whose attribute says it
 * is the object's model. The others are given up, and of the extras those that body does not list. */
#define LIMB_CONSTRUCT_VA       0x0012C060u      /* thiscall () */
#define LIMB_SET_ENTITY_VA      0x0012CE60u      /* thiscall (entity) */
#define LIMB_ATTRIBUTE_VA       0x0012ADC0u      /* thiscall (key) */
#define LIMB_DESTROY_VA         0x0012C6F0u      /* thiscall () */
#define ONE_BODY_CONSTRUCT_VA   0x00135A90u      /* thiscall (entity, extra count, extras, name, object) -> itself */
enum { LIMB_ATTRIBUTE_MODEL = 5, ONE_BODY_BYTES = 0x38 };
typedef struct {
    uint8_t  saved[0x10];        /* four registers */
    uint32_t entities;           /* +0x10 */
    uint32_t extras;             /* +0x14 */
    int32_t  entity_count;       /* +0x18 */
    int32_t  extra_count;        /* +0x1C */
    uint32_t constraints, constraint_count;  /* +0x20 */
    uint32_t first;              /* +0x28 */
    uint32_t name, object;       /* +0x2C */
    Limb     asked;              /* +0x34  a limb for a moment, to ask an entity through */
} OneBodyReadFrame;
_Static_assert(offsetof(OneBodyReadFrame, constraints) == 0x20, "OneBodyReadFrame layout");
_Static_assert(offsetof(OneBodyReadFrame, asked) == 0x34, "OneBodyReadFrame layout");
_Static_assert(sizeof(OneBodyReadFrame) == 0x80, "OneBodyReadFrame size");
typedef struct { uint32_t unknown_0x00, model; } ModelName;
typedef struct { uint8_t unknown_0x00[0x94]; uint32_t extras; int32_t extra_count; } EntityExtras;         /* +0x94 */
_Static_assert(offsetof(EntityExtras, extras) == 0x94, "EntityExtras layout");

static uint32_t object_model(uint32_t object)
{
    return GUEST(const ModelName, GUEST_U32(GUEST(const DrawnOwner, object)->drawn))->model;
}

/* keep the entity for the object's model as the first; the ones before it leave a 0 in the list */
static void one_body_choose_entity(OneBodyReadFrame *read, uint32_t object, uint32_t asked_va)
{
    static const uint32_t k_key = LIMB_ATTRIBUTE_MODEL;
    if (read->entity_count <= 1)
        return;
    for (int32_t i = 0; i < read->entity_count; i++) {
        guest_thiscall(LIMB_CONSTRUCT_VA, asked_va, 0, NULL);
        guest_thiscall(LIMB_SET_ENTITY_VA, asked_va, 1, &GUEST(const uint32_t, read->entities)[i]);
        const bool found = guest_thiscall(LIMB_ATTRIBUTE_VA, asked_va, 1, &k_key) == object_model(object);
        if (found) {
            GUEST(uint32_t, read->entities)[0] = GUEST(const uint32_t, read->entities)[i];
            for (i++; i < read->entity_count; i++)
                simulation_object_release(GUEST(const uint32_t, read->entities)[i]);
            read->entity_count = 1;
        } else {
            simulation_object_release(GUEST(const uint32_t, read->entities)[i]);
            GUEST(uint32_t, read->entities)[i] = 0;
        }
        guest_thiscall(LIMB_DESTROY_VA, asked_va, 0, NULL);
        if (found)
            return;
    }
}

static bool entity_lists_extra(const EntityExtras *entity, uint32_t extra)
{
    for (int32_t i = 0; i < entity->extra_count; i++)
        if (GUEST(const uint32_t, entity->extras)[i] == extra)
            return true;
    return false;
}

/* delete the extras the entity does not list, then copy its list over them */
static void one_body_choose_extras(OneBodyReadFrame *read)
{
    static const uint32_t k_free_it = 1;
    if (read->extra_count > 0) {
        const EntityExtras *entity = GUEST(const EntityExtras, GUEST_U32(read->entities));
        for (int32_t i = 0; i < read->extra_count; i++) {
            const uint32_t extra = GUEST(const uint32_t, read->extras)[i];
            if (!entity_lists_extra(entity, extra) && extra)
                guest_thiscall(GUEST_U32(GUEST_U32(extra)), extra, 1, &k_free_it);
        }
        read->extra_count = entity->extra_count;
        for (int32_t i = 0; i < read->extra_count; i++)
            GUEST(uint32_t, read->extras)[i] = GUEST(const uint32_t, entity->extras)[i];
    }
    if (read->extra_count == 0) {
        game_free(read->extras);
        read->extras = 0;
    }
}

static uint32_t one_body_from_file(uint32_t name, uint32_t object, uint32_t frame_va)
{
    static const uint32_t k_bytes = ONE_BODY_BYTES;
    OneBodyReadFrame *read = GUEST(OneBodyReadFrame, frame_va);
    const uint32_t file_va = ragdoll_file_find(name);
    uint32_t made = 0;
    if (!file_va)
        return 0;
    const RagdollFile *file = GUEST(const RagdollFile, file_va);
    read->entity_count = (int32_t)file->entity_count;
    read->extra_count = (int32_t)file->extra_count;
    read->first = read->entities = read->constraints = read->constraint_count = read->extras = 0;
    const RagdollReadPlaces places = {
        frame_va + (uint32_t)offsetof(OneBodyReadFrame, first),        frame_va + (uint32_t)offsetof(OneBodyReadFrame, entities),
        frame_va + (uint32_t)offsetof(OneBodyReadFrame, entity_count), frame_va + (uint32_t)offsetof(OneBodyReadFrame, constraints),
        frame_va + (uint32_t)offsetof(OneBodyReadFrame, constraint_count), frame_va + (uint32_t)offsetof(OneBodyReadFrame, extras),
        frame_va + (uint32_t)offsetof(OneBodyReadFrame, extra_count) };
    ragdoll_file_read(file, &places);
    if (read->entity_count > 0) {
        one_body_choose_entity(read, object, frame_va + (uint32_t)offsetof(OneBodyReadFrame, asked));
        one_body_choose_extras(read);
        const uint32_t block = guest_call(HEAP_ALLOC_16_VA, 0, 0, 1, &k_bytes);
        if (block) {
            const uint32_t args[5] = { GUEST_U32(read->entities), (uint32_t)read->extra_count, read->extras, name, object };
            made = guest_thiscall(ONE_BODY_CONSTRUCT_VA, block, 5, args);
        }
    }
    game_free(read->entities);
    game_free(read->constraints);
    return made;
}

/* registers: the file's name in ecx, the object in edx; plain ret; eax = the ragdoll or 0 */
void ragdoll_glue_one_body_from_file(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(OneBodyReadFrame), name = g_ecx, object = g_edx;
    g_esp = frame;
    const uint32_t made = one_body_from_file(name, object, frame);
    g_esp = entry;
    g_eax = made;
    guest_return(0);
}

/* 0x00126C10 (slot 0 of the ragdoll's part at +0xA0): hear of a contact with a triangle. When the contact's
 * normal points out of the triangle's back,
 *     n = rotate(cross(b - a, c - b)) made one long,   normal . n < 0
 * the contact is refused, and the limb is pushed towards the limb it hangs on, with 25 times its mass:
 *     impulse = 25 m * (parent's centre - centre) made one long
 * Lengths are made one with the reciprocal-square-root estimate and a Newton step. */
#define BODY_IMPULSE_VA      0x00126150u         /* thiscall on the entity (four floats *) */
#define BODY_MASS_VA         0x000BA130u         /* thiscall on the entity () -> on the x87 */
#define ROWS_COMBINE_VA      0x000B8C70u         /* thiscall (three rows, vector) */
#define LIMB_PUSH_FACTOR_VA  0x00259350u         /* 25.0f */
enum { SHAPE_KIND_TRIANGLE = 5, LIMB_HAS_NO_PARENT = -1 };
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t side[2];            /* +0x08  NestedSide *: a body of the ragdoll, and what it touches */
    uint8_t  unknown_0x10[4];
    uint32_t point;              /* +0x14  SimulationContactPoint * */
    uint8_t  unknown_0x18[8];
    uint32_t refused;            /* +0x20 */
} ContactOffer;
_Static_assert(offsetof(ContactOffer, point) == 0x14, "ContactOffer layout");
_Static_assert(offsetof(ContactOffer, refused) == 0x20, "ContactOffer layout");
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t kind; } TouchedShapeVtable;         /* +0x14  () -> number */
_Static_assert(offsetof(TouchedShapeVtable, kind) == 0x14, "TouchedShapeVtable layout");
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0x0C]; float corner[3][4]; } TouchedTriangle;       /* +0x10 */
_Static_assert(offsetof(TouchedTriangle, corner) == 0x10, "TouchedTriangle layout");
typedef struct { uint8_t unknown_0x00[0x80]; float turn[3][4]; float centre[4]; } PlacedMotion;
_Static_assert(offsetof(PlacedMotion, centre) == 0xB0, "PlacedMotion layout");
typedef struct {
    uint8_t  saved[0x0C];        /* three registers */
    float    number;             /* +0x0C */
    float    normal[4];          /* +0x10 */
    float    impulse[4];         /* +0x20 */
} ContactOfferFrame;
_Static_assert(offsetof(ContactOfferFrame, normal) == 0x10, "ContactOfferFrame layout");
_Static_assert(sizeof(ContactOfferFrame) == 0x30, "ContactOfferFrame size");

static float lanes_dot3(const float *a, const float *b) { return a[2] * b[2] + (a[1] * b[1] + a[0] * b[0]); }

static void lanes_make_unit(float *out, const float *v)
{
    const float squared = lanes_dot3(v, v), r = sse_rsqrtss(squared);
    const float k = (*GUEST(const float, GAME_FLOAT_HALF_VA) * r) * (*GUEST(const float, RSQRT_THREE_VA) - (squared * r) * r);
    for (int lane = 0; lane < 4; lane++)
        out[lane] = k * v[lane];
}

/* the cross product of two of a triangle's sides; the last lane comes out as 0 */
static void triangle_normal(const TouchedTriangle *triangle, float *out)
{
    static const int k_next[4] = { 1, 2, 0, 3 }, k_after[4] = { 2, 0, 1, 3 };
    float first[4], second[4];
    for (int lane = 0; lane < 4; lane++) {
        first[lane] = triangle->corner[1][lane] - triangle->corner[0][lane];
        second[lane] = triangle->corner[2][lane] - triangle->corner[1][lane];
    }
    for (int lane = 0; lane < 4; lane++)
        out[lane] = first[k_next[lane]] * second[k_after[lane]] - first[k_after[lane]] * second[k_next[lane]];
}

/* the entity of the limb that one of the ragdoll's entities hangs on, 0 for none */
static uint32_t ragdoll_parent_entity(const RagdollParts *ragdoll, uint32_t entity)
{
    const uint32_t *entities = GUEST(const uint32_t, ragdoll->entities);
    for (int32_t i = 0; i < ragdoll->entity_count; i++)
        if (entities[i] == entity) {
            const int16_t parent = GUEST(const int16_t, ragdoll->limb_parents.parents.data)[i];
            return parent == LIMB_HAS_NO_PARENT || !entity ? 0 : entities[parent];
        }
    return 0;
}

static const PlacedMotion *placed_motion(uint32_t entity) { return GUEST(const PlacedMotion, GUEST(const MovingEntity, entity)->motion); }

static void ragdoll_push_limb_inwards(uint32_t entity, uint32_t parent, uint32_t frame_va)
{
    ContactOfferFrame *frame = GUEST(ContactOfferFrame, frame_va);
    const uint32_t impulse = frame_va + (uint32_t)offsetof(ContactOfferFrame, impulse);
    float way[4];
    for (int lane = 0; lane < 4; lane++)
        way[lane] = placed_motion(parent)->centre[lane] - placed_motion(entity)->centre[lane];
    lanes_make_unit(frame->impulse, way);
    guest_thiscall(BODY_MASS_VA, entity, 0, NULL);
    frame->number = (float)x87_mul(guest_pop_st0(), *GUEST(const float, LIMB_PUSH_FACTOR_VA));
    for (int lane = 0; lane < 4; lane++)
        frame->impulse[lane] = frame->number * frame->impulse[lane];
    guest_thiscall(BODY_IMPULSE_VA, entity, 1, &impulse);
}

static void ragdoll_hear_contact(const RagdollParts *ragdoll, uint32_t offer_va, uint32_t frame_va)
{
    ContactOffer *offer = GUEST(ContactOffer, offer_va);
    ContactOfferFrame *frame = GUEST(ContactOfferFrame, frame_va);
    const uint32_t normal = frame_va + (uint32_t)offsetof(ContactOfferFrame, normal);
    const uint32_t shape = GUEST(const NestedSide, offer->side[1])->shape;
    if (guest_thiscall(GUEST(const TouchedShapeVtable, GUEST_U32(shape))->kind, shape, 0, NULL) != SHAPE_KIND_TRIANGLE)
        return;
    const ContactSide *own = GUEST(const ContactSide, outermost_side(offer->side[0]));
    const uint32_t entity = own->kind == CONTACT_SIDE_MOVES ? own->body : 0;
    triangle_normal(GUEST(const TouchedTriangle, GUEST(const NestedSide, offer->side[1])->shape), frame->normal);
    const uint32_t touched = GUEST(const ContactSide, outermost_side(offer->side[1]))->body;
    const uint32_t args[2] = { GUEST(const MovingEntity, touched)->motion + (uint32_t)offsetof(PlacedMotion, turn), normal };
    guest_thiscall(ROWS_COMBINE_VA, normal, 2, args);
    lanes_make_unit(frame->normal, frame->normal);
    float met[4];
    memcpy(met, GUEST(const SimulationContactPoint, offer->point)->normal, sizeof met);
    frame->number = lanes_dot3(met, frame->normal);
    if (!(0.0f > frame->number))
        return;
    offer->refused = 1;
    const uint32_t parent = ragdoll_parent_entity(ragdoll, entity);
    if (parent)
        ragdoll_push_limb_inwards(entity, parent, frame_va);
}

/* thiscall on the part at +0xA0 (offer); ret 4; the slot has no result */
void ragdoll_glue_hear_contact(void)
{
    const uint32_t entry = g_esp, frame = placing_frame(entry, (uint32_t)sizeof(ContactOfferFrame)), offer = guest_arg(0);
    g_esp = frame;
    ragdoll_hear_contact(GUEST(const RagdollParts, g_ecx - (uint32_t)offsetof(RagdollParts, part_vtable)), offer, frame);
    g_esp = entry;
    guest_return(4);
}
