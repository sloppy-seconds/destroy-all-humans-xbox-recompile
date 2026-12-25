/*
 * How big something measures for level-of-detail decisions: the global settings
 * (0x00250E60) hold a scale and a bias per axis; the size of an object's extents is
 * measured against them.
 */
#include "readable.h"
#include "types/camera.h"
#include "types/draw_queue.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define MEASURE_GLOBALS_VA   0x00250E60u
#define MEASURE_DOUBLE_VA    0x00226194u   /* 2.0f */
#define MEASURE_REDUCED_VA   0x0022ADECu   /* 0.75f */
#define OBJECT_AS_CLASS_VA   0x00111540u   /* ecx -> the object itself, or the one it wraps (not readable yet) */

/* the global settings: a (scale, bias) pair for the first and third extents, then another
 * for the second */
typedef struct {
    uint8_t unknown_0x00[0x280];
    float   scale_first;        /* +0x280 */
    float   bias_first;         /* +0x284 */
    float   scale_second;       /* +0x288 */
    float   bias_second;        /* +0x28C */
} MeasureGlobals;
_Static_assert(offsetof(MeasureGlobals, scale_first) == 0x280, "MeasureGlobals layout");
_Static_assert(offsetof(MeasureGlobals, bias_second) == 0x28C, "MeasureGlobals layout");

typedef struct {
    uint8_t unknown_0x00[0x90];
    float   first;              /* +0x90 */
    float   second;             /* +0x94 */
    float   third;              /* +0x98 */
} MeasuredExtents;
_Static_assert(offsetof(MeasuredExtents, third) == 0x98, "MeasuredExtents layout");

/* the chains that lead from the measured object to its extents */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t extents; } ExtentsOwner;      /* +0x14 */
typedef struct { uint8_t unknown_0x00[0x04]; uint32_t extents; } ExtentsOwnerAt4;   /* +0x04 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t owner; } ExtentsHolder;       /* +0x18 */
typedef struct { uint32_t holder; } Indirection;
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t indirection; } HasIndirection; /* +0x28 */
_Static_assert(offsetof(ExtentsOwner, extents) == 0x14, "ExtentsOwner layout");
_Static_assert(offsetof(ExtentsOwnerAt4, extents) == 0x04, "ExtentsOwnerAt4 layout");
_Static_assert(offsetof(ExtentsHolder, owner) == 0x18, "ExtentsHolder layout");
_Static_assert(offsetof(HasIndirection, indirection) == 0x28, "HasIndirection layout");

enum { MEASURE_REDUCED = 0x01 };

typedef struct {
    uint8_t  unknown_0x00[0x08];
    uint8_t  flags;             /* +0x08 */
    uint8_t  unknown_0x09[0x33];
    uint32_t wrapped;           /* +0x3C */
    uint32_t direct;            /* +0x40 */
    uint32_t fallback;          /* +0x44 */
} Measured;
_Static_assert(offsetof(Measured, flags) == 0x08, "Measured layout");
_Static_assert(offsetof(Measured, wrapped) == 0x3C, "Measured layout");
_Static_assert(offsetof(Measured, fallback) == 0x44, "Measured layout");

/* the extents to measure: through the direct object's chain, else the fallback's own,
 * else the wrapped object's (resolved by 0x00111540) */
static const MeasuredExtents *measured_extents(const Measured *m)
{
    uint32_t extents;
    if (m->direct) {
        uint32_t holder = GUEST(const Indirection, GUEST(const HasIndirection, m->direct)->indirection)->holder;
        extents = GUEST(const ExtentsOwner, GUEST(const ExtentsHolder, holder)->owner)->extents;
    } else if (m->fallback) {
        extents = m->fallback;
    } else {
        uint32_t object = guest_thiscall(OBJECT_AS_CLASS_VA, m->wrapped, 0, NULL);
        extents = GUEST(const ExtentsOwnerAt4, GUEST(const ExtentsHolder, object)->owner)->extents;
    }
    return GUEST(const MeasuredExtents, extents);
}

/* 0x000AADB0: the squared size measure of an object, x87 rounded at every step:
 *   a = (scale_first * first + bias_first) + third
 *   b = third + (scale_second * second + bias_second)
 *   measure = min(a, b)   (a when b is above it; a is stored as a float first)
 *   when the object's reduced flag is set: measure *= 2.0 - 0.75
 *   result = measure * measure */
static double lod_measure_squared(const Measured *m)
{
    const MeasureGlobals *g = GUEST(const MeasureGlobals, GUEST_U32(MEASURE_GLOBALS_VA));
    const MeasuredExtents *e = measured_extents(m);
    float a = (float)x87_add(x87_add(x87_mul(g->scale_first, e->first), g->bias_first), e->third);
    double b = x87_add(e->third, x87_add(x87_mul(g->scale_second, e->second), g->bias_second));
    double measure = (b > a) ? (double)a : b;
    if (m->flags & MEASURE_REDUCED)
        measure = x87_mul(measure, x87_sub(*GUEST(const float, MEASURE_DOUBLE_VA), *GUEST(const float, MEASURE_REDUCED_VA)));
    return x87_mul(measure, measure);
}

/* thiscall, two arguments the routine ignores; the result is on the x87 stack */
void lod_glue_measure_squared(void)
{
    guest_return_st0(lod_measure_squared(GUEST(const Measured, g_ecx)));
    guest_return(8);
}

int lod_writes_measure_squared(GuestRange *out, int max)
{
    (void)out;
    (void)max;
    return 0;
}

/* ------------------------------------------------- the level-of-detail pass
 *
 * Once a game step every model near the camera asks for the detail level its distance calls
 * for, and, when it moves towards or away from the camera, for the next one it will need.
 * Each level has its own texture (LevelModel) and its own mesh (LevelState); a request goes to
 * the texture's class, which queues the reading from disc. */
#define VEC2_ADD_VA            0x000D4740u   /* registers: out, a; (b) */
#define VEC3_SUB_VA            0x000D4820u   /* registers: out, a; (b) */
#define VEC3_LENGTH_VA         0x000D4E40u   /* registers: v; result on the x87 */
#define SCALAR_ABS_VA          0x000D41A0u   /* (float), result on the x87 */
#define FLOAT_FLOOR_VA         0x000D41E0u
#define FLOAT_CEIL_VA          0x000D41C0u
#define FLOAT_TO_INTEGER_VA    0x00139AF0u   /* argument on the x87 */
#define RESOURCE_OWNER_VA      0x000DAAF0u   /* () -> the resource system */
#define RESOURCE_CURRENT_VA    0x000DB270u   /* registers: resource system -> what is loaded now */
#define LOD_INDEX_VA           0x000F34D0u   /* thiscall (distance) -> level */
#define LOD_LEVEL_DISTANCE_VA  0x000F3360u   /* thiscall (level), result on the x87 */
#define LOD_LEVEL_STEP_VA      0x000E2B90u   /* thiscall (level, +1 or -1) -> level, kept in range */
#define LEVEL_READY_VA         0x000F31F0u
#define MODEL_LEVEL_READY_VA   0x000F33B0u
#define MODEL_LEVEL_REQUEST_VA 0x000F30E0u
#define GRID_RECT_SET_VA       0x000F2A40u
#define GRID_COLLECT_VA        0x000F2C30u   /* thiscall (nodes, count, most) */
#define MODEL_LOD_UPDATE_VA    0x000E2C90u

#define LOD_LEVELS 6

typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t kind;                   /* +0x10  7: has detail levels */
    uint32_t bounds;                 /* +0x14  ModelBounds * */
    uint8_t  unknown_0x18[8];
    uint32_t textures[LOD_LEVELS];   /* +0x20  one a level */
    int32_t  levels;                 /* +0x38 */
} LevelModel;
_Static_assert(offsetof(LevelModel, kind) == 0x10, "LevelModel layout");
_Static_assert(offsetof(LevelModel, textures) == 0x20, "LevelModel layout");
_Static_assert(offsetof(LevelModel, levels) == 0x38, "LevelModel layout");
enum { MODEL_WITH_LEVELS = 7 };

typedef struct { uint8_t unknown_0x00[0x44]; ViewVec3 centre; float radius; } ModelBounds;
_Static_assert(offsetof(ModelBounds, radius) == 0x50, "ModelBounds layout");

/* what one drawn object knows about its model's levels */
typedef struct {
    uint8_t  unknown_0x00[0x40];
    uint32_t meshes[LOD_LEVELS];     /* +0x40 */
    int16_t  mesh_count;             /* +0x58 */
    int8_t   ready;                  /* +0x5A  a bit a level: found in memory */
    int8_t   missing;                /* +0x5B  a bit a level: looked for and not found */
    uint32_t checked_against;        /* +0x5C  what was loaded when those bits were set */
} LevelState;
_Static_assert(offsetof(LevelState, meshes) == 0x40, "LevelState layout");
_Static_assert(offsetof(LevelState, ready) == 0x5A, "LevelState layout");
_Static_assert(offsetof(LevelState, checked_against) == 0x5C, "LevelState layout");

typedef struct { uint32_t mesh, unknown_0x04, level; } LevelRequest;
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t is_ready, request; } LevelTextureClass;   /* +0x28 */
_Static_assert(offsetof(LevelTextureClass, request) == 0x2C, "LevelTextureClass layout");
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t loaded; } LoadedNow;
_Static_assert(offsetof(LoadedNow, loaded) == 0x2C, "LoadedNow layout");

static const LevelTextureClass *texture_class(uint32_t texture)
{
    return GUEST(const LevelTextureClass, *GUEST(const uint32_t, texture));
}

/* 0x000F31F0: is a level's texture and mesh in memory? The answer is remembered in two bits a
 * level until what is loaded changes; only a level neither bit knows is looked for. The bits
 * are signed bytes widened to 16 bits (kept: a level past 7 would test the sign). */
static bool level_ready(uint32_t state_va, uint32_t level, uint32_t loaded, uint32_t texture, uint32_t request_va)
{
    LevelState *state = GUEST(LevelState, state_va);
    const uint32_t bit = 1u << (level & 31u);

    if (state->checked_against != loaded) {
        state->checked_against = loaded;
        state->ready = 0;
        state->missing = 0;
    }
    if (!((uint16_t)(int8_t)(state->missing ^ state->ready) & (uint16_t)bit)) {
        const uint32_t arguments[2] = { request_va, loaded };
        *GUEST(LevelRequest, request_va) = (LevelRequest){ GUEST(const uint32_t, state_va + (uint32_t)offsetof(LevelState, meshes))[level], 0, level };
        if (guest_thiscall(texture_class(texture)->is_ready, texture, 2, arguments) & 0xFFu)
            state->ready = (int8_t)(state->ready | (int8_t)(uint8_t)bit);
        else
            state->missing = (int8_t)(state->missing | (int8_t)(uint8_t)bit);
    }
    return ((uint16_t)state->ready & (uint16_t)bit) != 0;
}

/* thiscall (level, loaded, texture); al. The request is the original's local: 12 bytes under
 * the return address, three pushes below it. */
void lod_glue_level_ready(void)
{
    const uint32_t entry = g_esp, request = entry - (uint32_t)sizeof(LevelRequest);
    bool ready;
    g_esp = request - 12u;
    ready = level_ready(g_ecx, GUEST_U32(entry + 4u), GUEST_U32(entry + 8u), GUEST_U32(entry + 12u), request);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (ready ? 1u : 0u);
    guest_return(12);
}

/* The routines of this pass end in a texture's virtual functions, which queue disc reads:
 * checked with DAH_READABLE=trace, never by running them twice. */
int lod_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x000F33B0: the same for a model: its own texture of that level, against what is loaded now */
static uint32_t model_level_ready(uint32_t model_va, uint32_t level, uint32_t state_va)
{
    const uint32_t owner = guest_thiscall(RESOURCE_OWNER_VA, model_va, 0, NULL);
    const uint32_t current = guest_thiscall(RESOURCE_CURRENT_VA, owner, 0, NULL);
    const uint32_t texture = GUEST(const uint32_t, model_va + (uint32_t)offsetof(LevelModel, textures))[level];
    const uint32_t arguments[3] = { level, GUEST(const LoadedNow, current)->loaded, texture };
    return guest_thiscall(LEVEL_READY_VA, state_va, 3, arguments);
}

/* thiscall (level, state); al, handed up from the call */
void lod_glue_model_level_ready(void)
{
    const uint32_t entry = g_esp, level = guest_arg(0), state = guest_arg(1);
    g_esp = entry - 4u;
    g_eax = model_level_ready(g_ecx, level, state);
    g_esp = entry;
    guest_return(8);
}

/* 0x000F6E40: the level a model is drawn at: the one the item asks for, or the next coarser one
 * whose texture and mesh are in memory (left in the item). False when there is none. */
static bool model_level_choose(uint32_t model_va, RenderItem *item, uint32_t *state)
{
    const LevelModel *model = GUEST(const LevelModel, model_va);
    const uint32_t owner = guest_thiscall(RESOURCE_OWNER_VA, model_va, 0, NULL);

    *state = item->model_state;              /* the original keeps it in its own argument */
    while (item->level < model->levels) {
        const uint32_t texture = GUEST(const uint32_t, model_va + (uint32_t)offsetof(LevelModel, textures))[item->level];
        const uint32_t current = guest_thiscall(RESOURCE_CURRENT_VA, owner, 0, NULL);
        const uint32_t arguments[3] = { (uint32_t)item->level, GUEST(const LoadedNow, current)->loaded, texture };
        if (guest_thiscall(LEVEL_READY_VA, *state, 3, arguments) & 0xFFu)
            return true;
        item->level++;
    }
    return item->level < model->levels;
}

/* thiscall (item); al */
void lod_glue_model_level_choose(void)
{
    const uint32_t entry = g_esp, model = g_ecx, item = guest_arg(0);
    bool found;
    g_esp = entry - 16u;
    found = model_level_choose(model, GUEST(RenderItem, item), GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (found ? 1u : 0u);
    guest_return(4);
}

/* 0x000F30E0: ask for a model's level to be read, with a priority. Returns the texture's answer. */
static uint32_t model_level_request(uint32_t model_va, uint32_t level, uint32_t priority, uint32_t state_va,
                                    uint32_t request_va)
{
    const uint32_t mesh = GUEST(const uint32_t, state_va + (uint32_t)offsetof(LevelState, meshes))[level];
    const uint32_t texture = GUEST(const uint32_t, model_va + (uint32_t)offsetof(LevelModel, textures))[level];
    const uint32_t arguments[2] = { request_va, priority };

    *GUEST(LevelRequest, request_va) = (LevelRequest){ mesh, 0, level };
    return guest_thiscall(texture_class(texture)->request, texture, 2, arguments);
}

/* thiscall (level, priority, state); the request is a local under the return address */
void lod_glue_model_level_request(void)
{
    const uint32_t entry = g_esp, request = entry - (uint32_t)sizeof(LevelRequest);
    const uint32_t level = guest_arg(0), priority = guest_arg(1), state = guest_arg(2);
    g_esp = request;
    g_eax = model_level_request(g_ecx, level, priority, state, request);
    g_esp = entry;
    guest_return(12);
}

#define LOD_SPEED_LEAST_VA   0x002342FCu     /* 1e-6 */
#define LOD_SPEED_MOST_VA    0x00234318u     /* 20.0 */
#define LOD_PRIORITY_LAST    0x1FF           /* nearer is more urgent: whole units, up to this */
#define LOD_PRIORITY_DETAIL  0x200u          /* or'ed in: a detail level */

static uint32_t lod_float_bits(float f)
{
    uint32_t bits;
    memcpy(&bits, &f, sizeof bits);
    return bits;
}

/* float to integer towards zero, as cvttss2si answers it */
static int32_t lod_truncate(float f)
{
    return (f >= -2147483648.0f && f < 2147483648.0f) ? (int32_t)f : INT32_MIN;
}

static int32_t lod_priority(int32_t units) { return units > LOD_PRIORITY_LAST ? LOD_PRIORITY_LAST : units; }

static bool model_level_is_ready(uint32_t model_va, uint32_t level, uint32_t state_va)
{
    const uint32_t arguments[2] = { level, state_va };
    return (guest_thiscall(MODEL_LEVEL_READY_VA, model_va, 2, arguments) & 0xFFu) != 0;
}

static void model_level_ask(uint32_t model_va, uint32_t level, int32_t priority, uint32_t state_va)
{
    const uint32_t arguments[3] = { level, (uint32_t)priority | LOD_PRIORITY_DETAIL, state_va };
    guest_thiscall(MODEL_LEVEL_REQUEST_VA, model_va, 3, arguments);
}

/* The distance from the camera to the model's surface (its bounding radius taken off), not
 * below 0; `offset_va` is the original's local for the vector between them. */
static float camera_distance(uint32_t node_va, const LevelModel *model, uint32_t offset_va)
{
    const uint32_t position = (uint32_t)(offsetof(CameraNode, world) + offsetof(ViewMat4, m[3]));
    const uint32_t node_position = node_va + position;
    float distance;

    guest_call(VEC3_SUB_VA, offset_va, GUEST(const SharedCamera, shared_camera_va())->node + position, 1, &node_position);
    guest_thiscall(VEC3_LENGTH_VA, offset_va, 0, NULL);
    distance = (float)x87_sub(guest_pop_st0(), GUEST(const ModelBounds, model->bounds)->radius);
    return distance > *GUEST(const float, GAME_FLOAT_0_VA) ? distance : 0.0f;
}

/* the level the model will want next, asked for when it is less than a second away:
 *   time = (that level's distance - distance) / speed     (left in *slot) */
static void model_next_level_ask(uint32_t model_va, uint32_t level, int direction, float distance,
                                 uint32_t state_va, float *slot)
{
    const uint32_t step[2] = { level, (uint32_t)direction };
    const uint32_t next = guest_thiscall(LOD_LEVEL_STEP_VA, model_va, 2, step);
    double level_distance;
    int32_t priority;

    if (model_level_is_ready(model_va, next, state_va))
        return;
    guest_thiscall(LOD_LEVEL_DISTANCE_VA, model_va, 1, &next);
    level_distance = guest_pop_st0();
    *slot = (float)x87_div(x87_sub(level_distance, distance), *slot);
    guest_push_st0(level_distance);
    priority = lod_priority((int32_t)guest_thiscall(FLOAT_TO_INTEGER_VA, 0, 0, NULL));
    guest_thiscall(RESOURCE_OWNER_VA, 0, 0, NULL);           /* its answer is not used (kept) */
    if (*GUEST(const float, GAME_FLOAT_1_VA) >= *slot)
        model_level_ask(model_va, next, priority, state_va);
}

/* 0x000E2C90: one drawn node's detail for a step of `*slot` seconds: ask for the level its
 * distance calls for, and, when its distance changes at a sensible speed, for the next one that
 * way. The speed towards the camera, then the time left, replace the step in its slot. */
static void model_lod_update(uint32_t node_va, float *slot, uint32_t offset_va)
{
    CameraNode *node = GUEST(CameraNode, node_va);
    const uint32_t model_va = node->lens, state_va = node->model_state;
    const LevelModel *model = GUEST(const LevelModel, model_va);
    uint32_t speed_bits, distance_bits, level;
    float distance, speed;
    int32_t priority;

    if (!model_va || model->kind != MODEL_WITH_LEVELS)
        return;
    distance = camera_distance(node_va, model, offset_va);
    *slot = (float)x87_div(x87_sub(node->camera_distance, distance), *slot);
    speed_bits = lod_float_bits(*slot);
    guest_thiscall(SCALAR_ABS_VA, 0, 1, &speed_bits);
    speed = (float)guest_pop_st0();
    priority = lod_priority(lod_truncate(distance));
    distance_bits = lod_float_bits(distance);
    level = guest_thiscall(LOD_INDEX_VA, model_va, 1, &distance_bits);
    if (!model_level_is_ready(model_va, level, state_va))
        model_level_ask(model_va, level, priority, state_va);
    if (speed > *GUEST(const float, LOD_SPEED_LEAST_VA) && *GUEST(const float, LOD_SPEED_MOST_VA) > speed)
        model_next_level_ask(model_va, level, distance > node->camera_distance ? 1 : -1, distance, state_va, slot);
    node->camera_distance = distance;
}

/* thiscall (step in seconds); the vector is a local 12 bytes under the return address */
void lod_glue_model_lod_update(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x28u;
    model_lod_update(g_ecx, GUEST(float, entry + 4u), entry - 12u);
    g_esp = entry;
    guest_return(4);
}

/* A map of square cells holding what stands in each (the nodes the pass looks at). */
typedef struct {
    uint8_t  unknown_0x00[8];
    int32_t  columns, rows;          /* +0x08 */
    uint8_t  unknown_0x10[8];
    float    cells_per_unit;         /* +0x18 */
    float    origin_x, origin_y;     /* +0x1C */
    int32_t  first_column, first_row;      /* +0x24  the rectangle to look at */
    int32_t  end_column, end_row;          /* +0x2C  one past it */
} CellGrid;
_Static_assert(offsetof(CellGrid, columns) == 0x08, "CellGrid layout");
_Static_assert(offsetof(CellGrid, cells_per_unit) == 0x18, "CellGrid layout");
_Static_assert(offsetof(CellGrid, first_column) == 0x24, "CellGrid layout");
_Static_assert(offsetof(CellGrid, end_row) == 0x30, "CellGrid layout");

static int32_t grid_line(float at, float origin, float cells_per_unit, uint32_t rounding_va)
{
    const uint32_t cells = lod_float_bits((at - origin) * cells_per_unit);
    guest_thiscall(rounding_va, 0, 1, &cells);               /* its result stays on the x87 */
    return (int32_t)guest_thiscall(FLOAT_TO_INTEGER_VA, 0, 0, NULL);
}

/* 0x000F2A40: choose the grid's rectangle of cells that covers [low, high]. An end below 0 means
 * the whole width or height (kept). Returns the number of rows. */
static int32_t grid_rect_set(CellGrid *grid, const ViewVec2 *low, const ViewVec2 *high)
{
    grid->first_column = grid_line(low->x, grid->origin_x, grid->cells_per_unit, FLOAT_FLOOR_VA);
    grid->first_row = grid_line(low->y, grid->origin_y, grid->cells_per_unit, FLOAT_FLOOR_VA);
    grid->end_column = grid_line(high->x, grid->origin_x, grid->cells_per_unit, FLOAT_CEIL_VA);
    grid->end_row = grid_line(high->y, grid->origin_y, grid->cells_per_unit, FLOAT_CEIL_VA);

    if (grid->first_column < 0)
        grid->first_column = 0;
    if (grid->first_row < 0)
        grid->first_row = 0;
    if (grid->end_column < 0 || grid->end_column > grid->columns)
        grid->end_column = grid->columns;
    if (grid->end_row < 0 || grid->end_row > grid->rows)
        grid->end_row = grid->rows;
    return grid->rows;
}

/* thiscall (low, high) */
void lod_glue_grid_rect_set(void)
{
    const uint32_t entry = g_esp;
    const ViewVec2 *low = GUEST(const ViewVec2, guest_arg(0)), *high = GUEST(const ViewVec2, guest_arg(1));
    g_esp = entry - 8u;
    g_eax = (uint32_t)grid_rect_set(GUEST(CellGrid, g_ecx), low, high);
    g_esp = entry;
    guest_return(8);
}

int lod_writes_grid_rect_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(CellGrid, first_column), 4u * sizeof(int32_t));
}

#define LOD_PASS_LOW_VA    0x00225C80u       /* -200.0 */
#define LOD_PASS_HIGH_VA   0x00225C7Cu       /* 200.0 */
#define LOD_PASS_NODES     1000u

typedef struct { uint8_t unknown_0x00[0x44]; uint32_t grid; } LodScene;            /* +0x44 */
_Static_assert(offsetof(LodScene, grid) == 0x44, "LodScene layout");

/* the original's locals, up to its return address */
typedef struct {
    int32_t  count;
    ViewVec2 margin, high, low;
    uint32_t nodes[LOD_PASS_NODES];
} LodPassFrame;
_Static_assert(offsetof(LodPassFrame, nodes) == 0x1C, "LodPassFrame layout");
_Static_assert(sizeof(LodPassFrame) == 0xFBC, "LodPassFrame layout");

/* 0x000E5150: the level-of-detail pass: every node in the grid's cells within 200 units of the
 * camera on the map (each axis; at most 1000 nodes) updates its detail for the step. */
static void lod_pass(const LodScene *scene, uint32_t step, uint32_t frame_va)
{
    const uint32_t eye_va = shared_camera_va() + (uint32_t)offsetof(SharedCamera, footprint);
    const uint32_t margin_va = frame_va + (uint32_t)offsetof(LodPassFrame, margin);
    const uint32_t high_va = frame_va + (uint32_t)offsetof(LodPassFrame, high);
    const uint32_t low_va = frame_va + (uint32_t)offsetof(LodPassFrame, low);
    const uint32_t rectangle[2] = { low_va, high_va };
    const uint32_t collect[3] = { frame_va + (uint32_t)offsetof(LodPassFrame, nodes), frame_va, LOD_PASS_NODES };
    LodPassFrame *f = GUEST(LodPassFrame, frame_va);
    const float below = *GUEST(const float, LOD_PASS_LOW_VA), above = *GUEST(const float, LOD_PASS_HIGH_VA);

    f->margin = (ViewVec2){ below, below };
    guest_call(VEC2_ADD_VA, low_va, eye_va, 1, &margin_va);
    f->margin = (ViewVec2){ above, above };
    guest_call(VEC2_ADD_VA, high_va, eye_va, 1, &margin_va);
    guest_thiscall(GRID_RECT_SET_VA, scene->grid, 2, rectangle);
    f->count = 0;
    guest_thiscall(GRID_COLLECT_VA, scene->grid, 3, collect);
    for (int32_t i = 0; i < f->count; i++) {
        const uint32_t node = f->nodes[i];
        GUEST(CameraNode, node)->flags &= ~(uint32_t)CAMERA_NODE_VISITED;
        guest_thiscall(MODEL_LOD_UPDATE_VA, node, 1, &step);
    }
}

/* thiscall (step in seconds, handed on as it came) */
void lod_glue_pass(void)
{
    const uint32_t entry = g_esp, step = guest_arg(0);
    const uint32_t frame = entry - (uint32_t)sizeof(LodPassFrame);
    g_esp = frame - 8u;
    lod_pass(GUEST(const LodScene, g_ecx), step, frame);
    g_esp = entry;
    guest_return(4);
}

/* ------------------------------------------------- fading out with distance */

#define QUAT_FROM_AXIS_ANGLE_VA 0x000D55D0u  /* registers: out, axis; (angle) */
#define QUAT_TO_MAT4_VA         0x000D58C0u  /* registers: out, quaternion */
#define MAT4_MULTIPLY_VA        0x000D6480u  /* registers: out, a; (b): out = a x b */
#define MAT4_INVERSE_RIGID_VA   0x000D69B0u  /* registers: out, matrix */
#define VEC3_LENGTH_SQ_VA       0x000D4EA0u  /* registers: v; result on the x87 */
#define VEC3_SCALE_VA           0x000D4A10u  /* registers: out, v; (float) */
#define VEC3_DOT_VA             0x000D4DD0u  /* registers: a, b; result on the x87 */
#define FADE_AXES_ANGLE         (-1.57079637f)     /* a quarter turn about x */

typedef struct {
    uint8_t unknown_0x00[0x30];
    float   fade_start, fade_end;    /* +0x30  distances, before the level-of-detail scale */
} FadeRange;
_Static_assert(offsetof(FadeRange, fade_start) == 0x30, "FadeRange layout");

typedef struct { float x, y, z, w; } FadeVec4;

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    ViewVec3 normal;                 /* +0x10 */
    uint32_t unknown_0x1C;
    ViewMat4 range;                  /* +0x20  depths start..end to 0..1, in the camera's axes */
    uint32_t unknown_0x60;
    ViewVec3 axis;                   /* +0x64 */
    FadeVec4 turn;                   /* +0x70 */
    ViewMat4 in_object;              /* +0x80 */
    ViewMat4 in_world;               /* +0xC0 */
} FadeFrame;
_Static_assert(offsetof(FadeFrame, axis) == 0x64, "FadeFrame layout");
_Static_assert(offsetof(FadeFrame, in_object) == 0x80, "FadeFrame layout");
_Static_assert(sizeof(FadeFrame) == 0x100, "FadeFrame layout");

/* the fade range as a matrix in the space of the camera's node: its z axis (as long as the
 * range) runs along the view, from `start` in front of the camera */
static void fade_range_matrix(uint32_t frame_va, float start, float length)
{
    const uint32_t angle = lod_float_bits(FADE_AXES_ANGLE);
    const uint32_t turn_va = frame_va + (uint32_t)offsetof(FadeFrame, turn);
    FadeFrame *f = GUEST(FadeFrame, frame_va);

    f->axis = (ViewVec3){ *GUEST(const float, GAME_FLOAT_1_VA), 0.0f, 0.0f };
    guest_call(QUAT_FROM_AXIS_ANGLE_VA, turn_va, frame_va + (uint32_t)offsetof(FadeFrame, axis), 1, &angle);
    guest_call(QUAT_TO_MAT4_VA, frame_va + (uint32_t)offsetof(FadeFrame, range), turn_va, 0, NULL);
    for (int i = 0; i < 3; i++)
        f->range.m[2][i] = f->range.m[2][i] * length;
    f->range.m[3][0] = 0.0f;
    f->range.m[3][1] = 0.0f - start;
    f->range.m[3][2] = 0.0f;
}

/* 0x000E8290: the plane (normal, offset) in an object's own space that measures how far a point
 * is through its fade range: 0 at the start distance from the camera, 1 at the end one, with
 *   distance = size_scale x fade + size_bias        (the level-of-detail scale)
 * The normal is the range's z axis over its squared length, the offset -(origin . normal). */
static void fade_plane(const FadeRange *fade, uint32_t node_va, float plane[4], uint32_t frame_va)
{
    const SharedCamera *camera = GUEST(const SharedCamera, shared_camera_va());
    const float start = fade->fade_start * camera->size_scale + camera->size_bias;
    const float end = fade->fade_end * camera->size_scale + camera->size_bias;
    const uint32_t range_va = frame_va + (uint32_t)offsetof(FadeFrame, range);
    const uint32_t in_world_va = frame_va + (uint32_t)offsetof(FadeFrame, in_world);
    const uint32_t in_object_va = frame_va + (uint32_t)offsetof(FadeFrame, in_object);
    const uint32_t normal_va = frame_va + (uint32_t)offsetof(FadeFrame, normal);
    const uint32_t inverse_va = node_va + (uint32_t)offsetof(CameraNode, inverse_world);
    CameraNode *node = GUEST(CameraNode, node_va);
    FadeFrame *f = GUEST(FadeFrame, frame_va);
    uint32_t argument;

    fade_range_matrix(frame_va, start, end - start);
    argument = GUEST(const SharedCamera, shared_camera_va())->node + (uint32_t)offsetof(CameraNode, world);
    guest_call(MAT4_MULTIPLY_VA, in_world_va, range_va, 1, &argument);
    if (node->flags & CAMERA_NODE_INVERSE_STALE) {
        guest_call(MAT4_INVERSE_RIGID_VA, inverse_va, node_va + (uint32_t)offsetof(CameraNode, world), 0, NULL);
        node->flags &= ~(uint32_t)CAMERA_NODE_INVERSE_STALE;
    }
    guest_call(MAT4_MULTIPLY_VA, in_object_va, in_world_va, 1, &inverse_va);

    f->normal = (ViewVec3){ f->in_object.m[2][0], f->in_object.m[2][1], f->in_object.m[2][2] };
    guest_thiscall(VEC3_LENGTH_SQ_VA, normal_va, 0, NULL);
    argument = lod_float_bits((float)x87_div(*GUEST(const float, GAME_FLOAT_1_VA), guest_pop_st0()));
    guest_call(VEC3_SCALE_VA, normal_va, normal_va, 1, &argument);
    plane[0] = f->normal.x;
    plane[1] = f->normal.y;
    plane[2] = f->normal.z;
    guest_call(VEC3_DOT_VA, in_object_va + (uint32_t)offsetof(ViewMat4, m[3]), normal_va, 0, NULL);
    plane[3] = (float)-guest_pop_st0();
}

/* thiscall (node, plane); the original aligns its frame to 16 */
void lod_glue_fade_plane(void)
{
    const uint32_t entry = g_esp, node = guest_arg(0), plane = guest_arg(1);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(FadeFrame);
    g_esp = frame;
    fade_plane(GUEST(const FadeRange, g_ecx), node, GUEST(float, plane), frame);
    g_esp = entry;
    guest_return(8);
}

int lod_writes_fade_plane(GuestRange *out, int max)
{
    const uint32_t node = guest_arg(0);
    int n = add_write_range(out, max, 0, guest_arg(1), sizeof(FadeVec4));
    n = add_write_range(out, max, n, node + (uint32_t)offsetof(CameraNode, flags), sizeof(uint32_t));
    return add_write_range(out, max, n, node + (uint32_t)offsetof(CameraNode, inverse_world), sizeof(ViewMat4));
}

/* 0x000F32E0 (slot +0x10 of the vtable 0x00234E6C, a mesh with detail levels): pass the
 * bounds update on to the mesh of every level, a mesh which serves several levels in a row
 * only once. Nothing happens without a first mesh. */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t update_bounds; } LevelMeshVtable;   /* +0x10  (argument) */
_Static_assert(offsetof(LevelMeshVtable, update_bounds) == 0x10, "LevelMeshVtable layout");

static uint32_t mesh_update_method(uint32_t mesh)
{
    return GUEST(const LevelMeshVtable, *GUEST(const uint32_t, mesh))->update_bounds;
}

static void level_meshes_update_bounds(const LevelState *state, uint32_t argument)
{
    if (state->mesh_count == 0 || !state->meshes[0])
        return;
    guest_thiscall(mesh_update_method(state->meshes[0]), state->meshes[0], 1, &argument);
    for (int32_t i = 1; i < state->mesh_count; i++)
        if (state->meshes[i] != state->meshes[i - 1])
            guest_thiscall(mesh_update_method(state->meshes[i]), state->meshes[i], 1, &argument);
}

/* thiscall, one argument passed on; ret 4; no result. The calls are made below the four saved
 * registers (the original saves the fourth after the first call). */
void lod_glue_level_meshes_update_bounds(void)
{
    const uint32_t entry = g_esp, argument = guest_arg(0);
    const LevelState *state = GUEST(const LevelState, g_ecx);
    g_esp = entry - 0x10u;
    level_meshes_update_bounds(state, argument);
    g_esp = entry;
    guest_return(4);
}

/* The mesh classes' updates: 0x000E7BD0 stores the bounding sphere and the matrix after it,
 * 0x000C7E80 nothing. The count word is read only; it is declared so that every path has a
 * range to compare. */
#define MESH_UPDATE_BOUNDED_VA 0x000E7BD0u
#define MESH_UPDATE_NOTHING_VA 0x000C7E80u
typedef struct { uint8_t unknown_0x00[0x44]; float sphere[4]; float matrix[15]; } BoundedMesh;   /* +0x44 */
_Static_assert(offsetof(BoundedMesh, sphere) == 0x44, "BoundedMesh layout");
_Static_assert(sizeof(BoundedMesh) == 0x90, "BoundedMesh layout");

int lod_writes_level_meshes_update_bounds(GuestRange *out, int max)
{
    const LevelState *state = GUEST(const LevelState, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(LevelState, mesh_count), sizeof(int16_t));
    if (state->mesh_count == 0 || !state->meshes[0])
        return n;
    for (int32_t i = 0; i == 0 || i < state->mesh_count; i++) {
        const uint32_t mesh = state->meshes[i];
        if (i && mesh == state->meshes[i - 1])
            continue;
        const uint32_t method = mesh_update_method(mesh);
        if (method == MESH_UPDATE_BOUNDED_VA)
            n = add_write_range(out, max, n, mesh + (uint32_t)offsetof(BoundedMesh, sphere),
                                (uint32_t)(sizeof(BoundedMesh) - offsetof(BoundedMesh, sphere)));
        else if (method != MESH_UPDATE_NOTHING_VA)
            return -1;
    }
    return n;
}

/* 0x000E23A0: take a drawn node apart: its own detail state is destroyed and freed, and the
 * object is left as its base class. (0x000E2300 builds one.) */
#define DRAWN_NODE_VTABLE      0x00234308u
#define DRAWN_NODE_BASE_VTABLE 0x0023407Cu
#define DESTROY_AND_FREE       1u
typedef struct { uint32_t destroy; } DetailStateVtable;   /* +0x00: (DESTROY_AND_FREE) */

static void drawn_node_destroy(CameraNode *node)
{
    const uint32_t state = node->model_state, free_it = DESTROY_AND_FREE;
    node->vtable = DRAWN_NODE_VTABLE;
    if (state)
        guest_thiscall(GUEST(const DetailStateVtable, GUEST_U32(state))->destroy, state, 1, &free_it);
    node->vtable = DRAWN_NODE_BASE_VTABLE;
}

/* thiscall, plain ret, one saved register; no result. The state classes' destructors free what
 * they own, more than one block for some: lod_writes_decline. */
void lod_glue_drawn_node_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    drawn_node_destroy(GUEST(CameraNode, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* ------------------------------------------------- drawing a model with detail levels */

#define LOD_BLEND_VA          0x000F6ED0u    /* thiscall (item), result on the x87 */
#define MODEL_LEVEL_CHOOSE_VA 0x000F6E40u    /* thiscall (item); al */
#define LOD_BLEND_LEAST_VA    0x00235018u    /* 1e-6 */

/* What LevelModel.textures holds are models of their own, one a level: these are the methods
 * the drawing uses. */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t draw;                   /* +0x10  (item) */
    uint8_t  unknown_0x14[0x14];
    uint32_t is_ready;               /* +0x28  (LevelRequest *, what is loaded); al */
} LevelDrawClass;
_Static_assert(offsetof(LevelDrawClass, draw) == 0x10, "LevelDrawClass layout");
_Static_assert(offsetof(LevelDrawClass, is_ready) == 0x28, "LevelDrawClass layout");

/* More of a LevelModel. */
enum { MODEL_BLENDS_LEVELS = 0x40 };
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint8_t  flags;                  /* +0x18  MODEL_... */
    uint8_t  unknown_0x19[0x2B];
    float    blend_rate;             /* +0x44  how fast the finer level gives way */
} BlendingModel;
_Static_assert(offsetof(BlendingModel, blend_rate) == 0x44, "BlendingModel layout");

/* The mirror a drawn thing is seen in a second time (0x000F2680 works out the mirrored matrix
 * from it): every level's own state needs it. */
typedef struct {
    uint8_t  unknown_0x00[0x14];
    ViewVec3 point;                  /* +0x14 */
    uint8_t  unknown_0x20[0x10];
    ViewVec3 normal;                 /* +0x30 */
} MirrorState;
_Static_assert(offsetof(MirrorState, point) == 0x14, "MirrorState layout");
_Static_assert(offsetof(MirrorState, normal) == 0x30, "MirrorState layout");

/* the model of the level the item now names */
static uint32_t item_level_model(uint32_t model_va, const RenderItem *item)
{
    return GUEST(const uint32_t, model_va + (uint32_t)offsetof(LevelModel, textures))[item->level];
}

static uint32_t item_level_mesh(uint32_t state_va, const RenderItem *item)
{
    return GUEST(const uint32_t, state_va + (uint32_t)offsetof(LevelState, meshes))[item->level];
}

static void item_level_draw(uint32_t model_va, uint32_t item_va)
{
    const uint32_t level = item_level_model(model_va, GUEST(const RenderItem, item_va));
    guest_thiscall(GUEST(const LevelDrawClass, GUEST_U32(level))->draw, level, 1, &item_va);
}

/* The finer level laid over the one just drawn, as strong as is left of its blend:
 * opacity x (1 - blend_rate x blend), the product held in 0 to 1. Nothing when it would hardly
 * show or is not in memory. The third word of the request is not set here (kept). */
static void item_finer_level_draw(uint32_t model_va, uint32_t item_va, uint32_t state_va, float blend,
                                  uint32_t request_va)
{
    RenderItem *item = GUEST(RenderItem, item_va);
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    LevelRequest *request = GUEST(LevelRequest, request_va);
    float gone, left;
    uint32_t owner, current, level, arguments[2];

    if (item->level <= 0)
        return;
    item->level--;
    gone = GUEST(const BlendingModel, model_va)->blend_rate * blend;
    if (!(gone > 0.0f))
        gone = 0.0f;
    else if (gone > one)
        gone = one;
    left = one - gone;
    if (!(left > *GUEST(const float, LOD_BLEND_LEAST_VA)))
        return;
    item->opacity = item->opacity * left;
    item->model_state = item_level_mesh(state_va, item);
    request->mesh = item->model_state;
    request->unknown_0x04 = 0;
    owner = guest_thiscall(RESOURCE_OWNER_VA, 0, 0, NULL);
    current = guest_thiscall(RESOURCE_CURRENT_VA, owner, 0, NULL);
    arguments[0] = request_va;
    arguments[1] = GUEST(const LoadedNow, current)->loaded;
    level = item_level_model(model_va, item);
    if (guest_thiscall(GUEST(const LevelDrawClass, GUEST_U32(level))->is_ready, level, 2, arguments) & 0xFFu)
        item_level_draw(model_va, item_va);
}

/* 0x000F6F70 (slot +0x10 of the vtable 0x00234C8C): draw a model at the detail level its
 * distance calls for, or the nearest one in memory; a model that blends its levels is drawn a
 * second time, one level finer and partly transparent. The level comes from the item's view
 * space, so two views a little apart can choose differently. The item keeps the last level
 * drawn, its state and its opacity (kept). */
static void level_model_draw(uint32_t model_va, uint32_t item_va, float *blend, uint32_t request_va)
{
    RenderItem *item = GUEST(RenderItem, item_va);
    uint32_t state_va, mesh_va;

    guest_thiscall(LOD_BLEND_VA, model_va, 1, &item_va);
    *blend = (float)guest_pop_st0();         /* the original keeps it in its own argument */
    if (!(guest_thiscall(MODEL_LEVEL_CHOOSE_VA, model_va, 1, &item_va) & 0xFFu))
        return;
    state_va = item->model_state;
    mesh_va = item_level_mesh(state_va, item);
    item->model_state = mesh_va;
    if (GUEST(const RenderNode, item->node)->flags & RENDER_NODE_SECOND_COPY) {
        const MirrorState mirror = *GUEST(const MirrorState, state_va);
        GUEST(MirrorState, mesh_va)->point = mirror.point;
        GUEST(MirrorState, mesh_va)->normal = mirror.normal;
    }
    item_level_draw(model_va, item_va);
    if (GUEST(const BlendingModel, model_va)->flags & MODEL_BLENDS_LEVELS)
        item_finer_level_draw(model_va, item_va, state_va, *blend, request_va);
}

/* thiscall (item); the request is a local under the return address, three registers below it.
 * The draws add to the queue: lod_writes_decline. */
void lod_glue_level_model_draw(void)
{
    const uint32_t entry = g_esp, request = entry - (uint32_t)sizeof(LevelRequest), item = guest_arg(0);
    g_esp = request - 12u;
    level_model_draw(g_ecx, item, GUEST(float, entry + 4u), request);
    g_esp = entry;
    guest_return(4);
}

/* ------------------------------------------------- a plane of fog that leans with the camera */

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t  unknown_0x00[0x14];
    ViewVec3 normal;                 /* +0x14 */
    ViewVec3 axis;                   /* +0x20 */
    float    length;                 /* +0x2C */
    ViewMat4 range;                  /* +0x30  start..end to 0..1, in the camera's axes */
    FadeVec4 turn;                   /* +0x70 */
    ViewMat4 in_object;              /* +0x80 */
    ViewMat4 in_world;               /* +0xC0 */
} CameraPlaneFrame;
_Static_assert(offsetof(CameraPlaneFrame, axis) == 0x20, "CameraPlaneFrame layout");
_Static_assert(offsetof(CameraPlaneFrame, turn) == 0x70, "CameraPlaneFrame layout");
_Static_assert(sizeof(CameraPlaneFrame) == 0x100, "CameraPlaneFrame layout");

#define QUARTER_TURN_VA       0x0023439Cu    /* 90.0f */
#define DEGREES_TO_RADIANS_VA 0x00225C1Cu
#define MAT4_ROW_TRANSFORM_VA 0x000D6830u    /* registers: out, v; (matrix): direction */

/* as fade_range_matrix, turned the way the caller says and starting at `start` along y */
static void camera_plane_range(uint32_t frame_va, float start, float end, float quarter_turns)
{
    const uint32_t angle = lod_float_bits((quarter_turns * *GUEST(const float, QUARTER_TURN_VA))
                                          * *GUEST(const float, DEGREES_TO_RADIANS_VA));
    const uint32_t turn_va = frame_va + (uint32_t)offsetof(CameraPlaneFrame, turn);
    CameraPlaneFrame *f = GUEST(CameraPlaneFrame, frame_va);

    f->axis = (ViewVec3){ *GUEST(const float, GAME_FLOAT_1_VA), 0.0f, 0.0f };
    guest_call(QUAT_FROM_AXIS_ANGLE_VA, turn_va, frame_va + (uint32_t)offsetof(CameraPlaneFrame, axis), 1, &angle);
    f->length = end - start;
    guest_call(QUAT_TO_MAT4_VA, frame_va + (uint32_t)offsetof(CameraPlaneFrame, range), turn_va, 0, NULL);
    for (int i = 0; i < 3; i++)
        f->range.m[2][i] = f->range.m[2][i] * f->length;
    f->range.m[3][0] = 0.0f;
    f->range.m[3][1] = start;
    f->range.m[3][2] = 0.0f;
}

/* 0x000F3CD0: a plane (normal, offset) in a node's own space that is 0 at `start` and 1 at
 * `end` along a line of the camera's node: its y axis turned about x by a number of quarter
 * turns. 0x000ECD20 and 0x000F4980 ask for two each, a quarter turn either way.
 *   normal = z / |z|^2, z the range's third row in the node's space;  offset = -(origin . normal) */
static void camera_plane_in_node(uint32_t node_va, float plane[4], uint32_t frame_va)
{
    const uint32_t normal_va = frame_va + (uint32_t)offsetof(CameraPlaneFrame, normal);
    const uint32_t in_world_va = frame_va + (uint32_t)offsetof(CameraPlaneFrame, in_world);
    const uint32_t in_object_va = frame_va + (uint32_t)offsetof(CameraPlaneFrame, in_object);
    const uint32_t inverse_va = node_va + (uint32_t)offsetof(CameraNode, inverse_world);
    const uint32_t camera_va = GUEST(const SharedCamera, shared_camera_va())->node + (uint32_t)offsetof(CameraNode, world);
    CameraPlaneFrame *f = GUEST(CameraPlaneFrame, frame_va);
    CameraNode *node = GUEST(CameraNode, node_va);
    uint32_t argument;

    guest_call(MAT4_MULTIPLY_VA, in_world_va, frame_va + (uint32_t)offsetof(CameraPlaneFrame, range), 1, &camera_va);
    if (node->flags & CAMERA_NODE_INVERSE_STALE) {
        guest_call(MAT4_INVERSE_RIGID_VA, inverse_va, node_va + (uint32_t)offsetof(CameraNode, world), 0, NULL);
        node->flags &= ~(uint32_t)CAMERA_NODE_INVERSE_STALE;
    }
    guest_call(MAT4_MULTIPLY_VA, in_object_va, in_world_va, 1, &inverse_va);

    f->axis = (ViewVec3){ 0.0f, 0.0f, *GUEST(const float, GAME_FLOAT_1_VA) };
    guest_call(MAT4_ROW_TRANSFORM_VA, normal_va, frame_va + (uint32_t)offsetof(CameraPlaneFrame, axis), 1, &in_object_va);
    guest_thiscall(VEC3_LENGTH_SQ_VA, normal_va, 0, NULL);
    argument = lod_float_bits((float)x87_div(*GUEST(const float, GAME_FLOAT_1_VA), guest_pop_st0()));
    guest_call(VEC3_SCALE_VA, normal_va, normal_va, 1, &argument);
    plane[0] = f->normal.x;
    plane[1] = f->normal.y;
    plane[2] = f->normal.z;
    guest_call(VEC3_DOT_VA, in_object_va + (uint32_t)offsetof(ViewMat4, m[3]), normal_va, 0, NULL);
    plane[3] = (float)-guest_pop_st0();
}

/* registers: node, plane; (start, end, quarter turns); no result. The original aligns its frame
 * to 16. */
void lod_glue_camera_plane_in_node(void)
{
    const uint32_t entry = g_esp, node = g_ecx, plane = g_edx;
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(CameraPlaneFrame);
    const float start = *GUEST(const float, entry + 4u), end = *GUEST(const float, entry + 8u);
    const float quarter_turns = *GUEST(const float, entry + 12u);
    g_esp = frame;
    camera_plane_range(frame, start, end, quarter_turns);
    camera_plane_in_node(node, GUEST(float, plane), frame);
    g_esp = entry;
    guest_return(12);
}

int lod_writes_camera_plane_in_node(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_edx, sizeof(FadeVec4));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(CameraNode, flags), sizeof(uint32_t));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(CameraNode, inverse_world), sizeof(ViewMat4));
}

/* ------------------------------------------------- things that come and go with distance */

/* A thing placed on the map: it has an object in the world only while someone is near enough.
 * (The same object as Measured above.) */
enum {
    PLACED_ALWAYS     = 0x1000,      /* there whatever the distance */
    PLACED_KINDS      = 0x000C,      /* one bit of each has to be allowed now */
    PLACED_CONDITIONS = 0x01F0,
};
typedef struct {
    uint32_t vtable;                 /* +0x00  PlacedThingVtable * */
    uint32_t unknown_0x04;
    uint32_t flags;                  /* +0x08  PLACED_... */
    uint8_t  unknown_0x0C[0x34];
    uint32_t object;                 /* +0x40  while it is in the world, or 0 */
    uint8_t  unknown_0x44[0x10];
    float    kept_amount;            /* +0x54  what the object is given back when it returns */
    int32_t  kept_number;            /* +0x58  -1: nothing kept */
} PlacedThing;
_Static_assert(offsetof(PlacedThing, flags) == 0x08, "PlacedThing layout");
_Static_assert(offsetof(PlacedThing, object) == 0x40, "PlacedThing layout");
_Static_assert(offsetof(PlacedThing, kept_amount) == 0x54, "PlacedThing layout");

typedef struct {
    uint8_t  unknown_0x00[0x2C];
    uint32_t present;                /* +0x2C  (); al: it has an object */
    uint8_t  unknown_0x30[8];
    uint32_t position;               /* +0x38  (); the address of its position */
} PlacedThingVtable;
_Static_assert(offsetof(PlacedThingVtable, present) == 0x2C, "PlacedThingVtable layout");
_Static_assert(offsetof(PlacedThingVtable, position) == 0x38, "PlacedThingVtable layout");

typedef struct {
    uint8_t  unknown_0x00[0x1C];
    int32_t  shut_out;               /* +0x1C  more than 0: nothing new comes in */
    uint8_t  unknown_0x20[0x2C];
    uint32_t allowed;                /* +0x4C  the PLACED_KINDS and PLACED_CONDITIONS of now */
} PlacementManager;
_Static_assert(offsetof(PlacementManager, shut_out) == 0x1C, "PlacementManager layout");
_Static_assert(offsetof(PlacementManager, allowed) == 0x4C, "PlacementManager layout");

#define PLACEMENT_MANAGER_GLOBAL_VA 0x0025B164u
#define LOD_MEASURE_SQUARED_VA      0x000AADB0u  /* thiscall (two unused), result on the x87 */
#define VEC3_DISTANCE_SQ_VA         0x000D4F40u  /* registers: a, b; result on the x87 */
#define PLACED_REMOVE_VA            0x000AAC70u  /* thiscall: take its object out of the world */
#define PLACED_AMOUNT_LEAST_VA      0x00230334u  /* 1e-6 */

/* The original's three arguments; it keeps two results in the first two. */
typedef struct {
    union { uint32_t from; float distance_sq; };
    union { uint32_t unused; float measure_sq; };
    float inner;                     /* the part of the measure within which nothing new appears */
} PlacedRangeSlots;

/* 0x000AB360 (slot +0x0C of the vtable 0x00230340): should a placed thing be in the world, seen
 * from a point? Always, when flagged so; else its kind and condition have to be allowed now, it
 * has to be nearer than its level-of-detail measure, and, when it is not there yet, new things
 * have to be let in and it has to be farther than `inner` of that, so that it does not appear
 * close by:   distance^2 < measure^2   and   measure^2 x inner < distance^2 */
static bool placed_wanted(uint32_t thing_va, PlacedRangeSlots *slots)
{
    const PlacedThing *thing = GUEST(const PlacedThing, thing_va);
    const uint32_t allowed = thing->flags & GUEST(const PlacementManager, GUEST_U32(PLACEMENT_MANAGER_GLOBAL_VA))->allowed;
    const uint32_t from = slots->from, arguments[2] = { slots->from, slots->unused };
    uint32_t position;
    double distance_sq;

    if (thing->flags & PLACED_ALWAYS)
        return true;
    if (!(allowed & PLACED_KINDS) || !(allowed & PLACED_CONDITIONS))
        return false;
    guest_thiscall(LOD_MEASURE_SQUARED_VA, thing_va, 2, arguments);
    slots->measure_sq = (float)guest_pop_st0();
    position = guest_thiscall(GUEST(const PlacedThingVtable, thing->vtable)->position, thing_va, 0, NULL);
    guest_call(VEC3_DISTANCE_SQ_VA, from, position, 0, NULL);
    distance_sq = guest_pop_st0();
    slots->distance_sq = (float)distance_sq;
    if (!(distance_sq < (double)slots->measure_sq))
        return false;
    if (guest_thiscall(GUEST(const PlacedThingVtable, thing->vtable)->present, thing_va, 0, NULL) & 0xFFu)
        return true;
    if (GUEST(const PlacementManager, GUEST_U32(PLACEMENT_MANAGER_GLOBAL_VA))->shut_out > 0)
        return false;
    return x87_mul(slots->measure_sq, slots->inner) < (double)slots->distance_sq;
}

/* thiscall (point, unused, inner: a float); al. Called below the two registers it saves. */
void lod_glue_placed_wanted(void)
{
    const uint32_t entry = g_esp;
    bool wanted;
    g_esp = entry - 8u;
    wanted = placed_wanted(g_ecx, GUEST(PlacedRangeSlots, entry + 4u));
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (wanted ? 1u : 0u);
    guest_return(12);
}

/* its own first two arguments; the methods it calls only answer (0x00066820, 0x00066850) */
int lod_writes_placed_wanted(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, 2u * sizeof(float));
}

typedef struct {
    uint8_t  unknown_0x00[0x50];
    uint32_t amount;                 /* +0x50  (); a float on the x87 */
    uint32_t number;                 /* +0x54  () */
} KeptStateClass;
_Static_assert(offsetof(KeptStateClass, number) == 0x54, "KeptStateClass layout");

/* 0x000AB240 (slot +0x20 of the vtable 0x00230340): a placed thing is no longer wanted: note
 * what its object has left (a number and an amount: not yet known which), so that it comes back
 * the same, and take the object out of the world. Once the amount kept is 0 there is nothing
 * more to note. */
static void placed_put_away(uint32_t thing_va)
{
    PlacedThing *thing = GUEST(PlacedThing, thing_va);
    uint32_t amount;

    if (!thing->object)
        return;
    amount = lod_float_bits(thing->kept_amount);
    guest_thiscall(SCALAR_ABS_VA, amount, 1, &amount);
    if (guest_pop_st0() > (double)*GUEST(const float, PLACED_AMOUNT_LEAST_VA)
        || thing->kept_amount != thing->kept_amount) {
        guest_thiscall(GUEST(const KeptStateClass, GUEST_U32(thing->object))->amount, thing->object, 0, NULL);
        thing->kept_amount = (float)guest_pop_st0();
        thing->kept_number = (int32_t)guest_thiscall(GUEST(const KeptStateClass, GUEST_U32(thing->object))->number,
                                                     thing->object, 0, NULL);
    } else {
        thing->kept_amount = 0.0f;
        thing->kept_number = -1;
    }
    guest_thiscall(PLACED_REMOVE_VA, thing_va, 0, NULL);
}

/* thiscall, no arguments; the original jumps to the last call, with nothing left of its own on
 * the stack. Taking an object out of the world has no bound: lod_writes_decline. */
void lod_glue_placed_put_away(void)
{
    placed_put_away(g_ecx);
    guest_return(0);
}

/* ---- the levels' states, and nodes in arrays ---- */

#define LEVEL_ALLOCATE_VA      0x0006B6F0u   /* (bytes) */
#define LEVEL_FREE_VA          0x0006B710u   /* (block) */
#define LEVEL_STATE_BASE_VA    0x000F25F0u   /* thiscall (): the base class's constructor */
#define LEVEL_STATE_VTABLE     0x00234E6Cu
#define LEVEL_STATE_FADE_VA    0x0022AD28u   /* 15.0f */
typedef struct { uint32_t vtable, name; } LodNamed;
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t make_state; } LevelMakesStateClass;    /* +0x20  () */
_Static_assert(offsetof(LevelMakesStateClass, make_state) == 0x20, "LevelMakesStateClass layout");
typedef struct {
    LevelState levels;
    float      unknown_0x60;     /* +0x60  starts at 15 */
} LevelStateNew;
_Static_assert(offsetof(LevelStateNew, unknown_0x60) == 0x60, "LevelStateNew layout");
_Static_assert(sizeof(LevelStateNew) == 0x64, "LevelStateNew size");

static uint32_t level_state_allocate(void)
{
    const uint32_t bytes = sizeof(LevelStateNew);
    const uint32_t state_va = guest_thiscall(LEVEL_ALLOCATE_VA, 0, 1, &bytes);
    LevelStateNew *state = GUEST(LevelStateNew, state_va);
    if (!state_va)
        return 0;
    guest_thiscall(LEVEL_STATE_BASE_VA, state_va, 0, NULL);
    GUEST(LodNamed, state_va)->vtable = LEVEL_STATE_VTABLE;
    state->levels.mesh_count = 0;
    state->levels.ready = 0;
    state->levels.missing = 0;
    state->levels.checked_against = 0;
    state->unknown_0x60 = *GUEST(const float, LEVEL_STATE_FADE_VA);
    return state_va;
}

/* 0x000F3430 (in the vtable of the models with levels, at 0x00234CAC): make the state one drawn
 * object keeps for such a model: a state from each level's own model, where a level that makes
 * none shares the one before it. A failed allocation is not tested (kept). */
static uint32_t level_model_make_state(uint32_t model_va)
{
    const LevelModel *model = GUEST(const LevelModel, model_va);
    const uint32_t state_va = level_state_allocate();
    LevelState *state = GUEST(LevelState, state_va);

    state->mesh_count = (int16_t)model->levels;
    for (int32_t i = 0; i < model->levels; i++) {
        const uint32_t level = model->textures[i];
        state->meshes[i] = guest_thiscall(GUEST(const LevelMakesStateClass, GUEST_U32(level))->make_state, level, 0, NULL);
        if (i > 0 && !state->meshes[i])
            state->meshes[i] = state->meshes[i - 1];
    }
    GUEST(LodNamed, state_va)->name = GUEST(const LodNamed, model_va)->name;
    return state_va;
}

/* thiscall, no arguments; plain ret; the result is the state. The levels are of any class:
 * lod_writes_decline. */
void lod_glue_level_model_make_state(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    g_eax = level_model_make_state(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000E1A90 (slot 0 of the vtable 0x00234308): destroy a scene node, or a whole array of them,
 * last first, and free what holds them when asked. An array's block starts 16 bytes before its
 * first node, with how many there are. Returns the block. */
#define NODE_DESTROY_VA 0x000E23A0u          /* thiscall () */
enum { NODES_FREE = 1, NODES_ARRAY = 2 };
typedef struct { int32_t count; uint32_t unknown_0x04[3]; } NodeArrayHead;
typedef struct { uint8_t bytes[0xF0]; } NodeInArray;

static uint32_t nodes_delete(uint32_t node_va, uint8_t how)
{
    uint32_t block = node_va;
    if (how & NODES_ARRAY) {
        block = node_va - (uint32_t)sizeof(NodeArrayHead);
        for (int32_t i = GUEST(const NodeArrayHead, block)->count - 1; i >= 0; i--)
            guest_thiscall(NODE_DESTROY_VA, node_va + (uint32_t)i * (uint32_t)sizeof(NodeInArray), 0, NULL);
    } else {
        guest_thiscall(NODE_DESTROY_VA, node_va, 0, NULL);
    }
    if (how & NODES_FREE)
        guest_thiscall(LEVEL_FREE_VA, 0, 1, &block);
    return block;
}

/* thiscall (how); ret 4; the result is the block. lod_writes_decline, as for one node. */
void lod_glue_nodes_delete(void)
{
    const uint32_t entry = g_esp;
    const uint8_t how = (uint8_t)guest_arg(0);
    g_esp = entry - (how & NODES_ARRAY ? 16u : 8u);
    g_eax = nodes_delete(g_ecx, how);
    g_esp = entry;
    guest_return(4);
}

/* 0x00086BB0: make the bounds of a character's model, and of the two others that belong to him, at least
 * 5 m: the sphere's radius and the three half sizes. The models are shared, so this stays. */
#define BOUNDS_LEAST_VA 0x00225C38u    /* 5.0 */
enum { BOUNDED_MODELS = 3 };
typedef struct { uint8_t unknown_0x00[0x38]; float half_size[3]; } ModelBox;             /* +0x38  of a ModelBounds */
_Static_assert(offsetof(ModelBox, half_size) == 0x38, "ModelBox layout");
typedef struct {
    uint8_t  unknown_0x000[0x28];
    uint32_t instance;               /* +0x028  its first word: the node */
    uint8_t  unknown_0x02C[0x138];
    uint32_t other[2];               /* +0x164, +0x168  objects of the same shape as far as +0x28 */
} BoundedCharacter;
_Static_assert(offsetof(BoundedCharacter, instance) == 0x28, "BoundedCharacter layout");
_Static_assert(offsetof(BoundedCharacter, other) == 0x164, "BoundedCharacter layout");
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t model; } BoundedNode;              /* +0x18  LevelModel * */

static uint32_t bounded_model(uint32_t character_va, uint32_t which)
{
    const BoundedCharacter *character = GUEST(const BoundedCharacter, character_va);
    const uint32_t object = which ? character->other[which - 1] : character_va;
    const uint32_t node = GUEST_U32(GUEST(const BoundedCharacter, object)->instance);
    return GUEST(const LevelModel, GUEST(const BoundedNode, node)->model)->bounds;
}

static void raise_to(float *value, float least)
{
    if (!(least < *value))           /* a value that is not a number becomes the least one (kept) */
        *value = least;
}

static void character_bounds_raise(uint32_t character_va)
{
    const float least = *GUEST(const float, BOUNDS_LEAST_VA);
    for (uint32_t which = 0; which < BOUNDED_MODELS; which++) {
        const uint32_t bounds = bounded_model(character_va, which);
        raise_to(&GUEST(ModelBounds, bounds)->radius, least);
        for (int axis = 0; axis < 3; axis++)
            raise_to(&GUEST(ModelBox, bounds)->half_size[axis], least);
    }
}

void lod_glue_character_bounds_raise(void)   /* thiscall, plain ret; no result */
{
    character_bounds_raise(g_ecx);
    guest_return(0);
}

int lod_writes_character_bounds_raise(GuestRange *out, int max)
{
    int n = 0;
    for (uint32_t which = 0; which < BOUNDED_MODELS; which++) {
        const uint32_t bounds = bounded_model(g_ecx, which);
        n = add_write_range(out, max, n, bounds + (uint32_t)offsetof(ModelBox, half_size), 3u * (uint32_t)sizeof(float));
        n = add_write_range(out, max, n, bounds + (uint32_t)offsetof(ModelBounds, radius), (uint32_t)sizeof(float));
    }
    return n;
}


/* 0x000F31A0: destroy the state of an object with detail levels: the first level's mesh, then every
 * other that is not the same as the one before it. */
typedef struct { uint32_t destroy; } LevelMeshDestroyClass;       /* +0x00  (1: free it too) */

static void level_mesh_delete(uint32_t mesh)
{
    const uint32_t free_it = 1;
    guest_thiscall(GUEST(const LevelMeshDestroyClass, GUEST_U32(mesh))->destroy, mesh, 1, &free_it);
}

static void level_state_destroy(uint32_t state_va)
{
    const LevelState *state = GUEST(const LevelState, state_va);
    GUEST(LodNamed, state_va)->vtable = LEVEL_STATE_VTABLE;
    if (state->meshes[0])
        level_mesh_delete(state->meshes[0]);
    for (int32_t i = 1; i < state->mesh_count; i++)
        if (state->meshes[i] != state->meshes[i - 1] && state->meshes[i])
            level_mesh_delete(state->meshes[i]);
    GUEST(LodNamed, state_va)->vtable = DRAWN_NODE_BASE_VTABLE;
}

/* thiscall, no arguments; plain ret; no result. The meshes are of many classes: lod_writes_decline. */
void lod_glue_level_state_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    level_state_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000F32D0 (slot +0x14 of the vtable 0x00234E6C): the levels found and not found are forgotten, and
 * the first level's mesh gets the call. */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t method_0x14; } LevelMeshResetClass;   /* +0x14  (argument) */
_Static_assert(offsetof(LevelMeshResetClass, method_0x14) == 0x14, "LevelMeshResetClass layout");

static void level_state_forget_found(LevelState *state, uint32_t argument)
{
    state->ready = 0;
    state->missing = 0;
    const uint32_t mesh = state->meshes[0];
    guest_thiscall(GUEST(const LevelMeshResetClass, GUEST_U32(mesh))->method_0x14, mesh, 1, &argument);
}

/* thiscall; the original only jumps to the mesh's method, which takes and pops one argument in every
 * class of mesh state (0x000C7E80 at 0x00234F9C: ret 4); no result. lod_writes_decline, as the mesh
 * may be of any of them. */
void lod_glue_level_state_forget_found(void)
{
    level_state_forget_found(GUEST(LevelState, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x000F3880: construct a level's model of the class 0x00234EA4 (0x000E9550 makes one). */
#define LEVEL_PART_MODEL_VTABLE     0x00234EA4u
#define LEVEL_NAMED_RECORD_VA       0x000E4F90u   /* thiscall (): makes the record at +0x98 */
#define LEVEL_NAMED_RECORD_BYTES    0xB4u
typedef struct {
    uint32_t vtable;
    uint32_t zero_0x04[3];       /* +0x04 */
    uint32_t kind;               /* +0x10  8 */
    uint32_t record;             /* +0x14  the record below */
    uint16_t zero_0x18;          /* +0x18 */
    uint8_t  unknown_0x1A[0x7E];
    uint8_t  own_record[LEVEL_NAMED_RECORD_BYTES];   /* +0x98 */
} LevelPartModel;
_Static_assert(offsetof(LevelPartModel, zero_0x18) == 0x18, "LevelPartModel layout");
_Static_assert(offsetof(LevelPartModel, own_record) == 0x98, "LevelPartModel layout");
enum { LEVEL_PART_MODEL_KIND = 8 };

static void level_part_model_construct(uint32_t model_va)
{
    LevelPartModel *model = GUEST(LevelPartModel, model_va);
    const uint32_t record = model_va + (uint32_t)offsetof(LevelPartModel, own_record);
    memset(model->zero_0x04, 0, sizeof model->zero_0x04);
    model->kind = LEVEL_PART_MODEL_KIND;
    model->zero_0x18 = 0;
    model->vtable = LEVEL_PART_MODEL_VTABLE;
    guest_thiscall(LEVEL_NAMED_RECORD_VA, record, 0, NULL);
    model->record = record;
}

/* thiscall, no arguments; plain ret; the result is the model */
void lod_glue_level_part_model_construct(void)
{
    const uint32_t entry = g_esp, model = g_ecx;
    g_esp = entry - 8u;
    level_part_model_construct(model);
    g_esp = entry;
    g_eax = model;
    guest_return(0);
}

int lod_writes_level_part_model_construct(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, (uint32_t)offsetof(LevelPartModel, unknown_0x1A));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(LevelPartModel, own_record), LEVEL_NAMED_RECORD_BYTES);
}
