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

#include <stdbool.h>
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

/* ------------------------------------------------ particles: making them and moving them */

/* An effect's particles are on a list (two links each, by number) in one of two pools: [0x00283738]
 * for the ones drawn as squares, [0x00285910] for the ones drawn as solid models. What moves is the
 * same in both (LiveParticle); beside it, at the same number, is how it looks (QuadLook or
 * SolidLook). The list is cut into groups with a bounding sphere each, which is what the drawing
 * (0x000F1B00, 0x000F5F10) tests against the view. */
#define QUAD_PARTICLES_GLOBAL_VA  0x00283738u
#define SOLID_PARTICLES_GLOBAL_VA 0x00285910u
#define POOL_TAKE_VA              0x0011E430u  /* thiscall (owner, first *, last *) -> number, or -1 */
#define POOL_GIVE_BACK_VA         0x0011E4D0u  /* thiscall (number, first *, last *) */
#define CURVE_AT_VA               0x000CE130u  /* thiscall (time, out float *, first key) */
#define COLOUR_TRACK_AT_VA        0x000CDB80u  /* thiscall (time, out vector *, first key) */
#define STREAM_COUNT_VA           0x0011F100u  /* thiscall (wanted) -> how many to make */
#define RNG_NEXT_VA               0x000D4270u  /* thiscall () -> the new state */
#define CEILING_VA                0x000D41C0u  /* (float), on the x87 */
#define CHOP_VA                   0x000D4080u  /* (float) -> integer towards zero */
#define CHOP_SCRATCH_VA           0x00278A54u  /* where that one keeps the control word */
#define EFFECT_ABS_VA             0x000D41A0u  /* (float), on the x87 */
#define EFFECT_SQRT_VA            0x000D4160u  /* (float), on the x87 */
#define EFFECT_VEC4_SCALE_VA      0x000D4A50u  /* registers: out, v; (float) */
#define EFFECT_VEC3_SCALE_VA      0x000D4A10u  /* registers: out, v; (float) */
#define EFFECT_VEC3_SCALE_BY_VA   0x000D4A90u  /* thiscall in place; (float) */
#define EFFECT_VEC3_ADD_SCALED_VA 0x000D4B10u  /* registers: sum, v; (float) */
#define EFFECT_VEC3_SUB_VA        0x000D4820u  /* registers: out, a; (b): out = a - b */
#define EFFECT_VEC3_LENGTH_VA     0x000D4E40u  /* thiscall, on the x87 */
#define EFFECT_VEC3_NORMALIZE_VA  0x000D5010u  /* thiscall in place */
#define EFFECT_VEC3_CROSS_VA      0x000D5070u  /* registers: out, a; (b) */
#define EFFECT_VEC3_MIN_VA        0x000D50D0u  /* registers: out, a; (b) */
#define EFFECT_VEC3_MAX_VA        0x000D5120u  /* registers: out, a; (b) */
#define EFFECT_TURN_NORMALIZE_VA  0x000D5CC0u  /* thiscall in place */
#define EFFECT_TRANSFORM_POINT_VA 0x000D68C0u  /* registers: out, v; (matrix) */
#define EFFECT_INVERSE_RIGID_VA   0x000D69B0u  /* registers: out, matrix */
#define EFFECT_LEAST_VA           0x00236E40u  /* 1e-6f */
#define EFFECT_NEARLY_LEVEL_VA    0x00226E38u  /* 0.01f */
#define DRAG_BALL_CLASS_VA        0x00236EB0u  /* vtable: the pushing class that keeps a direction */
#define PLAIN_PUSH_CLASS_VA       0x00236ECCu  /* vtable: the one that does not */
#define EFFECT_BOX_START          65536.0f

/* A value less a random part of it: (1 - r * spread) * value. */
typedef struct { float value, spread; } EffectSpread;
typedef struct { uint32_t keys; int32_t count; } EffectCurve;

typedef struct {
    uint8_t      unknown_0x000[0xB8];
    uint32_t     flags;          /* +0x0B8  PARTICLES_IN_WORLD (here: places are the node's own) */
    int32_t      count;          /* +0x0BC  particles at most */
    uint32_t     unknown_0x0C0;
    EffectSpread speed;          /* +0x0C4 */
    float        yaw, yaw_spread;        /* +0x0CC */
    float        pitch, pitch_spread;    /* +0x0D4 */
    uint8_t      unknown_0x0DC[8];
    EffectSpread life;           /* +0x0E4  seconds */
    float        inherited;      /* +0x0EC  how much of its owner's velocity a particle starts with */
    float        size;           /* +0x0F0  the largest a particle gets: kept clear round a group */
    EffectCurve  alpha;          /* +0x0F4  these four by the part of its life gone, 0 to 1 */
    EffectCurve  colour;         /* +0x0FC */
    EffectCurve  size_curve;     /* +0x104 */
    uint8_t      unknown_0x10C[8];
    EffectSpread scale;          /* +0x114 */
    uint8_t      unknown_0x11C[8];
    EffectSpread sway;           /* +0x124  squares only, down to rows */
    EffectSpread sway_time;      /* +0x12C  seconds there and back */
    EffectSpread turn_time;      /* +0x134  seconds for a full turn; 0: it does not turn */
    EffectSpread angle;          /* +0x13C */
    float        pictures_time;  /* +0x144  seconds for all the pictures of the texture */
    uint32_t     unknown_0x148;
    int16_t      columns, rows;  /* +0x14C  pictures in the texture */
    uint8_t      unknown_0x150[0x18];
    EffectCurve  glow;           /* +0x168  solid ones only */
} EffectDef;
_Static_assert(offsetof(EffectDef, speed) == 0x0C4, "EffectDef layout");
_Static_assert(offsetof(EffectDef, life) == 0x0E4, "EffectDef layout");
_Static_assert(offsetof(EffectDef, alpha) == 0x0F4, "EffectDef layout");
_Static_assert(offsetof(EffectDef, scale) == 0x114, "EffectDef layout");
_Static_assert(offsetof(EffectDef, sway) == 0x124, "EffectDef layout");
_Static_assert(offsetof(EffectDef, columns) == 0x14C, "EffectDef layout");
_Static_assert(offsetof(EffectDef, glow) == 0x168, "EffectDef layout");

typedef struct { float x, y, z, radius; } EffectSphere;
typedef struct {
    EffectSphere bounds;         /* +0x00 */
    int16_t      first, last;    /* +0x10  numbers of particles; first is -1 in an unused group */
    int16_t      count;          /* +0x14 */
    uint8_t      unknown_0x16[2];
} EffectGroup;
_Static_assert(sizeof(EffectGroup) == 0x18, "EffectGroup layout");

typedef struct { float red, green, blue, alpha; } EffectColour;
typedef struct {
    uint8_t      unknown_0x00[8];
    ParticleVec3 colour_offset;  /* +0x08 */
    uint8_t      unknown_0x14[0x0C];
    EffectColour colour_scale;   /* +0x20 */
    uint8_t      unknown_0x30[0x10];
    uint32_t     pool;           /* +0x40  EffectPool * */
    uint8_t      unknown_0x44[0x4C];
    uint32_t     groups;         /* +0x90  EffectGroup[] */
    uint32_t     unknown_0x94;
    int16_t      first, last;    /* +0x98  its particles, oldest first */
    int16_t      alive;          /* +0x9C */
    uint8_t      blended;        /* +0x9E  some particle is see-through */
    uint8_t      group_count;    /* +0x9F */
} EffectCloud;
_Static_assert(offsetof(EffectCloud, colour_scale) == 0x20, "EffectCloud layout");
_Static_assert(offsetof(EffectCloud, pool) == 0x40, "EffectCloud layout");
_Static_assert(offsetof(EffectCloud, groups) == 0x90, "EffectCloud layout");
_Static_assert(offsetof(EffectCloud, group_count) == 0x9F, "EffectCloud layout");

typedef struct {
    EffectColour colour;         /* +0x00 */
    ParticleVec3 place;          /* +0x10 */
    ParticleVec3 velocity;       /* +0x1C */
    float        life, age;      /* +0x28  seconds */
    uint32_t     owner;          /* +0x30 */
    int16_t      next, previous; /* +0x34 */
} LiveParticle;
_Static_assert(offsetof(LiveParticle, life) == 0x28, "LiveParticle layout");
_Static_assert(sizeof(LiveParticle) == 0x38, "LiveParticle layout");

typedef struct {
    ParticleVec3 path;           /* +0x00  where it is before the swaying is added */
    ParticleVec3 side, up;       /* +0x0C  across its way: it sways along both at once */
    float        size;           /* +0x24 */
    float        scale;          /* +0x28 */
    float        angle, turning; /* +0x2C  radians; a second */
    float        sway, sway_time;        /* +0x34 */
    int16_t      column, row;    /* +0x3C  its picture */
} QuadLook;
_Static_assert(offsetof(QuadLook, size) == 0x24, "QuadLook layout");
_Static_assert(sizeof(QuadLook) == 0x40, "QuadLook layout");

typedef struct {
    ParticleTurn turn;           /* +0x00 */
    ParticleTurn turning;        /* +0x10  added each step, whatever its length (kept) */
    ParticleVec3 glow;           /* +0x20 */
    float        scale;          /* +0x2C */
    float        size;           /* +0x30 */
} SolidLook;
_Static_assert(sizeof(SolidLook) == 0x34, "SolidLook layout");

typedef struct {
    uint32_t unknown_0x00;
    uint32_t particles;          /* +0x04  LiveParticle[] */
    uint32_t unknown_0x08;
    int16_t  free_count, free;   /* +0x0C  the free ones: how many, and the first on their list */
    uint32_t looks;              /* +0x10  QuadLook[] or SolidLook[] */
} EffectPool;
_Static_assert(offsetof(EffectPool, looks) == 0x10, "EffectPool layout");

typedef struct { uint8_t unknown_0x00[0x50]; float radius; } EffectModelBounds;                      /* +0x50 */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t bounds; } EffectModel;                         /* +0x14 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t model; } EffectModelHolder;                    /* +0x18 */
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t holder; } EffectNodeModel;                     /* +0x28 */
_Static_assert(offsetof(EffectModelBounds, radius) == 0x50, "EffectModelBounds layout");

enum { EFFECT_NODE_BOUNDS_MOVED = 0x04, EFFECT_NODE_INVERSE_STALE = 0x10 };
enum { STREAM_AIMED_IN_WORLD = 0x2000 };       /* the angles are the world's, not the source's */
/* One stream of particles: the same object as ParticleStream above, with its scene node (+0x20)
 * written out. */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x004[0x0C];
    uint32_t emitter;            /* +0x010  ParticleEmitter * */
    uint32_t cloud;              /* +0x014  EffectCloud * */
    uint32_t def;                /* +0x018  EffectDef * */
    uint8_t  unknown_0x01C[0x1C];
    uint32_t node_model;         /* +0x038  EffectNodeModel * */
    uint8_t  unknown_0x03C[0x10];
    uint32_t node_flags;         /* +0x04C  EFFECT_NODE_... */
    uint8_t  unknown_0x050[0x20];
    float    world[4][4];        /* +0x070 */
    float    inverse_world[4][4];        /* +0x0B0 */
    uint8_t  unknown_0x0F0[0x20];
    uint32_t pushing;            /* +0x110  EffectPushing *, or 0 */
    uint8_t  unknown_0x114[8];
    uint32_t flags;              /* +0x11C  STREAM_... */
    float    share;              /* +0x120 */
    uint8_t  unknown_0x124[0x0C];
    int32_t  source_number;      /* +0x130  which of the emitter's places comes next */
} EffectStream;
_Static_assert(offsetof(EffectStream, node_flags) == 0x04C, "EffectStream layout");
_Static_assert(offsetof(EffectStream, world) == 0x070, "EffectStream layout");
_Static_assert(offsetof(EffectStream, pushing) == 0x110, "EffectStream layout");
_Static_assert(offsetof(EffectStream, share) == 0x120, "EffectStream layout");
_Static_assert(offsetof(EffectStream, source_number) == 0x130, "EffectStream layout");

/* Something that changes the particles' velocities (0x001173B0 makes the two classes there are). */
typedef struct {
    uint32_t     vtable;         /* +0x0C there: (dt, velocity, place, 0) */
    uint32_t     unknown_0x04;
    ParticleVec3 direction;      /* +0x08  only in the class DRAG_BALL_CLASS_VA; it works in it */
} EffectPushing;
typedef struct { uint32_t unknown_0x00[3], push; } EffectPushingClass;
_Static_assert(offsetof(EffectPushing, direction) == 0x08, "EffectPushing layout");

/* What the emitter belongs to: ParticleOwner above, with the fields read here. */
typedef struct {
    uint8_t      unknown_0x00[0x14];
    uint32_t     brightness;     /* +0x14  three pointers from a factor for the colour, or 0 */
    float        size;           /* +0x18 */
    uint8_t      unknown_0x1C[0x44];
    EffectColour colour_scale;   /* +0x60 */
    uint8_t      unknown_0x70[0x64];
    ParticleVec3 velocity;       /* +0xD4 */
    uint8_t      unknown_0xE0[0x1C];
    ParticleVec3 colour_offset;  /* +0xFC */
} EffectOwner;
_Static_assert(offsetof(EffectOwner, colour_scale) == 0x60, "EffectOwner layout");
_Static_assert(offsetof(EffectOwner, velocity) == 0xD4, "EffectOwner layout");
_Static_assert(offsetof(EffectOwner, colour_offset) == 0xFC, "EffectOwner layout");
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t state; } EffectLamp;                           /* +0x1C */
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t factor; } EffectLampState;                     /* +0x2C, float bits */

/* The originals' locals, at their own addresses. */
typedef struct {
    uint8_t      unknown_0x00[0x28];
    float        size;           /* +0x28 */
    uint8_t      unknown_0x2C[0x10];
    ParticleVec3 high, low;      /* +0x3C  of the group being filled */
    ParticleVec3 place;          /* +0x54 */
    uint8_t      unknown_0x60[8];
    EffectColour colour_scale;   /* +0x68 */
    ParticleVec3 work;           /* +0x78 */
    uint8_t      unknown_0x84[0x18];
} QuadStepFrame;
_Static_assert(offsetof(QuadStepFrame, colour_scale) == 0x68, "QuadStepFrame layout");
_Static_assert(sizeof(QuadStepFrame) == 0x9C, "QuadStepFrame layout");
typedef struct {
    uint8_t      unknown_0x00[0x2C];
    float        size;           /* +0x2C */
    uint8_t      unknown_0x30[0x14];
    ParticleVec3 high, low;      /* +0x44 */
    ParticleVec3 from, to;       /* +0x5C  the box round one particle */
    ParticleVec3 work;           /* +0x74 */
    uint8_t      unknown_0x80[4];
} SolidStepFrame;
_Static_assert(offsetof(SolidStepFrame, work) == 0x74, "SolidStepFrame layout");
_Static_assert(sizeof(SolidStepFrame) == 0x84, "SolidStepFrame layout");
typedef struct {
    uint8_t      unknown_0x00[0x2C];
    ParticleVec3 side;           /* +0x2C */
    ParticleVec3 way;            /* +0x38 */
    ParticleVec3 direction;      /* +0x44  in the world */
    ParticleVec3 aimed;          /* +0x50  as the angles give it */
    ParticleVec3 up;             /* +0x5C */
} QuadMakeFrame;
_Static_assert(sizeof(QuadMakeFrame) == 0x68, "QuadMakeFrame layout");
#define EFFECT_LOCAL(type, frame_va, name) ((frame_va) + (uint32_t)offsetof(type, name))

static uint32_t effect_float_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

static void effect_add_scaled(uint32_t sum_va, uint32_t vector_va, float factor)
{
    const uint32_t bits = effect_float_bits(factor);
    guest_call(EFFECT_VEC3_ADD_SCALED_VA, sum_va, vector_va, 1, &bits);
}

static double effect_scalar(uint32_t function_va, float value)
{
    const uint32_t bits = effect_float_bits(value);
    guest_thiscall(function_va, bits, 1, &bits);
    return guest_pop_st0();
}

/* a curve or a track of the definition, where its particle is in its life */
static void effect_curve_at(uint32_t function_va, uint32_t curve_va, float part, uint32_t out_va)
{
    const uint32_t arguments[3] = { effect_float_bits(part), out_va, 1 };
    guest_thiscall(function_va, curve_va, 3, arguments);
}

/* ---- the groups */

/* The group being filled, and where the box round its particles is kept. */
typedef struct { uint32_t cloud_va, low_va, high_va, work_va; int32_t index; } EffectGrouping;

static uint32_t effect_group_va(uint32_t cloud_va, int32_t index)
{
    return GUEST(const EffectCloud, cloud_va)->groups + (uint32_t)index * (uint32_t)sizeof(EffectGroup);
}

/* The sphere round a full group: half way between the corners of the box, and
 *     radius = |low - high| / 2 + margin */
static void effect_group_close(const EffectGrouping *g, float margin)
{
    const uint32_t group_va = effect_group_va(g->cloud_va, g->index), half = effect_float_bits(0.5f);
    double length;
    guest_call(PARTICLE_VEC3_ADD_VA, group_va, g->low_va, 1, &g->high_va);
    guest_thiscall(EFFECT_VEC3_SCALE_BY_VA, group_va, 1, &half);
    guest_call(EFFECT_VEC3_SUB_VA, g->work_va, g->low_va, 1, &g->high_va);
    guest_thiscall(EFFECT_VEC3_LENGTH_VA, g->work_va, 0, NULL);
    length = guest_pop_st0();
    GUEST(EffectGroup, group_va)->bounds.radius = (float)x87_add(x87_mul(length, 0.5), margin);
}

/* On to the next group, which starts at this particle. */
static void effect_group_next(EffectGrouping *g, int16_t number, float margin)
{
    EffectGroup *group;
    if (g->index >= 0)
        effect_group_close(g, margin);
    g->index++;
    group = GUEST(EffectGroup, effect_group_va(g->cloud_va, g->index));
    group->first = number;
    group->count = 0;
    *GUEST(ParticleVec3, g->low_va) = (ParticleVec3){ EFFECT_BOX_START, EFFECT_BOX_START, EFFECT_BOX_START };
    *GUEST(ParticleVec3, g->high_va) = (ParticleVec3){ -EFFECT_BOX_START, -EFFECT_BOX_START, -EFFECT_BOX_START };
}

static void effect_group_add(const EffectGrouping *g, int16_t number, uint32_t from_va, uint32_t to_va)
{
    EffectGroup *group = GUEST(EffectGroup, effect_group_va(g->cloud_va, g->index));
    group->last = number;
    group->count++;
    guest_call(EFFECT_VEC3_MIN_VA, g->low_va, g->low_va, 1, &from_va);
    guest_call(EFFECT_VEC3_MAX_VA, g->high_va, g->high_va, 1, &to_va);
}

/* The spheres of the groups in use, from the world into the node's space; the radius goes by the
 * length of the matrix's first row. */
static void effect_groups_to_node(uint32_t stream_va, uint32_t cloud_va, int32_t used, uint32_t work_va)
{
    EffectStream *stream = GUEST(EffectStream, stream_va);
    const uint32_t inverse_va = stream_va + (uint32_t)offsetof(EffectStream, inverse_world);
    const float *row = stream->inverse_world[0];

    if (stream->node_flags & EFFECT_NODE_INVERSE_STALE) {
        guest_call(EFFECT_INVERSE_RIGID_VA, inverse_va, stream_va + (uint32_t)offsetof(EffectStream, world), 0, NULL);
        stream->node_flags &= ~(uint32_t)EFFECT_NODE_INVERSE_STALE;
    }
    for (int32_t i = 0; i < used; i++) {
        const uint32_t group_va = effect_group_va(cloud_va, i);
        EffectSphere *bounds = &GUEST(EffectGroup, group_va)->bounds;
        const double square = x87_add(x87_add(x87_mul(row[0], row[0]), x87_mul(row[1], row[1])), x87_mul(row[2], row[2]));
        const float radius = (float)x87_mul(effect_scalar(EFFECT_SQRT_VA, (float)square), bounds->radius);
        const ParticleVec3 *moved = GUEST(const ParticleVec3, work_va);
        guest_call(EFFECT_TRANSFORM_POINT_VA, work_va, group_va, 1, &inverse_va);
        *bounds = (EffectSphere){ moved->x, moved->y, moved->z, radius };
    }
}

/* The end of both steps: the groups past the used ones emptied, the used ones' spheres put into the
 * node's space unless the particles live there, and whether any particle is see-through. */
static void effect_step_finish(uint32_t stream_va, int32_t used, uint32_t work_va, bool blended)
{
    const EffectStream *stream = GUEST(const EffectStream, stream_va);
    const uint32_t cloud_va = stream->cloud;
    EffectCloud *cloud = GUEST(EffectCloud, cloud_va);

    for (int32_t i = used; i < cloud->group_count; i++) {
        EffectGroup *group = GUEST(EffectGroup, effect_group_va(cloud_va, i));
        group->count = 0;
        group->first = -1;
    }
    if (!(GUEST(const EffectDef, stream->def)->flags & PARTICLES_IN_WORLD))
        effect_groups_to_node(stream_va, cloud_va, used, work_va);
    cloud->blended = blended ? 1 : 0;
}

/* ---- one particle */

/* Its time is up: back to the pool. */
static void effect_particle_end(uint32_t cloud_va, int16_t number)
{
    EffectCloud *cloud = GUEST(EffectCloud, cloud_va);
    const uint32_t arguments[3] = { (uint16_t)number, cloud_va + (uint32_t)offsetof(EffectCloud, first),
                                    cloud_va + (uint32_t)offsetof(EffectCloud, last) };
    guest_thiscall(POOL_GIVE_BACK_VA, cloud->pool, 3, arguments);
    cloud->alive--;
}

static void effect_particle_push(const EffectStream *stream, uint32_t particle_va, uint32_t place_va, float dt)
{
    const uint32_t arguments[4] = { effect_float_bits(dt), particle_va + (uint32_t)offsetof(LiveParticle, velocity),
                                    place_va, 0 };
    if (stream->pushing) {
        const uint32_t class_va = GUEST(const EffectPushing, stream->pushing)->vtable;
        guest_thiscall(GUEST(const EffectPushingClass, class_va)->push, stream->pushing, 4, arguments);
    }
}

/* Its colour now; answers whether it is see-through. */
static bool effect_particle_colour(uint32_t def_va, uint32_t particle_va, float part)
{
    const EffectDef *def = GUEST(const EffectDef, def_va);
    if (def->colour.count)
        effect_curve_at(COLOUR_TRACK_AT_VA, def_va + (uint32_t)offsetof(EffectDef, colour), part, particle_va);
    if (def->alpha.count)
        effect_curve_at(CURVE_AT_VA, def_va + (uint32_t)offsetof(EffectDef, alpha), part,
                        particle_va + (uint32_t)offsetof(LiveParticle, colour.alpha));
    return GUEST(const LiveParticle, particle_va)->colour.alpha < 1.0f;
}

/* ---- the squares */

/* The colours an effect's owner has now, for its cloud. (The original also works out the second
 * colour times the brightness, and then does not use it.) */
static void quad_cloud_colour(const EffectOwner *owner, EffectCloud *cloud, uint32_t frame_va)
{
    const uint32_t colour_va = EFFECT_LOCAL(QuadStepFrame, frame_va, colour_scale);
    *GUEST(EffectColour, colour_va) = owner->colour_scale;
    if (owner->brightness) {
        const uint32_t state = GUEST(const EffectLamp, GUEST_U32(owner->brightness))->state;
        const uint32_t factor = GUEST(const EffectLampState, state)->factor;
        guest_call(EFFECT_VEC4_SCALE_VA, colour_va, colour_va, 1, &factor);
    }
    cloud->colour_scale = *GUEST(const EffectColour, colour_va);
    cloud->colour_offset = owner->colour_offset;
}

/* sin(2 pi age / time) * sway, along both of its axes */
static void quad_sway(uint32_t look_va, float age, uint32_t place_va)
{
    const QuadLook *look = GUEST(const QuadLook, look_va);
    float angle, away;
    if (!(look->sway > *GUEST(const float, EFFECT_LEAST_VA)))
        return;
    angle = (float)x87_mul(x87_div(age, look->sway_time), *GUEST(const float, FULL_TURN_VA));
    away = (float)x87_mul(effect_scalar(FAST_SIN_VA, angle), look->sway);
    effect_add_scaled(place_va, look_va + (uint32_t)offsetof(QuadLook, side), away);
    effect_add_scaled(place_va, look_va + (uint32_t)offsetof(QuadLook, up), away);
}

/* The pictures of the texture one after the other, along the rows, and round again. */
static void quad_picture(QuadLook *look, const EffectDef *def, float pictures_a_second, float age)
{
    uint32_t time;
    int32_t picture;
    if (!(pictures_a_second > *GUEST(const float, EFFECT_LEAST_VA)))
        return;
    time = effect_float_bits((float)x87_mul(pictures_a_second, age));
    picture = (int16_t)guest_thiscall(CHOP_VA, time, 1, &time);
    look->column = (int16_t)(picture % def->columns);
    look->row = (int16_t)(picture / def->columns % def->rows);
}

/* What stays the same for all the squares in one step. */
typedef struct { uint32_t stream_va, frame_va; float dt, pictures_a_second, size; } QuadStep;

/* Move one square on by dt; answers whether it is see-through.
 *     size = curve(age / life) * the owner's size * its own scale */
static bool quad_particle_move(const QuadStep *step, uint32_t particle_va, uint32_t look_va)
{
    const EffectStream *stream = GUEST(const EffectStream, step->stream_va);
    const uint32_t place_va = EFFECT_LOCAL(QuadStepFrame, step->frame_va, place);
    const uint32_t size_va = EFFECT_LOCAL(QuadStepFrame, step->frame_va, size);
    const EffectDef *def = GUEST(const EffectDef, stream->def);
    LiveParticle *particle = GUEST(LiveParticle, particle_va);
    QuadLook *look = GUEST(QuadLook, look_va);
    const float part = (float)x87_div(particle->age, particle->life);
    float size = step->size;
    bool blended;

    look->angle = (float)x87_add(x87_mul(step->dt, look->turning), look->angle);
    *GUEST(ParticleVec3, place_va) = look->path;
    effect_add_scaled(look_va, particle_va + (uint32_t)offsetof(LiveParticle, velocity), step->dt);
    effect_particle_push(stream, particle_va, look_va, step->dt);
    quad_sway(look_va, particle->age, place_va);
    quad_picture(look, def, step->pictures_a_second, particle->age);
    if (def->size_curve.count) {
        effect_curve_at(CURVE_AT_VA, stream->def + (uint32_t)offsetof(EffectDef, size_curve), part, size_va);
        size = (float)x87_mul(*GUEST(const float, size_va), size);
    }
    look->size = (float)x87_mul(size, look->scale);
    blended = effect_particle_colour(stream->def, particle_va, part);
    particle->place = *GUEST(const ParticleVec3, place_va);
    particle->age = (float)x87_add(step->dt, particle->age);
    return blended;
}

/* How many particles go into a group: the ceiling of count / groups + `more`. */
static int32_t effect_group_size(const EffectDef *def, const EffectCloud *cloud, float more)
{
    const uint32_t share = effect_float_bits((float)x87_add(x87_div(def->count, cloud->group_count), more));
    guest_thiscall(CEILING_VA, share, 1, &share);
    return (int32_t)guest_thiscall(WHOLE_PART_VA, share, 0, NULL);
}

/* All the squares, oldest first, sorted into groups on the way. Returns how many groups are used. */
static int32_t quad_particles_move(QuadStep *step, uint32_t cloud_va, bool *blended)
{
    EffectStream *stream = GUEST(EffectStream, step->stream_va);
    const EffectDef *def = GUEST(const EffectDef, stream->def);
    const EffectCloud *cloud = GUEST(const EffectCloud, cloud_va);
    const EffectPool *pool = GUEST(const EffectPool, GUEST_U32(QUAD_PARTICLES_GLOBAL_VA));
    const uint32_t place_va = EFFECT_LOCAL(QuadStepFrame, step->frame_va, place);
    EffectGrouping groups = { cloud_va, EFFECT_LOCAL(QuadStepFrame, step->frame_va, low),
                              EFFECT_LOCAL(QuadStepFrame, step->frame_va, high),
                              EFFECT_LOCAL(QuadStepFrame, step->frame_va, work), -1 };
    int16_t number = cloud->first, next;
    const int32_t group_size = effect_group_size(def, cloud, 0.5f);
    int32_t in_group = group_size;

    if (def->pictures_time > *GUEST(const float, EFFECT_LEAST_VA))
        step->pictures_a_second = (float)x87_div(def->rows * def->columns, def->pictures_time);
    for (; number >= 0; number = next) {
        const uint32_t particle_va = pool->particles + (uint32_t)number * (uint32_t)sizeof(LiveParticle);
        const LiveParticle *particle = GUEST(const LiveParticle, particle_va);
        next = particle->next;
        if (particle->age > particle->life) {
            effect_particle_end(cloud_va, number);
            continue;
        }
        if (quad_particle_move(step, particle_va, pool->looks + (uint32_t)number * (uint32_t)sizeof(QuadLook)))
            *blended = true;
        if (in_group == group_size) {
            effect_group_next(&groups, number, def->size);
            in_group = 0;
        }
        effect_group_add(&groups, number, place_va, place_va);
        in_group++;
    }
    if (groups.index >= 0 && GUEST(const EffectGroup, effect_group_va(cloud_va, groups.index))->count != 0)
        effect_group_close(&groups, def->size);
    stream->node_flags |= EFFECT_NODE_BOUNDS_MOVED;
    return groups.index + 1;
}

/* 0x0011FA30 (slot +0x18 of the vtable 0x00236740): move a stream's square particles on by dt. */
static void quad_particles_step(uint32_t stream_va, float dt, uint32_t frame_va)
{
    const EffectStream *stream = GUEST(const EffectStream, stream_va);
    const EffectOwner *owner = GUEST(const EffectOwner, GUEST(const ParticleEmitter, stream->emitter)->owner);
    QuadStep step = { stream_va, frame_va, dt, 0.0f, owner->size };
    bool blended = false;
    int32_t used = 0;

    quad_cloud_colour(owner, GUEST(EffectCloud, stream->cloud), frame_va);
    if (GUEST(const EffectCloud, stream->cloud)->first >= 0)
        used = quad_particles_move(&step, stream->cloud, &blended);
    effect_step_finish(stream_va, used, EFFECT_LOCAL(QuadStepFrame, frame_va, work), blended);
}

/* ---- the solid ones */

typedef struct { uint32_t stream_va, frame_va; float dt, radius; } SolidStep;

/* Move one solid particle on by dt; answers whether it is see-through. */
static bool solid_particle_move(const SolidStep *step, uint32_t particle_va, uint32_t look_va)
{
    const EffectStream *stream = GUEST(const EffectStream, step->stream_va);
    const uint32_t place_va = particle_va + (uint32_t)offsetof(LiveParticle, place);
    const uint32_t size_va = EFFECT_LOCAL(SolidStepFrame, step->frame_va, size);
    const uint32_t turning_va = look_va + (uint32_t)offsetof(SolidLook, turning);
    const EffectDef *def = GUEST(const EffectDef, stream->def);
    LiveParticle *particle = GUEST(LiveParticle, particle_va);
    SolidLook *look = GUEST(SolidLook, look_va);
    const float part = (float)x87_div(particle->age, particle->life);
    bool blended;

    effect_particle_push(stream, particle_va, place_va, step->dt);
    effect_add_scaled(place_va, particle_va + (uint32_t)offsetof(LiveParticle, velocity), step->dt);
    *GUEST(float, size_va) = 1.0f;
    if (def->size_curve.count)
        effect_curve_at(CURVE_AT_VA, stream->def + (uint32_t)offsetof(EffectDef, size_curve), part, size_va);
    look->size = (float)x87_mul(*GUEST(const float, size_va), look->scale);
    if (def->glow.count)
        effect_curve_at(COLOUR_TRACK_AT_VA, stream->def + (uint32_t)offsetof(EffectDef, glow), part,
                        look_va + (uint32_t)offsetof(SolidLook, glow));
    guest_call(TURN_PRODUCT_VA, look_va, look_va, 1, &turning_va);
    guest_thiscall(EFFECT_TURN_NORMALIZE_VA, look_va, 0, NULL);
    blended = effect_particle_colour(stream->def, particle_va, part);
    particle->age = (float)x87_add(step->dt, particle->age);
    return blended;
}

/* The box round one of them: its place, `radius` each way. */
static void solid_particle_box(const ParticleVec3 *place, float radius, SolidStepFrame *f)
{
    f->from = (ParticleVec3){ (float)x87_sub(place->x, radius), (float)x87_sub(place->y, radius),
                              (float)x87_sub(place->z, radius) };
    f->to = (ParticleVec3){ (float)x87_add(radius, place->x), (float)x87_add(radius, place->y),
                            (float)x87_add(radius, place->z) };
}

/* All of them, as quad_particles_move does it, except that a group gets one more than its size. */
static int32_t solid_particles_move(const SolidStep *step, uint32_t cloud_va, bool *blended)
{
    EffectStream *stream = GUEST(EffectStream, step->stream_va);
    const EffectCloud *cloud = GUEST(const EffectCloud, cloud_va);
    const EffectPool *pool = GUEST(const EffectPool, GUEST_U32(SOLID_PARTICLES_GLOBAL_VA));
    const uint32_t from_va = EFFECT_LOCAL(SolidStepFrame, step->frame_va, from);
    const uint32_t to_va = EFFECT_LOCAL(SolidStepFrame, step->frame_va, to);
    EffectGrouping groups = { cloud_va, EFFECT_LOCAL(SolidStepFrame, step->frame_va, low),
                              EFFECT_LOCAL(SolidStepFrame, step->frame_va, high),
                              EFFECT_LOCAL(SolidStepFrame, step->frame_va, work), -1 };
    int16_t number = cloud->first, next;
    const int32_t group_size = effect_group_size(GUEST(const EffectDef, stream->def), cloud, 0.0f);
    int32_t in_group = group_size;

    for (; number >= 0; number = next) {
        const uint32_t particle_va = pool->particles + (uint32_t)number * (uint32_t)sizeof(LiveParticle);
        const LiveParticle *particle = GUEST(const LiveParticle, particle_va);
        next = particle->next;
        if (particle->age > particle->life) {
            effect_particle_end(cloud_va, number);
            continue;
        }
        if (solid_particle_move(step, particle_va, pool->looks + (uint32_t)number * (uint32_t)sizeof(SolidLook)))
            *blended = true;
        if (++in_group > group_size) {
            effect_group_next(&groups, number, step->radius);
            in_group = 0;
        }
        solid_particle_box(&particle->place, step->radius, GUEST(SolidStepFrame, step->frame_va));
        effect_group_add(&groups, number, from_va, to_va);
    }
    if (groups.index >= 0 && GUEST(const EffectGroup, effect_group_va(cloud_va, groups.index))->count > 0)
        effect_group_close(&groups, step->radius);
    stream->node_flags |= EFFECT_NODE_BOUNDS_MOVED;
    return groups.index + 1;
}

/* 0x0011E8E0 (slot +0x18 of the vtable 0x00236724): move a stream's solid particles on by dt. A
 * stream whose node has no model yet is left alone. */
static void solid_particles_step(uint32_t stream_va, float dt, uint32_t frame_va)
{
    const EffectStream *stream = GUEST(const EffectStream, stream_va);
    const uint32_t holder = GUEST(const EffectNodeModel, stream->node_model)->holder;
    SolidStep step = { stream_va, frame_va, dt, 0.0f };
    bool blended = false;
    int32_t used = 0;
    if (!holder)
        return;

    const EffectModel *model = GUEST(const EffectModel, GUEST(const EffectModelHolder, holder)->model);
    step.radius = (float)x87_mul(GUEST(const EffectModelBounds, model->bounds)->radius, GUEST(const EffectDef, stream->def)->size);
    if (GUEST(const EffectCloud, stream->cloud)->first >= 0)
        used = solid_particles_move(&step, stream->cloud, &blended);
    effect_step_finish(stream_va, used, EFFECT_LOCAL(SolidStepFrame, frame_va, work), blended);
}

/* ---- new squares */

static float effect_spread(double chance, const EffectSpread *spread)
{
    return (float)x87_mul(x87_sub(1.0, x87_mul(chance, spread->spread)), spread->value);
}

/* Which way it goes, and two directions across that: the level one, and the one across both. */
static void quad_particle_aim(const EffectStream *stream, uint32_t source_va, uint32_t frame_va)
{
    const EffectDef *def = GUEST(const EffectDef, stream->def);
    QuadMakeFrame *f = GUEST(QuadMakeFrame, frame_va);
    const uint32_t aimed_va = EFFECT_LOCAL(QuadMakeFrame, frame_va, aimed);
    const uint32_t way_va = EFFECT_LOCAL(QuadMakeFrame, frame_va, way);
    const uint32_t side_va = EFFECT_LOCAL(QuadMakeFrame, frame_va, side);
    const uint32_t up_va = EFFECT_LOCAL(QuadMakeFrame, frame_va, up);
    const uint32_t source_turn = source_va + (uint32_t)offsetof(Particle, turn);
    const float nearly_level = *GUEST(const float, EFFECT_NEARLY_LEVEL_VA);
    uint32_t polar[3];

    polar[0] = effect_float_bits(angle_within(def->yaw, def->yaw_spread));
    polar[1] = effect_float_bits(angle_within(def->pitch, def->pitch_spread));
    polar[2] = effect_float_bits(1.0f);
    guest_call(DIRECTION_VECTOR_VA, aimed_va, 0, 3, polar);
    if (stream->flags & STREAM_AIMED_IN_WORLD)
        f->direction = f->aimed;
    else
        guest_call(ROTATE_BY_TURN_VA, EFFECT_LOCAL(QuadMakeFrame, frame_va, direction), aimed_va, 1, &source_turn);
    f->way = f->direction;
    guest_thiscall(EFFECT_VEC3_NORMALIZE_VA, way_va, 0, NULL);
    if (effect_scalar(EFFECT_ABS_VA, f->way.y) < nearly_level && effect_scalar(EFFECT_ABS_VA, f->way.x) < nearly_level) {
        f->side = (ParticleVec3){ 1.0f, 0.0f, 0.0f };
    } else {
        f->side = (ParticleVec3){ f->way.y, -f->way.x, 0.0f };
        guest_thiscall(EFFECT_VEC3_NORMALIZE_VA, side_va, 0, NULL);
    }
    guest_call(EFFECT_VEC3_CROSS_VA, up_va, side_va, 1, &way_va);
    guest_thiscall(EFFECT_VEC3_NORMALIZE_VA, up_va, 0, NULL);
}

/* What moves: white, sent off along its way, with a part of the owner's velocity and of the
 * source's. A life is a millionth of a second at least. */
static void quad_particle_send(const EffectStream *stream, uint32_t particle_va, uint32_t source_va, uint32_t direction_va)
{
    const EffectDef *def = GUEST(const EffectDef, stream->def);
    const uint32_t owner_va = GUEST(const ParticleEmitter, stream->emitter)->owner;
    const uint32_t velocity_va = particle_va + (uint32_t)offsetof(LiveParticle, velocity);
    const float least = *GUEST(const float, EFFECT_LEAST_VA);
    LiveParticle *particle = GUEST(LiveParticle, particle_va);
    uint32_t speed;
    double life;

    particle->colour = (EffectColour){ 1.0f, 1.0f, 1.0f, 1.0f };
    speed = effect_float_bits(effect_spread(particle_random(), &def->speed));
    guest_call(EFFECT_VEC3_SCALE_VA, velocity_va, direction_va, 1, &speed);
    effect_add_scaled(velocity_va, owner_va + (uint32_t)offsetof(EffectOwner, velocity), def->inherited);
    effect_add_scaled(velocity_va, source_va, def->inherited);
    life = x87_mul(x87_sub(1.0, x87_mul(particle_random(), def->life.spread)), def->life.value);
    particle->life = life < least ? least : (float)life;
    particle->age = 0.0f;
    particle->place = GUEST(const Particle, source_va)->place;
}

/* How it looks. One random number serves its scale, its angle, how fast it turns and how it sways;
 * a second one says which way it turns. */
static void quad_look_start(QuadLook *look, const EffectDef *def, const ParticleVec3 *place, const QuadMakeFrame *f)
{
    double chance;
    look->path = *place;
    look->side = f->side;
    look->up = f->up;
    chance = particle_random();
    look->scale = effect_spread(chance, &def->scale);
    chance = (float)chance;
    look->angle = effect_spread(chance, &def->angle);
    look->turning = 0.0f;
    if (def->turn_time.value > 0.0f) {
        const double time = x87_mul(x87_sub(1.0, x87_mul(chance, def->turn_time.spread)), def->turn_time.value);
        look->turning = (float)x87_div(*GUEST(const float, FULL_TURN_VA), time);
        if (guest_thiscall(RNG_NEXT_VA, PARTICLE_RNG_VA, 0, NULL) & 1u)
            look->turning = -look->turning;
    }
    look->sway = effect_spread(chance, &def->sway);
    look->sway_time = effect_spread(chance, &def->sway_time);
    look->column = 0;
    look->row = 0;
}

/* The place the next particles come from: the stream's number, held to the ones there are. */
static void quad_source_find(EffectStream *stream, ParticleEmitter *emitter)
{
    if (stream->source_number > emitter->count - 1)
        stream->source_number = emitter->count - 1;
    emitter->current = emitter->first;
    for (int32_t i = stream->source_number; i != 0; i--)
        emitter->current = GUEST(const Particle, emitter->current)->next;
}

static void quad_source_next(EffectStream *stream, ParticleEmitter *emitter, int32_t sources)
{
    emitter->current = GUEST(const Particle, emitter->current)->next;
    if (!emitter->current)
        emitter->current = emitter->first;
    stream->source_number++;
    if (stream->source_number == sources) {
        stream->source_number = 0;
        emitter->current = emitter->first;
    }
}

/* The next free particle, put at the end of the cloud's list; -1: there is none. */
static int32_t effect_particle_take(uint32_t cloud_va, uint32_t owner)
{
    EffectCloud *cloud = GUEST(EffectCloud, cloud_va);
    const uint32_t arguments[3] = { owner, cloud_va + (uint32_t)offsetof(EffectCloud, first),
                                    cloud_va + (uint32_t)offsetof(EffectCloud, last) };
    const int32_t number = (int32_t)guest_thiscall(POOL_TAKE_VA, cloud->pool, 3, arguments);
    if (number >= 0)
        cloud->alive++;
    return number;
}

/* 0x0011F5E0 (slot +0x14 of the vtable 0x00236740): make up to `wanted` square particles, one from
 * each of the emitter's places in turn. Returns how many it set out to make. */
static int32_t quad_particles_make(uint32_t stream_va, uint32_t wanted, uint32_t particle_owner, uint32_t frame_va)
{
    EffectStream *stream = GUEST(EffectStream, stream_va);
    const EffectPool *pool = GUEST(const EffectPool, GUEST_U32(QUAD_PARTICLES_GLOBAL_VA));
    const int32_t count = (int32_t)guest_thiscall(STREAM_COUNT_VA, stream_va, 1, &wanted);
    ParticleEmitter *emitter = GUEST(ParticleEmitter, stream->emitter);
    const int32_t sources = emitter->count;

    if (count == 0 || sources == 0)
        return count;
    quad_source_find(stream, emitter);
    for (int32_t i = 0; i < count; i++) {
        const int32_t number = effect_particle_take(stream->cloud, particle_owner);
        if (number == -1)
            break;
        const uint32_t particle_va = pool->particles + (uint32_t)number * (uint32_t)sizeof(LiveParticle);
        quad_particle_aim(stream, emitter->current, frame_va);
        quad_particle_send(stream, particle_va, emitter->current, EFFECT_LOCAL(QuadMakeFrame, frame_va, direction));
        quad_look_start(&GUEST(QuadLook, pool->looks)[number], GUEST(const EffectDef, stream->def),
                        &GUEST(const LiveParticle, particle_va)->place, GUEST(const QuadMakeFrame, frame_va));
        quad_source_next(stream, emitter, sources);
    }
    return count;
}

/* The two steps: thiscall (dt); ret 4; called by 0x0011F4C0 without a use of a result. */
void emitters_glue_quad_particles_step(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(QuadStepFrame);
    const float dt = arg_float(0);
    g_esp = frame;
    quad_particles_step(g_ecx, dt, frame);
    g_esp = entry;
    guest_return(4);
}

void emitters_glue_solid_particles_step(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(SolidStepFrame);
    const float dt = arg_float(0);
    g_esp = frame;
    solid_particles_step(g_ecx, dt, frame);
    g_esp = entry;
    guest_return(4);
}

/* thiscall (wanted, owner); ret 8; no result. The number it makes is left in the first argument. */
void emitters_glue_quad_particles_make(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(QuadMakeFrame);
    const uint32_t wanted = guest_arg(0), owner = guest_arg(1);
    int32_t count;
    g_esp = frame;
    count = quad_particles_make(g_ecx, wanted, owner, frame);
    g_esp = entry;
    GUEST_U32(entry + 4u) = (uint32_t)count;
    guest_return(8);
}

/* ---- what they write */

/* Some of a pool's particles, by number. */
typedef struct { uint8_t in[0x8000]; } ParticleNumbers;

/* The ranges of the records with these numbers; near ones share a range with what lies between. */
static int particle_number_ranges(GuestRange *out, int max, int n, const ParticleNumbers *numbers, uint32_t records_va,
                                  uint32_t record_bytes)
{
    const int32_t end = (int32_t)sizeof numbers->in;
    for (int32_t i = 0; i < end; i++) {
        int32_t last = i;
        if (!numbers->in[i])
            continue;
        for (int32_t k = i + 1; k < end && k - last <= 8; k++)
            if (numbers->in[k])
                last = k;
        n = add_write_range(out, max, n, records_va + (uint32_t)i * record_bytes, (uint32_t)(last - i + 1) * record_bytes);
        i = last;
    }
    return n;
}

/* From particle `number` along its list, `most` of them at most. Returns how many there were, and
 * the number after them. */
static int32_t particle_list_numbers(const EffectPool *pool, int16_t *number, int32_t most, ParticleNumbers *numbers)
{
    int32_t count = 0;
    while (*number >= 0 && count < most && !numbers->in[*number]) {
        numbers->in[*number] = 1;
        *number = GUEST(const LiveParticle, pool->particles)[*number].next;
        count++;
    }
    return count;
}

/* A step: every particle of the cloud with its look, the free list's end and count, the groups (each
 * full one holds more than count / groups particles), the node's flags and inverse. The pushing
 * object is one of two classes: -1 for a third, which nothing makes. */
static int effect_step_ranges(GuestRange *out, int max, int n, uint32_t pool_va, uint32_t look_bytes)
{
    const EffectStream *stream = GUEST(const EffectStream, g_ecx);
    const EffectCloud *cloud = GUEST(const EffectCloud, stream->cloud);
    const EffectPool *pool = GUEST(const EffectPool, pool_va), *free_pool = GUEST(const EffectPool, cloud->pool);
    ParticleNumbers numbers = { { 0 } };
    int16_t number = cloud->first;
    const int32_t alive = particle_list_numbers(pool, &number, (int32_t)sizeof numbers.in, &numbers);
    const int32_t count = GUEST(const EffectDef, stream->def)->count;
    const int32_t held = cloud->group_count && count > 0 ? count / cloud->group_count + 1 : 1;
    const int32_t groups = alive / held + 1 > cloud->group_count ? alive / held + 1 : cloud->group_count;

    if (stream->pushing) {
        const uint32_t class_va = GUEST(const EffectPushing, stream->pushing)->vtable;
        if (class_va != DRAG_BALL_CLASS_VA && class_va != PLAIN_PUSH_CLASS_VA)
            return -1;
        if (class_va == DRAG_BALL_CLASS_VA)
            n = add_write_range(out, max, n, stream->pushing + (uint32_t)offsetof(EffectPushing, direction), sizeof(ParticleVec3));
    }
    n = add_write_range(out, max, n, stream->cloud + (uint32_t)offsetof(EffectCloud, first), 8);
    n = add_write_range(out, max, n, cloud->pool + (uint32_t)offsetof(EffectPool, free_count), 2 * sizeof(int16_t));
    n = add_write_range(out, max, n, cloud->groups, (uint32_t)groups * (uint32_t)sizeof(EffectGroup));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(EffectStream, node_flags), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(EffectStream, inverse_world), sizeof stream->inverse_world);
    n = particle_number_ranges(out, max, n, &numbers, pool->looks, look_bytes);
    if (free_pool->free >= 0)
        numbers.in[free_pool->free] = 1;
    return particle_number_ranges(out, max, n, &numbers, pool->particles, sizeof(LiveParticle));
}

int emitters_writes_quad_particles_step(GuestRange *out, int max)
{
    const uint32_t cloud_va = GUEST(const EffectStream, g_ecx)->cloud;
    int n = add_write_range(out, max, 0, cloud_va + (uint32_t)offsetof(EffectCloud, colour_offset), sizeof(ParticleVec3));
    n = add_write_range(out, max, n, cloud_va + (uint32_t)offsetof(EffectCloud, colour_scale), sizeof(EffectColour));
    n = add_write_range(out, max, n, CHOP_SCRATCH_VA, sizeof(uint16_t));
    return effect_step_ranges(out, max, n, GUEST_U32(QUAD_PARTICLES_GLOBAL_VA), sizeof(QuadLook));
}

int emitters_writes_solid_particles_step(GuestRange *out, int max)
{
    const EffectStream *stream = GUEST(const EffectStream, g_ecx);
    if (!GUEST(const EffectNodeModel, stream->node_model)->holder)       /* nothing is written, or looked at */
        return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(EffectStream, node_flags), sizeof(uint32_t));
    return effect_step_ranges(out, max, 0, GUEST_U32(SOLID_PARTICLES_GLOBAL_VA), sizeof(SolidLook));
}

/* The first `wanted` free particles with their looks, the links of the one after them and of the
 * cloud's last one, the generator, and the places in the lists. */
int emitters_writes_quad_particles_make(GuestRange *out, int max)
{
    const EffectStream *stream = GUEST(const EffectStream, g_ecx);
    const EffectCloud *cloud = GUEST(const EffectCloud, stream->cloud);
    const EffectPool *pool = GUEST(const EffectPool, cloud->pool);
    ParticleNumbers numbers = { { 0 } };
    int16_t number = pool->free;
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));

    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(EffectStream, share),
                        (uint32_t)(sizeof(EffectStream) - offsetof(EffectStream, share)));
    n = add_write_range(out, max, n, stream->emitter + (uint32_t)offsetof(ParticleEmitter, current), sizeof(uint32_t));
    n = add_write_range(out, max, n, stream->cloud + (uint32_t)offsetof(EffectCloud, first), 8);
    n = add_write_range(out, max, n, cloud->pool + (uint32_t)offsetof(EffectPool, free_count), 2 * sizeof(int16_t));
    n = add_write_range(out, max, n, PARTICLE_RNG_VA, sizeof(uint32_t));
    particle_list_numbers(pool, &number, (int32_t)guest_arg(0), &numbers);
    n = particle_number_ranges(out, max, n, &numbers, pool->looks, sizeof(QuadLook));
    if (number >= 0)
        numbers.in[number] = 1;
    if (cloud->last >= 0)
        numbers.in[cloud->last] = 1;
    return particle_number_ranges(out, max, n, &numbers, pool->particles, sizeof(LiveParticle));
}
