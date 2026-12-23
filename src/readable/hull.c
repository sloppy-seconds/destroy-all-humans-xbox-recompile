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
#include <float.h>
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
    uint8_t unknown_0x00[8];
    uint32_t spare_faces;       /* +0x08  HullFace *[spare_count]: faces given back for reuse */
    int32_t spare_count;        /* +0x0C */
    uint8_t unknown_0x10[0x1A0];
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

/* ---------------------------------------------------------------- faces a point sees */

/* A hull vertex: its position, and the edge the visibility pass last marked it with. */
typedef struct {
    HullVec4 position;          /* +0x00 */
    uint32_t marker_edge;       /* +0x10 HullEdge * */
    uint8_t  unknown_0x14[0x0C];
} HullVertex;
_Static_assert(sizeof(HullVertex) == 0x20, "HullVertex layout");

/* The visibility pass's state: the interval along the ray still alive, and the
 * list of faces it has examined. */
typedef struct {
    float    low, high;         /* +0x00, +0x04 */
    uint32_t faces;             /* +0x08 HullFace *[count] */
    int32_t  count;             /* +0x0C */
} HullVisibility;
_Static_assert(offsetof(HullVisibility, count) == 0x0C, "HullVisibility layout");

#define HULL_FACE_CUT_VA    0x00171E80u   /* plane_narrow_interval, run with the neighbour face */
#define HULL_RESULT_ABORT 2

/* 0x00171F90: from a face, look at the three neighbours across its edges that have not
 * been examined yet. Each is cut against the interval (0x00171E80) and its state byte
 * set to the answer; a neighbour whose answer is 1 is searched in turn. The search
 * stops with 2 when a neighbour's answer is 2 further down or 4 here. A neighbour left
 * in state 2 marks the vertex its twin edge starts at with that edge, adds one to
 * *edge_count and records the edge in *last_edge. Last, the face gets the largest
 * float as its distance and joins the visibility's list of faces. Returns the last
 * search result (0 when no neighbour was searched). */
static uint32_t hull_search_visible(uint32_t vis_va, uint32_t edge_count, uint32_t last_edge,
                                    uint32_t face_va, uint32_t point)
{
    HullVisibility *vis = GUEST(HullVisibility, vis_va);
    HullFace *face = GUEST(HullFace, face_va);
    uint32_t result = 0;

    for (int e = 0; e < 3; e++) {
        uint32_t twin_va = face->edge[e].twin;
        const HullEdge *twin = GUEST(const HullEdge, twin_va);
        HullFace *next = GUEST(HullFace, twin->twin_face);

        if (next->state == 0) {
            uint32_t cut_args[3] = { point, vis_va + (uint32_t)offsetof(HullVisibility, low),
                                     vis_va + (uint32_t)offsetof(HullVisibility, high) };
            uint8_t answer = (uint8_t)guest_thiscall(HULL_FACE_CUT_VA, twin->twin_face, 3, cut_args);
            next->state = answer;
            if (answer == 1) {
                result = hull_search_visible(vis_va, edge_count, last_edge, twin->twin_face, point);
                if (result == HULL_RESULT_ABORT)
                    break;
            } else if (answer == 4) {
                result = HULL_RESULT_ABORT;
                break;
            }
        }
        if (next->state == 2) {
            GUEST(HullVertex, twin->start)->marker_edge = twin_va;
            GUEST_U32(edge_count) += 1;
            GUEST_U32(last_edge) = twin_va;
        }
    }
    face->distance = FLT_MAX;
    GUEST(uint32_t, vis->faces)[vis->count++] = face_va;
    return result;
}

void hull_glue_search_visible(void)
{
    g_eax = hull_search_visible(g_ecx, guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3));
    guest_return(16);
}

/* Every face the search can reach: the start and, transitively, the face across each
 * of its edges. Returns how many, or -1 past HULL_REACH_CAP. */
#define HULL_REACH_CAP 100
static int hull_reachable_faces(uint32_t start, uint32_t *faces)
{
    int n = 1;
    faces[0] = start;
    for (int i = 0; i < n; i++) {
        for (int e = 0; e < 3; e++) {
            uint32_t twin = GUEST(const HullFace, faces[i])->edge[e].twin;
            uint32_t next = GUEST(const HullEdge, twin)->twin_face;
            int k = 0;
            while (k < n && faces[k] != next)
                k++;
            if (k == n) {
                if (n == HULL_REACH_CAP)
                    return -1;
                faces[n++] = next;
            }
        }
    }
    return n;
}

/* The search writes only to faces reachable from the start face (state, distance), the
 * vertices of those faces' twin edges (marker), the visibility's interval, face list
 * and count, and the two result slots. */
int hull_writes_search_visible(GuestRange *out, int max)
{
    uint32_t vis_va = g_ecx, start = guest_arg(2);
    uint32_t faces[HULL_REACH_CAP];
    int reached = hull_reachable_faces(start, faces);
    const HullVisibility *vis = GUEST(const HullVisibility, vis_va);
    int n = 0;

    if (reached < 0)
        return -1;
    n = add_write_range(out, max, n, vis_va, offsetof(HullVisibility, faces));
    n = add_write_range(out, max, n, vis_va + (uint32_t)offsetof(HullVisibility, count), sizeof(int32_t));
    n = add_write_range(out, max, n, vis->faces + (uint32_t)vis->count * sizeof(uint32_t),
                        (uint32_t)reached * sizeof(uint32_t));
    n = add_write_range(out, max, n, guest_arg(0), sizeof(uint32_t));
    n = add_write_range(out, max, n, guest_arg(1), sizeof(uint32_t));
    for (int i = 0; i < reached; i++) {
        const HullFace *face = GUEST(const HullFace, faces[i]);
        n = add_write_range(out, max, n, faces[i], sizeof(HullFace));
        for (int e = 0; e < 3; e++) {
            uint32_t start_vertex = GUEST(const HullEdge, face->edge[e].twin)->start;
            n = add_write_range(out, max, n, start_vertex + (uint32_t)offsetof(HullVertex, marker_edge),
                                sizeof(uint32_t));
        }
    }
    return n;
}

/* 0x001722F0: from the face a point was found nearest to, find the faces the point sees.
 * The two results (how many border edges, and the last of them) start at 0 and the
 * interval at (0.00001, the largest float). The start face is cut against the interval
 * (0x00171E80) and its state byte set to the answer; when that is 1 the search
 * (0x00171F90) goes on from it and its result is returned, otherwise the answer is 2. */
#define HULL_SEARCH_VA        0x00171F90u
#define HULL_INTERVAL_LOW     0.00001f       /* 0x3727C5AC */
#define HULL_CUT_LOW_RAISED   1

static uint32_t hull_search_from_face(uint32_t vis_va, uint32_t edge_count, uint32_t last_edge,
                                      uint32_t face_va, uint32_t point)
{
    HullVisibility *vis = GUEST(HullVisibility, vis_va);
    uint32_t cut_args[3] = { point, vis_va + (uint32_t)offsetof(HullVisibility, low),
                             vis_va + (uint32_t)offsetof(HullVisibility, high) };
    uint32_t search_args[4] = { edge_count, last_edge, face_va, point };
    uint8_t answer;

    GUEST_U32(last_edge) = 0;
    GUEST_U32(edge_count) = 0;
    vis->high = FLT_MAX;
    vis->low = HULL_INTERVAL_LOW;
    answer = (uint8_t)guest_thiscall(HULL_FACE_CUT_VA, face_va, 3, cut_args);
    GUEST(HullFace, face_va)->state = answer;
    if (answer != HULL_CUT_LOW_RAISED)
        return HULL_RESULT_ABORT;
    return guest_thiscall(HULL_SEARCH_VA, vis_va, 4, search_args);
}

/* thiscall, the same four arguments as the search; ret 0x10. The writes are the search's
 * too (hull_writes_search_visible): the interval, the results and the start face are all
 * in its ranges. */
void hull_glue_search_from_face(void)
{
    g_eax = hull_search_from_face(g_ecx, guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3));
    guest_return(16);
}

/* ---------------------------------------------------------------- handing out faces */

typedef struct {
    uint32_t items;             /* +0x00 HullFace *[count] */
    int32_t  count;             /* +0x04 */
} HullFaceList;

/* 0x00172060: append `wanted` faces to a list: first the spare ones (taken from the end of
 * the owner's spare list), then new ones from the owner's face array, which grows by one
 * for each. A negative `wanted` takes all the spares and nothing else (kept). Returns the
 * list. */
static uint32_t hull_take_faces(HullOwner *hull, uint32_t list_va, int32_t wanted)
{
    HullFaceList *list = GUEST(HullFaceList, list_va);

    if (wanted == 0)
        return list_va;
    while (hull->spare_count > 0) {
        GUEST(uint32_t, list->items)[list->count++] = GUEST(const uint32_t, hull->spare_faces)[hull->spare_count - 1];
        hull->spare_count--;
        if (--wanted == 0)
            return list_va;
    }
    for (; wanted > 0; wanted--)
        GUEST(uint32_t, list->items)[list->count++] =
            hull->faces + (uint32_t)hull->face_count++ * (uint32_t)sizeof(HullFace);
    return list_va;
}

/* thiscall, (list, how many); ret 8; eax = the list */
void hull_glue_take_faces(void)
{
    g_eax = hull_take_faces(GUEST(HullOwner, g_ecx), guest_arg(0), (int32_t)guest_arg(1));
    guest_return(8);
}

/* The list's count, the new entries it gets (as many as asked, or the spares for a negative
 * ask), and the owner's two counts. */
#define HULL_TAKE_MAX_ENTRIES 4096
int hull_writes_take_faces(GuestRange *out, int max)
{
    const HullOwner *hull = GUEST(const HullOwner, g_ecx);
    const HullFaceList *list = GUEST(const HullFaceList, guest_arg(0));
    int32_t wanted = (int32_t)guest_arg(1);
    int32_t entries = wanted > 0 ? wanted : (hull->spare_count > 0 ? hull->spare_count : 0);
    int n = 0;

    if (entries > HULL_TAKE_MAX_ENTRIES)
        return -1;
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(HullOwner, spare_count), sizeof(int32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(HullOwner, face_count), sizeof(int32_t));
    n = add_write_range(out, max, n, guest_arg(0) + (uint32_t)offsetof(HullFaceList, count), sizeof(int32_t));
    return add_write_range(out, max, n, list->items + (uint32_t)list->count * sizeof(uint32_t),
                           (uint32_t)entries * sizeof(uint32_t));
}

/* ---------------------------------------------------------------- closing the hole with new faces */

#define HULL_POINT_PLANE_VA     0x001720E0u   /* the plane through a face's three vertices */
#define HULL_RESULT_BROKEN_RING 2

static uint32_t hull_edge_address(uint32_t face_va, int e)
{
    return face_va + (uint32_t)offsetof(HullFace, edge) + (uint32_t)e * (uint32_t)sizeof(HullEdge);
}

/* 0x00172360: stitch the faces of a list into a fan around a new vertex, one face for each
 * edge of the hole's rim. `rim` is the first rim edge; the next one is found through the
 * vertex its edge ends at (that vertex's marker). Face i of the list gets
 *   edge 0: from the rim edge's end to its start, twinned with the rim edge (which now
 *           points back at it);
 *   edge 1: from the rim edge's start to the new vertex, twinned with the next face's edge 2
 *           (the list is a ring: the last face's next is the first);
 *   edge 2: from the new vertex back to the rim edge's end.
 * all three edges name the face itself as their neighbour (kept), and the face's plane is
 * computed (0x001720E0). The face markers are cleared at the end (0x00171F20). Returns 2 when
 * the rim runs out early or does not close on the first rim edge, else 0. */
static uint32_t hull_close_rim(uint32_t hull_va, uint32_t list_va, uint32_t rim, uint32_t new_vertex_ref)
{
    const HullFaceList *list = GUEST(const HullFaceList, list_va);
    uint32_t edge = rim, result = 0;

    for (int32_t i = 0; i < list->count; i++) {
        uint32_t face_va, next_va;
        HullFace *face;
        HullEdge *boundary;

        if (edge == 0) {
            result = HULL_RESULT_BROKEN_RING;
            break;
        }
        face_va = GUEST(const uint32_t, list->items)[i];
        next_va = GUEST(const uint32_t, list->items)[i + 1 < list->count ? i + 1 : 0];
        face = GUEST(HullFace, face_va);
        boundary = GUEST(HullEdge, edge);

        for (int e = 0; e < 3; e++)
            face->edge[e].twin_face = face_va;
        face->edge[1].end_ref = hull_edge_address(face_va, 2) + (uint32_t)offsetof(HullEdge, start);
        face->edge[2].end_ref = hull_edge_address(face_va, 0) + (uint32_t)offsetof(HullEdge, start);
        face->edge[0].end_ref = hull_edge_address(face_va, 1) + (uint32_t)offsetof(HullEdge, start);
        face->edge[0].start = GUEST_U32(boundary->end_ref);
        face->edge[1].start = boundary->start;
        face->edge[2].start = GUEST_U32(new_vertex_ref);
        boundary->twin = hull_edge_address(face_va, 0);
        face->edge[0].twin = edge;
        GUEST(HullFace, next_va)->edge[1].twin = hull_edge_address(face_va, 2);
        face->edge[2].twin = hull_edge_address(next_va, 1);
        guest_thiscall(HULL_POINT_PLANE_VA, face_va, 0, NULL);

        edge = GUEST(const HullVertex, GUEST_U32(boundary->end_ref))->marker_edge;
    }
    guest_thiscall(HULL_RESET_MARKERS_VA, hull_va, 0, NULL);
    return edge == rim ? result : HULL_RESULT_BROKEN_RING;
}

/* thiscall, (face list, unused, first rim edge, new vertex slot); ret 16 */
void hull_glue_close_rim(void)
{
    g_eax = hull_close_rim(g_ecx, guest_arg(0), guest_arg(2), guest_arg(3));
    guest_return(16);
}

/* Every face of the list (whole: plane, edges), the twin slot of each rim edge met on the way
 * (followed through the markers as the routine does), and what the marker reset clears. */
#define HULL_CLOSE_MAX_FACES 100
int leaves_writes_reset_record_flags(GuestRange *, int);
int hull_writes_close_rim(GuestRange *out, int max)
{
    const HullFaceList *list = GUEST(const HullFaceList, guest_arg(0));
    uint32_t edge = guest_arg(2);
    int n = 0;

    if (list->count > HULL_CLOSE_MAX_FACES)
        return -1;
    for (int32_t i = 0; i < list->count; i++) {
        n = add_write_range(out, max, n, GUEST(const uint32_t, list->items)[i], sizeof(HullFace));
        if (edge == 0)
            continue;
        n = add_write_range(out, max, n, edge + (uint32_t)offsetof(HullEdge, twin), sizeof(uint32_t));
        edge = GUEST(const HullVertex, GUEST_U32(GUEST(const HullEdge, edge)->end_ref))->marker_edge;
    }
    if (n < 0)
        return -1;
    {
        int reset = leaves_writes_reset_record_flags(out + n, max - n);
        return reset < 0 ? -1 : n + reset;
    }
}
