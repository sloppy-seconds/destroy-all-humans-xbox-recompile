/*
 * The camera: what a frame is seen through (0xE9920), and the manager that owns the scripted
 * and player cameras and says which one is current.
 */
#include "readable.h"
#include "types/camera.h"

#include <stdbool.h>
#include <string.h>

#define MAT4_COPY_VA            0x000D6100u   /* registers: out, matrix */
#define MAT4_IDENTITY_VA        0x000D60A0u   /* registers: matrix */
#define MAT4_MULTIPLY_BY_VA     0x000D6490u   /* registers: a, b: a = a x b */
#define MAT4_INVERSE_RIGID_VA   0x000D69B0u   /* registers: out, matrix */
#define VEC3_CROSS_VA           0x000D5070u   /* registers: out, a; (b) */
#define VEC3_NORMALIZE_VA       0x000D5010u   /* registers: v */
#define VEC3_SCALE_VA           0x000D4A10u   /* registers: out, v; (float) */
#define VEC3_TRANSFORM_POINT_VA 0x000D68C0u   /* registers: out, v; (matrix) */
#define FAST_TAN_VA             0x000D44F0u   /* (float), result on the x87 */
#define TWO_VA                  0x00226194u   /* 2.0f */

static uint32_t float_bits(float f)
{
    uint32_t bits;
    memcpy(&bits, &f, sizeof bits);
    return bits;
}

/* ------------------------------------------------------ the view for a frame */

/* The original's locals the calls below work on, at its own addresses. The rays go from the eye
 * to the corners of the view at depth 1; the enum below is their order in memory. */
enum { RAY_MINUS_X_BOTTOM, RAY_PLUS_X_TOP, RAY_MINUS_X_TOP, RAY_PLUS_X_BOTTOM };

typedef struct {
    uint8_t  unknown_0x00[0x1C];
    ViewVec3 rays[FRUSTUM_SIDES];             /* +0x1C */
    float    view_span;                       /* +0x4C  2 tan(fov / 2) */
    ViewVec3 planes[FRUSTUM_SIDES];           /* +0x50 */
    ViewMat4 axes;                            /* +0x80 */
    ViewVec3 corners[2 * FRUSTUM_SIDES];      /* +0xC0  near ones, then far ones */
} ViewSetupFrame;
_Static_assert(offsetof(ViewSetupFrame, planes) == 0x50, "ViewSetupFrame layout");
_Static_assert(offsetof(ViewSetupFrame, axes) == 0x80, "ViewSetupFrame layout");
_Static_assert(sizeof(ViewSetupFrame) == 0x120, "ViewSetupFrame layout");

/* round the picture, in the order the camera keeps its corners and planes */
static const uint8_t k_ray_of_corner[FRUSTUM_SIDES] = {
    RAY_MINUS_X_TOP, RAY_MINUS_X_BOTTOM, RAY_PLUS_X_BOTTOM, RAY_PLUS_X_TOP
};

/* view = (the camera node's inverse world) x (x, y, z) -> (x, z, -y): the game's world has z up
 * and a camera node looks along its -y, view space has y up and z as depth */
static void view_matrices_set(uint32_t camera_va, uint32_t node_va, uint32_t frame_va)
{
    const uint32_t view_va = camera_va + (uint32_t)offsetof(SharedCamera, view);
    const uint32_t axes_va = frame_va + (uint32_t)offsetof(ViewSetupFrame, axes);
    ViewMat4 *axes = GUEST(ViewMat4, axes_va);

    guest_call(MAT4_COPY_VA, view_va, node_va + (uint32_t)offsetof(CameraNode, inverse_world), 0, NULL);
    guest_thiscall(MAT4_IDENTITY_VA, axes_va, 0, NULL);
    axes->m[1][1] = 0.0f;
    axes->m[2][2] = 0.0f;
    axes->m[2][1] = *GUEST(const float, GAME_FLOAT_1_VA);
    axes->m[1][2] = *GUEST(const float, GAME_FLOAT_MINUS_1_VA);
    guest_call(MAT4_MULTIPLY_BY_VA, view_va, axes_va, 0, NULL);
    guest_call(MAT4_INVERSE_RIGID_VA, camera_va + (uint32_t)offsetof(SharedCamera, inverse_view), view_va, 0, NULL);
}

/* The size of the view at depth 1, t = tan(fov / 2):
 *   pixel_aspect = height x frame_aspect / width
 *   half_height  = (1 / frame_aspect) x t
 *   half_width   = screen_aspect x (1 / frame_aspect) x pixel_aspect x t
 * so a 640 x 480 STANDARD picture has half_width = t. */
static void view_extents_set(SharedCamera *camera, const CameraLens *lens, float *view_span)
{
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    float half_angle, t, width, pixel_aspect, inverse_aspect;
    uint32_t argument;

    camera->near_z = lens->near_z;
    camera->inverse_near_z = one / camera->near_z;
    camera->far_z = lens->far_z;
    half_angle = lens->field_of_view * *GUEST(const float, GAME_FLOAT_HALF_VA);
    argument = float_bits(half_angle);
    guest_thiscall(FAST_TAN_VA, float_bits(camera->far_z), 1, &argument);
    t = (float)guest_pop_st0();

    width = (float)camera->viewport_width;
    *view_span = t * *GUEST(const float, TWO_VA);
    camera->pixels_per_unit = width / *view_span;
    pixel_aspect = ((float)camera->viewport_height * camera->frame_aspect) / width;
    inverse_aspect = one / camera->frame_aspect;
    camera->half_width = ((camera->screen_aspect * inverse_aspect) * pixel_aspect) * t;
    camera->half_height = inverse_aspect * t;
    camera->pixel_aspect = pixel_aspect;
}

/* the side planes: through the eye and two neighbouring corners each, stored by axis */
static void frustum_planes_set(SharedCamera *camera, uint32_t frame_va)
{
    const uint32_t rays_va = frame_va + (uint32_t)offsetof(ViewSetupFrame, rays);
    ViewSetupFrame *frame = GUEST(ViewSetupFrame, frame_va);
    const float w = camera->half_width, h = camera->half_height;
    const float minus_w = 0.0f - w, minus_h = 0.0f - h, one = *GUEST(const float, GAME_FLOAT_1_VA);

    frame->rays[RAY_MINUS_X_BOTTOM] = (ViewVec3){ minus_w, minus_h, one };
    frame->rays[RAY_PLUS_X_TOP]     = (ViewVec3){ w, h, one };
    frame->rays[RAY_MINUS_X_TOP]    = (ViewVec3){ minus_w, h, one };
    frame->rays[RAY_PLUS_X_BOTTOM]  = (ViewVec3){ w, minus_h, one };
    for (uint32_t i = 0; i < FRUSTUM_SIDES; i++) {
        const uint32_t plane_va = frame_va + (uint32_t)(offsetof(ViewSetupFrame, planes) + i * sizeof(ViewVec3));
        const uint32_t next = k_ray_of_corner[(i + 1) % FRUSTUM_SIDES];
        const uint32_t next_va = rays_va + next * (uint32_t)sizeof(ViewVec3);
        guest_call(VEC3_CROSS_VA, plane_va, rays_va + k_ray_of_corner[i] * (uint32_t)sizeof(ViewVec3), 1, &next_va);
        guest_thiscall(VEC3_NORMALIZE_VA, plane_va, 0, NULL);
    }
    for (int i = 0; i < FRUSTUM_SIDES; i++) {
        camera->planes_x[i] = frame->planes[i].x;
        camera->planes_y[i] = frame->planes[i].y;
        camera->planes_z[i] = frame->planes[i].z;
    }
}

/* the eight corners in world space: the rays times the near and the far distance */
static void frustum_corners_set(const SharedCamera *camera, uint32_t camera_va, uint32_t frame_va)
{
    const uint32_t rays_va = frame_va + (uint32_t)offsetof(ViewSetupFrame, rays);
    const uint32_t local_va = frame_va + (uint32_t)offsetof(ViewSetupFrame, corners);
    const uint32_t world_va = camera_va + (uint32_t)offsetof(SharedCamera, near_corners);
    const uint32_t matrix_va = camera_va + (uint32_t)offsetof(SharedCamera, inverse_view);

    for (uint32_t i = 0; i < 2 * FRUSTUM_SIDES; i++) {
        const uint32_t depth = float_bits(i < FRUSTUM_SIDES ? camera->near_z : camera->far_z);
        guest_call(VEC3_SCALE_VA, local_va + i * (uint32_t)sizeof(ViewVec3),
                   rays_va + k_ray_of_corner[i % FRUSTUM_SIDES] * (uint32_t)sizeof(ViewVec3), 1, &depth);
    }
    for (uint32_t i = 0; i < 2 * FRUSTUM_SIDES; i++)
        guest_call(VEC3_TRANSFORM_POINT_VA, world_va + i * (uint32_t)sizeof(ViewVec3),
                   local_va + i * (uint32_t)sizeof(ViewVec3), 1, &matrix_va);
}

/* the triangle the view covers seen from above: the eye and the two far corners of the edge
 * that reaches further, the top one for a camera that looks down (target below the eye) */
static void view_footprint_set(SharedCamera *camera, const CameraLens *lens)
{
    const float *eye = GUEST(const CameraNode, camera->node)->world.m[3];
    const bool looks_down = 0.0f > lens->target.z - eye[2];
    const ViewVec3 *plus_x = &camera->far_corners[looks_down ? CORNER_PLUS_X_TOP : CORNER_PLUS_X_BOTTOM];
    const ViewVec3 *minus_x = &camera->far_corners[looks_down ? CORNER_MINUS_X_TOP : CORNER_MINUS_X_BOTTOM];

    camera->footprint[0] = (ViewVec2){ eye[0], eye[1] };
    camera->footprint[1] = (ViewVec2){ plus_x->x, plus_x->y };
    camera->footprint[2] = (ViewVec2){ minus_x->x, minus_x->y };
}

/* 0x000E9920: set the shared camera up for a frame from the current camera node: the view and
 * its inverse, near and far, the size of the view, the frustum's side planes (view space) and
 * corners (world space), the area it covers on the map, and the level-of-detail scales, which
 * grow as the field of view narrows: size_scale = lens scale / (2 tan(fov / 2)). */
static void camera_view_setup(uint32_t camera_va, uint32_t frame_va)
{
    SharedCamera *camera = GUEST(SharedCamera, camera_va);
    ViewSetupFrame *frame = GUEST(ViewSetupFrame, frame_va);
    const uint32_t node_va = camera->node;
    CameraNode *node = GUEST(CameraNode, node_va);
    const CameraLens *lens = GUEST(const CameraLens, node->lens);

    if (node->flags & CAMERA_NODE_INVERSE_STALE) {
        guest_call(MAT4_INVERSE_RIGID_VA, node_va + (uint32_t)offsetof(CameraNode, inverse_world),
                   node_va + (uint32_t)offsetof(CameraNode, world), 0, NULL);
        node->flags &= ~(uint32_t)CAMERA_NODE_INVERSE_STALE;
    }
    view_matrices_set(camera_va, node_va, frame_va);
    view_extents_set(camera, lens, &frame->view_span);
    frustum_planes_set(camera, frame_va);
    frustum_corners_set(camera, camera_va, frame_va);
    view_footprint_set(camera, lens);
    camera->size_scale = lens->size_scale / frame->view_span;
    camera->size_bias = lens->size_bias;
    camera->size_scale_raw = lens->size_scale;
    camera->size_bias_raw = lens->size_bias;
}

/* thiscall, no arguments; the original aligns its frame to 16 (the multiply wants that) */
void camera_glue_view_setup(void)
{
    const uint32_t entry = g_esp;
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(ViewSetupFrame);
    g_esp = frame;
    camera_view_setup(g_ecx, frame);
    g_esp = entry;
    guest_return(0);
}

int camera_writes_view_setup(GuestRange *out, int max)
{
    const uint32_t camera = g_ecx, node = GUEST(const SharedCamera, camera)->node;
    int n = add_write_range(out, max, 0, camera + (uint32_t)offsetof(SharedCamera, view), 2u * sizeof(ViewMat4));
    n = add_write_range(out, max, n, camera + (uint32_t)offsetof(SharedCamera, pixel_aspect),
                        (uint32_t)(offsetof(SharedCamera, unknown_0x1BC) - offsetof(SharedCamera, pixel_aspect)));
    n = add_write_range(out, max, n, camera + (uint32_t)offsetof(SharedCamera, size_scale), 4u * sizeof(float));
    n = add_write_range(out, max, n, node + (uint32_t)offsetof(CameraNode, flags), sizeof(uint32_t));
    return add_write_range(out, max, n, node + (uint32_t)offsetof(CameraNode, inverse_world), sizeof(ViewMat4));
}

/* ------------------------------------------------------- the camera manager */

#define HEAP_FREE_VA            0x0006B710u   /* (block) */
#define MARK_UP_TREE_VA         0x000E27D0u   /* thiscall (flags) */
#define NODE_ATTACH_VA          0x000E2970u   /* thiscall (child, keep its world place) */
#define NODE_LINKS_RELEASE_VA   0x0002EB60u   /* thiscall (out, first, stop) */
#define CAMERA_EFFECTS_APPLY_VA 0x001133E0u   /* thiscall (step, position, target, up) */
#define WORLD_UP_VA             0x00250A20u   /* (0, 0, 1) */
#define GAME_GLOBAL_VA          0x00286768u

#define MESSAGE_UPDATE          0xBEEFED9Eu   /* once a game step, 0x00104A70 */
#define MESSAGE_LOOK_THROUGH    0xBD7A6353u   /* before a picture is drawn, 0x00105260 */

typedef struct { uint32_t vtable, id; } CameraMessage;

/* A list: its head and its links start alike. `value` is the object a link belongs to. */
typedef struct { uint32_t next, previous, value; } CameraLink;
typedef struct { uint32_t next, previous, unknown_0x08, count; } CameraList;
_Static_assert(sizeof(CameraList) == 0x10, "CameraList layout");

typedef struct {
    uint32_t next, previous;
    uint32_t unknown_0x08;
    uint32_t link_offset;            /* +0x0C  where an effect keeps its CameraLink */
    int32_t  count;                  /* +0x10 */
} CameraEffectList;

typedef struct {
    uint32_t         vtable;         /* +0x00 */
    uint8_t          unknown_0x04[0x0C];
    uint32_t         fixed_camera;   /* +0x10  the one camera.Fixed places */
    uint32_t         current;        /* +0x14  Camera * */
    CameraList       cameras;        /* +0x18  all of them */
    CameraList       waiting;        /* +0x28  those whose node is not in the scene yet */
    uint8_t          in_scene;       /* +0x38  the waiting ones have been put there */
    uint8_t          unknown_0x39[3];
    CameraEffectList effects;        /* +0x3C  shakes and the like */
} CameraManager;
_Static_assert(offsetof(CameraManager, current) == 0x14, "CameraManager layout");
_Static_assert(offsetof(CameraManager, waiting) == 0x28, "CameraManager layout");
_Static_assert(offsetof(CameraManager, in_scene) == 0x38, "CameraManager layout");
_Static_assert(offsetof(CameraManager, effects) == 0x3C, "CameraManager layout");
_Static_assert(offsetof(CameraManager, effects.count) == 0x4C, "CameraManager layout");

typedef struct {
    uint32_t vtable;                 /* +0x00  CameraClass * */
    uint8_t  unknown_0x04[0x0C];
    uint32_t node;                   /* +0x10  CameraNode * */
} Camera;
_Static_assert(offsetof(Camera, node) == 0x10, "Camera layout");

typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t message;                /* +0x08  (CameraMessage *) */
    uint8_t  unknown_0x0C[0x44 - 0x0C];
    uint32_t takes_effects;          /* +0x44  () -> bool */
} CameraClass;
_Static_assert(offsetof(CameraClass, message) == 0x08, "CameraClass layout");
_Static_assert(offsetof(CameraClass, takes_effects) == 0x44, "CameraClass layout");

typedef struct { uint32_t vtable; } CameraEffect;
typedef struct { uint32_t apply; } CameraEffectClass;   /* (step, position, target, up) -> still going */

typedef struct { uint8_t unknown_0x00[8]; uint32_t root; } CameraScene;             /* +0x08 */
_Static_assert(offsetof(CameraScene, root) == 0x08, "CameraScene layout");

typedef struct {
    uint8_t  unknown_0x0000[0x10];
    uint32_t step;                   /* +0x0010  seconds, a float handed on as bits */
    uint8_t  unknown_0x0014[0x303C - 0x14];
    uint8_t  paused;                 /* +0x303C */
} CameraGame;
_Static_assert(offsetof(CameraGame, step) == 0x10, "CameraGame layout");
_Static_assert(offsetof(CameraGame, paused) == 0x303C, "CameraGame layout");

/* 0x001133E0: let every running camera effect change the position, the target and the up vector.
 * An effect that answers false is over: it leaves the list and is freed. The arguments
 * (step, position, target, up) go on to each as they came. */
static void camera_effects_apply(uint32_t manager_va, const uint32_t arguments[4])
{
    const uint32_t head = manager_va + (uint32_t)offsetof(CameraManager, effects);
    CameraEffectList *effects = GUEST(CameraEffectList, head);
    uint32_t at = effects->next;

    while (at != head) {
        CameraLink *link = GUEST(CameraLink, at);
        uint32_t effect = link->value, next, previous;
        const uint32_t apply = GUEST(const CameraEffectClass, GUEST(const CameraEffect, effect)->vtable)->apply;

        if (guest_call(apply, effect, arguments[0], 4, arguments) & 0xFFu) {
            at = link->next;
            continue;
        }
        effect = link->value;
        previous = link->previous;
        next = link->next;
        GUEST(CameraLink, previous)->next = next;
        GUEST(CameraLink, next)->previous = previous;
        *link = (CameraLink){ 0, 0, 0 };
        effects->count--;
        guest_thiscall(HEAP_FREE_VA, effect, 1, &effect);
        at = next;
    }
}

/* thiscall, four arguments; calls go out from below the original's four pushes */
void camera_glue_effects_apply(void)
{
    const uint32_t entry = g_esp;
    const uint32_t arguments[4] = { guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3) };
    g_esp = entry - 16u;
    camera_effects_apply(g_ecx, arguments);
    g_esp = entry;
    guest_return(16);
}

/* 0x001133E0 and 0x00113750 mostly hand over to other objects' virtual functions, which write
 * whatever they write: checked with DAH_READABLE=trace, never by running them twice. */
int camera_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x001138E0: start a camera effect: put it at the end of the manager's list, or free it when
 * more than twelve are running already. Returns its link, or what the free returned. */
#define CAMERA_EFFECTS_FULL 12

static uint32_t camera_effect_add(uint32_t manager_va, uint32_t effect)
{
    const uint32_t head = manager_va + (uint32_t)offsetof(CameraManager, effects);
    CameraEffectList *effects = GUEST(CameraEffectList, head);
    uint32_t last, link;

    if (effects->count > CAMERA_EFFECTS_FULL)
        return guest_thiscall(HEAP_FREE_VA, manager_va, 1, &effect);
    last = effects->previous;
    link = effects->link_offset + effect;
    if (link)
        *GUEST(CameraLink, link) = (CameraLink){ head, last, effect };
    effects->previous = link;
    GUEST(CameraLink, last)->next = link;
    effects->count++;
    return link;
}

/* thiscall, one argument */
void camera_glue_effect_add(void)
{
    const uint32_t entry = g_esp, effect = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = camera_effect_add(g_ecx, effect);
    g_esp = entry;
    guest_return(4);
}

int memory_heap_free_writes(GuestRange *out, int max, uint32_t p);

int camera_writes_effect_add(GuestRange *out, int max)
{
    const uint32_t head = g_ecx + (uint32_t)offsetof(CameraManager, effects);
    const CameraEffectList *effects = GUEST(const CameraEffectList, head);
    int n;
    if (effects->count > CAMERA_EFFECTS_FULL)
        return memory_heap_free_writes(out, max, guest_arg(0));
    n = add_write_range(out, max, 0, head, sizeof(CameraEffectList));
    if (effects->link_offset + guest_arg(0))
        n = add_write_range(out, max, n, effects->link_offset + guest_arg(0), sizeof(CameraLink));
    return add_write_range(out, max, n, effects->previous, sizeof(uint32_t));
}

/* what the effects may change: the original's locals */
typedef struct { ViewVec3 position, target, up; } CameraPose;

/* A game step: the current camera's position and target go through the effects and back into
 * its node and lens (the up vector's changes are dropped, kept). Only while the game runs,
 * and only for a camera that takes effects. */
static void camera_effects_step(uint32_t manager_va, uint32_t pose_va)
{
    const uint32_t camera_va = GUEST(const CameraManager, manager_va)->current;
    const Camera *camera = GUEST(const Camera, camera_va);
    CameraPose *pose = GUEST(CameraPose, pose_va);
    uint32_t node_va, takes;

    pose->position = GUEST(const CameraNode, camera->node)->position;
    pose->target = GUEST(const CameraLens, GUEST(const CameraNode, camera->node)->lens)->target;
    pose->up = *GUEST(const ViewVec3, WORLD_UP_VA);
    if (!GUEST(const CameraGame, GUEST_U32(GAME_GLOBAL_VA))->paused && camera_va) {
        takes = GUEST(const CameraClass, camera->vtable)->takes_effects;
        if (guest_thiscall(takes, camera_va, 0, NULL) & 0xFFu) {
            const uint32_t arguments[4] = {
                GUEST(const CameraGame, GUEST_U32(GAME_GLOBAL_VA))->step,
                pose_va + (uint32_t)offsetof(CameraPose, position),
                pose_va + (uint32_t)offsetof(CameraPose, target),
                pose_va + (uint32_t)offsetof(CameraPose, up),
            };
            guest_thiscall(CAMERA_EFFECTS_APPLY_VA, manager_va, 4, arguments);
        }
    }
    node_va = camera->node;
    GUEST(CameraNode, node_va)->position = pose->position;
    {
        const uint32_t moved = CAMERA_NODE_MOVED;
        guest_thiscall(MARK_UP_TREE_VA, node_va, 1, &moved);
    }
    GUEST(CameraLens, GUEST(const CameraNode, node_va)->lens)->target = pose->target;
}

/* Look through the current camera: its node becomes the shared camera's. The first time, the
 * nodes of the cameras made so far are hung in the scene, and the list of them is emptied;
 * `result_va` takes the emptying's unused answer. */
static void camera_look_through(uint32_t manager_va, uint32_t result_va)
{
    CameraManager *manager = GUEST(CameraManager, manager_va);
    const uint32_t waiting = manager_va + (uint32_t)offsetof(CameraManager, waiting);

    GUEST(SharedCamera, shared_camera_va())->node = GUEST(const Camera, manager->current)->node;
    if (manager->in_scene)
        return;
    for (uint32_t at = manager->waiting.next; at != waiting; at = GUEST(const CameraLink, at)->next) {
        const uint32_t arguments[2] = { GUEST(const Camera, GUEST(const CameraLink, at)->value)->node, 0 };
        const uint32_t scene = GUEST(const SharedCamera, shared_camera_va())->scene;
        guest_thiscall(NODE_ATTACH_VA, GUEST(const CameraScene, scene)->root, 2, arguments);
    }
    {
        const uint32_t arguments[3] = { result_va, manager->waiting.next, waiting };
        guest_thiscall(NODE_LINKS_RELEASE_VA, waiting, 3, arguments);
    }
    manager->in_scene = 1;
}

/* 0x00113750: the camera manager's message handler. An update runs the effects on the current
 * camera, a look-through makes it the one the picture is drawn from; then the current camera
 * gets the message itself: that is where a camera follows its subject. */
static void camera_manager_message(uint32_t manager_va, uint32_t message_va, uint32_t pose_va, uint32_t result_va)
{
    const uint32_t id = GUEST(const CameraMessage, message_va)->id;
    uint32_t camera_va;

    if (id == MESSAGE_LOOK_THROUGH)
        camera_look_through(manager_va, result_va);
    else if (id == MESSAGE_UPDATE)
        camera_effects_step(manager_va, pose_va);
    camera_va = GUEST(const CameraManager, manager_va)->current;
    guest_thiscall(GUEST(const CameraClass, GUEST(const Camera, camera_va)->vtable)->message,
                   camera_va, 1, &message_va);
}

/* thiscall, one argument, whose slot also takes the list release's answer. The pose is the
 * original's locals: 0x24 bytes under the return address; four pushes below them. */
void camera_glue_manager_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    const uint32_t pose = entry - (uint32_t)sizeof(CameraPose);
    g_esp = pose - 16u;
    camera_manager_message(g_ecx, message, pose, entry + 4u);
    g_esp = entry;
    guest_return(4);
}

/* ------------------------------------------------- a lens that looks at a node */

#define SCALAR_COS_VA           0x000D4420u   /* (float), result on the x87 */
#define SCALAR_SIN_VA           0x000D44D0u
#define VEC3_SUB_VA             0x000D4820u   /* registers: out, a; (b): out = a - b */
#define MAT4_LOOK_ALONG_VA      0x000D6370u   /* registers: out, direction */
#define NODE_UPDATE_WORLD_VA    0x000F2850u   /* thiscall */

typedef struct {
    uint8_t  unknown_0x00[0x1C];
    ViewVec3 target;                 /* +0x1C  the world point looked at (CameraLens) */
    uint8_t  unknown_0x28[0x0C];
    float    roll;                   /* +0x34  radians */
    uint8_t  unknown_0x38[0x0C];
    uint32_t target_node;            /* +0x44  CameraNode * to keep looking at, or 0 */
} AimedLens;
_Static_assert(offsetof(AimedLens, target) == offsetof(CameraLens, target), "AimedLens layout");
_Static_assert(offsetof(AimedLens, roll) == 0x34, "AimedLens layout");
_Static_assert(offsetof(AimedLens, target_node) == 0x44, "AimedLens layout");

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    ViewVec3 position;               /* +0x18 */
    ViewVec3 direction;              /* +0x24 */
    ViewMat4 roll;                   /* +0x30 */
    ViewMat4 aim;                    /* +0x70 */
} AimFrame;
_Static_assert(offsetof(AimFrame, roll) == 0x30, "AimFrame layout");
_Static_assert(offsetof(AimFrame, aim) == 0x70, "AimFrame layout");
_Static_assert(sizeof(AimFrame) == 0xB0, "AimFrame layout");

typedef struct { uint8_t unknown_0x00[0x34]; float world_scale[2]; } NodeScale;     /* +0x34  with its inverse */
_Static_assert(offsetof(NodeScale, world_scale) == 0x34, "NodeScale layout");

static float angle_part(uint32_t function_va, float angle)
{
    const uint32_t bits = float_bits(angle);
    guest_thiscall(function_va, bits, 1, &bits);
    return (float)guest_pop_st0();
}

static ViewVec3 node_place(uint32_t node_va)
{
    const float *at = GUEST(const CameraNode, node_va)->world.m[3];
    return (ViewVec3){ at[0], at[1], at[2] };
}

/* the point looked at: the target node's place now, when there is one */
static void lens_target_refresh(uint32_t lens_va)
{
    AimedLens *lens = GUEST(AimedLens, lens_va);
    if (!lens->target_node)
        return;
    if (GUEST(const CameraNode, lens->target_node)->flags & CAMERA_NODE_MOVED)
        guest_thiscall(NODE_UPDATE_WORLD_VA, lens->target_node, 0, NULL);
    lens->target = node_place(lens->target_node);
}

/* 0x000F5790 (a method of the vtable at 0x00234F6C, called when the lens's node has been
 * placed): turn the node's world matrix so that it looks from where it is at the target:
 *   world = roll about the view's y axis x look_along(node - target), at the node's place
 * The one place where a camera's world matrix is made from a point to look at: an eye moved
 * sideways before this would be turned in towards the target. */
static uint32_t lens_aim_node(uint32_t lens_va, uint32_t node_va, uint32_t frame_va)
{
    const uint32_t direction_va = frame_va + (uint32_t)offsetof(AimFrame, direction);
    const uint32_t roll_va = frame_va + (uint32_t)offsetof(AimFrame, roll);
    const uint32_t aim_va = frame_va + (uint32_t)offsetof(AimFrame, aim);
    const uint32_t target_va = lens_va + (uint32_t)offsetof(AimedLens, target);
    const float angle = GUEST(const AimedLens, lens_va)->roll;
    AimFrame *f = GUEST(AimFrame, frame_va);

    guest_call(MAT4_IDENTITY_VA, roll_va, 0, 0, NULL);
    f->roll.m[0][0] = angle_part(SCALAR_COS_VA, angle);
    f->roll.m[2][0] = -angle_part(SCALAR_SIN_VA, angle);
    f->roll.m[0][2] = angle_part(SCALAR_SIN_VA, angle);
    f->roll.m[2][2] = angle_part(SCALAR_COS_VA, angle);
    f->position = node_place(node_va);
    lens_target_refresh(lens_va);
    guest_call(VEC3_SUB_VA, direction_va, frame_va + (uint32_t)offsetof(AimFrame, position), 1, &target_va);
    guest_call(VEC3_NORMALIZE_VA, direction_va, 0, 0, NULL);
    guest_call(MAT4_LOOK_ALONG_VA, aim_va, direction_va, 0, NULL);
    f->aim.m[3][0] = f->position.x;
    f->aim.m[3][1] = f->position.y;
    f->aim.m[3][2] = f->position.z;
    guest_call(MAT4_MULTIPLY_BY_VA, roll_va, aim_va, 0, NULL);
    return guest_call(MAT4_COPY_VA, node_va + (uint32_t)offsetof(CameraNode, world), roll_va, 0, NULL);
}

/* thiscall (node); the original aligns its frame to 16 */
void camera_glue_lens_aim_node(void)
{
    const uint32_t entry = g_esp, node = guest_arg(0);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(AimFrame);
    g_esp = frame;
    g_eax = lens_aim_node(g_ecx, node, frame);
    g_esp = entry;
    guest_return(4);
}

/* The target node's scale and world matrix are what 0x000F2850 writes in it. */
int camera_writes_lens_aim_node(GuestRange *out, int max)
{
    const uint32_t target = GUEST(const AimedLens, g_ecx)->target_node;
    int n = add_write_range(out, max, 0, guest_arg(0) + (uint32_t)offsetof(CameraNode, world), sizeof(ViewMat4));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(AimedLens, target), sizeof(ViewVec3));
    if (!target || !(GUEST(const CameraNode, target)->flags & CAMERA_NODE_MOVED))
        return n;
    n = add_write_range(out, max, n, target + (uint32_t)offsetof(NodeScale, world_scale), 2u * sizeof(float));
    return add_write_range(out, max, n, target + (uint32_t)offsetof(CameraNode, world), sizeof(ViewMat4));
}

/* ---- cameras come and go */

#define CAMERA_MANAGER_CLASS_VA   0x002361B8u
#define CAMERA_LINK_ALLOC_VA      0x0006B6F0u  /* cdecl (bytes) */
#define EFFECT_LINKS_RELEASE_VA   0x000FACE0u  /* thiscall (out, first, stop): the links are not freed */
#define SLOT_OBJECT_DESTROYED_VA  0x00111590u  /* thiscall (): what every slot object does at its end */
typedef struct { uint8_t unknown_0x00[0x40]; uint32_t default_camera; } CameraManagerClass;   /* +0x40: () -> Camera *, or 0 */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t delete_self; } FixedCameraClass;        /* +0x24: (1) */
typedef struct { uint8_t unknown_0x00[0x14]; uint8_t node_goes_in_scene; } CameraPlaced;      /* +0x14, of a Camera */
_Static_assert(offsetof(CameraManagerClass, default_camera) == 0x40, "CameraManagerClass layout");
_Static_assert(offsetof(FixedCameraClass, delete_self) == 0x24, "FixedCameraClass layout");
_Static_assert(offsetof(CameraPlaced, node_goes_in_scene) == 0x14, "CameraPlaced layout");

/* 0x00113200: a camera is no longer to be the current one. The class may name the next one; else it is the
 * last on the list that is not the camera given. Each time the walk meets the camera given it sets none
 * current and the picture is drawn from none, whatever it had found before (kept). */
static void camera_stop_being_current(uint32_t manager_va, uint32_t camera)
{
    CameraManager *manager = GUEST(CameraManager, manager_va);
    const uint32_t cameras = manager_va + (uint32_t)offsetof(CameraManager, cameras);
    if (manager->current != camera)
        return;
    manager->current = 0;
    const uint32_t named = guest_thiscall(GUEST(const CameraManagerClass, manager->vtable)->default_camera, manager_va, 0, NULL);
    if (named) {
        manager->current = named;
        return;
    }
    for (uint32_t at = manager->cameras.next; at != cameras; at = GUEST(const CameraLink, at)->next) {
        const uint32_t other = GUEST(const CameraLink, at)->value;
        manager->current = other == camera ? 0 : other;
        if (other == camera)
            GUEST(SharedCamera, shared_camera_va())->node = 0;
    }
}

/* thiscall, (camera); ret 4; three saved registers; no caller uses a result */
void camera_glue_stop_being_current(void)
{
    const uint32_t entry = g_esp, camera = guest_arg(0);
    g_esp = entry - 12u;
    camera_stop_being_current(g_ecx, camera);
    g_esp = entry;
    guest_return(4);
}

/* the current camera and the shared camera's node; the one method there is in the slot answers 0 */
int camera_writes_stop_being_current(GuestRange *out, int max)
{
    const CameraManager *manager = GUEST(const CameraManager, g_ecx);
    if (manager->current != guest_arg(0))
        return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(CameraManager, current), sizeof(uint32_t));   /* stays */
    if (GUEST(const CameraManagerClass, manager->vtable)->default_camera != 0x000C7CA0u)
        return -1;
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(CameraManager, current), sizeof(uint32_t));
    return add_write_range(out, max, n, shared_camera_va() + (uint32_t)offsetof(SharedCamera, node), sizeof(uint32_t));
}

/* put a new link for a camera at the end of a list. No memory leaves the list with a link at address 0
 * (kept). */
static void camera_list_append(uint32_t list_va, uint32_t camera)
{
    const uint32_t bytes = sizeof(CameraLink), last = GUEST(const CameraList, list_va)->previous;
    const uint32_t link = guest_thiscall(CAMERA_LINK_ALLOC_VA, 0, 1, &bytes);
    if (link)
        *GUEST(CameraLink, link) = (CameraLink){ list_va, last, camera };
    GUEST(CameraList, list_va)->previous = link;
    GUEST(CameraLink, last)->next = link;
    GUEST(CameraList, list_va)->count++;
}

/* 0x001136A0: a new camera: the current one if there is none, on the list, and its node hung in the scene,
 * or on the list of those waiting for that. */
static void camera_add(uint32_t manager_va, uint32_t camera)
{
    CameraManager *manager = GUEST(CameraManager, manager_va);
    if (!manager->current)
        manager->current = camera;
    camera_list_append(manager_va + (uint32_t)offsetof(CameraManager, cameras), camera);
    if (!GUEST(const CameraPlaced, camera)->node_goes_in_scene)
        return;
    if (manager->in_scene) {
        const uint32_t scene = GUEST(const SharedCamera, shared_camera_va())->scene;
        const uint32_t arguments[2] = { GUEST(const Camera, camera)->node, 0 };
        guest_thiscall(NODE_ATTACH_VA, GUEST(const CameraScene, scene)->root, 2, arguments);
    } else {
        camera_list_append(manager_va + (uint32_t)offsetof(CameraManager, waiting), camera);
    }
}

/* thiscall, (camera); ret 4; four saved registers; its caller uses no result. Two allocations, or a node
 * that is told of its new parent: camera_writes_decline. */
void camera_glue_add(void)
{
    const uint32_t entry = g_esp, camera = guest_arg(0);
    g_esp = entry - 16u;
    camera_add(g_ecx, camera);
    g_esp = entry;
    guest_return(4);
}

/* 0x00113620: destroy the camera manager: the fixed camera deleted, the global that says where the manager
 * is cleared, and its three lists emptied. `result_va` takes each emptying's unused answer. */
static void camera_links_release(uint32_t release_va, uint32_t list_va, uint32_t result_va)
{
    const uint32_t arguments[3] = { result_va, GUEST(const CameraList, list_va)->next, list_va };
    guest_thiscall(release_va, list_va, 3, arguments);
}

static void camera_manager_destroy(uint32_t manager_va, uint32_t result_va)
{
    static const uint32_t k_free_too = 1;
    CameraManager *manager = GUEST(CameraManager, manager_va);
    const uint32_t fixed = manager->fixed_camera;
    manager->vtable = CAMERA_MANAGER_CLASS_VA;
    if (fixed)
        guest_thiscall(GUEST(const FixedCameraClass, GUEST_U32(fixed))->delete_self, fixed, 1, &k_free_too);
    manager->fixed_camera = 0;
    GUEST_U32(CAMERA_MANAGER_GLOBAL_VA) = 0;
    camera_links_release(EFFECT_LINKS_RELEASE_VA, manager_va + (uint32_t)offsetof(CameraManager, effects), result_va);
    camera_links_release(NODE_LINKS_RELEASE_VA, manager_va + (uint32_t)offsetof(CameraManager, waiting), result_va);
    camera_links_release(NODE_LINKS_RELEASE_VA, manager_va + (uint32_t)offsetof(CameraManager, cameras), result_va);
    guest_thiscall(SLOT_OBJECT_DESTROYED_VA, manager_va, 0, NULL);
}

/* thiscall, no arguments; one local and one saved register; no result: camera_writes_decline */
void camera_glue_manager_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    camera_manager_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}


/* 0x00111720: make a camera for the camera manager ([0x00286788]) to run, on the node given, or on a new node of its own
 * that looks from (0, -100, 100) at the origin; then hand it to the manager. */
#define MANAGED_CAMERA_VTABLE    0x00236000u
#define MANAGED_CAMERA_BASE_VA   0x00111620u     /* thiscall (): puts it on the world object list */
#define CAMERA_NODE_MAKE_VA      0x000E2300u     /* thiscall () -> the node */
#define CAMERA_LENS_MAKE_VA      0x000F58D0u     /* thiscall () -> the lens */
#define CAMERA_BLOCK_ALLOC_VA    0x0006B6F0u     /* cdecl (bytes) -> block, or 0 */
#define CAMERA_MANAGER_GLOBAL_VA 0x00286788u
#define CAMERA_MANAGER_ADD_VA    0x001136A0u     /* thiscall (camera) */
enum { CAMERA_NODE_BLOCK_BYTES = 0xF0, CAMERA_LENS_BLOCK_BYTES = 0xFC };
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x0C];
    uint32_t node;               /* +0x10  CameraNode * */
    uint8_t  owns_node;          /* +0x14 */
} ManagedCamera;
_Static_assert(offsetof(ManagedCamera, node) == 0x10, "ManagedCamera layout");
_Static_assert(offsetof(ManagedCamera, owns_node) == 0x14, "ManagedCamera layout");

static uint32_t camera_part_make(uint32_t bytes, uint32_t construct_va)
{
    const uint32_t block = guest_call(CAMERA_BLOCK_ALLOC_VA, 0, 0, 1, &bytes);
    return block ? guest_thiscall(construct_va, block, 0, NULL) : 0;
}

static void camera_node_mark_moved(uint32_t node)
{
    const uint32_t moved = CAMERA_NODE_MOVED;
    guest_thiscall(MARK_UP_TREE_VA, node, 1, &moved);
}

static void managed_camera_make_node(ManagedCamera *camera)
{
    camera->node = camera_part_make(CAMERA_NODE_BLOCK_BYTES, CAMERA_NODE_MAKE_VA);
    const uint32_t lens = camera_part_make(CAMERA_LENS_BLOCK_BYTES, CAMERA_LENS_MAKE_VA);
    CameraNode *node = GUEST(CameraNode, camera->node);
    node->lens = lens;
    node->position = (ViewVec3){ 0.0f, -100.0f, 100.0f };
    camera_node_mark_moved(camera->node);
    GUEST(CameraLens, GUEST(const CameraNode, camera->node)->lens)->target = (ViewVec3){ 0.0f, 0.0f, 0.0f };
    camera_node_mark_moved(camera->node);
}

static uint32_t managed_camera_construct(uint32_t camera_va, uint32_t node)
{
    ManagedCamera *camera = GUEST(ManagedCamera, camera_va);
    guest_thiscall(MANAGED_CAMERA_BASE_VA, camera_va, 0, NULL);
    camera->vtable = MANAGED_CAMERA_VTABLE;
    camera->node = node;
    if (!node)
        managed_camera_make_node(camera);
    camera->owns_node = !node;
    guest_thiscall(CAMERA_MANAGER_ADD_VA, GUEST_U32(CAMERA_MANAGER_GLOBAL_VA), 1, &camera_va);
    return camera_va;
}

/* thiscall (node), ret 4; eax = the camera; one saved register. The manager may tell the camera it runs at once, which
 * is that camera's code: camera_writes_decline. */
void camera_glue_managed_camera_construct(void)
{
    const uint32_t entry = g_esp, node = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = managed_camera_construct(g_ecx, node);
    g_esp = entry;
    guest_return(4);
}

/* 0x000F5700 (slot +0x04 of the vtable 0x00234F50): load a lens from its resource: its angle and its two
 * distances (the near one only when it is given), and another object it uses. Its bounding sphere is made
 * two units large round the origin. */
#define LENS_PLACED_LIST_LOAD_VA 0x000E7860u     /* thiscall (resource) */
#define SHARED_OBJECT_GET_VA     0x000E3500u     /* thiscall on the maker (resource) -> object */
#define OBJECT_MAKER_GLOBAL_VA   0x00250EF8u
#define PLACED_MATRIX_SET_VA     0x000D6B40u     /* thiscall (sphere) */
typedef struct {
    uint8_t  unknown_0x00[0xB4];
    float    field_of_view;          /* +0xB4 */
    float    near_z;                 /* +0xB8  0 or less: leave the lens's own */
    float    far_z;                  /* +0xBC */
    uint32_t used;                   /* +0xC0  a resource */
} LensResource;
_Static_assert(offsetof(LensResource, used) == 0xC0, "LensResource layout");
typedef struct {
    uint8_t    unknown_0x00[0x14];
    uint32_t   bounds;               /* +0x14  LensBounds * */
    uint8_t    unknown_0x18[0x2C];
    uint32_t   used;                 /* +0x44 */
} LensLinks;                         /* more of a CameraLens */
_Static_assert(offsetof(LensLinks, used) == 0x44, "LensLinks layout");
typedef struct {
    uint8_t  unknown_0x00[8];
    float    box[15];                /* +0x08 */
    ViewVec3 centre;                 /* +0x44 */
    float    radius;                 /* +0x50 */
} LensBounds;
_Static_assert(offsetof(LensBounds, centre) == 0x44, "LensBounds layout");

static void lens_bounds_set(uint32_t lens_va)
{
    const uint32_t *bounds_slot = &GUEST(const LensLinks, lens_va)->bounds;
    LensBounds *bounds = GUEST(LensBounds, *bounds_slot);
    bounds->centre = (ViewVec3){ 0.0f, 0.0f, 0.0f };
    bounds->radius = *GUEST(const float, TWO_VA);
    const uint32_t bounds_va = *bounds_slot, sphere_va = bounds_va + (uint32_t)offsetof(LensBounds, centre);
    guest_thiscall(PLACED_MATRIX_SET_VA, bounds_va + (uint32_t)offsetof(LensBounds, box), 1, &sphere_va);
}

static void lens_load(uint32_t lens_va, uint32_t resource_va)
{
    CameraLens *lens = GUEST(CameraLens, lens_va);
    const LensResource *resource = GUEST(const LensResource, resource_va);

    guest_thiscall(LENS_PLACED_LIST_LOAD_VA, lens_va, 1, &resource_va);
    GUEST(LensLinks, lens_va)->used = guest_thiscall(SHARED_OBJECT_GET_VA, GUEST_U32(OBJECT_MAKER_GLOBAL_VA), 1, &resource->used);
    lens->field_of_view = resource->field_of_view;
    if (resource->near_z > 0.0f)
        lens->near_z = resource->near_z;
    lens->far_z = resource->far_z;
    lens_bounds_set(lens_va);
}

/* thiscall (resource); ret 4; two saved registers. A class's load slot: the object maker reads no result.
 * The placed list allocates: camera_writes_decline. */
void camera_glue_lens_load(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0);
    g_esp = entry - 8u;
    lens_load(g_ecx, resource);
    g_esp = entry;
    guest_return(4);
}


/* 0x001135A0: construct the camera manager: no cameras, no effects, itself in the global, and the one camera
 * camera.Fixed places. */
#define SLOT_OBJECT_MADE_VA       0x00111620u  /* thiscall (): what every slot object does first */
#define MANAGED_CAMERA_MAKE_VA    0x00111720u  /* thiscall (node, or 0 for a new one) -> the camera */
enum { MANAGED_CAMERA_BYTES = 0x18, CAMERA_EFFECT_LINK_OFFSET = 0x0C };

static void camera_manager_construct(uint32_t manager_va)
{
    static const uint32_t k_bytes = MANAGED_CAMERA_BYTES, k_new_node = 0;
    CameraManager *manager = GUEST(CameraManager, manager_va);
    const uint32_t cameras = manager_va + (uint32_t)offsetof(CameraManager, cameras);
    const uint32_t waiting = manager_va + (uint32_t)offsetof(CameraManager, waiting);
    const uint32_t effects = manager_va + (uint32_t)offsetof(CameraManager, effects);
    guest_thiscall(SLOT_OBJECT_MADE_VA, manager_va, 0, NULL);
    manager->vtable = CAMERA_MANAGER_CLASS_VA;
    manager->current = 0;
    manager->cameras = (CameraList){ cameras, cameras, 0, 0 };
    manager->waiting = (CameraList){ waiting, waiting, 0, 0 };
    manager->in_scene = 0;
    manager->effects = (CameraEffectList){ effects, effects, 0, CAMERA_EFFECT_LINK_OFFSET, 0 };
    GUEST_U32(CAMERA_MANAGER_GLOBAL_VA) = manager_va;
    const uint32_t block = guest_thiscall(CAMERA_BLOCK_ALLOC_VA, 0, 1, &k_bytes);
    manager->fixed_camera = block ? guest_thiscall(MANAGED_CAMERA_MAKE_VA, block, 1, &k_new_node) : 0;
}

/* thiscall, plain ret; two saved registers; eax = the manager. It makes a camera: camera_writes_decline. */
void camera_glue_manager_construct(void)
{
    const uint32_t entry = g_esp, manager = g_ecx;
    g_esp = entry - 8u;
    camera_manager_construct(manager);
    g_esp = entry;
    g_eax = manager;
    guest_return(0);
}

/* 0x00113450: make the scripts' table "camera": fourteen functions, each with the manager as its upvalue.
 * GetDebug is GetCurrent, and the last three do nothing. */
#define CAMERA_LUA_REGISTER_VA    0x001392F0u  /* thiscall (table, name, function, upvalue) */
#define CAMERA_TABLE_NAME_VA      0x002361A0u  /* "camera" */
typedef struct { uint32_t name_va, function_va; } CameraFunction;
static const CameraFunction k_camera_functions[] = {
    { 0x002361A8u, 0x00112EB0u },    /* GetCurrent */
    { 0x0022CC54u, 0x00112EE0u },    /* GetPos */
    { 0x0022D928u, 0x001130A0u },    /* GetTarget */
    { 0x00236198u, 0x00112F50u },    /* GetFOV */
    { 0x00236190u, 0x00112FA0u },    /* SetFOV */
    { 0x00236184u, 0x00112FF0u },    /* SetNearFar */
    { 0x00229580u, 0x00113050u },    /* SetParam */
    { 0x00236178u, 0x00112EB0u },    /* GetDebug */
    { 0x00236170u, 0x00113100u },    /* Fixed */
    { 0x00236168u, 0x00113260u },    /* Resume */
    { 0x00236160u, 0x00113290u },    /* Attach */
    { 0x00236150u, 0x000C7CA0u },    /* EnableFreeLook */
    { 0x00229578u, 0x000C7CA0u },    /* Reset */
    { 0x00236148u, 0x000C7CA0u },    /* Shake */
};

static void camera_functions_register(uint32_t manager, uint32_t lua)
{
    for (size_t i = 0; i < sizeof k_camera_functions / sizeof k_camera_functions[0]; i++) {
        const uint32_t args[4] = { CAMERA_TABLE_NAME_VA, k_camera_functions[i].name_va, k_camera_functions[i].function_va, manager };
        guest_thiscall(CAMERA_LUA_REGISTER_VA, lua, 4, args);
    }
}

/* thiscall (the Lua state), ret 4; two saved registers; its caller reads no result: camera_writes_decline */
void camera_glue_functions_register(void)
{
    const uint32_t entry = g_esp, lua = guest_arg(0);
    g_esp = entry - 8u;
    camera_functions_register(g_ecx, lua);
    g_esp = entry;
    guest_return(4);
}

/* 0x00112EB0 camera.GetCurrent(), 0x00113050 camera.SetParam(camera or nil, name, ...) and 0x00113290
 * camera.Attach(?, name). */
#define CAMERA_LUA_OBJECT_VA      0x00139580u  /* thiscall (index) -> the object behind a userdata, or 0 */
#define CAMERA_LUA_POP_VA         0x001392D0u  /* thiscall (count) */
#define CAMERA_LUA_PUSH_OBJECT_VA 0x00139140u  /* thiscall (object, or 0 for nil) */
#define CAMERA_LUA_TEXT_VA        0x00139520u  /* thiscall (index) -> the string */
#define CAMERA_TEXT_CRC_VA        0x000D54A0u  /* registers: text, 0 */
typedef struct { uint8_t unknown_0x00[0x40]; uint32_t set_parameter; } CameraScriptClass;     /* +0x40  (Lua state, name) */
_Static_assert(offsetof(CameraScriptClass, set_parameter) == 0x40, "CameraScriptClass layout");

static uint32_t camera_lua_object(uint32_t L, uint32_t index) { return guest_thiscall(CAMERA_LUA_OBJECT_VA, L, 1, &index); }
static uint32_t camera_lua_text(uint32_t L, uint32_t index)   { return guest_thiscall(CAMERA_LUA_TEXT_VA, L, 1, &index); }

/* the binding's upvalue, the camera manager, taken off the stack */
static const CameraManager *camera_lua_manager(uint32_t L, uint32_t *manager_va)
{
    static const uint32_t k_one = 1;
    *manager_va = camera_lua_object(L, 0xFFFFFFFFu);
    guest_thiscall(CAMERA_LUA_POP_VA, L, 1, &k_one);
    return GUEST(const CameraManager, *manager_va);
}

static uint32_t lua_camera_get_current(uint32_t L)
{
    uint32_t manager_va;
    const uint32_t current = camera_lua_manager(L, &manager_va)->current;
    guest_thiscall(CAMERA_LUA_PUSH_OBJECT_VA, L, 1, &current);
    return 1;
}

static uint32_t lua_camera_set_param(uint32_t L)
{
    uint32_t manager_va;
    const CameraManager *manager = camera_lua_manager(L, &manager_va);
    const uint32_t given = camera_lua_object(L, 1), camera = given ? given : manager->current;
    const uint32_t name = camera_lua_text(L, 2);
    const uint32_t class_va = GUEST(const Camera, camera)->vtable;
    const uint32_t args[2] = { L, guest_call(CAMERA_TEXT_CRC_VA, name, 0, 0, NULL) };
    guest_thiscall(GUEST(const CameraScriptClass, class_va)->set_parameter, camera, 2, args);
    return 0;
}

/* The camera whose node has the name becomes the current one; with no such camera nothing changes. */
static uint32_t lua_camera_attach(uint32_t L)
{
    uint32_t manager_va;
    camera_lua_manager(L, &manager_va);
    const uint32_t name = guest_call(CAMERA_TEXT_CRC_VA, camera_lua_text(L, 2), 0, 0, NULL);
    const uint32_t end = manager_va + (uint32_t)offsetof(CameraManager, cameras);
    for (uint32_t at = GUEST(const CameraList, end)->next; at != end; at = GUEST(const CameraLink, at)->next) {
        const uint32_t camera = GUEST(const CameraLink, at)->value;
        if (GUEST(const CameraNode, GUEST(const Camera, camera)->node)->name == name) {
            GUEST(CameraManager, manager_va)->current = camera;
            break;
        }
    }
    return 0;
}

/* All three: the Lua state in a register, plain ret; two saved registers (SetParam three); eax = how many
 * results. The state's stack and a camera's own code: camera_writes_decline. */
void camera_glue_lua_get_current(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = lua_camera_get_current(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void camera_glue_lua_set_param(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    g_eax = lua_camera_set_param(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void camera_glue_lua_attach(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = lua_camera_attach(g_ecx);
    g_esp = entry;
    guest_return(0);
}
