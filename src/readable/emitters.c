/*
 * Periodic emitters: a list of entries that each post a record to a game-wide queue
 * once per period while they are being updated.
 *
 * The list is a count followed by 0x18-byte entries. An entry names its definition
 * (the period is the definition's +0x10, in seconds), an optional source object and
 * a fixed position used when there is no source, and accumulates time. When the
 * accumulated time passes the period it goes back to 0 and a record - definition,
 * position, the time that crossed the period, the source's id - is handed to the
 * queue at [0x265CAC] (0x00095EE0, which copies it).
 *
 * The jetpack's movement object keeps one such list at +0xF0, built by its
 * constructor (0x00050690 -> 0x00094F80). Opening and Active update it each frame
 * with the frame's dt; leaving Active arms it, so the next update posts at once.
 * What the queue's consumer does with a record is not read yet (issues/041).
 */
#include "readable.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    uint8_t unknown_0x00[0x10];
    float period;               /* +0x10 seconds between posts */
} EmitterDef;

typedef struct {
    uint32_t def;               /* +0x00 EmitterDef */
    uint32_t source;            /* +0x04 object the record is placed at, or 0 */
    float position[3];          /* +0x08 the place used when there is no source */
    float elapsed;              /* +0x14 time since the last post */
} Emitter;
_Static_assert(sizeof(Emitter) == 0x18, "an emitter entry is 0x18 bytes");

typedef struct {
    int32_t count;              /* +0x00 */
    Emitter entries[];          /* +0x04 */
} EmitterList;

/* what is posted: copied by the queue, so it may live on the stack */
typedef struct {
    uint32_t def;
    float position[3];
    float elapsed;              /* the accumulated time that crossed the period */
    int32_t source_id;          /* the source's +0x24, or -1 without a source */
} EmitterRecord;
_Static_assert(sizeof(EmitterRecord) == 0x18, "a posted record is 0x18 bytes");

#define EVENT_QUEUE_VA    0x00265CACu   /* the queue the records go to */
#define FN_QUEUE_POST_VA  0x00095EE0u   /* thiscall (queue) (record *), ret 4 */
#define FN_EMITTER_UPDATE_VA 0x00094180u
#define SOURCE_ID         0x24u         /* source object: its id */
#define SOURCE_PLACE      0x18u         /* source object: interface whose slot 0 gives a position */

static uint32_t entry_at(uint32_t list, int32_t i)
{
    return list + (uint32_t)offsetof(EmitterList, entries) + (uint32_t)i * (uint32_t)sizeof(Emitter);
}

static int32_t count_of(uint32_t list) { return GUEST(EmitterList, list)->count; }

/* the accumulated time this update makes; the period is compared with it before it
 * is stored as a float */
static double next_elapsed(uint32_t entry, float dt)
{
    return x87_add(dt, GUEST(Emitter, entry)->elapsed);
}

static int would_post(uint32_t entry, float dt)
{
    const Emitter *e = GUEST(Emitter, entry);
    /* strictly greater: an unordered compare does not post */
    return next_elapsed(entry, dt) > GUEST(EmitterDef, e->def)->period;
}

/*
 * 0x00094180 - add dt; past the period, start again from 0 and post a record built
 * in `scratch` (0x18 guest bytes). Returns the time that crossed the period as a
 * float bit pattern, or 0 when nothing was posted: the original leaves that value in
 * its own argument slot, which its glue reproduces.
 */
static int emitter_update(uint32_t entry, float dt, uint32_t scratch, float *posted)
{
    Emitter *e = GUEST(Emitter, entry);
    const double sum = next_elapsed(entry, dt);
    e->elapsed = (float)sum;
    if (!(sum > GUEST(EmitterDef, e->def)->period))
        return 0;

    *posted = (float)sum;
    e->elapsed = 0.0f;
    const int32_t id = e->source ? (int32_t)GUEST_U32(e->source + SOURCE_ID) : -1;
    uint32_t place = entry + (uint32_t)offsetof(Emitter, position);
    if (e->source) {
        const uint32_t iface = e->source + SOURCE_PLACE;
        place = guest_thiscall(GUEST_U32(GUEST_U32(iface)), iface, 0, NULL);
    }

    EmitterRecord *r = GUEST(EmitterRecord, scratch);
    r->def = GUEST(Emitter, entry)->def;
    memcpy(r->position, GUEST(float, place), sizeof r->position);
    r->elapsed = *posted;
    r->source_id = id;
    guest_thiscall(FN_QUEUE_POST_VA, GUEST_U32(EVENT_QUEUE_VA), 1, &scratch);
    return 1;
}

/* 0x00094A90 - update every entry of the list (the count is read again each step) */
static void emitters_update(uint32_t list, uint32_t dt_bits)
{
    for (int32_t i = 0; i < count_of(list); i++)
        guest_thiscall(FN_EMITTER_UPDATE_VA, entry_at(list, i), 1, &dt_bits);
}

/* 0x00094170 - arm an entry: the next update with any positive dt posts */
static void emitter_arm(uint32_t entry)
{
    Emitter *e = GUEST(Emitter, entry);
    e->elapsed = GUEST(EmitterDef, e->def)->period;
}

/* 0x00094AE0 - arm every entry */
static void emitters_arm(uint32_t list)
{
    for (int32_t i = 0; i < count_of(list); i++)
        emitter_arm(entry_at(list, i));
}

/* ---- glue ---- */

static float arg_float(unsigned i)
{
    const uint32_t bits = guest_arg(i);
    float f;
    memcpy(&f, &bits, 4);
    return f;
}

void emitters_glue_update_one(void)
{
    const uint32_t entry = g_ecx, slot = g_esp + 4u, saved = g_esp;
    const float dt = arg_float(0);
    float posted = 0.0f;
    g_esp = (g_esp - 0x40u) & ~0xFu;              /* room for the record */
    const int fired = emitter_update(entry, dt, g_esp, &posted);
    g_esp = saved;
    if (fired)
        *GUEST(float, slot) = posted;
    guest_return(4);
}

void emitters_glue_update(void) { emitters_update(g_ecx, guest_arg(0)); guest_return(4); }
void emitters_glue_arm_one(void) { emitter_arm(g_ecx); guest_return(0); }
void emitters_glue_arm(void) { emitters_arm(g_ecx); guest_return(0); }

/* An update that posts allocates in the queue: not declarable, so run as the
 * original. Otherwise only the accumulators change. */
int emitters_writes_update_one(GuestRange *out, int max)
{
    if (would_post(g_ecx, arg_float(0)))
        return -1;
    return add_write_range(out, max, 0, g_ecx + offsetof(Emitter, elapsed), 4u);
}

int emitters_writes_update(GuestRange *out, int max)
{
    const float dt = arg_float(0);
    int n = 0;
    for (int32_t i = 0; i < count_of(g_ecx); i++) {
        const uint32_t entry = entry_at(g_ecx, i);
        if (would_post(entry, dt))
            return -1;
        n = add_write_range(out, max, n, entry + offsetof(Emitter, elapsed), 4u);
    }
    return n;
}

int emitters_writes_arm_one(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + offsetof(Emitter, elapsed), 4u);
}

int emitters_writes_arm(GuestRange *out, int max)
{
    int n = 0;
    for (int32_t i = 0; i < count_of(g_ecx); i++)
        n = add_write_range(out, max, n, entry_at(g_ecx, i) + offsetof(Emitter, elapsed), 4u);
    return n;
}

/* ------------------------------------------------ particles: where they start and how they go */

/* 0x00121AE0 and 0x00121860 (slot +0x10 of the vtables 0x00236F7C and 0x00236F4C): place all the
 * particles of an emitter that sends them from one point, or from a ring round it. Both give each
 * particle a random velocity within the definition's spreads,
 *     speed = (1 - r1 * speed_spread) * speed         r1, r2, r3 in 0..1, in this order
 *     yaw   = (2 r2 - 1) * yaw_spread + yaw,   pitch = (2 r3 - 1) * pitch_spread + pitch
 * turned by the emitter's turn; a speed of a millionth or less gives the vector kept at
 * 0x00278BEC and draws no angles. */
#define PARTICLE_RNG_VA         0x00278A58u  /* the shared generator */
#define RNG_UNIT_VA             0x000D42C0u  /* thiscall () -> 0..1 on the x87 */
#define PARTICLE_STILL_VA       0x00278BECu  /* three floats the game sets up when it starts */
#define POINT_SPEED_LEAST_VA    0x00236F6Cu  /* 1e-6f */
#define RING_SPEED_LEAST_VA     0x00236F3Cu  /* 1e-6f */
#define FULL_TURN_VA            0x0022897Cu  /* 2 pi */
#define DIRECTION_VECTOR_VA     0x0010EF50u  /* registers: out; (yaw, pitch, length) */
#define ROTATE_BY_TURN_VA       0x000D5D30u  /* registers: out, v; (quaternion) */
#define PARTICLE_VEC3_ADD_VA    0x000D4770u  /* registers: out, a; (b) */
#define PARTICLE_VEC3_ADD_TO_VA 0x000D47B0u  /* registers: v, a: v += a */
#define TURN_PRODUCT_VA         0x000D5A00u  /* registers: out, a; (b) */
#define TURN_ABOUT_AXIS_VA      0x000D55D0u  /* registers: out, axis; (angle) */
#define FAST_SIN_VA             0x000D44D0u  /* (angle), on the x87 */
#define FAST_COS_VA             0x000D4420u  /* (angle), on the x87 */
#define PARTICLES_IN_WORLD      0x10000u     /* the definition's place and turn are the world's */

typedef struct { float x, y, z; } ParticleVec3;
typedef struct { float x, y, z, w; } ParticleTurn;
typedef struct {
    uint8_t      unknown_0x00[0x0C];
    uint32_t     flags;          /* +0x0C */
    uint8_t      unknown_0x10[8];
    ParticleVec3 place;          /* +0x18 */
    ParticleTurn turn;           /* +0x24 */
    float        speed, speed_spread;    /* +0x34 */
    float        yaw, yaw_spread;        /* +0x3C */
    float        pitch, pitch_spread;    /* +0x44 */
    uint32_t     unknown_0x4C;
    float        radius;         /* +0x50  of the ring */
} ParticleShape;
_Static_assert(offsetof(ParticleShape, turn) == 0x24, "ParticleShape layout");
_Static_assert(offsetof(ParticleShape, radius) == 0x50, "ParticleShape layout");
typedef struct {
    uint8_t      unknown_0x00[0xE0];
    ParticleVec3 place;          /* +0xE0 */
    ParticleTurn turn;           /* +0xEC */
} ParticleOwner;
_Static_assert(offsetof(ParticleOwner, turn) == 0xEC, "ParticleOwner layout");
typedef struct {
    ParticleVec3 velocity;       /* +0x00 */
    ParticleVec3 place;          /* +0x0C */
    ParticleTurn turn;           /* +0x18 */
    uint32_t     next;           /* +0x28  Particle * */
} Particle;
_Static_assert(offsetof(Particle, next) == 0x28, "Particle layout");
typedef struct {
    uint32_t vtable;
    uint32_t owner;              /* +0x04  ParticleOwner * */
    uint32_t shape;              /* +0x08  ParticleShape * */
    uint8_t  unknown_0x0C[0x20];
    uint32_t first;              /* +0x2C  Particle * */
    uint32_t current;            /* +0x30  the one being placed; 0 when done */
    uint8_t  unknown_0x34[8];
    int32_t  count;              /* +0x3C */
} ParticleEmitter;
_Static_assert(offsetof(ParticleEmitter, first) == 0x2C, "ParticleEmitter layout");
_Static_assert(offsetof(ParticleEmitter, count) == 0x3C, "ParticleEmitter layout");

/* The vectors both keep while they work, in the original's frame; the ring uses them all. */
typedef struct {
    ParticleVec3 place;          /* the emitter's, in the world */
    ParticleVec3 on_ring, axis;
    ParticleVec3 direction;
    ParticleTurn turn;           /* the emitter's, in the world */
    ParticleTurn along_ring;
} RingScratch;
typedef struct { ParticleVec3 place, direction; ParticleTurn turn; } PointScratch;
_Static_assert(sizeof(RingScratch) == 0x50, "RingScratch size");
_Static_assert(sizeof(PointScratch) == 0x28, "PointScratch size");

/* The shape's place and turn, taken through the owner's unless they are the world's already. */
static void emitter_to_world(const ParticleEmitter *e, uint32_t place_va, uint32_t turn_va)
{
    const ParticleShape *shape = GUEST(const ParticleShape, e->shape);
    if (shape->flags & PARTICLES_IN_WORLD) {
        *GUEST(ParticleVec3, place_va) = shape->place;
        *GUEST(ParticleTurn, turn_va) = shape->turn;
        return;
    }
    const uint32_t owner_place = e->owner + (uint32_t)offsetof(ParticleOwner, place);
    const uint32_t owner_turn = e->owner + (uint32_t)offsetof(ParticleOwner, turn);
    const uint32_t shape_turn = e->shape + (uint32_t)offsetof(ParticleShape, turn);
    guest_call(ROTATE_BY_TURN_VA, place_va, e->shape + (uint32_t)offsetof(ParticleShape, place), 1, &owner_turn);
    guest_call(PARTICLE_VEC3_ADD_VA, place_va, place_va, 1, &owner_place);
    guest_call(TURN_PRODUCT_VA, turn_va, owner_turn, 1, &shape_turn);
}

static double particle_random(void)
{
    guest_thiscall(RNG_UNIT_VA, PARTICLE_RNG_VA, 0, NULL);
    return guest_pop_st0();
}

static float angle_within(float middle, float spread)
{
    const double r = particle_random();
    return (float)x87_add(x87_mul(x87_sub(x87_add(r, r), 1.0), spread), middle);
}

static void particle_set_velocity(uint32_t particle_va, const ParticleShape *shape, uint32_t least_va,
                                  uint32_t direction_va, uint32_t turn_va)
{
    const float speed = (float)x87_mul(x87_sub(1.0, x87_mul(particle_random(), shape->speed_spread)), shape->speed);
    if (!(speed > *GUEST(const float, least_va))) {
        GUEST(Particle, particle_va)->velocity = *GUEST(const ParticleVec3, PARTICLE_STILL_VA);
        return;
    }
    float polar[3];
    uint32_t args[3];
    polar[0] = angle_within(shape->yaw, shape->yaw_spread);
    polar[1] = angle_within(shape->pitch, shape->pitch_spread);
    polar[2] = speed;
    memcpy(args, polar, sizeof args);
    guest_call(DIRECTION_VECTOR_VA, direction_va, 0, 3, args);
    guest_call(ROTATE_BY_TURN_VA, particle_va, direction_va, 1, &turn_va);
}

/* 0x00121AE0: from the point: every particle at the emitter's place, turned as it is. */
static void particles_start_at_point(uint32_t emitter_va, uint32_t scratch_va)
{
    ParticleEmitter *e = GUEST(ParticleEmitter, emitter_va);
    const PointScratch *scratch = GUEST(const PointScratch, scratch_va);
    const uint32_t direction = scratch_va + (uint32_t)offsetof(PointScratch, direction);
    const uint32_t turn = scratch_va + (uint32_t)offsetof(PointScratch, turn);
    emitter_to_world(e, scratch_va, turn);
    for (e->current = e->first; e->current; e->current = GUEST(const Particle, e->current)->next) {
        Particle *particle = GUEST(Particle, e->current);
        particle_set_velocity(e->current, GUEST(const ParticleShape, e->shape), POINT_SPEED_LEAST_VA, direction, turn);
        particle->place = scratch->place;
        particle->turn = scratch->turn;
    }
}

static float ring_part(uint32_t function_va, float angle, float radius)
{
    uint32_t bits;
    memcpy(&bits, &angle, sizeof bits);
    guest_call(function_va, 0, 0, 1, &bits);
    return (float)x87_mul(guest_pop_st0(), radius);
}

/* One particle of the ring, at `angle`:
 *     place = emitter's place + (cos a * radius, sin a * radius, 0) turned by the emitter
 *     turn  = emitter's turn (x) a turn by a about the z axis */
static void particle_place_on_ring(uint32_t particle_va, uint32_t shape_va, float angle, uint32_t scratch_va)
{
    const ParticleShape *shape = GUEST(const ParticleShape, shape_va);
    RingScratch *scratch = GUEST(RingScratch, scratch_va);
    const uint32_t on_ring = scratch_va + (uint32_t)offsetof(RingScratch, on_ring);
    const uint32_t axis = scratch_va + (uint32_t)offsetof(RingScratch, axis);
    const uint32_t turn = scratch_va + (uint32_t)offsetof(RingScratch, turn);
    const uint32_t along_ring = scratch_va + (uint32_t)offsetof(RingScratch, along_ring);
    const uint32_t place = particle_va + (uint32_t)offsetof(Particle, place);
    uint32_t bits;

    scratch->on_ring.y = ring_part(FAST_SIN_VA, angle, shape->radius);
    scratch->on_ring.x = ring_part(FAST_COS_VA, angle, shape->radius);
    scratch->on_ring.z = 0.0f;
    guest_call(ROTATE_BY_TURN_VA, place, on_ring, 1, &turn);
    guest_call(PARTICLE_VEC3_ADD_TO_VA, place, scratch_va, 0, NULL);
    particle_set_velocity(particle_va, shape, RING_SPEED_LEAST_VA,
                          scratch_va + (uint32_t)offsetof(RingScratch, direction), turn);
    scratch->axis = (ParticleVec3){ 0.0f, 0.0f, 1.0f };
    memcpy(&bits, &angle, sizeof bits);
    guest_call(TURN_ABOUT_AXIS_VA, along_ring, axis, 1, &bits);
    guest_call(TURN_PRODUCT_VA, particle_va + (uint32_t)offsetof(Particle, turn), turn, 1, &along_ring);
}

/* 0x00121860: from the ring, spread evenly: the angle goes up by 2 pi / count. */
static void particles_start_on_ring(uint32_t emitter_va, uint32_t scratch_va)
{
    ParticleEmitter *e = GUEST(ParticleEmitter, emitter_va);
    emitter_to_world(e, scratch_va, scratch_va + (uint32_t)offsetof(RingScratch, turn));
    const float step = (float)x87_div(*GUEST(const float, FULL_TURN_VA), e->count);
    float angle = 0.0f;
    for (e->current = e->first; e->current; e->current = GUEST(const Particle, e->current)->next) {
        particle_place_on_ring(e->current, e->shape, angle, scratch_va);
        angle = (float)x87_add(angle, step);
    }
}

/* Both: thiscall, no arguments; plain ret; slots called without a use of a result. The point's
 * frame is 0x34 bytes and three saved registers, its vectors from 0x18 up; the ring's is 0x68
 * bytes and three, one more inside the loop, which is where its frame is taken to be here: its
 * vectors are from 0x28 up. */
void emitters_glue_particles_start_at_point(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x40u;
    particles_start_at_point(g_ecx, entry - (uint32_t)sizeof(PointScratch));
    g_esp = entry;
    guest_return(0);
}

void emitters_glue_particles_start_on_ring(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x78u;
    particles_start_on_ring(g_ecx, entry - (uint32_t)sizeof(RingScratch));
    g_esp = entry;
    guest_return(0);
}

/* The place in the list, the generator, and each particle up to its link. */
int emitters_writes_particles_start(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ParticleEmitter, current), sizeof(uint32_t));
    n = add_write_range(out, max, n, PARTICLE_RNG_VA, sizeof(uint32_t));
    for (uint32_t p = GUEST(const ParticleEmitter, g_ecx)->first; p && n >= 0; p = GUEST(const Particle, p)->next)
        n = add_write_range(out, max, n, p, (uint32_t)offsetof(Particle, next));
    return n;
}

/* 0x0011F100: how many of `wanted` particles an emitter makes, by how far it is from the viewer.
 * With d = distance - near:   none when d > range;   all when d <= 0 (or not a number);
 * in between the emitter's share is (range - d) / near (as written: not / range) and only whole
 * particles saved up so far are made: n = the whole part of `saved`, which keeps the rest. */
#define VIEWER_GLOBAL_VA        0x00250E60u
#define PARTICLE_DISTANCE_VA    0x000D4EF0u  /* registers: a, b; on the x87 */
#define WHOLE_PART_VA           0x00139AF0u  /* the x87's top, popped -> integer */
typedef struct { uint8_t unknown_0x00[0xEC]; uint32_t view; } ViewerGlobals;                /* +0xEC */
typedef struct { uint8_t unknown_0x00[0x20]; ParticleVec3 place; } ParticleView;            /* +0x20 */
typedef struct { uint8_t unknown_0x00[0x11C]; float near_distance, range; } StreamDef;      /* +0x11C */
typedef struct {
    uint8_t      unknown_0x00[0x18];
    uint32_t     def;            /* +0x18  StreamDef * */
    uint8_t      unknown_0x1C[0x24];
    ParticleVec3 place;          /* +0x40 */
    uint8_t      unknown_0x4C[0xD4];
    float        share;          /* +0x120 */
    uint32_t     unknown_0x124;
    float        saved;          /* +0x128 */
} ParticleStream;
_Static_assert(offsetof(ViewerGlobals, view) == 0xEC, "ViewerGlobals layout");
_Static_assert(offsetof(StreamDef, range) == 0x120, "StreamDef layout");
_Static_assert(offsetof(ParticleStream, place) == 0x40, "ParticleStream layout");
_Static_assert(offsetof(ParticleStream, share) == 0x120, "ParticleStream layout");
_Static_assert(offsetof(ParticleStream, saved) == 0x128, "ParticleStream layout");

static int32_t particle_stream_count(uint32_t stream_va, int32_t wanted)
{
    ParticleStream *stream = GUEST(ParticleStream, stream_va);
    const StreamDef *def = GUEST(const StreamDef, stream->def);
    const uint32_t view = GUEST(const ViewerGlobals, GUEST_U32(VIEWER_GLOBAL_VA))->view;
    guest_call(PARTICLE_DISTANCE_VA, stream_va + (uint32_t)offsetof(ParticleStream, place),
               view + (uint32_t)offsetof(ParticleView, place), 0, NULL);
    const float d = (float)x87_sub(guest_pop_st0(), def->near_distance);
    if (d > def->range)
        return 0;
    stream->share = 1.0f;
    if (!(d > 0.0f))
        return wanted;
    stream->share = (float)x87_div(x87_sub(def->range, d), def->near_distance);
    int32_t whole = 0;
    if (stream->saved >= 1.0f) {
        guest_push_st0(stream->saved);
        whole = (int32_t)guest_call(WHOLE_PART_VA, 0, 0, 0, NULL);
        stream->saved = (float)x87_sub(stream->saved, whole);
    }
    return wanted <= whole ? wanted : whole;
}

/* thiscall (wanted); ret 4; a local and one saved register */
void emitters_glue_particle_stream_count(void)
{
    const uint32_t entry = g_esp;
    const int32_t wanted = (int32_t)guest_arg(0);
    g_esp = entry - 8u;
    g_eax = (uint32_t)particle_stream_count(g_ecx, wanted);
    g_esp = entry;
    guest_return(4);
}

int emitters_writes_particle_stream_count(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ParticleStream, share), sizeof(float));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(ParticleStream, saved), sizeof(float));
}
