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
