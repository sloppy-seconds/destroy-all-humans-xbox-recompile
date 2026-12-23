/*
 * Contact updates for physical bodies: a record that carries a new pair of 3-float
 * values for a body's sub-object, applied under flags.
 */
#include "readable.h"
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
