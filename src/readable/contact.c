/*
 * Contact updates for physical bodies: a record that carries a new pair of 3-float
 * values for a body's sub-object, applied under flags.
 */
#include "readable.h"
#include "types/camera.h"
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
