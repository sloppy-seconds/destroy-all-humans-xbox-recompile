/*
 * The convex hull the collision query grows around its search simplex.
 *
 * A hull is an array of triangular faces. Each face holds its plane (a normal and a
 * distance), three edges that point back at the vertices and across at the
 * neighbouring face, and a visited marker. The hull's owner holds the face array.
 * (This is the polytope step of a GJK/EPA style penetration query; the owner's other
 * fields are not understood yet.)
 */
#include "readable.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct { float x, y, z, w; } HullVec4;

/* One edge of a face: where it starts and ends, and the same edge in the
 * neighbouring face. */
typedef struct {
    uint32_t start;             /* HullVec4 * */
    uint32_t end_ref;           /* uint32_t * holding a HullVec4 * (one more indirection) */
    uint32_t twin;              /* HullEdge *: this edge as the neighbour has it */
    uint32_t twin_face;         /* HullFace * that owns the twin */
} HullEdge;

#define HULL_FACE_VISITED 3

typedef struct {
    HullVec4 normal;            /* +0x00 */
    float distance;             /* +0x10 */
    HullEdge edge[3];           /* +0x14 */
    uint8_t state;              /* +0x44: HULL_FACE_VISITED once the walk has been here */
    uint8_t unknown_0x45[0x0B];
} HullFace;
_Static_assert(offsetof(HullFace, distance) == 0x10, "HullFace layout");
_Static_assert(offsetof(HullFace, edge) == 0x14, "HullFace layout");
_Static_assert(offsetof(HullFace, state) == 0x44, "HullFace layout");
_Static_assert(sizeof(HullFace) == 0x50, "HullFace layout");

typedef struct {
    uint8_t unknown_0x00[0x1B0];
    uint32_t faces;             /* +0x1B0  HullFace[face_count] */
    int32_t face_count;         /* +0x1B4 */
} HullOwner;
_Static_assert(offsetof(HullOwner, faces) == 0x1B0, "HullOwner layout");
_Static_assert(offsetof(HullOwner, face_count) == 0x1B4, "HullOwner layout");

/* 0x001708C0: the face with the smallest distance (the first of them wins a tie;
 * a NaN never wins). Returns its address, the first face's when there is no
 * other. */
static uint32_t hull_nearest_face(const HullOwner *hull)
{
    uint32_t best = hull->faces;
    float best_distance = GUEST(const HullFace, best)->distance;
    for (int32_t i = 1; i < hull->face_count; i++) {
        uint32_t face = hull->faces + (uint32_t)i * (uint32_t)sizeof(HullFace);
        float d = GUEST(const HullFace, face)->distance;
        if (d < best_distance) {
            best = face;
            best_distance = d;
        }
    }
    return best;
}

void hull_glue_nearest_face(void)
{
    g_eax = hull_nearest_face(GUEST(const HullOwner, g_ecx));
    guest_return(0);
}

/* 0x001721D0: walk across the hull from a face, along edges the face's plane puts
 * the origin outside of, and return the face the walk ends on.
 * All face markers are cleared first (0x00171F20). Then, at each face (marked
 * visited as it is entered), the edges are tried in order, skipping the one the walk
 * came in through. An edge is crossed when
 *   dot(cross(end - start, normal), start) < -0.0001
 * and either the starting face's distance is not positive or the neighbour's
 * distance is at least 0.9 times the starting face's (the starting face's, not
 * the current one's: kept). The walk ends on a face with no edge to cross, or
 * on the first neighbour that was already visited. */
#define HULL_RESET_MARKERS_VA   0x00171F20u
#define HULL_EDGE_OUTSIDE_VA    0x00228EE0u   /* -0.0001f */
#define HULL_DISTANCE_KEEP_VA   0x0022F250u   /* 0.9f */

static float hull_edge_outside_value(const HullFace *face, const HullEdge *edge)
{
    const HullVec4 *a = GUEST(const HullVec4, edge->start);
    const HullVec4 *b = GUEST(const HullVec4, GUEST_U32(edge->end_ref));
    const HullVec4 *n = &face->normal;
    float dx = b->x - a->x, dy = b->y - a->y, dz = b->z - a->z;
    float cx = (dy * n->z - dz * n->y) * a->x;
    float cy = (dz * n->x - dx * n->z) * a->y;
    float cz = (dx * n->y - dy * n->x) * a->z;
    return cz + (cy + cx);
}

static uint32_t hull_walk(uint32_t owner, uint32_t start)
{
    const double outside = *GUEST(const float, HULL_EDGE_OUTSIDE_VA);
    const double keep = *GUEST(const float, HULL_DISTANCE_KEEP_VA);
    const double start_distance = GUEST(const HullFace, start)->distance;
    uint32_t face = start, entered_by = 0;
    bool seen_before = false;

    guest_thiscall(HULL_RESET_MARKERS_VA, owner, 0, NULL);
    while (!seen_before) {
        int e;
        GUEST(HullFace, face)->state = HULL_FACE_VISITED;
        for (e = 0; e < 3; e++) {
            uint32_t edge_va = face + (uint32_t)offsetof(HullFace, edge) + (uint32_t)e * (uint32_t)sizeof(HullEdge);
            const HullEdge *edge = GUEST(const HullEdge, edge_va);
            uint32_t next;
            if (edge_va == entered_by)
                continue;
            if (!(hull_edge_outside_value(GUEST(const HullFace, face), edge) < outside))
                continue;
            next = GUEST(const HullEdge, edge->twin)->twin_face;
            if (start_distance > 0.0 && x87_mul(start_distance, keep) > GUEST(const HullFace, next)->distance)
                continue;
            seen_before = GUEST(const HullFace, next)->state == HULL_FACE_VISITED;
            entered_by = edge->twin;
            face = next;
            break;
        }
        if (e == 3)
            break;
    }
    return face;
}

void hull_glue_walk(void)
{
    g_eax = hull_walk(g_ecx, guest_arg(0));
    guest_return(4);
}

int leaves_writes_reset_record_flags(GuestRange *, int);

/* The marker reset's ranges cover every face's marker, which is all the walk writes. */
int hull_writes_walk(GuestRange *out, int max)
{
    return leaves_writes_reset_record_flags(out, max);
}
