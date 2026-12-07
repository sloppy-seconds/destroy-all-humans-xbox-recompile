/*
 * Objects the title reaches through its global pointers, shared by every
 * readable routine that touches them. Layouts are partial: only fields some
 * routine uses are named; the rest is unknown_0xNN padding. Every named field
 * has an offsetof assert, so a wrong layout fails the build.
 */
#ifndef DAH_READABLE_TYPES_GLOBALS_H
#define DAH_READABLE_TYPES_GLOBALS_H

#include "../readable.h"

/* ---- 0x00250A9C: the object holding the stack of "current" values ----
 * Ten deep: entries, the top index (-1 = empty) and a copy of the top value. */
#define CONTEXT_OWNER_VA 0x00250A9Cu

typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t span_start;         /* +0x24 */
    uint32_t span_end;           /* +0x28 */
    uint32_t range_start;        /* +0x2C */
    uint32_t range_end;          /* +0x30 */
    uint8_t  unknown_0x34[0xD0 - 0x34];
    uint32_t entries[10];        /* +0xD0 */
    int32_t  top;                /* +0xF8 */
    uint32_t current;            /* +0xFC */
} ContextStack;
_Static_assert(offsetof(ContextStack, span_start) == 0x24, "ContextStack layout");
_Static_assert(offsetof(ContextStack, range_end) == 0x30, "ContextStack layout");
_Static_assert(offsetof(ContextStack, entries) == 0xD0, "ContextStack layout");
_Static_assert(offsetof(ContextStack, top) == 0xF8, "ContextStack layout");
_Static_assert(offsetof(ContextStack, current) == 0xFC, "ContextStack layout");

static inline uint32_t context_owner(void) { return GUEST_U32(CONTEXT_OWNER_VA); }
static inline ContextStack *context_stack(void) { return GUEST(ContextStack, context_owner()); }

/* ---- 0x00286884: an object with per-layer settings ----
 * What it is beyond that is not known yet. */
#define LAYER_OWNER_VA 0x00286884u

typedef struct {
    uint32_t field_0x00;
    uint32_t unknown_0x04[2];
    uint32_t field_0x0C;
    uint32_t unknown_0x10[2];
    uint32_t layer_settings;     /* +0x18  LayerSettings *, may be 0 */
} LayerOwner;
_Static_assert(offsetof(LayerOwner, field_0x0C) == 0x0C, "LayerOwner layout");
_Static_assert(offsetof(LayerOwner, layer_settings) == 0x18, "LayerOwner layout");

/* One value per collision layer (layer = flags & 31). The single value that
 * flag 0x400000 selects (+0x78) is slot 16 of the same table. */
enum { LAYER_SHARED_SLOT = 16 };

typedef struct {
    uint8_t  unknown_0x00[0x38];
    uint32_t per_layer[32];      /* +0x38 */
} LayerSettings;
_Static_assert(offsetof(LayerSettings, per_layer) == 0x38, "LayerSettings layout");
_Static_assert(offsetof(LayerSettings, per_layer[LAYER_SHARED_SLOT]) == 0x78, "LayerSettings layout");

static inline LayerOwner *layer_owner(void) { return GUEST(LayerOwner, GUEST_U32(LAYER_OWNER_VA)); }

/* ---- 0x00250E60: global settings ----
 * Frame timing: a flag picking one of two frame times, and a multiplier.
 * Level of detail: the size an item is measured against is
 * scale * size + bias. */
#define LOD_GLOBALS_VA 0x00250E60u

typedef struct {
    uint8_t  unknown_0x00[0x238];
    uint32_t alternate_frame_time; /* +0x238  nonzero: the other frame time */
    uint8_t  unknown_0x23C[0x27C - 0x23C];
    int32_t  frame_multiplier;   /* +0x27C */
    float    size_scale;         /* +0x280 */
    float    size_bias;          /* +0x284 */
} LodGlobals;
_Static_assert(offsetof(LodGlobals, alternate_frame_time) == 0x238, "LodGlobals layout");
_Static_assert(offsetof(LodGlobals, frame_multiplier) == 0x27C, "LodGlobals layout");
_Static_assert(offsetof(LodGlobals, size_scale) == 0x280, "LodGlobals layout");
_Static_assert(offsetof(LodGlobals, size_bias) == 0x284, "LodGlobals layout");

static inline const LodGlobals *lod_globals(void) { return GUEST(const LodGlobals, GUEST_U32(LOD_GLOBALS_VA)); }

/* ---- 0x00250AA0: the game clock ----
 * A millisecond counter, read as unsigned. */
#define GAME_CLOCK_VA 0x00250AA0u

typedef struct {
    uint8_t  unknown_0x00[0x28];
    uint32_t milliseconds;       /* +0x28 */
} GameClock;
_Static_assert(offsetof(GameClock, milliseconds) == 0x28, "GameClock layout");

static inline const GameClock *game_clock(void) { return GUEST(const GameClock, GUEST_U32(GAME_CLOCK_VA)); }

/* ---- 0x0027E73C: the handle table ----
 * 20-byte entries. A handle is a signed 16-bit index; negative handles and
 * those with bit 14 set are reserved and name no entry. The object's kind
 * is at +0x10. Free entries are found through a stack of 16-bit indices
 * (HANDLE_FREE_*); a handle handed out is the index | 0x4000. */
#define HANDLE_TABLE_VA       0x0027E73Cu
#define HANDLE_FREE_COUNT_VA  0x00251A28u
#define HANDLE_FREE_STACK_VA  0x0027DF30u
#define HANDLE_ISSUED         0x4000u

typedef struct {
    uint32_t use_count;          /* +0x00 */
    uint32_t object;             /* +0x04  HandleObject * */
    uint32_t owner;              /* +0x08  set when the handle is issued */
    uint32_t field_0x0C;         /* +0x0C  cleared when issued */
    uint32_t unknown_0x10;
} HandleEntry;
_Static_assert(sizeof(HandleEntry) == 20, "HandleEntry size");
_Static_assert(offsetof(HandleEntry, owner) == 0x08, "HandleEntry layout");

typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t kind;               /* +0x10 */
    uint8_t  unknown_0x14[8];
    uint32_t field_0x1C;         /* +0x1C */
} HandleObject;
_Static_assert(offsetof(HandleObject, kind) == 0x10, "HandleObject layout");
_Static_assert(offsetof(HandleObject, field_0x1C) == 0x1C, "HandleObject layout");

static inline int handle_is_reserved(int16_t h) { return h < 0 || (h & 0x4000); }
static inline const HandleObject *handle_object(int16_t h)
{
    return GUEST(const HandleObject, GUEST(const HandleEntry, HANDLE_TABLE_VA)[h].object);
}

/* ---- 0x00286768: the world ----
 * Its clock (+0x0C, seconds), two bump arenas from +0x14 (leaves.c) and an
 * object list at +0x30D8 (containers.c). */
#define WORLD_VA 0x00286768u

/* A bump arena: data, then its fill level. An allocation stores its size
 * in a dword and returns the space after it; nothing checks the bound. */
typedef struct { uint8_t data[0x2000]; uint32_t level; } BumpArena8K;
typedef struct { uint8_t data[0x1000]; uint32_t level; } BumpArena4K;

typedef struct {
    uint8_t     unknown_0x00[0x0C];
    float       now;             /* +0x0C */
    uint32_t    unknown_0x10;
    BumpArena8K arena_a;         /* +0x14, level at +0x2014 */
    uint8_t     unknown_0x2018[0x10];
    BumpArena4K arena_b;         /* +0x2028, level at +0x3028 */
} World;
_Static_assert(offsetof(World, now) == 0x0C, "World layout");
_Static_assert(offsetof(World, arena_a.level) == 0x2014, "World layout");
_Static_assert(offsetof(World, arena_b) == 0x2028, "World layout");
_Static_assert(offsetof(World, arena_b.level) == 0x3028, "World layout");

static inline uint32_t world_va(void) { return GUEST_U32(WORLD_VA); }
static inline World *world(void) { return GUEST(World, world_va()); }

#endif
