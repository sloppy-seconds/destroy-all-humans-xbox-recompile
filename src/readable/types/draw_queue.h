/*
 * The draw queue at [0x00251D6C] (a static at 0x00283740): what the drawables fill each frame
 * and 0x000EBB40 sorts and hands to Direct3D, one entry at a time (0x000EAAE0). An entry names
 * its matrix, lights, fog and material by their numbers in the queue's own arrays, so each
 * drawable first adds a matrix (RenderQueue.transforms), then its entries.
 *
 * How large the arrays are is what the constructor (0x000EBF00) allocates; only the entries are
 * checked against it when one is added. 0x000EBCC0 empties the arrays each frame.
 *
 * Partial layouts: unknown_0xNN is padding; every named field has an offsetof assert. view.c,
 * objects.c, leaves.c and small.c have smaller private views of the same object.
 */
#ifndef DAH_READABLE_TYPES_DRAW_QUEUE_H
#define DAH_READABLE_TYPES_DRAW_QUEUE_H

#include "../readable.h"
#include "camera.h"

#define RENDER_QUEUE_GLOBAL_VA 0x00251D6Cu

enum {
    RENDER_LIGHTINGS   = 0x27000 / 0x9C,     /* 1024 */
    RENDER_REFLECTIONS = 0x30000 / 0xC0,     /* 1024 */
    RENDER_PLACEMENTS  = 0xC000 / 0x30,      /* 1024 */
    RENDER_TRANSFORMS  = 0x10000 / 0x40,     /* 1024 */
    RENDER_ENTRIES     = 0x26000 / 0x4C,     /* 2048 */
    RENDER_MATERIALS   = 0x800 / 4,          /* 512 */
    RENDER_COMMANDS    = 0x20000 / 4,        /* 32768 words */
};

/* How an entry is drawn, and so when: entries are sorted by (view_and_group, layer, depth_key,
 * pass), smallest first (0x000EBB40). */
enum {
    RENDER_LAYER_SOLID       = 1,
    RENDER_LAYER_DECAL       = 2,
    RENDER_LAYER_SHADOW      = 3,            /* shadow volumes, into the stencil buffer */
    RENDER_LAYER_CASTER      = 4,            /* solid things that cast one: after it, so not in it */
    RENDER_LAYER_TINT        = 5,            /* marks the stencil buffer; its colour is laid over that */
    RENDER_LAYER_BLENDED     = 6,
    RENDER_LAYER_GLOW        = 7,            /* no depth test; opacity x visible share of a test spot */
    RENDER_LAYER_REFRACTING  = 8,            /* reads a copy of the picture so far */
};

/* RenderEntry.flags */
enum {
    RENDER_FLAG_1         = 0x1,             /* on meshes and sprites; the queue does not test it */
    RENDER_TRIANGLE_LIST  = 0x2,             /* else a strip */
    RENDER_OTHER_WINDING  = 0x4,
    RENDER_ALPHA_BLEND    = 0x8,
};

#define RENDER_NO_PASS 0xFFFFu
#define RENDER_NOTHING 0xFFFFu               /* a placement's lighting or reflection: none */

/* One thing to draw. */
typedef struct {
    uint32_t shader;             /* +0x00  D3D vertex shader handle; 0: only run the commands */
    uint32_t flags;              /* +0x04  RENDER_... */
    int16_t  transform;          /* +0x08  number of its matrix, or -1 */
    int16_t  placement;          /* +0x0A  number of its RenderPlacement, or -1 */
    uint16_t first_vertex;       /* +0x0C */
    uint16_t vertex_count;       /* +0x0E */
    uint16_t first_index;        /* +0x10 */
    uint16_t primitive_count;    /* +0x12 */
    int16_t  vertex_stride;      /* +0x14 */
    int16_t  second_stride;      /* +0x16 */
    float    opacity;            /* +0x18 */
    uint8_t  write_off;          /* +0x1C  1: no colour, 2: no depth, 4: no depth test */
    uint8_t  unknown_0x1D[3];
    uint32_t vertices;           /* +0x20  D3D vertex buffer */
    uint32_t second_vertices;    /* +0x24  a second one beside it, or 0 */
    uint32_t indices;            /* +0x28  D3D index buffer */
    uint32_t morph_vertices[3];  /* +0x2C  12 bytes a vertex; the first is 0 when there are none */
    uint32_t unknown_0x38;
    uint16_t material;           /* +0x3C  number in RenderQueue.materials */
    uint16_t pass;               /* +0x3E  order among otherwise equal entries */
    uint8_t  layer;              /* +0x40  RENDER_LAYER_... */
    uint8_t  view_and_group;     /* +0x41  4 x view_serial + group */
    uint8_t  unknown_0x42[2];
    int32_t  depth_key;          /* +0x44  1048576 at the near distance, 0 at the far one */
    uint32_t commands;           /* +0x48  words to run before it (RENDER_COMMAND_...), or 0 */
} RenderEntry;
_Static_assert(offsetof(RenderEntry, first_vertex) == 0x0C, "RenderEntry layout");
_Static_assert(offsetof(RenderEntry, vertex_stride) == 0x14, "RenderEntry layout");
_Static_assert(offsetof(RenderEntry, vertices) == 0x20, "RenderEntry layout");
_Static_assert(offsetof(RenderEntry, morph_vertices) == 0x2C, "RenderEntry layout");
_Static_assert(offsetof(RenderEntry, material) == 0x3C, "RenderEntry layout");
_Static_assert(offsetof(RenderEntry, layer) == 0x40, "RenderEntry layout");
_Static_assert(offsetof(RenderEntry, depth_key) == 0x44, "RenderEntry layout");
_Static_assert(offsetof(RenderEntry, commands) == 0x48, "RenderEntry layout");
_Static_assert(sizeof(RenderEntry) == 0x4C, "RenderEntry layout");

typedef struct { float x, y, z, w; } RenderVec4;

/* What the entries of one drawn object share besides the matrix. */
typedef struct {
    RenderVec4 fog_plane;        /* +0x00  in the object's space */
    uint32_t fog_colour;         /* +0x10  the fog's colour record, or 0: no fog */
    uint32_t colour_scale;       /* +0x14  RenderVec4 *, or 0: ones and zeros */
    uint32_t colour_offset;      /* +0x18  RenderVec4 * */
    RenderVec4 morph_weights;    /* +0x1C */
    uint16_t lighting;           /* +0x2C  number of its RenderLighting */
    uint16_t reflection;         /* +0x2E  number of its RenderReflection */
} RenderPlacement;
_Static_assert(offsetof(RenderPlacement, fog_colour) == 0x10, "RenderPlacement layout");
_Static_assert(offsetof(RenderPlacement, lighting) == 0x2C, "RenderPlacement layout");
_Static_assert(sizeof(RenderPlacement) == 0x30, "RenderPlacement layout");

#define RENDER_LAMPS 3

/* The lights on one object, directions in its own space. A shadow volume uses only the first
 * four words: the direction it is drawn out in, and how far. */
typedef struct {
    ViewVec3 sun_direction;      /* +0x00 */
    float    shadow_length;      /* +0x0C */
    ViewVec3 ambient;            /* +0x10 */
    ViewVec3 sun_colour;         /* +0x1C */
    ViewVec3 lamp_colours[RENDER_LAMPS];     /* +0x28 */
    /* +0x4C  the directions again, turned on their side for the vertex programs: the lamps'
     * (as long as the lamp is strong), then the sun's */
    float    directions_x[RENDER_LAMPS + 1];
    float    directions_y[RENDER_LAMPS + 1];
    float    directions_z[RENDER_LAMPS + 1];
    uint8_t  unknown_0x7C[0x9C - 0x7C];
} RenderLighting;
_Static_assert(offsetof(RenderLighting, ambient) == 0x10, "RenderLighting layout");
_Static_assert(offsetof(RenderLighting, lamp_colours) == 0x28, "RenderLighting layout");
_Static_assert(offsetof(RenderLighting, directions_x) == 0x4C, "RenderLighting layout");
_Static_assert(offsetof(RenderLighting, directions_z) == 0x6C, "RenderLighting layout");
_Static_assert(sizeof(RenderLighting) == 0x9C, "RenderLighting layout");

/* Three matrices for the vertex programs, columns first. For a mesh with reflections: its
 * matrix to view space, its matrix to the camera node's space, and that node's world matrix. */
typedef struct {
    ViewMat4 to_view;            /* +0x00  constants 0x18 to 0x1A */
    ViewMat4 to_camera_node;     /* +0x40  constants 0x20 to 0x22 */
    ViewMat4 camera_node_world;  /* +0x80  constants 0x1C to 0x1E */
} RenderReflection;
_Static_assert(sizeof(RenderReflection) == 0xC0, "RenderReflection layout");

typedef struct {
    uint8_t  unknown_0x00[0x14];
    /* +0x14 to +0x4B: the state new entries are given; the same offsets as in RenderEntry */
    int16_t  vertex_stride;
    int16_t  second_stride;      /* +0x16 */
    float    opacity;            /* +0x18 */
    uint8_t  write_off;          /* +0x1C */
    uint8_t  unknown_0x1D[3];
    uint32_t vertices;           /* +0x20 */
    uint32_t second_vertices;    /* +0x24 */
    uint32_t indices;            /* +0x28 */
    uint32_t morph_vertices[3];  /* +0x2C */
    uint32_t unknown_0x38;
    uint16_t material;           /* +0x3C */
    uint8_t  unknown_0x3E[2];
    uint8_t  layer;              /* +0x40 */
    uint8_t  unknown_0x41[3];
    int32_t  depth_key;          /* +0x44 */
    uint32_t entry_commands;     /* +0x48 */

    uint32_t lightings;          /* +0x4C  RenderLighting[RENDER_LIGHTINGS] */
    uint32_t reflections;        /* +0x50  RenderReflection[RENDER_REFLECTIONS] */
    uint32_t placements;         /* +0x54  RenderPlacement[RENDER_PLACEMENTS] */
    uint32_t transforms;         /* +0x58  ViewMat4[RENDER_TRANSFORMS]: object to clip space, turned */
    uint32_t unknown_0x5C;
    uint32_t entries;            /* +0x60  RenderEntry[RENDER_ENTRIES] */
    uint32_t materials;          /* +0x64  RenderMaterial *[RENDER_MATERIALS] */
    uint8_t  keep_write_off;     /* +0x68  new entries take write_off from here, not from their layer */
    uint8_t  unknown_0x69[0x78 - 0x69];
    uint16_t lighting_count;     /* +0x78 */
    uint16_t unknown_0x7A;
    uint16_t reflection_count;   /* +0x7C */
    uint16_t placement_count;    /* +0x7E */
    uint16_t transform_count;    /* +0x80 */
    uint16_t entry_count;        /* +0x82 */
    uint16_t material_count;     /* +0x84 */
    uint8_t  group;              /* +0x86  added to 4 x view_serial: smaller is drawn first */
    uint8_t  group_depth;        /* +0x87  groups put aside in group_stack */
    uint8_t  group_stack[4];     /* +0x88 */
    int16_t  placement;          /* +0x8C  given to new entries */
    uint16_t transform;          /* +0x8E  the same */
    uint16_t pass_serial;        /* +0x90 */
    uint8_t  view_serial;        /* +0x92 */
    uint8_t  unknown_0x93[0xC4 - 0x93];
    uint32_t command_count;      /* +0xC4 */
    uint32_t commands;           /* +0xC8  uint32_t[RENDER_COMMANDS] */
    uint8_t  unknown_0xCC[0xE4 - 0xCC];
    uint32_t visibility_test;    /* +0xE4  number for the next one */
} RenderQueue;
_Static_assert(offsetof(RenderQueue, opacity) == offsetof(RenderEntry, opacity), "RenderQueue layout");
_Static_assert(offsetof(RenderQueue, vertices) == offsetof(RenderEntry, vertices), "RenderQueue layout");
_Static_assert(offsetof(RenderQueue, material) == offsetof(RenderEntry, material), "RenderQueue layout");
_Static_assert(offsetof(RenderQueue, layer) == offsetof(RenderEntry, layer), "RenderQueue layout");
_Static_assert(offsetof(RenderQueue, entry_commands) == offsetof(RenderEntry, commands), "RenderQueue layout");
_Static_assert(offsetof(RenderQueue, lightings) == 0x4C, "RenderQueue layout");
_Static_assert(offsetof(RenderQueue, entries) == 0x60, "RenderQueue layout");
_Static_assert(offsetof(RenderQueue, keep_write_off) == 0x68, "RenderQueue layout");
_Static_assert(offsetof(RenderQueue, lighting_count) == 0x78, "RenderQueue layout");
_Static_assert(offsetof(RenderQueue, reflection_count) == 0x7C, "RenderQueue layout");
_Static_assert(offsetof(RenderQueue, entry_count) == 0x82, "RenderQueue layout");
_Static_assert(offsetof(RenderQueue, group) == 0x86, "RenderQueue layout");
_Static_assert(offsetof(RenderQueue, placement) == 0x8C, "RenderQueue layout");
_Static_assert(offsetof(RenderQueue, view_serial) == 0x92, "RenderQueue layout");
_Static_assert(offsetof(RenderQueue, command_count) == 0xC4, "RenderQueue layout");
_Static_assert(sizeof(RenderQueue) == 0xE8, "RenderQueue layout");

/* The first word of each command (0x000EA0D0 runs them), and what follows it. */
#define RENDER_COMMAND_END            0x342BF109u
#define RENDER_COMMAND_CONSTANTS      0xA73B0E2Eu   /* register - 0x60, address, count */
#define RENDER_COMMAND_TEST_RESULT    0x11635904u   /* spot size (float), test number or -1 */
#define RENDER_COMMAND_TEST_DRAW      0x593D6ED4u   /* spot size, a point (3 floats), test number */
#define RENDER_CONSTANT(reg)          ((uint32_t)((reg) - 0x60))

typedef struct {
    uint8_t  unknown_0x00[0x68];
    float    opacity;            /* +0x68 */
    uint32_t texture;            /* +0x6C  the low half: its number in the texture table */
    uint8_t  unknown_0x70[0x0C];
    uint32_t flags;              /* +0x7C  MATERIAL_... */
    uint8_t  unknown_0x80[8];
    uint16_t slot;               /* +0x88  number in RenderQueue.materials, RENDER_NOTHING until used */
} RenderMaterial;
_Static_assert(offsetof(RenderMaterial, opacity) == 0x68, "RenderMaterial layout");
_Static_assert(offsetof(RenderMaterial, flags) == 0x7C, "RenderMaterial layout");
_Static_assert(offsetof(RenderMaterial, slot) == 0x88, "RenderMaterial layout");

enum {
    MATERIAL_HIDDEN       = 0x00080,
    MATERIAL_BLENDED      = 0x00700,         /* three ways to blend: 0x100, 0x200, 0x400 */
    MATERIAL_SOLID        = 0x00800,         /* solid all the same */
    MATERIAL_SHADER_4     = 0x08000,
    MATERIAL_SHADER_2     = 0x10000,
    MATERIAL_ALPHA_IS_SOLID = 0x40000,       /* a texture with alpha does not make it blended */
    MATERIAL_SHADER_5     = 0x80000,
};

#define RENDER_ITEM_LAMPS 3                  /* 0x000F8040 stops there */

/* One lamp that reaches the object. */
typedef struct {
    float    x, y, z, radius;    /* +0x00 */
    uint32_t node;               /* +0x10  CameraNode * */
    uint32_t light;              /* +0x14  LampLight * */
} RenderLamp;
_Static_assert(sizeof(RenderLamp) == 0x18, "RenderLamp layout");

/* What a drawable is handed (its vtable's +0x10 and +0x14): the scene's pass (0x000F6420) builds
 * one for each visible node. */
typedef struct {
    ViewMat4 object_to_view;     /* +0x00  the node's world matrix x the shared camera's view */
    ViewMat4 second_to_view;     /* +0x40  on a node with flag 0x400: a second copy's (0x000F2680) */
    uint8_t  unknown_0x80[4];
    uint32_t model_state;        /* +0x84  the instance's own state, or 0 */
    uint32_t materials;          /* +0x88  RenderMaterial *[] to use instead, or 0 */
    uint32_t node;               /* +0x8C  RenderNode * */
    uint32_t sun;                /* +0x90  SunLight *, or 0 */
    uint32_t fog;                /* +0x94 */
    int32_t  level;              /* +0x98  of detail */
    RenderLamp lamps[RENDER_ITEM_LAMPS];     /* +0x9C */
    int32_t  lamp_count;         /* +0xE4 */
    uint32_t colour_scale;       /* +0xE8 */
    uint32_t colour_offset;      /* +0xEC */
    float    opacity;            /* +0xF0 */
    float    shadow_length;      /* +0xF4 */
    ViewVec3 centre;             /* +0xF8  of its bounding sphere, in view space */
    float    radius;             /* +0x104 */
} RenderItem;
_Static_assert(offsetof(RenderItem, model_state) == 0x84, "RenderItem layout");
_Static_assert(offsetof(RenderItem, node) == 0x8C, "RenderItem layout");
_Static_assert(offsetof(RenderItem, level) == 0x98, "RenderItem layout");
_Static_assert(offsetof(RenderItem, lamps) == 0x9C, "RenderItem layout");
_Static_assert(offsetof(RenderItem, lamp_count) == 0xE4, "RenderItem layout");
_Static_assert(offsetof(RenderItem, opacity) == 0xF0, "RenderItem layout");
_Static_assert(offsetof(RenderItem, centre) == 0xF8, "RenderItem layout");
_Static_assert(offsetof(RenderItem, radius) == 0x104, "RenderItem layout");

/* The scene node of a drawn thing: CameraNode (camera.h) with the fields drawing reads. */
typedef struct {
    uint8_t  unknown_0x00[0x2C];
    uint32_t flags;              /* +0x2C  RENDER_NODE_... and CAMERA_NODE_... */
    uint8_t  unknown_0x30[4];
    float    size;               /* +0x34 */
    float    inverse_size;       /* +0x38 */
    uint32_t visibility_test;    /* +0x3C  last frame's, for a glow; -1: none */
    uint8_t  unknown_0x40[0x10];
    ViewMat4 world;              /* +0x50 */
    ViewMat4 inverse_world;      /* +0x90 */
} RenderNode;
_Static_assert(offsetof(RenderNode, flags) == offsetof(CameraNode, flags), "RenderNode layout");
_Static_assert(offsetof(RenderNode, size) == 0x34, "RenderNode layout");
_Static_assert(offsetof(RenderNode, visibility_test) == 0x3C, "RenderNode layout");
_Static_assert(offsetof(RenderNode, world) == offsetof(CameraNode, world), "RenderNode layout");
_Static_assert(offsetof(RenderNode, inverse_world) == offsetof(CameraNode, inverse_world), "RenderNode layout");

enum {
    RENDER_NODE_CASTS_SHADOW = 0x0080,
    RENDER_NODE_SECOND_COPY = 0x0400,        /* with 0x800: draw only the copy at second_to_view */
    RENDER_NODE_FIRST_GROUP = 0x0800,        /* before everything else of its view */
    RENDER_NODE_FIRST_SELF  = 0x1000,        /* with 0x800: draw it where it is */
};

#endif
