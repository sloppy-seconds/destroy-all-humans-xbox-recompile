/*
 * The target lock: the targeting component's per-frame update and the three
 * routines it drives the selection with (docs/targeting-plan.md).
 *
 *   0x000A0AB0  the update: candidates, the two scored lists, the lock
 *   0x0009FFF0  set the lock mode
 *   0x0009FF70  select an object
 *   0x0009FED0  clear the selection
 *
 * The component (the character's +0x138; vtable 0x0022F7D8), the fields used:
 *   +0x38 pose  +0x3C character  +0x40 line of sight  +0x58 owner (an ability)
 *   +0xF4 camera position  +0x100 / +0x104 view yaw / pitch
 *   +0x108 the selection (a TargetRef: x y z radius id; id at +0x118)
 *   +0x11C the current target (a TargetRef)
 *   +0x1A4 when selected  +0x1A8 when lost from sight  +0x1AC +0x1AD +0x1B0 flags
 *   +0x1B4 / +0x1B8 the right stick  +0x1BC the lock mode  +0x1C0 a lock request
 *   +0x1E0 / +0x1EC two lists of candidates: circular, doubly linked, the header
 *          { first, last, count } the end marker; node { next, prev, score,
 *          a, b, object } (0x18 bytes, from the heap)
 * The owner's +0x10 is the targeting config; +0x34 is set while it locks.
 *
 * These routines allocate list nodes and notify other objects (the old and new
 * selection, the owner, the character), so the shadow harness cannot run them
 * twice. They are checked two ways (glue at the end):
 *   DAH_READABLE=on                   the readable versions run the game;
 *   DAH_READABLE=on DAH_LOCKON_PREDICT=1
 *                                     each frame the readable update runs first
 *                                     on a copy of the component (notifications
 *                                     recorded, not made; lists in host arrays),
 *                                     then the original runs, and the copy's
 *                                     fields and lists are compared with what
 *                                     the original left.
 */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "readable.h"

/* ---- addresses ---- */
#define CLOCK_PTR_VA      0x00286768u   /* -> +0x0C the game clock, seconds */
#define VIEWPORT_PTR_VA   0x00250E60u   /* -> +0x228 / +0x22C width, height */
#define ZERO_VEC2_VA      0x00278BE4u   /* two 0.0 floats */
#define C_HALF            0x00225C3Cu   /* 0.5 */
#define C_ONE             0x00225C28u   /* 1.0 */
#define C_ZERO            0x00225C20u   /* 0.0 */
#define C_AIM_Y           0x002279D0u   /* 0.33: the aim point's height on screen */
#define C_W_DIST          0x00228ED8u   /* 0.25 */
#define C_W_SCREEN        0x002294A8u   /* 0.75 */
#define C_PI              0x0022F99Cu
#define C_TINY            0x0022F994u   /* 1e-6 */

#define LIST_CLEAR_VA     0x000F8B50u
#define HEAP_ALLOC_VA     0x0006B6F0u
#define HEAP_FREE_VA      0x0006B710u
#define VECTOR_FREE_VA    0x00079D40u
#define ARRAY_ERASE_VA    0x00011C50u
#define QUERY_VA          0x000A72E0u   /* candidates around a point */
#define FILTER_VA         0x000A0120u   /* lock_candidate_ok (targeting.c) */
#define PROJECT_VA        0x000E1660u
#define VEC_SUB_VA        0x000D4820u
#define VEC_LENGTH_VA     0x000D4E40u
#define VEC_LENGTH_SQ_VA  0x000D4EA0u
#define ROTATE_Z_VA       0x0008DC30u
#define ANGLE_OF_VA       0x000D4680u
#define ASIN_VA           0x000D4660u
#define ABS_VA            0x000D41A0u
#define FACING_YAW_VA     0x00081800u
#define FACING_PITCH_VA   0x00081820u
#define MOVE_STATE_VA     0x000817C0u
#define SORT_VA           0x000A04E0u   /* candidates_sort (targeting.c) */
#define LINE_OF_SIGHT_VA  0x000A77F0u
#define FLICK_VA          0x000A0800u
#define SAME_POSE_VA      0x00082550u
#define REF_TEST_VA       0x000A6F50u   /* TargetRef: still names a live object */
#define REF_RESOLVE_VA    0x000A6F60u   /* TargetRef -> object, or 0 */
#define REF_CLEARED_VA    0x000A6F70u   /* a cleared TargetRef into ecx */
#define REF_OF_VA         0x000A6FD0u   /* the TargetRef of an object into ecx */

/* the component's fields */
enum {
    T_POSE = 0x38, T_CHAR = 0x3C, T_SIGHT = 0x40, T_OWNER = 0x58,
    T_CAM_POS = 0xF4, T_YAW = 0x100, T_PITCH = 0x104,
    T_SEL = 0x108, T_SEL_ID = 0x118, T_CUR = 0x11C,
    T_SEL_TIME = 0x1A4, T_LOST_TIME = 0x1A8, T_1AC = 0x1AC, T_1AD = 0x1AD,
    T_FLICKED = 0x1B0, T_STICK_X = 0x1B4, T_STICK_Y = 0x1B8, T_MODE = 0x1BC,
    T_REQUEST = 0x1C0, T_LIST_SCREEN = 0x1E0, T_LIST_FACING = 0x1EC,
    T_SIZE = 0x200
};
/* the config's (owner +0x10) */
enum {
    C_ENABLED = 0xB8, C_B9 = 0xB9, C_BA = 0xBA, C_BB = 0xBB, C_BC = 0xBC,
    C_PREFER_CURRENT = 0xBF, C_FLICK_ON = 0xC9, C_FLICK_ALWAYS = 0xCA,
    C_FLICK_WAIT = 0xCC, C_FLICK_PUSH = 0xD0, C_FLICK_REARM = 0xD4,
    C_QUERY_MASK = 0xD8, C_YAW_HI = 0xF4, C_RANGE = 0x108, C_KEEP_EXTRA = 0x110,
    C_W_FACING_ANGLE = 0x118, C_W_FACING_DIST = 0x11C, C_1AD_IF = 0x178,
    C_GRACE = 0x17C
};
enum { OWNER_LOCKING = 0x34 };

static float gf(uint32_t va) { return *GUEST(float, va); }
static float u2f(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
static uint32_t f2u(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static float now_s(void) { return gf(GUEST_U32(CLOCK_PTR_VA) + 0x0Cu); }

/* ---- the context: where the component lives, and what predict mode records ---- */

#define MAX_NODES 64
typedef struct { float score; uint32_t a, b, obj; } Entry;
typedef struct { Entry e[MAX_NODES]; int n; bool overflow; } HostList;

typedef struct {
    uint32_t self;           /* the component, guest */
    uint32_t R;              /* the original's frame base (esp after its prologue) */
    bool apply;              /* on: act on the game; else predict on a copy */
    uint8_t *c;              /* the component's bytes: guest memory or `copy` */
    uint8_t copy[T_SIZE];
    HostList list[2];        /* predict: the screen list, the facing list */
    bool unpredictable;      /* predict: reached the flick (not modelled here) */
    int notes;               /* predict: notifications recorded */
    FILE *trace;             /* DAH_LOCKON_TRACE: this frame's inputs are written here */
} Ctx;

#define CU(o) (*(uint32_t *)(ctx->c + (o)))
#define CF(o) (*(float *)(ctx->c + (o)))
#define CB(o) (*(uint8_t *)(ctx->c + (o)))

static uint32_t owner_of(Ctx *ctx) { return CU(T_OWNER); }
static uint32_t config_of(uint32_t owner) { return GUEST_U32(owner + 0x10u); }
static uint8_t cfg_b(uint32_t cfg, uint32_t o) { return *GUEST(uint8_t, cfg + o); }
static float cfg_f(uint32_t cfg, uint32_t o) { return gf(cfg + o); }

static uint32_t vcall(uint32_t obj, uint32_t slot, unsigned n, const uint32_t *args)
{
    return guest_call(GUEST_U32(GUEST_U32(obj) + slot), obj, g_edx, n, args);
}

/* a TargetRef of the component, as a guest address the ref helpers can take */
#define SCRATCH_REF(ctx) ((ctx)->R + 0x88u)   /* above every local the update uses */
static uint32_t ref_va(Ctx *ctx, uint32_t off)
{
    if (ctx->apply)
        return ctx->self + off;
    memcpy(GUEST(uint8_t, SCRATCH_REF(ctx)), ctx->c + off, 0x14);
    return SCRATCH_REF(ctx);
}
static bool ref_valid(Ctx *ctx, uint32_t off)
{
    return (guest_call(REF_TEST_VA, ref_va(ctx, off), g_edx, 0, NULL) & 0xFFu) != 0;
}
static uint32_t ref_resolve(Ctx *ctx, uint32_t off)
{
    return guest_call(REF_RESOLVE_VA, ref_va(ctx, off), g_edx, 0, NULL);
}
/* make a TargetRef (of `obj`, or cleared when 0) and copy it into the field */
static void ref_set(Ctx *ctx, uint32_t off, uint32_t obj)
{
    uint32_t tmp = ctx->R + 0x74u;   /* the original's local */
    uint32_t made = obj ? guest_call(REF_OF_VA, tmp, g_edx, 1, &obj)
                        : guest_call(REF_CLEARED_VA, tmp, g_edx, 0, NULL);
    memcpy(ctx->c + off, GUEST(uint8_t, made), 0x14);   /* 0x000A7050 copies 20 bytes */
}

/* notifications: made when acting on the game, counted when predicting */
static void notify(Ctx *ctx, uint32_t obj, uint32_t slot, unsigned n, const uint32_t *args)
{
    if (ctx->apply) vcall(obj, slot, n, args);
    else ctx->notes++;
}

/* ---- 0x0009FF70: select `obj` ---- */
static void select_target(Ctx *ctx, uint32_t obj)
{
    uint32_t old = ref_resolve(ctx, T_SEL), off = 0, on = 1;
    if (old == obj)
        return;
    if (old)
        notify(ctx, old, 0x18, 1, &off);            /* no longer selected */
    ref_set(ctx, T_SEL, obj);
    CF(T_SEL_TIME) = now_s();
    CU(T_LOST_TIME) = 0;
    CB(T_1AC) = 1;
    notify(ctx, obj, 0x18, 1, &on);                 /* selected */
    if (owner_of(ctx)) {
        uint32_t sel = ctx->self + T_SEL;
        notify(ctx, owner_of(ctx), 0x64, 1, &sel);
    }
}

/* ---- 0x0009FED0: clear the selection ---- */
static void clear_target(Ctx *ctx)
{
    uint32_t old = ref_resolve(ctx, T_SEL), off = 0, owner;
    if (old) {
        notify(ctx, old, 0x18, 1, &off);
        if (owner_of(ctx)) {
            uint32_t sel = ctx->self + T_SEL;
            notify(ctx, owner_of(ctx), 0x68, 1, &sel);
        }
    }
    CU(T_SEL_ID) = 0xFFFFFFFFu;
    CU(T_SEL_TIME) = 0;
    CU(T_LOST_TIME) = 0;
    CB(T_1AC) = 0;
    CB(T_FLICKED) = 0;
    CU(T_STICK_X) = GUEST_U32(ZERO_VEC2_VA);
    CU(T_STICK_Y) = GUEST_U32(ZERO_VEC2_VA + 4u);
    owner = owner_of(ctx);
    CB(T_1AD) = owner && cfg_f(config_of(owner), C_1AD_IF) > gf(C_ZERO);
}

/* ---- 0x0009FFF0: set the lock mode ----
 * 0 lets go. 1 locks: it becomes 3, 4 or 5 by the config. 2 keeps a lock that
 * is on, else locks as itself. A lock needs the config enabled, the character
 * willing (vt+0x118) and something selected (or, with C_PREFER_CURRENT, a
 * current target), unless the pose test passes, which takes the request as is.
 * A kept lock with C_PREFER_CURRENT selects the current target. */
static void set_mode(Ctx *ctx, uint32_t req)
{
    uint32_t mode = req, owner = owner_of(ctx), chr = CU(T_CHAR);
    bool locked_pose = (guest_call(SAME_POSE_VA, CU(T_POSE), g_edx, 0, NULL) & 0xFFu) != 0;

    if (!locked_pose) {
        uint32_t cfg;
        if (!owner || req == 0) { mode = 0; goto done; }
        cfg = config_of(owner);
        if (req == 2 && CU(T_MODE) != 0) {
            mode = CU(T_MODE);
        } else {
            if (!cfg_b(cfg, C_ENABLED) || !(vcall(chr, 0x118, 0, NULL) & 0xFFu)) { mode = 0; goto done; }
            if (!ref_valid(ctx, T_SEL) &&
                (!cfg_b(cfg, C_PREFER_CURRENT) || !ref_valid(ctx, T_CUR))) { mode = 0; goto done; }
            if (req == 1) {
                mode = cfg_b(cfg, C_BB) ? 3 : cfg_b(cfg, C_BC) ? 4 : 5;
                goto select_current;
            }
        }
    }
    if (mode == 0)
        goto done;
select_current:
    owner = owner_of(ctx);
    if (owner && cfg_b(config_of(owner), C_PREFER_CURRENT) && ref_valid(ctx, T_CUR))
        select_target(ctx, ref_resolve(ctx, T_CUR));
done:
    if (CU(T_MODE) != mode) {
        CF(T_SEL_TIME) = now_s();
        CU(T_LOST_TIME) = 0;
    }
    CU(T_MODE) = mode;
    {
        uint32_t args[2] = { owner_of(ctx), mode };
        notify(ctx, chr, 0x134, 2, args);           /* the character hears the mode */
    }
}

/* ---- the lists ---- */

/* append { score, a, b, obj } to list `which` (0 screen, 1 facing) */
static void list_append(Ctx *ctx, int which, float score, uint32_t a, uint32_t b, uint32_t obj)
{
    if (!ctx->apply) {
        HostList *L = &ctx->list[which];
        if (L->n < MAX_NODES) L->e[L->n++] = (Entry){ score, a, b, obj };
        else L->overflow = true;
        return;
    }
    {
        uint32_t hdr = ctx->self + (which ? T_LIST_FACING : T_LIST_SCREEN);
        uint32_t last = GUEST_U32(hdr + 4u), size = 0x18, node;
        node = guest_call(HEAP_ALLOC_VA, 0, g_edx, 1, &size);
        if (node) {
            GUEST_U32(node) = hdr;
            GUEST_U32(node + 4u) = last;
            GUEST_U32(node + 8u) = f2u(score);
            GUEST_U32(node + 0xCu) = a;
            GUEST_U32(node + 0x10u) = b;
            GUEST_U32(node + 0x14u) = obj;
        }
        GUEST_U32(hdr + 4u) = node;          /* as the original: even a null node */
        GUEST_U32(last) = node;
        GUEST_U32(hdr + 8u) += 1;
    }
}

/* 0x000A04E0 on the host copy: highest first, the first of equals first */
static void host_sort(HostList *L)
{
    for (int s = 0; L->n - s > 1; s++) {
        int best = s;
        for (int i = s + 1; i < L->n; i++)
            if (L->e[i].score > L->e[best].score) best = i;
        if (best != s) {
            Entry b = L->e[best];
            memmove(&L->e[s + 1], &L->e[s], (size_t)(best - s) * sizeof(Entry));
            L->e[s] = b;
        }
    }
}

/* the best object of a list after the sort, or 0 */
static uint32_t list_best(Ctx *ctx, int which)
{
    if (!ctx->apply)
        return ctx->list[which].n ? ctx->list[which].e[0].obj : 0;
    {
        uint32_t hdr = ctx->self + (which ? T_LIST_FACING : T_LIST_SCREEN);
        return GUEST_U32(hdr + 8u) ? GUEST_U32(GUEST_U32(hdr) + 0x14u) : 0;
    }
}

static float pop(void) { return (float)guest_pop_st0(); }

/* ---- 0x000A0AB0: the update ---- */
/* ---- DAH_LOCKON_TRACE: each predicted frame as one JSON line, the inputs the
 * headless port (web/headless/src/targeting.ts) is given and what the original
 * left, floats as their bits; replayed by web/headless/tools/lockon-replay.ts.
 * Runtime state only: positions, ids, flags, the clock. */
long dah_route_loop(void);   /* src/dah_route.c */

static void trace_obj(FILE *f, uint32_t self, uint32_t obj, bool full)
{
    uint32_t p = vcall(obj, 0x1C, 0, NULL), id = vcall(obj, 0x44, 0, NULL), r28, r2c;
    vcall(obj, 0x28, 0, NULL); r28 = f2u(pop());
    vcall(obj, 0x2C, 0, NULL); r2c = f2u(pop());
    fprintf(f, "{\"id\":%u,\"pos\":[%u,%u,%u],\"r28\":%u,\"r2c\":%u", id,
            GUEST_U32(p), GUEST_U32(p + 4u), GUEST_U32(p + 8u), r28, r2c);
    if (full) {
        uint32_t owner = GUEST_U32(self + T_OWNER), kind, flags = vcall(obj, 0x38, 0, NULL);
        bool accept = (vcall(owner, 0x78, 1, &obj) & 0xFFu) != 0;
        bool kindok = true, los;
        kind = guest_call(0x0004A350u, vcall(obj, 0x10, 0, NULL), g_edx, 0, NULL);
        if (kind) kindok = (guest_call(0x0008C190u, kind, g_edx, 0, NULL) & 0xFFu) != 0;
        los = (guest_call(LINE_OF_SIGHT_VA, GUEST_U32(self + T_SIGHT), g_edx, 1, &obj) & 0xFFu) != 0;
        fprintf(f, ",\"obj\":%u,\"flags\":%u,\"accept\":%d,\"kind\":%d,\"los\":%d,\"vt\":%u,\"f28\":%u,\"f2c\":%u", obj, flags, accept, kindok, los,
                GUEST_U32(obj), GUEST_U32(GUEST_U32(obj) + 0x28u), GUEST_U32(GUEST_U32(obj) + 0x2Cu));
    }
    fputc('}', f);
}

static void trace_candidates(Ctx *ctx, uint32_t vec)
{
    FILE *f = ctx->trace;
    uint32_t n = GUEST_U32(vec), d = GUEST_U32(vec + 8u);
    fprintf(f, ",\"cands\":[");
    for (uint32_t i = 0; i < n; i++) {
        if (i) fputc(',', f);
        trace_obj(f, ctx->self, GUEST_U32(d + 4u * i), true);
    }
    fputc(']', f);
}

/* the frame's inputs other than the candidates: written before the update runs */
static void trace_inputs(Ctx *ctx)
{
    FILE *f = ctx->trace;
    uint32_t self = ctx->self, chr = GUEST_U32(self + T_CHAR), owner = GUEST_U32(self + T_OWNER);
    uint32_t vp = GUEST_U32(VIEWPORT_PTR_VA), holder = GUEST_U32(chr + 0x134u), cam = holder ? GUEST_U32(holder + 0x10u) : 0;
    uint32_t sub = chr + 0x18u, p = guest_call(GUEST_U32(GUEST_U32(sub)), sub, g_edx, 0, NULL), fy, fp;
    guest_call(FACING_YAW_VA, chr, g_edx, 0, NULL); fy = f2u(pop());
    guest_call(FACING_PITCH_VA, chr, g_edx, 0, NULL); fp = f2u(pop());
    fprintf(f, "{\"loop\":%ld,\"comp\":%u,\"now\":%u,\"canTarget\":%d,\"mayLock\":%d,\"samePose\":%d,\"move\":%u",
            dah_route_loop(), self, GUEST_U32(GUEST_U32(CLOCK_PTR_VA) + 0x0Cu),
            (int)(vcall(chr, 0x114, 0, NULL) & 0xFFu) != 0, (int)(vcall(chr, 0x118, 0, NULL) & 0xFFu) != 0,
            (int)(guest_call(SAME_POSE_VA, GUEST_U32(self + T_POSE), g_edx, 0, NULL) & 0xFFu) != 0,
            guest_call(MOVE_STATE_VA, chr, g_edx, 0, NULL));
    fprintf(f, ",\"char\":[%u,%u,%u],\"facing\":[%u,%u]", GUEST_U32(p), GUEST_U32(p + 4u), GUEST_U32(p + 8u), fy, fp);
    if (owner)
        fprintf(f, ",\"owner\":{\"id\":%u,\"locking\":%u,\"config\":%u}", owner,
                *GUEST(uint8_t, owner + OWNER_LOCKING), GUEST_U32(config_of(owner) + 8u));
    fprintf(f, ",\"camera\":%s", holder ? (cam ? "{" : "null") : "\"none\"");
    if (cam)
        fprintf(f, "\"flags\":%u,\"fwd\":[%u,%u,%u],\"pos\":[%u,%u,%u]}", *GUEST(uint8_t, cam + 0x2Cu),
                GUEST_U32(cam + 0x60u), GUEST_U32(cam + 0x64u), GUEST_U32(cam + 0x68u),
                GUEST_U32(cam + 0x20u), GUEST_U32(cam + 0x24u), GUEST_U32(cam + 0x28u));
    fprintf(f, ",\"viewport\":{\"m\":[");
    for (int i = 0; i < 16; i++) fprintf(f, "%s%u", i ? "," : "", GUEST_U32(vp + 0x50u + 4u * i));
    fprintf(f, "],\"sx\":%u,\"sy\":%u,\"near\":%u,\"w\":%d,\"h\":%d}", GUEST_U32(vp + 0x100u), GUEST_U32(vp + 0x104u),
            GUEST_U32(vp + 0x108u), (int32_t)GUEST_U32(vp + 0x228u), (int32_t)GUEST_U32(vp + 0x22Cu));
    fprintf(f, ",\"before\":[");
    for (uint32_t o = T_CAM_POS; o < T_REQUEST + 4; o += 4) fprintf(f, "%s%u", o > T_CAM_POS ? "," : "", GUEST_U32(self + o));
    fputc(']', f);
    /* the objects the two TargetRefs name, as the game resolves them now */
    fprintf(f, ",\"refs\":[");
    for (int k = 0; k < 2; k++) {
        uint32_t o = ref_resolve(ctx, k ? T_CUR : T_SEL);
        if (k) fputc(',', f);
        if (o) trace_obj(f, self, o, k == 0);     /* the selection: with its line of sight */
        else fputs("null", f);
    }
    fputc(']', f);
}

/* what the original left */
static void trace_outputs(Ctx *ctx)
{
    FILE *f = ctx->trace;
    fprintf(f, ",\"after\":[");
    for (uint32_t o = T_CAM_POS; o < T_REQUEST + 4; o += 4) fprintf(f, "%s%u", o > T_CAM_POS ? "," : "", GUEST_U32(ctx->self + o));
    fprintf(f, "],\"lists\":[");
    for (int k = 0; k < 2; k++) {
        uint32_t hdr = ctx->self + (k ? T_LIST_FACING : T_LIST_SCREEN), n = GUEST_U32(hdr + 8u), node = GUEST_U32(hdr);
        fprintf(f, "%s[", k ? "," : "");
        for (uint32_t i = 0; i < n && node && node != hdr; i++, node = GUEST_U32(node))
            fprintf(f, "%s[%u,%u,%u,%u]", i ? "," : "", GUEST_U32(node + 8u), GUEST_U32(node + 0xCu),
                    GUEST_U32(node + 0x10u), vcall(GUEST_U32(node + 0x14u), 0x44, 0, NULL));
        fputc(']', f);
    }
    fprintf(f, "],\"notes\":%d}\n", ctx->notes);
}

static void update(Ctx *ctx)
{
    const uint32_t R = ctx->R, self = ctx->self, chr = CU(T_CHAR);
    const uint32_t vec = R + 0x34u;          /* the candidates: { count, capacity, data } */
    const uint32_t center = R + 0x58u, pos = R + 0x4Cu, fpos = R + 0x40u, screen = R + 0x2Cu;
    const uint32_t visible = R + 0x13u;
    uint32_t owner, cfg, cam, cam_holder, count, data;
    float W, H, range;

    /* both lists emptied */
    if (ctx->apply) {
        for (int k = 0; k < 2; k++) {
            uint32_t hdr = self + (k ? T_LIST_FACING : T_LIST_SCREEN);
            uint32_t args[3] = { R + 0x28u, GUEST_U32(hdr), hdr };
            guest_call(LIST_CLEAR_VA, hdr, g_edx, 3, args);
        }
    }

    if (!(vcall(chr, 0x114, 0, NULL) & 0xFFu)) {     /* the character cannot target now */
        set_mode(ctx, 0);
        clear_target(ctx);
        ref_set(ctx, T_CUR, 0);
        return;
    }
    owner = owner_of(ctx);
    cfg = config_of(owner);
    if (!cfg_b(cfg, C_ENABLED))
        return;

    /* the candidates around the character, half a unit up */
    W = (float)(int32_t)GUEST_U32(GUEST_U32(VIEWPORT_PTR_VA) + 0x228u);
    H = (float)(int32_t)GUEST_U32(GUEST_U32(VIEWPORT_PTR_VA) + 0x22Cu);
    GUEST_U32(R + 0x20u) = GUEST_U32(GUEST_U32(VIEWPORT_PTR_VA) + 0x228u);
    GUEST_U32(R + 0x24u) = GUEST_U32(GUEST_U32(VIEWPORT_PTR_VA) + 0x22Cu);
    {
        uint32_t size = 0x1C, sub = chr + 0x18u, p;
        GUEST_U32(vec) = 0;
        GUEST_U32(vec + 4u) = 7;
        GUEST_U32(vec + 8u) = guest_call(HEAP_ALLOC_VA, 0, g_edx, 1, &size);
        p = guest_call(GUEST_U32(GUEST_U32(sub)), sub, g_edx, 0, NULL);
        GUEST_U32(center) = GUEST_U32(p);
        GUEST_U32(center + 4u) = GUEST_U32(p + 4u);
        *GUEST(float, center + 8u) = gf(p + 8u) + gf(C_HALF);
    }
    range = cfg_f(cfg, C_RANGE);
    {
        uint32_t args[2] = { f2u(range), GUEST_U32(cfg + C_QUERY_MASK) };
        guest_call(QUERY_VA, vec, center, 2, args);
    }
    if (ctx->trace)
        trace_candidates(ctx, vec);
    cam_holder = GUEST_U32(chr + 0x134u);
    if (!cam_holder)
        goto free_candidates;
    cam = GUEST_U32(cam_holder + 0x10u);
    if (!cam || (*GUEST(uint8_t, cam + 0x2Cu) & 2u)) {
        guest_call(VECTOR_FREE_VA, vec, g_edx, 0, NULL);
        return;
    }

    /* the view: yaw from the camera's forward x, y (+ pi), pitch from its z */
    {
        uint32_t args[2] = { GUEST_U32(cam + 0x60u), GUEST_U32(cam + 0x64u) };
        guest_call(ANGLE_OF_VA, 0, g_edx, 2, args);
        CF(T_YAW) = pop() + gf(C_PI);
        args[0] = GUEST_U32(cam + 0x68u);
        guest_call(ASIN_VA, 0, g_edx, 1, args);
        CF(T_PITCH) = -pop();
        CU(T_CAM_POS) = GUEST_U32(cam + 0x20u);
        CU(T_CAM_POS + 4) = GUEST_U32(cam + 0x24u);
        CU(T_CAM_POS + 8) = GUEST_U32(cam + 0x28u);
    }

    count = GUEST_U32(vec);
    data = GUEST_U32(vec + 8u);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t obj = GUEST_U32(data + 4u * i), p;
        uint32_t args[6] = { obj, CU(T_YAW), CU(T_PITCH), 0, visible, 1 };
        *GUEST(uint8_t, visible) = 0;

        /* in view: scored by where it is on screen and how near */
        if (guest_call(FILTER_VA, self, g_edx, 6, args) & 0xFFu) {
            float sx, sy, on_screen, dist;
            uint32_t pa[2] = { screen, pos };
            p = vcall(obj, 0x1C, 0, NULL);
            GUEST_U32(pos) = GUEST_U32(p);
            GUEST_U32(pos + 4u) = GUEST_U32(p + 4u);
            GUEST_U32(pos + 8u) = GUEST_U32(p + 8u);
            guest_call(PROJECT_VA, GUEST_U32(VIEWPORT_PTR_VA), g_edx, 2, pa);
            guest_call(VEC_SUB_VA, pos, pos, 1, &(uint32_t){ center });
            sx = gf(screen);
            sy = gf(screen + 4u);
            {
                float half_w = W * gf(C_HALF), aim_y = H * gf(C_AIM_Y);
                float across = gf(C_ONE) - fabsf(half_w - sx) / W;
                float down = gf(C_ONE) - fabsf(aim_y - sy) / H;
                on_screen = (down + across) * gf(C_HALF);
            }
            guest_call(VEC_LENGTH_VA, pos, g_edx, 0, NULL);
            dist = pop() / range;
            list_append(ctx, 0,
                        (gf(C_ONE) - dist) * gf(C_W_DIST) + on_screen * gf(C_W_SCREEN),
                        f2u(sx), f2u(sy), obj);
        }

        /* in sight: also scored by the angle off the character's facing */
        if (*GUEST(uint8_t, visible)) {
            float fyaw, fpitch, ang, dist, score;
            guest_call(FACING_YAW_VA, chr, g_edx, 0, NULL);
            fyaw = pop();
            guest_call(FACING_PITCH_VA, chr, g_edx, 0, NULL);
            fpitch = pop();
            {
                uint32_t fa[6] = { obj, f2u(fyaw), f2u(fpitch), 0, visible, 1 };
                if (!(guest_call(FILTER_VA, self, g_edx, 6, fa) & 0xFFu))
                    continue;
            }
            p = vcall(obj, 0x1C, 0, NULL);
            GUEST_U32(fpos) = GUEST_U32(p);
            GUEST_U32(fpos + 4u) = GUEST_U32(p + 4u);
            GUEST_U32(fpos + 8u) = GUEST_U32(p + 8u);
            guest_call(VEC_SUB_VA, fpos, fpos, 1, &(uint32_t){ center });
            guest_call(ROTATE_Z_VA, fpos, g_edx, 1, &(uint32_t){ f2u(-fyaw) });
            {
                uint32_t xy[2] = { GUEST_U32(fpos), GUEST_U32(fpos + 4u) };
                guest_call(ANGLE_OF_VA, 0, g_edx, 2, xy);
                ang = fabsf(pop());
            }
            guest_call(VEC_LENGTH_VA, fpos, g_edx, 0, NULL);
            dist = pop() / range;
            score = (gf(C_ONE) - ang / cfg_f(cfg, C_YAW_HI)) * cfg_f(cfg, C_W_FACING_ANGLE)
                  + (gf(C_ONE) - dist) * cfg_f(cfg, C_W_FACING_DIST);
            list_append(ctx, 1, score, GUEST_U32(ZERO_VEC2_VA), GUEST_U32(ZERO_VEC2_VA + 4u), obj);
        }
    }

    if (!(vcall(chr, 0x114, 0, NULL) & 0xFFu)) {
        set_mode(ctx, 0);
        clear_target(ctx);
        goto tail;
    }

    /* locked: keep the selection while in reach, with a grace time out of it */
    if (CU(T_MODE)) {
        uint32_t held = ref_resolve(ctx, T_SEL);
        if (held) {
            uint32_t sub = chr + 0x18u;
            uint32_t cp = guest_call(GUEST_U32(GUEST_U32(sub)), sub, g_edx, 0, NULL);
            uint32_t tp = vcall(held, 0x1C, 0, NULL);
            float reach, len_sq, now;
            bool kept = false;
            guest_call(VEC_SUB_VA, R + 0x4Cu, tp, 1, &cp);
            guest_call(VEC_LENGTH_SQ_VA, R + 0x4Cu, g_edx, 0, NULL);
            len_sq = pop();
            reach = cfg_f(cfg, C_KEEP_EXTRA) + range;
            if (len_sq < reach * reach)
                kept = (guest_call(LINE_OF_SIGHT_VA, CU(T_SIGHT), g_edx, 1, &held) & 0xFFu) != 0;
            now = now_s();
            if (kept) {
                CU(T_LOST_TIME) = 0;
            } else if (CF(T_LOST_TIME) > gf(C_TINY) && now - CF(T_LOST_TIME) > cfg_f(cfg, C_GRACE)) {
                clear_target(ctx);
                goto choose;                       /* lost for longer than the grace */
            } else if (CF(T_LOST_TIME) < gf(C_TINY)) {
                CF(T_LOST_TIME) = now;             /* just lost: the grace starts */
            }

            /* the right stick flicks to the next target on that side */
            {
                bool may = cfg_b(cfg, C_FLICK_ON) && CU(T_MODE) != 2 &&
                           (cfg_b(cfg, C_FLICK_ALWAYS) || !*GUEST(uint8_t, owner_of(ctx) + OWNER_LOCKING));
                float push = fabsf(CF(T_STICK_X));
                if (now - CF(T_SEL_TIME) > cfg_f(cfg, C_FLICK_WAIT) && may && !CB(T_FLICKED)) {
                    if (push > cfg_f(cfg, C_FLICK_PUSH)) {
                        CB(T_FLICKED) = 1;
                        if (ctx->apply) {
                            uint32_t fa[4] = { f2u(-CF(T_STICK_X)), CU(T_YAW), CU(T_PITCH), vec };
                            guest_call(FLICK_VA, self, g_edx, 4, fa);
                        } else {
                            ctx->unpredictable = true;
                        }
                    }
                } else if (push < cfg_f(cfg, C_FLICK_REARM)) {
                    CB(T_FLICKED) = 0;
                }
            }
            goto tail;
        }
        clear_target(ctx);
    }

choose:
    /* not locked: select the best */
    if (ctx->apply) {
        guest_call(SORT_VA, self + T_LIST_SCREEN, g_edx, 1, &(uint32_t){ visible });
        guest_call(SORT_VA, self + T_LIST_FACING, g_edx, 1, &(uint32_t){ visible });
    } else {
        host_sort(&ctx->list[0]);
        host_sort(&ctx->list[1]);
    }
    {
        uint32_t best_screen = list_best(ctx, 0), best_facing = list_best(ctx, 1);
        uint32_t state = guest_call(MOVE_STATE_VA, chr, g_edx, 0, NULL);
        bool facing_states = !cfg_b(cfg, C_PREFER_CURRENT) &&
            (state == 0x1E || state == 0x1F || state == 0x20 || state == 0x21 || state == 0x23);
        /* in those movement states the facing list's best is selected, otherwise
         * the screen list's (falling back on the facing list's) */
        uint32_t pick = facing_states ? best_facing : (best_screen ? best_screen : best_facing);
        if (pick) {
            select_target(ctx, pick);
            if (CU(T_MODE))
                set_mode(ctx, CU(T_MODE));
        } else {
            set_mode(ctx, 0);
            clear_target(ctx);
        }
        /* the current target: always the screen list's best */
        ref_set(ctx, T_CUR, best_screen);
    }

tail:
    /* no lock yet: a pending request, or the owner locking, asks for one */
    owner = owner_of(ctx);
    if (owner && CU(T_MODE) == 0) {
        uint32_t c = config_of(owner);
        uint8_t locking = *GUEST(uint8_t, owner + OWNER_LOCKING);
        if (CB(T_REQUEST) || (cfg_b(c, C_B9) && locking))
            set_mode(ctx, 1);
        else if (cfg_b(c, C_BA) && locking)
            set_mode(ctx, 2);
    }

free_candidates:
    {
        uint32_t d = GUEST_U32(vec + 8u), args[2] = { d, d + 4u * GUEST_U32(vec) };
        guest_call(ARRAY_ERASE_VA, vec, g_edx, 2, args);
        guest_call(HEAP_FREE_VA, 0, g_edx, 1, &d);
    }
}

/* ---- glue ---- */

void sub_000A0AB0(void);
static bool predicting(void);

static unsigned long s_frames, s_bad, s_skipped, s_entries, s_selected, s_locked;

static void report(const char *what, uint32_t self, int i, uint32_t want, uint32_t got)
{
    if (s_bad < 40)
        fprintf(stderr, "[LOCKON] MISMATCH %s comp=%08X at %d: predicted %08X, original %08X\n",
                what, self, i, want, got);
}

/* compare the prediction with what the original left */
static void compare(Ctx *ctx)
{
    static const struct { uint32_t lo, hi; } spans[] = {
        { T_CAM_POS, T_CUR + 0x14 }, { T_SEL_TIME, T_STICK_X + 8 }, { T_MODE, T_MODE + 4 },
        { T_REQUEST, T_REQUEST + 1 },
    };
    const uint8_t *g = GUEST(const uint8_t, ctx->self);
    bool bad = false;
    for (unsigned s = 0; s < sizeof spans / sizeof spans[0]; s++)
        for (uint32_t o = spans[s].lo; o < spans[s].hi; o += 4) {
            uint32_t want, got;
            memcpy(&want, ctx->copy + o, 4);
            memcpy(&got, g + o, 4);
            if (spans[s].hi - o < 4) { want &= 0xFFu; got &= 0xFFu; }
            if (want != got) { report("field", ctx->self, (int)o, want, got); bad = true; }
        }
    for (int k = 0; k < 2; k++) {
        uint32_t hdr = ctx->self + (k ? T_LIST_FACING : T_LIST_SCREEN);
        uint32_t n = GUEST_U32(hdr + 8u), node = GUEST_U32(hdr);
        HostList *L = &ctx->list[k];
        if (L->overflow) continue;
        if ((int)n != L->n) { report(k ? "facing count" : "screen count", ctx->self, -1, (uint32_t)L->n, n); bad = true; continue; }
        s_entries += (unsigned long)L->n;
        for (int i = 0; i < L->n && node && node != hdr; i++, node = GUEST_U32(node)) {
            uint32_t w[4] = { f2u(L->e[i].score), L->e[i].a, L->e[i].b, L->e[i].obj };
            for (int j = 0; j < 4; j++)
                if (w[j] != GUEST_U32(node + 8u + 4u * j)) {
                    report(k ? "facing entry" : "screen entry", ctx->self, i * 4 + j, w[j], GUEST_U32(node + 8u + 4u * j));
                    bad = true;
                }
        }
    }
    if ((int32_t)GUEST_U32(ctx->self + T_SEL_ID) != -1) s_selected++;
    if (GUEST_U32(ctx->self + T_MODE)) s_locked++;
    if (bad) s_bad++;
}

/* DAH_LOCKON_DUMP=1: print each targeting config the first time it is seen,
 * the values the headless port is given (web/headless/src/targeting.ts) */
static void dump_config(uint32_t self)
{
    static uint32_t seen[16];
    static int n_seen;
    uint32_t owner = GUEST_U32(self + T_OWNER), cfg;
    if (!owner) return;
    cfg = config_of(owner);
    for (int i = 0; i < n_seen; i++) if (seen[i] == cfg) return;
    if (n_seen < 16) seen[n_seen++] = cfg;
    fprintf(stderr, "[LOCKON] config %08X owner %08X (vt %08X) bytes B8..CA:", cfg, owner, GUEST_U32(owner));
    for (uint32_t o = 0xB8; o <= 0xCA; o++) fprintf(stderr, " %02X", *GUEST(uint8_t, cfg + o));
    fprintf(stderr, "\n");
    for (uint32_t o = 0; o < 0xB8; o += 4)
        fprintf(stderr, "[LOCKON]   +%03X %08X\n", o, GUEST_U32(cfg + o));
    for (uint32_t o = 0xCC; o < 0x188; o += 4)
        fprintf(stderr, "[LOCKON]   +%03X %08X %g\n", o, GUEST_U32(cfg + o), gf(cfg + o));
}

void lockon_glue_update(void)
{
    static int dump = -1;
    if (dump < 0) dump = getenv("DAH_LOCKON_DUMP") != NULL;
    if (dump) dump_config(g_ecx);
    bool predict = predicting();
    uint32_t E = g_esp, self = g_ecx;
    Ctx *ctx = calloc(1, sizeof *ctx);
    ctx->self = self;
    ctx->R = E - 0xA0u;                       /* the frame: locals at the original's offsets, and a scratch TargetRef */
    if (!predict) {
        ctx->apply = true;
        ctx->c = GUEST(uint8_t, self);
        g_esp = ctx->R;
        update(ctx);
        g_esp = E;
        free(ctx);
        guest_return(0);
        return;
    }
    memcpy(ctx->copy, GUEST(uint8_t, self), T_SIZE);
    ctx->c = ctx->copy;
    g_esp = ctx->R;
    {
        static FILE *tf;
        static int tried;
        if (!tried) {
            const char *path = getenv("DAH_LOCKON_TRACE");
            tried = 1;
            if (path) {
                tf = fopen(path, "w");
                if (tf) {   /* the header: the trig tables and the cleared TargetRef, as the game filled them */
                    fprintf(tf, "{\"cos\":[");
                    for (int i = 0; i < 33; i++) fprintf(tf, "%s%u", i ? "," : "", GUEST_U32(0x00278B60u + 4u * i));
                    fprintf(tf, "],\"acos\":[");
                    for (int i = 0; i < 64; i++) fprintf(tf, "%s%u", i ? "," : "", GUEST_U32(0x00278A60u + 4u * i));
                    fprintf(tf, "],\"clearedRef\":[");
                    for (int i = 0; i < 5; i++) fprintf(tf, "%s%u", i ? "," : "", GUEST_U32(0x00278BECu + 4u * i));
                    fprintf(tf, "]}\n");
                }
            }
        }
        ctx->trace = tf;
    }
    if (ctx->trace)
        trace_inputs(ctx);
    update(ctx);
    g_esp = E;
    g_ecx = self;
    sub_000A0AB0();                           /* the original acts on the game */
    s_frames++;
    {   /* DAH_LOCKON_BREAK=1: negative control, the prediction's first score off by one ulp */
        static int brk = -1;
        if (brk < 0) brk = getenv("DAH_LOCKON_BREAK") != NULL;
        if (brk && ctx->list[0].n) ctx->list[0].e[0].score = u2f(f2u(ctx->list[0].e[0].score) + 1u);
    }
    if (ctx->trace) {
        if (ctx->unpredictable) fprintf(ctx->trace, ",\"skip\":1");
        trace_outputs(ctx);
    }
    if (ctx->unpredictable) s_skipped++;
    else compare(ctx);
    if (s_frames % 300 == 0)
        fprintf(stderr, "[LOCKON] predict frames=%lu mismatched=%lu skipped=%lu entries=%lu selected=%lu locked=%lu\n",
                s_frames, s_bad, s_skipped, s_entries, s_selected, s_locked);
    free(ctx);
}

/* glue for the three it drives: readable when on, the original in predict mode */
void sub_0009FFF0(void); void sub_0009FF70(void); void sub_0009FED0(void);

static bool predicting(void)
{
    static int p = -1;
    if (p < 0) p = getenv("DAH_LOCKON_PREDICT") != NULL;
    return p;
}

#define GLUE(name, orig, argbytes, body)                                   \
void name(void)                                                            \
{                                                                          \
    uint32_t E = g_esp;                                                    \
    Ctx ctx = { .self = g_ecx, .R = E - 0x100u, .apply = true };           \
    if (predicting()) { orig(); return; }                                  \
    ctx.c = GUEST(uint8_t, ctx.self);                                      \
    g_esp = ctx.R;                                                         \
    body;                                                                  \
    g_esp = E;                                                             \
    guest_return(argbytes);                                                \
}
GLUE(lockon_glue_set_mode, sub_0009FFF0, 4, set_mode(&ctx, GUEST_U32(E + 4u)))
GLUE(lockon_glue_select,   sub_0009FF70, 4, select_target(&ctx, GUEST_U32(E + 4u)))
GLUE(lockon_glue_clear,    sub_0009FED0, 0, clear_target(&ctx))

int lockon_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }
