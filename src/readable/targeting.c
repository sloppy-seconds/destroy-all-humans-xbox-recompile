/*
 * The player's targeting component (vtable 0x22F7D8, the character's +0x138):
 * it keeps a current target (+0x11C) and the previous one (+0x108), each a
 * TargetRef {x, y, z, radius, id}, rebuilt every frame by 0x0A0AB0 from the
 * objects around the player. The lock (LT) holds the current one; mind
 * reading and psychokinesis act on it. Mirrored in TypeScript by
 * web/headless/src/targeting.ts.
 *
 * Its config (component +0x58 -> +0x10) has two parameter sets, chosen per
 * candidate: set A at +0xDC, and set B at +0x124 when that set is enabled
 * and the candidate's flags (vtable +0x38) have 0x18.
 *
 * The maths goes through the game's own fast-math helpers (a table sine, a
 * reciprocal-square-root length, an angle function), called rather than
 * reimplemented, so the results are the original's bit for bit.
 */
#include "readable.h"

#include <stdbool.h>
#include <string.h>

/* one parameter set (config +0xDC or +0x124); offsets as the filter reads them */
typedef struct {
    uint8_t  enabled;            /* +0x00 (set B only: use it at all) */
    uint8_t  pad_01[3];
    float    pitch_lo;           /* +0x04 added to the view pitch: the vertical band */
    float    unk_08;
    float    yaw_lo;             /* +0x0C the horizontal angle band, around the view */
    float    pitch_hi;           /* +0x10 */
    float    unk_14;
    float    yaw_hi;             /* +0x18 */
    float    unk_1c[4];
    float    range;              /* +0x2C */
    float    unk_30[2];
    float    eye_back;           /* +0x38 the eye pulled back along the view by this, and the range grows by it */
} TargetParams;
_Static_assert(offsetof(TargetParams, eye_back) == 0x38, "TargetParams layout");

#define CFG_SET_A        0xDCu
#define CFG_SET_B        0x124u
#define CFG_PITCH_OFFSET 0x184u   /* added to the pitch argument */

#define CAMERA_PTR_VA    0x00250E60u
#define CAM_SCREEN_W     0x228u
#define CAM_SCREEN_H     0x22Cu

#define F_ZERO_VA        0x00225C20u
#define F_HALF_VA        0x00225C3Cu   /* the eye's height when not standing still */

#define SIN_VA           0x000D4420u   /* stdcall (float): the table sine */
#define SIN_SHIFTED_VA   0x000D44D0u   /* stdcall (float): sin(x - pi/2) */
#define VEC_NORMALIZE_VA 0x000D5010u   /* thiscall (vec *) */
#define VEC_SCALE_VA     0x000D4A10u   /* ecx dest, edx src, (float) */
#define VEC_SUB_VA       0x000D4820u   /* ecx dest, edx a, (vec *b): a - b */
#define VEC_LENGTH_VA    0x000D4E40u   /* thiscall (vec *) -> st0 */
#define VEC_ROTATE_Z_VA  0x0008DC30u   /* thiscall (vec *), (float angle) */
#define ANGLE_OF_VA      0x000D4680u   /* stdcall (float x, float y) -> st0 */
#define PROJECT_VA       0x000E1660u   /* thiscall (camera), (float out[2], vec *) */
#define SAME_POSE_VA     0x00082550u   /* thiscall: 1 when the character is at rest */
#define AS_KIND_VA       0x0004A350u   /* cast to kind 0x6E347C52, or 0 */
#define KIND_TARGETABLE_VA 0x0008C190u /* thiscall: 1 unless the kind's flag 8 is set */
#define LINE_OF_SIGHT_VA 0x000A77F0u   /* thiscall (component +0x40), (object) */

static uint32_t f2u(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static float u2f(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
#define F(va) (*GUEST(float, (va)))

static uint32_t vcall(uint32_t obj, uint32_t off, unsigned n, const uint32_t *args)
{
    return guest_call(GUEST_U32(GUEST_U32(obj) + off), obj, g_edx, n, args);
}
static double st_call1(uint32_t va, float a)
{
    uint32_t x = f2u(a);
    guest_call(va, g_ecx, g_edx, 1, &x);
    return guest_pop_st0();
}
static double st_call2(uint32_t va, float a, float b)
{
    uint32_t x[2] = { f2u(a), f2u(b) };
    guest_call(va, g_ecx, g_edx, 2, x);
    return guest_pop_st0();
}

/* 0x000A0120: may `obj` be targeted from the view (yaw, pitch)? The checks, in
 * order: the owner's own test (+0x58, vtable +0x78); range from an eye pulled
 * back along the view; in front after turning by -yaw; the kind's targetable
 * flag; when `on_screen`: projected inside the screen less a 5% margin, its
 * yaw inside the set's band, and its height span (centre to centre + radius)
 * overlapping the set's pitch band; last, line of sight -- skipped when
 * *visible is already set, and *visible records the answer.
 *
 * The stack frame is the original's (E = esp at entry): the helpers write
 * their results into it, and the original reuses its argument slots as
 * locals, which the harness compares; they are written in the same order. */
static bool lock_candidate_ok(uint32_t self, uint32_t E)
{
    const uint32_t A0 = E + 4, A1 = E + 8, A2 = E + 0xC, A4 = E + 0x14, A5 = E + 0x18;
    const uint32_t P = E - 0x24, D = E - 0x18, V = E - 0x0C, S = E - 0x2C;
    uint32_t obj = GUEST_U32(A0);
    float yaw = u2f(GUEST_U32(A1));
    if (!obj)
        return false;
    uint32_t owner = GUEST_U32(self + 0x58u);
    if (!(vcall(owner, 0x78u, 1, &obj) & 0xFFu))
        return false;
    uint32_t cfg = GUEST_U32(owner + 0x10u);
    bool alt = (vcall(obj, 0x38u, 0, NULL) & 0x18u) != 0;
    uint32_t set = (*GUEST(uint8_t, cfg + CFG_SET_B) && alt) ? cfg + CFG_SET_B : cfg + CFG_SET_A;
    const TargetParams *tp = GUEST(const TargetParams, set);
    GUEST_U32(A0) = set;

    uint32_t ch = GUEST_U32(self + 0x3Cu) + 0x18u;
    memcpy(GUEST(uint8_t, P), GUEST(uint8_t, vcall(ch, 0, 0, NULL)), 12);
    if (!(guest_call(SAME_POSE_VA, GUEST_U32(self + 0x38u), g_edx, 0, NULL) & 0xFFu))
        GUEST(float, P)[2] = (float)(GUEST(float, P)[2] + F(F_HALF_VA));
    float pitch = (float)(u2f(GUEST_U32(A2)) + F(cfg + CFG_PITCH_OFFSET));
    GUEST_U32(A2) = f2u(pitch);

    /* the eye: pulled back along the view direction by eye_back */
    float dz = (float)st_call1(SIN_SHIFTED_VA, pitch);
    float dy = (float)st_call1(SIN_SHIFTED_VA, yaw);
    float dx = (float)st_call1(SIN_VA, yaw);
    float *d = GUEST(float, D);
    d[0] = dx; d[1] = dy; d[2] = dz;
    guest_call(VEC_NORMALIZE_VA, D, g_edx, 0, NULL);
    uint32_t s = f2u(tp->eye_back);
    guest_call(VEC_SCALE_VA, D, D, 1, &s);
    uint32_t pd = D;
    guest_call(VEC_SUB_VA, P, P, 1, &pd);

    uint32_t tpos = vcall(obj, 0x1Cu, 0, NULL);
    uint32_t pp = P;
    guest_call(VEC_SUB_VA, V, tpos, 1, &pp);
    float limit = (float)(tp->range + tp->eye_back);
    guest_call(VEC_LENGTH_VA, V, g_edx, 0, NULL);
    double dist_st = guest_pop_st0();
    float dist = (float)dist_st;
    if (dist_st > limit)
        return false;
    uint32_t neg = f2u(-yaw);
    guest_call(VEC_ROTATE_Z_VA, V, g_edx, 1, &neg);
    if (GUEST(float, V)[0] < F(F_ZERO_VA))
        return false;                                   /* behind the eye */
    uint32_t kind = guest_call(AS_KIND_VA, vcall(obj, 0x10u, 0, NULL), g_edx, 0, NULL);
    if (kind && !(guest_call(KIND_TARGETABLE_VA, kind, g_edx, 0, NULL) & 0xFFu))
        return false;

    if (*GUEST(uint8_t, A5)) {
        uint32_t cam = GUEST_U32(CAMERA_PTR_VA);
        int32_t w = (int32_t)GUEST_U32(cam + CAM_SCREEN_W), h = (int32_t)GUEST_U32(cam + CAM_SCREEN_H);
        int32_t mx = w / 20, my = h / 20;
        GUEST_U32(A5) = (uint32_t)mx;
        GUEST_U32(A1) = (uint32_t)my;
        uint32_t pa[2] = { S, tpos };
        guest_call(PROJECT_VA, cam, g_edx, 2, pa);
        const float *sc = GUEST(const float, S);
        if ((double)mx > sc[0]) return false;
        GUEST_U32(A5) = (uint32_t)(w - mx);
        if ((double)(w - mx) < sc[0]) return false;
        if ((double)my > sc[1]) return false;
        GUEST_U32(A5) = (uint32_t)(h - my);
        if ((double)(h - my) < sc[1]) return false;

        GUEST_U32(A5) = f2u(tp->yaw_lo);
        GUEST_U32(A1) = f2u(tp->yaw_hi);
        double ang = st_call2(ANGLE_OF_VA, GUEST(float, V)[0], GUEST(float, V)[1]);
        if (ang < tp->yaw_lo) return false;
        if (ang > tp->yaw_hi) return false;

        float vlo = (float)(pitch + tp->pitch_lo), vhi = (float)(pitch + tp->pitch_hi);
        GUEST_U32(A5) = f2u(vlo);
        GUEST_U32(A1) = f2u(vhi);
        float h_dz = (float)(GUEST(const float, tpos)[2] - GUEST(float, P)[2]);
        GUEST_U32(A2) = f2u(h_dz);
        float p1 = (float)st_call2(ANGLE_OF_VA, dist, h_dz);
        GUEST_U32(A0) = f2u(p1);
        vcall(obj, 0x28u, 0, NULL);                      /* the radius, in st0 */
        float top = (float)(guest_pop_st0() + h_dz);
        double p2 = st_call2(ANGLE_OF_VA, dist, top);
        /* the span [p1, p2] must meet [vlo, vhi] */
        if (!(p1 >= vlo || p1 != p1) && p2 < vlo) return false;
        if (!(p1 <= vhi || p1 != p1) && !(p2 <= vhi || p2 != p2)) return false;
    }

    uint8_t *visible = GUEST(uint8_t, GUEST_U32(A4));
    if (*visible) { *visible = 1; return true; }
    uint8_t los = (uint8_t)guest_call(LINE_OF_SIGHT_VA, GUEST_U32(self + 0x40u), g_edx, 1, &obj);
    if (los) { *visible = 1; return true; }
    *visible = 0;
    return false;
}

void targeting_glue_candidate_ok(void)
{
    uint32_t E = g_esp, self = g_ecx;
    g_esp = E - 0x4Cu;                   /* 0x3C of locals, ebx ebp esi edi */
    bool ok = lock_candidate_ok(self, E);
    g_esp = E;
    g_eax = (g_eax & ~0xFFu) | (ok ? 1u : 0u);
    guest_return(0x18);
}

/* the caller's *visible byte */
int targeting_writes_candidate_ok(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GUEST_U32(g_esp + 0x14u), 1);
}

/* ---- the candidate lists' sort ----
 *
 * The per-frame target update (0x000A0AB0) keeps its candidates in circular,
 * doubly-linked lists whose header is also the end marker: header { first,
 * last, count }, node { next, prev, key (float) ... }. The key is the
 * candidate's score. */
typedef struct {
    uint32_t next;        /* +0x00 */
    uint32_t prev;        /* +0x04 */
    float    key;         /* +0x08 (a node); the count, in the header */
} ListLink;

/* take `n` out of its list and put it in front of `before` */
static void move_before(uint32_t n, uint32_t before)
{
    ListLink *N = GUEST(ListLink, n), *B = GUEST(ListLink, before);
    GUEST(ListLink, N->next)->prev = N->prev;
    GUEST(ListLink, N->prev)->next = N->next;
    N->prev = B->prev;
    N->next = before;
    GUEST(ListLink, B->prev)->next = n;
    B->prev = n;
}

/* 0x000A04E0 -- sort the list by key, highest first: a selection sort that
 * moves each pass's highest node to the front of the unsorted part. The first
 * of equal keys wins, and a NaN never does. */
static void candidates_sort(uint32_t list)
{
    uint32_t first = GUEST(ListLink, list)->next;
    for (int32_t sorted = 0; (int32_t)GUEST_U32(list + 8u) - sorted > 1; sorted++) {
        uint32_t best = first;
        for (uint32_t n = GUEST(ListLink, first)->next; n != list; n = GUEST(ListLink, n)->next)
            if (GUEST(ListLink, n)->key > GUEST(ListLink, best)->key)
                best = n;
        if (best != first)
            move_before(best, first);
        first = GUEST(ListLink, best)->next;   /* moved: `first` again; else the next */
    }
}

void targeting_glue_candidates_sort(void)
{
    candidates_sort(g_ecx);
    guest_return(4);                         /* an argument it does not read */
}

/* every link: the header's and each node's next and prev */
int targeting_writes_candidates_sort(GuestRange *out, int max)
{
    uint32_t list = g_ecx, count = GUEST_U32(list + 8u), n = GUEST_U32(list);
    int k = add_write_range(out, max, 0, list, 8);
    for (uint32_t i = 0; i < count && n != list && k >= 0; i++, n = GUEST_U32(n))
        k = add_write_range(out, max, k, n, 8);
    return k;
}

/* ---- is a target within range of a point? ---- */

#define VEC3_DISTANCE_VA 0x000D4EF0u     /* registers: a, b -> st0 */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t position;           /* +0x1C  () -> vec * */
    uint8_t  unknown_0x20[0x08];
    uint32_t radius;             /* +0x28  () -> st0 */
} TargetShapeVtable;
_Static_assert(offsetof(TargetShapeVtable, position) == 0x1C, "TargetShapeVtable layout");
_Static_assert(offsetof(TargetShapeVtable, radius) == 0x28, "TargetShapeVtable layout");

/* 0x001101D0: is any part of the target closer to the point than `range`? The distance
 * between the point and the target's place, stored as a float, less the target's radius
 * (one x87 subtraction), is taken as 0 when it is not above 0 (a NaN included):
 *   max(0, |point - position| - radius) < range
 * A NaN range gives no. */
static bool target_within_range(uint32_t target, uint32_t point, float range)
{
    const uint32_t position = guest_thiscall(GUEST(const TargetShapeVtable, GUEST_U32(target))->position, target, 0, NULL);
    guest_call(VEC3_DISTANCE_VA, point, position, 0, NULL);
    const float distance = (float)guest_pop_st0();
    guest_thiscall(GUEST(const TargetShapeVtable, GUEST_U32(target))->radius, target, 0, NULL);
    double gap = x87_sub(distance, guest_pop_st0());
    if (!((double)F(F_ZERO_VA) < gap))
        gap = F(F_ZERO_VA);
    return gap < (double)range;
}

/* The target's interface in ecx, the point in edx, the range on the stack; ret 4; the whole
 * of eax is 1 or 0. Three words of frame when it calls out. It writes nothing: both methods
 * only read in every class with this interface (object +0xBC). */
void targeting_glue_target_within_range(void)
{
    const uint32_t entry = g_esp;
    const float range = u2f(guest_arg(0));
    g_esp = entry - 12u;
    g_eax = target_within_range(g_ecx, g_edx, range) ? 1u : 0u;
    g_esp = entry;
    guest_return(4);
}

int targeting_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x001104A0: gather the targets around a point: go through a list of objects and append to
 * another every one that is of the wanted sorts, may be a target, and is within range.
 *
 * The wanted sorts are bits in five groups, and an object needs one it shares in each. Two groups
 * have a default when none of their bits is given; the last one is whether the object is dead. */
#define SORTS_GROUP_1       0x300000FFu
#define SORTS_GROUP_2       0x0000FF00u
#define SORTS_GROUP_3       0x00FF0000u
#define SORTS_GROUP_4       0x03000000u     /* default: both */
#define SORTS_GROUP_LIFE    0x0C000000u
#define SORT_DEAD           0x04000000u
#define SORT_ALIVE          0x08000000u     /* default */
#define TARGET_IN_RANGE_VA  0x001101D0u     /* registers: target, point; (range) -> bool */
#define ARRAY_APPEND_VA     0x00110360u     /* thiscall on the array: (out place, value) */
typedef struct {
    uint8_t  unknown_0x00[0x38];
    uint32_t sorts;              /* +0x38  () -> bits */
    uint32_t unknown_0x3C;
    uint32_t may_be_target;      /* +0x40  () -> bool */
    uint32_t unknown_0x44;
    uint32_t is_dead;            /* +0x48  () -> bool */
} TargetSortVtable;
_Static_assert(offsetof(TargetSortVtable, sorts) == 0x38, "TargetSortVtable layout");
_Static_assert(offsetof(TargetSortVtable, is_dead) == 0x48, "TargetSortVtable layout");
typedef struct { uint32_t unknown_0x00, count, capacity, items; } TargetArray;       /* +0x0C  uint32_t[] */
typedef struct { uint32_t found, point, range, sorts; } GatherArguments;

static const TargetSortVtable *target_sort_vtable(uint32_t target)
{
    return GUEST(const TargetSortVtable, GUEST_U32(target));
}

static bool target_sorts_match(uint32_t target, uint32_t wanted)
{
    uint32_t sorts = guest_thiscall(target_sort_vtable(target)->sorts, target, 0, NULL);
    const bool dead = (uint8_t)guest_thiscall(target_sort_vtable(target)->is_dead, target, 0, NULL) != 0;
    sorts = (sorts | (dead ? SORT_DEAD : SORT_ALIVE)) & wanted;
    return (sorts & SORTS_GROUP_1) && (sorts & SORTS_GROUP_2) && (sorts & SORTS_GROUP_3)
        && (sorts & SORTS_GROUP_4) && (sorts & SORTS_GROUP_LIFE);
}

/* `sorts_place` is where the last argument is: the append reports the new place into it (kept) */
static void targets_gather(const TargetArray *objects, const GatherArguments *a, uint32_t sorts_place)
{
    uint32_t wanted = a->sorts;
    if (!(wanted & SORTS_GROUP_4))
        wanted |= SORTS_GROUP_4;
    if (!(wanted & SORTS_GROUP_LIFE))
        wanted |= SORT_ALIVE;
    /* the end is worked out again after each object */
    for (uint32_t at = objects->items; at != objects->items + objects->count * (uint32_t)sizeof(uint32_t);
         at += (uint32_t)sizeof(uint32_t)) {
        const uint32_t *item = GUEST(const uint32_t, at);
        if (!target_sorts_match(*item, wanted)
            || !(uint8_t)guest_thiscall(target_sort_vtable(*item)->may_be_target, *item, 0, NULL)
            || !(uint8_t)guest_call(TARGET_IN_RANGE_VA, *item, a->point, 1, &a->range))
            continue;
        const uint32_t append[2] = { sorts_place, *item };
        guest_thiscall(ARRAY_APPEND_VA, a->found, 2, append);
    }
}

/* thiscall on the list, four arguments, ret 16, four saved registers; no result */
void targeting_glue_targets_gather(void)
{
    const uint32_t entry = g_esp, arguments = entry + 4u;
    g_esp = entry - 16u;
    targets_gather(GUEST(const TargetArray, g_ecx), GUEST(const GatherArguments, arguments),
                   arguments + (uint32_t)offsetof(GatherArguments, sorts));
    g_esp = entry;
    guest_return(16);
}

/* The found list's count and as many new places as there are objects, and the last argument. The
 * append does not grow the list's memory, and the objects' methods only read. */
int targeting_writes_targets_gather(GuestRange *out, int max)
{
    const GatherArguments *a = GUEST(const GatherArguments, g_esp + 4u);
    const TargetArray *found = GUEST(const TargetArray, a->found);
    const uint32_t objects = GUEST(const TargetArray, g_ecx)->count;
    int n = add_write_range(out, max, 0, a->found + (uint32_t)offsetof(TargetArray, count), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_esp + 4u + (uint32_t)offsetof(GatherArguments, sorts), sizeof(uint32_t));
    if (objects)
        n = add_write_range(out, max, n, found->items + found->count * (uint32_t)sizeof(uint32_t),
                            objects * (uint32_t)sizeof(uint32_t));
    return n;
}
