/*
 * The drawables: how a mesh, a layered ground mesh, a field of swaying plants, a shadow volume
 * and a flat sprite put themselves into the draw queue (types/draw_queue.h). Each is a virtual
 * method of its model class (+0x10 draw, +0x14 draw the shadow volume) called by the scene's
 * pass (0x000F6420) with a RenderItem: where the thing is in view space, its lights, its fog.
 *
 * Positions: every matrix queued here is item.object_to_view x the shared camera's projection.
 * object_to_view already holds the camera's view matrix. The sprites of 0x000E9090 have no
 * matrix: their corners are screen positions.
 */
#include "types/draw_queue.h"

#include <stdbool.h>
#include <string.h>

#define MATERIAL_REGISTER_VA      0x000EA010u  /* thiscall (material, layer): makes it the current one */
#define ENTRY_INIT_VA             0x000E9ED0u  /* thiscall, twelve arguments */
#define ENTRY_ADD_VA              0x000E7000u  /* thiscall (shader, flags, the four counts) */
#define VISIBILITY_TEST_ADD_VA    0x000E7080u  /* thiscall (spot size, point) -> test number */
#define TRANSFORM_ADD_VA          0x000E6FD0u
#define TEXTURE_IS_KIND_2_VA      0x000E6310u  /* registers: texture; al */
#define TEXTURE_IS_KIND_3_VA      0x000E62E0u
#define ITEM_LIGHT_VA             0x000F7C90u
#define ITEM_FOG_VA               0x000F55E0u  /* registers: item, plane; (where the colour goes) */
#define FADE_PLANE_VA             0x000E8290u  /* thiscall (node, plane) */
#define FACING_MATRIX_VA          0x000EF3B0u  /* thiscall (item, out, frame) */
#define RESOURCE_TOUCH_VA         0x0019FDD0u
#define MESH_DRAW_VA              0x000EF570u
#define MESH_DRAW_DEPTH_VA        0x000EFAD0u
#define MESH_DRAW_TINT_VA         0x000EFD40u
#define MESH_DRAW_GLOW_VA         0x000EF890u

#define MAT4_COPY_VA              0x000D6100u  /* registers: out, matrix */
#define MAT4_MULTIPLY_TURNED_VA   0x000D64A0u  /* registers: out, a; (b): out = transpose(a x b) */
#define MAT4_TRANSPOSE_VA         0x000D6960u  /* registers: out, matrix */
#define MAT4_INVERSE_RIGID_VA     0x000D69B0u  /* registers: out, matrix */
#define MAT4_COPY_SCALED_VA       0x000E1730u  /* registers: out, matrix; (factor for its 3x3) */
#define VEC3_TRANSFORM_DIRECTION_VA 0x000D6830u  /* registers: out, v; (matrix) */
#define VEC3_TRANSFORM_POINT_VA   0x000D68C0u  /* registers: out, v; (matrix) */
#define VEC3_SCALE_BY_VA          0x000D4A90u  /* thiscall in place; (float) */
#define VEC3_SCALE_VA             0x000D4A10u  /* registers: out, v; (float) */
#define VEC3_ADD_VA               0x000D4770u  /* registers: out, a; (b) */
#define VEC3_SUB_VA               0x000D4820u  /* registers: out, a; (b): out = a - b */
#define VEC3_CROSS_VA             0x000D5070u  /* registers: out, a; (b) */
#define VEC3_NORMALIZE_VA         0x000D5010u  /* thiscall in place */
#define VEC3_LENGTH_SQ_VA         0x000D4EA0u  /* registers: v; result on the x87 */
#define SCALAR_DIV_SQRT_VA        0x000D4170u  /* (a, b): a / sqrt(b), on the x87 */
#define SCALAR_ABS_VA             0x000D41A0u  /* (float), on the x87 */
#define SCALAR_SIN_VA             0x000D44D0u  /* (float), on the x87 */
#define FLOAT_TO_INTEGER_VA       0x00139AF0u  /* argument on the x87 */

#define DEPTH_KEY_RANGE_VA        0x00233620u  /* 1048576.0f */
#define COLOUR_CHANNEL_MAX_VA     0x002342B8u  /* 255.0f */
#define COLOUR_CHANNEL_MINUS_VA   0x00234D00u  /* -255.0f */
#define TWO_VA                    0x00226194u

/* The vertex programs (0x000EEE60 makes them): four tables by what the object has, each with one
 * program for each kind of material. */
#define MESH_SHADER_KINDS 6
#define SHADERS_UNLIT_VA          0x00283888u
#define SHADERS_LIT_VA            0x002838A0u
#define SHADERS_UNLIT_COLOURS_VA  0x002838B8u
#define SHADERS_LIT_COLOURS_VA    0x002838D0u
#define SHADER_SHADOW_VA          0x002838E8u
#define SHADER_TINT_VA            0x002838ECu
#define SHADER_GROUND_VA          0x00283830u
#define SHADER_PLANTS_VA          0x0028373Cu
#define SHADER_SKINNED_SHADOW_VA  0x00283880u
#define SHADER_SPRITE_VA          0x0027DB40u

static uint32_t render_queue_va(void) { return GUEST_U32(RENDER_QUEUE_GLOBAL_VA); }
static RenderQueue *render_queue(void) { return GUEST(RenderQueue, render_queue_va()); }

static uint32_t draw_float_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

/* float to integer towards zero, as cvttss2si answers it */
static int32_t draw_truncate(float f)
{
    return (f >= -2147483648.0f && f < 2147483648.0f) ? (int32_t)f : INT32_MIN;
}

static uint32_t projection_va(void)
{
    return shared_camera_va() + (uint32_t)offsetof(SharedCamera, projection);
}

/* ------------------------------------------------- adding to the queue's arrays */

/* 0x000E6FD0: the next free matrix of the queue; the entries added from now on use it. Returns
 * its address. */
static uint32_t transform_add(RenderQueue *queue)
{
    const uint16_t number = queue->transform_count;
    queue->transform = number;
    queue->transform_count = (uint16_t)(number + 1);
    return queue->transforms + number * (uint32_t)sizeof(ViewMat4);
}

/* the queue in ecx; plain ret */
void draw_glue_transform_add(void)
{
    g_eax = transform_add(GUEST(RenderQueue, g_ecx));
    guest_return(0);
}

int draw_writes_transform_add(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(RenderQueue));
}

/* A new placement with nothing in it; the entries added from now on use it. */
static uint32_t placement_add(void)
{
    RenderQueue *queue = render_queue();
    const uint16_t number = queue->placement_count;
    const uint32_t placement_va = queue->placements + number * (uint32_t)sizeof(RenderPlacement);
    RenderPlacement *placement = GUEST(RenderPlacement, placement_va);

    queue->placement = (int16_t)number;
    placement->reflection = RENDER_NOTHING;
    placement->lighting = RENDER_NOTHING;
    placement->fog_colour = 0;
    placement->colour_scale = 0;
    placement->colour_offset = 0;
    queue->placement_count = (uint16_t)(number + 1);
    return placement_va;
}

/* A new set of lights for the current placement. */
static uint32_t lighting_add(void)
{
    RenderQueue *queue = render_queue();
    const uint16_t number = queue->lighting_count;
    GUEST(RenderPlacement, queue->placements)[queue->placement].lighting = number;
    queue->lighting_count = (uint16_t)(number + 1);
    return queue->lightings + number * (uint32_t)sizeof(RenderLighting);
}

static uint32_t reflection_add(void)
{
    RenderQueue *queue = render_queue();
    const uint16_t number = queue->reflection_count;
    GUEST(RenderPlacement, queue->placements)[queue->placement].reflection = number;
    queue->reflection_count = (uint16_t)(number + 1);
    return queue->reflections + number * (uint32_t)sizeof(RenderReflection);
}

/* Where the next command goes. */
static uint32_t commands_end(void)
{
    const RenderQueue *queue = render_queue();
    return queue->commands + queue->command_count * (uint32_t)sizeof(uint32_t);
}

static void command_add(const uint32_t *words, uint32_t count)
{
    RenderQueue *queue = render_queue();
    for (uint32_t i = 0; i < count; i++)
        GUEST(uint32_t, queue->commands)[queue->command_count + i] = words[i];
    queue->command_count += count;
}

static void command_constants(uint32_t first, uint32_t values_va, uint32_t count)
{
    const uint32_t words[4] = { RENDER_COMMAND_CONSTANTS, first, values_va, count };
    command_add(words, 4);
}

static void command_end(void)
{
    const uint32_t word = RENDER_COMMAND_END;
    command_add(&word, 1);
}

static void material_register(uint32_t material_va, uint32_t layer)
{
    const uint32_t arguments[2] = { material_va, layer };
    guest_thiscall(MATERIAL_REGISTER_VA, render_queue_va(), 2, arguments);
}

static void buffers_set(uint32_t vertices, int16_t stride, uint32_t indices)
{
    RenderQueue *queue = render_queue();
    queue->indices = indices;
    queue->vertices = vertices;
    queue->vertex_stride = stride;
    queue->second_vertices = 0;
    queue->morph_vertices[0] = 0;
}

/* The part of the buffers one entry draws. */
typedef struct { uint32_t first_vertex, vertex_count, first_index, primitives; } EntrySpan;

/* An entry with its own pass number; a full queue drops it. (0x000E7000, written out in each
 * drawable that needs it.) */
static void entry_add(uint32_t shader, uint32_t flags, EntrySpan span, uint32_t pass)
{
    RenderQueue *queue = render_queue();
    const uint16_t number = queue->entry_count;
    if (number >= RENDER_ENTRIES)
        return;
    queue->entry_count = (uint16_t)(number + 1);
    const uint32_t arguments[12] = {
        shader, flags, render_queue_va(), queue->transform, (uint16_t)queue->placement,
        span.first_vertex, span.vertex_count, span.first_index, span.primitives,
        queue->view_serial, queue->group, pass,
    };
    guest_thiscall(ENTRY_INIT_VA, queue->entries + number * (uint32_t)sizeof(RenderEntry), 12, arguments);
}

/* An entry whose pass number is its material's. */
static void entry_add_by_material(uint32_t shader, uint32_t flags, EntrySpan span)
{
    const uint32_t arguments[6] = {
        shader, flags, span.first_vertex, span.vertex_count, span.first_index, span.primitives,
    };
    guest_thiscall(ENTRY_ADD_VA, render_queue_va(), 6, arguments);
}

/* What the entries sort by: (1 - (d - near) / (far - near)) x 1048576, d held in near to far. */
static int32_t depth_key(float distance)
{
    const SharedCamera *camera = GUEST(const SharedCamera, GUEST_U32(CAMERA_GLOBAL_COPY_VA));
    const float near_z = camera->near_z, far_z = camera->far_z;
    float d = distance > near_z ? distance : near_z;
    if (d > far_z)
        d = far_z;
    return draw_truncate((*GUEST(const float, GAME_FLOAT_1_VA) - (d - near_z) / (far_z - near_z))
                         * *GUEST(const float, DEPTH_KEY_RANGE_VA));
}

/* ------------------------------------------------- what adding to the queue writes */

/* How much a drawable adds in one call: entries at most, the rest exactly. */
typedef struct { uint32_t placements, transforms, lightings, reflections, entries, commands, materials; } QueueUse;

/* The queue itself and the new end of each array. The entries stop at the allocation; the other
 * arrays are written at the same places whether or not they are full (the original never asks). */
static int queue_ranges(GuestRange *out, int max, int n, const QueueUse *use)
{
    const RenderQueue *q = render_queue();
    const uint32_t room = q->entry_count < RENDER_ENTRIES ? RENDER_ENTRIES - q->entry_count : 0u;
    const uint32_t entries = use->entries < room ? use->entries : room;

    n = add_write_range(out, max, n, render_queue_va(), sizeof(RenderQueue));
    n = add_write_range(out, max, n, q->placements + q->placement_count * (uint32_t)sizeof(RenderPlacement),
                        use->placements * (uint32_t)sizeof(RenderPlacement));
    n = add_write_range(out, max, n, q->transforms + q->transform_count * (uint32_t)sizeof(ViewMat4),
                        use->transforms * (uint32_t)sizeof(ViewMat4));
    n = add_write_range(out, max, n, q->lightings + q->lighting_count * (uint32_t)sizeof(RenderLighting),
                        use->lightings * (uint32_t)sizeof(RenderLighting));
    n = add_write_range(out, max, n, q->reflections + q->reflection_count * (uint32_t)sizeof(RenderReflection),
                        use->reflections * (uint32_t)sizeof(RenderReflection));
    n = add_write_range(out, max, n, q->entries + q->entry_count * (uint32_t)sizeof(RenderEntry),
                        entries * (uint32_t)sizeof(RenderEntry));
    n = add_write_range(out, max, n, q->materials + q->material_count * (uint32_t)sizeof(uint32_t),
                        use->materials * (uint32_t)sizeof(uint32_t));
    return add_write_range(out, max, n, q->commands + q->command_count * (uint32_t)sizeof(uint32_t),
                           use->commands * (uint32_t)sizeof(uint32_t));
}

/* A material gets its number in the queue the first time it is used in a frame: its slot, and
 * one more word of the queue's table. Each is counted once however often the drawable uses it. */
static int material_ranges(GuestRange *out, int max, int n, uint32_t material_va, QueueUse *use)
{
    const uint32_t slot_va = material_va + (uint32_t)offsetof(RenderMaterial, slot);
    if (GUEST(const RenderMaterial, material_va)->slot != RENDER_NOTHING)
        return n;
    for (int i = 0; i < n; i++)
        if (out[i].va == slot_va)
            return n;
    use->materials++;
    return add_write_range(out, max, n, slot_va, sizeof(uint16_t));
}

/* The inverse of a node's world matrix, worked out again when it is stale. */
static int node_inverse_ranges(GuestRange *out, int max, int n, uint32_t node_va)
{
    n = add_write_range(out, max, n, node_va + (uint32_t)offsetof(RenderNode, flags), sizeof(uint32_t));
    return add_write_range(out, max, n, node_va + (uint32_t)offsetof(RenderNode, inverse_world), sizeof(ViewMat4));
}

/* resources.c: what 0x0019FDD0 writes */
int resources_touch_ranges(GuestRange *out, int max, int n, uint32_t handle_va);

/* ------------------------------------------------- light and fog */

typedef struct {
    uint8_t  unknown_0x00[0x1C];
    ViewVec3 colour;             /* +0x1C */
    float    full_within;        /* +0x28  distances, times the lamp's node's size */
    float    gone_beyond;        /* +0x2C */
} LampLight;
_Static_assert(offsetof(LampLight, full_within) == 0x28, "LampLight layout");

#define COLOUR_BLACK_VA 0x00278BECu          /* what a missing lamp shines */

/* the original's locals, at its own addresses */
typedef struct { uint8_t unknown_0x00[0x3C]; ViewVec3 lamp; } LightFrame;
_Static_assert(sizeof(LightFrame) == 0x48, "LightFrame layout");

static void node_inverse_refresh(uint32_t node_va)
{
    RenderNode *node = GUEST(RenderNode, node_va);
    if (node->flags & CAMERA_NODE_INVERSE_STALE) {
        guest_call(MAT4_INVERSE_RIGID_VA, node_va + (uint32_t)offsetof(RenderNode, inverse_world),
                   node_va + (uint32_t)offsetof(RenderNode, world), 0, NULL);
        node->flags &= ~(uint32_t)CAMERA_NODE_INVERSE_STALE;
    }
}

/* A direction in the world, seen from inside a node. */
static void direction_into_node(uint32_t out_va, uint32_t direction_va, uint32_t node_va)
{
    node_inverse_refresh(node_va);
    const uint32_t inverse_va = node_va + (uint32_t)offsetof(RenderNode, inverse_world);
    guest_call(VEC3_TRANSFORM_DIRECTION_VA, out_va, direction_va, 1, &inverse_va);
}

/* 1 - (d^2 - near^2) / (far^2 - near^2), held in 0 to 1 */
static float lamp_strength(float distance_sq, float full_within, float gone_beyond)
{
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    const float full_sq = full_within * full_within;
    const float strength = one - (distance_sq - full_sq) / (gone_beyond * gone_beyond - full_sq);
    if (!(strength > 0.0f))
        return 0.0f;
    return strength > one ? one : strength;
}

/* One lamp: the direction to it in the object's space, as long as the lamp is strong there. */
static void lamp_light(RenderLighting *lights, const RenderItem *item, const RenderLamp *lamp, int32_t i,
                       float inverse_size, uint32_t frame_va)
{
    const uint32_t offset_va = frame_va + (uint32_t)offsetof(LightFrame, lamp);
    const ViewVec3 *offset = &GUEST(const LightFrame, frame_va)->lamp;
    const LampLight *light = GUEST(const LampLight, lamp->light);
    const float scale = GUEST(const RenderNode, lamp->node)->size * inverse_size;
    const uint32_t place_va = lamp->node + (uint32_t)offsetof(RenderNode, world.m[3]);
    const uint32_t inverse_va = item->node + (uint32_t)offsetof(RenderNode, inverse_world);
    uint32_t arguments[2];
    float distance_sq;

    node_inverse_refresh(item->node);
    guest_call(VEC3_TRANSFORM_POINT_VA, offset_va, place_va, 1, &inverse_va);
    guest_thiscall(VEC3_LENGTH_SQ_VA, offset_va, 0, NULL);
    distance_sq = (float)guest_pop_st0();
    arguments[0] = draw_float_bits(lamp_strength(distance_sq, light->full_within * scale, light->gone_beyond * scale));
    arguments[1] = draw_float_bits(distance_sq);
    guest_thiscall(SCALAR_DIV_SQRT_VA, arguments[0], 2, arguments);
    arguments[0] = draw_float_bits((float)guest_pop_st0());
    guest_thiscall(VEC3_SCALE_BY_VA, offset_va, 1, arguments);
    lights->directions_x[i] = offset->x;
    lights->directions_y[i] = offset->y;
    lights->directions_z[i] = offset->z;
    lights->lamp_colours[i] = light->colour;
}

/* 0x000F7C90: the lights on a drawn object, for the vertex programs: the sun's direction turned
 * into the object's space, its colour and the ambient light, and up to three lamps. Answers
 * whether the object is to be drawn lit: it has a sun and at least one lamp reaches it. The
 * lights are taken from the queue either way. */
static bool item_light(uint32_t item_va, uint32_t frame_va)
{
    const RenderItem *item = GUEST(const RenderItem, item_va);
    const uint32_t lighting_va = lighting_add(), sun_va = item->sun;
    const RenderLamp *lamps = GUEST(const RenderLamp, item_va + (uint32_t)offsetof(RenderItem, lamps));
    const SunLight *sun = GUEST(const SunLight, sun_va);
    RenderLighting *lights = GUEST(RenderLighting, lighting_va);
    uint32_t inverse_size;
    int32_t count;

    if (!sun_va)
        return false;
    direction_into_node(lighting_va, sun_va + (uint32_t)offsetof(SunLight, direction), item->node);
    inverse_size = draw_float_bits(GUEST(const RenderNode, item->node)->inverse_size);
    guest_thiscall(VEC3_SCALE_BY_VA, lighting_va, 1, &inverse_size);
    lights->ambient = sun->ambient;
    lights->sun_colour = sun->colour;
    count = item->lamp_count;
    if (count == 0)
        return false;
    const float object_inverse_size = GUEST(const RenderNode, item->node)->inverse_size;
    for (int32_t i = 0; i < count; i++)
        lamp_light(lights, item, &lamps[i], i, object_inverse_size, frame_va);
    for (int32_t i = count > 0 ? count : 0; i < RENDER_LAMPS; i++)
        lights->lamp_colours[i] = *GUEST(const ViewVec3, COLOUR_BLACK_VA);
    lights->directions_z[RENDER_LAMPS] = lights->sun_direction.z;
    lights->directions_x[RENDER_LAMPS] = lights->sun_direction.x;
    lights->directions_y[RENDER_LAMPS] = lights->sun_direction.y;
    return true;
}

/* thiscall (item), the object unused; al */
void draw_glue_item_light(void)
{
    const uint32_t entry = g_esp, item = guest_arg(0);
    const uint32_t frame = entry - (uint32_t)sizeof(LightFrame);
    bool lit;
    g_esp = frame;
    lit = item_light(item, frame);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (lit ? 1u : 0u);
    guest_return(4);
}

/* The current placement's word, the new set of lights (0x000F8040 collects at most the three
 * lamps it has room for), and the item's node. */
int draw_writes_item_light(GuestRange *out, int max)
{
    const QueueUse use = { .lightings = 1 };
    const RenderQueue *queue = render_queue();
    int n = queue_ranges(out, max, 0, &use);
    n = add_write_range(out, max, n, queue->placements + (uint32_t)(int32_t)queue->placement * (uint32_t)sizeof(RenderPlacement),
                        sizeof(RenderPlacement));
    return node_inverse_ranges(out, max, n, GUEST(const RenderItem, guest_arg(0))->node);
}

/* 0x000E9E80: a fog colour (red, green, blue from 0 to 1) as the 0x00RRGGBB Direct3D takes. The
 * original adds up the negated red and green and subtracts them:
 *   b x 255 - (((r x -255) << 8) + g x -255) << 8 */
static uint32_t colour_channel(float channel, uint32_t factor_va)
{
    guest_push_st0(x87_mul((double)channel, (double)*GUEST(const float, factor_va)));
    return guest_thiscall(FLOAT_TO_INTEGER_VA, 0, 0, NULL);
}

static uint32_t fog_colour(const ViewVec3 *colour)
{
    uint32_t minus = colour_channel(colour->x, COLOUR_CHANNEL_MINUS_VA) << 8;
    minus = (minus + colour_channel(colour->y, COLOUR_CHANNEL_MINUS_VA)) << 8;
    return colour_channel(colour->z, COLOUR_CHANNEL_MAX_VA) - minus;
}

/* one stack argument, the colour's address; it goes on into D3DDevice_SetRenderState_FogColor
 * with the packed colour in that argument's place, and that routine returns for it */
#define D3D_SET_FOG_COLOR_VA 0x001D84D0u

void draw_glue_fog_colour_set(void)
{
    const uint32_t colour = fog_colour(GUEST(const ViewVec3, guest_arg(0)));
    GUEST_U32(g_esp + 4u) = colour;
    guest_tail_jump(D3D_SET_FOG_COLOR_VA, g_ecx);
}

/* Direct3D writes its push buffer and, when that is full, waits for the graphics processor and
 * starts another: no bound. Checked with DAH_READABLE=trace. */
int draw_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* ------------------------------------------------- meshes */

/* The flags at +0x18 of a mesh (0x80, 0x100 and 0x200 are read by 0x000EF3B0: view.c). */
enum {
    MESH_FADES       = 0x0020,               /* draw it in two passes, as a half faded one */
    MESH_FACES_EYE   = 0x0040,
    MESH_GLOWS       = 0x0400,               /* by how much of its middle is not hidden */
    MESH_REFLECTS    = 0x1000,
    MESH_TINTS       = 0x2000,
};

typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint16_t flags;              /* +0x18  MESH_... */
    uint8_t  unknown_0x1A[0x3C - 0x1A];
    uint32_t materials;          /* +0x3C  RenderMaterial *[] */
    uint8_t  unknown_0x40[8];
    uint32_t resource;           /* +0x48  ResourceHandle * (resources.c) */
    uint32_t parts;              /* +0x4C  MeshPart[] */
    int32_t  part_count;         /* +0x50 */
    uint32_t shadow_volume;      /* +0x54  ShadowVolume * */
} Mesh;
_Static_assert(offsetof(Mesh, materials) == 0x3C, "Mesh layout");
_Static_assert(offsetof(Mesh, resource) == 0x48, "Mesh layout");
_Static_assert(offsetof(Mesh, shadow_volume) == 0x54, "Mesh layout");

typedef struct {
    uint32_t vertices;           /* +0x00  D3D vertex buffer */
    uint32_t vertex_colours;     /* +0x04  a second one, or 0 */
    uint32_t indices;            /* +0x08 */
    uint8_t  unknown_0x0C[8];
    int16_t  vertex_stride;      /* +0x14 */
    int16_t  colour_stride;      /* +0x16 */
    int16_t  strip_count;        /* +0x18 */
    uint8_t  unknown_0x1A[2];
    uint32_t strips;             /* +0x1C  MeshStrip[] */
} MeshPart;
_Static_assert(offsetof(MeshPart, strips) == 0x1C, "MeshPart layout");
_Static_assert(sizeof(MeshPart) == 0x20, "MeshPart layout");

typedef struct {
    uint16_t first_vertex, vertex_count, first_index, index_count;
    int16_t  material;           /* +0x08 */
    uint8_t  unknown_0x0A[2];
} MeshStrip;
_Static_assert(sizeof(MeshStrip) == 0x0C, "MeshStrip layout");

typedef struct { uint8_t unknown_0x00[0x40]; uint32_t materials; } MeshInstance;   /* +0x40 */
_Static_assert(offsetof(MeshInstance, materials) == 0x40, "MeshInstance layout");

/* The item's own materials, else those of the instance, else the mesh's. */
static uint32_t mesh_materials(const Mesh *mesh, const RenderItem *item)
{
    if (item->materials)
        return item->materials;
    return item->model_state ? GUEST(const MeshInstance, item->model_state)->materials : mesh->materials;
}

static uint32_t strip_material(uint32_t materials_va, const MeshStrip *strip)
{
    return GUEST(const uint32_t, materials_va)[strip->material];
}

static bool material_hidden(uint32_t material_va)
{
    return (GUEST(const RenderMaterial, material_va)->flags & MATERIAL_HIDDEN) != 0;
}

/* A strip of n indexes is n - 2 triangles. */
static EntrySpan strip_span(const MeshStrip *strip)
{
    return (EntrySpan){ strip->first_vertex, strip->vertex_count, strip->first_index,
                        (uint16_t)(strip->index_count - 2) };
}

/* The state every entry of an object shares: its opacity, and the far side of its bounding
 * sphere to sort by. */
static void item_state_set(const RenderItem *item)
{
    render_queue()->opacity = item->opacity;
    render_queue()->depth_key = depth_key(item->radius + item->centre.z);
}

static void part_buffers_set(const MeshPart *part)
{
    buffers_set(part->vertices, part->vertex_stride, part->indices);
}

static void part_colours_set(const MeshPart *part)
{
    render_queue()->second_vertices = part->vertex_colours;
    render_queue()->second_stride = part->colour_stride;
}

static uint32_t mesh_shader(const MeshPart *part, uint32_t material_flags, bool lit)
{
    unsigned kind = 0;
    uint32_t table;
    if (material_flags & MATERIAL_SHADER_4)
        kind = 4;
    else if (material_flags & MATERIAL_SHADER_2)
        kind = 2;
    else if (material_flags & MATERIAL_SHADER_5)
        kind = 5;
    if (lit)
        table = part->vertex_colours ? SHADERS_LIT_COLOURS_VA : SHADERS_LIT_VA;
    else
        table = part->vertex_colours ? SHADERS_UNLIT_COLOURS_VA : SHADERS_UNLIT_VA;
    return GUEST(const uint32_t, table)[kind];
}

/* 0x000EF570: queue a mesh, one entry for each strip whose material is not hidden, with the
 * vertex program its lights, vertex colours and material ask for. With pass 0xFFFF the entries
 * are ordered by material. */
static void mesh_draw(const Mesh *mesh, const RenderItem *item, bool lit, uint32_t *flags, uint32_t pass)
{
    const uint32_t materials = mesh_materials(mesh, item);

    item_state_set(item);
    *flags |= RENDER_FLAG_1;                 /* the original keeps it in its own third argument */
    for (int32_t p = 0; p < mesh->part_count; p++) {
        const MeshPart *part = &GUEST(const MeshPart, mesh->parts)[p];
        const MeshStrip *strips = GUEST(const MeshStrip, part->strips);
        part_buffers_set(part);
        part_colours_set(part);
        for (int32_t s = 0; s < part->strip_count; s++) {
            const uint32_t material = strip_material(materials, &strips[s]);
            uint32_t shader;
            if (material_hidden(material))
                continue;
            material_register(material, GUEST(const RenderNode, item->node)->flags & RENDER_NODE_CASTS_SHADOW
                                            ? RENDER_LAYER_CASTER : RENDER_LAYER_SOLID);
            shader = mesh_shader(part, GUEST(const RenderMaterial, material)->flags, lit);
            if ((uint16_t)pass == RENDER_NO_PASS)
                entry_add_by_material(shader, *flags, strip_span(&strips[s]));
            else
                entry_add(shader, *flags, strip_span(&strips[s]), pass);
        }
    }
}

/* thiscall (item, lit: a byte, flags, pass) */
void draw_glue_mesh_draw(void)
{
    mesh_draw(GUEST(const Mesh, g_ecx), GUEST(const RenderItem, guest_arg(0)), (guest_arg(1) & 0xFFu) != 0,
              GUEST(uint32_t, g_esp + 12u), guest_arg(3));
    guest_return(16);
}

/* The strips a mesh can add in one pass, each at most one entry; and their materials' slots. */
static int mesh_material_ranges(GuestRange *out, int max, int n, uint32_t mesh_va, uint32_t item_va, QueueUse *use)
{
    const Mesh *mesh = GUEST(const Mesh, mesh_va);
    const uint32_t materials = mesh_materials(mesh, GUEST(const RenderItem, item_va));
    for (int32_t p = 0; p < mesh->part_count; p++) {
        const MeshPart *part = &GUEST(const MeshPart, mesh->parts)[p];
        for (int32_t s = 0; s < part->strip_count && n >= 0; s++) {
            use->entries++;
            n = material_ranges(out, max, n, strip_material(materials, &GUEST(const MeshStrip, part->strips)[s]), use);
        }
    }
    return n;
}

/* Shared by the four ways to queue a mesh: the queue, an entry a strip, the materials. */
int draw_writes_mesh(GuestRange *out, int max)
{
    QueueUse use = { 0 };
    int n = mesh_material_ranges(out, max, 0, g_ecx, guest_arg(0), &use);
    return queue_ranges(out, max, n, &use);
}

/* 0x000EFAD0: queue a mesh into the depth buffer only, so that when it is then drawn half
 * transparent its far side does not show through its near side. */
static void mesh_draw_depth(const Mesh *mesh, const RenderItem *item, uint32_t *materials, uint32_t *flags, uint32_t pass)
{
    *materials = mesh_materials(mesh, item);  /* the original keeps it in its own first argument */
    render_queue()->keep_write_off = 1;
    render_queue()->write_off = 1;
    item_state_set(item);
    *flags |= RENDER_FLAG_1;
    for (int32_t p = 0; p < mesh->part_count; p++) {
        const MeshPart *part = &GUEST(const MeshPart, mesh->parts)[p];
        const MeshStrip *strips = GUEST(const MeshStrip, part->strips);
        part_buffers_set(part);
        part_colours_set(part);
        for (int32_t s = 0; s < part->strip_count; s++) {
            const uint32_t material = strip_material(*materials, &strips[s]);
            if (material_hidden(material))
                continue;
            const uint32_t shader = *GUEST(const uint32_t, part->vertex_colours ? SHADERS_UNLIT_COLOURS_VA
                                                                                : SHADERS_UNLIT_VA);
            material_register(material, RENDER_LAYER_SOLID);
            entry_add(shader, *flags, strip_span(&strips[s]), pass);
        }
    }
    render_queue()->keep_write_off = 0;
}

/* thiscall (item, flags, pass) */
void draw_glue_mesh_draw_depth(void)
{
    mesh_draw_depth(GUEST(const Mesh, g_ecx), GUEST(const RenderItem, guest_arg(0)), GUEST(uint32_t, g_esp + 4u),
                    GUEST(uint32_t, g_esp + 8u), guest_arg(2));
    guest_return(12);
}

/* 0x000EFD40 and 0x000EF890: queue a mesh in one of the special layers with one vertex program
 * for all of it, ordered by material. The tint draws strips with a hidden material too (kept). */
typedef struct { uint8_t layer; bool with_hidden; uint32_t shader_va; } MeshStyle;

static void mesh_draw_plain(const Mesh *mesh, const RenderItem *item, uint32_t *materials, uint32_t *flags,
                            const MeshStyle *style)
{
    *materials = mesh_materials(mesh, item);  /* the original keeps it in its own first argument */
    item_state_set(item);
    *flags |= RENDER_FLAG_1;
    for (int32_t p = 0; p < mesh->part_count; p++) {
        const MeshPart *part = &GUEST(const MeshPart, mesh->parts)[p];
        const MeshStrip *strips = GUEST(const MeshStrip, part->strips);
        part_buffers_set(part);
        for (int32_t s = 0; s < part->strip_count; s++) {
            const uint32_t material = strip_material(*materials, &strips[s]);
            if (!style->with_hidden && material_hidden(material))
                continue;
            material_register(material, RENDER_LAYER_SOLID);
            render_queue()->layer = style->layer;
            entry_add(*GUEST(const uint32_t, style->shader_va), *flags, strip_span(&strips[s]),
                      render_queue()->material);
        }
    }
}

static void mesh_draw_tint(const Mesh *mesh, const RenderItem *item, uint32_t *materials, uint32_t *flags)
{
    static const MeshStyle tint = { RENDER_LAYER_TINT, true, SHADER_TINT_VA };
    mesh_draw_plain(mesh, item, materials, flags, &tint);
}

static void mesh_draw_glow(const Mesh *mesh, const RenderItem *item, uint32_t *materials, uint32_t *flags)
{
    static const MeshStyle glow = { RENDER_LAYER_GLOW, false, SHADERS_UNLIT_VA };
    mesh_draw_plain(mesh, item, materials, flags, &glow);
}

/* thiscall (item, flags) */
void draw_glue_mesh_draw_tint(void)
{
    mesh_draw_tint(GUEST(const Mesh, g_ecx), GUEST(const RenderItem, guest_arg(0)), GUEST(uint32_t, g_esp + 4u),
                   GUEST(uint32_t, g_esp + 8u));
    guest_return(8);
}

/* thiscall (item, flags) */
void draw_glue_mesh_draw_glow(void)
{
    mesh_draw_glow(GUEST(const Mesh, g_ecx), GUEST(const RenderItem, guest_arg(0)), GUEST(uint32_t, g_esp + 4u),
                   GUEST(uint32_t, g_esp + 8u));
    guest_return(8);
}

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t lit;                /* +0x18  a byte, over what the slot held before (kept) */
    uint8_t  unknown_0x1C[8];
    ViewVec3 spot;               /* +0x24 */
    ViewMat4 facing;             /* +0x30  the mesh turned to the eye, in view space */
    ViewMat4 facing_node;        /* +0x70  the same in the camera node's space */
} MeshFrame;
_Static_assert(offsetof(MeshFrame, spot) == 0x24, "MeshFrame layout");
_Static_assert(sizeof(MeshFrame) == 0xB0, "MeshFrame layout");

/* object to clip space, columns first: to_view x the shared camera's projection */
static void transform_project(uint32_t out_va, uint32_t to_view_va)
{
    const uint32_t projection = projection_va();
    guest_call(MAT4_MULTIPLY_TURNED_VA, out_va, to_view_va, 1, &projection);
}

static uint32_t camera_node_va(void) { return GUEST(const SharedCamera, shared_camera_va())->node; }

/* The matrices reflections are worked out with, for a mesh that keeps its own orientation. */
static void mesh_reflection(uint32_t item_va, MeshFrame *f)
{
    const RenderItem *item = GUEST(const RenderItem, item_va);
    const uint32_t reflection = reflection_add();
    uint32_t argument;

    guest_call(MAT4_TRANSPOSE_VA, reflection, item_va, 0, NULL);
    argument = draw_float_bits(GUEST(const RenderNode, item->node)->inverse_size);
    guest_call(MAT4_COPY_SCALED_VA, reflection, reflection, 1, &argument);
    f->lit = camera_node_va();
    node_inverse_refresh(f->lit);
    argument = f->lit + (uint32_t)offsetof(RenderNode, inverse_world);
    guest_call(MAT4_MULTIPLY_TURNED_VA, reflection + (uint32_t)offsetof(RenderReflection, to_camera_node),
               item->node + (uint32_t)offsetof(RenderNode, world), 1, &argument);
    guest_call(MAT4_TRANSPOSE_VA, reflection + (uint32_t)offsetof(RenderReflection, camera_node_world),
               camera_node_va() + (uint32_t)offsetof(RenderNode, world), 0, NULL);
}

/* The same for one that turns to the eye. */
static void mesh_reflection_facing(uint32_t mesh_va, uint32_t item_va, uint32_t frame_va)
{
    const uint32_t reflection = reflection_add();
    const uint32_t facing_node = frame_va + (uint32_t)offsetof(MeshFrame, facing_node);
    MeshFrame *f = GUEST(MeshFrame, frame_va);

    guest_call(MAT4_TRANSPOSE_VA, reflection, frame_va + (uint32_t)offsetof(MeshFrame, facing), 0, NULL);
    f->lit = camera_node_va();
    node_inverse_refresh(f->lit);
    const uint32_t arguments[3] = { item_va, facing_node, f->lit + (uint32_t)offsetof(RenderNode, inverse_world) };
    guest_thiscall(FACING_MATRIX_VA, mesh_va, 3, arguments);
    guest_call(MAT4_TRANSPOSE_VA, reflection + (uint32_t)offsetof(RenderReflection, to_camera_node), facing_node, 0, NULL);
    guest_call(MAT4_TRANSPOSE_VA, reflection + (uint32_t)offsetof(RenderReflection, camera_node_world),
               camera_node_va() + (uint32_t)offsetof(RenderNode, world), 0, NULL);
}

static void mesh_place(uint32_t mesh_va, uint32_t item_va, uint32_t transform_va, uint32_t frame_va)
{
    const Mesh *mesh = GUEST(const Mesh, mesh_va);
    if (mesh->flags & MESH_FACES_EYE) {
        const uint32_t facing = frame_va + (uint32_t)offsetof(MeshFrame, facing);
        const uint32_t arguments[3] = { item_va, facing, shared_camera_va() + (uint32_t)offsetof(SharedCamera, view) };
        guest_thiscall(FACING_MATRIX_VA, mesh_va, 3, arguments);
        transform_project(transform_va, facing);
        if (mesh->flags & MESH_REFLECTS)
            mesh_reflection_facing(mesh_va, item_va, frame_va);
    } else {
        transform_project(transform_va, item_va);
        if (mesh->flags & MESH_REFLECTS)
            mesh_reflection(item_va, GUEST(MeshFrame, frame_va));
    }
}

#define GLOW_SPOT_SIZE_VA 0x0022918Cu        /* 16.0f, pixels */

/* A glow: first a small spot at the mesh's origin is drawn invisibly to count how much of it is
 * not hidden; the glow is as bright as last frame's count says. */
static void mesh_queue_glow(uint32_t mesh_va, uint32_t item_va, uint32_t frame_va)
{
    const RenderItem *item = GUEST(const RenderItem, item_va);
    const uint32_t start = commands_end();
    const uint32_t result[3] = { RENDER_COMMAND_TEST_RESULT, *GUEST(const uint32_t, GLOW_SPOT_SIZE_VA),
                                 GUEST(const RenderNode, item->node)->visibility_test };
    const uint32_t spot[2] = { draw_float_bits(16.0f), frame_va + (uint32_t)offsetof(MeshFrame, spot) };
    const uint32_t arguments[2] = { item_va, 0 };
    uint32_t test;

    command_add(result, 3);
    GUEST(MeshFrame, frame_va)->spot = (ViewVec3){ 0.0f, 0.0f, 0.0f };
    test = guest_thiscall(VISIBILITY_TEST_ADD_VA, render_queue_va(), 2, spot);
    GUEST(RenderNode, item->node)->visibility_test = test;
    command_end();
    render_queue()->entry_commands = start;
    guest_thiscall(MESH_DRAW_GLOW_VA, mesh_va, 2, arguments);
}

static void mesh_queue(uint32_t mesh_va, uint32_t item_va, uint32_t lit, uint32_t flags, uint32_t pass)
{
    const uint32_t arguments[4] = { item_va, lit, flags, pass };
    guest_thiscall(MESH_DRAW_VA, mesh_va, 4, arguments);
}

/* A node that comes before everything else of its view: queued in group 0. */
static void mesh_queue_first(uint32_t mesh_va, uint32_t item_va, uint32_t lit)
{
    RenderQueue *queue = render_queue();
    uint32_t node_flags;

    GUEST(uint8_t, render_queue_va() + (uint32_t)offsetof(RenderQueue, group_stack))[queue->group_depth] = queue->group;
    queue->group_depth++;
    queue->group = 0;
    node_flags = GUEST(const RenderNode, GUEST(const RenderItem, item_va)->node)->flags;
    if (node_flags & RENDER_NODE_SECOND_COPY) {
        const uint32_t transform = guest_thiscall(TRANSFORM_ADD_VA, render_queue_va(), 0, NULL);
        transform_project(transform, item_va + (uint32_t)offsetof(RenderItem, second_to_view));
        mesh_queue(mesh_va, item_va, lit, RENDER_OTHER_WINDING, RENDER_NO_PASS);
    } else if (node_flags & RENDER_NODE_FIRST_SELF) {
        mesh_queue(mesh_va, item_va, lit, 0, RENDER_NO_PASS);
    }
    queue->group_depth--;
    queue->group = GUEST(const uint8_t, render_queue_va() + (uint32_t)offsetof(RenderQueue, group_stack))[queue->group_depth];
}

/* Something half transparent: its depth first, then itself, in two passes of their own. */
static void mesh_queue_faded(uint32_t mesh_va, uint32_t item_va, uint32_t lit)
{
    const uint32_t depth[3] = { item_va, 0, ++render_queue()->pass_serial };
    guest_thiscall(MESH_DRAW_DEPTH_VA, mesh_va, 3, depth);
    ++render_queue()->pass_serial;
    mesh_queue(mesh_va, item_va, lit, 0, render_queue()->pass_serial);
}

/* 0x000EFF80: draw a mesh: give the queue its matrix (turned to the eye when the mesh asks for
 * it), the matrices for reflections, its fog, colours and lights, mark its data as in use, and
 * queue its strips in the way the mesh, its node and its opacity call for. */
static void mesh_item_draw(uint32_t mesh_va, uint32_t item_va, uint32_t frame_va)
{
    const Mesh *mesh = GUEST(const Mesh, mesh_va);
    const RenderItem *item = GUEST(const RenderItem, item_va);
    const uint32_t placement_va = placement_add();
    const uint32_t fog_colour_va = placement_va + (uint32_t)offsetof(RenderPlacement, fog_colour);
    const uint32_t tint[2] = { item_va, 0 };
    RenderPlacement *placement = GUEST(RenderPlacement, placement_va);
    MeshFrame *f = GUEST(MeshFrame, frame_va);

    mesh_place(mesh_va, item_va, transform_add(render_queue()), frame_va);
    guest_call(ITEM_FOG_VA, item_va, placement_va, 1, &fog_colour_va);
    placement->colour_scale = item->colour_scale;
    placement->colour_offset = item->colour_offset;
    f->lit = (f->lit & ~0xFFu) | (guest_thiscall(ITEM_LIGHT_VA, GUEST_U32(CAMERA_GLOBAL_COPY_VA), 1, &item_va) & 0xFFu);
    guest_thiscall(RESOURCE_TOUCH_VA, mesh->resource, 0, NULL);

    if (mesh->flags & MESH_GLOWS) {
        mesh_queue_glow(mesh_va, item_va, frame_va);
    } else if (mesh->flags & MESH_TINTS) {
        placement->fog_colour = 0;
        guest_thiscall(MESH_DRAW_TINT_VA, mesh_va, 2, tint);
    } else if (GUEST(const RenderNode, item->node)->flags & RENDER_NODE_FIRST_GROUP) {
        mesh_queue_first(mesh_va, item_va, f->lit);
    } else if (*GUEST(const float, GAME_FLOAT_1_VA) > item->opacity || (mesh->flags & MESH_FADES)) {
        mesh_queue_faded(mesh_va, item_va, f->lit);
    } else {
        mesh_queue(mesh_va, item_va, f->lit, 0, RENDER_NO_PASS);
    }
    render_queue()->entry_commands = 0;
}

/* thiscall (item); the original aligns its frame to 16 */
void draw_glue_mesh_item_draw(void)
{
    const uint32_t entry = g_esp, item = guest_arg(0);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(MeshFrame);
    g_esp = frame;
    mesh_item_draw(g_ecx, item, frame);
    g_esp = entry;
    guest_return(4);
}

#define GLOW_COMMAND_WORDS 10u               /* result 3, test 6, end 1 */

int draw_writes_mesh_item_draw(GuestRange *out, int max)
{
    const uint32_t mesh_va = g_ecx, item_va = guest_arg(0);
    const Mesh *mesh = GUEST(const Mesh, mesh_va);
    const uint32_t node_va = GUEST(const RenderItem, item_va)->node;
    QueueUse use = { .placements = 1, .transforms = 2, .lightings = 1, .reflections = 1, .commands = GLOW_COMMAND_WORDS };
    int n = mesh_material_ranges(out, max, 0, mesh_va, item_va, &use);

    use.entries *= 2;                        /* the depth pass and the mesh itself */
    n = queue_ranges(out, max, n, &use);
    n = node_inverse_ranges(out, max, n, node_va);
    n = add_write_range(out, max, n, node_va + (uint32_t)offsetof(RenderNode, visibility_test), sizeof(uint32_t));
    if (mesh->flags & MESH_REFLECTS)
        n = node_inverse_ranges(out, max, n, camera_node_va());
    return resources_touch_ranges(out, max, n, mesh->resource);
}

/* ------------------------------------------------- swaying plants */

/* A patch of small meshes that all sway alike and fade out with distance. */
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t bounds;             /* +0x14  PatchBounds * */
    uint8_t  unknown_0x18[0x2C - 0x18];
    uint32_t material;           /* +0x2C  RenderMaterial * */
    float    fade_start;         /* +0x30  distances, before the level-of-detail scale */
    float    fade_end;           /* +0x34 */
    float    sway_angle;         /* +0x38 */
    float    sway_size;          /* +0x3C */
    uint8_t  unknown_0x40[4];
    int32_t  plant_count;        /* +0x44 */
    uint32_t plants;             /* +0x48  Plant[] */
    uint32_t vertices;           /* +0x4C  the same mesh eight times over */
    uint32_t indices;            /* +0x50 */
    uint16_t index_count;        /* +0x54  of one */
    uint16_t vertex_count;       /* +0x56 */
    RenderVec4 fade_plane;       /* +0x58 */
} PlantPatch;
_Static_assert(offsetof(PlantPatch, material) == 0x2C, "PlantPatch layout");
_Static_assert(offsetof(PlantPatch, plant_count) == 0x44, "PlantPatch layout");
_Static_assert(offsetof(PlantPatch, fade_plane) == 0x58, "PlantPatch layout");

typedef struct { RenderVec4 place[4]; RenderVec4 tint; } Plant;      /* 3 constants and 1 are sent */
_Static_assert(sizeof(Plant) == 0x50, "Plant layout");
typedef struct { uint8_t unknown_0x00[0x50]; float radius; } PatchBounds;
_Static_assert(offsetof(PatchBounds, radius) == 0x50, "PatchBounds layout");

#define PLANTS_AT_ONCE        8
#define PLANT_STRIDE          0x18
#define CONSTANT_FADE_PLANE   0x10
#define CONSTANT_FIRST_PLANT  0x56           /* four for each: three rows and a tint */

/* the original's locals, at its own addresses */
typedef struct { uint8_t unknown_0x00[0x30]; ViewMat4 sway; } PlantFrame;
_Static_assert(sizeof(PlantFrame) == 0x70, "PlantFrame layout");

/* Up to eight plants with one entry. */
static void plants_queue(uint32_t patch_va, int32_t first, uint32_t count)
{
    const PlantPatch *patch = GUEST(const PlantPatch, patch_va);
    const uint32_t start = commands_end();
    EntrySpan span = { 0, 0, 0, 0 };

    command_constants(RENDER_CONSTANT(CONSTANT_FADE_PLANE), patch_va + (uint32_t)offsetof(PlantPatch, fade_plane), 1);
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t plant = patch->plants + ((uint32_t)first + i) * (uint32_t)sizeof(Plant);
        command_constants(RENDER_CONSTANT(CONSTANT_FIRST_PLANT + 4 * (int)i), plant, 3);
        command_constants(RENDER_CONSTANT(CONSTANT_FIRST_PLANT + 4 * (int)i + 3), plant + (uint32_t)offsetof(Plant, tint), 1);
    }
    command_end();
    render_queue()->entry_commands = start;
    span.vertex_count = (uint16_t)(patch->vertex_count * count);
    span.primitives = (uint16_t)(patch->index_count + 2) * count - 4u;   /* strips joined by two indexes */
    entry_add(*GUEST(const uint32_t, SHADER_PLANTS_VA), 0, span, render_queue()->material);
}

/* The sway: x and z stay, and y moves by sin(angle) x size for each unit of z. */
static void plants_sway_set(const PlantPatch *patch, uint32_t frame_va)
{
    const uint32_t sway_va = frame_va + (uint32_t)offsetof(PlantFrame, sway);
    const uint32_t angle = draw_float_bits(patch->sway_angle);
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    ViewMat4 *sway = GUEST(ViewMat4, sway_va);

    guest_thiscall(SCALAR_SIN_VA, angle, 1, &angle);
    *sway = (ViewMat4){ { { one, 0.0f, 0.0f, 0.0f }, { 0.0f, one, 0.0f, 0.0f },
                          { 0.0f, 0.0f, one, 0.0f }, { 0.0f, 0.0f, 0.0f, one } } };
    sway->m[2][1] = (float)x87_mul(guest_pop_st0(), (double)patch->sway_size);
}

static void plants_place(uint32_t patch_va, uint32_t item_va)
{
    const PlantPatch *patch = GUEST(const PlantPatch, patch_va);
    const uint32_t placement_va = placement_add();
    const uint32_t fog_colour_va = placement_va + (uint32_t)offsetof(RenderPlacement, fog_colour);
    uint32_t fade[2];

    guest_call(ITEM_FOG_VA, item_va, placement_va, 1, &fog_colour_va);
    buffers_set(patch->vertices, PLANT_STRIDE, patch->indices);
    render_queue()->opacity = *GUEST(const float, GAME_FLOAT_1_VA);
    material_register(patch->material, RENDER_LAYER_SOLID);
    fade[0] = GUEST(const RenderItem, item_va)->node;
    fade[1] = patch_va + (uint32_t)offsetof(PlantPatch, fade_plane);
    guest_thiscall(FADE_PLANE_VA, patch_va, 2, fade);
    transform_project(transform_add(render_queue()), item_va);
}

/* 0x000E86F0: draw a patch of plants, unless all of it is past the distance where it has faded
 * out (distance = level-of-detail scale x fade + bias, measured from the near side of its
 * bounds). Past the distance where the fading starts it is drawn blended. */
static void plants_draw(uint32_t patch_va, uint32_t item_va, uint32_t frame_va)
{
    const PlantPatch *patch = GUEST(const PlantPatch, patch_va);
    const SharedCamera *camera = GUEST(const SharedCamera, shared_camera_va());
    const float start = patch->fade_start * camera->size_scale + camera->size_bias;
    const float end = patch->fade_end * camera->size_scale + camera->size_bias;
    const float *view_z = &GUEST(const RenderItem, item_va)->object_to_view.m[3][2];
    int32_t left;

    if (*view_z - GUEST(const PatchBounds, patch->bounds)->radius > end)
        return;
    plants_place(patch_va, item_va);
    plants_sway_set(patch, frame_va);
    if (!(guest_thiscall(TEXTURE_IS_KIND_2_VA, GUEST(const RenderMaterial, patch->material)->texture, 0, NULL) & 0xFFu)
        && *view_z - GUEST(const PatchBounds, patch->bounds)->radius > start)
        render_queue()->layer = RENDER_LAYER_BLENDED;
    guest_call(MAT4_TRANSPOSE_VA, reflection_add(), frame_va + (uint32_t)offsetof(PlantFrame, sway), 0, NULL);
    left = patch->plant_count;
    for (int32_t first = 0; left > 0; first += PLANTS_AT_ONCE, left -= PLANTS_AT_ONCE)
        plants_queue(patch_va, first, left > PLANTS_AT_ONCE ? PLANTS_AT_ONCE : (uint32_t)left);
}

/* thiscall (item); the original aligns its frame to 16 */
void draw_glue_plants_draw(void)
{
    const uint32_t entry = g_esp, item = guest_arg(0);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(PlantFrame);
    g_esp = frame;
    plants_draw(g_ecx, item, frame);
    g_esp = entry;
    guest_return(4);
}

int draw_writes_plants_draw(GuestRange *out, int max)
{
    const PlantPatch *patch = GUEST(const PlantPatch, g_ecx);
    const uint32_t plants = patch->plant_count > 0 ? (uint32_t)patch->plant_count : 0u;
    const uint32_t groups = (plants + PLANTS_AT_ONCE - 1u) / PLANTS_AT_ONCE;
    QueueUse use = { .placements = 1, .transforms = 1, .reflections = 1, .entries = groups,
                     .commands = groups * 5u + plants * 8u };
    int n = material_ranges(out, max, 0, patch->material, &use);
    n = queue_ranges(out, max, n, &use);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(PlantPatch, fade_plane), sizeof(RenderVec4));
    return node_inverse_ranges(out, max, n, GUEST(const RenderItem, guest_arg(0))->node);
}

/* ------------------------------------------------- the ground */

/* A mesh in layers: the ground itself, and what lies on it. */
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t materials;          /* +0x24  RenderMaterial *[] */
    uint8_t  unknown_0x28[0x0C];
    uint32_t resource;           /* +0x34  ResourceHandle * */
    uint32_t sheets;             /* +0x38  GroundSheets * */
} Ground;
_Static_assert(offsetof(Ground, resource) == 0x34, "Ground layout");
_Static_assert(offsetof(Ground, sheets) == 0x38, "Ground layout");

typedef struct {
    uint32_t vertices, indices;  /* +0x00 */
    uint8_t  unknown_0x08[8];
    int16_t  count;              /* +0x10 */
    uint8_t  unknown_0x12[2];
    uint32_t sheets;             /* +0x14  GroundSheet[] */
} GroundSheets;
_Static_assert(offsetof(GroundSheets, sheets) == 0x14, "GroundSheets layout");

typedef struct {
    uint16_t first_vertex, vertex_count, first_index, index_count;
    int8_t   material;           /* +0x08 */
    int8_t   height;             /* +0x09  0: the ground itself; more: laid over it, in that order */
    uint8_t  unknown_0x0A[2];
} GroundSheet;
_Static_assert(sizeof(GroundSheet) == 0x0C, "GroundSheet layout");

#define GROUND_STRIDE 0x18

/* Whether a sheet covers what is under it: the ground itself, with a material that does not
 * blend: no blending of its own, a texture without alpha, full opacity (MATERIAL_SOLID says so
 * whatever the rest). */
static bool sheet_solid(const GroundSheet *sheet, const RenderMaterial *material)
{
    if (sheet->height != 0)
        return false;
    /* the texture's number goes in the low half of a register that held the queue's address */
    const uint32_t texture = (render_queue_va() & 0xFFFF0000u) | (uint16_t)material->texture;
    const bool alpha = (guest_thiscall(TEXTURE_IS_KIND_3_VA, texture, 0, NULL) & 0xFFu) != 0;
    if ((!alpha || (material->flags & MATERIAL_ALPHA_IS_SOLID)) && !(material->flags & MATERIAL_BLENDED)
        && !(*GUEST(const float, GAME_FLOAT_1_VA) > material->opacity))
        return true;
    return (material->flags & MATERIAL_SOLID) != 0;
}

/* The sheets, each sorted as if two units nearer than the one under it, from the far distance. */
static void ground_sheets_queue(const Ground *ground, uint32_t *offset_slot)
{
    uint32_t flags = 0;
    for (int32_t i = 0; i < GUEST(const GroundSheets, ground->sheets)->count; i++) {
        const GroundSheet *sheet = &GUEST(const GroundSheet, GUEST(const GroundSheets, ground->sheets)->sheets)[i];
        const uint32_t material = GUEST(const uint32_t, ground->materials)[sheet->material];
        const SharedCamera *camera = GUEST(const SharedCamera, GUEST_U32(CAMERA_GLOBAL_COPY_VA));
        const EntrySpan span = { sheet->first_vertex, sheet->vertex_count, sheet->first_index,
                                 (uint16_t)(sheet->index_count - 2) };

        material_register(material, RENDER_LAYER_SOLID);
        render_queue()->depth_key = depth_key(camera->far_z - (float)sheet->height * *GUEST(const float, TWO_VA));
        if (sheet_solid(sheet, GUEST(const RenderMaterial, material))) {
            flags &= ~(uint32_t)RENDER_ALPHA_BLEND;
        } else {
            render_queue()->layer = RENDER_LAYER_DECAL;
            flags |= RENDER_ALPHA_BLEND;
        }
        entry_add_by_material(*GUEST(const uint32_t, SHADER_GROUND_VA), flags, span);
        *offset_slot = (uint32_t)(i + 1) * (uint32_t)sizeof(GroundSheet);   /* kept: its argument is the running offset */
    }
}

/* 0x000ECA70: draw a piece of ground: its matrix and fog, then its sheets. It has no lights. */
static void ground_draw(const Ground *ground, uint32_t item_va, uint32_t *offset_slot)
{
    const uint32_t placement_va = placement_add();
    const uint32_t fog_colour_va = placement_va + (uint32_t)offsetof(RenderPlacement, fog_colour);
    const GroundSheets *sheets;

    transform_project(transform_add(render_queue()), item_va);
    guest_call(ITEM_FOG_VA, item_va, placement_va, 1, &fog_colour_va);
    render_queue()->opacity = *GUEST(const float, GAME_FLOAT_1_VA);
    guest_thiscall(RESOURCE_TOUCH_VA, ground->resource, 0, NULL);
    sheets = GUEST(const GroundSheets, ground->sheets);
    buffers_set(sheets->vertices, GROUND_STRIDE, sheets->indices);
    ground_sheets_queue(ground, offset_slot);
}

/* thiscall (item) */
void draw_glue_ground_draw(void)
{
    ground_draw(GUEST(const Ground, g_ecx), guest_arg(0), GUEST(uint32_t, g_esp + 4u));
    guest_return(4);
}

int draw_writes_ground_draw(GuestRange *out, int max)
{
    const Ground *ground = GUEST(const Ground, g_ecx);
    const GroundSheets *sheets = GUEST(const GroundSheets, ground->sheets);
    QueueUse use = { .placements = 1, .transforms = 1 };
    int n = 0;
    for (int32_t i = 0; i < sheets->count && n >= 0; i++) {
        const GroundSheet *sheet = &GUEST(const GroundSheet, sheets->sheets)[i];
        use.entries++;
        n = material_ranges(out, max, n, GUEST(const uint32_t, ground->materials)[sheet->material], &use);
    }
    n = queue_ranges(out, max, n, &use);
    n = add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));      /* the argument's slot: the running offset */
    n = node_inverse_ranges(out, max, n, GUEST(const RenderItem, guest_arg(0))->node);     /* the fog's */
    return resources_touch_ranges(out, max, n, ground->resource);
}

/* ------------------------------------------------- shadow volumes and sprites */

/* The shared camera's object goes on after what camera.h describes: the vertices of the sprites
 * drawn this frame, and the material of things that have none. */
typedef struct {
    uint8_t  unknown_0x000[0x450];
    uint8_t  buffer;             /* +0x450  which of the two is written this frame */
    uint8_t  unknown_0x451[0x470 - 0x451];
    uint32_t sprite_buffers[2];  /* +0x470  D3D vertex buffers, 0x15000 bytes each (0x000E8F30) */
    uint32_t sprite_indices;     /* +0x478  0, 1, 2 ... */
    uint32_t next_sprite_vertex; /* +0x47C  SpriteVertex *, in the buffer being written */
    uint16_t sprite_vertices;    /* +0x480  written so far */
    uint8_t  unknown_0x482[0x48C - 0x482];
    RenderMaterial plain_material;   /* +0x48C */
} SpriteBuffers;
_Static_assert(offsetof(SpriteBuffers, sprite_buffers) == 0x470, "SpriteBuffers layout");
_Static_assert(offsetof(SpriteBuffers, sprite_vertices) == 0x480, "SpriteBuffers layout");
_Static_assert(offsetof(SpriteBuffers, plain_material) == 0x48C, "SpriteBuffers layout");

/* the original's local, at its own address */
typedef struct { ViewMat4 scaled; } ShadowFrame;

typedef struct {
    uint32_t vertices, indices;  /* +0x00 */
    uint16_t vertex_count;       /* +0x08 */
    uint16_t triangle_count;     /* +0x0A */
} ShadowVolume;

static uint32_t plain_material_va(void)
{
    return GUEST_U32(CAMERA_GLOBAL_COPY_VA) + (uint32_t)offsetof(SpriteBuffers, plain_material);
}

/* What both kinds of shadow volume start with: the matrix, with its axes scaled by the object's
 * opacity (a faded object has a small shadow), and which way and how far the volume is drawn out
 * (away from the sun, in the object's space). */
static void shadow_place(uint32_t item_va, uint32_t frame_va)
{
    const RenderItem *item = GUEST(const RenderItem, item_va);
    const uint32_t scaled_va = frame_va + (uint32_t)offsetof(ShadowFrame, scaled);
    ViewMat4 *scaled = GUEST(ViewMat4, scaled_va);
    uint32_t lighting_va, sun_va, argument;

    placement_add();
    guest_call(MAT4_COPY_VA, scaled_va, item_va, 0, NULL);
    for (int row = 0; row < 3; row++)
        for (int column = 0; column < 3; column++)
            scaled->m[row][column] = scaled->m[row][column] * item->opacity;
    transform_project(transform_add(render_queue()), scaled_va);
    lighting_va = lighting_add();
    sun_va = GUEST(const SharedCamera, shared_camera_va())->sun;
    direction_into_node(lighting_va, sun_va + (uint32_t)offsetof(SunLight, direction), item->node);
    argument = draw_float_bits(0.0f - GUEST(const RenderNode, item->node)->inverse_size);
    guest_thiscall(VEC3_SCALE_BY_VA, lighting_va, 1, &argument);
    argument = draw_float_bits(item->shadow_length);
    guest_thiscall(SCALAR_ABS_VA, lighting_va, 1, &argument);
    GUEST(RenderLighting, lighting_va)->shadow_length = (float)guest_pop_st0();
}

static void shadow_state_set(uint32_t vertices, int16_t stride, uint32_t indices)
{
    material_register(plain_material_va(), RENDER_LAYER_SOLID);
    render_queue()->layer = RENDER_LAYER_SHADOW;
    buffers_set(vertices, stride, indices);
}

#define SHADOW_STRIDE 0x14

/* 0x000EF100: draw the shadow volume of a mesh. */
static void mesh_shadow_draw(const Mesh *mesh, uint32_t item_va, uint32_t frame_va)
{
    const ShadowVolume *volume;
    EntrySpan span = { 0, 0, 0, 0 };

    shadow_place(item_va, frame_va);
    render_queue()->opacity = *GUEST(const float, GAME_FLOAT_1_VA);
    volume = GUEST(const ShadowVolume, mesh->shadow_volume);
    shadow_state_set(volume->vertices, SHADOW_STRIDE, volume->indices);
    span.vertex_count = volume->vertex_count;
    span.primitives = volume->triangle_count;
    entry_add_by_material(*GUEST(const uint32_t, SHADER_SHADOW_VA), RENDER_TRIANGLE_LIST, span);
}

/* thiscall (item); the original aligns its frame to 16, with 0x20 bytes below the matrix */
void draw_glue_mesh_shadow_draw(void)
{
    const uint32_t entry = g_esp, item = guest_arg(0);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(ShadowFrame);
    g_esp = frame - 0x20u;
    mesh_shadow_draw(GUEST(const Mesh, g_ecx), item, frame);
    g_esp = entry;
    guest_return(4);
}

static int shadow_ranges(GuestRange *out, int max, uint32_t item_va, uint32_t entries, uint32_t commands)
{
    QueueUse use = { .placements = 1, .transforms = 1, .lightings = 1, .entries = entries, .commands = commands };
    int n = material_ranges(out, max, 0, plain_material_va(), &use);
    n = queue_ranges(out, max, n, &use);
    return node_inverse_ranges(out, max, n, GUEST(const RenderItem, item_va)->node);
}

int draw_writes_mesh_shadow_draw(GuestRange *out, int max) { return shadow_ranges(out, max, guest_arg(0), 1, 0); }

/* The shadow volume of a skinned body: in parts, each moved by up to 32 bones. */
typedef struct {
    uint8_t  unknown_0x00[0x2C];
    uint32_t shadow;             /* +0x2C  SkinnedShadow * */
} SkinnedModel;
_Static_assert(offsetof(SkinnedModel, shadow) == 0x2C, "SkinnedModel layout");

typedef struct {
    uint32_t vertices, indices;  /* +0x00 */
    uint8_t  unknown_0x08[4];
    int16_t  part_count;         /* +0x0C */
    uint8_t  unknown_0x0E[2];
    uint32_t parts;              /* +0x10  SkinnedShadowPart[] */
} SkinnedShadow;
_Static_assert(offsetof(SkinnedShadow, parts) == 0x10, "SkinnedShadow layout");

typedef struct { int16_t bone; uint16_t place; } BonePlace;     /* which bone, in which constants */
typedef struct {
    int16_t   bone_count;        /* +0x00 */
    BonePlace bones[32];         /* +0x02 */
    uint8_t   unknown_0x82[2];
    uint16_t  vertex_count;      /* +0x84 */
    uint8_t   unknown_0x86[4];
    uint16_t  triangle_count;    /* +0x8A */
} SkinnedShadowPart;
_Static_assert(offsetof(SkinnedShadowPart, vertex_count) == 0x84, "SkinnedShadowPart layout");
_Static_assert(sizeof(SkinnedShadowPart) == 0x8C, "SkinnedShadowPart layout");

/* What a RenderItem's model_state is for a skinned model. */
typedef struct {
    uint8_t  unknown_0x00[0x40];
    uint32_t current;            /* +0x40 */
    uint8_t  unknown_0x44[0x10];
    uint32_t bone_matrices[2];   /* +0x54  ViewMat4[], this frame's and last frame's */
} SkinnedPose;
_Static_assert(offsetof(SkinnedPose, bone_matrices) == 0x54, "SkinnedPose layout");

#define SKINNED_SHADOW_STRIDE 0x28
#define CONSTANT_FIRST_BONE   0x56           /* three for each */

/* The bones of one part as commands; a part with none keeps the commands of the one before. */
static void shadow_bones_queue(const SkinnedShadowPart *part, uint32_t part_va, const SkinnedPose *pose)
{
    const BonePlace *bones = GUEST(const BonePlace, part_va + (uint32_t)offsetof(SkinnedShadowPart, bones));
    const uint32_t start = commands_end();

    if (part->bone_count == 0)
        return;
    for (int32_t i = 0; i < part->bone_count; i++)
        command_constants(RENDER_CONSTANT(CONSTANT_FIRST_BONE + 3 * (int)bones[i].place),
                          pose->bone_matrices[pose->current] + (uint32_t)(int32_t)bones[i].bone * (uint32_t)sizeof(ViewMat4), 3);
    command_end();
    render_queue()->entry_commands = start;
}

/* 0x000EDE70: draw the shadow volume of a skinned body. */
static void skinned_shadow_draw(const SkinnedModel *model, uint32_t item_va, uint32_t frame_va)
{
    const RenderItem *item = GUEST(const RenderItem, item_va);
    const SkinnedPose *pose = GUEST(const SkinnedPose, item->model_state);
    const SkinnedShadow *shadow;

    shadow_place(item_va, frame_va);
    render_queue()->opacity = item->opacity;
    shadow = GUEST(const SkinnedShadow, model->shadow);
    shadow_state_set(shadow->vertices, SKINNED_SHADOW_STRIDE, shadow->indices);
    for (int32_t i = 0; i < GUEST(const SkinnedShadow, model->shadow)->part_count; i++) {
        const uint32_t part_va = GUEST(const SkinnedShadow, model->shadow)->parts + (uint32_t)i * (uint32_t)sizeof(SkinnedShadowPart);
        const SkinnedShadowPart *part = GUEST(const SkinnedShadowPart, part_va);
        const EntrySpan span = { 0, part->vertex_count, 0, part->triangle_count };
        shadow_bones_queue(part, part_va, pose);
        entry_add(*GUEST(const uint32_t, SHADER_SKINNED_SHADOW_VA), RENDER_TRIANGLE_LIST, span, render_queue()->material);
    }
    render_queue()->entry_commands = 0;
}

/* thiscall (item); the original aligns its frame to 16, with 0x30 bytes below the matrix */
void draw_glue_skinned_shadow_draw(void)
{
    const uint32_t entry = g_esp, item = guest_arg(0);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(ShadowFrame);
    g_esp = frame - 0x30u;
    skinned_shadow_draw(GUEST(const SkinnedModel, g_ecx), item, frame);
    g_esp = entry;
    guest_return(4);
}

int draw_writes_skinned_shadow_draw(GuestRange *out, int max)
{
    const SkinnedShadow *shadow = GUEST(const SkinnedShadow, GUEST(const SkinnedModel, g_ecx)->shadow);
    const SkinnedShadowPart *parts = GUEST(const SkinnedShadowPart, shadow->parts);
    const uint32_t count = shadow->part_count > 0 ? (uint32_t)shadow->part_count : 0u;
    uint32_t words = 0;
    for (uint32_t i = 0; i < count; i++)
        if (parts[i].bone_count != 0)
            words += (parts[i].bone_count > 0 ? 4u * (uint32_t)parts[i].bone_count : 0u) + 1u;
    return shadow_ranges(out, max, guest_arg(0), count, words);
}

typedef struct { float x, y, u, v, red, green, blue, alpha; } SpriteCorner;
_Static_assert(sizeof(SpriteCorner) == 0x20, "SpriteCorner layout");

typedef struct { float x, y, z, w, u, v; uint8_t blue, green, red, alpha; } SpriteVertex;
_Static_assert(sizeof(SpriteVertex) == 0x1C, "SpriteVertex layout");

static uint8_t sprite_channel(float channel) { return (uint8_t)colour_channel(channel, COLOUR_CHANNEL_MAX_VA); }

/* One corner, at depth 0 with w = 1. Answers whether it is not quite opaque. */
static bool sprite_vertex_set(SpriteVertex *out, const SpriteCorner *corner)
{
    const float half = *GUEST(const float, GAME_FLOAT_HALF_VA);
    out->x = corner->x;
    out->y = corner->y;
    out->z = 0.0f;
    out->w = *GUEST(const float, GAME_FLOAT_1_VA);
    out->u = corner->u + half;
    out->v = corner->v + half;
    out->red = sprite_channel(corner->red);
    out->green = sprite_channel(corner->green);
    out->blue = sprite_channel(corner->blue);
    out->alpha = sprite_channel(corner->alpha);
    return out->alpha < 0xFF;
}

/* The original counts in its own arguments: the first ends as the corners left, the second as
 * the bytes written, the third as the material used. */
typedef struct { uint32_t left, written, material; } SpriteSlots;

static bool sprite_vertices_write(const SpriteBuffers *buffers, const SpriteCorner *corners, SpriteSlots *slots)
{
    const uint32_t count = slots->written;   /* its second argument, on the way in */
    bool blended = false;
    slots->written = 0;
    for (slots->left = count; slots->left != 0; slots->left--, corners++) {
        blended |= sprite_vertex_set(GUEST(SpriteVertex, buffers->next_sprite_vertex + slots->written), corners);
        slots->written += (uint32_t)sizeof(SpriteVertex);
    }
    return blended;
}

/* 0x000E9090: queue a strip of triangles given by its corners on the screen, each with a colour
 * and a place in the texture. The corners are copied into this frame's vertex buffer. */
static void sprite_strip_draw(uint32_t buffers_va, const SpriteCorner *corners, int32_t count, SpriteSlots *slots)
{
    SpriteBuffers *buffers = GUEST(SpriteBuffers, buffers_va);
    uint32_t flags = RENDER_FLAG_1;
    bool blended = false;
    EntrySpan span;

    if (!slots->material)
        slots->material = buffers_va + (uint32_t)offsetof(SpriteBuffers, plain_material);
    if (count > 0)
        blended = sprite_vertices_write(buffers, corners, slots);
    render_queue()->placement = -1;
    render_queue()->opacity = *GUEST(const float, GAME_FLOAT_1_VA);
    material_register(slots->material, RENDER_LAYER_SOLID);
    if (blended) {
        flags |= RENDER_ALPHA_BLEND;
        render_queue()->layer = RENDER_LAYER_BLENDED;
    }
    buffers_set(buffers->sprite_buffers[buffers->buffer], (int16_t)sizeof(SpriteVertex), buffers->sprite_indices);
    span = (EntrySpan){ buffers->sprite_vertices, (uint32_t)count, buffers->sprite_vertices, (uint32_t)count - 2u };
    entry_add_by_material(*GUEST(const uint32_t, SHADER_SPRITE_VA), flags, span);
    buffers->sprite_vertices = (uint16_t)(buffers->sprite_vertices + (uint16_t)count);
    buffers->next_sprite_vertex += (uint32_t)count * (uint32_t)sizeof(SpriteVertex);
}

/* thiscall (corners, count, material or 0) */
void draw_glue_sprite_strip_draw(void)
{
    sprite_strip_draw(g_ecx, GUEST(const SpriteCorner, guest_arg(0)), (int32_t)guest_arg(1), GUEST(SpriteSlots, g_esp + 4u));
    guest_return(12);
}

/* The new vertices: the caller's count of them. The original does not ask whether they still fit
 * the 0x15000 bytes of the buffer; the call is not compared when they do not. */
#define SPRITE_BUFFER_BYTES 0x15000u

int draw_writes_sprite_strip_draw(GuestRange *out, int max)
{
    const SpriteBuffers *buffers = GUEST(const SpriteBuffers, g_ecx);
    const uint32_t count = (int32_t)guest_arg(1) > 0 ? guest_arg(1) : 0u;
    const uint32_t material = guest_arg(2) ? guest_arg(2) : g_ecx + (uint32_t)offsetof(SpriteBuffers, plain_material);
    QueueUse use = { .entries = 1 };
    int n;

    if (count + buffers->sprite_vertices > SPRITE_BUFFER_BYTES / (uint32_t)sizeof(SpriteVertex))
        return -1;
    n = material_ranges(out, max, 0, material, &use);
    n = queue_ranges(out, max, n, &use);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SpriteBuffers, next_sprite_vertex), 2u * sizeof(uint32_t));
    return add_write_range(out, max, n, buffers->next_sprite_vertex, count * (uint32_t)sizeof(SpriteVertex));
}

/* ------------------------------------------------- streaks */

/* A streak of light: a flat piece with a pointed end, lying along a direction in the world. */
typedef struct {
    uint8_t  unknown_0x00[0x14];
    ViewVec3 start;              /* +0x14 */
    ViewVec3 along;              /* +0x20 */
    uint8_t  unknown_0x2C[0x0C];
    ViewVec3 beside;             /* +0x38  with `along` gives the first side */
    float    length;             /* +0x44 */
    int8_t   picture;            /* +0x48  which piece of the texture */
    uint8_t  unknown_0x49[3];
    uint8_t  colour[0x10];       /* +0x4C  as the quad buffer takes it (objects.c) */
} Streak;
_Static_assert(offsetof(Streak, along) == 0x20, "Streak layout");
_Static_assert(offsetof(Streak, beside) == 0x38, "Streak layout");
_Static_assert(offsetof(Streak, picture) == 0x48, "Streak layout");
_Static_assert(offsetof(Streak, colour) == 0x4C, "Streak layout");

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    float    width;              /* +0x0C */
    ViewVec3 side;               /* +0x10 */
    ViewVec3 end;                /* +0x1C */
    ViewVec3 up;                 /* +0x28 */
    ViewVec3 corners[4];         /* +0x34  the quad's last, third, second and first */
} StreakFrame;
_Static_assert(offsetof(StreakFrame, corners) == 0x34, "StreakFrame layout");
_Static_assert(sizeof(StreakFrame) == 0x64, "StreakFrame layout");

#define QUAD_ADD_VA              0x000B1020u /* registers: p0, p1; (p2, p3, colour, texture places) */
#define STREAK_WIDTH_SCALE_VA    0x002262F8u /* 0.1f */
#define STREAK_WIDTH_LEAST_VA    0x0024AFACu /* 0.32f */
#define STREAK_POINT_OUT_VA      0x002304B0u /* 0.9375f */
#define STREAK_POINT_BACK_VA     0x00228ED8u /* 0.25f */
#define STREAK_PICTURES_VA       0x0026A458u /* StreakPicture[2], filled in the first time */
#define STREAK_PICTURES_GUARD_VA 0x0026A498u

typedef struct { float places[4][2]; } StreakPicture;
static const StreakPicture k_streak_pictures[2] = {
    { { { 0.0f, 0.0f }, { 0.5f, 0.0f }, { 0.0f, 0.5f }, { 0.5f, 0.5f } } },
    { { { 0.5f, 0.0f }, { 1.0f, 0.0f }, { 0.5f, 0.5f }, { 1.0f, 0.5f } } },
};

static void streak_pictures_fill(void)
{
    if (GUEST_U32(STREAK_PICTURES_GUARD_VA) & 1u)
        return;
    GUEST_U32(STREAK_PICTURES_GUARD_VA) |= 1u;
    memcpy(GUEST(StreakPicture, STREAK_PICTURES_VA), k_streak_pictures, sizeof k_streak_pictures);
}

/* The four corners, for each axis, with s the side, u the up and e the end:
 *   first  = (e - u) - s          second = (u + e) - s
 *   third  = s + (e - u)          last   = ((s + u) x 0.9375 + e) - along x 0.25 */
static void streak_corners(const Streak *streak, StreakFrame *f)
{
    const float out = *GUEST(const float, STREAK_POINT_OUT_VA), back = *GUEST(const float, STREAK_POINT_BACK_VA);
    const float side[3] = { f->side.x, f->side.y, f->side.z }, up[3] = { f->up.x, f->up.y, f->up.z };
    const float end[3] = { f->end.x, f->end.y, f->end.z };
    const float along[3] = { streak->along.x, streak->along.y, streak->along.z };
    float corner[4][3];

    for (int i = 0; i < 3; i++) {
        const double below = x87_sub(end[i], up[i]);
        const double kept = i == 2 ? (double)(float)below : below;   /* z goes through memory (kept) */
        corner[0][i] = (float)x87_sub(x87_add(x87_mul(x87_add(side[i], up[i]), out), end[i]), x87_mul(along[i], back));
        corner[1][i] = (float)x87_add(side[i], below);
        corner[2][i] = (float)x87_sub(x87_add(up[i], end[i]), side[i]);
        corner[3][i] = (float)x87_sub(kept, side[i]);
    }
    memcpy(f->corners, corner, sizeof corner);
}

/* 0x000AD520: put a streak into the buffer of loose quads: `length` along its direction from
 * where it starts, as wide as length x 0.1 + 0.32. */
static void streak_draw(uint32_t streak_va, uint32_t frame_va)
{
    const Streak *streak = GUEST(const Streak, streak_va);
    const uint32_t start_va = streak_va + (uint32_t)offsetof(Streak, start);
    const uint32_t along_va = streak_va + (uint32_t)offsetof(Streak, along);
    const uint32_t side_va = frame_va + (uint32_t)offsetof(StreakFrame, side);
    const uint32_t up_va = frame_va + (uint32_t)offsetof(StreakFrame, up);
    const uint32_t end_va = frame_va + (uint32_t)offsetof(StreakFrame, end);
    const uint32_t corners_va = frame_va + (uint32_t)offsetof(StreakFrame, corners);
    StreakFrame *f = GUEST(StreakFrame, frame_va);
    uint32_t argument = draw_float_bits(streak->length);

    f->end = streak->along;
    guest_call(VEC3_SCALE_VA, end_va, end_va, 1, &argument);
    guest_call(VEC3_ADD_VA, end_va, end_va, 1, &start_va);
    guest_call(VEC3_CROSS_VA, side_va, streak_va + (uint32_t)offsetof(Streak, beside), 1, &along_va);
    guest_thiscall(VEC3_NORMALIZE_VA, side_va, 0, NULL);
    guest_call(VEC3_CROSS_VA, up_va, side_va, 1, &along_va);
    f->width = (float)x87_add(x87_mul(streak->length, *GUEST(const float, STREAK_WIDTH_SCALE_VA)),
                              *GUEST(const float, STREAK_WIDTH_LEAST_VA));
    argument = draw_float_bits(f->width);
    guest_call(VEC3_SCALE_VA, side_va, side_va, 1, &argument);
    guest_call(VEC3_SCALE_VA, up_va, up_va, 1, &argument);
    streak_pictures_fill();
    streak_corners(streak, f);
    const uint32_t quad[4] = {
        corners_va + (uint32_t)sizeof(ViewVec3), corners_va, streak_va + (uint32_t)offsetof(Streak, colour),
        STREAK_PICTURES_VA + (uint32_t)(int32_t)streak->picture * (uint32_t)sizeof(StreakPicture),
    };
    guest_call(QUAD_ADD_VA, corners_va + 3u * (uint32_t)sizeof(ViewVec3), corners_va + 2u * (uint32_t)sizeof(ViewVec3), 4, quad);
}

/* thiscall, no arguments */
void draw_glue_streak_draw(void)
{
    const uint32_t entry = g_esp;
    const uint32_t frame = entry - (uint32_t)sizeof(StreakFrame);
    g_esp = frame;
    streak_draw(g_ecx, frame);
    g_esp = entry;
    guest_return(0);
}

int objects_writes_quad_buffer(GuestRange *out, int max);        /* four vertices and their count */

int draw_writes_streak_draw(GuestRange *out, int max)
{
    const int n = objects_writes_quad_buffer(out, max);
    return add_write_range(out, max, n, STREAK_PICTURES_VA,
                           STREAK_PICTURES_GUARD_VA + (uint32_t)sizeof(uint32_t) - STREAK_PICTURES_VA);
}

/* ------------------------------------------------- stalks and insects in the loose quads */

/* The effects' own copy of the view ([0x00270900]), taken once a frame: one eye point and one
 * set of axes for everything turned to face the picture. */
#define EFFECTS_VIEW_GLOBAL_VA   0x00270900u
typedef struct {
    uint8_t  unknown_0x00[0x2C];
    ViewVec3 eye;                /* +0x2C */
    uint8_t  unknown_0x38[0x10];
    ViewVec3 forward;            /* +0x48 */
} EffectsView;
_Static_assert(offsetof(EffectsView, forward) == 0x48, "EffectsView layout");

#define QUAD_ADD_CENTRED_VA      0x000B1140u /* registers: centre, half a side; (other half, colour, places) */

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t  unknown_0x00[8];
    ViewVec3 first;              /* +0x08 */
    ViewVec3 second;             /* +0x14 */
    ViewVec3 third;              /* +0x20 */
} LooseQuadFrame;
_Static_assert(sizeof(LooseQuadFrame) == 0x2C, "LooseQuadFrame layout");
#define LOOSE_FIRST(frame_va)    ((frame_va) + (uint32_t)offsetof(LooseQuadFrame, first))
#define LOOSE_SECOND(frame_va)   ((frame_va) + (uint32_t)offsetof(LooseQuadFrame, second))
#define LOOSE_THIRD(frame_va)    ((frame_va) + (uint32_t)offsetof(LooseQuadFrame, third))

/* A part of the picture both use, filled in the first time it is needed, with its guard after. */
typedef struct { StreakPicture places; uint8_t filled; uint8_t unknown_0x21[3]; } LazyPicture;
_Static_assert(offsetof(LazyPicture, filled) == 0x20, "LazyPicture layout");
#define STALK_FOOT_PICTURE_VA    0x0026A434u
#define STALK_STEM_PICTURE_VA    0x0026A49Cu
#define STALK_FOOT_HALF_VA       0x0024AFA8u /* 0.6f, in writable data */
#define STALK_STEM_HALF_VA       0x0024AFB4u /* 0.15f, the same */
#define STALK_FOOT_LIFT_VA       0x002262F8u /* 0.1f */

static void lazy_picture_fill(uint32_t picture_va, const StreakPicture *places)
{
    LazyPicture *picture = GUEST(LazyPicture, picture_va);
    if (picture->filled & 1u)
        return;
    picture->filled |= 1u;
    picture->places = *places;
}

/* 0x000AD420: the foot of a stalk (geometry.c moves them; the same object as a Streak): a square
 * lying across it, 0.6 each way from the middle and 0.1 above where it stands. */
static void stalk_foot_draw(uint32_t stalk_va, uint32_t frame_va)
{
    static const StreakPicture places = { { { 0.5f, 0.5f }, { 1.0f, 0.5f }, { 0.5f, 1.0f }, { 1.0f, 1.0f } } };
    const Streak *stalk = GUEST(const Streak, stalk_va);
    const uint32_t beside_va = stalk_va + (uint32_t)offsetof(Streak, beside);
    const uint32_t ahead_va = stalk_va + (uint32_t)offsetof(Streak, unknown_0x2C);
    LooseQuadFrame *f = GUEST(LooseQuadFrame, frame_va);

    lazy_picture_fill(STALK_FOOT_PICTURE_VA, &places);
    guest_call(VEC3_CROSS_VA, LOOSE_SECOND(frame_va), beside_va, 1, &ahead_va);
    f->first = stalk->beside;
    guest_call(VEC3_SCALE_VA, LOOSE_FIRST(frame_va), LOOSE_FIRST(frame_va), 1, GUEST(const uint32_t, STALK_FOOT_HALF_VA));
    guest_call(VEC3_SCALE_VA, LOOSE_SECOND(frame_va), LOOSE_SECOND(frame_va), 1, GUEST(const uint32_t, STALK_FOOT_HALF_VA));
    f->third = (ViewVec3){ stalk->start.x, stalk->start.y,
                           (float)x87_add(stalk->start.z, *GUEST(const float, STALK_FOOT_LIFT_VA)) };
    const uint32_t quad[3] = { LOOSE_FIRST(frame_va), stalk_va + (uint32_t)offsetof(Streak, colour), STALK_FOOT_PICTURE_VA };
    guest_call(QUAD_ADD_CENTRED_VA, LOOSE_THIRD(frame_va), LOOSE_SECOND(frame_va), 3, quad);
}

/* 0x000ADB70: the stem of a stalk: a strip along it, turned to face the picture: its width runs
 * along forward x along, not normalized, so it narrows as the stalk points at the eye. Two eyes
 * that share the effects' one forward direction see the same strip. */
static void stalk_stem_draw(uint32_t stalk_va, uint32_t frame_va)
{
    static const StreakPicture places = { { { 0.0f, 1.0f }, { 0.5f, 1.0f }, { 0.0f, 0.5f }, { 0.5f, 0.5f } } };
    const Streak *stalk = GUEST(const Streak, stalk_va);
    const uint32_t along_va = stalk_va + (uint32_t)offsetof(Streak, along), half_va = LOOSE_FIRST(frame_va);
    LooseQuadFrame *f = GUEST(LooseQuadFrame, frame_va);
    uint32_t argument;

    lazy_picture_fill(STALK_STEM_PICTURE_VA, &places);
    argument = draw_float_bits((float)x87_mul(stalk->length, *GUEST(const float, GAME_FLOAT_HALF_VA)));
    f->first = stalk->along;
    guest_call(VEC3_SCALE_VA, half_va, half_va, 1, &argument);
    f->second = stalk->start;
    guest_call(VEC3_ADD_VA, LOOSE_SECOND(frame_va), LOOSE_SECOND(frame_va), 1, &half_va);
    guest_call(VEC3_CROSS_VA, LOOSE_THIRD(frame_va), GUEST_U32(EFFECTS_VIEW_GLOBAL_VA) + (uint32_t)offsetof(EffectsView, forward),
               1, &along_va);
    guest_call(VEC3_SCALE_VA, LOOSE_THIRD(frame_va), LOOSE_THIRD(frame_va), 1, GUEST(const uint32_t, STALK_STEM_HALF_VA));
    const uint32_t quad[3] = { half_va, stalk_va + (uint32_t)offsetof(Streak, colour), STALK_STEM_PICTURE_VA };
    guest_call(QUAD_ADD_CENTRED_VA, LOOSE_SECOND(frame_va), LOOSE_THIRD(frame_va), 3, quad);
}

/* both: thiscall, no arguments */
void draw_glue_stalk_foot_draw(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(LooseQuadFrame);
    g_esp = frame;
    stalk_foot_draw(g_ecx, frame);
    g_esp = entry;
    guest_return(0);
}

void draw_glue_stalk_stem_draw(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(LooseQuadFrame);
    g_esp = frame;
    stalk_stem_draw(g_ecx, frame);
    g_esp = entry;
    guest_return(0);
}

int draw_writes_stalk_foot_draw(GuestRange *out, int max)
{
    return add_write_range(out, max, objects_writes_quad_buffer(out, max), STALK_FOOT_PICTURE_VA, sizeof(LazyPicture));
}

int draw_writes_stalk_stem_draw(GuestRange *out, int max)
{
    return add_write_range(out, max, objects_writes_quad_buffer(out, max), STALK_STEM_PICTURE_VA, sizeof(LazyPicture));
}

/* One insect of a swarm, as drawing sees it (geometry.c moves it). */
enum { INSECT_LANDED = 4 };
typedef struct {
    ViewVec3 position;           /* +0x00 */
    ViewVec3 heading;            /* +0x0C */
    uint8_t  unknown_0x18[0x14];
    uint8_t  colour[0x10];       /* +0x2C  as the quad buffer takes it */
    uint8_t  unknown_0x3C[4];
    uint32_t state;              /* +0x40 */
} DrawnInsect;
_Static_assert(offsetof(DrawnInsect, colour) == 0x2C, "DrawnInsect layout");
_Static_assert(offsetof(DrawnInsect, state) == 0x40, "DrawnInsect layout");

#define INSECT_SIZE_BITS         0x3DCCCCCDu /* 0.1f: half the length of its body, and the wings' reach */
#define INSECT_FOLDED_X_VA       0x002303F4u /* 0.85f */
#define INSECT_FOLDED_Y_VA       0x002303F0u /* -0.85f */
#define INSECT_FOLDED_Z          (-0.25f)

/* one wing: the quad on the side `reach` points away from */
static void insect_wing_draw(uint32_t insect_va, uint32_t frame_va)
{
    const uint32_t reach_va = LOOSE_FIRST(frame_va);
    const uint32_t quad[3] = { LOOSE_THIRD(frame_va), insect_va + (uint32_t)offsetof(DrawnInsect, colour), 0 };

    GUEST(LooseQuadFrame, frame_va)->second = GUEST(const DrawnInsect, insect_va)->position;
    guest_call(VEC3_SUB_VA, LOOSE_SECOND(frame_va), LOOSE_SECOND(frame_va), 1, &reach_va);
    guest_call(QUAD_ADD_CENTRED_VA, LOOSE_SECOND(frame_va), reach_va, 3, quad);
}

/* 0x000AB6E0: draw an insect as two wings that share an edge along its heading. `stroke` is the
 * swarm's wing beat (sine, 0, cosine of its angle); one that has landed holds its wings up:
 *   reach = (heading.y x stroke.x, -(heading.x x stroke.x), stroke.z) x 0.1
 * the second wing has reach.x and reach.y the other way. */
static void insect_draw(uint32_t insect_va, const ViewVec3 *stroke, uint32_t frame_va)
{
    const DrawnInsect *insect = GUEST(const DrawnInsect, insect_va);
    LooseQuadFrame *f = GUEST(LooseQuadFrame, frame_va);
    const uint32_t size = INSECT_SIZE_BITS;

    f->third = insect->heading;
    if (insect->state == INSECT_LANDED)
        f->first = (ViewVec3){ (float)x87_mul(f->third.y, *GUEST(const float, INSECT_FOLDED_X_VA)),
                               (float)x87_mul(f->third.x, *GUEST(const float, INSECT_FOLDED_Y_VA)), INSECT_FOLDED_Z };
    else
        f->first = (ViewVec3){ (float)x87_mul(f->third.y, stroke->x), (float)-x87_mul(f->third.x, stroke->x), stroke->z };
    guest_call(VEC3_SCALE_VA, LOOSE_FIRST(frame_va), LOOSE_FIRST(frame_va), 1, &size);
    guest_call(VEC3_SCALE_VA, LOOSE_THIRD(frame_va), LOOSE_THIRD(frame_va), 1, &size);
    insect_wing_draw(insect_va, frame_va);
    f->first.x = -f->first.x;
    f->first.y = -f->first.y;
    insect_wing_draw(insect_va, frame_va);
}

/* thiscall (stroke) */
void draw_glue_insect_draw(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(LooseQuadFrame), stroke = guest_arg(0);
    g_esp = frame;
    insect_draw(g_ecx, GUEST(const ViewVec3, stroke), frame);
    g_esp = entry;
    guest_return(4);
}

/* two quads, the second after the first */
int draw_writes_insect_draw(GuestRange *out, int max)
{
    const int n = objects_writes_quad_buffer(out, max);
    return n < 0 ? n : add_write_range(out, max, n, out[0].va + out[0].len, out[0].len);
}

/* ------------------------------------------------- the shadow of a thing built on bones */

#define DRAWN_NODE_CONSTRUCT_VA  0x000E2300u /* thiscall */
#define DRAWN_NODE_DESTROY_VA    0x000E23A0u /* thiscall */
#define MAT4_MULTIPLY_VA         0x000D6480u /* registers: out, a; (b): out = a x b */

/* a model that is several others, each fixed to a bone of the thing's pose */
typedef struct { int32_t bone; uint32_t model; } BonePart;
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t parts;              /* +0x1C  BonePart[] */
    int32_t  part_count;         /* +0x20 */
} BonePartsModel;
_Static_assert(offsetof(BonePartsModel, parts) == 0x1C, "BonePartsModel layout");

enum { BONE_HIDDEN = 0x20, BONE_NO_SHADOW = 0x800 };         /* guesses: both leave the part out */
typedef struct {
    uint8_t  unknown_0x00[0x2C];
    uint32_t flags;              /* +0x2C  BONE_... */
    uint8_t  unknown_0x30[4];
    float    size;               /* +0x34 */
    uint8_t  unknown_0x38[0x18];
    ViewMat4 placed;             /* +0x50  bone to object */
    uint8_t  unknown_0x90[0xF0 - 0x90];
} PosedBone;
_Static_assert(offsetof(PosedBone, placed) == 0x50, "PosedBone layout");
_Static_assert(sizeof(PosedBone) == 0xF0, "PosedBone layout");
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t bones; } BonePose;            /* +0x4C  PosedBone[] */
_Static_assert(offsetof(BonePose, bones) == 0x4C, "BonePose layout");
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t draw_shadow; } ShadowClass;   /* +0x14  (item) */
_Static_assert(offsetof(ShadowClass, draw_shadow) == 0x14, "ShadowClass layout");

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t    unknown_0x000[0x20];
    RenderNode node;             /* +0x020  stands in for the thing's node, at one bone */
    uint8_t    unknown_0x0F0[0x20];
    ViewMat4   world;            /* +0x110 */
    ViewMat4   object_to_view;   /* +0x150  the item's as it came */
} BonePartsFrame;
_Static_assert(offsetof(BonePartsFrame, world) == 0x110, "BonePartsFrame layout");
_Static_assert(sizeof(BonePartsFrame) == 0x190, "BonePartsFrame layout");

/* Put the stand-in node, and the item, where one bone is. */
static void bone_node_place(uint32_t bone_va, uint32_t node_va, uint32_t item_va, uint32_t frame_va)
{
    const uint32_t placed_va = bone_va + (uint32_t)offsetof(PosedBone, placed);
    const uint32_t node_world_va = node_va + (uint32_t)offsetof(RenderNode, world);
    const uint32_t world_va = frame_va + (uint32_t)offsetof(BonePartsFrame, world);
    const uint32_t to_view_va = frame_va + (uint32_t)offsetof(BonePartsFrame, object_to_view);
    BonePartsFrame *f = GUEST(BonePartsFrame, frame_va);

    guest_call(MAT4_MULTIPLY_VA, world_va, placed_va, 1, &node_world_va);
    guest_call(MAT4_COPY_VA, frame_va + (uint32_t)offsetof(BonePartsFrame, node.world), world_va, 0, NULL);
    f->node.flags |= CAMERA_NODE_INVERSE_STALE;
    f->node.size = GUEST(const PosedBone, bone_va)->size * GUEST(const RenderNode, node_va)->size;
    f->node.inverse_size = *GUEST(const float, GAME_FLOAT_1_VA) / f->node.size;
    guest_call(MAT4_MULTIPLY_VA, item_va + (uint32_t)offsetof(RenderItem, object_to_view), placed_va, 1, &to_view_va);
}

/* 0x000F75B0 (slot +0x14 of the vtable 0x00234CBC): the shadow of a model made of others fixed
 * to bones: each part's own shadow, with the item and a stand-in node moved to its bone. The
 * item is left pointing at that node, which is gone by then, with no state and with the last
 * bone's matrix (kept). */
static void bone_parts_shadow_draw(uint32_t model_va, uint32_t item_va, uint32_t frame_va)
{
    const BonePartsModel *model = GUEST(const BonePartsModel, model_va);
    const uint32_t stand_in_va = frame_va + (uint32_t)offsetof(BonePartsFrame, node);
    RenderItem *item = GUEST(RenderItem, item_va);
    const uint32_t pose_va = item->model_state;
    uint32_t node_va;

    item->model_state = 0;
    guest_call(MAT4_COPY_VA, frame_va + (uint32_t)offsetof(BonePartsFrame, object_to_view), item_va, 0, NULL);
    guest_thiscall(DRAWN_NODE_CONSTRUCT_VA, stand_in_va, 0, NULL);
    node_va = item->node;
    if (GUEST(const RenderNode, node_va)->flags & RENDER_NODE_CASTS_SHADOW)
        GUEST(RenderNode, stand_in_va)->flags |= RENDER_NODE_CASTS_SHADOW;
    item->node = stand_in_va;
    for (int32_t i = 0; i < model->part_count; i++) {
        const BonePart part = GUEST(const BonePart, model->parts)[i];
        const uint32_t bone_va = GUEST(const BonePose, pose_va)->bones + (uint32_t)part.bone * (uint32_t)sizeof(PosedBone);
        if (GUEST(const PosedBone, bone_va)->flags & (BONE_HIDDEN | BONE_NO_SHADOW))
            continue;
        bone_node_place(bone_va, node_va, item_va, frame_va);
        guest_thiscall(GUEST(const ShadowClass, GUEST_U32(part.model))->draw_shadow, part.model, 1, &item_va);
    }
    guest_thiscall(DRAWN_NODE_DESTROY_VA, stand_in_va, 0, NULL);
}

/* thiscall (item); the original aligns its frame to 16. The parts add to the queue:
 * draw_writes_decline. */
void draw_glue_bone_parts_shadow_draw(void)
{
    const uint32_t entry = g_esp, item = guest_arg(0);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(BonePartsFrame);
    g_esp = frame;
    bone_parts_shadow_draw(g_ecx, item, frame);
    g_esp = entry;
    guest_return(4);
}

/* ------------------------------------------------- drawing through another object */

/* What some models hand their drawing to (the object at [0x00283738]). */
#define OTHER_DRAWER_GLOBAL_VA   0x00283738u
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t draw;               /* +0x08  (item, model, model's state) */
    uint32_t frame_end;          /* +0x0C  () */
} OtherDrawerClass;
_Static_assert(offsetof(OtherDrawerClass, frame_end) == 0x0C, "OtherDrawerClass layout");

/* 0x000E7970 (slot +0x10 of the vtable 0x0023408C): a model that does not know how to draw
 * itself: the drawer does it. */
static void model_draw_through_other(uint32_t model_va, uint32_t item_va)
{
    const uint32_t drawer = GUEST_U32(OTHER_DRAWER_GLOBAL_VA);
    const uint32_t arguments[3] = { item_va, model_va, GUEST(const RenderItem, item_va)->model_state };
    guest_call(GUEST(const OtherDrawerClass, GUEST_U32(drawer))->draw, drawer, item_va, 3, arguments);
}

/* thiscall (item); what the drawer writes is not known here: draw_writes_decline */
void draw_glue_model_draw_through_other(void)
{
    const uint32_t entry = g_esp, item = guest_arg(0);
    g_esp = entry - 8u;
    model_draw_through_other(g_ecx, item);
    g_esp = entry;
    guest_return(4);
}

#define SPRITES_FRAME_END_VA     0x000E9060u /* thiscall */
#define NOTHING_VA               0x00029B30u /* a plain return */

/* 0x000E0C00 (slot +0x04 of the shared camera's vtable 0x00234118): the picture is finished: tell
 * the other drawer, then turn over the sprites' buffers (0x000E9060). Once a picture, not once a
 * view: two views of one picture have to share it. */
static void picture_finished(uint32_t camera_va)
{
    const uint32_t drawer = GUEST_U32(OTHER_DRAWER_GLOBAL_VA);
    guest_thiscall(GUEST(const OtherDrawerClass, GUEST_U32(drawer))->frame_end, drawer, 0, NULL);
    guest_thiscall(SPRITES_FRAME_END_VA, camera_va, 0, NULL);
    guest_thiscall(NOTHING_VA, camera_va, 0, NULL);
}

/* thiscall, no arguments; draw_writes_decline as above. The original jumps to the last call. */
void draw_glue_picture_finished(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    picture_finished(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* ------------------------------------------------- strips in the world */

/* The loose strips' own pair of vertex and index buffers, one of each written while the other is
 * drawn (the same object as SpriteBuffers). */
typedef struct {
    uint8_t  unknown_0x000[0x450];
    uint8_t  buffer;             /* +0x450  which of the two is written this frame */
    uint8_t  unknown_0x451[3];
    uint32_t vertices[2];        /* +0x454  D3D vertex buffers of StripVertex */
    uint32_t indices[2];         /* +0x45C  D3D index buffers */
    uint32_t next_vertex;        /* +0x464  StripVertex * */
    uint32_t next_index;         /* +0x468  uint16_t * */
    uint16_t vertex_count;       /* +0x46C  written so far */
    uint16_t index_count;        /* +0x46E */
} StripBuffers;
_Static_assert(offsetof(StripBuffers, vertices) == 0x454, "StripBuffers layout");
_Static_assert(offsetof(StripBuffers, next_vertex) == 0x464, "StripBuffers layout");
_Static_assert(offsetof(StripBuffers, index_count) == 0x46E, "StripBuffers layout");

/* what the caller gives: a vertex of the loose quads' buffer (objects.c) */
typedef struct {
    float    x, y, z, u, v;      /* +0x00  world space */
    float    red, green, blue, alpha;    /* +0x14 */
    uint8_t  starts_strip;       /* +0x24  the first two of each separate strip */
    uint8_t  unknown_0x25[3];
} StripCorner;
_Static_assert(offsetof(StripCorner, red) == 0x14, "StripCorner layout");
_Static_assert(sizeof(StripCorner) == 0x28, "StripCorner layout");

typedef struct { float x, y, z, u, v; uint8_t blue, green, red, alpha; } StripVertex;
_Static_assert(sizeof(StripVertex) == 0x18, "StripVertex layout");

#define SHADER_WORLD_STRIP_VA 0x0027DB48u

static void strip_index_add(StripBuffers *buffers, uint16_t index)
{
    *GUEST(uint16_t, buffers->next_index) = index;
    buffers->next_index += (uint32_t)sizeof(uint16_t);
    buffers->index_count++;
}

/* Copy one corner. One that starts a strip has the index before it written again first: the
 * triangles that joins on are flat and do not show. Answers whether it is not quite opaque. */
static bool strip_corner_add(StripBuffers *buffers, const StripCorner *corner)
{
    StripVertex *out = GUEST(StripVertex, buffers->next_vertex);
    out->x = corner->x;
    out->y = corner->y;
    out->z = corner->z;
    out->u = corner->u;
    out->v = corner->v;
    out->red = sprite_channel(corner->red);
    out->green = sprite_channel(corner->green);
    out->blue = sprite_channel(corner->blue);
    out->alpha = sprite_channel(corner->alpha);
    if (corner->starts_strip)
        strip_index_add(buffers, GUEST(const uint16_t, buffers->next_index)[-1]);
    strip_index_add(buffers, buffers->vertex_count);
    buffers->vertex_count++;
    buffers->next_vertex += (uint32_t)sizeof(StripVertex);
    return out->alpha < 0xFF;
}

/* 0x000E9250 (slot +0x30 of the shared camera's vtable 0x00234118): queue strips of triangles
 * whose corners are points of the world: the effects' loose quads. The matrix is this moment's
 * view x projection; the corners themselves are the same for every view. All sort as one thing,
 * at the distance the caller gives. */
static void world_strips_draw(uint32_t buffers_va, const StripCorner *corners, int32_t count, uint32_t material_va,
                              float distance)
{
    StripBuffers *buffers = GUEST(StripBuffers, buffers_va);
    const uint32_t first_index = buffers->index_count, projection = buffers_va + (uint32_t)offsetof(SharedCamera, projection);
    uint32_t flags = RENDER_FLAG_1;
    bool blended = false;
    EntrySpan span;

    for (int32_t i = 0; i < count; i++)
        blended |= strip_corner_add(buffers, &corners[i]);
    guest_call(MAT4_MULTIPLY_TURNED_VA, transform_add(render_queue()), buffers_va + (uint32_t)offsetof(SharedCamera, view),
               1, &projection);
    render_queue()->placement = -1;
    render_queue()->opacity = *GUEST(const float, GAME_FLOAT_1_VA);
    material_register(material_va, RENDER_LAYER_SOLID);
    render_queue()->depth_key = depth_key(distance);
    if (blended) {
        flags |= RENDER_ALPHA_BLEND;
        render_queue()->layer = RENDER_LAYER_BLENDED;
    }
    buffers_set(buffers->vertices[buffers->buffer], (int16_t)sizeof(StripVertex), buffers->indices[buffers->buffer]);
    /* its first vertex is given as the one after its last (kept: strips are drawn by index) */
    span = (EntrySpan){ buffers->vertex_count, (uint32_t)count, first_index,
                        (uint32_t)(uint16_t)(buffers->index_count - first_index) - 2u };
    entry_add_by_material(*GUEST(const uint32_t, SHADER_WORLD_STRIP_VA), flags, span);
}

/* thiscall (corners, count, material or 0, distance: a float); the original puts the plain
 * material in its own argument when there is none */
void draw_glue_world_strips_draw(void)
{
    const uint32_t entry = g_esp, corners = guest_arg(0), count = guest_arg(1);
    uint32_t *material = GUEST(uint32_t, entry + 12u);
    if (!*material)
        *material = g_ecx + (uint32_t)offsetof(SpriteBuffers, plain_material);
    g_esp = entry - 20u;
    world_strips_draw(g_ecx, GUEST(const StripCorner, corners), (int32_t)count, *material, *GUEST(const float, entry + 16u));
    g_esp = entry;
    guest_return(16);
}

/* The new vertices and indices: as many as the caller's corners ask for. The original does not
 * ask whether they still fit. */
int draw_writes_world_strips_draw(GuestRange *out, int max)
{
    const StripBuffers *buffers = GUEST(const StripBuffers, g_ecx);
    const StripCorner *corners = GUEST(const StripCorner, guest_arg(0));
    const uint32_t count = (int32_t)guest_arg(1) > 0 ? guest_arg(1) : 0u;
    const uint32_t material = guest_arg(2) ? guest_arg(2) : g_ecx + (uint32_t)offsetof(SpriteBuffers, plain_material);
    QueueUse use = { .transforms = 1, .entries = 1 };
    uint32_t indices = count;
    int n = material_ranges(out, max, 0, material, &use);

    for (uint32_t i = 0; i < count; i++)
        indices += corners[i].starts_strip ? 1u : 0u;
    n = queue_ranges(out, max, n, &use);
    n = add_write_range(out, max, n, g_esp + 12u, sizeof(uint32_t));        /* its third argument */
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(StripBuffers, next_vertex),
                        (uint32_t)(sizeof(StripBuffers) - offsetof(StripBuffers, next_vertex)));
    n = add_write_range(out, max, n, buffers->next_vertex, count * (uint32_t)sizeof(StripVertex));
    return add_write_range(out, max, n, buffers->next_index, indices * (uint32_t)sizeof(uint16_t));
}

#define VERTEX_BUFFER_LOCK_VA 0x001DD6C0u    /* D3DVertexBuffer_Lock2 (buffer, flags): where its data is */
typedef struct { uint32_t unknown_0x00, data; } IndexBuffer;                       /* +0x04 */

static uint32_t vertex_buffer_lock(uint32_t buffer)
{
    const uint32_t arguments[2] = { buffer, 0 };
    return guest_call(VERTEX_BUFFER_LOCK_VA, 0, 0, 2, arguments);   /* stdcall: no `this` */
}

/* 0x000E8FF0: before anything is drawn: start this frame's buffers for loose strips and screen
 * sprites from the beginning. Once a picture: a second view that did it again would write over
 * what the first one's entries still point at. */
static void loose_buffers_begin(uint32_t buffers_va)
{
    StripBuffers *strips = GUEST(StripBuffers, buffers_va);
    SpriteBuffers *sprites = GUEST(SpriteBuffers, buffers_va);

    strips->index_count = 0;
    sprites->sprite_vertices = 0;
    strips->vertex_count = 0;
    strips->next_vertex = vertex_buffer_lock(strips->vertices[strips->buffer]);
    sprites->next_sprite_vertex = vertex_buffer_lock(sprites->sprite_buffers[sprites->buffer]);
    strips->next_index = GUEST(const IndexBuffer, strips->indices[strips->buffer])->data;
}

/* thiscall, no arguments. Direct3D's lock can wait for the graphics processor and write its push
 * buffer: draw_writes_decline. */
void draw_glue_loose_buffers_begin(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    loose_buffers_begin(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* ------------------------------------------------- skinned meshes */

typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t parts;              /* +0x24  SkinPart[] */
    int32_t  part_count;         /* +0x28 */
} SkinMesh;
_Static_assert(offsetof(SkinMesh, parts) == 0x24, "SkinMesh layout");

typedef struct {
    uint32_t vertices, indices;  /* +0x00 */
    uint32_t morph_buffers;      /* +0x08  uint32_t[]: a D3D vertex buffer for each shape */
    int32_t  morph_count;        /* +0x0C */
    uint8_t  unknown_0x10[8];
    int16_t  vertex_stride;      /* +0x18 */
    int16_t  strip_count;        /* +0x1A */
    uint32_t strips;             /* +0x1C  SkinStrip[] */
} SkinPart;
_Static_assert(offsetof(SkinPart, vertex_stride) == 0x18, "SkinPart layout");
_Static_assert(sizeof(SkinPart) == 0x20, "SkinPart layout");

typedef struct {
    int16_t   bone_count;        /* +0x00 */
    BonePlace bones[32];         /* +0x02 */
    uint16_t  first_vertex, vertex_count, first_index, index_count;   /* +0x82 */
    uint8_t   unknown_0x8A[2];
    int16_t   material;          /* +0x8C */
} SkinStrip;
_Static_assert(offsetof(SkinStrip, first_vertex) == 0x82, "SkinStrip layout");
_Static_assert(sizeof(SkinStrip) == 0x8E, "SkinStrip layout");

/* more of a SkinnedPose */
typedef struct { uint32_t unknown_0x00; float weight; } MorphWeight;                /* +0x04 */
typedef struct {
    uint8_t  unknown_0x00[0x64];
    uint32_t morphs;             /* +0x64  MorphWeight[] */
    uint8_t  unknown_0x68[0x1C];
    uint32_t materials;          /* +0x84  RenderMaterial *[] */
} SkinState;
_Static_assert(offsetof(SkinState, morphs) == 0x64, "SkinState layout");
_Static_assert(offsetof(SkinState, materials) == 0x84, "SkinState layout");

#define MORPHS_AT_ONCE      4
#define MORPH_WEIGHT_LEAST_VA 0x00234D60u    /* 1e-6 */
#define SHADERS_SKIN_VA     0x00283840u      /* four kinds each: plain, morphed, lit, lit and morphed */
enum { SKIN_KIND_PLAIN = 1, SKIN_KIND_4 = 2, SKIN_MORPHED = 4, SKIN_LIT = 8 };

/* The shapes that count for something, the first four of them, in the queue and the placement;
 * the places left over are cleared, unless there is no shape at all. */
static uint32_t skin_morphs_set(const SkinPart *part, const SkinState *state, uint32_t weights_va)
{
    const float least = *GUEST(const float, MORPH_WEIGHT_LEAST_VA);
    uint32_t *buffers = GUEST(uint32_t, render_queue_va() + (uint32_t)offsetof(RenderQueue, morph_vertices));
    float *weights = GUEST(float, weights_va);
    int32_t used = 0;

    for (int32_t i = 0; i < part->morph_count; i++) {
        const float weight = GUEST(const MorphWeight, state->morphs)[i].weight;
        if (!(weight > least) || used >= MORPHS_AT_ONCE)
            continue;
        buffers[used] = GUEST(const uint32_t, part->morph_buffers)[i];
        weights[used] = weight;
        used++;
    }
    if (used == 0)
        return 0;
    for (; used < MORPHS_AT_ONCE; used++) {
        buffers[used] = 0;
        weights[used] = 0.0f;
    }
    return SKIN_MORPHED;
}

/* The bones of one strip as commands; a strip with none keeps the commands of the one before. */
static void skin_bones_queue(uint32_t strip_va, const SkinnedPose *pose)
{
    const SkinStrip *strip = GUEST(const SkinStrip, strip_va);
    const BonePlace *bones = GUEST(const BonePlace, strip_va + (uint32_t)offsetof(SkinStrip, bones));
    const uint32_t start = commands_end();

    if (strip->bone_count == 0)
        return;
    for (int32_t i = 0; i < strip->bone_count; i++)
        command_constants(RENDER_CONSTANT(CONSTANT_FIRST_BONE + 3 * (int)bones[i].place),
                          pose->bone_matrices[pose->current] + (uint32_t)(int32_t)bones[i].bone * (uint32_t)sizeof(ViewMat4), 3);
    command_end();
    render_queue()->entry_commands = start;
}

/* The kind of vertex program is 2 or 1 by the material alone. The original also looks at two bits
 * of the mesh's flags for kinds 0 and 3, but above the 16 it loads: they are never set (kept). */
static uint32_t skin_shader(uint32_t material_va, uint32_t variant)
{
    const uint32_t kind = GUEST(const RenderMaterial, material_va)->flags & MATERIAL_SHADER_4 ? SKIN_KIND_4 : SKIN_KIND_PLAIN;
    return GUEST(const uint32_t, SHADERS_SKIN_VA)[kind + variant];
}

static void skin_strip_queue(uint32_t strip_va, const RenderItem *item, uint32_t variant, uint32_t flags, uint32_t pass)
{
    const SkinStrip *strip = GUEST(const SkinStrip, strip_va);
    const uint32_t material = GUEST(const uint32_t, GUEST(const SkinState, item->model_state)->materials)[strip->material];
    const EntrySpan span = { strip->first_vertex, strip->vertex_count, strip->first_index, (uint16_t)(strip->index_count - 2) };

    if (material_hidden(material))
        return;
    skin_bones_queue(strip_va, GUEST(const SkinnedPose, item->model_state));
    material_register(material, GUEST(const RenderNode, item->node)->flags & RENDER_NODE_CASTS_SHADOW
                                    ? RENDER_LAYER_CASTER : RENDER_LAYER_SOLID);
    entry_add(skin_shader(material, variant), flags, span,
              (uint16_t)pass == RENDER_NO_PASS ? render_queue()->material : pass);
}

/* 0x000EE2F0: queue a skinned mesh, one entry for each strip whose material is not hidden, with
 * its bones and shapes; what mesh_draw is for a rigid one. The bones are matrices in the
 * object's space: the view is only in the matrix and placement the caller added last. */
static void skin_draw(const SkinMesh *skin, const RenderItem *item, bool lit, uint32_t *flags, uint32_t pass,
                      uint32_t *part_slot)
{
    const RenderQueue *queue = render_queue();
    const uint32_t weights_va = queue->placements + (queue->placement_count - 1u) * (uint32_t)sizeof(RenderPlacement)
        + (uint32_t)offsetof(RenderPlacement, morph_weights);

    item_state_set(item);
    *flags |= RENDER_FLAG_1;                 /* the original keeps it in its own third argument */
    for (int32_t p = 0; p < skin->part_count; p++) {
        const SkinPart *part = &GUEST(const SkinPart, skin->parts)[p];
        uint32_t variant = lit ? SKIN_LIT : 0;
        *part_slot = skin->parts + (uint32_t)p * (uint32_t)sizeof(SkinPart);    /* kept: its second argument holds the part */
        buffers_set(part->vertices, part->vertex_stride, part->indices);
        variant += skin_morphs_set(part, GUEST(const SkinState, item->model_state), weights_va);
        for (int32_t s = 0; s < part->strip_count; s++)
            skin_strip_queue(part->strips + (uint32_t)s * (uint32_t)sizeof(SkinStrip), item, variant, *flags, pass);
        render_queue()->morph_vertices[0] = 0;
    }
    render_queue()->entry_commands = 0;
}

/* thiscall (item, lit: a byte, flags, pass) */
void draw_glue_skin_draw(void)
{
    const uint32_t entry = g_esp, item = guest_arg(0), pass = guest_arg(3);
    const bool lit = (guest_arg(1) & 0xFFu) != 0;
    g_esp = entry - 0x40u;
    skin_draw(GUEST(const SkinMesh, g_ecx), GUEST(const RenderItem, item), lit, GUEST(uint32_t, entry + 12u), pass,
              GUEST(uint32_t, entry + 8u));
    g_esp = entry;
    guest_return(16);
}

int draw_writes_skin_draw(GuestRange *out, int max)
{
    const SkinMesh *skin = GUEST(const SkinMesh, g_ecx);
    const uint32_t materials = GUEST(const SkinState, GUEST(const RenderItem, guest_arg(0))->model_state)->materials;
    const RenderQueue *queue = render_queue();
    QueueUse use = { 0 };
    int n = add_write_range(out, max, 0, g_esp + 8u, 2 * sizeof(uint32_t));   /* its second and third arguments */

    n = add_write_range(out, max, n, queue->placements + (queue->placement_count - 1u) * (uint32_t)sizeof(RenderPlacement)
                        + (uint32_t)offsetof(RenderPlacement, morph_weights), sizeof(RenderVec4));
    for (int32_t p = 0; p < skin->part_count && n >= 0; p++) {
        const SkinPart *part = &GUEST(const SkinPart, skin->parts)[p];
        for (int32_t s = 0; s < part->strip_count && n >= 0; s++) {
            const SkinStrip *strip = &GUEST(const SkinStrip, part->strips)[s];
            const uint32_t material = GUEST(const uint32_t, materials)[strip->material];
            if (material_hidden(material))
                continue;
            use.entries++;
            if (strip->bone_count != 0)
                use.commands += (strip->bone_count > 0 ? 4u * (uint32_t)strip->bone_count : 0u) + 1u;
            n = material_ranges(out, max, n, material, &use);
        }
    }
    return queue_ranges(out, max, n, &use);
}

/* ------------------------------------------------- the sky */

#define RENDER_COMMAND_STATE  0x02FE140Bu    /* a Direct3D render state, its value */
#define STATE_DEPTH_WRITE     0x40u          /* D3DRS_ZWRITEENABLE, by its place in the XDK's list */
#define SKY_RADIUS_VA         0x002348C4u    /* 1024.0f */
#define SKY_GLOW_DISTANCE_VA  0x00225DCCu    /* 0.8: of the far distance */
#define SKY_GLOW_SIZE_VA      0x002348C0u    /* 0.015: the same */
#define SKY_GLOW_SPOT_VA      0x0022C944u    /* 32.0f, pixels */
#define MAT4_IDENTITY_VALUE_VA 0x00250A00u

typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t mesh;               /* +0x1C  Mesh * */
    ViewVec3 sun_direction;      /* +0x20 */
    uint32_t glow;               /* +0x2C  Mesh * of the sun, or 0 */
    uint32_t visibility_test;    /* +0x30  last frame's, for the glow */
} Sky;
_Static_assert(offsetof(Sky, sun_direction) == 0x20, "Sky layout");
_Static_assert(offsetof(Sky, visibility_test) == 0x30, "Sky layout");

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t  unknown_0x000[0x38];
    ViewVec3 glow_at;            /* +0x038 */
    ViewVec3 spot;               /* +0x044 */
    ViewMat4 glow_world;         /* +0x050 */
    ViewMat4 view;               /* +0x090  the camera's without its place */
    ViewMat4 glow_view;          /* +0x0D0  the same again */
    ViewMat4 glow_to_view;       /* +0x110 */
} SkyFrame;
_Static_assert(offsetof(SkyFrame, glow_world) == 0x050, "SkyFrame layout");
_Static_assert(sizeof(SkyFrame) == 0x150, "SkyFrame layout");

/* The view as it would be with the eye at the origin of the world. */
static void view_turn_only(uint32_t out_va)
{
    ViewMat4 *out = GUEST(ViewMat4, out_va);
    guest_call(MAT4_COPY_VA, out_va, shared_camera_va() + (uint32_t)offsetof(SharedCamera, view), 0, NULL);
    out->m[3][0] = 0.0f;
    out->m[3][1] = 0.0f;
    out->m[3][2] = 0.0f;
    out->m[3][3] = *GUEST(const float, GAME_FLOAT_1_VA);
}

static void item_make_sky(uint32_t item_va, uint32_t view_va)
{
    RenderItem *item = GUEST(RenderItem, item_va);
    item->node = 0;
    item->model_state = 0;
    item->opacity = *GUEST(const float, GAME_FLOAT_1_VA);
    memset(item->unknown_0x80, 0, sizeof item->unknown_0x80);
    guest_call(MAT4_COPY_VA, item_va, view_va, 0, NULL);
    item->centre = (ViewVec3){ 0.0f, 0.0f, 0.0f };
    item->radius = *GUEST(const float, SKY_RADIUS_VA);
}

/* The start of commands that turn writing of depths on or off for the entries that follow. */
static void sky_depth_write_queue(uint32_t on)
{
    const uint32_t start = commands_end();
    const uint32_t words[3] = { RENDER_COMMAND_STATE, STATE_DEPTH_WRITE, on };
    command_add(words, 3);
    command_end();
    render_queue()->entry_commands = start;
}

static void sky_mesh_queue(const Mesh *mesh)
{
    for (int32_t p = 0; p < mesh->part_count; p++) {
        const MeshPart *part = &GUEST(const MeshPart, mesh->parts)[p];
        const MeshStrip *strips = GUEST(const MeshStrip, part->strips);
        part_buffers_set(part);
        for (int32_t s = 0; s < part->strip_count; s++) {
            material_register(strip_material(mesh->materials, &strips[s]), RENDER_LAYER_SOLID);
            entry_add(*GUEST(const uint32_t, SHADERS_UNLIT_VA), RENDER_FLAG_1, strip_span(&strips[s]), render_queue()->material);
        }
    }
}

/* The sun's glow: at 0.8 of the far distance along its direction, 0.015 of it large and never
 * turned to the eye, as bright as last frame's test spot was visible (as mesh_queue_glow). */
static void sky_glow_queue(uint32_t sky_va, uint32_t item_va, uint32_t frame_va)
{
    const uint32_t world_va = frame_va + (uint32_t)offsetof(SkyFrame, glow_world);
    const uint32_t view_va = frame_va + (uint32_t)offsetof(SkyFrame, glow_view);
    const uint32_t to_view_va = frame_va + (uint32_t)offsetof(SkyFrame, glow_to_view);
    const uint32_t spot[2] = { draw_float_bits(32.0f), frame_va + (uint32_t)offsetof(SkyFrame, spot) };
    const uint32_t glow[2] = { item_va, 0 };
    const float far_z = GUEST(const SharedCamera, shared_camera_va())->far_z;
    const float size = far_z * *GUEST(const float, SKY_GLOW_SIZE_VA);
    const uint32_t distance = draw_float_bits(far_z * *GUEST(const float, SKY_GLOW_DISTANCE_VA));
    SkyFrame *f = GUEST(SkyFrame, frame_va);
    Sky *sky = GUEST(Sky, sky_va);
    uint32_t start;

    guest_call(VEC3_SCALE_VA, frame_va + (uint32_t)offsetof(SkyFrame, glow_at),
               sky_va + (uint32_t)offsetof(Sky, sun_direction), 1, &distance);
    view_turn_only(view_va);
    guest_call(MAT4_COPY_VA, world_va, MAT4_IDENTITY_VALUE_VA, 0, NULL);
    f->glow_world.m[0][0] = f->glow_world.m[1][1] = f->glow_world.m[2][2] = size;
    f->glow_world.m[3][0] = f->glow_at.x;
    f->glow_world.m[3][1] = f->glow_at.y;
    f->glow_world.m[3][2] = f->glow_at.z;
    guest_call(MAT4_MULTIPLY_VA, to_view_va, world_va, 1, &view_va);
    transform_project(transform_add(render_queue()), to_view_va);

    start = commands_end();
    const uint32_t result[3] = { RENDER_COMMAND_TEST_RESULT, *GUEST(const uint32_t, SKY_GLOW_SPOT_VA), sky->visibility_test };
    command_add(result, 3);
    f->spot = (ViewVec3){ 0.0f, 0.0f, 0.0f };
    sky->visibility_test = guest_thiscall(VISIBILITY_TEST_ADD_VA, render_queue_va(), 2, spot);
    command_end();
    render_queue()->entry_commands = start;
    guest_thiscall(MESH_DRAW_GLOW_VA, sky->glow, 2, glow);
}

/* 0x000E7150 (slot +0x10 of the vtable 0x00234890): draw the sky: its mesh round the eye, with
 * the view's turn but not its place, and without writing depths; then the sun's glow. It is
 * drawn before the rest because each step moves on the queue's view number, the first thing
 * entries are sorted by. For two eyes it must be queued once for each view's turn and
 * projection; being without a place, it is infinitely far in both. */
static void sky_draw(uint32_t sky_va, uint32_t item_va, uint32_t frame_va)
{
    static const EntrySpan nothing = { 0, 0, 0, 0 };
    const uint32_t view_va = frame_va + (uint32_t)offsetof(SkyFrame, view);
    const Sky *sky = GUEST(const Sky, sky_va);
    uint32_t transform_va;

    placement_add();
    transform_va = transform_add(render_queue());
    view_turn_only(view_va);
    transform_project(transform_va, view_va);
    item_make_sky(item_va, view_va);

    render_queue()->view_serial++;
    sky_depth_write_queue(0);
    material_register(plain_material_va(), RENDER_LAYER_SOLID);
    entry_add_by_material(0, 0, nothing);
    render_queue()->view_serial++;
    render_queue()->opacity = GUEST(const RenderItem, item_va)->opacity;
    sky_mesh_queue(GUEST(const Mesh, sky->mesh));
    render_queue()->view_serial++;
    sky_depth_write_queue(1);
    entry_add(0, 0, nothing, render_queue()->material);
    render_queue()->view_serial++;
    if (sky->glow)
        sky_glow_queue(sky_va, item_va, frame_va);
    render_queue()->entry_commands = 0;
}

/* thiscall (item); the original aligns its frame to 16 */
void draw_glue_sky_draw(void)
{
    const uint32_t entry = g_esp, item = guest_arg(0);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(SkyFrame);
    g_esp = frame;
    sky_draw(g_ecx, item, frame);
    g_esp = entry;
    guest_return(4);
}

/* the item's place, state, opacity and sphere; the queue; the glow's test number */
int draw_writes_sky_draw(GuestRange *out, int max)
{
    const uint32_t item_va = guest_arg(0);
    const Sky *sky = GUEST(const Sky, g_ecx);
    const Mesh *mesh = GUEST(const Mesh, sky->mesh);
    QueueUse use = { .placements = 1, .transforms = 2, .entries = 2, .commands = 8 };
    int n = material_ranges(out, max, 0, plain_material_va(), &use);

    for (int32_t p = 0; p < mesh->part_count; p++) {
        const MeshPart *part = &GUEST(const MeshPart, mesh->parts)[p];
        for (int32_t s = 0; s < part->strip_count && n >= 0; s++) {
            use.entries++;
            n = material_ranges(out, max, n, strip_material(mesh->materials, &GUEST(const MeshStrip, part->strips)[s]), &use);
        }
    }
    if (sky->glow) {
        RenderItem no_state = { .materials = GUEST(const RenderItem, item_va)->materials };
        const Mesh *glow = GUEST(const Mesh, sky->glow);
        const uint32_t materials = mesh_materials(glow, &no_state);
        use.commands += GLOW_COMMAND_WORDS;
        for (int32_t p = 0; p < glow->part_count; p++) {
            const MeshPart *part = &GUEST(const MeshPart, glow->parts)[p];
            for (int32_t s = 0; s < part->strip_count && n >= 0; s++) {
                use.entries++;
                n = material_ranges(out, max, n, strip_material(materials, &GUEST(const MeshStrip, part->strips)[s]), &use);
            }
        }
        n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(Sky, visibility_test), sizeof(uint32_t));
    }
    n = add_write_range(out, max, n, item_va, sizeof(RenderItem));
    return queue_ranges(out, max, n, &use);
}

/* ------------------------------------------------- particles */

/* What the particles of one effect look like and how they face. */
enum {
    PARTICLES_UPRIGHT    = 0x00008,          /* quads stand in the world's x and z */
    PARTICLES_HALF_TURN  = 0x00010,          /* their height follows the world's x, their width the screen */
    PARTICLES_STRETCH    = 0x00040,          /* along the way they move */
    PARTICLES_OTHER_SHADER = 0x00080,
    PARTICLES_BACKWARDS  = 0x00200,          /* last group first, by each group's other list */
    PARTICLES_SORT_NEARER = 0x00400,
    PARTICLES_SORT_FARTHER = 0x00800,
    PARTICLES_ON_NODE    = 0x10000,          /* places are in the node's space, not the world's */
};
typedef struct {
    uint8_t  unknown_0x000[0xB8];
    uint32_t flags;              /* +0x0B8  PARTICLES_... */
    uint8_t  unknown_0x0BC[0x90];
    int16_t  columns, rows;      /* +0x14C  pictures in the texture; 0 for one */
} ParticleLook;
_Static_assert(offsetof(ParticleLook, columns) == 0x14C, "ParticleLook layout");

typedef struct {
    uint8_t  unknown_0x00[0x20];
    uint32_t look;               /* +0x20  ParticleLook * */
    uint32_t material;           /* +0x24  RenderMaterial * */
} ParticleKind;
_Static_assert(offsetof(ParticleKind, material) == 0x24, "ParticleKind layout");

typedef struct { float x, y, z, radius; } ParticleSphere;

/* particles that are near one another, on two lists: one each way */
typedef struct {
    ParticleSphere bounds;       /* +0x00 */
    int16_t  first[2];           /* +0x10  -1: none */
    int16_t  count;              /* +0x14 */
    uint8_t  unknown_0x16[2];
} ParticleGroup;
_Static_assert(sizeof(ParticleGroup) == 0x18, "ParticleGroup layout");

typedef struct {
    uint8_t  unknown_0x00[0x44];
    ParticleSphere bounds;       /* +0x44 */
    uint8_t  unknown_0x54[0x3C];
    uint32_t groups;             /* +0x90  ParticleGroup[] */
    uint8_t  unknown_0x94[8];
    uint16_t alive;              /* +0x9C */
    uint8_t  blended;            /* +0x9E */
    uint8_t  group_count;        /* +0x9F */
} ParticleCloud;
_Static_assert(offsetof(ParticleCloud, groups) == 0x90, "ParticleCloud layout");
_Static_assert(offsetof(ParticleCloud, group_count) == 0x9F, "ParticleCloud layout");

typedef struct {
    float    red, green, blue, alpha;    /* +0x00 */
    ViewVec3 place;              /* +0x10 */
    ViewVec3 velocity;           /* +0x1C */
    uint8_t  unknown_0x28[0x0C];
    int16_t  next[2];            /* +0x34 */
} Particle;
_Static_assert(offsetof(Particle, next) == 0x34, "Particle layout");
_Static_assert(sizeof(Particle) == 0x38, "Particle layout");

typedef struct {
    uint8_t  unknown_0x00[0x24];
    float    size;               /* +0x24 */
    uint8_t  unknown_0x28[4];
    float    angle;              /* +0x2C */
    uint8_t  unknown_0x30[0x0C];
    int16_t  column, row;        /* +0x3C  its picture */
} ParticleShape;
_Static_assert(offsetof(ParticleShape, column) == 0x3C, "ParticleShape layout");
_Static_assert(sizeof(ParticleShape) == 0x40, "ParticleShape layout");

/* Every effect's particles, and the buffers their quads go to. */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t particles;          /* +0x04  Particle[] */
    uint8_t  unknown_0x08[8];
    uint32_t shapes;             /* +0x10  ParticleShape[] */
    uint32_t unknown_0x14;
    uint32_t shader, other_shader;   /* +0x18 */
    uint32_t vertex_buffers[2];  /* +0x20  D3D vertex buffers */
    uint32_t indices;            /* +0x28  D3D index buffer: six for each quad, always the same */
    uint16_t vertex_count;       /* +0x2C  written so far this frame */
    uint16_t index_count;        /* +0x2E */
    uint32_t buffer;             /* +0x30  which of the two is written this frame */
    uint32_t vertices;           /* +0x34  ParticleVertex[], that buffer's data */
} ParticleSystem;
_Static_assert(offsetof(ParticleSystem, shapes) == 0x10, "ParticleSystem layout");
_Static_assert(offsetof(ParticleSystem, vertex_buffers) == 0x20, "ParticleSystem layout");
_Static_assert(offsetof(ParticleSystem, vertices) == 0x34, "ParticleSystem layout");

typedef struct { float x, y, z; uint8_t blue, green, red, alpha; float u, v; } ParticleVertex;     /* view space */
_Static_assert(sizeof(ParticleVertex) == 0x18, "ParticleVertex layout");

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t  unknown_0x000[0x74];
    ViewVec3 corner;             /* +0x074 */
    uint8_t  unknown_0x080[0x0C];
    ViewVec3 up;                 /* +0x08C  of the particle being drawn, in view space */
    uint8_t  unknown_0x098[4];
    ViewVec3 right;              /* +0x09C */
    ViewVec3 centre;             /* +0x0A8 */
    ViewVec3 depth_axis;         /* +0x0B4 */
    ViewVec2 picture[4];         /* +0x0C0 */
    uint32_t group_flags;        /* +0x0E0 */
    ParticleSphere in_view;      /* +0x0E4 */
    ViewVec3 way;                /* +0x0F4 */
    ViewMat4 node_to_view;       /* +0x100 */
} ParticleFrame;
_Static_assert(offsetof(ParticleFrame, right) == 0x09C, "ParticleFrame layout");
_Static_assert(offsetof(ParticleFrame, picture) == 0x0C0, "ParticleFrame layout");
_Static_assert(offsetof(ParticleFrame, in_view) == 0x0E4, "ParticleFrame layout");
_Static_assert(offsetof(ParticleFrame, node_to_view) == 0x100, "ParticleFrame layout");
_Static_assert(sizeof(ParticleFrame) == 0x140, "ParticleFrame layout");
#define PARTICLE_LOCAL(frame_va, name) ((frame_va) + (uint32_t)offsetof(ParticleFrame, name))

/* What stays the same for all the particles of one cloud. */
typedef struct {
    uint32_t system_va, frame_va;
    uint32_t view_va;            /* the shared camera's view matrix */
    uint32_t place_va;           /* the matrix that takes a particle's place to view space */
    ViewVec3 right, up;
    float    picture_width, picture_height;
    bool     stretch;
    int      way;                /* which of the two lists */
} ParticleDrawing;

#define SPHERE_TRANSFORM_VA      0x00093310u /* registers: out, sphere; (matrix) */
#define FRUSTUM_SPHERE_TEST_VA   0x000DFED0u /* thiscall (sphere, matrix, out, flags out); al */
#define VEC3_ADD_SCALED_VA       0x000D4B10u /* registers: sum, v; (float) */
#define SCALAR_COS_VA            0x000D4420u /* (float), on the x87 */
#define QUAD_CORNERS_VA          0x0025806Cu /* ViewVec2[4]: -0.5 or 0.5 each way */
#define PARTICLE_SORT_STEP_VA    0x00225C38u /* 5.0f */

static uint32_t particles_view_va(void)
{
    return GUEST_U32(CAMERA_GLOBAL_COPY_VA) + (uint32_t)offsetof(SharedCamera, view);
}

/* The quads' two directions, in view space: a row of the view matrix is a world axis seen from
 * the camera; (1, 0, 0) and (0, 1, 0) are the picture's own. */
static void particles_face(ParticleDrawing *d, uint32_t flags)
{
    const ViewMat4 *view = GUEST(const ViewMat4, d->view_va);
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    const ViewVec3 world_x = { view->m[0][0], view->m[0][1], view->m[0][2] };

    d->stretch = (flags & PARTICLES_STRETCH) != 0;
    d->right = (ViewVec3){ one, 0.0f, 0.0f };
    if (flags & PARTICLES_UPRIGHT) {
        d->right = world_x;
        d->up = (ViewVec3){ view->m[2][0], view->m[2][1], view->m[2][2] };
    } else if (flags & PARTICLES_HALF_TURN) {
        d->up = world_x;
    } else {
        d->up = (ViewVec3){ 0.0f, one, 0.0f };
    }
}

/* The size of one picture in the texture, and the places of a quad's corners in it. */
static void particles_pictures_set(ParticleDrawing *d, const ParticleLook *look)
{
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    const float width = look->columns > 0 ? one / (float)look->columns : one;
    const float height = look->rows > 0 ? one / (float)look->rows : one;
    ViewVec2 *picture = GUEST(ParticleFrame, d->frame_va)->picture;

    d->picture_width = width;
    d->picture_height = height;
    picture[0] = (ViewVec2){ width, height };
    picture[1] = (ViewVec2){ 0.0f, height };
    picture[2] = (ViewVec2){ 0.0f, 0.0f };
    picture[3] = (ViewVec2){ width, 0.0f };
}

/* All of a cloud sorts at the far side of its sphere, or 5 nearer or farther. */
static void particles_depth_set(const ParticleSphere *in_view, uint32_t flags)
{
    const float step = *GUEST(const float, PARTICLE_SORT_STEP_VA);
    float distance = in_view->radius + in_view->z;
    if (flags & PARTICLES_SORT_NEARER)
        distance = distance - step;
    else if (flags & PARTICLES_SORT_FARTHER)
        distance = distance + step;
    render_queue()->depth_key = depth_key(distance);
}

/* A particle that is stretched points the way it moves, seen in the view, and lies flat to the
 * picture: up = velocity / |velocity| through the view, right = up x (0, 0, 1). The velocity is
 * always taken as the world's, even on a node (kept). */
static void particle_directions(const ParticleDrawing *d, uint32_t velocity_va)
{
    ParticleFrame *f = GUEST(ParticleFrame, d->frame_va);
    const uint32_t up_va = PARTICLE_LOCAL(d->frame_va, up), axis_va = PARTICLE_LOCAL(d->frame_va, depth_axis);
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    uint32_t inverse[2];
    float speed_sq;

    guest_thiscall(VEC3_LENGTH_SQ_VA, velocity_va, 0, NULL);
    speed_sq = (float)guest_pop_st0();
    if (!d->stretch || !(speed_sq > 0.0f)) {
        f->right = d->right;
        f->up = d->up;
        return;
    }
    inverse[0] = draw_float_bits(1.0f);
    inverse[1] = draw_float_bits(speed_sq);
    guest_thiscall(SCALAR_DIV_SQRT_VA, inverse[1], 2, inverse);
    inverse[0] = draw_float_bits((float)guest_pop_st0());
    guest_call(VEC3_SCALE_VA, PARTICLE_LOCAL(d->frame_va, way), velocity_va, 1, inverse);
    guest_call(VEC3_TRANSFORM_DIRECTION_VA, up_va, PARTICLE_LOCAL(d->frame_va, way), 1, &d->view_va);
    f->depth_axis = (ViewVec3){ 0.0f, 0.0f, one };
    guest_call(VEC3_CROSS_VA, PARTICLE_LOCAL(d->frame_va, right), up_va, 1, &axis_va);
}

static float scalar_part(uint32_t function_va, float angle)
{
    const uint32_t bits = draw_float_bits(angle);
    guest_thiscall(function_va, bits, 1, &bits);
    return (float)guest_pop_st0();
}

/* One corner (a, b) of the quad, turned by the particle's angle:
 *   centre + right x (a cos + b sin) + up x (b cos - a sin) */
static ViewVec3 particle_corner(const ParticleDrawing *d, float a, float b, float sine, float cosine)
{
    const uint32_t corner_va = PARTICLE_LOCAL(d->frame_va, corner);
    const uint32_t across = draw_float_bits(a * cosine + b * sine), upwards = draw_float_bits(b * cosine - a * sine);
    ParticleFrame *f = GUEST(ParticleFrame, d->frame_va);

    f->corner = f->centre;
    guest_call(VEC3_ADD_SCALED_VA, corner_va, PARTICLE_LOCAL(d->frame_va, right), 1, &across);
    guest_call(VEC3_ADD_SCALED_VA, corner_va, PARTICLE_LOCAL(d->frame_va, up), 1, &upwards);
    return f->corner;
}

/* The four vertices of one particle. */
static void particle_quad_write(const ParticleDrawing *d, uint32_t particle_va, const ParticleShape *shape, ParticleVertex *out)
{
    const Particle *particle = GUEST(const Particle, particle_va);
    const ViewVec2 *corners = GUEST(const ViewVec2, QUAD_CORNERS_VA);
    const ViewVec2 *picture = GUEST(const ParticleFrame, d->frame_va)->picture;
    const float sine = scalar_part(SCALAR_SIN_VA, shape->angle), cosine = scalar_part(SCALAR_COS_VA, shape->angle);
    uint8_t blue, green, red, alpha;

    guest_call(VEC3_TRANSFORM_POINT_VA, PARTICLE_LOCAL(d->frame_va, centre),
               particle_va + (uint32_t)offsetof(Particle, place), 1, &d->place_va);
    particle_directions(d, particle_va + (uint32_t)offsetof(Particle, velocity));
    blue = sprite_channel(particle->blue);
    green = sprite_channel(particle->green);
    red = sprite_channel(particle->red);
    alpha = sprite_channel(particle->alpha);
    for (int k = 0; k < 4; k++) {
        const ViewVec3 at = particle_corner(d, corners[k].x * shape->size, corners[k].y * shape->size, sine, cosine);
        out[k] = (ParticleVertex){
            at.x, at.y, at.z, blue, green, red, alpha,
            (float)shape->column * d->picture_width + picture[k].x, (float)shape->row * d->picture_height + picture[k].y,
        };
    }
}

/* Is a group in view? (Always asked: the original skips it only for a cloud of no groups.) */
static bool particle_group_visible(const ParticleDrawing *d, uint32_t group_va)
{
    const uint32_t arguments[4] = { group_va, PARTICLE_LOCAL(d->frame_va, node_to_view),
                                    PARTICLE_LOCAL(d->frame_va, in_view), PARTICLE_LOCAL(d->frame_va, group_flags) };
    if (GUEST(const ParticleGroup, group_va)->first[0] < 0)
        return false;
    return (guest_thiscall(FRUSTUM_SPHERE_TEST_VA, shared_camera_va(), 4, arguments) & 0xFFu) != 0;
}

/* The quads of the groups in view, after the ones already written; returns how many. Nothing asks
 * whether they still fit the buffer (kept). */
static uint32_t particle_groups_write(const ParticleDrawing *d, const ParticleCloud *cloud)
{
    const ParticleSystem *system = GUEST(const ParticleSystem, d->system_va);
    const int32_t step = d->way ? -1 : 1;
    uint32_t quads = 0;

    for (int32_t i = d->way ? cloud->group_count - 1 : 0; i >= 0 && i < cloud->group_count; i += step) {
        const uint32_t group_va = cloud->groups + (uint32_t)i * (uint32_t)sizeof(ParticleGroup);
        const ParticleGroup *group = GUEST(const ParticleGroup, group_va);
        int32_t number;
        if (!particle_group_visible(d, group_va))
            continue;
        number = group->first[d->way];
        for (int32_t n = 0; n < group->count; n++) {
            const uint32_t particle_va = system->particles + (uint32_t)number * (uint32_t)sizeof(Particle);
            particle_quad_write(d, particle_va, &GUEST(const ParticleShape, system->shapes)[number],
                                &GUEST(ParticleVertex, system->vertices)[(uint16_t)(system->vertex_count + 4u * quads)]);
            quads++;
            number = GUEST(const Particle, particle_va)->next[d->way];
        }
    }
    return quads;
}

/* The vertices are in view space already: the matrix is the projection alone. */
static void particles_place(uint32_t item_va)
{
    const RenderItem *item = GUEST(const RenderItem, item_va);
    const uint32_t placement_va = placement_add();
    const uint32_t fog_colour_va = placement_va + (uint32_t)offsetof(RenderPlacement, fog_colour);
    RenderPlacement *placement = GUEST(RenderPlacement, placement_va);
    RenderLighting *lights;

    placement->colour_scale = item->colour_scale;
    placement->colour_offset = item->colour_offset;
    lights = GUEST(RenderLighting, lighting_add());
    if (item->sun) {
        lights->ambient = GUEST(const SunLight, item->sun)->ambient;
        lights->sun_colour = GUEST(const SunLight, item->sun)->colour;
    }
    guest_call(MAT4_TRANSPOSE_VA, transform_add(render_queue()),
               GUEST_U32(CAMERA_GLOBAL_COPY_VA) + (uint32_t)offsetof(SharedCamera, projection), 0, NULL);
    guest_call(ITEM_FOG_VA, item_va, placement_va, 1, &fog_colour_va);
    render_queue()->opacity = item->opacity;
}

/* One entry for all of the cloud's quads. */
static void particles_queue(ParticleSystem *system, uint32_t material_va, bool other_shader, bool blended, uint32_t quads)
{
    /* two in from both ends of the strip's indices: the first and last join it to its neighbours */
    const EntrySpan span = { system->vertex_count, (uint16_t)(4u * quads), (uint16_t)(system->index_count + 2),
                             (uint32_t)(uint16_t)(6u * quads) - 4u };
    uint32_t flags = RENDER_FLAG_1;

    material_register(material_va, RENDER_LAYER_SOLID);
    if (!other_shader && blended) {
        render_queue()->layer = RENDER_LAYER_BLENDED;
        flags |= RENDER_ALPHA_BLEND;
    }
    entry_add_by_material(other_shader ? system->other_shader : system->shader, flags, span);
    system->index_count = (uint16_t)(system->index_count + 6u * quads);
    system->vertex_count = (uint16_t)(system->vertex_count + 4u * quads);
}

/* 0x000F1B00: queue a cloud of particles: a quad for each particle of the groups in view, worked
 * out here, on the processor, in the space of the one view the shared camera has. A second eye
 * needs quads of its own (and twice the room in the buffers), or these moved over by the
 * distance between the eyes in the matrix, which only holds while both eyes look the same way. */
static void particles_draw(uint32_t system_va, uint32_t item_va, const ParticleKind *kind, uint32_t cloud_va, uint32_t frame_va)
{
    const ParticleCloud *cloud = GUEST(const ParticleCloud, cloud_va);
    const ParticleLook *look = GUEST(const ParticleLook, kind->look);
    const uint32_t material_va = kind->material, node_to_view = PARTICLE_LOCAL(frame_va, node_to_view);
    ParticleSystem *system = GUEST(ParticleSystem, system_va);
    ParticleDrawing d = { .system_va = system_va, .frame_va = frame_va, .view_va = particles_view_va() };
    uint32_t quads;

    particles_face(&d, look->flags);
    guest_call(MAT4_MULTIPLY_VA, node_to_view, GUEST(const RenderItem, item_va)->node + (uint32_t)offsetof(RenderNode, world),
               1, &d.view_va);
    d.place_va = look->flags & PARTICLES_ON_NODE ? node_to_view : d.view_va;
    guest_call(SPHERE_TRANSFORM_VA, PARTICLE_LOCAL(frame_va, in_view), cloud_va + (uint32_t)offsetof(ParticleCloud, bounds),
               1, &item_va);
    particles_depth_set(&GUEST(const ParticleFrame, frame_va)->in_view, look->flags);
    particles_pictures_set(&d, look);
    d.way = look->flags & PARTICLES_BACKWARDS ? 1 : 0;
    quads = particle_groups_write(&d, cloud);
    if (quads == 0)
        return;
    particles_place(item_va);
    buffers_set(system->vertex_buffers[system->buffer], (int16_t)sizeof(ParticleVertex), system->indices);
    particles_queue(system, material_va, (look->flags & PARTICLES_OTHER_SHADER) != 0, cloud->blended != 0, quads);
}

/* thiscall (item, kind, cloud); a cloud with nothing alive is not looked at. The original aligns
 * its frame to 16. */
void draw_glue_particles_draw(void)
{
    const uint32_t entry = g_esp, item = guest_arg(0), kind = guest_arg(1), cloud = guest_arg(2);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(ParticleFrame);
    g_esp = frame;
    if (GUEST(const ParticleCloud, cloud)->alive)
        particles_draw(g_ecx, item, GUEST(const ParticleKind, kind), cloud, frame);
    g_esp = entry;
    guest_return(12);
}

/* The vertices of every group that has any, in view or not. */
int draw_writes_particles_draw(GuestRange *out, int max)
{
    const ParticleSystem *system = GUEST(const ParticleSystem, g_ecx);
    const ParticleCloud *cloud = GUEST(const ParticleCloud, guest_arg(2));
    const ParticleGroup *groups = GUEST(const ParticleGroup, cloud->groups);
    QueueUse use = { .placements = 1, .transforms = 1, .lightings = 1, .entries = 1 };
    uint32_t particles = 0;
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ParticleSystem, vertex_count), 2u * sizeof(uint16_t));

    if (!cloud->alive)
        return n;
    for (uint32_t i = 0; i < cloud->group_count; i++)
        if (groups[i].first[0] >= 0 && groups[i].count > 0)
            particles += (uint32_t)groups[i].count;
    n = add_write_range(out, max, n, system->vertices + system->vertex_count * (uint32_t)sizeof(ParticleVertex),
                        particles * 4u * (uint32_t)sizeof(ParticleVertex));
    n = material_ranges(out, max, n, GUEST(const ParticleKind, guest_arg(1))->material, &use);
    n = node_inverse_ranges(out, max, n, GUEST(const RenderItem, guest_arg(0))->node);
    return queue_ranges(out, max, n, &use);
}

/* ------------------------------------------------- the scene's pass */

typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t root;               /* +0x08  RenderNode * */
    uint8_t  unknown_0x0C[0x10];
    uint32_t sky;                /* +0x1C  a model, or 0 */
    uint32_t sun_node;           /* +0x20  CameraNode *: what hangs on it is the light shadows fall from */
    uint32_t unknown_0x24;
    uint32_t ground_light_node;  /* +0x28  CameraNode * */
    uint32_t fog;                /* +0x2C */
    uint32_t ground;             /* +0x30  a model, or 0: shows only past the edges of the map */
    ViewVec2 map_low, map_high;  /* +0x34 */
    uint32_t drawn_cells;        /* +0x44  the map of what is drawn (CellMap, lists.c) */
    uint32_t lamp_cells;         /* +0x48  the same for lamps */
} Scene;
_Static_assert(offsetof(Scene, sky) == 0x1C, "Scene layout");
_Static_assert(offsetof(Scene, ground) == 0x30, "Scene layout");
_Static_assert(offsetof(Scene, lamp_cells) == 0x48, "Scene layout");

enum { SCENE_NODE_HIDDEN = 0x20, SCENE_NODE_DRAWN = 0x40 };
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t model;              /* +0x18  SceneModel *; on a lamp's node, its light */
    uint32_t state;              /* +0x1C  SceneState *, or 0 */
    uint8_t  unknown_0x20[0x0C];
    uint32_t flags;              /* +0x2C  SCENE_NODE_..., RENDER_NODE_..., CAMERA_NODE_... */
    uint8_t  unknown_0x30[0xDC - 0x30];
    uint32_t sun;                /* +0xDC  SunLight *, or 0 */
} SceneNode;
_Static_assert(offsetof(SceneNode, flags) == offsetof(RenderNode, flags), "SceneNode layout");
_Static_assert(offsetof(SceneNode, sun) == 0xDC, "SceneNode layout");

enum { SCENE_MODEL_MOVES = 3, SCENE_MODEL_SKINNED = 7 };     /* kinds: guesses from what is read */
enum { SCENE_MODEL_FADES = 0x02, SCENE_MODEL_LIT_BY_LAMPS = 0x04 };
typedef struct {
    uint32_t vtable;             /* +0x00  LevelDraw: +0x10 draw, +0x14 draw the shadow */
    uint8_t  unknown_0x04[0x0C];
    uint32_t kind;               /* +0x10 */
    uint32_t bounds;             /* +0x14  SceneBounds * */
    uint8_t  flags;              /* +0x18  SCENE_MODEL_... */
    uint8_t  unknown_0x19[0x33];
    uint32_t shadow_volume;      /* +0x4C  of a skinned one, or 0 */
    float    shadow_distance;    /* +0x50  how far away its shadow is still whole */
    float    shadow_fade;        /* +0x54  and over how much more it goes */
} SceneModel;
_Static_assert(offsetof(SceneModel, bounds) == 0x14, "SceneModel layout");
_Static_assert(offsetof(SceneModel, shadow_volume) == 0x4C, "SceneModel layout");
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t draw, draw_shadow; } SceneModelClass;     /* +0x10 (item) */
_Static_assert(offsetof(SceneModelClass, draw_shadow) == 0x14, "SceneModelClass layout");

typedef struct { float words[15]; } SceneBox;                /* three edges with the centre, half lengths */
typedef struct {
    uint8_t  unknown_0x00[8];
    SceneBox box;                /* +0x08 */
    ParticleSphere sphere;       /* +0x44 */
    uint8_t  unknown_0x54[0x3C];
    float    size;               /* +0x90  what the distance it is drawn to grows with */
    float    distance;           /* +0x94  how far it is drawn at most */
    float    fade;               /* +0x98  over how much it goes */
} SceneBounds;
_Static_assert(offsetof(SceneBounds, sphere) == 0x44, "SceneBounds layout");
_Static_assert(offsetof(SceneBounds, size) == 0x90, "SceneBounds layout");

typedef struct {
    uint8_t    unknown_0x00[8];
    RenderVec4 colour_offset;    /* +0x08 */
    uint8_t    unknown_0x18[8];
    RenderVec4 colour_scale;     /* +0x20  w: opacity */
    uint8_t    unknown_0x30[0x14];
    ParticleSphere sphere;       /* +0x44  of a thing that moves: its own bounds */
    union {
        SceneBox box;            /* +0x54 */
        struct { uint8_t unknown_0x54[0x0C]; float shadow_length; };     /* +0x60  of a skinned one */
    };
} SceneState;
_Static_assert(offsetof(SceneState, colour_scale) == 0x20, "SceneState layout");
_Static_assert(offsetof(SceneState, box) == 0x54, "SceneState layout");
_Static_assert(offsetof(SceneState, shadow_length) == 0x60, "SceneState layout");

#define SCENE_LAMPS_LOOKED_AT 0x200
#define SCENE_LAMPS           64
#define SCENE_NODES           0x5DC
typedef struct { RenderLamp lamps[SCENE_LAMPS]; int32_t count; } SceneLamps;       /* as 0x000F8040 takes it */
_Static_assert(offsetof(SceneLamps, count) == 0x600, "SceneLamps layout");

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t  unknown_0x0000[0x18];
    ViewVec2 high, low;          /* +0x0018  the ground the view covers, from above */
    int32_t  lamp_nodes;         /* +0x0028 */
    uint8_t  unknown_0x002C[8];
    int32_t  nodes;              /* +0x0034 */
    uint8_t  unknown_0x0038[8];
    uint32_t lamp_flags;         /* +0x0040 */
    uint8_t  unknown_0x0044[8];
    RenderLamp in_view;          /* +0x004C */
    ViewVec3 centre;             /* +0x0064 */
    uint8_t  unknown_0x0070[4];
    ViewVec3 shadow_way;         /* +0x0074 */
    ParticleSphere shadow_end;   /* +0x0080 */
    RenderItem item;             /* +0x0090 */
    SceneBox box_in_view;        /* +0x0198 */
    uint8_t  unknown_0x01D4[0x10];
    ViewVec3 shadow_world;       /* +0x01E4 */
    ParticleSphere shadowed;     /* +0x01F0  the thing and its shadow */
    union { ViewMat4 lamp_to_view; SceneBox box_placed; };     /* +0x0200 */
    uint8_t  unknown_0x0240[8];
    SceneLamps lamps;            /* +0x0248 */
    uint8_t  unknown_0x084C[4];
    uint32_t lamp_node[SCENE_LAMPS_LOOKED_AT];       /* +0x0850 */
    uint32_t node[SCENE_NODES];  /* +0x1050 */
} SceneFrame;
_Static_assert(offsetof(SceneFrame, in_view) == 0x004C, "SceneFrame layout");
_Static_assert(offsetof(SceneFrame, item) == 0x0090, "SceneFrame layout");
_Static_assert(offsetof(SceneFrame, box_in_view) == 0x0198, "SceneFrame layout");
_Static_assert(offsetof(SceneFrame, shadow_world) == 0x01E4, "SceneFrame layout");
_Static_assert(offsetof(SceneFrame, lamp_to_view) == 0x0200, "SceneFrame layout");
_Static_assert(offsetof(SceneFrame, lamps) == 0x0248, "SceneFrame layout");
_Static_assert(offsetof(SceneFrame, lamp_node) == 0x0850, "SceneFrame layout");
_Static_assert(sizeof(SceneFrame) == 0x27C0, "SceneFrame layout");
#define SCENE_LOCAL(frame_va, name) ((frame_va) + (uint32_t)offsetof(SceneFrame, name))

#define GRID_RECT_SET_VA        0x000F2A40u  /* thiscall (low, high) */
#define GRID_COLLECT_VA         0x000F2C30u  /* thiscall (out, count out, most) */
#define FRUSTUM_BOX_TEST_VA     0x000DF0E0u  /* thiscall (box, sphere, matrix, flags out); al */
#define BOX_COPY_VA             0x000D6B90u  /* thiscall (box) */
#define BOX_TRANSFORM_VA        0x000D7490u  /* thiscall (out, matrix); returns out */
#define MIRROR_MATRIX_VA        0x000F2680u  /* thiscall (out, matrix) */
#define LAMPS_TOUCHING_VA       0x000F8040u  /* registers: sphere, box; (SceneLamps, the item's lamps) */
#define SPHERES_JOIN_VA         0x000D71B0u  /* thiscall (out, other) */
#define VEC3_LENGTH_VA          0x000D4E40u  /* registers: v; result on the x87 */
#define SCALAR_SQRT_VA          0x000D4160u  /* (float), on the x87 */

static uint32_t camera_view_va(void) { return shared_camera_va() + (uint32_t)offsetof(SharedCamera, view); }

/* The rectangle, from above, round the eight corners of what the camera sees. */
static void scene_view_rect(SceneFrame *f)
{
    const SharedCamera *camera = GUEST(const SharedCamera, shared_camera_va());
    ViewVec2 low = { camera->near_corners[0].x, camera->near_corners[0].y }, high = low;

    for (int i = 1; i < 2 * FRUSTUM_SIDES; i++) {
        const ViewVec3 *at = i < FRUSTUM_SIDES ? &camera->near_corners[i] : &camera->far_corners[i - FRUSTUM_SIDES];
        low.x = low.x > at->x ? at->x : low.x;
        low.y = low.y > at->y ? at->y : low.y;
        high.x = at->x > high.x ? at->x : high.x;
        high.y = at->y > high.y ? at->y : high.y;
    }
    f->low = low;
    f->high = high;
}

static void scene_cells_choose(uint32_t cells_va, uint32_t frame_va)
{
    const uint32_t rect[2] = { SCENE_LOCAL(frame_va, low), SCENE_LOCAL(frame_va, high) };
    guest_thiscall(GRID_RECT_SET_VA, cells_va, 2, rect);
}

static bool sphere_in_view(uint32_t sphere_va, uint32_t matrix_va, uint32_t out_va, uint32_t flags_va)
{
    const uint32_t arguments[4] = { sphere_va, matrix_va, out_va, flags_va };
    return (guest_thiscall(FRUSTUM_SPHERE_TEST_VA, shared_camera_va(), 4, arguments) & 0xFFu) != 0;
}

/* The lamps whose light reaches into the view, in view space: 64 at most, the last place taken
 * again and again by any more (kept). */
static void scene_lamps_find(const Scene *scene, uint32_t frame_va)
{
    const uint32_t collect[3] = { SCENE_LOCAL(frame_va, lamp_node), SCENE_LOCAL(frame_va, lamp_nodes), SCENE_LAMPS_LOOKED_AT };
    SceneFrame *f = GUEST(SceneFrame, frame_va);

    f->lamps.count = 0;
    f->lamp_nodes = 0;
    guest_thiscall(GRID_COLLECT_VA, scene->lamp_cells, 3, collect);
    for (int32_t i = 0; i < f->lamp_nodes; i++) {
        const uint32_t node_va = f->lamp_node[i], view = camera_view_va();
        SceneNode *node = GUEST(SceneNode, node_va);
        node->flags &= ~(uint32_t)CAMERA_NODE_VISITED;
        if (node->flags & SCENE_NODE_HIDDEN)
            continue;
        guest_call(MAT4_MULTIPLY_VA, SCENE_LOCAL(frame_va, lamp_to_view), node_va + (uint32_t)offsetof(RenderNode, world), 1, &view);
        if (!sphere_in_view(GUEST(const SceneModel, node->model)->bounds + (uint32_t)offsetof(SceneBounds, sphere),
                            SCENE_LOCAL(frame_va, lamp_to_view), SCENE_LOCAL(frame_va, in_view), SCENE_LOCAL(frame_va, lamp_flags)))
            continue;
        f->in_view.node = node_va;
        f->in_view.light = node->model;
        f->lamps.lamps[f->lamps.count < SCENE_LAMPS ? f->lamps.count++ : SCENE_LAMPS - 1] = f->in_view;
    }
}

static void item_draw(uint32_t model_va, uint32_t frame_va)
{
    const uint32_t item = SCENE_LOCAL(frame_va, item);
    guest_thiscall(GUEST(const SceneModelClass, GUEST_U32(model_va))->draw, model_va, 1, &item);
}

static void scene_sky_draw(const Scene *scene, uint32_t frame_va)
{
    RenderItem *item = &GUEST(SceneFrame, frame_va)->item;
    item->model_state = 0;
    item->materials = 0;
    item->node = 0;
    item->lamp_count = 0;
    item->colour_scale = 0;
    item->colour_offset = 0;
    item->opacity = *GUEST(const float, GAME_FLOAT_1_VA);
    item->fog = scene->fog;
    item->sun = 0;
    if (scene->sky)
        item_draw(scene->sky, frame_va);
}

/* A thing that moves keeps bounds of its own: its model, which others share, is given them for
 * now. False when it has none. */
static bool moving_bounds_set(const SceneNode *node, uint32_t bounds_va)
{
    const uint32_t box = node->state + (uint32_t)offsetof(SceneState, box);
    if (!node->state)
        return false;
    guest_thiscall(BOX_COPY_VA, bounds_va + (uint32_t)offsetof(SceneBounds, box), 1, &box);
    GUEST(SceneBounds, bounds_va)->sphere = GUEST(const SceneState, node->state)->sphere;
    return true;
}

/* How solid a thing is at its distance d from the eye: 1 up to `whole`, then less:
 *   whole = min(size x camera scale + bias, distance x lens scale + bias + fade)
 *   opacity = 1 - (d - whole) / fade
 * One that cannot fade is there while that is 1 or more. False: too far away. */
static bool scene_opacity(const SceneModel *model, const CameraLens *lens, uint32_t frame_va, float *opacity)
{
    const SharedCamera *camera = GUEST(const SharedCamera, shared_camera_va());
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    const SceneBounds *bounds;
    float distance, whole, most, left;

    guest_thiscall(VEC3_LENGTH_VA, SCENE_LOCAL(frame_va, item.object_to_view.m[3]), 0, NULL);
    distance = (float)guest_pop_st0();
    bounds = GUEST(const SceneBounds, model->bounds);
    whole = bounds->size * camera->size_scale + camera->size_bias;
    most = (lens->size_scale * bounds->distance + lens->size_bias) + bounds->fade;
    if (whole > most)
        whole = most;
    left = one - (distance - whole) / bounds->fade;
    *opacity = left > one ? one : left;
    return model->flags & SCENE_MODEL_FADES ? !(0.0f >= left) : !(one > left);
}

/* What the item says of the thing itself. */
static void item_describe(const Scene *scene, uint32_t node_va, float opacity, uint32_t frame_va)
{
    const SceneNode *node = GUEST(const SceneNode, node_va);
    const uint32_t state_va = node->state;
    const uint32_t mirror[2] = { SCENE_LOCAL(frame_va, item.second_to_view), SCENE_LOCAL(frame_va, item) };
    RenderItem *item = &GUEST(SceneFrame, frame_va)->item;

    item->opacity = opacity;
    item->node = node_va;
    item->model_state = state_va;
    item->sun = node->sun;
    item->fog = scene->fog;
    item->colour_scale = 0;
    item->colour_offset = 0;
    if (!state_va)
        return;
    item->opacity = GUEST(const SceneState, state_va)->colour_scale.w * opacity;
    item->colour_scale = state_va + (uint32_t)offsetof(SceneState, colour_scale);
    item->colour_offset = state_va + (uint32_t)offsetof(SceneState, colour_offset);
    if (node->flags & RENDER_NODE_SECOND_COPY)
        guest_thiscall(MIRROR_MATRIX_VA, state_va, 2, mirror);
}

/* Its bounding sphere in view space (the radius times the length of the matrix's first row),
 * and the lamps that touch its box. */
static void item_light_find(const SceneModel *model, uint32_t box_va, uint32_t sphere_va, uint32_t frame_va)
{
    const uint32_t item_va = SCENE_LOCAL(frame_va, item);
    const uint32_t place[2] = { SCENE_LOCAL(frame_va, box_placed), item_va };
    const uint32_t lamps[2] = { SCENE_LOCAL(frame_va, lamps), SCENE_LOCAL(frame_va, item.lamps) };
    const uint32_t placed = guest_thiscall(BOX_TRANSFORM_VA, box_va, 2, place);
    SceneFrame *f = GUEST(SceneFrame, frame_va);
    const float *row = f->item.object_to_view.m[0];
    uint32_t length_sq;
    float radius;

    guest_thiscall(BOX_COPY_VA, SCENE_LOCAL(frame_va, box_in_view), 1, &placed);
    length_sq = draw_float_bits((row[2] * row[2] + row[1] * row[1]) + row[0] * row[0]);
    guest_thiscall(SCALAR_SQRT_VA, 0, 1, &length_sq);
    radius = (float)x87_mul(guest_pop_st0(), GUEST(const ParticleSphere, sphere_va)->radius);
    guest_call(VEC3_TRANSFORM_POINT_VA, SCENE_LOCAL(frame_va, centre), sphere_va, 1, &item_va);
    f->item.centre = f->centre;
    f->item.radius = radius;
    f->item.lamp_count = 0;
    if (model->flags & SCENE_MODEL_LIT_BY_LAMPS)
        guest_call(LAMPS_TOUCHING_VA, SCENE_LOCAL(frame_va, item.centre), SCENE_LOCAL(frame_va, box_in_view), 2, lamps);
}

/* Is the shadow of a skinned thing near enough, and it or the shadow in view? The shadow is taken
 * as one more sphere, half its length from the thing's middle away from the sun; the two are
 * joined. `opacity` says how much of it there is at that depth. */
static bool shadow_wanted(uint32_t node_va, const SceneModel *model, const CameraLens *lens, uint32_t frame_va, float *opacity)
{
    const SceneNode *node = GUEST(const SceneNode, node_va);
    const float whole = model->shadow_distance * lens->size_scale, one = *GUEST(const float, GAME_FLOAT_1_VA);
    const uint32_t inverse = node_va + (uint32_t)offsetof(RenderNode, inverse_world);
    const uint32_t join[2] = { SCENE_LOCAL(frame_va, shadowed), SCENE_LOCAL(frame_va, shadow_end) };
    SceneFrame *f = GUEST(SceneFrame, frame_va);
    const float depth = f->item.object_to_view.m[3][2];
    uint32_t back;
    float half, left;

    if (depth > whole + model->shadow_fade)
        return false;
    half = GUEST(const SceneState, node->state)->shadow_length * *GUEST(const float, GAME_FLOAT_HALF_VA);
    back = draw_float_bits(0.0f - half);
    guest_call(VEC3_SCALE_VA, SCENE_LOCAL(frame_va, shadow_world),
               GUEST(const SharedCamera, shared_camera_va())->sun + (uint32_t)offsetof(SunLight, direction), 1, &back);
    node_inverse_refresh(node_va);
    guest_call(VEC3_TRANSFORM_DIRECTION_VA, SCENE_LOCAL(frame_va, shadow_way), SCENE_LOCAL(frame_va, shadow_world), 1, &inverse);
    f->shadow_end = (ParticleSphere){ f->shadow_way.x, f->shadow_way.y, f->shadow_way.z, half };
    guest_thiscall(SPHERES_JOIN_VA, model->bounds + (uint32_t)offsetof(SceneBounds, sphere), 2, join);
    if (!sphere_in_view(SCENE_LOCAL(frame_va, shadowed), SCENE_LOCAL(frame_va, item), SCENE_LOCAL(frame_va, in_view),
                        SCENE_LOCAL(frame_va, item.unknown_0x80)))
        return false;
    left = one - (depth - whole) / model->shadow_fade;
    *opacity = left > one ? one : left;
    return true;
}

static void scene_shadow_draw(uint32_t node_va, const CameraLens *lens, uint32_t frame_va)
{
    const SceneNode *node = GUEST(const SceneNode, node_va);
    const SceneModel *model = GUEST(const SceneModel, node->model);
    const uint32_t item_va = SCENE_LOCAL(frame_va, item);
    RenderItem *item = GUEST(RenderItem, item_va);
    float opacity;

    if (!(node->flags & RENDER_NODE_CASTS_SHADOW) || model->kind != SCENE_MODEL_SKINNED || !model->shadow_volume)
        return;
    if (!shadow_wanted(node_va, model, lens, frame_va, &opacity))
        return;
    item->opacity = opacity;
    item->node = node_va;
    item->model_state = node->state;
    guest_thiscall(GUEST(const SceneModelClass, GUEST(const SceneModel, node->model)->vtable)->draw_shadow, node->model, 1, &item_va);
}

/* One node: itself when its bounds are in view and it is near enough, then its shadow, which can
 * show when the thing itself does not. A thing in view but too far off has no shadow either. */
static void scene_node_draw(const Scene *scene, uint32_t node_va, const CameraLens *lens, uint32_t frame_va)
{
    SceneNode *node = GUEST(SceneNode, node_va);
    const uint32_t model_va = node->model, view = camera_view_va(), item_va = SCENE_LOCAL(frame_va, item);
    const SceneModel *model = GUEST(const SceneModel, model_va);
    uint32_t test[4];
    float opacity;

    node->flags &= ~(uint32_t)CAMERA_NODE_VISITED;
    if (node->flags & SCENE_NODE_HIDDEN)
        return;
    test[0] = model->bounds + (uint32_t)offsetof(SceneBounds, box);
    test[1] = model->bounds + (uint32_t)offsetof(SceneBounds, sphere);
    test[2] = item_va;
    test[3] = SCENE_LOCAL(frame_va, item.unknown_0x80);
    if (model->kind == SCENE_MODEL_MOVES && !moving_bounds_set(node, model->bounds))
        return;
    node->flags &= ~(uint32_t)SCENE_NODE_DRAWN;
    guest_call(MAT4_MULTIPLY_VA, item_va, node_va + (uint32_t)offsetof(RenderNode, world), 1, &view);
    if (guest_thiscall(FRUSTUM_BOX_TEST_VA, shared_camera_va(), 4, test) & 0xFFu) {
        if (!scene_opacity(model, lens, frame_va, &opacity))
            return;
        node->flags |= SCENE_NODE_DRAWN;
        item_describe(scene, node_va, opacity, frame_va);
        item_light_find(model, test[0], test[1], frame_va);
        item_draw(model_va, frame_va);
    }
    scene_shadow_draw(node_va, lens, frame_va);
}

/* The ground round the map, unless the view stays inside the map. Its item keeps the matrix, the
 * lamps and the colours of the last node looked at (kept). */
static void scene_ground_draw(const Scene *scene, uint32_t frame_va)
{
    SceneFrame *f = GUEST(SceneFrame, frame_va);
    if (f->low.x > scene->map_low.x && f->low.y > scene->map_low.y
        && scene->map_high.x > f->high.x && scene->map_high.y > f->high.y)
        return;
    f->item.node = scene->root;
    f->item.fog = scene->fog;
    f->item.sun = GUEST(const CameraNode, scene->ground_light_node)->lens;
    f->item.model_state = 0;
    if (scene->ground)
        item_draw(scene->ground, frame_va);
}

/* 0x000F6420: draw the scene into the queue: the sky, then every node standing in the cells the
 * camera can see, then the ground beyond the map. One RenderItem is filled in again for each.
 *
 * All of it is for one view, the shared camera's: which cells, lamps and nodes are looked at,
 * how solid and how detailed each is, and object_to_view, from which every matrix in the queue
 * is made. To draw for two eyes from one pass, the frustum here has to hold both eyes' views,
 * and only the matrices have to be made twice. */
static void scene_draw(uint32_t scene_va, uint32_t frame_va)
{
    const Scene *scene = GUEST(const Scene, scene_va);
    const uint32_t collect[3] = { SCENE_LOCAL(frame_va, node), SCENE_LOCAL(frame_va, nodes), SCENE_NODES };
    SceneFrame *f = GUEST(SceneFrame, frame_va);
    const CameraLens *lens;

    GUEST(SharedCamera, shared_camera_va())->sun = GUEST(const CameraNode, scene->sun_node)->lens;
    scene_view_rect(f);
    scene_cells_choose(scene->drawn_cells, frame_va);
    scene_cells_choose(scene->lamp_cells, frame_va);
    scene_lamps_find(scene, frame_va);
    scene_sky_draw(scene, frame_va);
    f->nodes = 0;
    guest_thiscall(GRID_COLLECT_VA, scene->drawn_cells, 3, collect);
    lens = GUEST(const CameraLens, GUEST(const CameraNode, camera_node_va())->lens);
    for (int32_t i = 0; i < f->nodes; i++)
        scene_node_draw(scene, f->node[i], lens, frame_va);
    scene_ground_draw(scene, frame_va);
}

#define DRAW_STACK_TAKE_VA 0x00139D50u       /* eax = bytes: the C runtime moves the stack down by them */

/* room below `top`, taken as the original takes it; the stack then ends there */
static void draw_stack_take(uint32_t top, uint32_t bytes)
{
    g_esp = top;
    g_eax = bytes;
    guest_thiscall(DRAW_STACK_TAKE_VA, 0, 0, NULL);
    g_esp = top - bytes;
}

/* thiscall, no arguments; the original aligns its frame to 16, takes all but the three saved registers of it from the C
 * runtime at once, and keeps no result. It calls every drawable's own method: draw_writes_decline. */
void draw_glue_scene_draw(void)
{
    enum { SAVED = 12 };
    const uint32_t entry = g_esp, scene = g_ecx, top = (entry - 4u) & ~15u, frame = top - (uint32_t)sizeof(SceneFrame);
    draw_stack_take(top, (uint32_t)sizeof(SceneFrame) - SAVED);
    g_esp = frame;
    scene_draw(scene, frame);
    g_esp = entry;
    guest_return(0);
}

/* ------------------------------------------------- the picture */

#define SCENE_DRAW_VA            0x000F6420u /* thiscall () */
typedef struct { uint32_t begin, finish; } PictureCameraClass;       /* +0x00, both () */
typedef struct { uint32_t stage; } PictureHooksClass;                /* +0x00  (PICTURE_...) */
enum { PICTURE_BEFORE_SCENE = 0, PICTURE_AFTER_SCENE = 1, PICTURE_LAST = 2 };

static void picture_hook_call(const SharedCamera *camera, uint32_t stage)
{
    if (camera->draw_hooks)
        guest_thiscall(GUEST(const PictureHooksClass, GUEST_U32(camera->draw_hooks))->stage, camera->draw_hooks, 1, &stage);
}

/* 0x000E9650: draw one picture of the world: start it (0x000E0A40: the camera's matrices), the
 * scene, what the game hangs before and after it, and finish it (0x000E0C00). Without a scene the
 * first hook and the last still run. A second eye goes between the start and the end: the
 * matrices are made in the first call and the buffers turned over in the last. */
static void picture_draw(uint32_t camera_va)
{
    SharedCamera *camera = GUEST(SharedCamera, camera_va);
    guest_thiscall(GUEST(const PictureCameraClass, camera->vtable)->begin, camera_va, 0, NULL);
    picture_hook_call(camera, PICTURE_BEFORE_SCENE);
    if (camera->scene) {
        guest_thiscall(SCENE_DRAW_VA, camera->scene, 0, NULL);
        picture_hook_call(camera, PICTURE_AFTER_SCENE);
    }
    picture_hook_call(camera, PICTURE_LAST);
    guest_thiscall(GUEST(const PictureCameraClass, camera->vtable)->finish, camera_va, 0, NULL);
    camera->frames_drawn++;
}

/* thiscall, no arguments; plain ret; its one caller (0x00104960) uses no result. It draws:
 * draw_writes_decline. */
void draw_glue_picture_draw(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    picture_draw(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* ------------------------------------------------- skinned meshes into the depth buffer */

/* 0x000EE790: queue a skinned mesh into the depth buffer only, before it is drawn half
 * transparent: to skin_draw what mesh_draw_depth is to mesh_draw. */
static void skin_draw_depth(const SkinMesh *skin, const RenderItem *item, uint32_t *flags, uint32_t pass, uint32_t *part_slot)
{
    uint32_t weights_va;

    render_queue()->keep_write_off = 1;
    render_queue()->write_off = 1;
    item_state_set(item);
    weights_va = render_queue()->placements + (render_queue()->placement_count - 1u) * (uint32_t)sizeof(RenderPlacement)
        + (uint32_t)offsetof(RenderPlacement, morph_weights);
    *flags |= RENDER_FLAG_1;                 /* the original keeps it in its own second argument */
    if (skin->part_count > 0)
        *part_slot = 0;                      /* and how far the part is into the list in its first (kept) */
    for (int32_t p = 0; p < skin->part_count; p++) {
        const SkinPart *part = &GUEST(const SkinPart, skin->parts)[p];
        uint32_t variant;
        buffers_set(part->vertices, part->vertex_stride, part->indices);
        variant = skin_morphs_set(part, GUEST(const SkinState, item->model_state), weights_va);
        for (int32_t s = 0; s < part->strip_count; s++) {
            const uint32_t strip_va = part->strips + (uint32_t)s * (uint32_t)sizeof(SkinStrip);
            const SkinStrip *strip = GUEST(const SkinStrip, strip_va);
            const uint32_t material = GUEST(const uint32_t, GUEST(const SkinState, item->model_state)->materials)[strip->material];
            const EntrySpan span = { strip->first_vertex, strip->vertex_count, strip->first_index, (uint16_t)(strip->index_count - 2) };
            if (material_hidden(material))
                continue;
            skin_bones_queue(strip_va, GUEST(const SkinnedPose, item->model_state));
            material_register(material, RENDER_LAYER_SOLID);
            entry_add(GUEST(const uint32_t, SHADERS_SKIN_VA)[variant], *flags, span, pass);
        }
        *part_slot += (uint32_t)sizeof(SkinPart);
        render_queue()->morph_vertices[0] = 0;
    }
    render_queue()->entry_commands = 0;
    render_queue()->keep_write_off = 0;
}

/* thiscall (item, flags, pass); ret 12; its one caller (0x000EEBC0) uses no result */
void draw_glue_skin_draw_depth(void)
{
    const uint32_t entry = g_esp, item = guest_arg(0), pass = guest_arg(2);
    g_esp = entry - 0x3Cu;
    skin_draw_depth(GUEST(const SkinMesh, g_ecx), GUEST(const RenderItem, item), GUEST(uint32_t, entry + 8u), pass,
                    GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    guest_return(12);
}

/* What skin_draw writes for the same item and mesh, and the first argument. */
int draw_writes_skin_draw_depth(GuestRange *out, int max)
{
    return add_write_range(out, max, draw_writes_skin_draw(out, max), g_esp + 4u, sizeof(uint32_t));
}

/* the base part of a SkinMesh, as of a Mesh; the bits are the skinned meshes' own */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint16_t flags;              /* +0x18  SKIN_MESH_... */
    uint8_t  unknown_0x1A[6];
    uint32_t resource;           /* +0x20  what holds its data */
} SkinMeshBase;
_Static_assert(offsetof(SkinMeshBase, flags) == 0x18, "SkinMeshBase layout");
_Static_assert(offsetof(SkinMeshBase, resource) == 0x20, "SkinMeshBase layout");
#define SKIN_DRAW_VA            0x000EE2F0u  /* thiscall (item, lit, flags, pass) */
#define SKIN_DRAW_DEPTH_VA      0x000EE790u  /* thiscall (item, flags, pass) */
enum { SKIN_MESH_FADES = 0x20, SKIN_MESH_REFLECTS = 0x40 };

/* The matrices its reflections are worked out with; as mesh_reflection, but the matrix to view
 * space goes in at the size it has. `slot` holds the camera's node meanwhile (kept). */
static void skin_reflection(uint32_t item_va, uint32_t *slot)
{
    const uint32_t reflection = reflection_add();
    uint32_t inverse_world;

    guest_call(MAT4_TRANSPOSE_VA, reflection, item_va, 0, NULL);
    *slot = camera_node_va();
    node_inverse_refresh(*slot);
    inverse_world = *slot + (uint32_t)offsetof(RenderNode, inverse_world);
    guest_call(MAT4_MULTIPLY_TURNED_VA, reflection + (uint32_t)offsetof(RenderReflection, to_camera_node),
               GUEST(const RenderItem, item_va)->node + (uint32_t)offsetof(RenderNode, world), 1, &inverse_world);
    guest_call(MAT4_TRANSPOSE_VA, reflection + (uint32_t)offsetof(RenderReflection, camera_node_world),
               camera_node_va() + (uint32_t)offsetof(RenderNode, world), 0, NULL);
}

static void skin_queue(uint32_t skin_va, uint32_t item_va, uint32_t lit, uint32_t flags, uint32_t pass)
{
    const uint32_t arguments[4] = { item_va, lit, flags, pass };
    guest_thiscall(SKIN_DRAW_VA, skin_va, 4, arguments);
}

/* A half transparent one's depth, in a pass of its own; returns the number of the pass after it. */
static uint32_t skin_queue_depth(uint32_t skin_va, uint32_t item_va)
{
    const uint32_t depth[3] = { item_va, 0, ++render_queue()->pass_serial };
    guest_thiscall(SKIN_DRAW_DEPTH_VA, skin_va, 3, depth);
    return ++render_queue()->pass_serial;
}

/* The copy of it that a node with a second copy wants, before everything else of the view. */
static void skin_queue_second(uint32_t skin_va, uint32_t item_va, uint32_t lit)
{
    RenderQueue *queue = render_queue();
    uint8_t *stack = GUEST(uint8_t, render_queue_va() + (uint32_t)offsetof(RenderQueue, group_stack));

    stack[queue->group_depth] = queue->group;
    queue->group = 0;
    queue->group_depth++;
    transform_project(transform_add(queue), item_va + (uint32_t)offsetof(RenderItem, second_to_view));
    skin_queue(skin_va, item_va, lit, RENDER_OTHER_WINDING, RENDER_NO_PASS);
    queue->group_depth--;
    queue->group = stack[queue->group_depth];
}

/* 0x000EEBC0 (slot +0x10 of the skinned meshes' vtable 0x00234220): draw a skinned mesh; what
 * mesh_item_draw is for a rigid one: a placement, its matrix, the matrices for reflections, fog,
 * colours and lights, then its strips, after their depth when it is half transparent, and again
 * for a second copy. */
static void skin_item_draw(uint32_t skin_va, uint32_t item_va, uint32_t *slot)
{
    const SkinMeshBase *skin = GUEST(const SkinMeshBase, skin_va);
    const RenderItem *item = GUEST(const RenderItem, item_va);
    const uint32_t placement_va = placement_add();
    const uint32_t fog_colour_va = placement_va + (uint32_t)offsetof(RenderPlacement, fog_colour);
    RenderPlacement *placement = GUEST(RenderPlacement, placement_va);
    uint32_t pass = RENDER_NO_PASS;

    transform_project(transform_add(render_queue()), item_va);
    if (skin->flags & SKIN_MESH_REFLECTS)
        skin_reflection(item_va, slot);
    guest_call(ITEM_FOG_VA, item_va, placement_va, 1, &fog_colour_va);
    placement->colour_scale = item->colour_scale;
    placement->colour_offset = item->colour_offset;
    /* only the low byte of the slot is set: whether it is lit (kept) */
    *slot = (*slot & ~0xFFu) | (guest_thiscall(ITEM_LIGHT_VA, GUEST_U32(CAMERA_GLOBAL_COPY_VA), 1, &item_va) & 0xFFu);
    guest_thiscall(RESOURCE_TOUCH_VA, skin->resource, 0, NULL);

    if (*GUEST(const float, GAME_FLOAT_1_VA) > item->opacity || (skin->flags & SKIN_MESH_FADES))
        pass = skin_queue_depth(skin_va, item_va);
    skin_queue(skin_va, item_va, *slot, 0, pass);
    if (GUEST(const RenderNode, item->node)->flags & RENDER_NODE_SECOND_COPY)
        skin_queue_second(skin_va, item_va, *slot);
}

/* thiscall (item); ret 4; four saved registers; a drawable's draw has no result. The argument's own
 * slot is the original's local. */
void draw_glue_skin_item_draw(void)
{
    const uint32_t entry = g_esp, item = guest_arg(0);
    g_esp = entry - 0x10u;
    skin_item_draw(g_ecx, item, GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* The slot, what one skin_draw adds three times over (depth, itself, the second copy), the rest as for
 * a rigid mesh. */
int draw_writes_skin_item_draw(GuestRange *out, int max)
{
    const uint32_t item_va = guest_arg(0);
    const RenderItem *item = GUEST(const RenderItem, item_va);
    const SkinMesh *skin = GUEST(const SkinMesh, g_ecx);
    const uint32_t materials = GUEST(const SkinState, item->model_state)->materials;
    QueueUse use = { .placements = 1, .transforms = 2, .lightings = 1, .reflections = 1 };
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));

    for (int32_t p = 0; p < skin->part_count && n >= 0; p++) {
        const SkinPart *part = &GUEST(const SkinPart, skin->parts)[p];
        for (int32_t s = 0; s < part->strip_count && n >= 0; s++) {
            const SkinStrip *strip = &GUEST(const SkinStrip, part->strips)[s];
            const uint32_t material = GUEST(const uint32_t, materials)[strip->material];
            if (material_hidden(material))
                continue;
            use.entries += 3;
            if (strip->bone_count != 0)
                use.commands += 3u * ((strip->bone_count > 0 ? 4u * (uint32_t)strip->bone_count : 0u) + 1u);
            n = material_ranges(out, max, n, material, &use);
        }
    }
    n = queue_ranges(out, max, n, &use);
    n = node_inverse_ranges(out, max, n, item->node);
    if (GUEST(const SkinMeshBase, g_ecx)->flags & SKIN_MESH_REFLECTS)
        n = node_inverse_ranges(out, max, n, camera_node_va());
    return resources_touch_ranges(out, max, n, GUEST(const SkinMeshBase, g_ecx)->resource);
}

/* ------------------------------------------------- the effects' loose quads, a whole effect at a time */

/* The buffer at 0x00270904 holds one effect's quads, corners in the world; when they are all in it
 * is drawn (0x000B0F90) through the shared camera's 0x000E9250: this moment's view x projection. */
#define LOOSE_QUADS_START_VA     0x000B0DC0u /* registers: how many corners will come (unused) */
#define LOOSE_QUADS_OPACITY_VA   0x000B0DB0u /* (float) */
#define LOOSE_QUADS_DRAW_VA      0x000B0F90u /* registers: material */
#define STALK_DRAW_FOOT_VA       0x000AD420u /* these three: thiscall () */
#define STALK_DRAW_STEM_VA       0x000ADB70u
#define STALK_DRAW_STREAK_VA     0x000AD520u
#define STALKS_MATERIAL_VA       0x00267EA8u
#define INSECT_DRAW_VA           0x000AB6E0u /* thiscall (stroke) */
#define INSECTS_MATERIAL_VA      0x00265CC8u
#define VEC3_DOT_VA              0x000D4DD0u /* registers: a, b; on the x87 */
#define SORT_PUT_VA              0x000AC230u /* thiscall (place, value *, key) */
#define SORT_TAKE_VA             0x000AC190u /* thiscall () */
#define GAME_ALLOCATE_VA         0x0006B6F0u /* (bytes) */
#define GAME_FREE_VA             0x0006B710u /* (block) */

#define STALKS_AT_MOST 24
typedef struct {
    uint8_t  unknown_0x00[0x28];
    uint32_t opacity;            /* +0x28  a float */
    uint8_t  unknown_0x2C[4];
    uint32_t stalks[STALKS_AT_MOST];         /* +0x30  Streak *[] */
    int32_t  stalk_count;        /* +0x90 */
} StalkField;
_Static_assert(offsetof(StalkField, stalks) == 0x30, "StalkField layout");
_Static_assert(offsetof(StalkField, stalk_count) == 0x90, "StalkField layout");

/* a queue that gives the largest key first (Heap in containers.c); its entry 0 stops the search */
typedef struct { float key; uint32_t value; } SortEntry;
typedef struct {
    int32_t  count, capacity;    /* +0x00 */
    uint32_t entries;            /* +0x08  SortEntry[] */
    uint8_t  owned;              /* +0x0C */
    uint8_t  unknown_0x0D[3];
} SortQueue;
#define SORT_KEY_ABOVE_ALL 100000.0f

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t   unknown_0x00[0x10];
    int32_t   number;            /* +0x10 */
    SortQueue queue;             /* +0x14 */
    float     depth;             /* +0x24 */
    ViewVec3  forward;           /* +0x28 */
    uint32_t  order[STALKS_AT_MOST];         /* +0x34 */
} StalksFrame;
_Static_assert(offsetof(StalksFrame, queue) == 0x14, "StalksFrame layout");
_Static_assert(offsetof(StalksFrame, order) == 0x34, "StalksFrame layout");
_Static_assert(sizeof(StalksFrame) == 0x94, "StalksFrame layout");

/* Put the stalks in order of depth, farthest first. The drawing does not use it (kept, for what
 * it does to the heap). */
static void stalks_sort(const StalkField *field, uint32_t frame_va)
{
    const uint32_t queue_va = frame_va + (uint32_t)offsetof(StalksFrame, queue), forward_va = frame_va + (uint32_t)offsetof(StalksFrame, forward);
    StalksFrame *f = GUEST(StalksFrame, frame_va);
    SortQueue *queue = &f->queue;
    uint32_t *order = f->order;

    for (f->number = 0; f->number < field->stalk_count; f->number++) {
        const uint32_t start_va = field->stalks[f->number] + (uint32_t)offsetof(Streak, start);
        guest_call(VEC3_DOT_VA, start_va, forward_va, 0, NULL);
        f->depth = (float)guest_pop_st0();
        queue->count++;
        const uint32_t put[3] = { (uint32_t)queue->count, frame_va + (uint32_t)offsetof(StalksFrame, number),
                                  draw_float_bits(f->depth) };
        guest_thiscall(SORT_PUT_VA, queue_va, 3, put);
    }
    while (queue->count != 0) {
        *order++ = GUEST(const SortEntry, queue->entries)[1].value;
        guest_thiscall(SORT_TAKE_VA, queue_va, 0, NULL);
    }
}

static void stalks_draw_each(const StalkField *field, uint32_t draw_va)
{
    for (int32_t i = 0; i < field->stalk_count; i++)
        guest_thiscall(draw_va, field->stalks[i], 0, NULL);
}

/* 0x000ADD60 (slot +0x10 of the vtable 0x00230490): draw a field of stalks: all the feet, then
 * all the stems, then all the streaks. */
static void stalks_draw(uint32_t field_va, uint32_t frame_va)
{
    const StalkField *field = GUEST(const StalkField, field_va);
    const uint32_t bytes = (STALKS_AT_MOST + 1) * (uint32_t)sizeof(SortEntry);
    StalksFrame *f = GUEST(StalksFrame, frame_va);
    uint32_t entries;

    if (field->stalk_count == 0)
        return;
    f->forward = GUEST(const EffectsView, GUEST_U32(EFFECTS_VIEW_GLOBAL_VA))->forward;
    entries = guest_thiscall(GAME_ALLOCATE_VA, 0, 1, &bytes);              /* not tested (kept) */
    GUEST(SortEntry, entries)->key = SORT_KEY_ABOVE_ALL;
    f->queue.count = 0;
    f->queue.capacity = STALKS_AT_MOST;
    f->queue.entries = entries;
    f->queue.owned = 1;
    stalks_sort(field, frame_va);
    guest_thiscall(LOOSE_QUADS_START_VA, (uint32_t)field->stalk_count * 3u * 4u, 0, NULL);
    guest_thiscall(LOOSE_QUADS_OPACITY_VA, field->opacity, 1, &field->opacity);
    stalks_draw_each(field, STALK_DRAW_FOOT_VA);
    stalks_draw_each(field, STALK_DRAW_STEM_VA);
    stalks_draw_each(field, STALK_DRAW_STREAK_VA);
    guest_thiscall(LOOSE_QUADS_DRAW_VA, GUEST_U32(STALKS_MATERIAL_VA), 0, NULL);
    if (f->queue.owned)
        guest_thiscall(GAME_FREE_VA, 0, 1, &entries);
}

#define SWARM_INSECTS 3
typedef struct {
    uint8_t  unknown_0x00[0x28];
    uint32_t opacity;            /* +0x28  a float */
    uint8_t  unknown_0x2C[4];
    uint32_t insects[SWARM_INSECTS];         /* +0x30  DrawnInsect *[] */
    int32_t  insect_count;       /* +0x3C */
    uint32_t wing_angle;         /* +0x40  a float */
} InsectSwarm;
_Static_assert(offsetof(InsectSwarm, insect_count) == 0x3C, "InsectSwarm layout");

/* 0x000AB9C0 (slot +0x10 of the vtable 0x002303CC): draw a swarm of insects, all beating their
 * wings together: stroke = (sin a, 0, cos a). */
static void swarm_draw(const InsectSwarm *swarm, uint32_t stroke_va)
{
    ViewVec3 *stroke = GUEST(ViewVec3, stroke_va);
    if (swarm->insect_count == 0)
        return;
    guest_thiscall(SCALAR_SIN_VA, 0, 1, &swarm->wing_angle);
    stroke->x = (float)guest_pop_st0();
    stroke->y = 0.0f;
    guest_thiscall(SCALAR_COS_VA, swarm->wing_angle, 1, &swarm->wing_angle);
    stroke->z = (float)guest_pop_st0();
    guest_thiscall(LOOSE_QUADS_START_VA, (uint32_t)swarm->insect_count * 2u * 4u, 0, NULL);
    guest_thiscall(LOOSE_QUADS_OPACITY_VA, 0, 1, &swarm->opacity);
    for (int32_t i = 0; i < swarm->insect_count; i++)
        guest_thiscall(INSECT_DRAW_VA, swarm->insects[i], 1, &stroke_va);
    guest_thiscall(LOOSE_QUADS_DRAW_VA, GUEST_U32(INSECTS_MATERIAL_VA), 0, NULL);
}

/* both: thiscall, no arguments; plain ret; no result (whatever the last call leaves). They draw:
 * draw_writes_decline. */
void draw_glue_stalks_draw(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(StalksFrame);
    g_esp = frame;
    stalks_draw(g_ecx, frame);
    g_esp = entry;
    guest_return(0);
}

void draw_glue_swarm_draw(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    swarm_draw(GUEST(const InsectSwarm, g_ecx), entry - (uint32_t)sizeof(ViewVec3));
    g_esp = entry;
    guest_return(0);
}

/* ------------------------------------------------- a model made of others, before it is drawn */

/* what the callers of slot +0x28 hand it */
typedef struct {
    uint32_t item;               /* +0x00  RenderItem *; taken away here */
    uint32_t state;              /* +0x04  the item's model_state */
} PrepareRequest;
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t prepare; } PreparedClass;     /* +0x28  (request, picture); al */
_Static_assert(offsetof(PreparedClass, prepare) == 0x28, "PreparedClass layout");

typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t parts;              /* +0x1C  BonePart[] */
    int32_t  part_count;         /* +0x20 */
    uint32_t prepared;           /* +0x24  the number of the last picture asked for; the top bit: the answer */
} PreparedPartsModel;
_Static_assert(offsetof(PreparedPartsModel, prepared) == 0x24, "PreparedPartsModel layout");
#define PREPARED_READY 0x80000000u

/* 0x000F72A0 (slot +0x28 of the vtable 0x00234CBC): is every part ready to be drawn in this
 * picture? Asked once a picture, the first part that is not ends it; after that the answer is the
 * one kept. */
static bool bone_parts_prepare(uint32_t model_va, uint32_t request_va, uint32_t picture)
{
    const uint32_t arguments[2] = { request_va, picture };
    PreparedPartsModel *model = GUEST(PreparedPartsModel, model_va);
    PrepareRequest *request = GUEST(PrepareRequest, request_va);
    const RenderItem *item = GUEST(const RenderItem, request->item);

    request->item = 0;
    request->state = item->model_state;
    if ((model->prepared & ~PREPARED_READY) == picture)
        return (model->prepared & PREPARED_READY) != 0;
    model->prepared = (model->prepared & PREPARED_READY) | (picture & ~PREPARED_READY);
    for (int32_t i = 0; i < model->part_count; i++) {
        const uint32_t part = GUEST(const BonePart, model->parts)[i].model;
        if (!(guest_thiscall(GUEST(const PreparedClass, GUEST_U32(part))->prepare, part, 2, arguments) & 0xFFu)) {
            model->prepared &= ~PREPARED_READY;
            return false;
        }
    }
    model->prepared |= PREPARED_READY;
    return true;
}

/* thiscall (request, picture); ret 8; al, which is all 0x000F6F70 and the other callers of the
 * slot test. The parts' own methods are of any class: draw_writes_decline. */
void draw_glue_bone_parts_prepare(void)
{
    const uint32_t entry = g_esp, request = guest_arg(0), picture = guest_arg(1);
    bool ready;
    g_esp = entry - 16u;
    ready = bone_parts_prepare(g_ecx, request, picture);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (ready ? 1u : 0u);
    guest_return(8);
}

/* ------------------------------------------------- the bone matrices of a pose */

typedef struct {
    uint8_t  unknown_0x00[0x44];
    int32_t  copies;             /* +0x44  how many of the below are in turn */
    uint16_t bone_count;         /* +0x48 */
    uint8_t  unknown_0x4A[0x0A];
    uint32_t bone_matrices[2];   /* +0x54  ViewMat4[bone_count] each */
} PoseMatrices;
_Static_assert(offsetof(PoseMatrices, bone_count) == 0x48, "PoseMatrices layout");
_Static_assert(offsetof(PoseMatrices, bone_matrices) == 0x54, "PoseMatrices layout");

/* 0x000E1900: give a pose this many copies of its bones' matrices (2: this picture's and the last
 * one's): the old ones are freed and new ones allocated, empty. */
static void pose_matrices_allocate(PoseMatrices *pose, int32_t copies)
{
    for (int32_t i = 0; i < pose->copies; i++) {
        const uint32_t block = pose->bone_matrices[i];
        guest_thiscall(GAME_FREE_VA, 0, 1, &block);
    }
    pose->copies = copies;
    for (int32_t i = 0; i < pose->copies; i++) {
        const uint32_t bytes = pose->bone_count * (uint32_t)sizeof(ViewMat4);
        pose->bone_matrices[i] = guest_thiscall(GAME_ALLOCATE_VA, 0, 1, &bytes);
    }
}

/* thiscall (copies); ret 4; no caller reads a result. Several frees and then several allocations of
 * one heap: draw_writes_decline. */
void draw_glue_pose_matrices_allocate(void)
{
    const uint32_t entry = g_esp;
    const int32_t copies = (int32_t)guest_arg(0);
    g_esp = entry - 12u;
    pose_matrices_allocate(GUEST(PoseMatrices, g_ecx), copies);
    g_esp = entry;
    guest_return(4);
}

/* 0x000EBFD0: make the draw queue in the storage at [0x00251D6C], if there is any: its lists and their
 * blocks (0x000EBF00). */
#define DRAW_QUEUE_CONSTRUCT_VA 0x000EBF00u  /* thiscall (); not readable yet */
#define DRAW_QUEUE_FLAG_VA      0x00283828u  /* a byte; what it says is not known */

static void draw_queue_create(void)
{
    const uint32_t queue = GUEST_U32(RENDER_QUEUE_GLOBAL_VA);
    *GUEST(uint8_t, DRAW_QUEUE_FLAG_VA) = 0;
    if (queue)
        guest_thiscall(DRAW_QUEUE_CONSTRUCT_VA, queue, 0, NULL);
}

/* no arguments; plain ret (a tail jump); its one caller (0x000E0D40) uses no result. Eight blocks of some
 * 860 KB in all: draw_writes_decline. */
void draw_glue_draw_queue_create(void)
{
    draw_queue_create();
    guest_return(0);
}


/* 0x000F7340 (slot +0x2C of the vtable 0x00234CBC, after the slot of 0x000F72A0): hand a request on to
 * every part of the model, with the item's own state in it. */
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t handle_request; } RequestedClass;   /* +0x2C  (request, what) */
_Static_assert(offsetof(RequestedClass, handle_request) == 0x2C, "RequestedClass layout");

static void bone_parts_pass_request(uint32_t model_va, uint32_t request_va, uint32_t what)
{
    const uint32_t arguments[2] = { request_va, what };
    const PreparedPartsModel *model = GUEST(const PreparedPartsModel, model_va);
    PrepareRequest *request = GUEST(PrepareRequest, request_va);
    const RenderItem *item = GUEST(const RenderItem, request->item);

    request->item = 0;
    request->state = item->model_state;
    for (int32_t i = 0; i < model->part_count; i++) {
        const uint32_t part = GUEST(const BonePart, model->parts)[i].model;
        guest_thiscall(GUEST(const RequestedClass, GUEST_U32(part))->handle_request, part, 2, arguments);
    }
}

/* thiscall (request, what); ret 8; no result of its own. The parts are of any class:
 * draw_writes_decline. */
void draw_glue_bone_parts_pass_request(void)
{
    const uint32_t entry = g_esp, request = guest_arg(0), what = guest_arg(1);
    g_esp = entry - 16u;
    bone_parts_pass_request(g_ecx, request, what);
    g_esp = entry;
    guest_return(8);
}

/* 0x000AF8C0: draw the ambient effects that are waiting or shown (the list at +4). It takes down where the player's camera stands and which way it looks,
 * lends the drawing 400 records of 40 bytes on the stack (0x000B0DA0 keeps their address), and calls the draw method of every effect whose sphere the
 * view holds. The view's far distance is 50 while they are tested and 150 afterwards, whatever it was (kept). */
#define EFFECT_ROOM_SET_VA    0x000B0DA0u    /* registers: the room, how many records */
#define EFFECT_VEC3_SUB_VA    0x000D4820u    /* registers: out, a; (b): out = a - b */
#define EFFECT_VEC3_UNIT_VA   0x000D5010u    /* registers: v, in place */
#define EFFECT_WORLD_VA       0x00286768u    /* World * */
enum { EFFECT_ROOM_BYTES = 0x3E80, EFFECT_ROOM_RECORDS = 400 };
typedef struct {
    uint32_t vtable;             /* +0x00  AmbientShownVtable * */
    float    centre[3];          /* +0x04 */
    uint8_t  unknown_0x10[0x0C];
    float    radius;             /* +0x1C */
    uint32_t next, prev;         /* +0x20, +0x24  AmbientShown *, or 0 */
    float    left;               /* +0x28  above 0: there is something to show */
    uint8_t  fades;              /* +0x2C  it is to go out; cleared once nothing of it is seen */
} AmbientShown;
_Static_assert(offsetof(AmbientShown, radius) == 0x1C && offsetof(AmbientShown, fades) == 0x2C, "AmbientShown layout");
typedef struct {
    uint32_t destroy;            /* +0x00  (1) */
    uint32_t started, stopped;   /* +0x04, +0x08  () */
    uint32_t step;               /* +0x0C  (dt) */
    uint32_t draw;               /* +0x10  () */
    uint32_t unknown_0x14;
    uint32_t wind_set;           /* +0x18  (the player's place, direction, speed) */
    uint32_t seen;               /* +0x1C  () -> how much of it is seen, on the x87 */
} AmbientShownVtable;
typedef struct {
    uint32_t waiting, shown;     /* +0x00, +0x04  the first AmbientShown of each */
    ViewVec3 velocity;           /* +0x08  of the player and what carries him */
    ViewVec3 place;              /* +0x14  the player's, the last frame */
    ViewVec3 bone;               /* +0x20  a place in his model, the last frame */
    ViewVec3 above;              /* +0x2C */
    int32_t  shown_count;        /* +0x38 */
    ViewVec3 eye, look;          /* +0x3C, +0x48 */
    uint32_t touching;           /* +0x54  AmbientPhantom *, or 0 */
    uint8_t  unknown_0x58[8];
    float    low[4], high[4];    /* +0x60, +0x70  its box about the player */
} AmbientEffects;
_Static_assert(offsetof(AmbientEffects, shown_count) == 0x38 && offsetof(AmbientEffects, look) == 0x48, "AmbientEffects layout");
_Static_assert(offsetof(AmbientEffects, low) == 0x60, "AmbientEffects layout");
typedef struct { uint8_t unknown_0x0000[0x304C]; uint32_t players; } AmbientWorld;             /* +0x304C  AmbientPlayers * */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t camera; } AmbientPlayers;                /* +0x14  AmbientCamera *, or 0 */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t node; } AmbientCamera;                   /* +0x10  CameraNode * */
typedef struct { uint8_t unknown_0x000[0x10C]; float far_distance; } AmbientView;              /* +0x10C  in the shared camera */
typedef struct { float in_view[4]; float centre[3], radius; uint32_t flags; } AmbientFrame;    /* the original's locals */
_Static_assert(sizeof(AmbientFrame) == 0x24, "AmbientFrame size");

static void ambient_eye_take(uint32_t effects_va)
{
    AmbientEffects *effects = GUEST(AmbientEffects, effects_va);
    const uint32_t camera = GUEST(const AmbientPlayers, GUEST(const AmbientWorld, GUEST_U32(EFFECT_WORLD_VA))->players)->camera;
    const uint32_t look = effects_va + (uint32_t)offsetof(AmbientEffects, look);
    if (!camera)
        return;
    const uint32_t node = GUEST(const AmbientCamera, camera)->node, position = node + (uint32_t)offsetof(CameraNode, position);
    effects->eye = GUEST(const CameraNode, node)->position;
    guest_call(EFFECT_VEC3_SUB_VA, look, GUEST(const CameraNode, node)->lens + (uint32_t)offsetof(CameraLens, target), 1, &position);
    guest_call(EFFECT_VEC3_UNIT_VA, look, 0, 0, NULL);
}

static bool ambient_in_view(const AmbientShown *effect, uint32_t frame_va)
{
    AmbientFrame *f = GUEST(AmbientFrame, frame_va);
    const uint32_t test[4] = { frame_va + (uint32_t)offsetof(AmbientFrame, centre), shared_camera_va() + (uint32_t)offsetof(SharedCamera, view),
                               frame_va, frame_va + (uint32_t)offsetof(AmbientFrame, flags) };
    memcpy(f->centre, effect->centre, sizeof f->centre);
    f->radius = x87_float_copy(effect->radius);
    f->flags = 0;
    return (guest_thiscall(FRUSTUM_SPHERE_TEST_VA, shared_camera_va(), 4, test) & 0xFFu) != 0;
}

static void ambient_effects_draw(uint32_t effects_va, uint32_t frame_va, uint32_t room_va)
{
    ambient_eye_take(effects_va);
    draw_stack_take(room_va + EFFECT_ROOM_BYTES, EFFECT_ROOM_BYTES);
    guest_call(EFFECT_ROOM_SET_VA, room_va, EFFECT_ROOM_RECORDS, 0, NULL);
    AmbientView *view = GUEST(AmbientView, shared_camera_va());
    for (uint32_t va = GUEST(const AmbientEffects, effects_va)->shown; va; va = GUEST(const AmbientShown, va)->next) {
        view->far_distance = 50.0f;
        if (ambient_in_view(GUEST(const AmbientShown, va), frame_va))
            guest_thiscall(GUEST(const AmbientShownVtable, GUEST_U32(va))->draw, va, 0, NULL);
    }
    view->far_distance = 150.0f;
}

/* thiscall, no arguments; a frame pointer, 0x24 bytes of locals and two saved registers, and below them the room, whose address stays in a global, so it is
 * put where the original has it; no result. Every effect draws by its own method: draw_writes_decline. */
void draw_glue_ambient_effects_draw(void)
{
    const uint32_t entry = g_esp, frame = entry - 4u - (uint32_t)sizeof(AmbientFrame), room = frame - 8u - EFFECT_ROOM_BYTES;
    g_esp = frame - 8u;
    ambient_effects_draw(g_ecx, frame, room);
    g_esp = entry;
    guest_return(0);
}

/* 0x0005CA40 (in a vtable): draw one of two layers of the game's picture: 1, the ambient effects and the things of the
 * list at 0x00265CA8; 2, the movie, if one plays, and the screens. */
#define LAYER_EFFECTS_DRAW_VA 0x000AF8C0u    /* thiscall (): ambient_effects_draw */
#define LAYER_EFFECTS_VA      0x00270900u    /* holds the ambient effects */
#define LAYER_THINGS_DRAW_VA  0x00093B30u    /* thiscall (): those of the list that are shown */
#define LAYER_THINGS_VA       0x00265CA8u    /* holds the list */
#define LAYER_MOVIE_DRAW_VA   0x00122760u    /* (): movie_draw */
#define LAYER_SCREENS_DRAW_VA 0x000F86D0u    /* () */
enum { LAYER_EFFECTS = 1, LAYER_SCREENS = 2 };

static void picture_layer_draw(uint32_t layer)
{
    if (layer == LAYER_EFFECTS) {
        guest_thiscall(LAYER_EFFECTS_DRAW_VA, GUEST_U32(LAYER_EFFECTS_VA), 0, NULL);
        guest_thiscall(LAYER_THINGS_DRAW_VA, GUEST_U32(LAYER_THINGS_VA), 0, NULL);
    } else if (layer == LAYER_SCREENS) {
        guest_thiscall(LAYER_MOVIE_DRAW_VA, 0, 0, NULL);
        guest_thiscall(LAYER_SCREENS_DRAW_VA, 0, 0, NULL);
    }
}

/* one argument, ret 4, no saved registers; eax is its last call's: no result. draw_writes_decline */
void draw_glue_picture_layer_draw(void)
{
    picture_layer_draw(guest_arg(0));
    guest_return(4);
}

/* 0x00093480: draw a ribbon along a curve, twice, the second standing at right angles to the first, so that it is seen from every side. The curve is a
 * spline_path (0x00092330); each of `n` steps along it but the first two and the last two gives two points across it. Both ribbons begin in the curve's
 * first point and end in its last, doubled, and are one strip: the vertices between them are marked. The colour is the ribbon's, times the two colours
 * of what it is painted with; the picture is repeated along it. Nothing is drawn when the sphere about it is out of view. */
#define RIBBON_PATH_POINT_VA  0x00092330u    /* thiscall on the path (time, position out, direction out): spline_path_point */
#define RIBBON_COPY_VA        0x000932C0u    /* thiscall (from): record37_copy */
#define RIBBON_PICTURE_AT_VA  0x000E5B00u    /* thiscall on the paint (out, uv): mat_map_point2 */
#define RIBBON_PICTURE_MAP_VA 0x00093290u    /* registers: paint or 0, uv in place */
#define RIBBON_COLOUR_TIMES_VA 0x000D49A0u   /* registers: a, b: a *= b */
#define RIBBON_STEPS_VA       0x00249EA8u    /* int, 20; in writable data */
#define RIBBON_WHITE_VA       0x00278BF8u    /* four floats */
#define RIBBON_HALF_VA        0x00225C3Cu    /* 0.5f */
enum { RIBBON_FIRST_STEP = 2 };
typedef struct { ViewVec3 position; ViewVec2 picture; float colour[4]; uint8_t joins, unknown_0x25[3]; } RibbonVertex;   /* +0x24: between two ribbons */
_Static_assert(offsetof(RibbonVertex, joins) == 0x24 && sizeof(RibbonVertex) == 0x28, "RibbonVertex layout");
typedef struct { uint8_t unknown_0x00[0x74]; ViewVec3 start, end; uint8_t unknown_0x8C[0x10]; float length; } RibbonPath;   /* +0x74, +0x80, +0x9C */
_Static_assert(offsetof(RibbonPath, length) == 0x9C, "RibbonPath layout");
typedef struct { float repeats, unknown_0x04, half_width; } RibbonShape;                       /* repeats: for each unit of length */
typedef struct { uint8_t unknown_0x00[0x50]; float colour[3], more[3]; } RibbonPaint;          /* +0x50, +0x5C */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t path, shape;        /* +0x0C, +0x10  0: nothing is drawn */
    float    colour[4];          /* +0x14 */
    uint32_t paint;              /* +0x24  RibbonPaint *, or 0 */
    uint8_t  unknown_0x28[0x18];
    uint8_t  is_shown;           /* +0x40 */
} Ribbon;
_Static_assert(offsetof(Ribbon, paint) == 0x24 && offsetof(Ribbon, is_shown) == 0x40, "Ribbon layout");
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t strip_draw; } RibbonCameraVtable;        /* +0x30  (vertices, count, paint, depth) */
typedef struct {                             /* the original's locals, in another order */
    ParticleSphere in_view, sphere;
    float    colour[4];
    ViewVec3 at, along, across, over, up;
    ViewVec2 picture, mapped;
    uint32_t flags;
} RibbonFrame;
_Static_assert(sizeof(RibbonFrame) <= 0x104, "RibbonFrame size");
typedef struct { uint32_t self, frame, vertices; int32_t steps, first, second; } RibbonDrawing;    /* first, second: the next vertex of each ribbon */
#define RIBBON_LOCAL(d, member) ((d)->frame + (uint32_t)offsetof(RibbonFrame, member))

static bool ribbon_in_view(const RibbonDrawing *d)
{
    RibbonFrame *f = GUEST(RibbonFrame, d->frame);
    const uint32_t path_va = GUEST(const Ribbon, d->self)->path, end = path_va + (uint32_t)offsetof(RibbonPath, end);
    const uint32_t sphere = RIBBON_LOCAL(d, sphere), half = draw_float_bits(0.5f);
    const uint32_t view = shared_camera_va() + (uint32_t)offsetof(SharedCamera, view);
    const uint32_t test[4] = { sphere, view, RIBBON_LOCAL(d, in_view), RIBBON_LOCAL(d, flags) };
    guest_call(VEC3_ADD_VA, sphere, path_va + (uint32_t)offsetof(RibbonPath, start), 1, &end);
    guest_call(VEC3_SCALE_VA, sphere, sphere, 1, &half);
    f->sphere.radius = (float)x87_mul(GUEST(const RibbonPath, path_va)->length, *GUEST(const float, RIBBON_HALF_VA));
    guest_call(SPHERE_TRANSFORM_VA, RIBBON_LOCAL(d, in_view), sphere, 1, &view);
    return (guest_thiscall(FRUSTUM_SPHERE_TEST_VA, shared_camera_va(), 4, test) & 0xFFu) != 0;
}

static void ribbon_colour_set(const RibbonDrawing *d)
{
    RibbonFrame *f = GUEST(RibbonFrame, d->frame);
    const uint32_t paint_va = GUEST(const Ribbon, d->self)->paint;
    for (int i = 0; i < 4; i++)
        f->colour[i] = 1.0f;
    if (paint_va) {
        const RibbonPaint *paint = GUEST(const RibbonPaint, paint_va);
        for (int i = 0; i < 3; i++)
            f->colour[i] = (float)x87_add(paint->colour[i], paint->more[i]);
    }
    guest_call(RIBBON_COLOUR_TIMES_VA, RIBBON_LOCAL(d, colour), d->self + (uint32_t)offsetof(Ribbon, colour), 0, NULL);
}

static RibbonVertex *ribbon_vertex(const RibbonDrawing *d, int32_t i) { return &GUEST(RibbonVertex, d->vertices)[i]; }

static void ribbon_vertex_set(RibbonVertex *v, const ViewVec3 *position, const ViewVec2 *picture, const float *colour)
{
    v->position = *position;
    v->picture = *picture;
    memcpy(v->colour, colour, sizeof v->colour);
    v->joins = 0;
}

static void ribbon_vertex_copy(RibbonVertex *to, const RibbonVertex *from) { memcpy(to, from, offsetof(RibbonVertex, unknown_0x25)); }

/* where in the picture (u, v) lies for this paint */
static ViewVec2 ribbon_picture_at(const RibbonDrawing *d, float u, float v)
{
    RibbonFrame *f = GUEST(RibbonFrame, d->frame);
    const uint32_t args[2] = { RIBBON_LOCAL(d, mapped), RIBBON_LOCAL(d, picture) }, paint = GUEST(const Ribbon, d->self)->paint;
    f->picture = (ViewVec2){ u, v };
    if (!paint)
        return f->picture;
    guest_thiscall(RIBBON_PICTURE_AT_VA, paint, 2, args);
    return f->mapped;
}

static void ribbon_begin(const RibbonDrawing *d)
{
    RibbonFrame *f = GUEST(RibbonFrame, d->frame);
    const Ribbon *ribbon = GUEST(const Ribbon, d->self);
    const uint32_t size = (uint32_t)sizeof(RibbonVertex), second = d->vertices + (uint32_t)(2 * d->steps - 2) * size;
    f->picture = (ViewVec2){ 0.0f, 0.5f };
    guest_call(RIBBON_PICTURE_MAP_VA, ribbon->paint, RIBBON_LOCAL(d, picture), 0, NULL);
    ribbon_vertex_set(ribbon_vertex(d, 0), &GUEST(const RibbonPath, ribbon->path)->start, &f->picture, GUEST(const float, RIBBON_WHITE_VA));
    guest_thiscall(RIBBON_COPY_VA, d->vertices + size, 1, &d->vertices);
    guest_thiscall(RIBBON_COPY_VA, second, 1, &d->vertices);
    guest_thiscall(RIBBON_COPY_VA, second + size, 1, &d->vertices);
}

/* a vertex beside the curve */
static void ribbon_side_put(const RibbonDrawing *d, int32_t i, uint32_t way_va, float distance, const ViewVec2 *picture)
{
    RibbonFrame *f = GUEST(RibbonFrame, d->frame);
    const uint32_t bits = draw_float_bits(distance);
    const ViewVec3 middle = f->at;
    guest_call(VEC3_ADD_SCALED_VA, RIBBON_LOCAL(d, at), way_va, 1, &bits);
    ribbon_vertex_set(ribbon_vertex(d, i), &f->at, picture, f->colour);
    f->at = middle;
}

static void ribbon_step(RibbonDrawing *d, float time, float u)
{
    RibbonFrame *f = GUEST(RibbonFrame, d->frame);
    const Ribbon *ribbon = GUEST(const Ribbon, d->self);
    const uint32_t across = RIBBON_LOCAL(d, across), over = RIBBON_LOCAL(d, over), along = RIBBON_LOCAL(d, along), up = RIBBON_LOCAL(d, up);
    const uint32_t at[3] = { draw_float_bits(time), RIBBON_LOCAL(d, at), along };
    guest_thiscall(RIBBON_PATH_POINT_VA, ribbon->path, 3, at);
    const ViewVec2 low = ribbon_picture_at(d, u, 0.0f), high = ribbon_picture_at(d, u, 1.0f);
    f->up = (ViewVec3){ 0.0f, 0.0f, 1.0f };
    guest_call(VEC3_CROSS_VA, across, along, 1, &up);
    guest_call(VEC3_CROSS_VA, over, across, 1, &along);
    const float half_width = GUEST(const RibbonShape, ribbon->shape)->half_width;
    ribbon_side_put(d, d->first++, over, half_width, &low);
    ribbon_side_put(d, d->first++, over, -half_width, &high);
    ribbon_side_put(d, d->second++, across, -half_width, &low);
    ribbon_side_put(d, d->second++, across, half_width, &high);
}

/* the last point, twice for each ribbon, and the two vertices that join them */
static void ribbon_end(const RibbonDrawing *d, float u)
{
    const ViewVec2 picture = ribbon_picture_at(d, u, 0.5f);
    RibbonVertex *last = ribbon_vertex(d, d->first);
    ribbon_vertex_set(last, &GUEST(const RibbonPath, GUEST(const Ribbon, d->self)->path)->end, &picture, GUEST(const float, RIBBON_WHITE_VA));
    ribbon_vertex_copy(ribbon_vertex(d, d->first + 1), last);
    ribbon_vertex_copy(ribbon_vertex(d, d->second), last);
    ribbon_vertex_copy(ribbon_vertex(d, d->second + 1), last);
    ribbon_vertex_copy(ribbon_vertex(d, d->first + 2), ribbon_vertex(d, d->first + 1));
    ribbon_vertex_copy(ribbon_vertex(d, d->first + 3), ribbon_vertex(d, d->first + 4));
    ribbon_vertex(d, d->first + 2)->joins = 1;
    ribbon_vertex(d, d->first + 3)->joins = 1;
}

static int32_t ribbon_vertex_count(int32_t steps) { return steps * 4 - 6; }

static void ribbon_draw(uint32_t self, uint32_t frame_va, uint32_t vertices_va)
{
    const Ribbon *ribbon = GUEST(const Ribbon, self);
    const RibbonFrame *f = GUEST(const RibbonFrame, frame_va);
    RibbonDrawing d = { self, frame_va, vertices_va, (int32_t)GUEST_U32(RIBBON_STEPS_VA), RIBBON_FIRST_STEP, 0 };
    if (!ribbon->path || !ribbon->shape || !ribbon->is_shown || !ribbon_in_view(&d))
        return;
    const float depth = (float)x87_add(f->in_view.radius, f->in_view.z);
    const uint32_t room = (uint32_t)ribbon_vertex_count(d.steps) * (uint32_t)sizeof(RibbonVertex);
    draw_stack_take(vertices_va + room, room);
    ribbon_colour_set(&d);
    ribbon_begin(&d);

    const double parts = d.steps - 1, exact = x87_div(*GUEST(const float, GAME_FLOAT_1_VA), parts);
    const float step = (float)exact;
    const float repeat = (float)x87_div(x87_mul(GUEST(const RibbonPath, ribbon->path)->length, GUEST(const RibbonShape, ribbon->shape)->repeats), parts);
    float time = step, u = repeat;
    d.second = 2 * d.steps;
    for (int32_t i = RIBBON_FIRST_STEP; i < (int32_t)GUEST_U32(RIBBON_STEPS_VA) - 2; i++) {
        ribbon_step(&d, time, u);
        time = (float)x87_add(time, step);
        u = (float)x87_add(u, repeat);
    }
    ribbon_end(&d, u);
    const uint32_t strip[4] = { vertices_va, (uint32_t)ribbon_vertex_count(d.steps), ribbon->paint, draw_float_bits(depth) };
    guest_thiscall(GUEST(const RibbonCameraVtable, GUEST_U32(shared_camera_va()))->strip_draw, shared_camera_va(), 4, strip);
}

/* thiscall, no arguments; a frame pointer, 0x104 bytes of locals and three saved registers, and below them the vertices (0x00139D50 makes the room); no
 * result. The strip goes into the draw queue and its buffers: draw_writes_decline. */
void draw_glue_ribbon_draw(void)
{
    const uint32_t entry = g_esp, frame = entry - 4u - 0x104u;
    const uint32_t vertices = frame - 12u - (uint32_t)ribbon_vertex_count((int32_t)GUEST_U32(RIBBON_STEPS_VA)) * (uint32_t)sizeof(RibbonVertex);
    g_esp = frame - 12u;
    ribbon_draw(g_ecx, frame, vertices);
    g_esp = entry;
    guest_return(0);
}

/* 0x000AFEC0: the frame of the ambient effects (insects, leaves, dust and the like round the player). In order:
 *   - how fast the player moves, from his place in the last frame, and what a place in his model adds to that;
 *   - the loose things his box touches are pushed along: aside, and a little against his way;
 *   - every effect shown is told his place, direction and speed, and stepped. One that is over is taken out and deleted. Of the others the one that
 *     matters least is looked for; one with nothing left to show matters least of all;
 *   - of those waiting the one that matters most is looked for;
 *   - when that one matters more, the least one makes room for it, at once if nothing of it is left, and it is shown when fewer are than may be. When
 *     it does not, and as many are shown as may be, all that are seen are told to fade.
 * How much one matters is how near it is to where the camera looks (0x000B0C40). Without a camera the original scores with whatever its frame holds;
 * so does this with its own. */
#define AMBIENT_PLAYER_HOLDER_VA 0x0025FCECu /* -> an object with the player at +0x38 */
#define AMBIENT_ABOVE_VA      0x00230640u    /* 0.26f */
#define AMBIENT_ASIDE_VA      0x00228DC4u    /* 0.05f */
#define AMBIENT_AGAINST_VA    0x0023063Cu    /* 0.01f */
#define AMBIENT_NOTHING_SCORE_VA 0x00230638u /* -2.0f */
#define AMBIENT_GONE_SCORE_VA 0x002262E8u    /* -1.0f */
#define AMBIENT_MOST_VA       0x0024B03Cu    /* int, 5; in writable data */
#define AMBIENT_LENGTH_VA     0x000D4E40u    /* registers: v; on the x87 */
#define AMBIENT_BOX_SET_VA    0x000C0270u    /* thiscall on the phantom (box): box_phantom_set_bounds */
#define AMBIENT_WAKE_VA       0x000BAF70u    /* thiscall on a rigid body () */
#define AMBIENT_ASLEEP_VA     0x000BAF50u    /* thiscall on a rigid body (byte out) -> it: attached_byte_29 */
#define AMBIENT_FADED_VA      0x000B0BC0u    /* thiscall on an effect (): it need not fade any more */
#define AMBIENT_SCORE_VA      0x000B0C40u    /* thiscall on an effect (eye, look, side), on the x87: probe_closeness_score */
#define AMBIENT_LIVES_VA      0x000AF600u    /* thiscall on an effect (); al: it fades, or has something left */
#define AMBIENT_PUT_BACK_VA   0x000AFA10u    /* thiscall (effect): from the shown to the waiting */
#define AMBIENT_SHOW_VA       0x000AF9C0u    /* thiscall (effect): from the waiting to the shown */
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t player; } AmbientPlayerHolder;            /* +0x38 */
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t character; } AmbientPlayer;               /* +0x38 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t place_vtable; uint8_t unknown_0x1C[0x0C]; uint32_t model; } AmbientCharacter;   /* +0x18, +0x28 */
typedef struct { uint8_t unknown_0x00[0x68]; uint32_t above_get; } AmbientCharacterVtable;      /* +0x68  (out) -> it */
typedef struct { float m[3][4]; ViewVec3 bone; } AmbientPose;
typedef struct { uint8_t unknown_0x00[0x30]; AmbientPose pose; } AmbientPosed;                  /* +0x60: the place */
_Static_assert(offsetof(AmbientPosed, pose) + offsetof(AmbientPose, bone) == 0x60, "AmbientPosed layout");
typedef struct { uint8_t unknown_0x00[0x80]; uint32_t touched; int32_t count; } AmbientPhantom; /* +0x80, +0x84  AmbientTouched *[] */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t body; } AmbientTouched;                   /* +0x20 */
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t motion; uint32_t unknown_0x40, attached; } AmbientBody;   /* +0x3C, +0x44 */
_Static_assert(offsetof(AmbientBody, attached) == 0x44, "AmbientBody layout");
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0xAC]; float centre[4]; } AmbientMotion; /* +0xB0 */
_Static_assert(offsetof(AmbientMotion, centre) == 0xB0, "AmbientMotion layout");
typedef struct { uint8_t unknown_0x00[0x60]; uint32_t push_at; } AmbientMotionVtable;           /* +0x60  (impulse, point) */
typedef struct {                             /* the original's locals that go to others, where it has them; aligned to 16 */
    uint8_t  unknown_0x00[0x54];
    union { ViewVec3 added, up; };           /* +0x54  one after the other */
    uint8_t  unknown_0x60[7];
    uint8_t  is_asleep;                      /* +0x67 */
    ViewVec3 wind;                           /* +0x68 */
    uint8_t  unknown_0x74[4];
    ViewVec3 look;                           /* +0x78 */
    uint8_t  unknown_0x84[0x0C];
    ViewVec3 above;                          /* +0x90 */
    uint8_t  unknown_0x9C[8];
    ViewVec3 eye;                            /* +0xA4 */
    uint8_t  unknown_0xB0[0x14];
    ViewVec3 side;                           /* +0xC4 */
    float    impulse[4], point[4], box[2][4];                    /* +0xD0, +0xE0, +0xF0 */
} AmbientStepFrame;
_Static_assert(offsetof(AmbientStepFrame, is_asleep) == 0x67 && offsetof(AmbientStepFrame, look) == 0x78, "AmbientStepFrame layout");
_Static_assert(offsetof(AmbientStepFrame, side) == 0xC4 && offsetof(AmbientStepFrame, impulse) == 0xD0, "AmbientStepFrame layout");
_Static_assert(sizeof(AmbientStepFrame) == 0x110, "AmbientStepFrame size");
#define AMBIENT_LOCAL(frame_va, member) ((frame_va) + (uint32_t)offsetof(AmbientStepFrame, member))

static void ambient_velocity_take(uint32_t effects_va, float per_second)
{
    const uint32_t velocity = effects_va + (uint32_t)offsetof(AmbientEffects, velocity), last = effects_va + (uint32_t)offsetof(AmbientEffects, place);
    const uint32_t bits = draw_float_bits(per_second);
    AmbientEffects *effects = GUEST(AmbientEffects, effects_va);
    const ViewVec3 now = effects->velocity;
    guest_call(EFFECT_VEC3_SUB_VA, velocity, velocity, 1, &last);
    guest_call(VEC3_SCALE_VA, velocity, velocity, 1, &bits);
    effects->place = now;
}

/* the player's place, for now where the velocity goes, and a place a little above what he answers */
static void ambient_place_take(uint32_t effects_va, uint32_t character_va, uint32_t frame_va)
{
    AmbientEffects *effects = GUEST(AmbientEffects, effects_va);
    const uint32_t place = character_va + (uint32_t)offsetof(AmbientCharacter, place_vtable), above = AMBIENT_LOCAL(frame_va, above);
    const ViewVec3 now = *GUEST(const ViewVec3, guest_thiscall(GUEST_U32(GUEST_U32(place)), place, 0, NULL));
    effects->above = *GUEST(const ViewVec3, guest_thiscall(GUEST(const AmbientCharacterVtable, GUEST_U32(character_va))->above_get, character_va, 1, &above));
    effects->above.z = (float)x87_add(effects->above.z, *GUEST(const float, AMBIENT_ABOVE_VA));
    effects->velocity = now;
}

static float ambient_sum3(const float *v) { return v[2] + (v[1] + v[0]); }

static void ambient_times(float *out, const float *a, const float *b)
{
    for (int i = 0; i < 4; i++)
        out[i] = a[i] * b[i];
}

static float ambient_length_sq(const float *v)
{
    float squares[4];
    ambient_times(squares, v, v);
    return ambient_sum3(squares);
}

/* 1 / |v| of its square: the estimate and one Newton step, as everywhere in the physics */
static float ambient_unit_factor(float squared)
{
    const float r = sse_rsqrtss(squared);
    return (0.5f * r) * (3.0f - (squared * r) * r);
}

/* away = unit(rel) * 0.05 |v|;  against = unit(unit(away) - unit(v)) * 0.01 |v|;  the impulse is half their sum, without z */
static void ambient_impulse(float *out, const float *rel, const float *velocity)
{
    const float velocity_sq = ambient_length_sq(velocity), speed = sqrtf(velocity_sq);
    const float aside = (float)x87_mul(speed, *GUEST(const float, AMBIENT_ASIDE_VA));
    const float back = (float)x87_mul(speed, *GUEST(const float, AMBIENT_AGAINST_VA));
    const float unit_rel = ambient_unit_factor(ambient_length_sq(rel)), unit_velocity = ambient_unit_factor(velocity_sq);
    float away[4], between[4];
    for (int i = 0; i < 4; i++)
        away[i] = aside * (unit_rel * rel[i]);
    const float unit_away = ambient_unit_factor(ambient_length_sq(away));
    for (int i = 0; i < 4; i++)
        between[i] = unit_away * away[i] - unit_velocity * velocity[i];
    const float unit_between = ambient_unit_factor(ambient_length_sq(between));
    for (int i = 0; i < 4; i++)
        out[i] = 0.5f * (away[i] + back * (unit_between * between[i]));
    out[2] = 0.0f;
}

static void ambient_body_push(const AmbientEffects *effects, uint32_t body_va, const float *player, uint32_t frame_va)
{
    static const float k_beside[4] = { 0.05f, 0.02f, 0.04f, 0.0f };
    AmbientStepFrame *f = GUEST(AmbientStepFrame, frame_va);
    const float velocity[4] = { effects->velocity.x, effects->velocity.y, 0.0f, 0.0f };
    const uint32_t push[2] = { AMBIENT_LOCAL(frame_va, impulse), AMBIENT_LOCAL(frame_va, point) }, asleep = AMBIENT_LOCAL(frame_va, is_asleep);
    const AmbientBody *body = GUEST(const AmbientBody, body_va);
    float rel[4], along[4];
    guest_thiscall(AMBIENT_WAKE_VA, body_va, 0, NULL);
    const AmbientMotion *motion = GUEST(const AmbientMotion, body->motion);
    for (int i = 0; i < 4; i++) {
        f->point[i] = motion->centre[i] + k_beside[i];
        rel[i] = motion->centre[i] - player[i];
    }
    ambient_times(along, rel, velocity);
    if (!(ambient_sum3(along) > *GUEST(const float, GAME_FLOAT_0_VA)))
        return;
    ambient_impulse(f->impulse, rel, velocity);
    if (*GUEST(const uint8_t, guest_thiscall(AMBIENT_ASLEEP_VA, body_va, 1, &asleep)) == 0 && body->attached)
        guest_thiscall(AMBIENT_WAKE_VA, body_va, 0, NULL);
    guest_thiscall(GUEST(const AmbientMotionVtable, GUEST_U32(body->motion))->push_at, body->motion, 2, push);
}

static void ambient_touched_push(uint32_t effects_va, uint32_t frame_va)
{
    const AmbientEffects *effects = GUEST(const AmbientEffects, effects_va);
    AmbientStepFrame *f = GUEST(AmbientStepFrame, frame_va);
    const float player[4] = { effects->place.x, effects->place.y, effects->place.z, 0.0f };
    const uint32_t box = AMBIENT_LOCAL(frame_va, box);
    if (!effects->touching)
        return;
    for (int i = 0; i < 4; i++) {
        f->box[0][i] = effects->low[i] + player[i];
        f->box[1][i] = effects->high[i] + player[i];
    }
    guest_thiscall(AMBIENT_BOX_SET_VA, effects->touching, 1, &box);
    for (int32_t i = 0; i < GUEST(const AmbientPhantom, effects->touching)->count; i++) {
        const uint32_t touched = GUEST(const uint32_t, GUEST(const AmbientPhantom, effects->touching)->touched)[i];
        ambient_body_push(effects, GUEST(const AmbientTouched, touched)->body, player, frame_va);
    }
}

/* what the place in his model moved is added; the direction of it all goes into the frame. Returns the speed. */
static float ambient_wind_take(uint32_t effects_va, uint32_t character_va, float per_second, uint32_t frame_va)
{
    AmbientEffects *effects = GUEST(AmbientEffects, effects_va);
    AmbientStepFrame *f = GUEST(AmbientStepFrame, frame_va);
    const ViewVec3 bone = GUEST(const AmbientPosed, GUEST_U32(GUEST(const AmbientCharacter, character_va)->model))->pose.bone;
    const uint32_t velocity = effects_va + (uint32_t)offsetof(AmbientEffects, velocity), last = effects_va + (uint32_t)offsetof(AmbientEffects, bone);
    const uint32_t added = AMBIENT_LOCAL(frame_va, added), wind = AMBIENT_LOCAL(frame_va, wind), rate = draw_float_bits(per_second);
    f->added = bone;
    guest_call(EFFECT_VEC3_SUB_VA, added, added, 1, &last);
    guest_call(VEC3_SCALE_VA, added, added, 1, &rate);
    guest_call(VEC3_ADD_VA, velocity, velocity, 1, &added);
    effects->bone = bone;
    f->wind = effects->velocity;
    guest_call(AMBIENT_LENGTH_VA, velocity, 0, 0, NULL);
    const double length = guest_pop_st0();
    const float speed = (float)length;
    if (length > *GUEST(const float, GAME_FLOAT_0_VA)) {
        const uint32_t inverse = draw_float_bits((float)x87_div(*GUEST(const float, GAME_FLOAT_1_VA), speed));
        guest_call(VEC3_SCALE_VA, wind, wind, 1, &inverse);
    } else {
        f->wind = (ViewVec3){ 0.0f, 0.0f, 0.0f };
    }
    return speed;
}

static void ambient_look_take(uint32_t frame_va)
{
    AmbientStepFrame *f = GUEST(AmbientStepFrame, frame_va);
    const uint32_t camera = GUEST(const AmbientPlayers, GUEST(const AmbientWorld, GUEST_U32(EFFECT_WORLD_VA))->players)->camera;
    const uint32_t look = AMBIENT_LOCAL(frame_va, look), up = AMBIENT_LOCAL(frame_va, up);
    if (!camera)
        return;
    const uint32_t node = GUEST(const AmbientCamera, camera)->node, position = node + (uint32_t)offsetof(CameraNode, position);
    f->eye = GUEST(const CameraNode, node)->position;
    guest_call(EFFECT_VEC3_SUB_VA, look, GUEST(const CameraNode, node)->lens + (uint32_t)offsetof(CameraLens, target), 1, &position);
    f->look.z = 0.01f;
    guest_call(EFFECT_VEC3_UNIT_VA, look, 0, 0, NULL);
    f->up = (ViewVec3){ 0.0f, 0.0f, 1.0f };
    guest_call(VEC3_CROSS_VA, AMBIENT_LOCAL(frame_va, side), look, 1, &up);
}

static const AmbientShownVtable *ambient_methods(uint32_t effect) { return GUEST(const AmbientShownVtable, GUEST_U32(effect)); }

static bool ambient_unseen(uint32_t effect)
{
    guest_thiscall(ambient_methods(effect)->seen, effect, 0, NULL);
    return guest_pop_st0() == *GUEST(const float, GAME_FLOAT_0_VA);
}

static bool ambient_has_nothing(const AmbientShown *effect) { return !effect->fades && !(effect->left > *GUEST(const float, GAME_FLOAT_0_VA)); }

static double ambient_score(uint32_t effect, uint32_t frame_va)
{
    const uint32_t from[3] = { AMBIENT_LOCAL(frame_va, eye), AMBIENT_LOCAL(frame_va, look), AMBIENT_LOCAL(frame_va, side) };
    guest_thiscall(AMBIENT_SCORE_VA, effect, 3, from);
    return guest_pop_st0();
}

/* nothing of it is seen, and nothing is left to show */
static bool ambient_is_over(uint32_t effect)
{
    if (ambient_unseen(effect))
        guest_thiscall(AMBIENT_FADED_VA, effect, 0, NULL);
    return ambient_unseen(effect) && ambient_has_nothing(GUEST(const AmbientShown, effect));
}

/* out of its list, stopped; returns the one after it */
static uint32_t ambient_take_out(uint32_t *first, uint32_t effect)
{
    const AmbientShown *e = GUEST(const AmbientShown, effect);
    const uint32_t next = e->next;
    if (e->prev)
        GUEST(AmbientShown, e->prev)->next = next;
    else
        *first = next;
    if (next)
        GUEST(AmbientShown, next)->prev = e->prev;
    guest_thiscall(ambient_methods(effect)->stopped, effect, 0, NULL);
    return next;
}

static void ambient_delete(uint32_t effect)
{
    static const uint32_t k_free = 1;
    guest_thiscall(ambient_methods(effect)->destroy, effect, 1, &k_free);
}

/* steps those shown; returns the one that matters least */
static uint32_t ambient_shown_step(uint32_t effects_va, float dt, float speed, uint32_t frame_va, float *score)
{
    AmbientEffects *effects = GUEST(AmbientEffects, effects_va);
    const uint32_t wind[3] = { effects_va + (uint32_t)offsetof(AmbientEffects, place), AMBIENT_LOCAL(frame_va, wind), draw_float_bits(speed) };
    const uint32_t step = draw_float_bits(dt);
    uint32_t least = 0;
    *score = 1000000.0f;
    for (uint32_t effect = effects->shown; effect;) {
        guest_thiscall(ambient_methods(effect)->wind_set, effect, 3, wind);
        guest_thiscall(ambient_methods(effect)->step, effect, 1, &step);
        if (ambient_is_over(effect)) {
            const uint32_t next = ambient_take_out(&effects->shown, effect);
            effects->shown_count--;
            ambient_delete(effect);
            effect = next;
            continue;
        }
        const double matters = ambient_has_nothing(GUEST(const AmbientShown, effect)) ? *GUEST(const float, AMBIENT_NOTHING_SCORE_VA)
                                                                                      : ambient_score(effect, frame_va);
        if (matters < *score) {
            *score = (float)matters;
            least = effect;
        }
        effect = GUEST(const AmbientShown, effect)->next;
    }
    return least;
}

/* the one waiting that matters most */
static uint32_t ambient_waiting_choose(uint32_t effects_va, uint32_t frame_va, float *score)
{
    AmbientEffects *effects = GUEST(AmbientEffects, effects_va);
    uint32_t most = 0;
    *score = -1.0f;
    for (uint32_t effect = effects->waiting; effect;) {
        if (ambient_is_over(effect)) {
            const uint32_t next = ambient_take_out(&effects->waiting, effect);
            ambient_delete(effect);
            effect = next;
            continue;
        }
        const double matters = ambient_score(effect, frame_va);
        if (matters > *score) {
            *score = (float)matters;
            most = effect;
        }
        effect = GUEST(const AmbientShown, effect)->next;
    }
    return most;
}

static void ambient_all_fade(const AmbientEffects *effects)
{
    for (uint32_t effect = effects->shown; effect; effect = GUEST(const AmbientShown, effect)->next)
        if (!ambient_unseen(effect))
            GUEST(AmbientShown, effect)->fades = 1;
}

static void ambient_exchange(uint32_t effects_va, uint32_t least, float least_score, uint32_t most, float most_score)
{
    const AmbientEffects *effects = GUEST(const AmbientEffects, effects_va);
    if (effects->shown_count < (int32_t)GUEST_U32(AMBIENT_MOST_VA))
        least = 0;
    if (!most)
        return;
    if (least && !(most_score > least_score)) {
        ambient_all_fade(effects);
        return;
    }
    if (least) {
        const bool gone = least_score < *GUEST(const float, AMBIENT_GONE_SCORE_VA);
        if (!gone && (guest_thiscall(AMBIENT_LIVES_VA, least, 0, NULL) & 0xFFu))
            guest_thiscall(AMBIENT_FADED_VA, least, 0, NULL);
        else
            guest_thiscall(AMBIENT_PUT_BACK_VA, effects_va, 1, &least);
    }
    if (effects->shown_count < (int32_t)GUEST_U32(AMBIENT_MOST_VA))
        guest_thiscall(AMBIENT_SHOW_VA, effects_va, 1, &most);
}

static void ambient_effects_step(uint32_t effects_va, float dt, bool is_held, uint32_t frame_va)
{
    if (is_held)
        return;
    const uint32_t player = GUEST(const AmbientPlayerHolder, GUEST_U32(AMBIENT_PLAYER_HOLDER_VA))->player;
    if (!player)
        return;
    const float per_second = (float)x87_div(*GUEST(const float, GAME_FLOAT_1_VA), dt);
    float least_score, most_score;
    ambient_place_take(effects_va, GUEST(const AmbientPlayer, player)->character, frame_va);
    ambient_velocity_take(effects_va, per_second);
    ambient_touched_push(effects_va, frame_va);
    const float speed = ambient_wind_take(effects_va, GUEST(const AmbientPlayer, player)->character, per_second, frame_va);
    ambient_look_take(frame_va);
    const uint32_t least = ambient_shown_step(effects_va, dt, speed, frame_va, &least_score);
    const uint32_t most = ambient_waiting_choose(effects_va, frame_va, &most_score);
    ambient_exchange(effects_va, least, least_score, most, most_score);
}

/* thiscall (dt, not read, held as a byte), ret 0xC; the original aligns its frame of 0x104 bytes and three saved registers to 16; no result. It pushes bodies
 * and steps, starts and deletes effects: draw_writes_decline. */
void draw_glue_ambient_effects_step(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x110u;
    const float dt = *GUEST(const float, entry + 4u);
    const bool is_held = (guest_arg(2) & 0xFFu) != 0;
    g_esp = frame;
    ambient_effects_step(g_ecx, dt, is_held, frame);
    g_esp = entry;
    guest_return(12);
}


/* ---- the graphics object's own work with Direct3D ----
 *
 * The routines from 0x001D7E40 to 0x001EB40F are the Xbox's Direct3D library, called by address; what each is given
 * is its public interface. */
#define D3D_OPEN_VA               0x001D7E40u  /* Direct3DCreate8 (version) */
#define D3D_MODE_COUNT_VA         0x001D7E50u  /* (adapter) */
#define D3D_MODE_VA               0x001D7EF0u  /* (adapter, number, out) */
#define D3D_PUSH_BUFFER_SIZE_VA   0x001D8050u  /* (bytes, bytes between kick-offs) */
#define D3D_CREATE_DEVICE_VA      0x001D8070u  /* (adapter, type, window, behaviour, parameters, out) */
#define D3D_SET_SIMPLE_STATE_VA   0x001D8150u  /* registers: the graphics chip's method, value */
#define D3D_SET_CULL_MODE_VA      0x001D8520u  /* these: (value) */
#define D3D_SET_FILL_MODE_VA      0x001D8840u
#define D3D_SET_TWO_SIDED_VA      0x001D88F0u
#define D3D_SET_DEPTH_TEST_VA     0x001D93A0u
#define D3D_SET_STENCIL_TEST_VA   0x001D9430u
#define D3D_SET_STENCIL_FAIL_VA   0x001D94D0u
#define D3D_SET_MULTISAMPLE_MODE_VA 0x001D96B0u
#define D3D_CREATE_VERTEX_SHADER_VA 0x001D9D30u  /* (declaration, program, out, usage) */
#define D3D_SET_CONSTANT_1_VA     0x001D9E70u  /* registers: register, four floats */
#define D3D_SET_STREAM_VA         0x001DA0A0u  /* (stream, buffer, stride) */
#define D3D_SET_VERTEX_SHADER_VA  0x001DA4A0u  /* (shader) */
#define D3D_WAIT_FOR_IDLE_VA      0x001DA870u  /* () */
#define D3D_SAVED_PICTURE_VA      0x001DA920u  /* () -> the picture the program before left on the screen, or 0 */
#define D3D_RESET_VA              0x001DAB20u  /* (parameters) */
#define D3D_SET_TARGET_VA         0x001DABD0u  /* (colour surface, depth surface) */
#define D3D_SET_VIEWPORT_VA       0x001DAEE0u  /* (viewport) */
#define D3D_SET_TEXTURE_VA        0x001DB110u  /* (stage, texture) */
#define D3D_SET_INDICES_VA        0x001DB2C0u  /* (buffer, first vertex) */
#define D3D_CREATE_TEXTURE_VA     0x001DC7D0u  /* (width, height, depth, levels, usage, format, kind) */
#define D3D_TEXTURE_LOCK_VA       0x001DC8D0u  /* (texture, level, out, rectangle, flags) */
#define D3D_CLEAR_VA              0x001DC900u  /* (count, rectangles, what, colour, depth, stencil) */
#define D3D_CREATE_PIXEL_SHADER_VA 0x001DCCF0u /* (definition, out) */
#define D3D_SET_PIXEL_SHADER_VA   0x001DCD60u  /* (shader) */
#define D3D_RELEASE_VA            0x001DD3E0u  /* (resource) */
#define D3D_SURFACE_DESCRIBE_VA   0x001DD5F0u  /* (surface, out) */
#define D3D_SURFACE_LOCK_VA       0x001DD610u  /* (surface, out, rectangle, flags) */
#define D3D_CREATE_INDICES_VA     0x001DD630u  /* (bytes) */
#define D3D_CREATE_VERTICES_VA    0x001DD670u  /* (bytes) */
#define D3D_DRAW_VERTICES_VA      0x001DD7D0u  /* (kind, count, vertices, stride) */
#define D3D_TEXTURE_HEADER_VA     0x001EB3E5u  /* XGSetTextureHeader, nine arguments */
#define XBOX_VIDEO_STANDARD_VA    0x00142EB9u  /* () */
#define XBOX_VIDEO_FLAGS_VA       0x00142EE2u  /* () */
#define BYTES_FILL_VA             0x000D51D0u  /* registers: memory, byte; (bytes) */
#define DEPTH_CLEAR_1_BITS        0x3F800000u  /* 1.0f, given as its bits */
enum { STENCIL_CLEAR = 0x80, CLEAR_DEPTH_STENCIL = 3, CLEAR_STENCIL_ONLY = 2, CLEAR_COLOUR = 0xF0, D3D_STAGES = 4 };

static uint32_t d3d_0(uint32_t va) { return guest_thiscall(va, 0, 0, NULL); }
static uint32_t d3d_1(uint32_t va, uint32_t a) { return guest_thiscall(va, 0, 1, &a); }
static uint32_t d3d_2(uint32_t va, uint32_t a, uint32_t b)
{
    const uint32_t args[2] = { a, b };
    return guest_thiscall(va, 0, 2, args);
}

/* The library's own copies of the states it was given, which its inlined setters write themselves. A state of a
 * texture stage, and a "late" render state, only counts once a bit of `changed` says so. */
#define D3D_STATES_VA             0x001E84C8u
typedef struct {
    uint32_t wrap_u, wrap_v, wrap_w;             /* 1: repeat, 3: clamp */
    uint32_t enlarge, shrink, between_levels;    /* 0: none, 2: linear */
    uint32_t level_bias;                         /* +0x18  a float's bits */
    uint32_t unknown_0x1C[25];
} D3DStageStates;
_Static_assert(sizeof(D3DStageStates) == 0x80, "D3DStageStates size");
typedef struct {
    uint32_t       changed;                      /* bit n: texture stage n; the others are the late states' */
    uint32_t       unknown_0x04;
    D3DStageStates stages[D3D_STAGES];           /* +0x08 */
    uint32_t       render[120];                  /* +0x208  by the state's number */
} D3DStates;
_Static_assert(offsetof(D3DStates, render) == 0x208, "D3DStates layout");
enum { STAGE_WRAPS = 1, STAGE_CLAMPS = 3, D3D_FILTER_NONE = 0, D3D_FILTER_LINEAR = 2, D3D_ALL_STAGES = 0xF };
enum {      /* numbers of render states, with the methods that go with them */
    D3D_STATE_DEPTH_FUNCTION = 57,   D3D_METHOD_DEPTH_FUNCTION = 0x40354,
    D3D_STATE_ALPHA_FUNCTION = 58,   D3D_METHOD_ALPHA_FUNCTION = 0x4033C,
    D3D_STATE_BLEND = 59,            D3D_METHOD_BLEND = 0x40304,
    D3D_STATE_ALPHA_TEST = 60,       D3D_METHOD_ALPHA_TEST = 0x40300,
    D3D_STATE_ALPHA_REFERENCE = 61,  D3D_METHOD_ALPHA_REFERENCE = 0x40340,
    D3D_STATE_BLEND_SOURCE = 62,     D3D_METHOD_BLEND_SOURCE = 0x40344,
    D3D_STATE_BLEND_TARGET = 63,     D3D_METHOD_BLEND_TARGET = 0x40348,
    D3D_STATE_DEPTH_WRITE = 64,      D3D_METHOD_DEPTH_WRITE = 0x4035C,
    D3D_STATE_DITHER = 65,           D3D_METHOD_DITHER = 0x40310,
    D3D_STATE_SHADE_MODE = 66,       D3D_METHOD_SHADE_MODE = 0x4037C,
    D3D_STATE_COLOUR_WRITE = 67,     D3D_METHOD_COLOUR_WRITE = 0x40358,
    D3D_STATE_STENCIL_PASS = 69,     D3D_METHOD_STENCIL_PASS = 0x40378,
    D3D_STATE_STENCIL_FUNCTION = 70, D3D_METHOD_STENCIL_FUNCTION = 0x40364,
    D3D_STATE_STENCIL_REFERENCE = 71, D3D_METHOD_STENCIL_REFERENCE = 0x40368,
    D3D_STATE_BLEND_OPERATION = 74,  D3D_METHOD_BLEND_OPERATION = 0x40350,
    D3D_STATE_DEPTH_CLIP = 82,       D3D_METHOD_DEPTH_CLIP = 0x41D78,
    LATE_STATE_93 = 93, LATE_STATE_102 = 102, LATE_STATE_103 = 103, LATE_STATE_119 = 119,
    LATE_STATES_CHANGED = 0x3300,
};
/* values, as the graphics chip takes them */
enum { D3D_TEST_LESS_EQUAL = 0x203, D3D_TEST_GREATER = 0x204, D3D_TEST_NOT_EQUAL = 0x205, D3D_SHADE_SMOOTH = 0x1D01, D3D_FILL_SOLID = 0x1B02,
       D3D_CULL_CLOCKWISE = 0x901, BLEND_ADD_SIGNED = 0xF006, STENCIL_KEEP = 0x1E00, DEPTH_CLIP_NORMAL = 1,
       DEPTH_CLIP_CLAMP = 0x10, D3D_WRITE_ALL_COLOURS = 0x1010101, D3D_WRITE_BLUE_ONLY = 1 };

static D3DStates *d3d_states(void) { return GUEST(D3DStates, D3D_STATES_VA); }

static void d3d_state_set(int state, uint32_t method, uint32_t value)
{
    guest_call(D3D_SET_SIMPLE_STATE_VA, method, value, 0, NULL);
    d3d_states()->render[state] = value;
}

/* The rest of the graphics object (SharedCamera, SpriteBuffers and StripBuffers are other parts of it). */
typedef struct {
    int32_t  width, height;      /* +0x00 */
    uint32_t format, count;
    uint32_t multisample, swap_effect, window, windowed;    /* +0x10 */
    uint32_t has_depth, depth_format, flags, refresh;       /* +0x20 */
    uint32_t interval;           /* +0x30 */
    uint32_t surfaces[4];
} D3DPresentParameters;
_Static_assert(sizeof(D3DPresentParameters) == 0x44, "D3DPresentParameters size");
typedef struct { uint32_t common, data, lock, format, size; } D3DTextureHeader;
typedef struct {
    uint8_t  unknown_0x000[0x228];
    int32_t  width, height, height_again;        /* +0x228 */
    uint8_t  unknown_0x234[0x290 - 0x234];
    uint32_t library, device;                    /* +0x290 */
    D3DPresentParameters present;                /* +0x298 */
    D3DTextureHeader colour_as_texture;          /* +0x2DC */
    D3DTextureHeader depth_as_texture;           /* +0x2F0 */
    uint32_t colour_surface, depth_surface;      /* +0x304 */
    uint32_t shadow_surface[5];                  /* +0x30C  a surface header, what the shadow volumes are drawn into */
    uint8_t  unknown_0x320[0x444 - 0x320];
    uint32_t cull_mode;                          /* +0x444 */
    uint32_t unknown_0x448;
    float    depth_scale;                        /* +0x44C */
    uint8_t  unknown_0x450[0x484 - 0x450];
    uint32_t kept_picture;                       /* +0x484  a texture, or 0 */
} GraphicsScreen;
_Static_assert(offsetof(GraphicsScreen, library) == 0x290, "GraphicsScreen layout");
_Static_assert(offsetof(GraphicsScreen, present) == 0x298, "GraphicsScreen layout");
_Static_assert(offsetof(GraphicsScreen, depth_as_texture) == 0x2F0, "GraphicsScreen layout");
_Static_assert(offsetof(GraphicsScreen, shadow_surface) == 0x30C, "GraphicsScreen layout");
_Static_assert(offsetof(GraphicsScreen, cull_mode) == 0x444, "GraphicsScreen layout");
_Static_assert(offsetof(GraphicsScreen, depth_scale) == 0x44C, "GraphicsScreen layout");
_Static_assert(offsetof(GraphicsScreen, kept_picture) == 0x484, "GraphicsScreen layout");
#define SCREEN_FIELD(self, field) ((self) + (uint32_t)offsetof(GraphicsScreen, field))

static void d3d_clear(uint32_t count, uint32_t rectangles, uint32_t what, uint32_t colour)
{
    const uint32_t args[6] = { count, rectangles, what, colour, DEPTH_CLEAR_1_BITS, STENCIL_CLEAR };
    guest_thiscall(D3D_CLEAR_VA, 0, 6, args);
}

/* 0x000E0300: clear the picture (with the object's colour), the depth and stencil, or both; all, or one rectangle. */
enum { SCREEN_CLEAR_COLOUR = 1, SCREEN_CLEAR_DEPTH = 2 };
static void screen_clear(const SharedCamera *graphics, uint8_t what, uint32_t rectangle)
{
    const uint8_t *colour = graphics->clear_colour;
    uint32_t parts = 0;
    if (what & SCREEN_CLEAR_COLOUR)
        parts |= CLEAR_COLOUR;
    if (what & SCREEN_CLEAR_DEPTH)
        parts |= CLEAR_DEPTH_STENCIL;
    d3d_clear(rectangle ? 1 : 0, rectangle, parts,
              0xFF000000u | (uint32_t)colour[0] << 16 | (uint32_t)colour[1] << 8 | colour[2]);
}

/* thiscall (what: a byte, rectangle); ret 8; one saved register; the callers read no result. Everything below here
 * down to 0x000EC4E0 gives commands to the graphics chip: draw_writes_decline. */
void draw_glue_screen_clear(void)
{
    const uint32_t entry = g_esp, what = guest_arg(0), rectangle = guest_arg(1);
    g_esp = entry - 4u;
    screen_clear(GUEST(const SharedCamera, g_ecx), (uint8_t)what, rectangle);
    g_esp = entry;
    guest_return(8);
}

/* 0x000E0370: let go of every buffer, texture and shader the device was told to use. Stream 1 is told twice. */
static void device_unbind(void)
{
    static const uint32_t streams[] = { 0, 1, 1, 2, 3, 4 };
    for (unsigned i = 0; i < sizeof streams / sizeof streams[0]; i++) {
        const uint32_t args[3] = { streams[i], 0, 0 };
        guest_thiscall(D3D_SET_STREAM_VA, 0, 3, args);
    }
    d3d_2(D3D_SET_INDICES_VA, 0, 0);
    d3d_1(D3D_SET_VERTEX_SHADER_VA, 0);
    d3d_1(D3D_SET_PIXEL_SHADER_VA, 0);
    for (uint32_t stage = 0; stage < D3D_STAGES; stage++)
        d3d_2(D3D_SET_TEXTURE_VA, stage, 0);
}

/* no arguments; plain ret; one saved register; no result */
void draw_glue_device_unbind(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    device_unbind();
    g_esp = entry;
    guest_return(0);
}

/* 0x000E03F0: use a viewport, and tell the vertex programs how to get from clip space to its pixels: constant 2 is
 * the scale, constant 1 the centre, half a pixel on. */
#define UNSIGNED_WRAP_VA          0x0022A3D8u  /* 4294967296.0f */
typedef struct { uint32_t x, y, width, height; } D3DViewport;     /* a depth range follows */
typedef struct { float scale[4], centre[4]; } ViewportConstants;               /* the original's locals */
enum { VIEWPORT_SCALE_CONSTANT = 2, VIEWPORT_CENTRE_CONSTANT = 1 };

/* an unsigned word on the x87, which only loads signed ones */
static double x87_unsigned(uint32_t value)
{
    const double loaded = (double)(int32_t)value;
    return (int32_t)value < 0 ? x87_add(loaded, *GUEST(const float, UNSIGNED_WRAP_VA)) : loaded;
}

static void screen_viewport_set(GraphicsScreen *graphics, uint32_t viewport_va, float depth_scale, uint32_t locals_va)
{
    const D3DViewport *viewport = GUEST(const D3DViewport, viewport_va);
    ViewportConstants *constants = GUEST(ViewportConstants, locals_va);
    const float half = *GUEST(const float, GAME_FLOAT_HALF_VA);

    graphics->depth_scale = depth_scale;
    const double half_width = x87_mul(x87_unsigned(viewport->width), half);
    const double half_height = x87_mul(x87_unsigned(viewport->height), half);
    constants->scale[0] = (float)half_width;
    constants->scale[1] = (float)-half_height;
    constants->scale[2] = depth_scale;
    constants->scale[3] = 0.0f;
    constants->centre[0] = (float)x87_add(x87_add(x87_unsigned(viewport->x), half_width), half);
    constants->centre[1] = (float)x87_add(x87_add(x87_unsigned(viewport->y), half_height), half);
    constants->centre[2] = 0.0f;
    constants->centre[3] = 0.0f;
    d3d_1(D3D_SET_VIEWPORT_VA, viewport_va);
    guest_call(D3D_SET_CONSTANT_1_VA, VIEWPORT_SCALE_CONSTANT, locals_va, 0, NULL);
    guest_call(D3D_SET_CONSTANT_1_VA, VIEWPORT_CENTRE_CONSTANT, locals_va + (uint32_t)offsetof(ViewportConstants, centre), 0, NULL);
}

/* thiscall (viewport, depth scale); ret 8; 0x20 bytes of locals; no result */
void draw_glue_screen_viewport_set(void)
{
    const uint32_t entry = g_esp, viewport = guest_arg(0);
    const float depth_scale = *GUEST(const float, entry + 8u);
    g_esp = entry - (uint32_t)sizeof(ViewportConstants);
    screen_viewport_set(GUEST(GraphicsScreen, g_ecx), viewport, depth_scale, g_esp);
    g_esp = entry;
    guest_return(8);
}

/* 0x000E0510 (slot +0x20 of the graphics object's vtable 0x00234118; the script's SetFrame): how many refreshes of
 * the screen a picture is shown for: 0 is at once; for more than 2 the device keeps what it had. */
#define PRESENT_AT_ONCE           0x80000001u
static void screen_frame_set(uint32_t self, int32_t refreshes)
{
    GUEST(SharedCamera, self)->frame_multiplier = refreshes;
    d3d_0(D3D_WAIT_FOR_IDLE_VA);
    switch (GUEST(const SharedCamera, self)->frame_multiplier) {
    case 0: GUEST(GraphicsScreen, self)->present.interval = PRESENT_AT_ONCE; break;
    case 1: GUEST(GraphicsScreen, self)->present.interval = 1; break;
    case 2: GUEST(GraphicsScreen, self)->present.interval = 2; break;
    default: break;
    }
    d3d_1(D3D_RESET_VA, SCREEN_FIELD(self, present));
}

/* thiscall (refreshes); ret 4; one saved register; the slot's caller (0x000E3BE0) reads no result */
void draw_glue_screen_frame_set(void)
{
    const uint32_t entry = g_esp;
    const int32_t refreshes = (int32_t)guest_arg(0);
    g_esp = entry - 4u;
    screen_frame_set(g_ecx, refreshes);
    g_esp = entry;
    guest_return(4);
}

/* 0x000E06F0: start Direct3D: a device for the television the console says it has. A picture the program before left
 * on the screen is kept, and shown until there is another. 0 if the library does not start. */
#define FRAME_ASPECT_4_3_VA       0x00229940u
#define SCREEN_ASPECT_16_9_VA     0x002340BCu
enum { TELEVISION_NTSC = 1, TELEVISION_NTSC_JAPAN = 2, TELEVISION_PAL = 3 };                 /* XGetVideoStandard */
enum { VIDEO_WIDESCREEN = 0x01, VIDEO_480P = 0x08, VIDEO_60HZ = 0x40 };                      /* XGetVideoFlags */
enum { STANDARD_PAL_50 = 0, STANDARD_PAL_60 = 1, STANDARD_NTSC = 2 };                        /* video_standard */
enum { PRESENT_WIDESCREEN = 0x10, PRESENT_PROGRESSIVE = 0x40, PUSH_BUFFER_BYTES = 0x200000, KICK_OFF_BYTES = 0x10000,
       PICTURE_WIDTH = 640, PICTURE_HEIGHT = 480, PICTURE_FORMAT = 0x1E, DEPTH_FORMAT = 0x2A, DEVICE_HARDWARE = 1,
       DEVICE_HARDWARE_VERTICES = 0x40, REFRESH_50 = 50, REFRESH_60_MORE = 10 };
typedef struct {
    uint8_t  unknown_0x00[0x4C];
    uint32_t keep_front_buffer;  /* +0x4C  () -> al */
    uint32_t release_front_buffer;               /* +0x50  () */
    uint32_t enable_back_buffer; /* +0x54  () */
} ScreenClass;
_Static_assert(offsetof(ScreenClass, enable_back_buffer) == 0x54, "ScreenClass layout");

static void screen_be_480_lines(SharedCamera *camera, GraphicsScreen *screen, uint32_t standard)
{
    camera->video_standard = standard;
    screen->width = PICTURE_WIDTH;
    screen->height = PICTURE_HEIGHT;
    screen->height_again = PICTURE_HEIGHT;
}

static void screen_be_anamorphic(SharedCamera *camera)
{
    camera->frame_aspect = *GUEST(const float, FRAME_ASPECT_4_3_VA);
    camera->screen_aspect = *GUEST(const float, SCREEN_ASPECT_16_9_VA);
    camera->screen_ratio = SCREEN_ANAMORPHIC;
}

/* What the console's settings say; for a standard it does not know, everything stays as it was. */
static void screen_television_ask(SharedCamera *camera, GraphicsScreen *screen)
{
    const uint32_t flags = d3d_0(XBOX_VIDEO_FLAGS_VA), television = d3d_0(XBOX_VIDEO_STANDARD_VA);
    if (television == TELEVISION_NTSC || television == TELEVISION_NTSC_JAPAN) {
        screen_be_480_lines(camera, screen, STANDARD_NTSC);
        if (flags & VIDEO_480P) {
            screen->present.flags |= PRESENT_PROGRESSIVE;
            if (flags & VIDEO_WIDESCREEN)
                screen->present.flags |= PRESENT_WIDESCREEN;
        }
        if (flags & VIDEO_WIDESCREEN)
            screen_be_anamorphic(camera);
    } else if (television == TELEVISION_PAL) {
        screen_be_480_lines(camera, screen, STANDARD_PAL_50);
        if (flags & VIDEO_WIDESCREEN)
            screen_be_anamorphic(camera);
        if (flags & VIDEO_60HZ)
            camera->video_standard = STANDARD_PAL_60;
    }
}

static uint32_t screen_device_create(uint32_t self, uint32_t mode_va)
{
    SharedCamera *camera = GUEST(SharedCamera, self);
    GraphicsScreen *screen = GUEST(GraphicsScreen, self);
    D3DPresentParameters *present = &screen->present;
    const uint32_t present_va = SCREEN_FIELD(self, present), present_bytes = (uint32_t)sizeof *present;

    screen->library = d3d_1(D3D_OPEN_VA, 0);
    if (!screen->library)
        return 0;
    d3d_2(D3D_PUSH_BUFFER_SIZE_VA, PUSH_BUFFER_BYTES, KICK_OFF_BYTES);
    const int32_t modes = (int32_t)d3d_1(D3D_MODE_COUNT_VA, 0);
    for (int32_t i = 0; i < modes; i++) {        /* what they are is not looked at */
        const uint32_t args[3] = { 0, (uint32_t)i, mode_va };
        guest_thiscall(D3D_MODE_VA, 0, 3, args);
    }
    guest_call(BYTES_FILL_VA, present_va, 0, 1, &present_bytes);
    screen_television_ask(camera, screen);
    present->width = screen->width;
    present->height = screen->height;
    present->format = PICTURE_FORMAT;
    present->refresh = REFRESH_50 + (camera->video_standard ? REFRESH_60_MORE : 0);
    present->count = 1;
    present->has_depth = 1;
    present->depth_format = DEPTH_FORMAT;
    present->interval = PRESENT_AT_ONCE;
    camera->frame_multiplier = 1;
    present->swap_effect = 1;
    const uint32_t args[6] = { 0, DEVICE_HARDWARE, 0, DEVICE_HARDWARE_VERTICES, present_va, SCREEN_FIELD(self, device) };
    guest_thiscall(D3D_CREATE_DEVICE_VA, 0, 6, args);
    if (guest_thiscall(GUEST(const ScreenClass, GUEST_U32(self))->keep_front_buffer, self, 0, NULL) & 0xFFu)
        guest_thiscall(GUEST(const ScreenClass, GUEST_U32(self))->enable_back_buffer, self, 0, NULL);
    return 1;
}

/* thiscall (not used); ret 4; five words of locals, four saved registers; eax: its one caller (0x000E0D40) tests it.
 * Runs once, before anything is drawn. */
void draw_glue_screen_device_create(void)
{
    const uint32_t entry = g_esp;
    uint32_t made;
    g_esp = entry - 0x24u;
    made = screen_device_create(g_ecx, entry - 0x14u);
    g_esp = entry;
    g_eax = made;
    guest_return(4);
}

/* 0x000E08E0 (slot +0x4C; the script's KeepFrontBuffer): copy the picture that is on the screen into a texture, with
 * a black edge one pixel wide. False if there is none, or no memory. */
#define PIXEL_BLACK               0xFF000000u
enum { TEXTURE_KIND_FLAT = 3 };
typedef struct { int32_t pitch; uint32_t pixels; } D3DLocked;
typedef struct { D3DLocked texture, picture; } KeepLocals;    /* the last of the original's locals */

static bool screen_picture_keep(GraphicsScreen *screen, uint32_t locals_va)
{
    const uint32_t to_va = locals_va + (uint32_t)offsetof(KeepLocals, texture);
    const uint32_t from_va = locals_va + (uint32_t)offsetof(KeepLocals, picture);

    d3d_0(D3D_WAIT_FOR_IDLE_VA);
    screen->kept_picture = 0;
    const uint32_t picture = d3d_0(D3D_SAVED_PICTURE_VA);
    if (!picture)
        return false;
    if (!screen->kept_picture) {
        const uint32_t args[7] = { (uint32_t)screen->width, (uint32_t)screen->height, 1, 1, 0, PICTURE_FORMAT, TEXTURE_KIND_FLAT };
        screen->kept_picture = guest_thiscall(D3D_CREATE_TEXTURE_VA, 0, 7, args);
        if (!screen->kept_picture)
            return false;
    }
    const uint32_t lock_picture[4] = { picture, from_va, 0, 0 };
    guest_thiscall(D3D_SURFACE_LOCK_VA, 0, 4, lock_picture);
    const uint32_t lock_texture[5] = { screen->kept_picture, 0, to_va, 0, 0 };
    guest_thiscall(D3D_TEXTURE_LOCK_VA, 0, 5, lock_texture);

    const D3DLocked from = *GUEST(const D3DLocked, from_va), to = *GUEST(const D3DLocked, to_va);
    const int32_t width = screen->width, height = screen->height;
    for (int32_t y = 0; y < height; y++) {
        const uint32_t *source = GUEST(const uint32_t, from.pixels) + (from.pitch * y >> 2);
        uint32_t *target = GUEST(uint32_t, to.pixels) + (to.pitch * y >> 2);
        for (int32_t x = 0; x < width; x++) {
            const bool edge = x == 0 || y == 0 || x == width - 1 || y == height - 1;
            target[x] = edge ? PIXEL_BLACK : source[x];
        }
    }
    return true;
}

/* thiscall, plain ret; seven words of locals and three or four saved registers; al, which 0x000E06F0 tests */
void draw_glue_screen_picture_keep(void)
{
    const uint32_t entry = g_esp;
    bool kept;
    g_esp = entry - 0x28u;
    kept = screen_picture_keep(GUEST(GraphicsScreen, g_ecx), entry - (uint32_t)sizeof(KeepLocals));
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (kept ? 1u : 0u);
    guest_return(0);
}

/* 0x000E09F0 (slot +0x50; the script's ReleaseFrontBuffer): that texture is done with. */
static void screen_picture_release(GraphicsScreen *screen)
{
    d3d_0(D3D_WAIT_FOR_IDLE_VA);
    if (screen->kept_picture) {
        d3d_1(D3D_RELEASE_VA, screen->kept_picture);
        screen->kept_picture = 0;
    }
}

/* thiscall, plain ret; one saved register; no result: what is left in eax differs between its two ways out */
void draw_glue_screen_picture_release(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    screen_picture_release(GUEST(GraphicsScreen, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* 0x000E0A40 (slot +0x00): begin a picture: the view of this frame's camera, the buffers this frame writes, headers
 * to read the picture and its depth as textures, and the projection matrix. */
#define SCREEN_CAMERA_BEGIN_VA    0x000E9920u  /* thiscall (): the view matrix and what follows from it */
#define SCREEN_BUFFERS_BEGIN_VA   0x000E8FF0u  /* thiscall (): locks the strips' and the sprites' buffers */
#define PICTURE_BEGIN_ALSO_VA     0x00283738u  /* -> an object whose method +0x04 is told; which is not known */
#define MAT4_SET_IDENTITY_VA      0x000D60A0u  /* thiscall */
enum { DEPTH_AS_TEXTURE_FORMAT = 0x12 };
typedef struct { uint32_t format, type, usage, size, multisample, width, height; } D3DSurfaceDescription;
_Static_assert(sizeof(D3DSurfaceDescription) == 0x1C, "D3DSurfaceDescription size");
typedef struct { uint32_t unknown_0x00, begin; } PictureBeginClass;            /* +0x04  () */

/* `format`: 0 for the surface's own. */
static void surface_as_texture(uint32_t surface, uint32_t header, uint32_t format, uint32_t description_va)
{
    const D3DSurfaceDescription *is = GUEST(const D3DSurfaceDescription, description_va);
    d3d_2(D3D_SURFACE_DESCRIBE_VA, surface, description_va);
    const uint32_t args[9] = { is->width, is->height, 1, 0, format ? format : is->format, 0, header,
                               GUEST(const D3DTextureHeader, surface)->data, is->width * 4u };
    guest_thiscall(D3D_TEXTURE_HEADER_VA, 0, 9, args);
}

static void screen_picture_begin(uint32_t self, uint32_t description_va)
{
    SharedCamera *camera = GUEST(SharedCamera, self);
    GraphicsScreen *screen = GUEST(GraphicsScreen, self);
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);

    render_queue()->group = 1;
    guest_thiscall(SCREEN_CAMERA_BEGIN_VA, self, 0, NULL);
    guest_thiscall(SCREEN_BUFFERS_BEGIN_VA, self, 0, NULL);
    const uint32_t also = GUEST_U32(PICTURE_BEGIN_ALSO_VA);
    guest_thiscall(GUEST(const PictureBeginClass, GUEST_U32(also))->begin, also, 0, NULL);
    surface_as_texture(screen->colour_surface, SCREEN_FIELD(self, colour_as_texture), 0, description_va);
    surface_as_texture(screen->depth_surface, SCREEN_FIELD(self, depth_as_texture), DEPTH_AS_TEXTURE_FORMAT, description_va);

    const float depth = camera->far_z / (camera->far_z - camera->near_z);
    const float scale_x = one / camera->half_width, scale_y = one / camera->half_height;
    guest_thiscall(MAT4_SET_IDENTITY_VA, self + (uint32_t)offsetof(SharedCamera, projection), 0, NULL);
    camera->projection.m[0][0] = 0.0f - scale_x;
    camera->projection.m[1][1] = scale_y;
    camera->projection.m[2][2] = depth;
    camera->projection.m[3][2] = 0.0f - camera->near_z * depth;
    camera->projection.m[2][3] = one;
    camera->projection.m[3][3] = 0.0f;
    screen->cull_mode = D3D_CULL_CLOCKWISE;
}

/* thiscall, plain ret; ten words of locals (the last seven are the description) and two saved registers; its last
 * call leaves no result */
void draw_glue_screen_picture_begin(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x30u;
    screen_picture_begin(g_ecx, entry - (uint32_t)sizeof(D3DSurfaceDescription));
    g_esp = entry;
    guest_return(0);
}

/* 0x000E5870: make the eleven pixel shaders. */
typedef struct { uint32_t definition, shader; } PixelShaderPlace;
#define SHADOW_PIXEL_SHADER_VA    0x0027DF24u
static void pixel_shaders_create(void)
{
    static const PixelShaderPlace place[] = {
        { 0x00250FA8u, 0x0027DF00u }, { 0x00251098u, 0x0027DEFCu }, { 0x00251188u, 0x0027DF04u },
        { 0x00251278u, 0x0027DF08u }, { 0x00251368u, 0x0027DF0Cu }, { 0x00251458u, 0x0027DF10u },
        { 0x00251548u, 0x0027DF14u }, { 0x00251638u, 0x0027DF1Cu }, { 0x00251728u, SHADOW_PIXEL_SHADER_VA },
        { 0x00251818u, 0x0027DF18u }, { 0x00251908u, 0x0027DF20u },
    };
    for (unsigned i = 0; i < sizeof place / sizeof place[0]; i++)
        d3d_2(D3D_CREATE_PIXEL_SHADER_VA, place[i].definition, place[i].shader);
}

/* no arguments; plain ret; no result. It allocates in the library's own heap. */
void draw_glue_pixel_shaders_create(void)
{
    pixel_shaders_create();
    guest_return(0);
}

/* 0x000E86A0 and 0x000EC360: make one vertex shader each, of the declaration given as the words the library reads:
 * for each stream its number, then where each part of a vertex goes and what it is. */
#define PLANTS_PROGRAM_VA         0x00251B98u
#define FLAT_PROGRAM_VA           0x00251D70u  /* what it draws is not known: its own shader is at 0x0028382C */
#define SHADER_FLAT_VA            0x0028382Cu
#define VERTEX_STREAM_0           0x20000000u
#define VERTEX_PART(place, type)  (0x40000000u | (uint32_t)(type) << 16 | (place))
#define VERTEX_END                0xFFFFFFFFu
enum { VERTEX_2_FLOATS = 0x22, VERTEX_3_FLOATS = 0x32, VERTEX_4_FLOATS = 0x42, VERTEX_COLOUR = 0x40 };

static void vertex_shader_create(uint32_t declaration, uint32_t program, uint32_t shader)
{
    const uint32_t args[4] = { declaration, program, shader, 0 };
    guest_thiscall(D3D_CREATE_VERTEX_SHADER_VA, 0, 4, args);
}

/* both: no arguments; plain ret; the declaration is all of the frame; the caller (0x000E0590) reads no result */
void draw_glue_plants_shader_create(void)
{
    static const uint32_t declaration[4] = { VERTEX_STREAM_0, VERTEX_PART(0, VERTEX_3_FLOATS), VERTEX_PART(1, VERTEX_3_FLOATS), VERTEX_END };
    const uint32_t entry = g_esp;
    g_esp = entry - (uint32_t)sizeof declaration;
    memcpy(GUEST(uint32_t, g_esp), declaration, sizeof declaration);
    vertex_shader_create(g_esp, PLANTS_PROGRAM_VA, SHADER_PLANTS_VA);
    g_esp = entry;
    guest_return(0);
}

void draw_glue_flat_shader_create(void)
{
    static const uint32_t declaration[5] = { VERTEX_STREAM_0, VERTEX_PART(0, VERTEX_4_FLOATS), VERTEX_PART(1, VERTEX_2_FLOATS),
                                             VERTEX_PART(2, VERTEX_COLOUR), VERTEX_END };
    const uint32_t entry = g_esp;
    g_esp = entry - (uint32_t)sizeof declaration;
    memcpy(GUEST(uint32_t, g_esp), declaration, sizeof declaration);
    vertex_shader_create(g_esp, FLAT_PROGRAM_VA, SHADER_FLAT_VA);
    g_esp = entry;
    guest_return(0);
}

/* 0x000E6150: start the texture table (every number is free) and the states that everything is drawn with. */
#define TEXTURE_FREE_COUNT_VA     0x00251A28u  /* HANDLE_FREE_COUNT_VA, types/globals.h */
#define TEXTURE_FREE_STACK_VA     0x0027DF30u  /* int16_t[] */
#define TEXTURE_FLAG_VA           0x0027E730u  /* a byte after the stack; what it says is not known */
enum { ALPHA_REFERENCE_START = 0x40 };

static void d3d_stage_start(int stage, uint32_t wrap)
{
    D3DStageStates *states = &d3d_states()->stages[stage];
    states->wrap_u = wrap;
    states->wrap_v = wrap;
    states->enlarge = D3D_FILTER_LINEAR;
    states->shrink = D3D_FILTER_LINEAR;
    states->between_levels = D3D_FILTER_LINEAR;
}

static void textures_and_states_start(void)
{
    const int32_t count = *GUEST(const int32_t, TEXTURE_FREE_COUNT_VA);
    for (int16_t i = 0; i < count; i++)
        GUEST(int16_t, TEXTURE_FREE_STACK_VA)[i] = i;

    d3d_1(D3D_SET_CULL_MODE_VA, D3D_CULL_CLOCKWISE);
    d3d_1(D3D_SET_FILL_MODE_VA, D3D_FILL_SOLID);
    d3d_state_set(D3D_STATE_SHADE_MODE, D3D_METHOD_SHADE_MODE, D3D_SHADE_SMOOTH);
    d3d_state_set(D3D_STATE_DITHER, D3D_METHOD_DITHER, 1);
    d3d_1(D3D_SET_DEPTH_TEST_VA, 1);
    d3d_state_set(D3D_STATE_DEPTH_WRITE, D3D_METHOD_DEPTH_WRITE, 1);
    d3d_state_set(D3D_STATE_DEPTH_FUNCTION, D3D_METHOD_DEPTH_FUNCTION, D3D_TEST_LESS_EQUAL);
    D3DStates *states = d3d_states();
    states->render[LATE_STATE_102] = 0;
    states->render[LATE_STATE_103] = 1;
    states->render[LATE_STATE_93] = 0;
    states->render[LATE_STATE_119] = 1;
    states->changed |= LATE_STATES_CHANGED;
    d3d_state_set(D3D_STATE_ALPHA_REFERENCE, D3D_METHOD_ALPHA_REFERENCE, ALPHA_REFERENCE_START);
    d3d_state_set(D3D_STATE_ALPHA_FUNCTION, D3D_METHOD_ALPHA_FUNCTION, D3D_TEST_GREATER);
    d3d_stage_start(0, STAGE_WRAPS);
    d3d_stage_start(1, STAGE_CLAMPS);
    d3d_stage_start(2, STAGE_WRAPS);
    d3d_stage_start(3, STAGE_WRAPS);
    states->changed |= D3D_ALL_STAGES;
    *GUEST(uint8_t, TEXTURE_FLAG_VA) = 0;
}

/* no arguments; plain ret; one saved register; no result */
void draw_glue_textures_and_states_start(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    textures_and_states_start();
    g_esp = entry;
    guest_return(0);
}

/* 0x000E6610: make a material the one that is drawn with: its four textures, each with its own mipmap bias, and then
 * the rest of it (0x000E5C00). A number marked 0x4000 is a texture made while the game runs: no mipmaps, and nothing
 * is known of it but the texture. */
#define MATERIAL_APPLY_REST_VA    0x000E5C00u  /* thiscall () */
#define TEXTURE_TABLE_VA          0x0027E73Cu  /* HANDLE_TABLE_VA, types/globals.h */
enum { TEXTURE_MADE_HERE = 0x4000, TEXTURE_NO_MIPMAPS = 1 };
typedef struct { uint32_t uses, source, texture, resource, unknown_0x10; } TextureEntry;
_Static_assert(sizeof(TextureEntry) == 20, "TextureEntry size");
typedef struct { uint32_t format, levels; uint8_t unknown_0x08[0x1C]; uint32_t level_bias; } TextureLevels;   /* +0x24 */
_Static_assert(offsetof(TextureLevels, level_bias) == 0x24, "TextureLevels layout");
typedef struct { uint8_t unknown_0x00[0x6C]; int32_t textures[D3D_STAGES]; } MaterialTextures;                 /* +0x6C */
_Static_assert(offsetof(MaterialTextures, textures) == offsetof(RenderMaterial, texture), "MaterialTextures layout");

static void material_apply(uint32_t material_va)
{
    for (uint32_t stage = 0; stage < D3D_STAGES; stage++) {
        const int32_t number = GUEST(const MaterialTextures, material_va)->textures[stage];
        const int32_t place = number & ~TEXTURE_MADE_HERE;
        D3DStageStates *states = &d3d_states()->stages[stage];
        uint32_t between_levels = D3D_FILTER_NONE;
        if (place < 0) {
            d3d_2(D3D_SET_TEXTURE_VA, stage, 0);
        } else {
            const TextureEntry *entry = &GUEST(const TextureEntry, TEXTURE_TABLE_VA)[place];
            if (entry->resource)
                guest_thiscall(RESOURCE_TOUCH_VA, entry->resource, 0, NULL);
            d3d_2(D3D_SET_TEXTURE_VA, stage, entry->texture);
            if (!(number & TEXTURE_MADE_HERE)) {
                const TextureLevels *source = GUEST(const TextureLevels, entry->source);
                states->level_bias = source->level_bias;
                if (source->levels != TEXTURE_NO_MIPMAPS)
                    between_levels = D3D_FILTER_LINEAR;
            }
        }
        d3d_states()->changed |= 1u << stage;
        states->between_levels = between_levels;
    }
    guest_thiscall(MATERIAL_APPLY_REST_VA, material_va, 0, NULL);
}

/* thiscall, plain ret (the last call's, by a tail jump); two locals and four saved registers; no result */
void draw_glue_material_apply(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    material_apply(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000E8DB0: draw a rectangle of the screen at once, in one colour times whatever texture is set: two opposite
 * corners, and the same two in the texture. */
#define QUAD_DEPTH_VA             0x0022F250u  /* 0.9f */
#define QUAD_W_VA                 0x002262F8u  /* 0.1f */
enum { D3D_TRIANGLE_STRIP = 6, QUAD_CORNERS = 4 };
typedef struct { float x, y, z, w, u, v; uint8_t blue, green, red, alpha; } QuadVertex;
_Static_assert(sizeof(QuadVertex) == 0x1C, "QuadVertex size");

static void screen_quad_draw(const ViewVec2 *first, const ViewVec2 *last, const ViewVec2 *first_uv,
                             const ViewVec2 *last_uv, const float *colour, uint32_t vertices_va)
{
    QuadVertex *vertex = GUEST(QuadVertex, vertices_va);
    for (unsigned i = 0; i < QUAD_CORNERS; i++) {
        vertex[i].x = i & 1 ? last->x : first->x;
        vertex[i].y = i & 2 ? last->y : first->y;
        vertex[i].u = i & 1 ? last_uv->x : first_uv->x;
        vertex[i].v = i & 2 ? last_uv->y : first_uv->y;
    }
    const uint8_t red = (uint8_t)colour_channel(colour[0], COLOUR_CHANNEL_MAX_VA);
    const uint8_t green = (uint8_t)colour_channel(colour[1], COLOUR_CHANNEL_MAX_VA);
    const uint8_t blue = (uint8_t)colour_channel(colour[2], COLOUR_CHANNEL_MAX_VA);
    const uint8_t alpha = (uint8_t)colour_channel(colour[3], COLOUR_CHANNEL_MAX_VA);
    for (unsigned i = 0; i < QUAD_CORNERS; i++) {
        vertex[i].z = *GUEST(const float, QUAD_DEPTH_VA);
        vertex[i].w = *GUEST(const float, QUAD_W_VA);
        vertex[i].blue = blue;
        vertex[i].green = green;
        vertex[i].red = red;
        vertex[i].alpha = alpha;
    }
    d3d_1(D3D_SET_VERTEX_SHADER_VA, GUEST_U32(SHADER_SPRITE_VA));
    const uint32_t args[4] = { D3D_TRIANGLE_STRIP, QUAD_CORNERS, vertices_va, (uint32_t)sizeof(QuadVertex) };
    guest_thiscall(D3D_DRAW_VERTICES_VA, 0, 4, args);
}

/* five stack arguments; ret 0x14; one word and the four vertices in the frame, two saved registers; no result */
void draw_glue_screen_quad_draw(void)
{
    const uint32_t entry = g_esp;
    const ViewVec2 *first = GUEST(const ViewVec2, guest_arg(0)), *last = GUEST(const ViewVec2, guest_arg(1));
    const ViewVec2 *first_uv = GUEST(const ViewVec2, guest_arg(2)), *last_uv = GUEST(const ViewVec2, guest_arg(3));
    const float *colour = GUEST(const float, guest_arg(4));
    g_esp = entry - 0x7Cu;
    screen_quad_draw(first, last, first_uv, last_uv, colour, entry - QUAD_CORNERS * (uint32_t)sizeof(QuadVertex));
    g_esp = entry;
    guest_return(20);
}

/* 0x000E8F30: make the buffers of the strips and the sprites, two of each to write in turn, and the one list of
 * indices all sprites share: 0, 1, 2 and so on. */
enum { SPRITE_INDICES = 0xC00, STRIP_VERTICES_BYTES = 0x12000, SPRITE_VERTICES_BYTES = 0x15000, STRIP_INDICES_BYTES = 0x3000 };
static void screen_buffers_create(uint32_t self)
{
    SpriteBuffers *sprites = GUEST(SpriteBuffers, self);
    StripBuffers *strips = GUEST(StripBuffers, self);
    sprites->sprite_indices = d3d_1(D3D_CREATE_INDICES_VA, SPRITE_INDICES * (uint32_t)sizeof(uint16_t));
    for (int i = 0; i < 2; i++) {
        strips->vertices[i] = d3d_1(D3D_CREATE_VERTICES_VA, STRIP_VERTICES_BYTES);
        sprites->sprite_buffers[i] = d3d_1(D3D_CREATE_VERTICES_VA, SPRITE_VERTICES_BYTES);
        strips->indices[i] = d3d_1(D3D_CREATE_INDICES_VA, STRIP_INDICES_BYTES);
    }
    uint16_t *index = GUEST(uint16_t, GUEST(const D3DTextureHeader, sprites->sprite_indices)->data);
    for (uint16_t i = 0; i < SPRITE_INDICES; i++)
        index[i] = i;
}

/* thiscall, plain ret; three saved registers; no result: eax is the count */
void draw_glue_screen_buffers_create(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    screen_buffers_create(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000EA6C0: from here on the shadow volumes are drawn: into the surface whose header is at +0x30C, adding, both
 * sides of each triangle, with no texture and no depth cut off. */
enum { MULTISAMPLE_SHADOWS = 2 };
static void shadow_volumes_begin(void)
{
    d3d_clear(0, 0, CLEAR_STENCIL_ONLY, 0);
    const uint32_t graphics = GUEST_U32(CAMERA_GLOBAL_COPY_VA);
    d3d_2(D3D_SET_TARGET_VA, SCREEN_FIELD(graphics, shadow_surface), GUEST(const GraphicsScreen, graphics)->depth_surface);
    d3d_state_set(D3D_STATE_COLOUR_WRITE, D3D_METHOD_COLOUR_WRITE, D3D_WRITE_BLUE_ONLY);
    d3d_1(D3D_SET_MULTISAMPLE_MODE_VA, MULTISAMPLE_SHADOWS);
    d3d_state_set(D3D_STATE_DEPTH_FUNCTION, D3D_METHOD_DEPTH_FUNCTION, D3D_TEST_GREATER);
    d3d_1(D3D_SET_DEPTH_TEST_VA, 1);
    d3d_1(D3D_SET_STENCIL_TEST_VA, 0);
    d3d_state_set(D3D_STATE_ALPHA_TEST, D3D_METHOD_ALPHA_TEST, 0);
    d3d_state_set(D3D_STATE_BLEND, D3D_METHOD_BLEND, 1);
    d3d_state_set(D3D_STATE_BLEND_OPERATION, D3D_METHOD_BLEND_OPERATION, BLEND_ADD_SIGNED);
    d3d_state_set(D3D_STATE_BLEND_SOURCE, D3D_METHOD_BLEND_SOURCE, 1);
    d3d_state_set(D3D_STATE_BLEND_TARGET, D3D_METHOD_BLEND_TARGET, 1);
    d3d_2(D3D_SET_TEXTURE_VA, 0, 0);
    d3d_1(D3D_SET_PIXEL_SHADER_VA, GUEST_U32(SHADOW_PIXEL_SHADER_VA));
    d3d_1(D3D_SET_TWO_SIDED_VA, 1);
    d3d_1(D3D_SET_CULL_MODE_VA, 0);
    d3d_state_set(D3D_STATE_DEPTH_CLIP, D3D_METHOD_DEPTH_CLIP, DEPTH_CLIP_CLAMP);
}

/* 0x000EA7E0: they are drawn: back to the picture, and a stencil test that lets through what they marked. */
static void shadow_volumes_end(void)
{
    const GraphicsScreen *graphics = GUEST(const GraphicsScreen, GUEST_U32(CAMERA_GLOBAL_COPY_VA));
    d3d_2(D3D_SET_TARGET_VA, graphics->colour_surface, graphics->depth_surface);
    d3d_state_set(D3D_STATE_COLOUR_WRITE, D3D_METHOD_COLOUR_WRITE, D3D_WRITE_ALL_COLOURS);
    d3d_1(D3D_SET_MULTISAMPLE_MODE_VA, 0);
    d3d_state_set(D3D_STATE_DEPTH_CLIP, D3D_METHOD_DEPTH_CLIP, DEPTH_CLIP_NORMAL);
    d3d_state_set(D3D_STATE_DEPTH_FUNCTION, D3D_METHOD_DEPTH_FUNCTION, D3D_TEST_LESS_EQUAL);
    d3d_1(D3D_SET_TWO_SIDED_VA, 0);
    d3d_1(D3D_SET_STENCIL_TEST_VA, 1);
    d3d_state_set(D3D_STATE_STENCIL_REFERENCE, D3D_METHOD_STENCIL_REFERENCE, STENCIL_CLEAR);
    d3d_state_set(D3D_STATE_STENCIL_FUNCTION, D3D_METHOD_STENCIL_FUNCTION, D3D_TEST_NOT_EQUAL);
    d3d_1(D3D_SET_STENCIL_FAIL_VA, STENCIL_KEEP);
    d3d_state_set(D3D_STATE_STENCIL_PASS, D3D_METHOD_STENCIL_PASS, STENCIL_KEEP);
}

/* both: no arguments; plain ret; the callers read no result. The first saves one register. */
void draw_glue_shadow_volumes_begin(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    shadow_volumes_begin();
    g_esp = entry;
    guest_return(0);
}

void draw_glue_shadow_volumes_end(void) { shadow_volumes_end(); guest_return(0); }

/* 0x000EC4E0: fill the texture that turns a depth into how strongly an effect shows there: 0 at the two depths given,
 * 1 half way between them, along a parabola. The depth is what is in the depth buffer, 16 bits of it: its high byte
 * picks the column, its low byte (coarsely, in 64 steps) the row. */
#define DEPTH_TO_BUFFER_VA        0x000E0BB0u  /* thiscall (depth, out: two floats) */
#define DEPTH_BAND_SPLIT_VA       0x000EC3E0u  /* registers: out, out; (near, far, out, out) */
#define BITS_INTERLEAVE_VA        0x000E6720u  /* registers: x, y; (bits of x, bits of y) */
#define DEPTH_BAND_NEAREST_VA     0x00226E38u  /* 0.01f */
#define DEPTH_BAND_WIDTH_VA       0x00234D38u  /* 256.0f */
#define DEPTH_BAND_HEIGHT_VA      0x00234D34u  /* 64.0f */
#define DEPTH_BAND_ROW_VA         0x00234D30u  /* 1/63 */
#define DEPTH_BAND_COLUMN_VA      0x002342B4u  /* 1/255 */
#define DEPTH_BAND_STEEPEST_VA    0x00251E04u  /* 16.0f, in writable data */
enum { DEPTH_BAND_COLUMNS = 256, DEPTH_BAND_ROWS = 64 };
typedef struct { uint32_t vtable, unknown_0x04, texture; } DepthBand;                      /* +0x08 */

/* The last of the original's locals. */
typedef struct {
    float     low, low_slope;    /* +0x00  the nearer depth's low byte as 0 to 1, and how fast a row counts */
    uint32_t  unknown_0x08;
    float     high, high_slope;  /* +0x0C  the same of its high byte and a column, the slope a part of the steepest */
    uint32_t  unknown_0x14;
    uint32_t  farther[2], nearer[2];             /* +0x18  what 0x000E0BB0 makes of the depths */
    D3DLocked locked;            /* +0x28 */
} DepthBandLocals;
_Static_assert(offsetof(DepthBandLocals, high) == 0x0C, "DepthBandLocals layout");
_Static_assert(offsetof(DepthBandLocals, locked) == 0x28, "DepthBandLocals layout");
_Static_assert(sizeof(DepthBandLocals) == 0x30, "DepthBandLocals size");

/* the whole part of a size's base-2 logarithm, from its exponent */
static uint32_t depth_band_bits(float size) { return ((draw_float_bits(size) >> 23) & 0xFFu) - 0x7Fu; }

/* One pixel: 1 - (2 at - 1)^2, held between 0 and 1. */
static float depth_band_strength(const DepthBandLocals *locals, int32_t x, float row)
{
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    float at = (float)x * *GUEST(const float, DEPTH_BAND_COLUMN_VA) - locals->high;
    at = at * *GUEST(const float, DEPTH_BAND_STEEPEST_VA);
    at = at * locals->high_slope + row;
    at = (at - *GUEST(const float, GAME_FLOAT_HALF_VA)) * *GUEST(const float, TWO_VA);
    float strength = one - at * at;
    if (strength < 0.0f)
        strength = 0.0f;
    else if (strength > one)
        strength = one;
    return strength;
}

/* The original's two arguments are its variables too: `slot` 0 ends as the row, 1 as the last strength. */
static void depth_band_fill(const DepthBand *band, uint32_t slots_va, uint32_t locals_va)
{
#define BAND_LOCAL(field) (locals_va + (uint32_t)offsetof(DepthBandLocals, field))
    const DepthBandLocals *locals = GUEST(const DepthBandLocals, locals_va);
    float *slot = GUEST(float, slots_va);
    const float nearest = *GUEST(const float, DEPTH_BAND_NEAREST_VA), one = *GUEST(const float, GAME_FLOAT_1_VA);
    const uint32_t *slot_bits = GUEST(const uint32_t, slots_va);

    if (nearest >= slot[0])
        slot[0] = nearest;
    if (one >= slot[1])
        slot[1] = one;
    const uint32_t nearer[2] = { slot_bits[0], BAND_LOCAL(nearer) };
    guest_thiscall(DEPTH_TO_BUFFER_VA, GUEST_U32(CAMERA_GLOBAL_COPY_VA), 2, nearer);
    const uint32_t farther[2] = { slot_bits[1], BAND_LOCAL(farther) };
    guest_thiscall(DEPTH_TO_BUFFER_VA, GUEST_U32(CAMERA_GLOBAL_COPY_VA), 2, farther);
    const uint32_t split[4] = { locals->nearer[0], locals->farther[0], BAND_LOCAL(low), BAND_LOCAL(low_slope) };
    guest_call(DEPTH_BAND_SPLIT_VA, BAND_LOCAL(high), BAND_LOCAL(high_slope), 4, split);

    const uint32_t bits[2] = { depth_band_bits(*GUEST(const float, DEPTH_BAND_WIDTH_VA)),
                               depth_band_bits(*GUEST(const float, DEPTH_BAND_HEIGHT_VA)) };
    const uint32_t lock[5] = { band->texture, 0, BAND_LOCAL(locked), 0, 0 };
    guest_thiscall(D3D_TEXTURE_LOCK_VA, 0, 5, lock);
    const uint32_t pixels = locals->locked.pixels;
#undef BAND_LOCAL
    for (int32_t y = 0; y < DEPTH_BAND_ROWS; y++) {
        const float row = ((float)y * *GUEST(const float, DEPTH_BAND_ROW_VA) - locals->low) * locals->low_slope;
        for (int32_t x = 0; x < DEPTH_BAND_COLUMNS; x++) {
            const float strength = depth_band_strength(locals, x, row);
            slot[1] = strength;
            const uint8_t level = (uint8_t)colour_channel(strength, COLOUR_CHANNEL_MAX_VA);
            *GUEST(uint8_t, pixels + guest_call(BITS_INTERLEAVE_VA, (uint32_t)x, (uint32_t)y, 2, bits)) = level;
        }
    }
    GUEST_U32(slots_va) = DEPTH_BAND_ROWS;
}

/* thiscall (nearer depth, farther depth); ret 8; twelve words of locals and four saved registers; its one caller
 * (0x000EC6B0) reads no result */
void draw_glue_depth_band_fill(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x40u;
    depth_band_fill(GUEST(const DepthBand, g_ecx), entry + 4u, entry - (uint32_t)sizeof(DepthBandLocals));
    g_esp = entry;
    guest_return(8);
}

/* The two arguments and the texture, one level of a byte a pixel. Locking a texture the graphics chip may still be
 * using waits for it: declined, by the library's own test (0x001DD320, 0x001DF890). */
#define D3D_RESOURCE_IN_USE       0x00780000u
#define D3D_RESOURCE_KIND         0x00070000u
#define D3D_RESOURCE_IS_SURFACE   0x00050000u
#define GPU_MEMORY_BASE           0x80000000u
int draw_writes_depth_band_fill(GuestRange *out, int max)
{
    const D3DTextureHeader *texture = GUEST(const D3DTextureHeader, GUEST(const DepthBand, g_ecx)->texture);
    if ((texture->common & D3D_RESOURCE_IN_USE) || texture->lock || (texture->common & D3D_RESOURCE_KIND) == D3D_RESOURCE_IS_SURFACE)
        return -1;
    const int n = add_write_range(out, max, 0, g_esp + 4u, 2 * (uint32_t)sizeof(float));
    return add_write_range(out, max, n, texture->data | GPU_MEMORY_BASE, DEPTH_BAND_COLUMNS * DEPTH_BAND_ROWS);
}


/* ------------------------------------------------- the vertex programs */

/* What a vertex is made of, as Direct3D takes it: the stream, then each input register and how its
 * numbers are kept, then the end. */
#define DECLARE_STREAM(stream)       (0x20000000u | (stream))
#define DECLARE_FLOAT2(reg)          (0x40220000u | (reg))
#define DECLARE_FLOAT3(reg)          (0x40320000u | (reg))
#define DECLARE_NORMAL_SHORT3(reg)   (0x40310000u | (reg))
#define DECLARE_BYTE3(reg)           (0x40340000u | (reg))
#define DECLARE_COLOUR(reg)          (0x40400000u | (reg))
#define DECLARE_END                  0xFFFFFFFFu

#define VERTEX_SHADER_CREATE_VA   0x001D9D30u  /* D3DDevice_CreateVertexShader (declaration, program, handle *, usage) */
#define SHADER_WATER_VA           0x00283834u  /* what 0x000F4980 draws with */
#define SHADERS_EDA00_VA          0x00283838u  /* two: 0x000EDA00 draws with the second when the thing is lit */

/* One program: where its handle goes and where its code is in the image. */
typedef struct { uint32_t handle_va, program_va; } ShaderSource;

static void declaration_put(uint32_t declaration_va, const uint32_t *words, uint32_t count)
{
    memcpy(GUEST(uint32_t, declaration_va), words, count * sizeof(uint32_t));
}

static void vertex_shaders_create(uint32_t declaration_va, const ShaderSource *sources, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t arguments[4] = { declaration_va, sources[i].program_va, sources[i].handle_va, 0 };
        guest_call(VERTEX_SHADER_CREATE_VA, 0, 0, 4, arguments);
    }
}

/* the number'th handle of a table */
static uint32_t shader_slot(uint32_t table_va, uint32_t number) { return table_va + number * (uint32_t)sizeof(uint32_t); }

#define WORDS_OF(array) ((uint32_t)(sizeof(array) / sizeof((array)[0])))

/* 0x000ECA10: the vertex program of the ground. */
static void ground_shader_create(uint32_t declaration_va)
{
    static const uint32_t declaration[] = {
        DECLARE_STREAM(0), DECLARE_FLOAT3(0), DECLARE_FLOAT2(1), DECLARE_COLOUR(2), DECLARE_END,
    };
    static const ShaderSource source = { SHADER_GROUND_VA, 0x00251E20u };
    declaration_put(declaration_va, declaration, WORDS_OF(declaration));
    vertex_shaders_create(declaration_va, &source, 1);
}

/* 0x000ECCC0: the vertex program 0x000F4980 draws with. */
static void water_shader_create(uint32_t declaration_va)
{
    static const uint32_t declaration[] = {
        DECLARE_STREAM(0), DECLARE_FLOAT3(0), DECLARE_FLOAT2(1), DECLARE_COLOUR(2), DECLARE_FLOAT3(3), DECLARE_END,
    };
    static const ShaderSource source = { SHADER_WATER_VA, 0x00251EE0u };
    declaration_put(declaration_va, declaration, WORDS_OF(declaration));
    vertex_shaders_create(declaration_va, &source, 1);
}

/* 0x000ED880: the two vertex programs 0x000EDA00 draws with. */
static void shader_pair_create(uint32_t declaration_va)
{
    static const uint32_t declaration[] = {
        DECLARE_STREAM(0), DECLARE_FLOAT3(0), DECLARE_FLOAT3(1), DECLARE_FLOAT2(2), DECLARE_END,
    };
    const ShaderSource sources[] = {
        { shader_slot(SHADERS_EDA00_VA, 0), 0x00252140u },
        { shader_slot(SHADERS_EDA00_VA, 1), 0x00252338u },
    };
    declaration_put(declaration_va, declaration, WORDS_OF(declaration));
    vertex_shaders_create(declaration_va, sources, WORDS_OF(sources));
}

/* the original's locals: the declarations it builds. The first place is used twice. */
typedef struct {
    uint32_t plain[7];           /* +0x00 */
    uint32_t morphed[15];        /* +0x1C */
} SkinDeclarations;
_Static_assert(sizeof(SkinDeclarations) == 0x58, "SkinDeclarations layout");

static void skin_shaders_plain_create(uint32_t declaration_va)
{
    static const uint32_t declaration[] = {
        DECLARE_STREAM(0), DECLARE_FLOAT3(0), DECLARE_FLOAT3(1), DECLARE_COLOUR(2), DECLARE_COLOUR(3),
        DECLARE_FLOAT2(4), DECLARE_END,
    };
    const ShaderSource sources[] = {
        { shader_slot(SHADERS_SKIN_VA, 0), 0x002525B8u },
        { shader_slot(SHADERS_SKIN_VA, SKIN_LIT), 0x00252930u },
        { shader_slot(SHADERS_SKIN_VA, SKIN_KIND_PLAIN), 0x00253518u },
        { shader_slot(SHADERS_SKIN_VA, SKIN_LIT | SKIN_KIND_PLAIN), 0x002538B0u },
        { shader_slot(SHADERS_SKIN_VA, SKIN_KIND_4), 0x002544F8u },
        { shader_slot(SHADERS_SKIN_VA, SKIN_LIT | SKIN_KIND_4), 0x00254950u },
        { shader_slot(SHADERS_SKIN_VA, SKIN_KIND_4 | SKIN_KIND_PLAIN), 0x002557D8u },
    };
    declaration_put(declaration_va, declaration, WORDS_OF(declaration));
    vertex_shaders_create(declaration_va, sources, WORDS_OF(sources));
}

static void skin_shadow_shader_create(uint32_t declaration_va)
{
    static const uint32_t declaration[] = {
        DECLARE_STREAM(0), DECLARE_FLOAT3(0), DECLARE_FLOAT3(1), DECLARE_FLOAT3(2), DECLARE_BYTE3(3), DECLARE_END,
    };
    static const ShaderSource source = { SHADER_SKINNED_SHADOW_VA, 0x00255ED8u };
    declaration_put(declaration_va, declaration, WORDS_OF(declaration));
    vertex_shaders_create(declaration_va, &source, 1);
}

/* the four shapes a morphed skin may be pulled to are streams of their own */
static void skin_shaders_morphed_create(uint32_t declaration_va)
{
    static const uint32_t declaration[] = {
        DECLARE_STREAM(0), DECLARE_FLOAT3(0), DECLARE_FLOAT3(1), DECLARE_COLOUR(2), DECLARE_COLOUR(3), DECLARE_FLOAT2(4),
        DECLARE_STREAM(1), DECLARE_FLOAT3(10), DECLARE_STREAM(2), DECLARE_FLOAT3(11),
        DECLARE_STREAM(3), DECLARE_FLOAT3(12), DECLARE_STREAM(4), DECLARE_FLOAT3(13), DECLARE_END,
    };
    const ShaderSource sources[] = {
        { shader_slot(SHADERS_SKIN_VA, SKIN_MORPHED), 0x00252D18u },
        { shader_slot(SHADERS_SKIN_VA, SKIN_MORPHED | SKIN_LIT), 0x002530E0u },
        { shader_slot(SHADERS_SKIN_VA, SKIN_MORPHED | SKIN_KIND_PLAIN), 0x00253CB8u },
        { shader_slot(SHADERS_SKIN_VA, SKIN_MORPHED | SKIN_LIT | SKIN_KIND_PLAIN), 0x002540A0u },
        { shader_slot(SHADERS_SKIN_VA, SKIN_MORPHED | SKIN_KIND_4), 0x00254E18u },
        { shader_slot(SHADERS_SKIN_VA, SKIN_MORPHED | SKIN_LIT | SKIN_KIND_4), 0x002552C0u },
        { shader_slot(SHADERS_SKIN_VA, SKIN_MORPHED | SKIN_KIND_4 | SKIN_KIND_PLAIN), 0x00255B30u },
    };
    declaration_put(declaration_va, declaration, WORDS_OF(declaration));
    vertex_shaders_create(declaration_va, sources, WORDS_OF(sources));
}

/* 0x000EDBD0: the vertex programs of skinned meshes and of their shadows. The last kind of the plain and
 * of the morphed ones has no lit program of its own: it is the unlit one again. */
static void skin_shaders_create(uint32_t frame_va)
{
    enum { LAST_KIND = SKIN_KIND_4 | SKIN_KIND_PLAIN };
    uint32_t *shaders = GUEST(uint32_t, SHADERS_SKIN_VA);

    skin_shaders_plain_create(frame_va + (uint32_t)offsetof(SkinDeclarations, plain));
    shaders[SKIN_LIT | LAST_KIND] = shaders[LAST_KIND];
    skin_shadow_shader_create(frame_va + (uint32_t)offsetof(SkinDeclarations, plain));
    skin_shaders_morphed_create(frame_va + (uint32_t)offsetof(SkinDeclarations, morphed));
    shaders[SKIN_MORPHED | SKIN_LIT | LAST_KIND] = shaders[SKIN_MORPHED | LAST_KIND];
}

/* which material flag each number stands for: mesh_shader above */
enum { MESH_KIND_0, MESH_KIND_1, MESH_KIND_2, MESH_KIND_4 = 4, MESH_KIND_5 };

static void mesh_shaders_plain_create(uint32_t declaration_va)
{
    static const uint32_t declaration[] = {
        DECLARE_STREAM(0), DECLARE_FLOAT3(0), DECLARE_FLOAT2(2), DECLARE_NORMAL_SHORT3(1), DECLARE_END,
    };
    const ShaderSource sources[] = {
        { shader_slot(SHADERS_UNLIT_VA, MESH_KIND_0), 0x00256138u }, { shader_slot(SHADERS_LIT_VA, MESH_KIND_0), 0x00256250u },
        { shader_slot(SHADERS_UNLIT_VA, MESH_KIND_1), 0x00256678u }, { shader_slot(SHADERS_LIT_VA, MESH_KIND_1), 0x002567A0u },
        { shader_slot(SHADERS_UNLIT_VA, MESH_KIND_2), 0x00256C18u }, { shader_slot(SHADERS_LIT_VA, MESH_KIND_2), 0x00256D60u },
        { shader_slot(SHADERS_UNLIT_VA, MESH_KIND_4), 0x00257218u }, { shader_slot(SHADERS_LIT_VA, MESH_KIND_4), 0x00257410u },
        { shader_slot(SHADERS_UNLIT_VA, MESH_KIND_5), 0x00257AF8u },
    };
    declaration_put(declaration_va, declaration, WORDS_OF(declaration));
    vertex_shaders_create(declaration_va, sources, WORDS_OF(sources));
}

static void mesh_shadow_shaders_create(uint32_t declaration_va)
{
    static const uint32_t declaration[] = { DECLARE_STREAM(0), DECLARE_FLOAT3(0), DECLARE_NORMAL_SHORT3(1), DECLARE_END };
    static const ShaderSource sources[] = { { SHADER_SHADOW_VA, 0x00257BF0u }, { SHADER_TINT_VA, 0x00257CC8u } };
    declaration_put(declaration_va, declaration, WORDS_OF(declaration));
    vertex_shaders_create(declaration_va, sources, WORDS_OF(sources));
}

static void mesh_shaders_coloured_create(uint32_t declaration_va)
{
    static const uint32_t declaration[] = {
        DECLARE_STREAM(0), DECLARE_FLOAT3(0), DECLARE_FLOAT2(2), DECLARE_NORMAL_SHORT3(1),
        DECLARE_STREAM(1), DECLARE_BYTE3(3), DECLARE_END,
    };
    const ShaderSource sources[] = {
        { shader_slot(SHADERS_UNLIT_COLOURS_VA, MESH_KIND_0), 0x002563D8u }, { shader_slot(SHADERS_LIT_COLOURS_VA, MESH_KIND_0), 0x002564F0u },
        { shader_slot(SHADERS_UNLIT_COLOURS_VA, MESH_KIND_1), 0x00256938u }, { shader_slot(SHADERS_LIT_COLOURS_VA, MESH_KIND_1), 0x00256A70u },
        { shader_slot(SHADERS_UNLIT_COLOURS_VA, MESH_KIND_2), 0x00256F08u }, { shader_slot(SHADERS_LIT_COLOURS_VA, MESH_KIND_2), 0x00257060u },
        { shader_slot(SHADERS_UNLIT_COLOURS_VA, MESH_KIND_4), 0x00257678u }, { shader_slot(SHADERS_LIT_COLOURS_VA, MESH_KIND_4), 0x00257880u },
    };
    declaration_put(declaration_va, declaration, WORDS_OF(declaration));
    vertex_shaders_create(declaration_va, sources, WORDS_OF(sources));
}

/* 0x000EEE60: the vertex programs of rigid meshes, of their shadow volumes and of the tint. Kind 5 has one
 * program, whether lit or not and with colours or without. */
static void mesh_shaders_create(uint32_t declaration_va)
{
    const uint32_t *kind_5 = &GUEST(const uint32_t, SHADERS_UNLIT_VA)[MESH_KIND_5];

    mesh_shaders_plain_create(declaration_va);
    GUEST(uint32_t, SHADERS_LIT_VA)[MESH_KIND_5] = *kind_5;
    mesh_shadow_shaders_create(declaration_va);
    mesh_shaders_coloured_create(declaration_va);
    const uint32_t shader = *kind_5;
    GUEST(uint32_t, SHADERS_LIT_COLOURS_VA)[MESH_KIND_5] = shader;
    GUEST(uint32_t, SHADERS_UNLIT_COLOURS_VA)[MESH_KIND_5] = shader;
}

/* All five: no arguments, plain ret, called once by 0x000E0590, which reads no result. Direct3D takes a
 * block from the heap for each program: draw_writes_decline. */
void draw_glue_ground_shader_create(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    ground_shader_create(g_esp);
    g_esp = entry;
    guest_return(0);
}

void draw_glue_water_shader_create(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    water_shader_create(g_esp);
    g_esp = entry;
    guest_return(0);
}

void draw_glue_shader_pair_create(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    shader_pair_create(g_esp);
    g_esp = entry;
    guest_return(0);
}

void draw_glue_skin_shaders_create(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - (uint32_t)sizeof(SkinDeclarations);
    skin_shaders_create(g_esp);
    g_esp = entry;
    guest_return(0);
}

void draw_glue_mesh_shaders_create(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x1Cu;
    mesh_shaders_create(g_esp);
    g_esp = entry;
    guest_return(0);
}

/* ------------------------------------------------- a thing built on bones */

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t    unknown_0x000[0x30];
    RenderNode node;             /* +0x030  stands in for the thing's node, at one bone */
    uint8_t    unknown_0x100[0x20];
    ViewMat4   object_to_view;   /* +0x120  the item's as it came */
    ViewMat4   world;            /* +0x160 */
} BonePartsDrawFrame;
_Static_assert(offsetof(BonePartsDrawFrame, object_to_view) == 0x120, "BonePartsDrawFrame layout");
_Static_assert(sizeof(BonePartsDrawFrame) == 0x1A0, "BonePartsDrawFrame layout");

/* Is the part in view? Its sphere in view space, and the sides of the view it crosses, stay in the item. */
static bool bone_part_in_view(uint32_t part_va, uint32_t item_va)
{
    const uint32_t model = GUEST(const BonePart, part_va)->model;
    const uint32_t arguments[4] = {
        GUEST(const SceneModel, model)->bounds + (uint32_t)offsetof(SceneBounds, sphere), item_va,
        item_va + (uint32_t)offsetof(RenderItem, centre), item_va + (uint32_t)offsetof(RenderItem, unknown_0x80),
    };
    return (guest_thiscall(FRUSTUM_SPHERE_TEST_VA, shared_camera_va(), 4, arguments) & 0xFFu) != 0;
}

/* Put the stand-in node where the bone is: the bone's place and size with the thing's, and the bone's word on
 * what is drawn first. */
static void bone_stand_in_place(uint32_t frame_va, uint32_t bone_va, uint32_t node_va)
{
    const uint32_t node_world_va = node_va + (uint32_t)offsetof(RenderNode, world);
    const uint32_t world_va = frame_va + (uint32_t)offsetof(BonePartsDrawFrame, world);
    const RenderNode *bone = GUEST(const RenderNode, bone_va);
    RenderNode *stand_in = &GUEST(BonePartsDrawFrame, frame_va)->node;

    guest_call(MAT4_MULTIPLY_VA, world_va, bone_va + (uint32_t)offsetof(RenderNode, world), 1, &node_world_va);
    guest_call(MAT4_COPY_VA, frame_va + (uint32_t)offsetof(BonePartsDrawFrame, node.world), world_va, 0, NULL);
    stand_in->size = bone->size * GUEST(const RenderNode, node_va)->size;
    stand_in->inverse_size = *GUEST(const float, GAME_FLOAT_1_VA) / stand_in->size;
    stand_in->flags = ((stand_in->flags | CAMERA_NODE_INVERSE_STALE)
                       & ~(uint32_t)(RENDER_NODE_FIRST_GROUP | RENDER_NODE_FIRST_SELF))
                      | (bone->flags & (RENDER_NODE_FIRST_GROUP | RENDER_NODE_FIRST_SELF));
}

/* One part: the bone's visibility test is the stand-in's for as long as the part draws itself. */
static void bone_part_draw(uint32_t part_va, uint32_t pose_va, uint32_t item_va, uint32_t node_va, uint32_t frame_va)
{
    const uint32_t bone_va = GUEST(const BonePose, pose_va)->bones
                             + (uint32_t)GUEST(const BonePart, part_va)->bone * (uint32_t)sizeof(PosedBone);
    const uint32_t to_view_va = frame_va + (uint32_t)offsetof(BonePartsDrawFrame, object_to_view);
    RenderNode *bone = GUEST(RenderNode, bone_va);
    RenderNode *stand_in = &GUEST(BonePartsDrawFrame, frame_va)->node;

    if (bone->flags & BONE_HIDDEN)
        return;
    guest_call(MAT4_MULTIPLY_VA, item_va, bone_va + (uint32_t)offsetof(PosedBone, placed), 1, &to_view_va);
    if (!bone_part_in_view(part_va, item_va))
        return;
    bone_stand_in_place(frame_va, bone_va, node_va);
    if (stand_in->flags & RENDER_NODE_SECOND_COPY) {
        const uint32_t arguments[2] = { item_va + (uint32_t)offsetof(RenderItem, second_to_view), item_va };
        guest_thiscall(MIRROR_MATRIX_VA, pose_va, 2, arguments);
    }
    stand_in->visibility_test = bone->visibility_test;
    const uint32_t model = GUEST(const BonePart, part_va)->model;
    guest_thiscall(GUEST(const SceneModelClass, GUEST_U32(model))->draw, model, 1, &item_va);
    bone->visibility_test = stand_in->visibility_test;
}

/* 0x000F7390 (slot +0x10 of the vtable 0x00234CBC, before the shadow's 0x000F75B0): draw a model made of
 * others fixed to bones: each part that is in view draws itself, with the item and a stand-in node moved to
 * its bone. The item is put back, but for its sphere and what 0x000DFED0 says of it. */
static void bone_parts_draw(uint32_t model_va, uint32_t item_va, uint32_t frame_va)
{
    const BonePartsModel *model = GUEST(const BonePartsModel, model_va);
    const uint32_t stand_in_va = frame_va + (uint32_t)offsetof(BonePartsDrawFrame, node);
    const uint32_t to_view_va = frame_va + (uint32_t)offsetof(BonePartsDrawFrame, object_to_view);
    RenderItem *item = GUEST(RenderItem, item_va);
    const uint32_t pose_va = item->model_state;

    item->model_state = 0;
    guest_call(MAT4_COPY_VA, to_view_va, item_va, 0, NULL);
    guest_thiscall(DRAWN_NODE_CONSTRUCT_VA, stand_in_va, 0, NULL);
    const uint32_t node_va = item->node;
    const float opacity = item->opacity;
    GUEST(RenderNode, stand_in_va)->flags |= GUEST(const RenderNode, node_va)->flags
                                             & (RENDER_NODE_CASTS_SHADOW | RENDER_NODE_SECOND_COPY);
    item->node = stand_in_va;
    item->materials = GUEST(const SkinState, pose_va)->materials;
    item->model_state = 0;
    for (int32_t i = 0; i < model->part_count; i++)
        bone_part_draw(model->parts + (uint32_t)i * (uint32_t)sizeof(BonePart), pose_va, item_va, node_va, frame_va);
    item->node = node_va;
    item->materials = 0;
    item->model_state = pose_va;
    item->opacity = opacity;
    guest_call(MAT4_COPY_VA, item_va, to_view_va, 0, NULL);
    guest_thiscall(DRAWN_NODE_DESTROY_VA, stand_in_va, 0, NULL);
}

/* thiscall (item); ret 4; the original aligns its frame to 16. No result: every drawable's draw slot is
 * called for what it queues. The parts add to the queue: draw_writes_decline. */
void draw_glue_bone_parts_draw(void)
{
    const uint32_t entry = g_esp, item = guest_arg(0);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(BonePartsDrawFrame);
    g_esp = frame;
    bone_parts_draw(g_ecx, item, frame);
    g_esp = entry;
    guest_return(4);
}

/* 0x000F17E0 (slot +0x04 of the vtable 0x00234DF0): before the particles are drawn: this frame's buffer
 * from the beginning. (0x000F1800, the next slot, turns the two buffers over.) */
static void particles_begin(ParticleSystem *system)
{
    const uint32_t buffer = system->buffer;
    system->vertex_count = 0;
    system->index_count = 0;
    system->vertices = vertex_buffer_lock(system->vertex_buffers[buffer]);
}

/* thiscall, no arguments; one saved register. eax is the address, which is what every such lock leaves; the
 * slot's callers are not known. Direct3D's lock may write its push buffer: draw_writes_decline. */
void draw_glue_particles_begin(void)
{
    const uint32_t entry = g_esp;
    ParticleSystem *system = GUEST(ParticleSystem, g_ecx);
    g_esp = entry - 4u;
    particles_begin(system);
    g_esp = entry;
    g_eax = system->vertices;
    guest_return(0);
}

/* ------------------------------------------------- what a loaded file's meshes need to be drawn */

/* A buffer as Direct3D sees it. The file has the address of the data where the buffer's own should be: a
 * header is made for it and takes its place. */
typedef struct { uint32_t common, data, lock; } BufferHeader;
_Static_assert(sizeof(BufferHeader) == 0x0C, "BufferHeader layout");
enum { BUFFER_OF_VERTICES = 0x00001, BUFFER_OF_INDICES = 0x10001 };      /* the kind, and one user */

#define DRAW_BLOCK_ALLOC_VA      0x0006B6F0u /* cdecl (bytes): the game's allocation */
#define DRAW_MEM_FILL_VA         0x000D51D0u /* registers: where, the byte; (bytes) */
#define BUFFER_REGISTER_VA       0x001DD4C0u /* D3DResource_Register (header, where the data is) */

static uint32_t buffer_header_alloc(void)
{
    const uint32_t bytes = (uint32_t)sizeof(BufferHeader);
    return guest_call(DRAW_BLOCK_ALLOC_VA, 0, 0, 1, &bytes);
}

static void buffer_header_register(uint32_t header_va, uint32_t data_va)
{
    const uint32_t arguments[2] = { header_va, data_va };
    guest_call(BUFFER_REGISTER_VA, 0, 0, 2, arguments);
}

/* 0x000F06D0: make the headers of a piece of ground's two buffers, whose data was loaded with it. */
static void ground_buffers_make(const Ground *ground)
{
    GroundSheets *sheets = GUEST(GroundSheets, ground->sheets);
    const uint32_t vertices = sheets->vertices;

    sheets->vertices = buffer_header_alloc();
    *GUEST(BufferHeader, sheets->vertices) = (BufferHeader){ BUFFER_OF_VERTICES, 0, 0 };
    buffer_header_register(sheets->vertices, vertices);
    const uint32_t indices = sheets->indices;
    sheets->indices = buffer_header_alloc();
    *GUEST(BufferHeader, sheets->indices) = (BufferHeader){ BUFFER_OF_INDICES, indices, 0 };
}

/* thiscall, no arguments; two saved registers; neither caller reads a result. It allocates twice:
 * draw_writes_decline. */
void draw_glue_ground_buffers_make(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    ground_buffers_make(GUEST(const Ground, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* A header in the place `slot` of guest memory, all zero but for its kind. */
static void buffer_header_place(uint32_t *slot, uint32_t kind)
{
    const uint32_t bytes = (uint32_t)sizeof(BufferHeader);
    *slot = buffer_header_alloc();
    guest_call(DRAW_MEM_FILL_VA, *slot, 0, 1, &bytes);
    GUEST(BufferHeader, *slot)->common = kind;
}

static void skin_part_buffers_make(SkinPart *part)
{
    const uint32_t vertices = part->vertices;
    buffer_header_place(&part->vertices, BUFFER_OF_VERTICES);
    buffer_header_register(part->vertices, vertices);
    const uint32_t indices = part->indices;
    buffer_header_place(&part->indices, BUFFER_OF_INDICES);
    GUEST(BufferHeader, part->indices)->data = indices;
    for (int32_t i = 0; i < part->morph_count; i++) {
        uint32_t *slot = &GUEST(uint32_t, part->morph_buffers)[i];
        const uint32_t shape = *slot;
        if (!shape)
            continue;
        buffer_header_place(slot, BUFFER_OF_VERTICES);
        buffer_header_register(*slot, shape);
    }
}

/* 0x000F09A0: the same for a skinned mesh: each part has two buffers and one for each shape it can take. */
static void skin_buffers_make(const SkinMesh *mesh)
{
    for (int32_t i = 0; i < mesh->part_count; i++)
        skin_part_buffers_make(&GUEST(SkinPart, mesh->parts)[i]);
}

/* thiscall, no arguments; two locals and four saved registers; neither caller reads a result.
 * draw_writes_decline as above. */
void draw_glue_skin_buffers_make(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    skin_buffers_make(GUEST(const SkinMesh, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* 0x000F0490: load what a piece of ground shares with the class it comes from (0x000F0510): the list of placed
 * things, the materials, and three words of its own. */
#define PLACED_LIST_LOAD_VA      0x000E7860u /* thiscall (resource) */
#define SHARED_OBJECT_TAKE_VA    0x000E37E0u /* thiscall on the maker (object): one more user; returns the object */
#define OBJECT_MAKER_GLOBAL_VA   0x00250EF8u
enum { GROUND_LOADED = 0x08 };               /* set here; what tests it is not known */

typedef struct {
    uint8_t  unknown_0x00[0xB4];
    uint32_t materials;          /* +0xB4  uint32_t[] */
    int32_t  material_count;     /* +0xB8 */
    uint32_t word_0xBC, word_0xC0;
} GroundResource;
_Static_assert(offsetof(GroundResource, material_count) == 0xB8, "GroundResource layout");
_Static_assert(offsetof(GroundResource, word_0xC0) == 0xC0, "GroundResource layout");

typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint8_t  flags;              /* +0x18 */
    uint8_t  unknown_0x19[7];
    uint32_t word_0x20;          /* +0x20 */
    uint32_t materials;          /* +0x24  as Ground.materials */
    int32_t  material_count;     /* +0x28 */
    uint32_t word_0x2C;          /* +0x2C */
} GroundBase;
_Static_assert(offsetof(GroundBase, materials) == offsetof(Ground, materials), "GroundBase layout");
_Static_assert(offsetof(GroundBase, word_0x2C) == 0x2C, "GroundBase layout");

static void ground_base_load(uint32_t ground_va, uint32_t resource_va)
{
    GroundBase *ground = GUEST(GroundBase, ground_va);
    const GroundResource *resource = GUEST(const GroundResource, resource_va);

    guest_thiscall(PLACED_LIST_LOAD_VA, ground_va, 1, &resource_va);
    const int32_t count = resource->material_count;
    const uint32_t bytes = (uint32_t)count * (uint32_t)sizeof(uint32_t);
    ground->materials = guest_call(DRAW_BLOCK_ALLOC_VA, 0, 0, 1, &bytes);
    ground->material_count = count;
    if (count > 0) {
        int32_t i = 0;
        do {
            uint32_t *slot = &GUEST(uint32_t, ground->materials)[i];
            *slot = guest_thiscall(SHARED_OBJECT_TAKE_VA, GUEST_U32(OBJECT_MAKER_GLOBAL_VA), 1,
                                   &GUEST(const uint32_t, resource->materials)[i]);
        } while (++i < ground->material_count);
    }
    ground->word_0x20 = resource->word_0xBC;
    ground->flags |= GROUND_LOADED;
    ground->word_0x2C = resource->word_0xC0;
}

/* thiscall (resource); ret 4; four saved registers; its one caller (0x000F0750) reads no result. It
 * allocates: draw_writes_decline. */
void draw_glue_ground_base_load(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0);
    g_esp = entry - 16u;
    ground_base_load(g_ecx, resource);
    g_esp = entry;
    guest_return(4);
}


/* ------------------------------------------------- Direct3D and the graphics object itself */

#define D3D_CREATE_VERTEX_SHADER_VA  0x001D9D30u /* (declaration, program, handle out, 0) */
#define D3D_CREATE_VERTEX_BUFFER_VA  0x001DD670u /* (bytes) */
#define D3D_CREATE_INDEX_BUFFER_VA   0x001DD630u /* (bytes) */
#define D3D_CLEAR_VA                 0x001DC900u /* (0, 0, what, colour, depth, stencil) */
#define D3D_SHADER_CONSTANT_MODE_VA  0x001DA230u /* (mode) */
#define D3D_SET_CONSTANT_VA          0x001D9E70u /* registers: number, the four floats */
#define D3D_SET_SIMPLE_STATE_VA      0x001D8150u /* registers: the chip's method, value */
#define D3D_SET_DEPTH_TEST_VA        0x001D93A0u /* (on) */
#define D3D_SET_STENCIL_VA           0x001D9430u /* (on) */
#define D3D_SET_TEXTURE_VA           0x001DB110u /* (stage, texture) */
#define D3D_SET_PIXEL_SHADER_VA      0x001DCD60u /* (program) */
#define D3D_GET_GAMMA_RAMP_VA        0x001DA6A0u /* (out) */
#define D3D_SET_GAMMA_RAMP_VA        0x001DA610u /* (flags, ramp) */
#define D3D_WAIT_FOR_IDLE_VA         0x001DA870u /* () */
#define GRAPHICS_SET_VIEWPORT_VA     0x000E03F0u /* thiscall (viewport, depth range) */
#define GRAPHICS_DRAW_QUAD_VA        0x000E8DB0u /* thiscall (two corners, two texture places, colour) */
#define GRAPHICS_LET_GO_VA           0x000E0370u /* thiscall (): no buffers, shaders or textures set */

/* the title's own copies of the states it sets through D3D_SET_SIMPLE_STATE_VA, kept by hand each time */
#define STATE_COPY_ALPHA_BLEND_VA    0x001E87BCu
#define STATE_COPY_ALPHA_TEST_VA     0x001E87C0u
#define STATE_COPY_BLEND_FROM_VA     0x001E87C8u
#define STATE_COPY_BLEND_TO_VA       0x001E87CCu
#define STATE_COPY_DEPTH_WRITE_VA    0x001E87D0u
#define STATE_COPY_BLEND_OPERATION_VA 0x001E87F8u
#define TEXTURE_STATES_CHANGED_VA    0x001E84C8u /* a bit for each stage */
#define TEXTURE_0_ADDRESS_U_VA       0x001E84D0u
#define TEXTURE_0_ADDRESS_V_VA       0x001E84D4u
enum {
    METHOD_ALPHA_TEST      = 0x40300, METHOD_ALPHA_BLEND = 0x40304, METHOD_BLEND_FROM = 0x40344,
    METHOD_BLEND_TO        = 0x40348, METHOD_BLEND_OPERATION = 0x40350, METHOD_DEPTH_WRITE = 0x4035C,
};
enum { BLEND_ADD = 0x8006, BLEND_SOURCE_ALPHA = 0x302, BLEND_ONE_LESS_SOURCE_ALPHA = 0x303, ADDRESS_CLAMP = 3 };

static void simple_state_set(uint32_t method, uint32_t value, uint32_t copy_va)
{
    guest_call(D3D_SET_SIMPLE_STATE_VA, method, value, 0, NULL);
    GUEST_U32(copy_va) = value;
}

static void d3d_set(uint32_t routine_va, uint32_t value) { guest_call(routine_va, 0, 0, 1, &value); }

/* what a vertex is made of, for D3D_CREATE_VERTEX_SHADER_VA: the stream, a word for each part, the end */
#define VERTEX_STREAM_0          0x20000000u
#define VERTEX_DECLARATION_END   0xFFFFFFFFu
enum { PART_FLOAT_1 = 0x12, PART_FLOAT_2 = 0x22, PART_FLOAT_3 = 0x32, PART_FLOAT_4 = 0x42, PART_COLOUR = 0x40 };
typedef struct { uint32_t word[5]; } VertexDeclaration;

/* 0x000E0590: make every vertex program there is: those of each kind of thing drawn, by eight routines of their
 * own, then four small ones for corners given one by one (what each is for but the sprites' is not known). */
#define PROGRAM_SPRITE_VA        0x00250C68u
#define PROGRAM_FLAT_VA          0x00250D48u
#define PROGRAM_PLACED_VA        0x00250CB0u
#define PROGRAM_PLAIN_VA         0x00250DC0u
#define SHADER_CORNERS_FLAT_VA           0x0027DB44u
#define SHADER_PLACED_VA         0x0027DB48u
#define SHADER_PLAIN_VA          0x0027D610u
static const uint32_t k_shader_makers[] = {
    0x000EEE60u, 0x000EDBD0u, 0x000ED880u, 0x000ECCC0u, 0x000ECA10u, 0x000E86A0u, 0x000EC360u, 0x000E5870u,
};

static void every_vertex_shader_create(uint32_t declaration_va)
{
    VertexDeclaration *declaration = GUEST(VertexDeclaration, declaration_va);

    for (uint32_t i = 0; i < sizeof k_shader_makers / sizeof k_shader_makers[0]; i++)
        guest_call(k_shader_makers[i], 0, 0, 0, NULL);
    *declaration = (VertexDeclaration){ { VERTEX_STREAM_0, VERTEX_PART(0, PART_FLOAT_4), VERTEX_PART(1, PART_FLOAT_2),
                                          VERTEX_PART(2, PART_COLOUR), VERTEX_DECLARATION_END } };
    vertex_shader_create(declaration_va, PROGRAM_SPRITE_VA, SHADER_SPRITE_VA);
    vertex_shader_create(declaration_va, PROGRAM_FLAT_VA, SHADER_CORNERS_FLAT_VA);
    *declaration = (VertexDeclaration){ { VERTEX_STREAM_0, VERTEX_PART(0, PART_FLOAT_3), VERTEX_PART(1, PART_FLOAT_2),
                                          VERTEX_PART(2, PART_COLOUR), VERTEX_DECLARATION_END } };
    vertex_shader_create(declaration_va, PROGRAM_PLACED_VA, SHADER_PLACED_VA);
    *declaration = (VertexDeclaration){ { VERTEX_STREAM_0, VERTEX_PART(0, PART_FLOAT_3), VERTEX_PART(1, PART_FLOAT_1),
                                          VERTEX_DECLARATION_END } };
    vertex_shader_create(declaration_va, PROGRAM_PLAIN_VA, SHADER_PLAIN_VA);
}

/* no arguments; plain ret; five words of locals, the declaration; its caller (0x000E0D40) reads no result.
 * Direct3D allocates each program: draw_writes_decline. */
void draw_glue_vertex_shaders_create(void)
{
    const uint32_t entry = g_esp, declaration = entry - (uint32_t)sizeof(VertexDeclaration);
    g_esp = declaration;
    every_vertex_shader_create(declaration);
    g_esp = entry;
    guest_return(0);
}

/* the original's locals of the two routines that fill the screen; the first uses all */
typedef struct {
    ViewVec2   texture_to, texture_from;     /* +0x00 */
    ViewVec2   corner_to, corner_from;       /* +0x10 */
} ScreenQuad;
typedef struct {
    ScreenQuad quad;
    float      constant[4];      /* +0x20 */
    float      colour[4];        /* +0x30 */
    struct { uint32_t x, y; int32_t width, height; float min_z, max_z; } viewport;      /* +0x40 */
} PictureStartFrame;
_Static_assert(sizeof(ScreenQuad) == 0x20, "ScreenQuad layout");
_Static_assert(offsetof(PictureStartFrame, viewport) == 0x40, "PictureStartFrame layout");
_Static_assert(sizeof(PictureStartFrame) == 0x58, "PictureStartFrame layout");

static void picture_quad_draw(uint32_t graphics_va, uint32_t quad_va, uint32_t colour_va)
{
    const uint32_t arguments[5] = {
        quad_va + (uint32_t)offsetof(ScreenQuad, corner_from), quad_va + (uint32_t)offsetof(ScreenQuad, corner_to),
        quad_va + (uint32_t)offsetof(ScreenQuad, texture_from), quad_va + (uint32_t)offsetof(ScreenQuad, texture_to), colour_va,
    };
    guest_thiscall(GRAPHICS_DRAW_QUAD_VA, graphics_va, 5, arguments);
}

/* 0x000E0F50 (slot +0x14 of the vtable 0x00234118): start a picture: everything cleared, the constants the vertex
 * programs share, the whole screen as the viewport, and, when one is wanted, a picture behind it all. */
#define DEPTH_RANGE              1048576.0f
#define CLEAR_ALL                0xF3u       /* colours, depth and stencil */
#define CLEAR_STENCIL            0x80u
#define PIXEL_SHADER_BACKGROUND_VA 0x0027DEFCu
typedef struct {
    uint8_t  unknown_0x000[0x44C];
    float    depth_range;        /* +0x44C */
    uint8_t  unknown_0x450[0x34];
    uint32_t background;         /* +0x484  a texture, or 0 */
    uint8_t  background_wanted;  /* +0x488 */
} GraphicsBackground;
_Static_assert(offsetof(GraphicsBackground, depth_range) == 0x44C, "GraphicsBackground layout");
_Static_assert(offsetof(GraphicsBackground, background) == 0x484, "GraphicsBackground layout");
_Static_assert(offsetof(GraphicsBackground, background_wanted) == 0x488, "GraphicsBackground layout");

static const struct { uint32_t number; float value; } k_shared_constants[] = {
    { 0xBB, 1.0f }, { 0xBD, 0.0f }, { 0xBC, 1.0f / 255.0f }, { 0xBE, 0.5f }, { 0xBF, 128.0f },
};

static void picture_clear(const SharedCamera *graphics)
{
    const uint8_t *c = graphics->clear_colour;
    const uint32_t colour = 0xFF000000u | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2];
    const uint32_t arguments[6] = { 0, 0, CLEAR_ALL, colour, draw_float_bits(1.0f), CLEAR_STENCIL };
    guest_call(D3D_CLEAR_VA, 0, 0, 6, arguments);
}

static void whole_screen_view(const SharedCamera *graphics, uint32_t frame_va)
{
    PictureStartFrame *f = GUEST(PictureStartFrame, frame_va);
    const uint32_t arguments[2] = { frame_va + (uint32_t)offsetof(PictureStartFrame, viewport), draw_float_bits(DEPTH_RANGE) };

    f->viewport.x = f->viewport.y = 0;
    f->viewport.width = graphics->viewport_width;
    f->viewport.height = graphics->viewport_height;
    f->viewport.min_z = 0.0f;
    f->viewport.max_z = 1.0f;
    guest_thiscall(GRAPHICS_SET_VIEWPORT_VA, GUEST_U32(CAMERA_GLOBAL_COPY_VA), 2, arguments);
}

static void background_draw(uint32_t graphics_va, float width, float height, uint32_t frame_va)
{
    PictureStartFrame *f = GUEST(PictureStartFrame, frame_va);

    simple_state_set(METHOD_DEPTH_WRITE, 0, STATE_COPY_DEPTH_WRITE_VA);
    GUEST_U32(TEXTURE_0_ADDRESS_U_VA) = ADDRESS_CLAMP;
    GUEST_U32(TEXTURE_STATES_CHANGED_VA) |= 1u;
    GUEST_U32(TEXTURE_0_ADDRESS_V_VA) = ADDRESS_CLAMP;
    const uint32_t texture[2] = { 0, GUEST(const GraphicsBackground, graphics_va)->background };
    guest_call(D3D_SET_TEXTURE_VA, 0, 0, 2, texture);
    d3d_set(D3D_SET_PIXEL_SHADER_VA, GUEST_U32(PIXEL_SHADER_BACKGROUND_VA));
    f->colour[0] = f->colour[1] = f->colour[2] = 0.5f;
    f->colour[3] = 1.0f;
    f->quad = (ScreenQuad){ { width - 0.5f, height - 0.5f }, { 0.5f, 0.5f }, { width, height }, { 0.0f, 0.0f } };
    picture_quad_draw(graphics_va, frame_va, frame_va + (uint32_t)offsetof(PictureStartFrame, colour));
    simple_state_set(METHOD_DEPTH_WRITE, 1, STATE_COPY_DEPTH_WRITE_VA);
}

static void picture_start(uint32_t graphics_va, uint32_t frame_va)
{
    PictureStartFrame *f = GUEST(PictureStartFrame, frame_va);
    GraphicsBackground *behind = GUEST(GraphicsBackground, graphics_va);

    picture_clear(GUEST(const SharedCamera, graphics_va));
    d3d_set(D3D_SHADER_CONSTANT_MODE_VA, 1);
    behind->depth_range = DEPTH_RANGE;
    for (uint32_t i = 0; i < sizeof k_shared_constants / sizeof k_shared_constants[0]; i++) {
        for (int k = 0; k < 4; k++)
            f->constant[k] = k_shared_constants[i].value;
        guest_call(D3D_SET_CONSTANT_VA, k_shared_constants[i].number, frame_va + (uint32_t)offsetof(PictureStartFrame, constant), 0, NULL);
    }
    whole_screen_view(GUEST(const SharedCamera, graphics_va), frame_va);
    const SharedCamera *screen = GUEST(const SharedCamera, GUEST_U32(CAMERA_GLOBAL_COPY_VA));
    const float width = (float)screen->viewport_width, height = (float)screen->viewport_height;
    if (behind->background_wanted && behind->background)
        background_draw(graphics_va, width, height, frame_va);
}

/* thiscall, no arguments; plain ret; the locals above and one saved register; no result of its own. Direct3D's
 * push buffer: draw_writes_decline, as for the rest of this section. */
void draw_glue_picture_start(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(PictureStartFrame);
    g_esp = frame - 4u;
    picture_start(g_ecx, frame);
    g_esp = entry;
    guest_return(0);
}

/* 0x000E1220 (slot +0x24 of the same vtable): wait until everything asked for is drawn, let go of what was set, and
 * wait again: after it the buffers and textures may be freed. */
static void graphics_finish_all(uint32_t graphics_va)
{
    guest_call(D3D_WAIT_FOR_IDLE_VA, 0, 0, 0, NULL);
    guest_thiscall(GRAPHICS_LET_GO_VA, graphics_va, 0, NULL);
    guest_call(D3D_WAIT_FOR_IDLE_VA, 0, 0, 0, NULL);
}

/* thiscall, no arguments; plain ret, by a tail jump; one saved register; no result of its own */
void draw_glue_graphics_finish_all(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    graphics_finish_all(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000E1470 (slot +0x60 of the same vtable; graphics.SetGammaRamp): how bright the screen shows each of the 256
 * levels: (level ^ (1 / gamma) - 0.5) x contrast + brightness + 0.5, the same for the three colours. The numbers
 * are kept within bounds in the arguments' own places, where 1 / gamma ends up too (kept). */
#define SCALAR_POWER_VA          0x000D4200u /* (value, exponent), on the x87 */
#define GAMMA_RAMP_NOT_CALIBRATED 2u
enum { GAMMA_LEVELS = 256 };
typedef struct { float brightness, contrast, gamma; } GammaSettings;
typedef struct { uint8_t red[GAMMA_LEVELS], green[GAMMA_LEVELS], blue[GAMMA_LEVELS]; } GammaRamp;

static uint32_t gamma_level(int32_t level, const GammaSettings *settings)
{
    const uint32_t arguments[2] = { draw_float_bits((float)level * (1.0f / GAMMA_LEVELS)), draw_float_bits(settings->gamma) };

    guest_call(SCALAR_POWER_VA, 0, 0, 2, arguments);
    double shown = x87_mul(x87_sub(guest_pop_st0(), 0.5), (double)settings->contrast);
    shown = x87_add(x87_add(shown, (double)settings->brightness), 0.5);
    float share = (float)shown;
    if (!(share > 0.0f))
        share = 0.0f;
    else if (share > 1.0f)
        share = 1.0f;
    return colour_channel(share, COLOUR_CHANNEL_MAX_VA);
}

static void gamma_ramp_set(GammaSettings *settings, uint32_t ramp_va)
{
    GammaRamp *ramp = GUEST(GammaRamp, ramp_va);
    float gamma = settings->gamma;

    d3d_set(D3D_GET_GAMMA_RAMP_VA, ramp_va);
    gamma = gamma < 0.5f ? 0.5f : gamma > 6.0f ? 6.0f : gamma;
    if (settings->contrast < 0.5f)
        settings->contrast = 0.5f;
    else if (settings->contrast > 2.0f)
        settings->contrast = 2.0f;
    if (settings->brightness < 0.0f)
        settings->brightness = 0.0f;
    else if (settings->brightness > 0.5f)
        settings->brightness = 0.5f;
    settings->gamma = 1.0f / gamma;
    for (int32_t level = 0; level < GAMMA_LEVELS; level++)
        ramp->red[level] = ramp->green[level] = ramp->blue[level] = (uint8_t)gamma_level(level, settings);
    const uint32_t arguments[2] = { GAMMA_RAMP_NOT_CALIBRATED, ramp_va };
    guest_call(D3D_SET_GAMMA_RAMP_VA, 0, 0, 2, arguments);
}

/* stdcall in a virtual slot: (brightness, contrast, gamma), the object not read; ret 0xC; a scratch word and the
 * ramp as locals, two saved registers; no result of its own */
void draw_glue_gamma_ramp_set(void)
{
    const uint32_t entry = g_esp, ramp = entry - (uint32_t)sizeof(GammaRamp);
    g_esp = ramp - 12u;
    gamma_ramp_set(GUEST(GammaSettings, entry + 4u), ramp);
    g_esp = entry;
    guest_return(12);
}

/* 0x000EA9C0 (called by 0x000EAB20 when the shadow volumes are drawn): put the shadows on the picture: where the
 * stencil counted one, the sun's ambient colour is blended over the whole screen. */
#define SHADOWS_STATE_SET_VA     0x000EA7E0u /* () */
#define PIXEL_SHADER_SHADOWS_VA  0x0027DF00u

static void shadows_fill(uint32_t quad_va)
{
    guest_call(SHADOWS_STATE_SET_VA, 0, 0, 0, NULL);
    simple_state_set(METHOD_ALPHA_TEST, 0, STATE_COPY_ALPHA_TEST_VA);
    simple_state_set(METHOD_ALPHA_BLEND, 1, STATE_COPY_ALPHA_BLEND_VA);
    simple_state_set(METHOD_BLEND_OPERATION, BLEND_ADD, STATE_COPY_BLEND_OPERATION_VA);
    simple_state_set(METHOD_BLEND_FROM, BLEND_SOURCE_ALPHA, STATE_COPY_BLEND_FROM_VA);
    simple_state_set(METHOD_BLEND_TO, BLEND_ONE_LESS_SOURCE_ALPHA, STATE_COPY_BLEND_TO_VA);
    d3d_set(D3D_SET_DEPTH_TEST_VA, 0);
    const SharedCamera *screen = GUEST(const SharedCamera, GUEST_U32(CAMERA_GLOBAL_COPY_VA));
    const float width = (float)screen->viewport_width, height = (float)screen->viewport_height;
    d3d_set(D3D_SET_PIXEL_SHADER_VA, GUEST_U32(PIXEL_SHADER_SHADOWS_VA));
    const uint32_t sun = GUEST(const SharedCamera, shared_camera_va())->sun;
    *GUEST(ScreenQuad, quad_va) = (ScreenQuad){ { width, height }, { 0.0f, 0.0f }, { width, height }, { 0.0f, 0.0f } };
    picture_quad_draw(GUEST_U32(CAMERA_GLOBAL_COPY_VA), quad_va, sun + (uint32_t)offsetof(SunLight, ambient));
    d3d_set(D3D_SET_STENCIL_VA, 0);
}

/* no arguments; plain ret; the quad as locals, two saved registers; no result is read */
void draw_glue_shadows_fill(void)
{
    const uint32_t entry = g_esp, quad = entry - (uint32_t)sizeof(ScreenQuad);
    g_esp = quad - 8u;
    shadows_fill(quad);
    g_esp = entry;
    guest_return(0);
}

/* 0x000F1940: construct the pool of particles drawn as squares (emitters.c): how each one looks, two vertex buffers
 * to fill in turn, the indices, the same for good, and the two vertex programs. 0x000F63C0: make the pool of those
 * drawn as solid models, or none with no memory. */
#define PARTICLE_POOL_CONSTRUCT_VA 0x000F7FC0u   /* thiscall (count): what both are based on */
#define ALLOCATE_ALIGNED_VA      0x0006B6D0u /* cdecl (bytes, alignment by address) */
#define SQUARES_POOL_VTABLE      0x00234DF0u
#define SOLIDS_POOL_VTABLE       0x00234FE4u
#define SOLIDS_POOL_GLOBAL_VA    0x00285910u
#define PROGRAM_SQUARES_VA       0x00257DF8u
#define PROGRAM_SQUARES_2_VA     0x00257F00u
enum { SQUARE_LOOK_BYTES = 0x40, SQUARE_VERTEX_BYTES = 0x18, SQUARE_CORNERS = 4, SQUARE_INDICES = 6,
       SOLID_LOOK_BYTES = 0x34, LOOKS_ALIGNMENT = 0x40 };
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x0C];
    uint32_t looks;              /* +0x10 */
    uint32_t count;              /* +0x14 */
} SolidsPool;
typedef struct {
    SolidsPool pool;
    uint32_t shaders[2];         /* +0x18 */
    uint32_t vertices[2];        /* +0x20 */
    uint32_t indices;            /* +0x28 */
    uint16_t zero_0x2C[2];
    uint32_t zero_0x30[2];
} SquaresPool;
_Static_assert(sizeof(SolidsPool) == 0x18, "SolidsPool size");
_Static_assert(offsetof(SquaresPool, vertices) == 0x20, "SquaresPool layout");
_Static_assert(sizeof(SquaresPool) == 0x38, "SquaresPool layout");

/* One strip for all: a square's corners 0, 1, 3, 2, after the one before's last corner and its own first once more.
 * The first square has none before it: its first index is -2 (kept). */
static void squares_indices_fill(uint16_t *index, int32_t corners)
{
    for (int32_t first = 0; first < corners; first += SQUARE_CORNERS, index += SQUARE_INDICES) {
        index[0] = (uint16_t)(first - 2);
        index[1] = index[2] = (uint16_t)first;
        index[3] = (uint16_t)(first + 1);
        index[4] = (uint16_t)(first + 3);
        index[5] = (uint16_t)(first + 2);
    }
}

/* the count's place is used for the alignment, then to count the vertex buffers down (kept) */
static void squares_pool_construct(uint32_t pool_va, uint32_t count_slot_va, uint32_t declaration_va)
{
    SquaresPool *squares = GUEST(SquaresPool, pool_va);
    const uint32_t count = GUEST_U32(count_slot_va);

    guest_thiscall(PARTICLE_POOL_CONSTRUCT_VA, pool_va, 1, &count);
    GUEST_U32(count_slot_va) = LOOKS_ALIGNMENT;
    const uint32_t looks[2] = { count * SQUARE_LOOK_BYTES, count_slot_va };
    squares->pool.looks = guest_call(ALLOCATE_ALIGNED_VA, 0, 0, 2, looks);
    squares->pool.vtable = SQUARES_POOL_VTABLE;
    squares->pool.count = count;
    squares->shaders[0] = 0;
    memset(squares->zero_0x2C, 0, sizeof squares->zero_0x2C);
    memset(squares->zero_0x30, 0, sizeof squares->zero_0x30);
    const uint32_t vertex_bytes = count * SQUARE_CORNERS * SQUARE_VERTEX_BYTES, index_bytes = count * SQUARE_INDICES * 2u;
    GUEST_U32(count_slot_va) = 2;
    for (int i = 0; i < 2; i++) {
        squares->vertices[i] = guest_call(D3D_CREATE_VERTEX_BUFFER_VA, 0, 0, 1, &vertex_bytes);
        GUEST_U32(count_slot_va) -= 1u;
    }
    squares->indices = guest_call(D3D_CREATE_INDEX_BUFFER_VA, 0, 0, 1, &index_bytes);
    squares_indices_fill(GUEST(uint16_t, GUEST(const IndexBuffer, squares->indices)->data), (int32_t)(count * SQUARE_CORNERS));
    *GUEST(VertexDeclaration, declaration_va) = (VertexDeclaration){ {
        VERTEX_STREAM_0, VERTEX_PART(0, PART_FLOAT_3), VERTEX_PART(1, PART_COLOUR), VERTEX_PART(2, PART_FLOAT_2), VERTEX_DECLARATION_END } };
    vertex_shader_create(declaration_va, PROGRAM_SQUARES_VA, pool_va + (uint32_t)offsetof(SquaresPool, shaders[0]));
    vertex_shader_create(declaration_va, PROGRAM_SQUARES_2_VA, pool_va + (uint32_t)offsetof(SquaresPool, shaders[1]));
}

/* thiscall (count); ret 4; the declaration as locals, four saved registers; the result is the object */
void draw_glue_squares_pool_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, declaration = entry - (uint32_t)sizeof(VertexDeclaration);
    g_esp = declaration - 16u;
    squares_pool_construct(self, entry + 4u, declaration);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

static void solids_pool_make(uint32_t count)
{
    const uint32_t bytes = sizeof(SolidsPool);
    const uint32_t object = guest_thiscall(GAME_ALLOCATE_VA, 0, 1, &bytes);

    if (!object) {
        GUEST_U32(SOLIDS_POOL_GLOBAL_VA) = 0;
        return;
    }
    SolidsPool *pool = GUEST(SolidsPool, object);
    guest_thiscall(PARTICLE_POOL_CONSTRUCT_VA, object, 1, &count);
    pool->vtable = SOLIDS_POOL_VTABLE;
    pool->looks = 0;
    pool->count = 0;
    const uint32_t looks_bytes = count * SOLID_LOOK_BYTES;
    pool->looks = guest_thiscall(GAME_ALLOCATE_VA, 0, 1, &looks_bytes);
    pool->count = count;
    GUEST_U32(SOLIDS_POOL_GLOBAL_VA) = object;
}

/* registers (count in ecx); plain ret; two saved registers; its caller (0x000E98E1) reads no result */
void draw_glue_solids_pool_make(void)
{
    const uint32_t entry = g_esp, count = g_ecx;
    g_esp = entry - 8u;
    solids_pool_make(count);
    g_esp = entry;
    guest_return(0);
}

/* 0x000EA0D0: carry out the commands of an entry of the queue, up to the end mark: Direct3D states, textures and
 * constants, a viewport, a target or a clear, and the two halves of a visibility test (start one by drawing a small
 * spot that is not seen, wait for the count of another). A word that is no command is read again for ever (kept). */
#define RENDER_COMMAND_TEXTURE        0x6111B7CDu   /* stage, texture */
#define RENDER_COMMAND_TEXTURE_STATE  0x7C5D4DB0u   /* stage, state, value */
#define RENDER_COMMAND_VIEWPORT       0x571FF221u   /* viewport, depth range */
#define RENDER_COMMAND_TARGET         0x96A27140u   /* colours, depths */
#define RENDER_COMMAND_CLEAR          0xC9FCFE2Au   /* what, a second word */
#define GRAPHICS_CLEAR_VA             0x000E0300u   /* thiscall (what, second word) */
#define D3D_SET_TARGET_VA             0x001DABD0u   /* (colours, depths) */
#define D3D_SET_VERTEX_SHADER_VA      0x001DA4A0u   /* (program) */
#define D3D_SET_4_CONSTANTS_VA        0x001D9ED0u   /* registers: number, the 16 floats */
#define D3D_SET_CONSTANTS_VA          0x001DA060u   /* registers: number, the floats; (how many floats) */
#define D3D_TEST_BEGIN_VA             0x001DB380u   /* () */
#define D3D_TEST_END_VA               0x001DB420u   /* (number) */
#define D3D_TEST_RESULT_VA            0x001DA880u   /* (number, where the count goes, 0) */
#define D3D_DRAW_VERTICES_VA          0x001DD7D0u   /* (kind, how many, vertices, bytes of each) */
#define D3D_SET_COORDINATES_VA        0x001D89C0u   /* (stage, value), as the next two */
#define D3D_SET_BORDER_COLOUR_VA      0x001D8B40u
#define D3D_SET_KEY_COLOUR_VA         0x001D8B80u
#define D3D_SET_BUMP_VA               0x001D8AD0u   /* (stage, state, value) */
#define STATE_METHODS_VA              0x0022A1F8u   /* uint32_t[0x5C]: the chip's method of each simple state */
#define STATE_CHANGED_BITS_VA         0x0022A148u   /* uint32_t[0x2C]: what a state that waits marks as changed */
#define TEXTURE_CHANGED_BITS_VA       0x0022A0F0u   /* uint32_t[]: the same by texture state, 12 to 21 */
#define STATE_COPIES_VA               0x001E86D0u   /* uint32_t[]: the title's copies, by state */
#define TEXTURE_STATE_COPIES_VA       TEXTURE_0_ADDRESS_U_VA  /* uint32_t[4][32] */
#define STATE_COPY_COLOUR_WRITE_VA    0x001E87DCu
#define STATE_COPY_POINT_SPRITE_VA    0x001E88A8u
#define POINT_STATES_CHANGED          0x900u
#define COLOUR_WRITE_ALL              0x01010101u
enum { METHOD_COLOUR_WRITE = 0x40358, CONSTANT_SPOT_TO_CLIP = 0x24, DRAW_POINTS = 1 };
enum { STATE_FIRST_WAITING = 0x5C, STATE_FIRST_OWN = 0x88 };      /* below: simple ones; from here: a routine each */
enum { TEXTURE_STATE_FIRST_LISTED = 12, TEXTURE_STATE_FIRST_BUMP = 22, TEXTURE_STATE_COORDINATES = 28,
       TEXTURE_STATE_BORDER = 29, TEXTURE_STATE_KEY = 30 };
#define TEST_NOT_READY                0xFFFFFFFFu
#define TEST_NONE                     0xFFFFFFFFu
static const uint32_t k_own_state_setters[] = {       /* (value), by D3DRS_ number from STATE_FIRST_OWN on */
    0x001D8120u, 0x001D8970u, 0x001D84D0u, 0x001D8840u, 0x001D8890u, 0x001D88F0u, 0x001D85D0u, 0x001D93A0u,
    0x001D9430u, 0x001D94D0u, 0x001D8590u, 0x001D8520u, 0x001D8610u, 0x001D8760u, 0x001D87E0u, 0x001D8450u,
    0x001D9710u, 0x001D9790u, 0x001D96B0u, 0x001D96E0u, 0x001D8490u, 0x001D8670u, 0x001D97E0u, 0x001D86E0u,
    0x001D9540u, 0x001D9570u, 0x001D95E0u, 0x001D9650u, 0x001D9670u, 0x001D9690u,
};
enum { OWN_STATE_COUNT = sizeof k_own_state_setters / sizeof k_own_state_setters[0] };

/* what of the queue drawing it keeps, besides RenderQueue */
typedef struct {
    uint8_t  unknown_0x00[0x94];
    uint16_t transform_set;      /* +0x94  the matrix the constants hold, 0xFFFF: none of the queue's */
    uint8_t  unknown_0x96[0x1A];
    uint32_t shaders_set;        /* +0xB0  the same for the two shaders, by their number: a guess */
    uint8_t  unknown_0xB4[0x28];
    uint32_t seen_pixels;        /* +0xDC  what the last test asked for counted */
    uint32_t spot_pixels;        /* +0xE0  and how many its spot has */
} RenderQueueDrawing;
_Static_assert(offsetof(RenderQueueDrawing, shaders_set) == 0xB0, "RenderQueueDrawing layout");
_Static_assert(offsetof(RenderQueueDrawing, spot_pixels) == 0xE0, "RenderQueueDrawing layout");
typedef struct { float x, y, z, size; } TestSpot;

static void state_command(int32_t state, uint32_t value)
{
    if (state < STATE_FIRST_WAITING) {
        guest_call(D3D_SET_SIMPLE_STATE_VA, GUEST(const uint32_t, STATE_METHODS_VA)[state], value, 0, NULL);
        GUEST(uint32_t, STATE_COPIES_VA)[state] = value;
    } else if (state < STATE_FIRST_OWN) {
        GUEST_U32(TEXTURE_STATES_CHANGED_VA) |= GUEST(const uint32_t, STATE_CHANGED_BITS_VA)[state - STATE_FIRST_WAITING];
        GUEST(uint32_t, STATE_COPIES_VA)[state] = value;
    } else if (state < STATE_FIRST_OWN + OWN_STATE_COUNT) {
        d3d_set(k_own_state_setters[state - STATE_FIRST_OWN], value);
    }
}

static void texture_state_command(uint32_t stage, int32_t state, uint32_t value)
{
    const uint32_t words[2] = { stage, value }, bump[3] = { stage, (uint32_t)state, value };
    if (state < TEXTURE_STATE_FIRST_BUMP) {
        const uint32_t changed = state < TEXTURE_STATE_FIRST_LISTED ? 1u << (stage & 31u)
                                                                    : GUEST(const uint32_t, TEXTURE_CHANGED_BITS_VA)[state];
        GUEST_U32(TEXTURE_STATES_CHANGED_VA) |= changed;
        GUEST(uint32_t, TEXTURE_STATE_COPIES_VA)[stage * 32u + (uint32_t)state] = value;
    } else if (state == TEXTURE_STATE_COORDINATES) {
        guest_call(D3D_SET_COORDINATES_VA, 0, 0, 2, words);
    } else if (state == TEXTURE_STATE_BORDER) {
        guest_call(D3D_SET_BORDER_COLOUR_VA, 0, 0, 2, words);
    } else if (state == TEXTURE_STATE_KEY) {
        guest_call(D3D_SET_KEY_COLOUR_VA, 0, 0, 2, words);
    } else if (state < TEXTURE_STATE_COORDINATES) {
        guest_call(D3D_SET_BUMP_VA, 0, 0, 3, bump);
    }
}

static void constants_command(uint32_t number, uint32_t values_va, uint32_t count)
{
    const uint32_t floats = count * 4u;
    if (count == 1)
        guest_call(D3D_SET_CONSTANT_VA, number, values_va, 0, NULL);
    else if (count == 4)
        guest_call(D3D_SET_4_CONSTANTS_VA, number, values_va, 0, NULL);
    else
        guest_call(D3D_SET_CONSTANTS_VA, number, values_va, 1, &floats);
}

static void test_result_command(uint32_t queue_va, float size, uint32_t test)
{
    RenderQueueDrawing *drawing = GUEST(RenderQueueDrawing, queue_va);
    const uint32_t side = (uint32_t)(int32_t)size, count_va = queue_va + (uint32_t)offsetof(RenderQueueDrawing, seen_pixels);

    drawing->spot_pixels = side * side;
    if (test == TEST_NONE) {
        drawing->seen_pixels = 0;
        return;
    }
    drawing->seen_pixels = TEST_NOT_READY;
    do {
        const uint32_t arguments[3] = { test, count_va, 0 };
        guest_call(D3D_TEST_RESULT_VA, 0, 0, 3, arguments);
    } while (GUEST_U32(count_va) == TEST_NOT_READY);
}

/* the spot is one point, with no colour written: only the depths are asked */
static void test_draw_command(uint32_t queue_va, uint32_t entry_va, uint32_t test, uint32_t spot_va)
{
    static const uint32_t no_texture[2] = { 0, 0 };
    const uint32_t points[4] = { DRAW_POINTS, 1, spot_va, (uint32_t)sizeof(TestSpot) };
    RenderQueueDrawing *drawing = GUEST(RenderQueueDrawing, queue_va);

    drawing->shaders_set = 0xFFFFFFFFu;
    drawing->transform_set = 0xFFFFu;
    const int32_t transform = GUEST(const RenderEntry, entry_va)->transform;
    const uint32_t matrix_va = GUEST(const RenderQueue, queue_va)->transforms + (uint32_t)transform * (uint32_t)sizeof(ViewMat4);
    guest_call(D3D_SET_4_CONSTANTS_VA, CONSTANT_SPOT_TO_CLIP, matrix_va, 0, NULL);
    d3d_set(D3D_SET_DEPTH_TEST_VA, 1);
    d3d_set(D3D_SET_VERTEX_SHADER_VA, GUEST_U32(SHADER_PLAIN_VA));
    d3d_set(D3D_SET_PIXEL_SHADER_VA, GUEST_U32(PIXEL_SHADER_SHADOWS_VA));
    simple_state_set(METHOD_COLOUR_WRITE, 0, STATE_COPY_COLOUR_WRITE_VA);
    GUEST_U32(TEXTURE_STATES_CHANGED_VA) |= POINT_STATES_CHANGED;
    GUEST_U32(STATE_COPY_POINT_SPRITE_VA) = 1;
    guest_call(D3D_SET_TEXTURE_VA, 0, 0, 2, no_texture);
    guest_call(D3D_TEST_BEGIN_VA, 0, 0, 0, NULL);
    guest_call(D3D_DRAW_VERTICES_VA, 0, 0, 4, points);
    d3d_set(D3D_TEST_END_VA, test);
    GUEST_U32(TEXTURE_STATES_CHANGED_VA) |= POINT_STATES_CHANGED;
    GUEST_U32(STATE_COPY_POINT_SPRITE_VA) = 0;
    simple_state_set(METHOD_COLOUR_WRITE, COLOUR_WRITE_ALL, STATE_COPY_COLOUR_WRITE_VA);
}

static void commands_run(uint32_t queue_va, uint32_t commands_va, uint32_t entry_va, uint32_t spot_va)
{
    const uint32_t *word = GUEST(const uint32_t, commands_va);
    const float *number = GUEST(const float, commands_va);

    for (uint32_t words = 0;; word += words, number += words) {
        words = 3;
        switch (word[0]) {
        case RENDER_COMMAND_END: return;
        case RENDER_COMMAND_STATE: state_command((int32_t)word[1], word[2]); break;
        case RENDER_COMMAND_TEST_RESULT: test_result_command(queue_va, number[1], word[2]); break;
        case RENDER_COMMAND_TEXTURE: guest_call(D3D_SET_TEXTURE_VA, 0, 0, 2, word + 1); break;
        case RENDER_COMMAND_TARGET: guest_call(D3D_SET_TARGET_VA, 0, 0, 2, word + 1); break;
        case RENDER_COMMAND_VIEWPORT: guest_thiscall(GRAPHICS_SET_VIEWPORT_VA, GUEST_U32(CAMERA_GLOBAL_COPY_VA), 2, word + 1); break;
        case RENDER_COMMAND_CLEAR: guest_thiscall(GRAPHICS_CLEAR_VA, GUEST_U32(CAMERA_GLOBAL_COPY_VA), 2, word + 1); break;
        case RENDER_COMMAND_TEXTURE_STATE:
            texture_state_command(word[1], (int32_t)word[2], word[3]);
            words = 4;
            break;
        case RENDER_COMMAND_CONSTANTS:
            constants_command(word[1] + 0x60u, word[2], word[3]);
            words = 4;
            break;
        case RENDER_COMMAND_TEST_DRAW:
            *GUEST(TestSpot, spot_va) = (TestSpot){ number[2], number[3], number[4], number[1] };
            test_draw_command(queue_va, entry_va, word[5], spot_va);
            words = 6;
            break;
        default: words = 0; break;
        }
    }
}

/* thiscall (commands, entry); ret 8; the spot as local, four saved registers; its caller (0x000EAB20) reads no
 * result. Direct3D's own buffer grows: draw_writes_decline. */
void draw_glue_commands_run(void)
{
    const uint32_t entry = g_esp, commands = guest_arg(0), drawn = guest_arg(1);
    const uint32_t spot = entry - (uint32_t)sizeof(TestSpot);
    g_esp = spot - 16u;
    commands_run(g_ecx, commands, drawn, spot);
    g_esp = entry;
    guest_return(8);
}
