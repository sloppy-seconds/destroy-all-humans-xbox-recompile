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
#define EFFECT_ZERO_VEC3_VA       0x00278BECu  /* set at start-up */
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
    uint32_t unknown_0x01C;
    uint32_t node;               /* +0x020  the scene node starts here: its class */
    uint8_t  unknown_0x024[0x14];
    uint32_t node_model;         /* +0x038  EffectNodeModel * */
    uint8_t  unknown_0x03C[0x10];
    uint32_t node_flags;         /* +0x04C  EFFECT_NODE_... */
    uint8_t  unknown_0x050[0x10];
    uint32_t orientation[4];     /* +0x060  a quaternion */
    float    world[4][4];        /* +0x070 */
    float    inverse_world[4][4];        /* +0x0B0 */
    uint8_t  unknown_0x0F0[0x0C];
    uint32_t unknown_0x0FC;      /* +0x0FC  the scene the node is drawn in gives it */
    uint8_t  unknown_0x100[0x10];
    uint32_t pushing;            /* +0x110  EffectPushing *, or 0 */
    uint32_t unknown_0x114;
    int32_t  made;               /* +0x118  particles asked of the class since the last reset */
    uint32_t flags;              /* +0x11C  STREAM_... */
    float    share;              /* +0x120 */
    uint32_t unknown_0x124[2];
    uint8_t  stopped_0x12C;      /* +0x12C  both set when the particles are taken away at once */
    uint8_t  stopped_0x12D;      /* +0x12D  cleared again when particles are made */
    uint8_t  unknown_0x12E[2];
    int32_t  source_number;      /* +0x130  which of the emitter's places comes next */
} EffectStream;
_Static_assert(offsetof(EffectStream, node) == 0x020, "EffectStream layout");
_Static_assert(offsetof(EffectStream, node_flags) == 0x04C, "EffectStream layout");
_Static_assert(offsetof(EffectStream, orientation) == 0x060, "EffectStream layout");
_Static_assert(offsetof(EffectStream, world) == 0x070, "EffectStream layout");
_Static_assert(offsetof(EffectStream, unknown_0x0FC) == 0x0FC, "EffectStream layout");
_Static_assert(offsetof(EffectStream, pushing) == 0x110, "EffectStream layout");
_Static_assert(offsetof(EffectStream, made) == 0x118, "EffectStream layout");
_Static_assert(offsetof(EffectStream, share) == 0x120, "EffectStream layout");
_Static_assert(offsetof(EffectStream, stopped_0x12D) == 0x12D, "EffectStream layout");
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

/* 0x000943E0: post a record at once for each name of a list that names a definition, placed at a source object,
 * and free the list, which comes by value. A name of 0 ends it: the list is emptied first then. The time
 * posted is the definition's whole period, as if it had just run out. */
#define FN_FIND_DEF_VA    0x000954D0u        /* thiscall (name) -> EmitterDef, or 0 */
#define FN_NAMES_ERASE_VA 0x00011C50u        /* thiscall (first, last) */
#define FN_NAMES_FREE_VA  0x0006B710u        /* cdecl (block) */
typedef struct { uint32_t count, capacity, names; } EmitterNames;                    /* +0x08  uint32_t[] */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t place_vtable;       /* +0x18  an interface: its slot 0 gives the address of a position */
    uint8_t  unknown_0x1C[8];
    int32_t  id;                 /* +0x24 */
} EmitterSource;
_Static_assert(offsetof(EmitterSource, place_vtable) == SOURCE_PLACE, "EmitterSource layout");
_Static_assert(offsetof(EmitterSource, id) == SOURCE_ID, "EmitterSource layout");

static void emitter_post_now(uint32_t source, uint32_t def, uint32_t record_va)
{
    const uint32_t place_va = source + (uint32_t)offsetof(EmitterSource, place_vtable);
    EmitterRecord *r = GUEST(EmitterRecord, record_va);
    const int32_t id = GUEST(const EmitterSource, source)->id;
    const float period = GUEST(const EmitterDef, def)->period;
    const uint32_t position = guest_thiscall(GUEST_U32(GUEST(const EmitterSource, source)->place_vtable), place_va, 0, NULL);
    r->def = def;
    memcpy(r->position, GUEST(const float, position), sizeof r->position);
    r->elapsed = period;
    r->source_id = id;
    guest_thiscall(FN_QUEUE_POST_VA, GUEST_U32(EVENT_QUEUE_VA), 1, &record_va);
}

static void emitter_names_post(uint32_t source, uint32_t list_va, uint32_t record_va)
{
    const EmitterNames *list = GUEST(const EmitterNames, list_va);
    const uint32_t names[2] = { list->names, list->names + list->count * (uint32_t)sizeof(uint32_t) };
    for (uint32_t at = names[0]; at != names[1]; at += (uint32_t)sizeof(uint32_t)) {
        const uint32_t name = GUEST_U32(at);
        if (!name) {
            guest_thiscall(FN_NAMES_ERASE_VA, list_va, 2, names);
            break;
        }
        const uint32_t def = guest_thiscall(FN_FIND_DEF_VA, name, 0, NULL);
        if (def)
            emitter_post_now(source, def, record_va);
    }
    guest_thiscall(FN_NAMES_FREE_VA, 0, 1, &list->names);
}

/* thiscall (count, capacity, block), ret 0xC; the record is the last of 0x28 bytes of locals, above four saved
 * registers. After the walk the original also closes an empty gap in the list, which does nothing. No caller reads a
 * result. Every record posted is an allocation: emitters_writes_decline. */
void emitters_glue_names_post(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x38u;
    emitter_names_post(g_ecx, entry + 4u, entry - 0x18u);
    g_esp = entry;
    guest_return(12);
}
int emitters_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x00094270: post a record of one definition, when there is one: emitter_post_now again, as the game has it
 * on its own (0x00094210, no readable version yet). */
#define FN_POST_NOW_VA 0x00094210u           /* ecx = definition, edx = source */

static void emitter_post_now_if_any(uint32_t def)
{
    if (def)
        guest_thiscall(FN_POST_NOW_VA, def, 0, NULL);
}

/* fastcall-like: the definition in ecx, the source in edx, which goes on as it is; a tail jump; its caller reads no
 * result. emitters_writes_decline. */
void emitters_glue_post_now_if_any(void)
{
    emitter_post_now_if_any(g_ecx);
    guest_return(0);
}


/* ---- new solid ones */

#define TURN_BETWEEN_VA 0x000D5B00u              /* registers: out, from; (to, part of the way) */

/* What the definition of a solid particle holds where a square's has its swaying. */
typedef struct {
    uint8_t      unknown_0x000[0x128];
    ParticleTurn turn_from, turn_to;             /* +0x128  a new particle's turn is between these */
    ParticleTurn turning_from, turning_to;       /* +0x148  and so is how it goes on turning */
} SolidDef;
_Static_assert(offsetof(SolidDef, turn_from) == 0x128, "SolidDef layout");
_Static_assert(offsetof(SolidDef, turning_to) == 0x158, "SolidDef layout");

typedef struct {
    uint8_t      unknown_0x00[0x2C];
    ParticleVec3 aimed;          /* +0x2C  as the angles give it */
    ParticleVec3 direction;      /* +0x38  in the world */
} SolidMakeFrame;
_Static_assert(sizeof(SolidMakeFrame) == 0x44, "SolidMakeFrame layout");

/* Which way it goes: a random direction about the definition's, turned with its source unless the
 * definition says it is the world's (for squares the stream says so). */
static void solid_particle_aim(const EffectStream *stream, uint32_t source_va, uint32_t frame_va)
{
    const EffectDef *def = GUEST(const EffectDef, stream->def);
    SolidMakeFrame *f = GUEST(SolidMakeFrame, frame_va);
    const uint32_t aimed_va = EFFECT_LOCAL(SolidMakeFrame, frame_va, aimed);
    const uint32_t source_turn = source_va + (uint32_t)offsetof(Particle, turn);
    uint32_t polar[3];

    polar[0] = effect_float_bits(angle_within(def->yaw, def->yaw_spread));
    polar[1] = effect_float_bits(angle_within(def->pitch, def->pitch_spread));
    polar[2] = effect_float_bits(1.0f);
    guest_thiscall(DIRECTION_VECTOR_VA, aimed_va, 3, polar);
    if (def->flags & PARTICLES_IN_WORLD)
        f->direction = f->aimed;
    else
        guest_call(ROTATE_BY_TURN_VA, EFFECT_LOCAL(SolidMakeFrame, frame_va, direction), aimed_va, 1, &source_turn);
}

/* How it looks: one random number says how far its turn and its turning are between the definition's
 * two, and serves its scale. Its turn is then turned with its source. It does not glow yet. */
static void solid_look_start(uint32_t look_va, uint32_t def_va, uint32_t source_va, float chance)
{
    SolidLook *look = GUEST(SolidLook, look_va);
    const uint32_t part = effect_float_bits(chance), source_turn = source_va + (uint32_t)offsetof(Particle, turn);
    const uint32_t turn[2] = { def_va + (uint32_t)offsetof(SolidDef, turn_to), part };
    const uint32_t turning[2] = { def_va + (uint32_t)offsetof(SolidDef, turning_to), part };

    guest_call(TURN_BETWEEN_VA, look_va, def_va + (uint32_t)offsetof(SolidDef, turn_from), 2, turn);
    guest_call(TURN_PRODUCT_VA, look_va, look_va, 1, &source_turn);
    guest_call(TURN_BETWEEN_VA, look_va + (uint32_t)offsetof(SolidLook, turning),
               def_va + (uint32_t)offsetof(SolidDef, turning_from), 2, turning);
    look->glow = *GUEST(const ParticleVec3, EFFECT_ZERO_VEC3_VA);
    look->scale = effect_spread(chance, &GUEST(const EffectDef, def_va)->scale);
}

/* 0x0011E590 (slot +0x14 of the vtable 0x00236724): make up to `wanted` solid particles, one from
 * each of the emitter's places in turn. The number to make is counted off as a float (kept); an
 * emitter without places is not looked out for (kept). Returns what the original leaves in the
 * wanted number's place: the number, or the definition once a particle was made. */
static uint32_t solid_particles_make(uint32_t stream_va, uint32_t wanted, uint32_t particle_owner, uint32_t frame_va)
{
    EffectStream *stream = GUEST(EffectStream, stream_va);
    const uint32_t def_va = stream->def;
    const EffectPool *pool = GUEST(const EffectPool, GUEST_U32(SOLID_PARTICLES_GLOBAL_VA));
    const int32_t count = (int32_t)guest_thiscall(STREAM_COUNT_VA, stream_va, 1, &wanted);
    const float to_make = (float)count;
    uint32_t left = (uint32_t)count;

    if (count == 0)
        return left;
    ParticleEmitter *emitter = GUEST(ParticleEmitter, stream->emitter);
    const int32_t sources = emitter->count;
    quad_source_find(stream, emitter);
    for (float made = 0.0f; made < to_make; made = (float)x87_add(made, 1.0)) {
        const int32_t number = effect_particle_take(stream->cloud, particle_owner);
        if (number == -1)
            break;
        const uint32_t particle_va = pool->particles + (uint32_t)number * (uint32_t)sizeof(LiveParticle);
        const uint32_t look_va = pool->looks + (uint32_t)number * (uint32_t)sizeof(SolidLook);
        solid_particle_aim(stream, emitter->current, frame_va);
        const float chance = (float)particle_random();
        quad_particle_send(stream, particle_va, emitter->current, EFFECT_LOCAL(SolidMakeFrame, frame_va, direction));
        solid_look_start(look_va, def_va, emitter->current, chance);
        quad_source_next(stream, emitter, sources);
        left = stream->def;
    }
    return left;
}

/* thiscall (wanted, owner); ret 8; no result. The first argument's place is used as scratch. */
void emitters_glue_solid_particles_make(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(SolidMakeFrame);
    const uint32_t wanted = guest_arg(0), owner = guest_arg(1);
    uint32_t left;
    g_esp = frame;
    left = solid_particles_make(g_ecx, wanted, owner, frame);
    g_esp = entry;
    GUEST_U32(entry + 4u) = left;
    guest_return(8);
}

/* As for the squares: the first `wanted` free particles with their looks, the links of the one after
 * them and of the cloud's last one, the generator, and the places in the lists. */
int emitters_writes_solid_particles_make(GuestRange *out, int max)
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
    n = particle_number_ranges(out, max, n, &numbers, pool->looks, sizeof(SolidLook));
    if (number >= 0)
        numbers.in[number] = 1;
    if (cloud->last >= 0)
        numbers.in[cloud->last] = 1;
    return particle_number_ranges(out, max, n, &numbers, pool->particles, sizeof(LiveParticle));
}

/* ---- starting and stopping a stream */

#define EFFECT_NODE_PLACE_VA       0x000E2AB0u   /* thiscall (): into the cells of the world it touches */
#define EFFECT_NODE_TAKE_OUT_VA    0x000E2800u   /* thiscall (): out of them again */
#define EFFECT_CLOUD_EMPTY_VA      0x000E7B80u   /* thiscall (): all its particles back to the pool */
enum { EFFECT_NODE_HIDDEN = 0x20 };
enum {
    STREAM_KINDS = 7,                            /* three bits, one of which says how it runs */
    STREAM_REPLACES_LAST = 0x1000,               /* a full cloud gives up particles for new ones */
    STREAM_TAKE_AWAY = 0x40000000,               /* the particles go at once */
};
#define STREAM_ENDED 0x80000000u

typedef struct {
    uint32_t unknown_0x00[3];
    uint32_t reset;              /* +0x0C  () */
    uint32_t unknown_0x10;
    uint32_t make;               /* +0x14  (wanted, owner) */
} EffectStreamClass;
_Static_assert(offsetof(EffectStreamClass, reset) == 0x0C, "EffectStreamClass layout");
_Static_assert(offsetof(EffectStreamClass, make) == 0x14, "EffectStreamClass layout");

static uint32_t effect_node_va(uint32_t stream_va) { return stream_va + (uint32_t)offsetof(EffectStream, node); }

/* The stream shows again: neither ended nor hidden, and its node back in the world. */
static void effect_stream_show(uint32_t stream_va)
{
    EffectStream *stream = GUEST(EffectStream, stream_va);
    stream->flags &= ~STREAM_ENDED;
    stream->node_flags &= ~(uint32_t)EFFECT_NODE_HIDDEN;
    guest_thiscall(EFFECT_NODE_PLACE_VA, effect_node_va(stream_va), 0, NULL);
}

static void effect_stream_reset(uint32_t stream_va)
{
    guest_thiscall(GUEST(const EffectStreamClass, GUEST(const EffectStream, stream_va)->vtable)->reset, stream_va, 0, NULL);
}

/* Give back the particle at the end of the cloud's list, `over` times. */
static void effect_cloud_drop_last(const EffectStream *stream, int32_t over)
{
    for (; over > 0; over--) {
        const uint32_t cloud_va = stream->cloud;
        effect_particle_end(cloud_va, GUEST(const EffectCloud, cloud_va)->last);
    }
}

/* 0x0011F040: have a stream make particles, `wanted` of them but no more than its definition allows
 * at a time. When the cloud has not the room, the last ones make way if the stream is of that sort;
 * otherwise there are as many as fit, and with no room at all nothing is made. */
static void effect_stream_make(uint32_t stream_va, int32_t wanted, uint32_t owner)
{
    EffectStream *stream = GUEST(EffectStream, stream_va);
    stream->stopped_0x12D = 0;
    effect_stream_show(stream_va);

    const int32_t most = GUEST(const EffectDef, stream->def)->count;
    const int32_t room = most - GUEST(const EffectCloud, stream->cloud)->alive;
    if (wanted > most)
        wanted = most;
    if (wanted > room) {
        if (stream->flags & STREAM_REPLACES_LAST) {
            effect_cloud_drop_last(stream, wanted - room);
        } else {
            if (room <= 0)
                return;
            wanted = room;
        }
    }
    const uint32_t arguments[2] = { (uint32_t)wanted, owner };
    stream->made += wanted;
    guest_thiscall(GUEST(const EffectStreamClass, stream->vtable)->make, stream_va, 2, arguments);
}

/* thiscall (wanted, owner); ret 8; no caller reads a result. The class's own routine makes them:
 * emitters_writes_decline. */
void emitters_glue_effect_stream_make(void)
{
    const uint32_t entry = g_esp, owner = guest_arg(1);
    const int32_t wanted = (int32_t)guest_arg(0);
    g_esp = entry - 12u;
    effect_stream_make(g_ecx, wanted, owner);
    g_esp = entry;
    guest_return(8);
}

/* 0x0011F3F0: set or clear flags of a stream. Setting one of the three kinds replaces the kind it had,
 * starts it again and shows it; STREAM_TAKE_AWAY starts it again, gives all its particles back and
 * hides it. A kind is never cleared: asked for that, nothing happens at all. */
static void effect_stream_flags_set(uint32_t stream_va, uint32_t flags, bool on)
{
    EffectStream *stream = GUEST(EffectStream, stream_va);
    if (!on) {
        if (flags & STREAM_KINDS)
            return;
        stream->flags &= ~flags;
        if (flags & STREAM_TAKE_AWAY)
            effect_stream_reset(stream_va);
        return;
    }
    if (flags & STREAM_KINDS)
        stream->flags &= ~(uint32_t)STREAM_KINDS;
    stream->flags |= flags;
    if (flags & STREAM_KINDS) {
        effect_stream_reset(stream_va);
        effect_stream_show(stream_va);
    }
    if (flags & STREAM_TAKE_AWAY) {
        effect_stream_reset(stream_va);
        const uint32_t cloud_va = stream->cloud;
        stream->stopped_0x12D = 1;
        stream->stopped_0x12C = 1;
        guest_thiscall(EFFECT_CLOUD_EMPTY_VA, cloud_va, 0, NULL);
        stream->node_flags |= EFFECT_NODE_HIDDEN;
        guest_thiscall(EFFECT_NODE_TAKE_OUT_VA, effect_node_va(stream_va), 0, NULL);
    }
}

/* thiscall (flags, on: a byte); ret 8; no caller reads a result. The node goes into and out of lists
 * of any length: emitters_writes_decline. */
void emitters_glue_effect_stream_flags_set(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    const bool on = (guest_arg(1) & 0xFFu) != 0;
    g_esp = entry - 4u;
    effect_stream_flags_set(g_ecx, flags, on);
    g_esp = entry;
    guest_return(8);
}

/* 0x0011EDC0: the start of a stream's life: no emitter, cloud or description, a node that hangs from
 * nothing and is not turned. The classes built on this one finish the job. The last field, which
 * emitter's place comes next, is left as it was (kept). */
#define EFFECT_STREAM_CLASS_VA    0x00236E24u
#define EFFECT_NODE_CONSTRUCT_VA  0x000E2300u  /* thiscall () */
#define EFFECT_NODE_UPDATE_VA     0x000E2630u  /* thiscall (): its place in the world, and its children's */
#define EFFECT_NODE_MARK_UP_VA    0x000E27D0u  /* thiscall (marks): it and what it hangs from */
#define EFFECT_NOT_TURNED_VA      0x002509CCu  /* a quaternion, set at start-up */
#define EFFECT_GAME_WORLD_VA      0x00286768u
enum { EFFECT_NODE_MARK = 2, EFFECT_NODE_FLAG_0x10000 = 0x10000 };
typedef struct { uint8_t unknown_0x0000[0x3050]; uint32_t subject; } EffectGameWorld;   /* +0x3050  a word: WorldSubject * */
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t scene; } WorldSubject;      /* +0x28 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t value_0x18; } SubjectScene;       /* +0x18 */
_Static_assert(offsetof(EffectGameWorld, subject) == 0x3050, "EffectGameWorld layout");
_Static_assert(offsetof(WorldSubject, scene) == 0x28, "WorldSubject layout");
_Static_assert(offsetof(SubjectScene, value_0x18) == 0x18, "SubjectScene layout");

static void effect_stream_construct(uint32_t stream_va)
{
    EffectStream *s = GUEST(EffectStream, stream_va);
    const uint32_t node = effect_node_va(stream_va), mark = EFFECT_NODE_MARK;
    s->vtable = EFFECT_STREAM_CLASS_VA;
    s->emitter = s->cloud = s->def = 0;
    guest_thiscall(EFFECT_NODE_CONSTRUCT_VA, node, 0, NULL);
    s->pushing = s->unknown_0x114 = 0;
    s->made = 0;
    s->share = 1.0f;
    s->unknown_0x124[0] = s->unknown_0x124[1] = 0;
    s->stopped_0x12C = s->stopped_0x12D = 0;
    guest_thiscall(EFFECT_NODE_UPDATE_VA, node, 0, NULL);
    memcpy(s->orientation, GUEST(const uint32_t, EFFECT_NOT_TURNED_VA), sizeof s->orientation);
    guest_thiscall(EFFECT_NODE_MARK_UP_VA, node, 1, &mark);
    s->node_flags |= EFFECT_NODE_FLAG_0x10000;
    const uint32_t subject = GUEST(const EffectGameWorld, GUEST_U32(EFFECT_GAME_WORLD_VA))->subject;
    s->unknown_0x0FC = GUEST(const SubjectScene, GUEST(const WorldSubject, GUEST_U32(subject))->scene)->value_0x18;
}

/* thiscall, no arguments; three saved registers; the result is the stream */
void emitters_glue_effect_stream_construct(void)
{
    const uint32_t entry = g_esp, stream = g_ecx;
    g_esp = entry - 12u;
    effect_stream_construct(stream);
    g_esp = entry;
    g_eax = stream;
    guest_return(0);
}

/* the object: its node has no parent, children or attachments yet, so the node's routines stay in it */
int emitters_writes_effect_stream_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, (uint32_t)offsetof(EffectStream, source_number));
}

/* 0x0011EEC0 (slot +0x10 of a stream's class): give a stream its emitter and its description, and put its node into
 * the scene: not turned, under the scene's root, with the description's object to draw. Its cloud is made the
 * first time, and is the node's instance of that object. */
#define EFFECT_NODE_ATTACH_VA     0x000E2970u  /* thiscall on the parent (node, stays where it is) */
#define EFFECT_RESOURCES_VA       0x00250EF8u  /* -> the resource manager */
#define EFFECT_RESOURCE_OBJECT_VA 0x000E3500u  /* thiscall (resource) -> its object */
#define EFFECT_CLOUD_START_VA     0x000E79F0u  /* thiscall (byte) */
#define EFFECT_PUSHING_FOR_VA     0x001173B0u  /* registers: class name, description -> it, or 0 */
typedef struct { uint8_t unknown_0x00[8]; uint32_t root; } EffectScene;                        /* +0x08 */
_Static_assert(offsetof(EffectScene, root) == 8, "EffectScene layout");
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t instance_make; } EffectObjectClass;      /* +0x20 () */
_Static_assert(offsetof(EffectObjectClass, instance_make) == 0x20, "EffectObjectClass layout");
typedef struct { uint32_t unknown_0x00, class_name; } EffectPushingDef;
typedef struct {
    uint8_t  unknown_0x000[0xB8];
    uint32_t flags;              /* +0x0B8 */
    int32_t  most;               /* +0x0BC  particles */
    uint32_t cloud_byte;         /* +0x0C0 */
    uint8_t  unknown_0x0C4[0x20];
    float    seconds;            /* +0x0E4 */
    uint8_t  unknown_0x0E8[0x28];
    uint32_t pushing;            /* +0x110  EffectPushingDef *, or 0 */
} StreamStartDef;
_Static_assert(offsetof(StreamStartDef, cloud_byte) == 0x0C0, "StreamStartDef layout");
_Static_assert(offsetof(StreamStartDef, seconds) == 0x0E4, "StreamStartDef layout");
_Static_assert(offsetof(StreamStartDef, pushing) == 0x110, "StreamStartDef layout");
typedef struct {
    uint8_t  unknown_0x000[0x3C];
    uint32_t node_instance;      /* +0x03C */
    uint8_t  unknown_0x040[0xE4];
    float    rate;               /* +0x124  particles in a second */
} StreamStarted;
_Static_assert(offsetof(StreamStarted, node_instance) == 0x3C, "StreamStarted layout");
_Static_assert(offsetof(StreamStarted, rate) == offsetof(EffectStream, unknown_0x124), "StreamStarted layout");

static void effect_stream_node_reset(EffectStream *stream, uint32_t node)
{
    const uint32_t mark = EFFECT_NODE_MARK, attach[2] = { node, 0 };
    guest_thiscall(EFFECT_NODE_UPDATE_VA, node, 0, NULL);
    memcpy(stream->orientation, GUEST(const uint32_t, EFFECT_NOT_TURNED_VA), sizeof stream->orientation);
    guest_thiscall(EFFECT_NODE_MARK_UP_VA, node, 1, &mark);
    const uint32_t subject = GUEST(const EffectGameWorld, GUEST_U32(EFFECT_GAME_WORLD_VA))->subject;
    guest_thiscall(EFFECT_NODE_ATTACH_VA, GUEST(const EffectScene, GUEST_U32(subject))->root, 2, attach);
}

static void effect_stream_start(uint32_t stream_va, uint32_t emitter, uint32_t def_va)
{
    EffectStream *stream = GUEST(EffectStream, stream_va);
    const StreamStartDef *def = GUEST(const StreamStartDef, def_va);
    effect_stream_node_reset(stream, effect_node_va(stream_va));
    stream->emitter = emitter;
    stream->def = def_va;
    stream->flags = def->flags;
    stream->node_model = guest_thiscall(EFFECT_RESOURCE_OBJECT_VA, GUEST_U32(EFFECT_RESOURCES_VA), 1, &def_va);
    if (!stream->cloud) {
        const uint32_t object = stream->node_model;
        stream->cloud = guest_thiscall(GUEST(const EffectObjectClass, GUEST_U32(object))->instance_make, object, 0, NULL);
    }
    GUEST(StreamStarted, stream_va)->node_instance = stream->cloud;
    const uint32_t cloud_byte = GUEST(const StreamStartDef, stream->def)->cloud_byte;
    guest_thiscall(EFFECT_CLOUD_START_VA, stream->cloud, 1, &cloud_byte);
    const uint32_t pushing = GUEST(const StreamStartDef, stream->def)->pushing;
    if (pushing)
        stream->pushing = guest_call(EFFECT_PUSHING_FOR_VA, GUEST(const EffectPushingDef, pushing)->class_name, pushing, 0, NULL);
    def = GUEST(const StreamStartDef, stream->def);
    GUEST(StreamStarted, stream_va)->rate = (float)x87_div(def->most, def->seconds);
}

/* thiscall, (emitter, description); ret 8; two saved registers; 0x00117330, which calls the slot, reads no
 * result. Objects are shared or made: emitters_writes_decline. */
void emitters_glue_effect_stream_start(void)
{
    const uint32_t entry = g_esp, emitter = guest_arg(0), def = guest_arg(1);
    g_esp = entry - 8u;
    effect_stream_start(g_ecx, emitter, def);
    g_esp = entry;
    guest_return(8);
}


/* 0x0011F220: how many particles a stream owes for the time gone by, and the making of them. Its definition gives
 * so many in a period (a random part shorter each time); the part of a particle left over waits for the next
 * step. */
#define STREAM_MAKE_VA           0x0011F040u  /* thiscall (wanted, stream) */
#define STREAM_PERIOD_LEAST_VA   0x00236E18u  /* 1e-6f */
enum { STREAM_MAKES_WHEN_FULL = 0x1000 };     /* the last ones make way for the new */
enum { STREAM_COUNT_IS_FOR_ALL = 0x20000 };   /* the number is for the whole emitter, not for each of its places */
typedef struct { uint8_t unknown_0x000[0xDC]; EffectSpread period; } StreamPeriodDef;        /* +0x0DC  seconds */
typedef struct { uint8_t unknown_0x000[0x114]; float owed; } StreamOwing;                    /* +0x114  particles */
_Static_assert(offsetof(StreamPeriodDef, period) == 0xDC, "StreamPeriodDef layout");
_Static_assert(offsetof(StreamOwing, owed) == 0x114, "StreamOwing layout");

/* A period of next to nothing owes one lot a step, whatever the time and the number of places (kept). */
static float stream_owed_after(const EffectStream *stream, float owed, int32_t count, double period, float seconds)
{
    if (period <= *GUEST(const float, STREAM_PERIOD_LEAST_VA))
        return (float)x87_add(count, owed);
    if (!(stream->flags & STREAM_COUNT_IS_FOR_ALL))
        count = (int32_t)((uint32_t)GUEST(const ParticleEmitter, stream->emitter)->count * (uint32_t)count);
    return (float)x87_add(x87_mul(x87_div(count, period), seconds), owed);
}

/* `*slot`: the step's seconds; the number to make takes its place */
static void effect_stream_step(uint32_t stream_va, uint32_t *slot)
{
    const EffectStream *stream = GUEST(const EffectStream, stream_va);
    StreamOwing *owing = GUEST(StreamOwing, stream_va);
    const EffectSpread *spread = &GUEST(const StreamPeriodDef, stream->def)->period;
    const double period = x87_mul(x87_sub(1.0, x87_mul(particle_random(), spread->spread)), spread->value);
    const int32_t count = GUEST(const EffectDef, stream->def)->count;
    const int32_t room = (int32_t)((uint32_t)count - (uint32_t)(int32_t)GUEST(const EffectCloud, stream->cloud)->alive);
    float seconds;
    uint32_t owed_bits;

    memcpy(&seconds, slot, sizeof seconds);
    owing->owed = stream_owed_after(stream, owing->owed, count, period, seconds);
    if (owing->owed < 1.0f)
        return;
    memcpy(&owed_bits, &owing->owed, sizeof owed_bits);
    *slot = guest_thiscall(CHOP_VA, owed_bits, 1, &owed_bits);
    if (room > 0 || (stream->flags & STREAM_MAKES_WHEN_FULL)) {
        const uint32_t args[2] = { *slot, stream_va };
        owing->owed = (float)x87_sub(owing->owed, (int32_t)*slot);
        guest_thiscall(STREAM_MAKE_VA, stream_va, 2, args);
    }
}

/* thiscall (seconds), ret 4; a local and three saved registers; no caller reads a result. The making calls the
 * stream's class: emitters_writes_decline. */
void emitters_glue_effect_stream_step(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    effect_stream_step(g_ecx, GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* 0x0011F310: take away the particles one owner had made, or with no owner all there are. */
#define EFFECT_POOL_END_OWNED_VA 0x0011F1C0u /* thiscall (owner, &first, &last, &alive) */
static void effect_stream_end_owned(uint32_t stream_va, uint32_t owner)
{
    const uint32_t cloud_va = GUEST(const EffectStream, stream_va)->cloud;
    if (!owner) {
        guest_thiscall(EFFECT_CLOUD_EMPTY_VA, cloud_va, 0, NULL);
        return;
    }
    const uint32_t args[4] = { owner, cloud_va + (uint32_t)offsetof(EffectCloud, first),
                               cloud_va + (uint32_t)offsetof(EffectCloud, last),
                               cloud_va + (uint32_t)offsetof(EffectCloud, alive) };
    guest_thiscall(EFFECT_POOL_END_OWNED_VA, GUEST(const EffectCloud, cloud_va)->pool, 4, args);
}

/* thiscall (owner), ret 4; nothing saved; the caller reads no result. The particles go back into the pool's lists:
 * emitters_writes_decline. */
void emitters_glue_effect_stream_end_owned(void)
{
    const uint32_t entry = g_esp;
    effect_stream_end_owned(g_ecx, guest_arg(0));
    g_esp = entry;
    guest_return(4);
}

/* 0x0011F4C0: a stream's step. It makes the particles that are due and moves those there are; when it is to make no more
 * and the last one is gone, it is hidden and out of the world. */
#define STREAM_STEP_MAKE_VA 0x0011F220u      /* thiscall (seconds): effect_stream_step above */
#define STREAM_NO_TIME_VA   0x00225C20u      /* 0.0f */
/* The three kinds (STREAM_KINDS): to make none; to make them always; to make as many as the definition counts, once. */
enum { STREAM_MAKES_NONE = 1, STREAM_MAKES_ALWAYS = 2, STREAM_MAKES_ONCE = 4 };
typedef struct { uint32_t unknown_0x00[6], move; } StreamMoveClass;                          /* +0x18  (seconds) */
typedef struct { uint8_t unknown_0x000[0x124]; float saved_rate, saved; } StreamSaving;      /* +0x124 */
_Static_assert(offsetof(StreamMoveClass, move) == 0x18, "StreamMoveClass layout");
_Static_assert(offsetof(StreamSaving, saved) == 0x128, "StreamSaving layout");

static void effect_stream_make_due(uint32_t stream_va, uint32_t flags, float seconds, uint32_t seconds_bits)
{
    EffectStream *stream = GUEST(EffectStream, stream_va);
    if (!(flags & STREAM_MAKES_ALWAYS) && (stream->stopped_0x12C || !(flags & STREAM_MAKES_ONCE)))
        return;
    if ((flags & STREAM_MAKES_ONCE) && stream->made >= GUEST(const EffectDef, stream->def)->count)
        stream->stopped_0x12C = 1;
    else if (seconds > *GUEST(const float, STREAM_NO_TIME_VA))
        guest_thiscall(STREAM_STEP_MAKE_VA, stream_va, 1, &seconds_bits);
}

static void effect_stream_advance(uint32_t stream_va, float seconds, uint32_t seconds_bits)
{
    EffectStream *stream = GUEST(EffectStream, stream_va);
    StreamSaving *saving = GUEST(StreamSaving, stream_va);
    const uint32_t flags = stream->flags;
    if ((flags & STREAM_TAKE_AWAY) || stream->stopped_0x12D)
        return;
    saving->saved = (float)x87_add(x87_mul(x87_mul(saving->saved_rate, stream->share), seconds), saving->saved);
    effect_stream_make_due(stream_va, flags, seconds, seconds_bits);
    guest_thiscall(GUEST(const StreamMoveClass, stream->vtable)->move, stream_va, 1, &seconds_bits);
    if (!(stream->flags & STREAM_MAKES_NONE) && !stream->stopped_0x12C)
        return;
    if (GUEST(const EffectCloud, stream->cloud)->alive != 0)
        return;
    stream->stopped_0x12D = 1;
    stream->node_flags |= EFFECT_NODE_HIDDEN;
    guest_thiscall(EFFECT_NODE_TAKE_OUT_VA, effect_node_va(stream_va), 0, NULL);
}

/* thiscall (seconds), ret 4; one saved register, and a second while the particles are made and moved; no caller reads a
 * result. The stream's class moves the particles: emitters_writes_decline. */
void emitters_glue_effect_stream_advance(void)
{
    const uint32_t entry = g_esp, seconds_bits = guest_arg(0);
    float seconds;
    memcpy(&seconds, &seconds_bits, sizeof seconds);
    g_esp = entry - 8u;
    effect_stream_advance(g_ecx, seconds, seconds_bits);
    g_esp = entry;
    guest_return(4);
}

/* The emitter whose particles come out of a model's bones (vtable 0x00236E58): it has a bone for each. */
#define BONE_EMITTER_VTABLE 0x00236E58u
#define EMITTER_MAKE_VA     0x0011D260u      /* thiscall (): the constructor of all emitters */
#define EMITTER_RESET_VA    0x0011CCD0u      /* thiscall (): sets the byte at +0x40 */
typedef struct {
    ParticleEmitter emitter;
    uint8_t  reset;              /* +0x40 */
    uint8_t  unknown_0x41[3];
    uint32_t model;              /* +0x44  BoneModel *, or 0 */
} BoneEmitter;
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t bones; } BoneModel;                     /* +0x4C  ModelBone[] */
typedef struct { uint8_t unknown_0x00[0x80]; ParticleVec3 place; uint8_t unknown_0x8C[0x64]; } ModelBone;  /* +0x80 */
_Static_assert(sizeof(ParticleEmitter) == 0x40, "ParticleEmitter size");
_Static_assert(offsetof(BoneEmitter, model) == 0x44, "BoneEmitter layout");
_Static_assert(sizeof(BoneEmitter) == 0x48, "BoneEmitter size: the bones' numbers follow");
_Static_assert(offsetof(BoneModel, bones) == 0x4C, "BoneModel layout");
_Static_assert(sizeof(ModelBone) == 0xF0, "ModelBone size");

/* 0x00120120: make one, with no model yet. */
static uint32_t bone_emitter_construct(uint32_t emitter_va)
{
    guest_thiscall(EMITTER_MAKE_VA, emitter_va, 0, NULL);
    GUEST(ParticleEmitter, emitter_va)->vtable = BONE_EMITTER_VTABLE;
    GUEST(BoneEmitter, emitter_va)->model = 0;
    return emitter_va;
}

/* thiscall, plain ret; eax = the object; one saved register */
void emitters_glue_bone_emitter_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = bone_emitter_construct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

int emitters_writes_bone_emitter_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(BoneEmitter));
}

/* 0x00120180 (slot +0x0C): let go of the model, and what every emitter does here. */
static void bone_emitter_reset(uint32_t emitter_va)
{
    GUEST(BoneEmitter, emitter_va)->model = 0;
    guest_thiscall(EMITTER_RESET_VA, emitter_va, 0, NULL);
}

/* thiscall, no arguments; ends in a jump to 0x0011CCD0 (plain ret); the caller reads no result */
void emitters_glue_bone_emitter_reset(void)
{
    bone_emitter_reset(g_ecx);
    guest_return(0);
}

int emitters_writes_bone_emitter_reset(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(BoneEmitter, reset),
                           (uint32_t)(sizeof(BoneEmitter) - offsetof(BoneEmitter, reset)));
}

/* 0x001201C0 (slot +0x14): put each particle at its bone, taken through the owner's place and turn unless the shape
 * is in the world, and give it the owner's turn. Particles past the emitter's count stay as they are, and the
 * walk's place is left on the first of them. */
static void bone_emitter_place(uint32_t emitter_va, uint32_t bone_place_va)
{
    ParticleEmitter *e = GUEST(ParticleEmitter, emitter_va);
    const BoneEmitter *with_bones = GUEST(const BoneEmitter, emitter_va);
    const int32_t *bone_of = GUEST(const int32_t, emitter_va + (uint32_t)sizeof(BoneEmitter));

    if (!e->count || !with_bones->model)
        return;
    const ParticleShape *shape = GUEST(const ParticleShape, e->shape);
    e->current = e->first;
    for (int32_t i = 0; e->current && i < e->count; i++) {
        const uint32_t particle_va = e->current;
        const uint32_t place_va = particle_va + (uint32_t)offsetof(Particle, place);
        const uint32_t bones = GUEST(const BoneModel, with_bones->model)->bones;
        *GUEST(ParticleVec3, bone_place_va) = GUEST(const ModelBone, bones)[bone_of[i]].place;
        if (shape->flags & PARTICLES_IN_WORLD) {
            GUEST(Particle, particle_va)->place = *GUEST(const ParticleVec3, bone_place_va);
        } else {
            const uint32_t owner_turn = e->owner + (uint32_t)offsetof(ParticleOwner, turn);
            guest_call(ROTATE_BY_TURN_VA, place_va, bone_place_va, 1, &owner_turn);
            const uint32_t owner_place = e->owner + (uint32_t)offsetof(ParticleOwner, place);
            guest_call(PARTICLE_VEC3_ADD_VA, place_va, place_va, 1, &owner_place);
        }
        GUEST(Particle, particle_va)->turn = GUEST(const ParticleOwner, e->owner)->turn;
        e->current = GUEST(const Particle, e->current)->next;
    }
}

/* thiscall, no arguments, plain ret; no caller of the slot reads a result. 0x14 bytes of locals, the bone's place the
 * last twelve of them, and four saved registers. */
void emitters_glue_bone_emitter_place(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x24u;
    bone_emitter_place(g_ecx, entry - 0x0Cu);
    g_esp = entry;
    guest_return(0);
}

/* The walk's place, and the place and turn of as many particles as the emitter counts. */
int emitters_writes_bone_emitter_place(GuestRange *out, int max)
{
    const ParticleEmitter *e = GUEST(const ParticleEmitter, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ParticleEmitter, current), sizeof(uint32_t));
    if (!e->count || !GUEST(const BoneEmitter, g_ecx)->model)
        return n;
    uint32_t particle = e->first;
    for (int32_t i = 0; particle && i < e->count && n >= 0; i++, particle = GUEST(const Particle, particle)->next)
        n = add_write_range(out, max, n, particle + (uint32_t)offsetof(Particle, place),
                            (uint32_t)(sizeof(ParticleVec3) + sizeof(ParticleTurn)));
    return n;
}

/* ---- an effect as it plays: its definition, the place it takes on the model, and its emitters ("parts",
 * SteppedEffect in objects.c), with a track of events that set flags in the streams of a part */
#define EFFECT_VEC3_LENGTH_SQ_VA 0x000D4EA0u /* registers: v; result on the x87 */
#define EFFECT_BOX_COPY_VA       0x000D6B90u /* thiscall (from): placement_copy */
#define EFFECT_BOX_MAKE_VA       0x000D7430u /* thiscall (turn, middle, size) -> the box: oriented_box_set */
#define EFFECT_SPHERE_GROW_VA    0x000D7330u /* thiscall (sphere) */
#define EFFECT_NO_TURN_VA        0x002509CCu /* the turn that turns nothing */
#define EFFECT_EVENTS_FIND_VA    0x001A3570u /* thiscall on the track (from, to, events out, count) */
#define EFFECT_PART_FRAME_END_VA 0x0011D060u /* thiscall (): effect_parts_update */
#define EFFECT_STREAM_SET_FLAGS_VA 0x0011F3F0u /* thiscall (mask, on): effect_stream_flags_set */
#define EFFECT_NO_MARKER         0x8F651465u /* the name of the place an effect without markers takes */
enum { EFFECT_EVENTS_MOST = 64, EFFECT_LOOPS = 2 };
#define EFFECT_IS_OVER           0x80000000u /* in both kinds of flags */

typedef struct { float row[3][4], half_size[3]; } EffectBox;
typedef struct {
    uint32_t  name;              /* +0x00 */
    uint16_t  unknown_0x04, unknown_0x06;
    EffectBox box;               /* +0x08 */
} EffectMarker;
_Static_assert(sizeof(EffectMarker) == 0x44, "EffectMarker size");
typedef struct { uint32_t markers; int32_t count; } EffectMarkers;                         /* EffectMarker[] */
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t events, event_count;        /* +0x14  the track */
    float    length;             /* +0x1C  seconds */
    uint32_t unknown_0x20;
    uint32_t markers;            /* +0x24  EffectMarkers *, or 0 */
} PlayedEffectDef;
_Static_assert(offsetof(PlayedEffectDef, length) == 0x1C, "PlayedEffectDef layout");
_Static_assert(offsetof(PlayedEffectDef, markers) == 0x24, "PlayedEffectDef layout");
typedef struct { int32_t part; uint32_t unknown_0x04[2], mask; } EffectEvent;              /* part: negative for all; +0x0C */
typedef struct {
    uint8_t      unknown_0x000[0x10];
    uint32_t     def;            /* +0x010  PlayedEffectDef *, of what plays */
    uint32_t     placed_by;      /* +0x014  the one whose markers it took its place from */
    uint8_t      unknown_0x018[0x58];
    EffectMarker marker;         /* +0x070 */
    EffectSphere bounds;         /* +0x0B4  round the parts that are not done */
    uint32_t     unknown_0x0C4;
    int32_t      part_count;     /* +0x0C8 */
    uint32_t     unknown_0x0CC;
    uint32_t     parts;          /* +0x0D0  PlayedPart *[] */
    uint8_t      unknown_0x0D4[0x34];
    float        time;           /* +0x108  seconds */
    uint32_t     flags;          /* +0x10C  EFFECT_LOOPS, EFFECT_IS_OVER */
    uint32_t     parts_changed;  /* +0x110  bit 0: finish their last frame first */
} PlayedEffect;
_Static_assert(offsetof(PlayedEffect, marker) == 0x70, "PlayedEffect layout");
_Static_assert(offsetof(PlayedEffect, bounds) == 0xB4, "PlayedEffect layout");
_Static_assert(offsetof(PlayedEffect, parts) == 0xD0, "PlayedEffect layout");
_Static_assert(offsetof(PlayedEffect, time) == 0x108, "PlayedEffect layout");
typedef struct {
    uint32_t     vtable;         /* +0x00  PlayedPartClass * */
    uint8_t      unknown_0x04[8];
    EffectSphere bounds;         /* +0x0C */
    uint32_t     streams, walking;       /* +0x1C  PlayedStreamLink * */
    uint8_t      unknown_0x24[0x1C];
    uint8_t      put_off;        /* +0x40  start at the end of this frame */
} PlayedPart;
_Static_assert(offsetof(PlayedPart, streams) == 0x1C, "PlayedPart layout");
_Static_assert(offsetof(PlayedPart, put_off) == 0x40, "PlayedPart layout");
typedef struct { uint32_t stream, next; } PlayedStreamLink;
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t step;               /* +0x10  (seconds) -> al: it still shows something */
    uint32_t unknown_0x14;
    uint32_t set_flags;          /* +0x18  (mask, on) */
} PlayedPartClass;
_Static_assert(offsetof(PlayedPartClass, set_flags) == 0x18, "PlayedPartClass layout");

/* 0x0011AEC0: give an effect its place on the model from a definition's markers: the one asked for by number,
 * or with none of that number the largest; without markers a box of 1 about the origin. All its parts start
 * again at the end of the frame. */
typedef struct { uint32_t offset; float largest; } LargestMarkerScratch;                   /* the arguments, used again */

/* The largest by the square of its half size. None larger than nothing: the one before the first (kept). */
static uint32_t effect_marker_largest(const EffectMarkers *markers, LargestMarkerScratch *scratch)
{
    int32_t largest = -1;
    scratch->largest = 0.0f;
    if (markers->count > 0)
        scratch->offset = 0;
    for (int32_t i = 0; i < markers->count; i++) {
        const uint32_t marker = markers->markers + scratch->offset;
        guest_thiscall(EFFECT_VEC3_LENGTH_SQ_VA, marker + (uint32_t)offsetof(EffectMarker, box.half_size), 0, NULL);
        const double size = guest_pop_st0();
        if (size > scratch->largest) {
            scratch->largest = (float)size;
            largest = i;
        }
        scratch->offset += (uint32_t)sizeof(EffectMarker);
    }
    return markers->markers + (uint32_t)largest * (uint32_t)sizeof(EffectMarker);
}

/* the marker's address, or 0 when the definition has none */
static uint32_t effect_marker_choose(uint32_t def, int32_t number, LargestMarkerScratch *scratch)
{
    const uint32_t markers_va = def ? GUEST(const PlayedEffectDef, def)->markers : 0;
    if (!markers_va)
        return 0;
    const EffectMarkers *markers = GUEST(const EffectMarkers, markers_va);
    if (number >= 0 && number < markers->count)
        return markers->markers + (uint32_t)number * (uint32_t)sizeof(EffectMarker);
    return markers->count ? effect_marker_largest(markers, scratch) : 0;
}

/* the original's locals */
typedef struct { ParticleVec3 size; EffectBox box; } UnitBoxFrame;
_Static_assert(sizeof(UnitBoxFrame) == 0x48, "UnitBoxFrame size");

static uint32_t effect_unit_box(uint32_t frame_va)
{
    const uint32_t args[3] = { EFFECT_NO_TURN_VA, EFFECT_ZERO_VEC3_VA, frame_va };
    GUEST(UnitBoxFrame, frame_va)->size = (ParticleVec3){ 1.0f, 1.0f, 1.0f };
    return guest_thiscall(EFFECT_BOX_MAKE_VA, frame_va + (uint32_t)offsetof(UnitBoxFrame, box), 3, args);
}

static void played_effect_take_place(uint32_t effect_va, uint32_t def, int32_t number, LargestMarkerScratch *scratch, uint32_t frame_va)
{
    PlayedEffect *effect = GUEST(PlayedEffect, effect_va);
    uint32_t box;
    effect->placed_by = def;
    const uint32_t marker_va = effect_marker_choose(def, number, scratch);
    if (marker_va) {
        const EffectMarker *marker = GUEST(const EffectMarker, marker_va);
        effect->marker.name = marker->name;
        effect->marker.unknown_0x04 = marker->unknown_0x04;
        effect->marker.unknown_0x06 = marker->unknown_0x06;
        box = marker_va + (uint32_t)offsetof(EffectMarker, box);
    } else {
        effect->marker.name = EFFECT_NO_MARKER;
        effect->marker.unknown_0x04 = 0;
        effect->marker.unknown_0x06 = 0xFFFFu;
        box = effect_unit_box(frame_va);
    }
    guest_thiscall(EFFECT_BOX_COPY_VA, effect_va + (uint32_t)offsetof(PlayedEffect, marker.box), 1, &box);
    for (int32_t i = 0; i < effect->part_count; i++)
        GUEST(PlayedPart, GUEST(const uint32_t, effect->parts)[i])->put_off = 1;
}

/* thiscall (definition, the marker's number); ret 8; 0x48 bytes of locals and three saved registers; no caller
 * reads a result */
void emitters_glue_played_effect_take_place(void)
{
    const uint32_t entry = g_esp, def = guest_arg(0), number = guest_arg(1);
    g_esp = entry - 0x54u;
    played_effect_take_place(g_ecx, def, (int32_t)number, GUEST(LargestMarkerScratch, entry + 4u),
                             entry - (uint32_t)sizeof(UnitBoxFrame));
    g_esp = entry;
    guest_return(8);
}

int emitters_writes_played_effect_take_place(GuestRange *out, int max)
{
    const PlayedEffect *effect = GUEST(const PlayedEffect, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PlayedEffect, placed_by), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(PlayedEffect, marker), sizeof(EffectMarker));
    n = add_write_range(out, max, n, g_esp + 4u, sizeof(LargestMarkerScratch));
    for (int32_t i = 0; i < effect->part_count; i++)
        n = add_write_range(out, max, n, GUEST(const uint32_t, effect->parts)[i] + (uint32_t)offsetof(PlayedPart, put_off), sizeof(uint8_t));
    return n;
}

/* 0x0011B090: an effect goes on by a step in time: the events passed set flags in the streams of their parts;
 * each part steps, and those that still show something are what the bounds go round. When none does and the
 * definition's time is up, the effect is over. */
typedef struct {
    uint32_t events[EFFECT_EVENTS_MOST];     /* EffectEvent *[] */
    uint8_t  unknown_0x100[0x18];
    int32_t  count;              /* +0x118 */
    uint8_t  unknown_0x11C[0x0C];
} PlayedEffectFrame;
_Static_assert(sizeof(PlayedEffectFrame) == 0x128, "PlayedEffectFrame size");

static uint32_t played_part_va(const PlayedEffect *effect, int32_t index) { return GUEST(const uint32_t, effect->parts)[index]; }

static void played_part_event(PlayedPart *part, const EffectEvent *event)
{
    for (part->walking = part->streams; part->walking; part->walking = GUEST(const PlayedStreamLink, part->walking)->next) {
        const uint32_t stream = GUEST(const PlayedStreamLink, part->walking)->stream, args[2] = { event->mask, 1 };
        if (stream)
            guest_thiscall(EFFECT_STREAM_SET_FLAGS_VA, stream, 2, args);
    }
}

static void played_effect_events(const PlayedEffect *effect, float to, uint32_t frame_va)
{
    PlayedEffectFrame *frame = GUEST(PlayedEffectFrame, frame_va);
    uint32_t args[4] = { 0, 0, frame_va, frame_va + (uint32_t)offsetof(PlayedEffectFrame, count) };
    memcpy(&args[0], &effect->time, sizeof(float));
    memcpy(&args[1], &to, sizeof(float));
    frame->count = 0;
    guest_thiscall(EFFECT_EVENTS_FIND_VA, effect->def + (uint32_t)offsetof(PlayedEffectDef, events), 4, args);
    for (int32_t i = 0; i < frame->count; i++) {
        const EffectEvent *event = GUEST(const EffectEvent, frame->events[i]);
        if (event->part >= 0) {
            if (event->part < effect->part_count)
                played_part_event(GUEST(PlayedPart, played_part_va(effect, event->part)), event);
            continue;
        }
        for (int32_t part = 0; part < effect->part_count; part++)
            played_part_event(GUEST(PlayedPart, played_part_va(effect, part)), event);
    }
}

/* returns whether any part still shows something */
static bool played_effect_parts_step(uint32_t effect_va, uint32_t dt_bits)
{
    PlayedEffect *effect = GUEST(PlayedEffect, effect_va);
    bool any = false;
    for (int32_t i = 0; i < effect->part_count; i++) {
        const uint32_t part_va = played_part_va(effect, i), sphere = part_va + (uint32_t)offsetof(PlayedPart, bounds);
        const PlayedPart *part = GUEST(const PlayedPart, part_va);
        if (!(guest_thiscall(GUEST(const PlayedPartClass, part->vtable)->step, part_va, 1, &dt_bits) & 0xFFu))
            continue;
        if (any)
            guest_thiscall(EFFECT_SPHERE_GROW_VA, effect_va + (uint32_t)offsetof(PlayedEffect, bounds), 1, &sphere);
        else
            effect->bounds = part->bounds;
        any = true;
    }
    return any;
}

static void played_effect_end(PlayedEffect *effect)
{
    static const uint32_t k_over[2] = { EFFECT_IS_OVER, 1 };
    effect->flags |= EFFECT_IS_OVER;
    effect->time = 0.0f;
    for (int32_t i = 0; i < effect->part_count; i++) {
        const uint32_t part = played_part_va(effect, i);
        guest_thiscall(GUEST(const PlayedPartClass, GUEST_U32(part))->set_flags, part, 2, k_over);
    }
}

static void played_effect_step(uint32_t effect_va, float seconds, uint32_t frame_va)
{
    PlayedEffect *effect = GUEST(PlayedEffect, effect_va);
    uint32_t dt_bits;
    if (effect->flags & EFFECT_IS_OVER)
        return;
    if (effect->parts_changed & 1u) {
        for (int32_t i = 0; i < effect->part_count; i++)
            guest_thiscall(EFFECT_PART_FRAME_END_VA, played_part_va(effect, i), 0, NULL);
        effect->parts_changed = 0;
    }
    float time = (float)x87_add(seconds, effect->time);
    const PlayedEffectDef *def = GUEST(const PlayedEffectDef, effect->def);
    if (def->event_count) {
        if (time > def->length && (effect->flags & EFFECT_LOOPS))
            time = (float)x87_sub(time, def->length);
        played_effect_events(effect, time, frame_va);
    }
    effect->time = time;
    memcpy(&dt_bits, &seconds, sizeof dt_bits);
    if (!played_effect_parts_step(effect_va, dt_bits) && effect->time >= GUEST(const PlayedEffectDef, effect->def)->length)
        played_effect_end(effect);
}

/* thiscall (seconds); ret 4; a frame pointer, 0x18 bytes of locals, three saved registers and, once there are
 * events to look for, 0x100 bytes for them; no caller reads a result. Parts and streams run their own code:
 * emitters_writes_decline. */
void emitters_glue_played_effect_step(void)
{
    const uint32_t entry = g_esp;
    const float seconds = *GUEST(const float, entry + 4u);
    g_esp = entry - (uint32_t)sizeof(PlayedEffectFrame);
    played_effect_step(g_ecx, seconds, g_esp);
    g_esp = entry;
    guest_return(4);
}


/* 0x001202D0 (slot +0x20): find the bones of the owner's model that particles come out of, 32 at most, and put a
 * particle at each. The shape may name bones: those it names, or all but those. */
#define BONE_FIND_VA        0x000E17E0u      /* thiscall (name) -> the bone's number, or -1 */
#define BYTES_COPY_VA       0x000D5200u      /* registers: to, from; (bytes) */
#define TITLE_ASK_ABOUT_VA  0x000E5850u      /* thiscall (): asks the title object about it */
#define STACK_TAKE_VA       0x00139D50u      /* eax = bytes: the C runtime moves the stack down by them */
enum { BONE_EMITTER_BONES = 0x20 };
typedef struct {
    uint8_t  unknown_0x00[0x4C];
    int32_t  most;               /* +0x4C  bones at most */
    uint32_t named;              /* +0x50  BoneNames *, or 0: the model's first bones */
    uint8_t  only_named;         /* +0x54  0: all but the named */
} BoneShape;
typedef struct { int32_t count; uint32_t name[1]; } BoneNames;                                /* as many as `count` */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t holder; } BoneOwner;                    /* +0x14  or 0 */
typedef struct { uint32_t resource; uint8_t unknown_0x04[0x24]; uint32_t model; } BoneModelHolder;   /* +0x28 */
typedef struct { uint8_t unknown_0x00[0x48]; uint16_t bone_count; } BoneModelCount;           /* +0x48 */
typedef struct { uint32_t unknown_0x00, name; } ModelBoneName;                                /* +0x04 */
_Static_assert(offsetof(BoneShape, only_named) == 0x54, "BoneShape layout");
_Static_assert(offsetof(BoneOwner, holder) == 0x14, "BoneOwner layout");
_Static_assert(offsetof(BoneModelHolder, model) == 0x28, "BoneModelHolder layout");
_Static_assert(offsetof(BoneModelCount, bone_count) == 0x48, "BoneModelCount layout");

static void bones_take_named(uint32_t emitter_va, const BoneShape *shape, const BoneNames *names, int32_t *found)
{
    ParticleEmitter *e = GUEST(ParticleEmitter, emitter_va);
    for (int32_t i = 0; i < names->count && e->count < shape->most; i++) {
        const uint32_t name = names->name[i];
        const int32_t bone = (int32_t)guest_thiscall(BONE_FIND_VA, GUEST(const BoneEmitter, emitter_va)->model, 1, &name);
        if (bone >= 0)
            found[e->count++] = bone;
    }
}

static bool bone_is_named(const BoneNames *names, uint32_t name)
{
    for (int32_t i = 0; i < names->count; i++)
        if (names->name[i] == name)
            return true;
    return false;
}

static void bones_take_others(uint32_t emitter_va, const BoneShape *shape, const BoneNames *names, int32_t *found)
{
    ParticleEmitter *e = GUEST(ParticleEmitter, emitter_va);
    const uint32_t model = GUEST(const BoneEmitter, emitter_va)->model;
    const ModelBone *bones = GUEST(const ModelBone, GUEST(const BoneModel, model)->bones);
    for (int32_t i = 0; i < GUEST(const BoneModelCount, model)->bone_count && e->count < shape->most; i++)
        if (!bone_is_named(names, ((const ModelBoneName *)&bones[i])->name))
            found[e->count++] = i;
}

static void bones_take_first(ParticleEmitter *e, const BoneShape *shape, int32_t bone_count, int32_t *found)
{
    e->count = bone_count <= shape->most ? bone_count : shape->most;
    for (int32_t i = 0; i < e->count; i++)
        found[i] = i;
}

/* `found_va`: room for as many numbers as the model has bones */
static void bones_find(uint32_t emitter_va, int32_t bone_count, uint32_t found_va)
{
    ParticleEmitter *e = GUEST(ParticleEmitter, emitter_va);
    const uint32_t shape_va = e->shape, holder = GUEST(const BoneOwner, e->owner)->holder;
    const BoneShape *shape = GUEST(const BoneShape, shape_va);
    int32_t *found = GUEST(int32_t, found_va);
    if (!shape->named)
        bones_take_first(e, shape, bone_count, found);
    else if (shape->only_named)
        bones_take_named(emitter_va, shape, GUEST(const BoneNames, shape->named), found);
    else
        bones_take_others(emitter_va, shape, GUEST(const BoneNames, shape->named), found);
    if (e->count > BONE_EMITTER_BONES)
        e->count = BONE_EMITTER_BONES;
    if (e->count) {
        const uint32_t bytes = (uint32_t)e->count * (uint32_t)sizeof(int32_t);
        guest_call(BYTES_COPY_VA, emitter_va + (uint32_t)sizeof(BoneEmitter), found_va, 1, &bytes);
        return;
    }
    guest_thiscall(TITLE_ASK_ABOUT_VA, GUEST(const BoneModelHolder, holder)->resource, 0, NULL);
    guest_thiscall(TITLE_ASK_ABOUT_VA, shape_va, 0, NULL);
}

/* The owner's model as it is now; how many bones it has, 0 when it has none yet. */
static int32_t bone_emitter_model_take(uint32_t emitter_va)
{
    ParticleEmitter *e = GUEST(ParticleEmitter, emitter_va);
    e->count = 0;
    const uint32_t holder = GUEST(const BoneOwner, e->owner)->holder;
    const uint32_t model = holder ? GUEST(const BoneModelHolder, holder)->model : 0;
    GUEST(BoneEmitter, emitter_va)->model = model;
    return model ? GUEST(const BoneModelCount, model)->bone_count : 0;
}

/* thiscall, no arguments, plain ret; no result. A frame of 0x14 bytes and three saved registers, and below them the
 * numbers found, which 0x00139D50 makes room for. The finding of a bone and the placing go through others' code:
 * emitters_writes_decline. */
void emitters_glue_bone_emitter_start(void)
{
    const uint32_t entry = g_esp, emitter_va = g_ecx;
    g_esp = entry - 0x24u;
    const int32_t bone_count = bone_emitter_model_take(emitter_va);
    if (bone_count) {
        const uint32_t room = (uint32_t)bone_count * (uint32_t)sizeof(int32_t);
        g_eax = room;
        guest_thiscall(STACK_TAKE_VA, emitter_va, 0, NULL);
        g_esp = entry - 0x24u - room;
        bones_find(emitter_va, bone_count, g_esp);
    }
    guest_thiscall(GUEST(const EffectStreamClass, GUEST(const ParticleEmitter, emitter_va)->vtable)->make, emitter_va, 0, NULL);
    g_esp = entry;
    guest_return(0);
}

/* 0x00121D70: everything on the list that has moved gets its new cells in the grid: by the sphere round it, which for a
 * thing with a group is the group's, taken into the world by the group's matrix. */
#define GRID_CELLS_SET_VA    0x0019F540u     /* thiscall (sphere *, thing, the thing's entry) */
#define GROUP_MATRIX_VA      0x0011A920u     /* thiscall () -> the matrix, made again if need be */
#define SPHERE_INTO_WORLD_VA 0x00093310u     /* registers: out, sphere; (matrix) */
#define UNIT_RADIUS_VA       0x00236720u     /* 1.0f */
enum { GRID_THING_MOVED = 0x40 };
typedef struct {
    uint8_t      unknown_0x00[0x10];
    uint8_t      entry[0x58];    /* +0x10  what the grid keeps of it; how long it is is not known */
    ParticleVec3 place;          /* +0x68 */
    uint8_t      unknown_0x74[0x2C];
    uint32_t     group;          /* +0xA0  GridThingGroup *, or 0 */
    uint32_t     unknown_0xA4;
    uint32_t     flags;          /* +0xA8  GRID_THING_... */
} GridThing;
typedef struct { uint8_t unknown_0x00[0xB4]; EffectSphere bounds; } GridThingGroup;           /* +0xB4 */
typedef struct { uint32_t next, previous, thing; } GridThingNode;
typedef struct {
    uint8_t      unknown_0x00[0x10];
    uint32_t     grid;           /* +0x10 */
    uint8_t      unknown_0x14[8];
    uint32_t     things;         /* +0x1C  a ring of GridThingNode, this being its head */
} GridThingList;
typedef struct { EffectSphere own, group; } GridSphereFrame;         /* in the original's frame */
_Static_assert(offsetof(GridThing, place) == 0x68, "GridThing layout");
_Static_assert(offsetof(GridThing, group) == 0xA0, "GridThing layout");
_Static_assert(offsetof(GridThing, flags) == 0xA8, "GridThing layout");
_Static_assert(offsetof(GridThingList, things) == 0x1C, "GridThingList layout");

/* The sphere round a thing: in which of the frame's two it is. */
static uint32_t grid_thing_sphere(const GridThing *thing, uint32_t frame_va)
{
    if (thing->group) {
        const uint32_t out = frame_va + (uint32_t)offsetof(GridSphereFrame, group);
        const uint32_t bounds = thing->group + (uint32_t)offsetof(GridThingGroup, bounds);
        const uint32_t matrix = guest_thiscall(GROUP_MATRIX_VA, thing->group, 0, NULL);
        guest_call(SPHERE_INTO_WORLD_VA, out, bounds, 1, &matrix);
        return out;
    }
    EffectSphere *own = &GUEST(GridSphereFrame, frame_va)->own;
    own->x = thing->place.x;
    own->y = thing->place.y;
    own->z = thing->place.z;
    own->radius = *GUEST(const float, UNIT_RADIUS_VA);
    return frame_va + (uint32_t)offsetof(GridSphereFrame, own);
}

static void grid_things_moved(uint32_t list_va, uint32_t frame_va)
{
    const GridThingList *list = GUEST(const GridThingList, list_va);
    const uint32_t head = list_va + (uint32_t)offsetof(GridThingList, things);
    for (uint32_t node = list->things; node != head; node = GUEST(const GridThingNode, node)->next) {
        const uint32_t thing_va = GUEST(const GridThingNode, node)->thing;
        GridThing *thing = GUEST(GridThing, thing_va);
        if (!(thing->flags & GRID_THING_MOVED))
            continue;
        const uint32_t args[3] = { grid_thing_sphere(thing, frame_va), thing_va,
                                   thing_va + (uint32_t)offsetof(GridThing, entry) };
        guest_thiscall(GRID_CELLS_SET_VA, list->grid, 3, args);
        thing->flags &= ~(uint32_t)GRID_THING_MOVED;
    }
}

/* thiscall, no arguments, plain ret; two spheres and four saved registers; the caller reads no result. The things go into
 * and out of the grid's lists: emitters_writes_decline. */
void emitters_glue_grid_things_moved(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x30u;
    grid_things_moved(g_ecx, entry - (uint32_t)sizeof(GridSphereFrame));
    g_esp = entry;
    guest_return(0);
}
