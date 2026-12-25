/*
 * The shared camera at [0x00250E60] (the title's one graphics object, a static at 0x0027D620;
 * [0x00250E5C] holds the same address), the scene nodes it looks through, and the camera
 * manager at [0x00286788]. Vectors are rows: v' = v x M. Partial layouts: unknown_0xNN is
 * padding; every named field has an offsetof assert.
 *
 * What proves a name, where the code alone does not: the script bindings that read or write
 * the field (camera.GetPos 0x112EE0, GetTarget 0x1130A0, GetFOV 0x112F50, SetNearFar
 * 0x112FF0; graphics.SetScreenRatio 0xE38B0, ClearColorBuffer 0xE44A0, SetFilter 0xE3B60,
 * SetFilterColor 0xE3B80, GetMode 0xE3A20, GetRefreshRate 0xE3AB0).
 */
#ifndef DAH_READABLE_TYPES_CAMERA_H
#define DAH_READABLE_TYPES_CAMERA_H

#include "../readable.h"

#define CAMERA_GLOBAL_VA          0x00250E60u
#define CAMERA_GLOBAL_COPY_VA     0x00250E5Cu   /* the graphics code's own pointer to it */
#define CAMERA_MANAGER_GLOBAL_VA  0x00286788u

typedef struct { float m[4][4]; } ViewMat4;
typedef struct { float x, y, z; } ViewVec3;
typedef struct { float x, y; } ViewVec2;

/* The corners of the frustum's near and far rectangles, seen from the camera. +x of view
 * space is the LEFT of the picture: the projection's x scale is negative (0xE0A40). */
enum { CORNER_MINUS_X_TOP, CORNER_MINUS_X_BOTTOM, CORNER_PLUS_X_BOTTOM, CORNER_PLUS_X_TOP, FRUSTUM_SIDES };

/* +0x1F4: graphics.SetScreenRatio. Aspects 4:3 and 4:3; 16:9 and 16:9; 4:3 and 16:9. */
enum { SCREEN_STANDARD = 0, SCREEN_WIDESCREEN = 1, SCREEN_ANAMORPHIC = 2 };

typedef struct {
    uint32_t vtable;                 /* +0x000 */
    uint8_t  unknown_0x004[0x0C];
    ViewMat4 projection;             /* +0x010  built each frame by 0xE0A40; x scale -1 / half_width */
    ViewMat4 view;                   /* +0x050  world to view: x, y up, z depth */
    ViewMat4 inverse_view;           /* +0x090 */
    uint32_t unknown_0x0D0;
    uint32_t frames_drawn;           /* +0x0D4  counted by 0xE9650 */
    uint8_t  clear_colour_buffer;    /* +0x0D8 */
    uint8_t  filter_on;              /* +0x0D9 */
    uint8_t  unknown_0x0DA[2];
    float    filter_colour[4];       /* +0x0DC */
    uint32_t node;                   /* +0x0EC  CameraNode *: the current camera's */
    uint32_t scene;                  /* +0x0F0  Scene * */
    uint32_t sun;                    /* +0x0F4  SunLight *: each pass (0x000F6420) sets it from the scene */
    float    pixel_aspect;           /* +0x0F8  height x frame_aspect / width */
    float    pixels_per_unit;        /* +0x0FC  at depth 1: width / (2 tan(fov / 2)) */
    float    half_width;             /* +0x100  of the view at depth 1 */
    float    half_height;            /* +0x104 */
    float    near_z;                 /* +0x108 */
    float    far_z;                  /* +0x10C */
    float    inverse_near_z;         /* +0x110 */
    ViewVec3 near_corners[FRUSTUM_SIDES];   /* +0x114  world space */
    ViewVec3 far_corners[FRUSTUM_SIDES];    /* +0x144 */
    ViewVec2 footprint[3];           /* +0x174  the view from above: the eye and two far corners */
    float    planes_x[FRUSTUM_SIDES];       /* +0x18C  side planes through the eye, view space, */
    float    planes_y[FRUSTUM_SIDES];       /* +0x19C  unit normals pointing inwards */
    float    planes_z[FRUSTUM_SIDES];       /* +0x1AC */
    uint8_t  unknown_0x1BC[0x1EC - 0x1BC];
    float    frame_aspect;           /* +0x1EC  of the picture as drawn */
    float    screen_aspect;          /* +0x1F0  of the screen it is shown on */
    uint32_t screen_ratio;           /* +0x1F4  SCREEN_... */
    uint32_t scan_mode;              /* +0x1F8  0 progressive, 1 interlaced */
    uint8_t  unknown_0x1FC[0x228 - 0x1FC];
    int32_t  viewport_width;         /* +0x228  pixels */
    int32_t  viewport_height;        /* +0x22C */
    uint32_t unknown_0x230;
    uint8_t  clear_colour[3];        /* +0x234 */
    uint8_t  unknown_0x237;
    uint32_t video_standard;         /* +0x238  0: PAL 50 Hz, 1: PAL 60 Hz, 2: NTSC */
    uint8_t  unknown_0x23C[0x278 - 0x23C];
    uint32_t draw_hooks;             /* +0x278  called by 0xE9650 with 0, 1, 2 round the scene */
    int32_t  frame_multiplier;       /* +0x27C */
    float    size_scale;             /* +0x280  level of detail: the lens's scale / (2 tan(fov / 2)) */
    float    size_bias;              /* +0x284 */
    float    size_scale_raw;         /* +0x288  the lens's own, whatever the field of view */
    float    size_bias_raw;          /* +0x28C */
} SharedCamera;
_Static_assert(offsetof(SharedCamera, projection) == 0x010, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, view) == 0x050, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, inverse_view) == 0x090, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, frames_drawn) == 0x0D4, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, clear_colour_buffer) == 0x0D8, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, filter_on) == 0x0D9, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, filter_colour) == 0x0DC, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, node) == 0x0EC, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, scene) == 0x0F0, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, pixel_aspect) == 0x0F8, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, half_width) == 0x100, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, near_z) == 0x108, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, near_corners) == 0x114, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, far_corners) == 0x144, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, footprint) == 0x174, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, planes_x) == 0x18C, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, planes_z) == 0x1AC, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, frame_aspect) == 0x1EC, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, scan_mode) == 0x1F8, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, viewport_width) == 0x228, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, clear_colour) == 0x234, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, video_standard) == 0x238, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, draw_hooks) == 0x278, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, size_scale) == 0x280, "SharedCamera layout");
_Static_assert(offsetof(SharedCamera, size_bias_raw) == 0x28C, "SharedCamera layout");

/* The sun, or whatever lights a scene from one side. */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    ViewVec3 colour;             /* +0x1C */
    ViewVec3 direction;          /* +0x28  world space */
    ViewVec3 ambient;            /* +0x34 */
} SunLight;
_Static_assert(offsetof(SunLight, direction) == 0x28, "SunLight layout");
_Static_assert(offsetof(SunLight, ambient) == 0x34, "SunLight layout");

/* What a camera node looks through (its +0x18). */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    ViewVec3 target;                 /* +0x1C  the world point looked at */
    float    field_of_view;          /* +0x28  radians, across a 4:3 picture */
    float    near_z;                 /* +0x2C */
    float    far_z;                  /* +0x30 */
    uint32_t unknown_0x34;
    float    unknown_0x38;           /* +0x38  the on-foot camera sets it from its tuning */
    float    size_scale;             /* +0x3C  level of detail */
    float    size_bias;              /* +0x40 */
} CameraLens;
_Static_assert(offsetof(CameraLens, target) == 0x1C, "CameraLens layout");
_Static_assert(offsetof(CameraLens, field_of_view) == 0x28, "CameraLens layout");
_Static_assert(offsetof(CameraLens, near_z) == 0x2C, "CameraLens layout");
_Static_assert(offsetof(CameraLens, size_scale) == 0x3C, "CameraLens layout");

/* A scene node as the camera uses it (the same class as LinkedNode in objects.c). */
enum { CAMERA_NODE_MOVED = 0x02, CAMERA_NODE_VISITED = 0x08, CAMERA_NODE_INVERSE_STALE = 0x10 };

typedef struct {
    uint32_t vtable;                 /* +0x00 */
    uint32_t name;                   /* +0x04  checksum of its name */
    uint32_t parent;                 /* +0x08  the node it hangs from, 0 at the root */
    uint8_t  unknown_0x0C[0x0C];
    uint32_t lens;                   /* +0x18  CameraLens *; on a drawn node, its model */
    uint32_t model_state;            /* +0x1C  on a drawn node, this instance's detail state */
    ViewVec3 position;               /* +0x20  in the parent's space */
    uint32_t flags;                  /* +0x2C */
    uint8_t  unknown_0x30[0x20];
    ViewMat4 world;                  /* +0x50  its last row is the world position */
    ViewMat4 inverse_world;          /* +0x90 */
    float    camera_distance;        /* +0xD0  at the last level-of-detail pass */
} CameraNode;
_Static_assert(offsetof(CameraNode, name) == 0x04, "CameraNode layout");
_Static_assert(offsetof(CameraNode, parent) == 0x08, "CameraNode layout");
_Static_assert(offsetof(CameraNode, lens) == 0x18, "CameraNode layout");
_Static_assert(offsetof(CameraNode, position) == 0x20, "CameraNode layout");
_Static_assert(offsetof(CameraNode, flags) == 0x2C, "CameraNode layout");
_Static_assert(offsetof(CameraNode, world) == 0x50, "CameraNode layout");
_Static_assert(offsetof(CameraNode, inverse_world) == 0x90, "CameraNode layout");
_Static_assert(offsetof(CameraNode, camera_distance) == 0xD0, "CameraNode layout");

static inline uint32_t shared_camera_va(void) { return GUEST_U32(CAMERA_GLOBAL_VA); }

#endif
