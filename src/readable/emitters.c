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
