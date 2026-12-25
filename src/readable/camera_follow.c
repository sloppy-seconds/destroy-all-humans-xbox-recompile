/*
 * The third-person camera that follows Crypto on foot (types/camera_follow.h; what moves it and
 * when: docs/vr-camera.md). Once per game step its state machine runs one state. A state says
 * which yaw and pitch it wants, then calls the common step (0x4D140), which eases the settings,
 * looks for walls, steps the springs and places the eye.
 */
#include "readable.h"
#include "types/camera_follow.h"

#include <stdbool.h>
#include <string.h>

/* ---- routines called ---- */
#define PAIR_ARRAY_FIND_VA      0x000836E0u   /* this: a state machine; (name) -> found */
#define CAMERA_EYE_VELOCITY_VA  0x0007B880u   /* this: camera; (message) */
#define VEC3_ADD_VA             0x000D4770u   /* registers: out, a; (b) */
#define VEC3_SUB_VA             0x000D4820u   /* registers: out, a; (b): a - b */
#define VEC3_LERP_VA            0x000D4C10u   /* registers: out, a; (b, t) */
#define VEC3_ADD_SCALED_VA      0x000D4B10u   /* registers: v, d; (s): v += d x s */
#define VEC3_LENGTH_VA          0x000D4E40u   /* registers: v; float */
#define VEC3_LENGTH_SQ_VA       0x000D4EA0u   /* registers: v; float */
#define VEC3_NORMALIZE_VA       0x000D5010u   /* registers: v */
#define SCALAR_SQRT_VA          0x000D4160u   /* (x) -> float */
#define SCALAR_ABS_VA           0x000D41A0u   /* (x) -> float */
#define FLOAT_FMOD_VA           0x000D41B0u   /* (x, m) -> float */
#define FAST_SIN_VA             0x000D44D0u   /* (angle) -> float */
#define FAST_ASIN_VA            0x000D4660u   /* (x) -> float */
#define VEC2_ANGLE_VA           0x000D4680u   /* (x, y) -> float */
#define ANGLE_TURN_VA           0x0010EE10u   /* (from, to) -> float, the shorter way */
#define ANGLE_POSITIVE_VA       0x00034F30u   /* (angle) -> float */
#define CLAMP_FLOAT_VA          0x00017EA0u   /* (low, x, high) -> float */
#define QUAT_FROM_AXIS_ANGLE_VA 0x000D55D0u   /* registers: out, axis; (angle) */
#define QUAT_MULTIPLY_VA        0x000D5A00u   /* registers: out, a; (b) */
#define QUAT_TO_MAT4_VA         0x000D58C0u   /* registers: out, quaternion */
#define FACING_ROTATION_VA      0x00111870u   /* this: camera; (quaternion out) */
#define MARK_UP_TREE_VA         0x000E27D0u   /* this: node; (flags) */
#define OBJECT_SET_Z_AXIS_VA    0x000E4D50u   /* this: object; (quaternion) */
#define SPRING_STEP_VA          0x0005BEB0u   /* this: spring; (step, pulls) */
#define ANGLE_SPRING_STEP_VA    0x0005BF00u   /* this: spring; (step, shorter way, pulls) */
#define ANGLE_SPRING_NEAR_VA    0x0005C030u
#define TWEEN_SET_VA            0x0005BDE0u   /* this: tween; (value, start again if it changed) */
#define TWEEN_STEP_VA           0x0005BE40u   /* this: tween; (step) */
#define STICK_TO_SQUARE_VA      0x0004E280u   /* (x address, y address) */
#define OBJECT_BY_ID_VA         0x0010BC40u   /* this: the id's address -> object or 0 */
#define OBJECT_VALUE_BY_ID_VA   0x00109F70u   /* the same of another table */
#define PLAYER_STEADY_VA        0x0007E570u   /* the next eight: this: player */
#define PLAYER_SLOW_VA          0x00081860u
#define PLAYER_FLAG_2_VA        0x0007E620u
#define PLAYER_FLAG_0_VA        0x0007E650u
#define PLAYER_FLAG_4_VA        0x0007E5F0u
#define PLAYER_YAW_VA           0x00081800u   /* -> float */
#define PLAYER_PITCH_VA         0x00081820u   /* -> float */
#define PLAYER_HEADING_VA       0x0007DDB0u   /* -> float */
#define PLAYER_ABOVE_SURFACE_VA 0x0007DDD0u   /* -> float, under 0 below it */
#define PLAYER_EYE_HEIGHT_VA    0x0007E0D0u   /* -> float, 1.2 */
#define PART_FLAG_4_VA          0x00109810u
#define BODY_NODE_ATTRIBUTE_VA  0x0012D350u   /* this: a physics body -> game object */
#define AS_KIND_54473A6E_VA     0x00015620u   /* this: object -> itself or 0 */
#define AS_KIND_6E347C52_VA     0x0004A350u
#define AS_KIND_177F1145_VA     0x0004DCB0u
#define AS_KIND_F90E4ACE_VA     0x0004DCD0u

#define CAMERA_STATE_STEP_VA    0x0004C920u
#define CAMERA_STATE_ASK_VA     0x0004CBE0u
#define CAMERA_SETTINGS_VA      0x0004C4B0u
#define CAMERA_TARGET_SNAP_VA   0x0004C310u
#define CAMERA_REACH_VA         0x0004C710u
#define CAMERA_PLACE_VA         0x0004CF60u
#define CAMERA_COMMON_STEP_VA   0x0004D140u
#define CAMERA_START_POSE_VA    0x0007B7C0u
#define CAMERA_SPRINGS_STEP_VA  0x0004C120u
#define CAMERA_LOOK_AT_SET_VA   0x0004BF90u
#define CONTROL_RESET_VA        0x0004DAC0u
#define CONTROL_STEP_VA         0x0004E960u
#define CONTROL_STICK_VA        0x0004E390u
#define CONTROL_FIND_TARGET_VA  0x0004DFA0u
#define CONTROL_FOLLOW_TARGET_VA 0x0004E6A0u
#define CONTROL_NOTE_TARGET_VA  0x0004DB40u
#define VOLUME_PLACE_VA         0x0007D570u
#define VOLUME_NEAREST_VA       0x0007D520u
#define VOLUME_NEAREST_FULL_VA  0x00129E40u

/* ---- constants of the image ---- */
#define PI_VA               0x00229928u
#define MINUS_PI_VA         0x00229948u
#define TWO_PI_VA           0x0022897Cu
#define TWO_PI_DATA_VA      0x00247438u       /* the control block's own copy, same value */
#define HALF_PI_VA          0x0024735Cu
#define TINY_STEP_VA        0x00229920u       /* 1e-6: steps no longer than this do nothing */
#define TINY_TIME_VA        0x00229898u       /* 1e-6 */
#define STATE_STICK_WAIT_VA 0x002298A8u       /* 0.25 s */
#define AXIS_X_VEC_VA       0x00250A00u       /* (1, 0, 0) */
#define AXIS_Z_VEC_VA       0x00250A20u       /* (0, 0, 1) */
#define ZERO_VEC3_VA        0x00278BECu
#define FLOAT_MAX_VA        0x002374F8u
#define TWO_PI_F            6.28318548f

/* ---- set at start-up (0x1AE3F0 and after) ---- */
#define PITCH_LOWEST_VA     0x0025AB94u       /* -60 degrees */
#define PITCH_NEAR_VA       0x0025AB9Cu       /* 5 degrees: near enough, for yaw too */
#define PITCH_HIGHEST_VA    0x0025ABA0u       /* +20 degrees */
#define TARGET_GAINS_FOLLOW_VA  0x0025ABD0u   /* CameraGains of the look-at point's springs */
#define TARGET_GAINS_SUNK_VA    0x0025ABD8u
#define TARGET_GAINS_FOCUS_VA   0x0025ABE0u
#define TARGET_GAINS_FOCUS_2_VA 0x0025ABE8u
#define TARGET_GAINS_WATCH_VA   0x0025ABF0u
#define TARGET_GAINS_RETURN_VA  0x0025ABF8u

#define CAMERA_GAME_VA      0x00286768u
#define CAMERA_RUNS_VA      0x00258B48u       /* a byte: 0 stops the state machine */
#define MESSAGE_GAME_STEP   0xFAEBB4DCu       /* sent once a game step, with the seconds */
#define NO_OBJECT           0xFFFFFFFFu

/* ---- what the camera reads of others ---- */

typedef struct {
    uint8_t  unknown_0x0000[0x0C];
    float    time;                   /* +0x000C  seconds */
    uint8_t  unknown_0x0010[0x303C - 0x10];
    uint8_t  paused;                 /* +0x303C */
} FollowGame;
_Static_assert(offsetof(FollowGame, time) == 0x0C, "FollowGame layout");
_Static_assert(offsetof(FollowGame, paused) == 0x303C, "FollowGame layout");

typedef struct {
    uint32_t vtable;
    uint32_t id;                     /* +0x04 */
    uint32_t step;                   /* +0x08  seconds, a float handed on as its bits */
} StepMessage;
_Static_assert(offsetof(StepMessage, step) == 0x08, "StepMessage layout");

typedef struct {
    uint8_t  unknown_0x000[0x14];
    uint32_t visible_part;           /* +0x014  embedded; its vtable: VisiblePartClass */
    uint32_t placed_part;            /* +0x018  embedded; its vtable: PlacedPartClass */
    uint32_t tuning;                 /* +0x01C  CameraTuning * */
    uint8_t  unknown_0x020[0x12C - 0x20];
    uint32_t settings;               /* +0x12C  PlayerSettings * */
    uint32_t body;                   /* +0x130  PlayerBody *: the owner of the movement */
    uint32_t camera;                 /* +0x134  FollowCamera * */
    uint32_t targeting;              /* +0x138  PlayerTargeting * */
    uint8_t  unknown_0x13C[0x2F0 - 0x13C];
    uint32_t mirrored_tuning;        /* +0x2F0  MirroredTuning * */
    uint8_t  unknown_0x2F4[8];
    uint32_t mirrored;               /* +0x2FC  0: not mirroring another object */
} CameraPlayer;
_Static_assert(offsetof(CameraPlayer, visible_part) == 0x14, "CameraPlayer layout");
_Static_assert(offsetof(CameraPlayer, placed_part) == 0x18, "CameraPlayer layout");
_Static_assert(offsetof(CameraPlayer, settings) == 0x12C, "CameraPlayer layout");
_Static_assert(offsetof(CameraPlayer, targeting) == 0x138, "CameraPlayer layout");
_Static_assert(offsetof(CameraPlayer, mirrored_tuning) == 0x2F0, "CameraPlayer layout");
_Static_assert(offsetof(CameraPlayer, mirrored) == 0x2FC, "CameraPlayer layout");

typedef struct { uint32_t show, unknown_0x04, set_opacity; } VisiblePartClass;   /* (bool), (float) */
_Static_assert(offsetof(VisiblePartClass, set_opacity) == 8, "VisiblePartClass layout");
typedef struct { uint32_t position; } PlacedPartClass;                           /* () -> ViewVec3 * */

typedef struct {
    uint8_t unknown_0x00[0x50];
    uint8_t invert_pitch, invert_yaw;    /* +0x50, +0x51 */
    uint8_t unknown_0x52[2];
    float   pitch_sensitivity;           /* +0x54 */
    float   yaw_sensitivity;             /* +0x58 */
} PlayerSettings;
_Static_assert(offsetof(PlayerSettings, pitch_sensitivity) == 0x54, "PlayerSettings layout");
_Static_assert(offsetof(PlayerSettings, yaw_sensitivity) == 0x58, "PlayerSettings layout");

typedef struct {
    uint32_t vtable;                 /* PlayerBodyClass * */
    uint8_t  unknown_0x004[0x4C - 4];
    uint32_t mode_flags;             /* +0x04C  BodyModeFlags *, may be 0 */
    uint8_t  unknown_0x050[0x1E0 - 0x50];
    float    heading;                /* +0x1E0  the yaw the movement turns towards */
} PlayerBody;
_Static_assert(offsetof(PlayerBody, mode_flags) == 0x4C, "PlayerBody layout");
_Static_assert(offsetof(PlayerBody, heading) == 0x1E0, "PlayerBody layout");
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t is_slow; } PlayerBodyClass;     /* +0x3C () -> bool */
_Static_assert(offsetof(PlayerBodyClass, is_slow) == 0x3C, "PlayerBodyClass layout");
typedef struct { uint8_t unknown_0x00[8]; uint32_t flags; } BodyModeFlags;            /* +0x08 */
_Static_assert(offsetof(BodyModeFlags, flags) == 8, "BodyModeFlags layout");

typedef struct {
    uint8_t  unknown_0x000[0x494];
    ViewVec3 offset;                 /* +0x494 */
    float    pitch;                  /* +0x4A0 */
} MirroredTuning;
_Static_assert(offsetof(MirroredTuning, pitch) == 0x4A0, "MirroredTuning layout");

typedef struct {
    uint8_t  unknown_0x000[0x58];
    uint32_t ability;                /* +0x058  the ability that owns the lock, may be 0 */
    uint8_t  unknown_0x05C[0x68 - 0x5C];
    ViewVec3 focus;                  /* +0x068 */
    uint8_t  unknown_0x074[0x154 - 0x74];
    uint32_t target_id;              /* +0x154 */
} PlayerTargeting;
_Static_assert(offsetof(PlayerTargeting, ability) == 0x58, "PlayerTargeting layout");
_Static_assert(offsetof(PlayerTargeting, focus) == 0x68, "PlayerTargeting layout");
_Static_assert(offsetof(PlayerTargeting, target_id) == 0x154, "PlayerTargeting layout");

typedef struct { uint8_t unknown_0x00[0x34]; uint8_t targeting; } CameraAbility;      /* +0x34 it began */
_Static_assert(offsetof(CameraAbility, targeting) == 0x34, "CameraAbility layout");

/* An object that can be locked on to. It is asked through two vtables: its own and that of the
 * part embedded at +0xBC. */
typedef struct {
    uint32_t vtable;                 /* +0x00  LockableClass * */
    uint8_t  unknown_0x04[0xB8];
    uint32_t aimed_part;             /* +0xBC  embedded; its vtable: AimedPartClass * */
} Lockable;
_Static_assert(offsetof(Lockable, aimed_part) == 0xBC, "Lockable layout");

typedef struct { uint32_t vtable; } VirtualObject;

typedef struct {
    uint8_t  unknown_0x00[4];
    uint32_t is_valid;               /* +0x04  () -> bool */
    uint32_t remaining;              /* +0x08  () -> float, its health it seems */
    uint8_t  unknown_0x0C[8];
    uint32_t object;                 /* +0x14  () -> the object behind this one, or 0 */
    uint8_t  unknown_0x18[4];
    uint32_t is_kind;                /* +0x1C  (kind) -> bool */
    uint8_t  unknown_0x20[0x20];
    uint32_t is_targetable;          /* +0x40  () -> bool */
} LockableClass;
_Static_assert(offsetof(LockableClass, object) == 0x14, "LockableClass layout");
_Static_assert(offsetof(LockableClass, is_kind) == 0x1C, "LockableClass layout");
_Static_assert(offsetof(LockableClass, is_targetable) == 0x40, "LockableClass layout");

typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t position;               /* +0x1C  () -> ViewVec3 * */
    uint8_t  unknown_0x20[0x24];
    uint32_t id;                     /* +0x44  () -> id */
} AimedPartClass;
_Static_assert(offsetof(AimedPartClass, position) == 0x1C, "AimedPartClass layout");
_Static_assert(offsetof(AimedPartClass, id) == 0x44, "AimedPartClass layout");

typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t flags; } FlaggedPart;           /* +0x1C PartFlags * */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t flags; } PartFlags;             /* +0x14 */
_Static_assert(offsetof(FlaggedPart, flags) == 0x1C, "FlaggedPart layout");
_Static_assert(offsetof(PartFlags, flags) == 0x14, "PartFlags layout");

/* ---- small helpers ---- */

static uint32_t float_bits(float f)
{
    uint32_t bits;
    memcpy(&bits, &f, sizeof bits);
    return bits;
}

static float game_float(uint32_t va) { return *GUEST(const float, va); }

/* A routine that takes no object and answers with a float. (Passing 0 for the register that
 * would hold one says so to DAH_READABLE=trace.) */
static double call_float(uint32_t va, unsigned count, const uint32_t *arguments)
{
    guest_thiscall(va, 0, count, arguments);
    return guest_pop_st0();
}

static double call_float_1(uint32_t va, float x)
{
    const uint32_t argument = float_bits(x);
    return call_float(va, 1, &argument);
}

static double magnitude(float x) { return call_float_1(SCALAR_ABS_VA, x); }

/* the angle of (x, y): atan2(y, x) */
static double direction_of(float x, float y)
{
    const uint32_t arguments[2] = { float_bits(x), float_bits(y) };
    return call_float(VEC2_ANGLE_VA, 2, arguments);
}

/* a question to an object, answered with yes or no / a float */
static bool ask(uint32_t va, uint32_t object) { return (guest_thiscall(va, object, 0, NULL) & 0xFFu) != 0; }

static double ask_float(uint32_t va, uint32_t object)
{
    guest_thiscall(va, object, 0, NULL);
    return guest_pop_st0();
}

/* where the player is */
static ViewVec3 player_position(uint32_t player_va)
{
    const uint32_t part = player_va + (uint32_t)offsetof(CameraPlayer, placed_part);
    const uint32_t vtable = GUEST(const VirtualObject, part)->vtable;
    return *GUEST(const ViewVec3, guest_thiscall(GUEST(const PlacedPartClass, vtable)->position, part, 0, NULL));
}

static const CameraTuning *player_tuning(uint32_t player_va)
{
    return GUEST(const CameraTuning, GUEST(const CameraPlayer, player_va)->tuning);
}

/* the point the camera looks at with nothing eased: the player's position plus the offset */
static void unsprung_target(uint32_t camera_va, uint32_t player_va, uint32_t out_va)
{
    const uint32_t offset = camera_va + (uint32_t)offsetof(FollowCamera, offset);
    *GUEST(ViewVec3, out_va) = player_position(player_va);
    guest_call(VEC3_ADD_VA, out_va, out_va, 1, &offset);
}

static void node_moved(uint32_t node_va)
{
    const uint32_t flags = CAMERA_NODE_MOVED;
    guest_thiscall(MARK_UP_TREE_VA, node_va, 1, &flags);
}

/* the look-at point as the springs have it */
static ViewVec3 sprung_target(const FollowCamera *camera)
{
    return (ViewVec3){ camera->target[AXIS_X].value, camera->target[AXIS_Y].value,
                       camera->target[AXIS_Z].value };
}

/* ---- what the routines write ---- */

/* Changing state (0x4C920 with a step of 0) stays inside the camera and its control block: the
 * handlers' exit and enter branches store nowhere else, and their step branches do nothing for a
 * step of 0 but ask for one more state (FOLLOW and SUNK, each of the other). Not so INITIAL's
 * enter (see camera_start_ranges) and RETURN's step (0x4D140: the physics volume). */
static int camera_change_ranges(GuestRange *out, int max, int n, uint32_t camera_va)
{
    const uint32_t control = GUEST(const FollowCamera, camera_va)->control;
    n = add_write_range(out, max, n, camera_va, sizeof(FollowCamera));
    return control ? add_write_range(out, max, n, control, sizeof(CameraControl)) : n;
}

/* the node's position and look-at point, and the flags of it and of every node above it */
static int camera_pose_ranges(GuestRange *out, int max, int n, uint32_t node_va)
{
    n = add_write_range(out, max, n, node_va + (uint32_t)offsetof(CameraNode, position), sizeof(ViewVec3));
    n = add_write_range(out, max, n, GUEST(const CameraNode, node_va)->lens + (uint32_t)offsetof(CameraLens, target),
                        sizeof(ViewVec3));
    for (uint32_t at = node_va; at && n >= 0; at = GUEST(const CameraNode, at)->parent)
        n = add_write_range(out, max, n, at + (uint32_t)offsetof(CameraNode, flags), sizeof(uint32_t));
    return n;
}

/* the whole camera, whatever the path */
int camera_follow_writes_camera(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(FollowCamera));
}

int camera_follow_writes_control(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(CameraControl));
}

/* the control block, and the first argument, which the original uses as a local */
int camera_follow_writes_control_and_argument(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(CameraControl));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
}

int camera_follow_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* Routines that run a state with a real step, or hand over to the renderer's or the physics
 * engine's virtual functions: checked with DAH_READABLE=trace, never by running them twice. */
int camera_follow_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* ---------------------------------------------------------------- the state machine */

static void state_send(uint32_t state, uint32_t owner, uint32_t message, uint32_t argument)
{
    const uint32_t arguments[2] = { message, argument };
    guest_thiscall(GUEST(const CameraState, state)->handler, owner, 2, arguments);
}

/* 0x0004C920: one step of a state machine: if another state was asked for, leave the old one
 * and enter it; then step the current one, unless entering it asked for yet another. Many
 * objects have one of these; the owner is the camera when the camera calls. */
static void state_machine_step(uint32_t machine_va, uint32_t owner, uint32_t step_bits)
{
    CameraStateMachine *machine = GUEST(CameraStateMachine, machine_va);

    if (machine->requested) {
        uint32_t left;
        if (machine->current && !machine->hold_exit)
            state_send(machine->current, owner, CAMERA_MESSAGE_EXIT, 0);
        left = machine->current;
        machine->current = machine->requested;      /* read now: leaving may have changed it */
        machine->hold_exit = 0;
        machine->previous = left;
        machine->requested = 0;
        state_send(machine->current, owner, CAMERA_MESSAGE_ENTER, 0);
        if (machine->requested)
            return;
    }
    state_send(machine->current, owner, CAMERA_MESSAGE_STEP, step_bits);
}

/* thiscall, two arguments (the owner, the step); ret 8; two registers saved */
void camera_follow_glue_state_step(void)
{
    const uint32_t entry = g_esp, owner = guest_arg(0), step = guest_arg(1);
    g_esp = entry - 8u;
    state_machine_step(g_ecx, owner, step);
    g_esp = entry;
    guest_return(8);
}

/* look a state up and, when the machine has it, change to it now */
static void camera_state_enter(uint32_t camera_va, uint32_t state)
{
    const uint32_t machine = camera_va + (uint32_t)offsetof(FollowCamera, states);
    if (guest_thiscall(PAIR_ARRAY_FIND_VA, machine, 1, &state) & 0xFFu) {
        const uint32_t arguments[2] = { camera_va, 0 };
        guest_thiscall(CAMERA_STATE_STEP_VA, machine, 2, arguments);
    }
}

/* 0x0004CBE0: ask the camera for a state. FOCUS_2 is never given. While the camera is going
 * back behind the player (RETURN) only FOCUS and WATCH may interrupt it. The state it is in is
 * not entered again. `force` drops the last two rules. */
static void camera_state_ask(uint32_t camera_va, uint32_t state, bool force)
{
    const CameraStateMachine *states = &GUEST(const FollowCamera, camera_va)->states;

    if (state == CAMERA_STATE_FOCUS_2)
        return;
    if (!force) {
        if (GUEST(const CameraState, states->current)->name == CAMERA_STATE_RETURN
            && state != CAMERA_STATE_FOCUS && state != CAMERA_STATE_WATCH)
            return;
        if (states->current && GUEST(const CameraState, states->current)->name == state)
            return;
    }
    camera_state_enter(camera_va, state);
}

/* thiscall, two arguments (the state's name, force as a byte); ret 8; two registers saved */
void camera_follow_glue_state_ask(void)
{
    const uint32_t entry = g_esp, state = guest_arg(0);
    const bool force = (guest_arg(1) & 0xFFu) != 0;
    g_esp = entry - 8u;
    camera_state_ask(g_ecx, state, force);
    g_esp = entry;
    guest_return(8);
}

/* INITIAL and RETURN write more than a change of state does; nothing asks for them here (every
 * caller passes one of the other names). */
int camera_follow_writes_state_ask(GuestRange *out, int max)
{
    const uint32_t state = guest_arg(0);
    if (state == CAMERA_STATE_INITIAL || state == CAMERA_STATE_RETURN)
        return -1;
    return camera_change_ranges(out, max, 0, g_ecx);
}

/* 0x0004CC50: start the camera over. */
static void camera_restart(uint32_t camera_va) { camera_state_enter(camera_va, CAMERA_STATE_INITIAL); }

/* thiscall, no arguments; two registers saved */
void camera_follow_glue_restart(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    camera_restart(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0004C9C0: the camera's message handler. On the game step, unless the game is paused or the
 * camera is stopped, it runs its state; every message then goes on to the eye's velocity. */
static void camera_message(uint32_t camera_va, uint32_t message_va)
{
    const StepMessage *message = GUEST(const StepMessage, message_va);

    if (!GUEST(const FollowGame, GUEST_U32(CAMERA_GAME_VA))->paused
        && message->id == MESSAGE_GAME_STEP && *GUEST(const uint8_t, CAMERA_RUNS_VA)) {
        const uint32_t arguments[2] = { camera_va, message->step };
        guest_thiscall(CAMERA_STATE_STEP_VA, camera_va + (uint32_t)offsetof(FollowCamera, states), 2, arguments);
    }
    guest_thiscall(CAMERA_EYE_VELOCITY_VA, camera_va, 1, &message_va);
}

/* thiscall, one argument; ret 4; two registers saved */
void camera_follow_glue_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 8u;
    camera_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

/* ---------------------------------------------------------------- questions */

/* 0x00081860: is the player moving slowly, or was he just now? His body answers (0x50C50). */
static uint32_t player_is_slow(uint32_t player_va)
{
    const uint32_t body = GUEST(const CameraPlayer, player_va)->body;
    const uint32_t vtable = GUEST(const VirtualObject, body)->vtable;
    return guest_thiscall(GUEST(const PlayerBodyClass, vtable)->is_slow, body, 0, NULL);
}

/* thiscall, a tail jump: the callee's answer is ours */
void camera_follow_glue_player_is_slow(void)
{
    g_eax = player_is_slow(g_ecx);
    guest_return(0);
}

/* 0x0007DDB0: the yaw the player's movement turns him towards. */
static float player_heading(const CameraPlayer *player) { return GUEST(const PlayerBody, player->body)->heading; }

void camera_follow_glue_player_heading(void)
{
    const double heading = player_heading(GUEST(const CameraPlayer, g_ecx));
    guest_return(0);
    guest_return_st0(heading);
}

/* 0x0007E5F0: bit 4 of the flags of the player's movement mode, 0 when it has none. While it is
 * set the sunk camera does not swing round. */
static uint32_t player_mode_flag_4(const CameraPlayer *player)
{
    const uint32_t mode = GUEST(const PlayerBody, player->body)->mode_flags;
    return mode ? (GUEST(const BodyModeFlags, mode)->flags >> 4) & 1u : 0u;
}

void camera_follow_glue_player_mode_flag_4(void)
{
    g_eax = player_mode_flag_4(GUEST(const CameraPlayer, g_ecx));
    guest_return(0);
}

/* 0x00109810: bit 4 of an object's flags; the camera does not follow a target that has it. */
static uint32_t object_part_flag_4(const FlaggedPart *part)
{
    return (GUEST(const PartFlags, part->flags)->flags >> 4) & 1u;
}

void camera_follow_glue_object_part_flag_4(void)
{
    g_eax = object_part_flag_4(GUEST(const FlaggedPart, g_ecx));
    guest_return(0);
}

static bool object_is_kind(uint32_t object, uint32_t kind)
{
    const uint32_t vtable = GUEST(const VirtualObject, object)->vtable;
    return (guest_thiscall(GUEST(const LockableClass, vtable)->is_kind, object, 1, &kind) & 0xFFu) != 0;
}

/* 0x0004DCB0, 0x0004DCD0: the object itself when it is of the kind, else 0. What the two kinds
 * are is not known. */
static uint32_t as_kind(uint32_t object, uint32_t kind)
{
    return object && object_is_kind(object, kind) ? object : 0;
}

/* thiscall, no arguments; one register saved */
void camera_follow_glue_as_kind_177f1145(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = as_kind(g_ecx, 0x177F1145u);
    g_esp = entry;
    guest_return(0);
}

void camera_follow_glue_as_kind_f90e4ace(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = as_kind(g_ecx, 0xF90E4ACEu);
    g_esp = entry;
    guest_return(0);
}

/* ---------------------------------------------------------------- angles */

/* 0x00034F30: an angle brought into 0..2 pi. */
static double angle_positive(float angle)
{
    const uint32_t arguments[2] = { float_bits(angle), float_bits(TWO_PI_F) };
    double turned = call_float(FLOAT_FMOD_VA, 2, arguments);
    if (turned < (double)game_float(GAME_FLOAT_0_VA))
        turned = x87_add(turned, game_float(TWO_PI_VA));
    return turned;
}

/* one argument; ret 4; the angle comes back on the x87 */
void camera_follow_glue_angle_positive(void)
{
    const uint32_t bits = guest_arg(0);
    float angle;
    double result;
    memcpy(&angle, &bits, sizeof angle);
    result = angle_positive(angle);
    guest_return(4);
    guest_return_st0(result);
}

/* 0x0005C030: is a spring's value within `tolerance` of its target? An angle counts the shorter
 * way round (`wraps`). For an angle `arc` is left holding one of the two ways (kept):
 *     a, t = value and target in 0..2 pi
 *     a < t:  t - a  or  2 pi - t + a (this one in arc)
 *     else:   2 pi - a + t  or  a - t (this one in arc) */
static bool spring_near(const CameraSpring *spring, float tolerance, bool wraps, float *arc)
{
    const float turn = game_float(TWO_PI_VA);
    float value, target;
    double one_way;

    if (!wraps)
        return magnitude((float)x87_sub(spring->target, spring->value)) < (double)tolerance;
    value = (float)angle_positive(spring->value);
    target = (float)angle_positive(spring->target);
    if (value < target) {
        one_way = x87_sub(target, value);
        *arc = (float)x87_add(x87_sub(turn, target), value);
    } else {
        one_way = x87_add(x87_sub(turn, value), target);
        *arc = (float)x87_sub(value, target);
    }
    return one_way < (double)tolerance || *arc < tolerance;
}

/* thiscall, two arguments (the tolerance, wraps as a byte, whose slot takes the arc); ret 8;
 * answers 1 or 0; one local and one register saved */
void camera_follow_glue_spring_near(void)
{
    const uint32_t entry = g_esp;
    const float tolerance = *GUEST(const float, entry + 4u);
    const bool wraps = (guest_arg(1) & 0xFFu) != 0;
    g_esp = entry - 8u;
    g_eax = spring_near(GUEST(const CameraSpring, g_ecx), tolerance, wraps, GUEST(float, entry + 8u)) ? 1u : 0u;
    g_esp = entry;
    guest_return(8);
}

int camera_follow_writes_spring_near(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 8u, sizeof(uint32_t));
}

/* ---------------------------------------------------------------- the look-at point */

/* 0x0004C310: put the look-at point's springs at rest on the player, after he was moved. */
static void camera_target_snap(uint32_t camera_va, uint32_t local_va)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);
    const ViewVec3 *at = GUEST(const ViewVec3, local_va);

    unsprung_target(camera_va, camera->player, local_va);
    camera->target[AXIS_X].value = camera->target[AXIS_X].target = at->x;
    camera->target[AXIS_X].velocity = 0.0f;
    camera->target[AXIS_Y].value = camera->target[AXIS_Y].target = at->y;
    camera->target[AXIS_Y].velocity = 0.0f;
    camera->target[AXIS_Z].value = camera->target[AXIS_Z].target = at->z;
    camera->target[AXIS_Z].velocity = 0.0f;
}

/* thiscall, no arguments; a vector of locals and one register saved */
void camera_follow_glue_target_snap(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    camera_target_snap(g_ecx, entry - (uint32_t)sizeof(ViewVec3));
    g_esp = entry;
    guest_return(0);
}

int camera_follow_writes_target(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(FollowCamera, target),
                           AXES * sizeof(CameraSpring));
}

/* 0x0004C120: step the three springs of a point. */
static void point_springs_step(uint32_t springs_va, uint32_t step_bits, uint32_t pulls)
{
    const uint32_t arguments[2] = { step_bits, pulls };
    for (uint32_t axis = 0; axis < AXES; axis++)
        guest_thiscall(SPRING_STEP_VA, springs_va + axis * (uint32_t)sizeof(CameraSpring), 2, arguments);
}

/* thiscall, two arguments (the step, pulls: handed on whole); ret 8; three registers saved */
void camera_follow_glue_point_springs_step(void)
{
    const uint32_t entry = g_esp, step = guest_arg(0), pulls = guest_arg(1);
    g_esp = entry - 12u;
    point_springs_step(g_ecx, step, pulls);
    g_esp = entry;
    guest_return(8);
}

int camera_follow_writes_point_springs(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, AXES * sizeof(CameraSpring));
}

/* 0x0004BF90: look at a point: store it in the lens and mark the node changed. */
static void camera_look_at_set(const FollowCamera *camera, const ViewVec3 *point, uint32_t *argument)
{
    ViewVec3 *target = &GUEST(CameraLens, GUEST(const CameraNode, camera->node)->lens)->target;
    target->x = point->x;
    target->y = point->y;
    target->z = point->z;
    *argument = CAMERA_NODE_MOVED;
    node_moved(camera->node);
}

/* thiscall, one argument, whose slot becomes the argument of the routine it jumps on to; ret 4 */
void camera_follow_glue_look_at_set(void)
{
    camera_look_at_set(GUEST(const FollowCamera, g_ecx), GUEST(const ViewVec3, guest_arg(0)),
                       GUEST(uint32_t, g_esp + 4u));
    guest_return(4);
}

int camera_follow_writes_look_at_set(GuestRange *out, int max)
{
    const int n = camera_pose_ranges(out, max, 0, GUEST(const FollowCamera, g_ecx)->node);
    return add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
}

/* ---------------------------------------------------------------- settings */

static void tween_set(uint32_t tween_va, float value)
{
    const uint32_t arguments[2] = { float_bits(value), 1 };
    guest_thiscall(TWEEN_SET_VA, tween_va, 2, arguments);
}

static void tween_step(uint32_t tween_va, float step)
{
    const uint32_t argument = float_bits(step);
    guest_thiscall(TWEEN_STEP_VA, tween_va, 1, &argument);
}

/* The pitch and offset wanted now: the tuning's, its second pair when the player's controller
 * says so (0x7E570; what it asks is not known) and he is not slow, or those of the object he
 * mirrors. */
static void camera_settings_read(uint32_t player_va, const CameraTuning *tuning, float *pitch, ViewVec3 *offset)
{
    const CameraPlayer *player = GUEST(const CameraPlayer, player_va);

    *pitch = tuning->default_pitch;
    *offset = tuning->offset;
    if (ask(PLAYER_STEADY_VA, player_va) && !ask(PLAYER_SLOW_VA, player_va)) {
        *pitch = tuning->steady_pitch;
        *offset = tuning->steady_offset;
    } else if (player->mirrored) {
        const MirroredTuning *other = GUEST(const MirroredTuning, player->mirrored_tuning);
        *pitch = other->pitch;
        *offset = other->offset;
    }
}

/* a countdown: down by `amount`, not under 0 (a NaN becomes 0) */
static float counted_down(float left, double amount)
{
    const float zero = game_float(GAME_FLOAT_0_VA);
    const double rest = x87_sub(left, amount);
    return zero < rest ? (float)rest : zero;
}

#define PITCH_EASE_RATE_VA    0x0024731Cu     /* 9 a second */
#define DISTANCE_EASE_RATE_VA 0x00247320u     /* 1 */
#define OFFSET_EASE_RATE_VA   0x00247318u     /* 1 */
#define WAIT_EXTRA_RATE_VA    0x0024734Cu     /* 0.05 */

/* 0x0004C4B0: ease the default pitch, the target's offset and the distance towards their
 * settings, and run the countdowns. SUNK sets its own distance. */
static void camera_settings_step(uint32_t camera_va, float dt)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);
    const CameraTuning *tuning = player_tuning(camera->player);
    const uint32_t offsets = camera_va + (uint32_t)offsetof(FollowCamera, offset_ease);
    const uint32_t pitches = camera_va + (uint32_t)offsetof(FollowCamera, default_pitch);
    const uint32_t distances = camera_va + (uint32_t)offsetof(FollowCamera, distance);
    float pitch, offset_step;
    ViewVec3 offset;

    camera_settings_read(camera->player, tuning, &pitch, &offset);
    tween_set(pitches, pitch);
    tween_set(offsets + AXIS_X * (uint32_t)sizeof(CameraTween), offset.x);
    tween_set(offsets + AXIS_Y * (uint32_t)sizeof(CameraTween), offset.y);
    tween_set(offsets + AXIS_Z * (uint32_t)sizeof(CameraTween), offset.z);
    if (GUEST(const CameraState, camera->states.current)->name != CAMERA_STATE_SUNK)
        tween_set(distances, camera->near_distance ? tuning->near_distance : tuning->distance);

    tween_step(pitches, (float)x87_mul(game_float(PITCH_EASE_RATE_VA), dt));
    tween_step(distances, (float)x87_mul(game_float(DISTANCE_EASE_RATE_VA), dt));
    offset_step = (float)x87_mul(game_float(OFFSET_EASE_RATE_VA), dt);
    for (uint32_t axis = 0; axis < AXES; axis++)
        tween_step(offsets + axis * (uint32_t)sizeof(CameraTween), offset_step);

    camera->turn_wait = counted_down(camera->turn_wait, dt);
    camera->stick_wait = counted_down(camera->stick_wait, dt);
    camera->turn_wait_extra = counted_down(camera->turn_wait_extra, x87_mul(game_float(WAIT_EXTRA_RATE_VA), dt));
}

/* thiscall, one argument (the step); ret 4; four locals and three registers saved */
void camera_follow_glue_settings_step(void)
{
    const uint32_t entry = g_esp;
    const float dt = *GUEST(const float, entry + 4u);
    g_esp = entry - 0x1Cu;
    camera_settings_step(g_ecx, dt);
    g_esp = entry;
    guest_return(4);
}

/* ---------------------------------------------------------------- how much of the distance is free */

/* Four constants 0x4C710 copies the first time it runs (function-local statics): the copy, the
 * original, and the bit in LATCHED_BITS_VA that says it was made. */
#define LATCHED_BITS_VA     0x0025ABCCu
typedef struct { uint32_t bit, copy_va, source_va; } LatchedConstant;
static const LatchedConstant k_reach_in_rate  = { 1, 0x0025ABC8u, 0x00247328u };   /* 1.5 a second */
static const LatchedConstant k_reach_out_rate = { 2, 0x0025ABC4u, 0x0024732Cu };   /* 0.35 a second */
static const LatchedConstant k_reach_opaque   = { 4, 0x0025ABC0u, 0x00247330u };   /* 0.5 */
static const LatchedConstant k_reach_hidden   = { 8, 0x0025ABBCu, 0x00247334u };   /* 0.3 */
#define REACH_LEAST_VA      0x00247324u       /* 0.01 */

static void latch(const LatchedConstant *constant)
{
    uint32_t *bits = GUEST(uint32_t, LATCHED_BITS_VA);
    if (!(*bits & constant->bit)) {
        *bits |= constant->bit;
        *GUEST(uint32_t, constant->copy_va) = *GUEST(const uint32_t, constant->source_va);
    }
}

/* Move `reach` towards what is wanted, in faster than out, then scale it:
 *     reach = max(reach_scale x reach, 0.01) */
static void reach_ease(FollowCamera *camera, float wanted, float dt)
{
    const float least = game_float(REACH_LEAST_VA);
    double moved;

    latch(&k_reach_in_rate);
    latch(&k_reach_out_rate);
    if (wanted < camera->reach) {
        moved = x87_sub(camera->reach, x87_mul(game_float(k_reach_in_rate.copy_va), dt));
        camera->reach = wanted < moved ? (float)moved : wanted;
    } else if (wanted > camera->reach) {
        moved = x87_add(x87_mul(game_float(k_reach_out_rate.copy_va), dt), camera->reach);
        camera->reach = wanted > moved ? (float)moved : wanted;
    }
    moved = x87_mul(camera->reach_scale, camera->reach);
    camera->reach = (float)moved;
    camera->reach = least < moved ? (float)moved : least;
}

static void subject_show(uint32_t subject_va, bool shown)
{
    const uint32_t part = subject_va + (uint32_t)offsetof(CameraPlayer, visible_part);
    const uint32_t argument = shown;
    guest_thiscall(GUEST(const VisiblePartClass, GUEST(const VirtualObject, part)->vtable)->show, part, 1, &argument);
}

static void subject_opacity(uint32_t subject_va, float opacity)
{
    const uint32_t part = subject_va + (uint32_t)offsetof(CameraPlayer, visible_part);
    const uint32_t argument = float_bits(opacity);
    guest_thiscall(GUEST(const VisiblePartClass, GUEST(const VirtualObject, part)->vtable)->set_opacity, part, 1,
                   &argument);
}

/* Hide the player when the eye is too near, and fade him in between: opacity =
 * (reach - 0.3) / (0.5 - 0.3). One who mirrors another object is not shown again here. */
static void subject_fade(const FollowCamera *camera)
{
    double part;

    latch(&k_reach_opaque);
    latch(&k_reach_hidden);
    if (camera->reach < game_float(k_reach_hidden.copy_va)) {
        subject_show(camera->subject, false);
        return;
    }
    if (!GUEST(const CameraPlayer, camera->player)->mirrored)
        subject_show(camera->subject, true);
    if (camera->reach > game_float(k_reach_opaque.copy_va)) {
        subject_opacity(camera->subject, 1.0f);
        return;
    }
    part = x87_div(x87_sub(camera->reach, game_float(k_reach_hidden.copy_va)),
                   x87_sub(game_float(k_reach_opaque.copy_va), game_float(k_reach_hidden.copy_va)));
    subject_opacity(camera->subject, (float)part);
}

/* 0x0004C710: ease how much of the distance is free towards `wanted`, move the target's offset
 * with it, and fade the player. With the eye close in, the offset goes to the plain eye height:
 *     offset = (0, 0, 1.2) + reach x (wanted offset - (0, 0, 1.2)) */
static void camera_reach_step(uint32_t camera_va, float dt, float wanted, uint32_t near_va)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);
    ViewVec3 *near_offset = GUEST(ViewVec3, near_va);
    uint32_t arguments[2];

    reach_ease(camera, wanted, dt);
    camera->wanted_offset = (ViewVec3){ camera->offset_ease[AXIS_X].value, camera->offset_ease[AXIS_Y].value,
                                        camera->offset_ease[AXIS_Z].value };
    near_offset->z = (float)ask_float(PLAYER_EYE_HEIGHT_VA, camera->player);
    near_offset->x = 0.0f;
    near_offset->y = 0.0f;
    arguments[0] = camera_va + (uint32_t)offsetof(FollowCamera, wanted_offset);
    arguments[1] = float_bits(camera->reach);
    guest_call(VEC3_LERP_VA, camera_va + (uint32_t)offsetof(FollowCamera, offset), near_va, 2, arguments);
    subject_fade(camera);
}

/* thiscall, two arguments (the step, the free part wanted); ret 8; a vector of locals and one
 * register saved */
void camera_follow_glue_reach_step(void)
{
    const uint32_t entry = g_esp;
    const float dt = *GUEST(const float, entry + 4u), wanted = *GUEST(const float, entry + 8u);
    g_esp = entry - 16u;
    camera_reach_step(g_ecx, dt, wanted, entry - (uint32_t)sizeof(ViewVec3));
    g_esp = entry;
    guest_return(8);
}

/* ---------------------------------------------------------------- angles and distance to a pose */

/* the original's locals, 16-byte aligned */
typedef struct {
    uint32_t saved[3];
    ViewVec3 wanted;                 /* +0x0C */
    ViewVec3 eye;                    /* +0x18 */
    uint8_t  unknown_0x24[0x0C];
    float    turn_yaw[4];            /* +0x30  quaternions */
    float    turn[4];                /* +0x40 */
    float    turn_pitch[4];          /* +0x50 */
    ViewMat4 axes;                   /* +0x60  row 1 is where the camera looks */
} PlaceFrame;
_Static_assert(offsetof(PlaceFrame, wanted) == 0x0C, "PlaceFrame layout");
_Static_assert(offsetof(PlaceFrame, turn_yaw) == 0x30, "PlaceFrame layout");
_Static_assert(offsetof(PlaceFrame, axes) == 0x60, "PlaceFrame layout");
_Static_assert(sizeof(PlaceFrame) == 0xA0, "PlaceFrame layout");
enum { FORWARD = 1 };                /* the row of `axes` */

/* The camera's axes: pitched about x, then turned about z. A model looks along its y, so yaw 0,
 * along x, is a turn of -90 degrees. */
static void place_axes(const FollowCamera *camera, uint32_t frame_va)
{
    const uint32_t yaw_va = frame_va + (uint32_t)offsetof(PlaceFrame, turn_yaw);
    const uint32_t pitch_va = frame_va + (uint32_t)offsetof(PlaceFrame, turn_pitch);
    const uint32_t both_va = frame_va + (uint32_t)offsetof(PlaceFrame, turn);
    uint32_t angle = float_bits(camera->pitch.value);

    guest_call(QUAT_FROM_AXIS_ANGLE_VA, pitch_va, AXIS_X_VEC_VA, 1, &angle);
    angle = float_bits((float)x87_sub(camera->yaw.value, game_float(HALF_PI_VA)));
    guest_call(QUAT_FROM_AXIS_ANGLE_VA, yaw_va, AXIS_Z_VEC_VA, 1, &angle);
    guest_call(QUAT_MULTIPLY_VA, both_va, pitch_va, 1, &yaw_va);
    guest_call(QUAT_TO_MAT4_VA, frame_va + (uint32_t)offsetof(PlaceFrame, axes), both_va, 0, NULL);
}

/* pull the look-at point after the player */
static void place_target(uint32_t camera_va, uint32_t dt_bits, uint32_t frame_va)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);
    const uint32_t springs = camera_va + (uint32_t)offsetof(FollowCamera, target);
    const uint32_t arguments[2] = { dt_bits, 1 };
    const PlaceFrame *frame = GUEST(const PlaceFrame, frame_va);

    unsprung_target(camera_va, camera->player, frame_va + (uint32_t)offsetof(PlaceFrame, wanted));
    camera->target[AXIS_Z].target = frame->wanted.z;
    camera->target[AXIS_X].target = frame->wanted.x;
    camera->target[AXIS_Y].target = frame->wanted.y;
    for (uint32_t axis = 0; axis < AXES; axis++)
        guest_thiscall(SPRING_STEP_VA, springs + axis * (uint32_t)sizeof(CameraSpring), 2, arguments);
}

/* eye = target - forward x (distance x reach); store both */
static void place_eye(const FollowCamera *camera, uint32_t frame_va)
{
    PlaceFrame *frame = GUEST(PlaceFrame, frame_va);
    const uint32_t forward_va = frame_va + (uint32_t)(offsetof(PlaceFrame, axes) + FORWARD * sizeof frame->axes.m[0]);
    const uint32_t back = float_bits((float)-x87_mul(camera->reach, camera->distance.value));

    frame->eye = sprung_target(camera);
    guest_call(VEC3_ADD_SCALED_VA, frame_va + (uint32_t)offsetof(PlaceFrame, eye), forward_va, 1, &back);
    GUEST(CameraLens, GUEST(const CameraNode, camera->node)->lens)->target = sprung_target(camera);
    node_moved(camera->node);
    GUEST(CameraNode, camera->node)->position = frame->eye;
    node_moved(camera->node);
}

static bool camera_spring_near(uint32_t spring_va)
{
    const uint32_t arguments[2] = { GUEST_U32(PITCH_NEAR_VA), 1 };
    return (guest_thiscall(ANGLE_SPRING_NEAR_VA, spring_va, 2, arguments) & 0xFFu) != 0;
}

/* 0x0004CF60: turn the camera's yaw, pitch, distance and target into the eye and the look-at
 * point, the last place where it is still angles about a target. `forward` takes the direction
 * it looks in. RETURN ends here: when both angles are within 5 degrees of the wanted ones the
 * camera goes back to FOLLOW. */
static void camera_place(uint32_t camera_va, ViewVec3 *forward, uint32_t dt_bits, uint32_t frame_va)
{
    const FollowCamera *camera = GUEST(const FollowCamera, camera_va);
    const float *row = GUEST(const PlaceFrame, frame_va)->axes.m[FORWARD];

    place_axes(camera, frame_va);
    place_target(camera_va, dt_bits, frame_va);
    place_eye(camera, frame_va);
    if (GUEST(const CameraState, camera->states.current)->name == CAMERA_STATE_RETURN
        && camera_spring_near(camera_va + (uint32_t)offsetof(FollowCamera, pitch))
        && camera_spring_near(camera_va + (uint32_t)offsetof(FollowCamera, yaw)))
        camera_state_enter(camera_va, CAMERA_STATE_FOLLOW);
    *forward = (ViewVec3){ row[0], row[1], row[2] };
}

/* thiscall, two arguments (the direction out, the step); ret 8 */
void camera_follow_glue_place(void)
{
    const uint32_t entry = g_esp, forward = guest_arg(0), dt = guest_arg(1);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(PlaceFrame);
    g_esp = frame;
    camera_place(g_ecx, GUEST(ViewVec3, forward), dt, frame);
    g_esp = entry;
    guest_return(8);
}

int camera_follow_writes_place(GuestRange *out, int max)
{
    int n = camera_change_ranges(out, max, 0, g_ecx);
    n = camera_pose_ranges(out, max, n, GUEST(const FollowCamera, g_ecx)->node);
    return add_write_range(out, max, n, guest_arg(0), sizeof(ViewVec3));
}

/* ---------------------------------------------------------------- the stick */

#define SENSITIVITY_CURVE_VA 0x00229944u      /* 0.67 */
#define SENSITIVITY_BASE_VA  0x00225C40u      /* 0.3 */
#define RATE_QUARTER_VA      0x00228ED8u      /* 0.25 */
#define RATE_THREE_VA        0x00226190u      /* 3 */
#define PITCH_FULL_TIME_VA   0x002294A8u      /* 0.75 s; and its inverse */
#define PITCH_TIME_SCALE_VA  0x00229940u
#define YAW_FULL_TIME_VA     0x00229934u      /* 1.5 s; and its inverse */
#define YAW_TIME_SCALE_VA    0x00229938u
#define YAW_FAR_SQUARE_VA    0x0022993Cu      /* 0.7 */

/* base(s) = (0.67 s + 1) s + 0.3, radians a second */
static double turn_base(float sensitivity)
{
    const double curve = x87_add(x87_mul(game_float(SENSITIVITY_CURVE_VA), sensitivity), game_float(GAME_FLOAT_1_VA));
    return x87_add(x87_mul(curve, sensitivity), game_float(SENSITIVITY_BASE_VA));
}

/* How long an axis has been held far out. It starts over when the axis is under half way or
 * changed sign; it grows while the axis' square is over `far_square` and shrinks twice as fast
 * while it is not. */
static float held_time(float held, float axis, float last, float square, float far_square, float dt)
{
    if (magnitude(axis) < (double)game_float(GAME_FLOAT_HALF_VA)
        || x87_mul(last, axis) < (double)game_float(GAME_FLOAT_0_VA))
        return 0.0f;
    if (square > far_square)
        return (float)x87_add(dt, held);
    return (float)x87_sub(held, x87_add(dt, dt));
}

/* x kept in 0..high; 0 for a NaN. The upper limit is applied last. */
static float within(float x, float high)
{
    const float zero = game_float(GAME_FLOAT_0_VA);
    const float kept = zero < x ? x : zero;
    return kept > high ? high : kept;
}

/* the ramp, 0 to 1, for the time held, which is stored back within its limits */
static float held_ramp(float *held, float time, uint32_t full_time_va, uint32_t scale_va)
{
    *held = within(time, game_float(full_time_va));
    return within((float)x87_mul(*held, game_float(scale_va)), game_float(GAME_FLOAT_1_VA));
}

/* axis - (axis - last) x 0: a filter that is switched off (kept) */
static float axis_filtered(float axis, float last)
{
    return (float)x87_sub(axis, x87_mul(x87_sub(axis, last), game_float(GAME_FLOAT_0_VA)));
}

/* The turning rates, from slow at first to full when the stick is held:
 *     pitch: base x (0.25 + 3 ramp), full after 0.75 s
 *     yaw:   base x (0.5  + 3 ramp), full after 0.75 s too: its time also grows by the step
 *            every step, whatever the stick does (kept) */
static void stick_rates(uint32_t control_va, float dt, float *pitch_rate, double *yaw_rate)
{
    CameraControl *control = GUEST(CameraControl, control_va);
    const FollowCamera *camera = GUEST(const FollowCamera, control->camera);
    const PlayerSettings *settings = GUEST(const PlayerSettings, GUEST(const CameraPlayer, camera->subject)->settings);
    const uint32_t axes[2] = { control_va + (uint32_t)offsetof(CameraControl, pitch_axis),
                               control_va + (uint32_t)offsetof(CameraControl, yaw_axis) };
    const float yaw_base = (float)turn_base(settings->yaw_sensitivity);
    const double pitch_base = turn_base(settings->pitch_sensitivity);
    const float yaw_slow = (float)x87_mul(yaw_base, game_float(GAME_FLOAT_HALF_VA));
    const float yaw_more = (float)x87_mul(yaw_base, game_float(RATE_THREE_VA));
    const float pitch_slow = (float)x87_mul(game_float(RATE_QUARTER_VA), pitch_base);
    const float pitch_more = (float)x87_mul(pitch_base, game_float(RATE_THREE_VA));
    float pitch_square, yaw_square, time, ramp;

    guest_thiscall(STICK_TO_SQUARE_VA, control_va, 2, axes);
    pitch_square = (float)x87_mul(control->pitch_axis, control->pitch_axis);
    yaw_square = (float)x87_mul(control->yaw_axis, control->yaw_axis);

    control->pitch_held = held_time(control->pitch_held, control->pitch_axis, control->last_pitch_axis,
                                    pitch_square, game_float(GAME_FLOAT_HALF_VA), dt);
    ramp = held_ramp(&control->pitch_held, control->pitch_held, PITCH_FULL_TIME_VA, PITCH_TIME_SCALE_VA);
    *pitch_rate = (float)x87_add(x87_mul(ramp, pitch_more), pitch_slow);

    control->yaw_held = held_time(control->yaw_held, control->yaw_axis, control->last_yaw_axis,
                                  yaw_square, game_float(YAW_FAR_SQUARE_VA), dt);
    time = (float)x87_add(dt, control->yaw_held);
    ramp = held_ramp(&control->yaw_held, time, YAW_FULL_TIME_VA, YAW_TIME_SCALE_VA);
    *yaw_rate = x87_add(x87_mul(ramp, yaw_more), yaw_slow);
}

/* 0x0004E390: the stick turns the camera:
 *     yaw   += yaw_carry x dt - yaw axis x yaw rate x dt
 *     pitch += (pitch axis x pitch rate + pitch_carry) x dt
 * then the carried speeds die out (x 0.5 and x 0.3 a step). */
static void control_stick_step(uint32_t control_va, float dt)
{
    CameraControl *control = GUEST(CameraControl, control_va);
    float pitch_rate, pitch_axis, yaw_axis;
    double yaw_rate, turned;

    stick_rates(control_va, dt, &pitch_rate, &yaw_rate);
    pitch_axis = axis_filtered(control->pitch_axis, control->last_pitch_axis);
    control->last_pitch_axis = pitch_axis;
    yaw_axis = axis_filtered(control->yaw_axis, control->last_yaw_axis);
    control->last_yaw_axis = yaw_axis;

    turned = x87_sub(control->yaw, x87_mul(x87_mul(yaw_axis, yaw_rate), dt));
    control->yaw = (float)x87_add(turned, x87_mul(dt, control->yaw_carry));
    turned = x87_mul(x87_add(x87_mul(pitch_axis, pitch_rate), control->pitch_carry), dt);
    control->pitch = (float)x87_add(turned, control->pitch);
    control->yaw_carry = (float)x87_mul(control->yaw_carry, game_float(GAME_FLOAT_HALF_VA));
    control->pitch_carry = (float)x87_mul(control->pitch_carry, game_float(SENSITIVITY_BASE_VA));
    if (control->pitch < game_float(PITCH_LOWEST_VA) || control->pitch > game_float(PITCH_HIGHEST_VA))
        control->last_pitch_axis = 0.0f;
}

/* thiscall, one argument (the step); ret 4; 0x18 bytes of locals and three registers saved */
void camera_follow_glue_stick_step(void)
{
    const uint32_t entry = g_esp;
    const float dt = *GUEST(const float, entry + 4u);
    g_esp = entry - 0x24u;
    control_stick_step(g_ecx, dt);
    g_esp = entry;
    guest_return(4);
}

/* ---------------------------------------------------------------- the lock-on target */

#define AIM_HEIGHT_VA        0x00229934u      /* 1.5: over the player's position */
#define TARGET_TIME_SCALE_VA 0x002269F0u      /* 10: the pull is full after a tenth of a second */
#define STICK_FULL_VA        0x00226E0Cu      /* 0.95 */
#define STEP_TOO_BIG_VA      0x0022994Cu      /* 22.5 degrees */

static uint32_t aimed_part_of(uint32_t target_va) { return target_va + (uint32_t)offsetof(Lockable, aimed_part); }

static const AimedPartClass *aimed_part_class(uint32_t part)
{
    return GUEST(const AimedPartClass, GUEST(const VirtualObject, part)->vtable);
}

static uint32_t aimed_part_id(uint32_t part) { return guest_thiscall(aimed_part_class(part)->id, part, 0, NULL); }

/* from a point 1.5 over the player to the point aimed at on the target */
static ViewVec3 target_direction(const CameraControl *control, uint32_t part)
{
    const ViewVec3 *at = GUEST(const ViewVec3, guest_thiscall(aimed_part_class(part)->position, part, 0, NULL));
    const ViewVec3 aim = { (float)x87_sub(at->x, control->aim_offset.x), (float)x87_sub(at->y, control->aim_offset.y),
                           (float)x87_sub(at->z, control->aim_offset.z) };
    const ViewVec3 from = player_position(GUEST(const FollowCamera, control->camera)->player);
    const float from_z = (float)x87_add(from.z, game_float(AIM_HEIGHT_VA));
    return (ViewVec3){ (float)x87_sub(aim.x, from.x), (float)x87_sub(aim.y, from.y), (float)x87_sub(aim.z, from_z) };
}

/* its length on the map, sqrt(x^2 + y^2) */
static float flat_length(const ViewVec3 *v)
{
    return (float)call_float_1(SCALAR_SQRT_VA, (float)x87_add(x87_mul(v->x, v->x), x87_mul(v->y, v->y)));
}

/* 0x0004DB40: at the end of a step, note where the camera points relative to the target, for the
 * next step to compare with, and how long it has been the same target:
 *     yaw_off   = yaw - the direction to it
 *     pitch_off = pitch - the angle up to it + aim_pitch
 * `length` ends holding the distance on the map (the original's own argument). */
static void control_target_note(CameraControl *control, uint32_t target, float dt, float *length)
{
    ViewVec3 to;
    uint32_t part;

    if (!target) {
        control->yaw_off_target = 0.0f;
        control->pitch_off_target = 0.0f;
        control->target_id = 0;
        control->target_time = 0.0f;
        return;
    }
    part = aimed_part_of(target);
    to = target_direction(control, part);
    control->yaw_off_target = (float)x87_sub(control->yaw, direction_of(to.x, to.y));
    *length = flat_length(&to);
    control->pitch_off_target =
        (float)x87_add(x87_sub(control->pitch, direction_of(*length, to.z)), control->aim_pitch);
    if (control->target_id == aimed_part_id(part))
        control->target_time = (float)x87_add(dt, control->target_time);
    else
        control->target_time = 0.0f;
    control->target_id = aimed_part_id(part);
}

/* thiscall, two arguments (the target, whose slot takes the length; the step); ret 8; 0x24
 * bytes of locals and three registers saved */
void camera_follow_glue_target_note(void)
{
    const uint32_t entry = g_esp, target = guest_arg(0);
    const float dt = *GUEST(const float, entry + 8u);
    g_esp = entry - 0x30u;
    control_target_note(GUEST(CameraControl, g_ecx), target, dt, GUEST(float, entry + 4u));
    g_esp = entry;
    guest_return(8);
}

/* the kinds asked for below; what each is has not been traced */
#define KIND_ABILITY_NO_PULL_1 0x2B34A201u    /* while one of these abilities has the lock the */
#define KIND_ABILITY_NO_PULL_2 0x71C8DF8Fu    /* camera is not pulled */
#define KIND_FLAGGED_OBJECT    0x38082939u

static const LockableClass *lockable_class(uint32_t object)
{
    return GUEST(const LockableClass, GUEST(const VirtualObject, object)->vtable);
}

static uint32_t lockable_object(uint32_t target)
{
    return guest_thiscall(lockable_class(target)->object, target, 0, NULL);
}

/* 0x0004DFA0: the object the camera should turn with: the one behind the lock-on target, when
 * the ability allows it, the target is valid, unflagged, has something left and may be targeted,
 * and it is one of four kinds. 0 for none. */
static uint32_t control_target_find(const CameraControl *control, uint32_t target)
{
    static const uint32_t casts[] = { AS_KIND_54473A6E_VA, AS_KIND_6E347C52_VA, AS_KIND_177F1145_VA,
                                      AS_KIND_F90E4ACE_VA };
    const uint32_t player = GUEST(const FollowCamera, control->camera)->player;
    const uint32_t ability =
        GUEST(const PlayerTargeting, GUEST(const CameraPlayer, player)->targeting)->ability;
    uint32_t object;

    if (ability && (object_is_kind(ability, KIND_ABILITY_NO_PULL_1) || object_is_kind(ability, KIND_ABILITY_NO_PULL_2)))
        return 0;
    object = target ? as_kind(lockable_object(target), KIND_FLAGGED_OBJECT) : 0;
    if (!object || ask(PART_FLAG_4_VA, object))
        return 0;
    if ((guest_thiscall(lockable_class(target)->is_valid, target, 0, NULL) & 0xFFu) != 1)
        return 0;
    if (!(ask_float(lockable_class(target)->remaining, target) > (double)game_float(GAME_FLOAT_0_VA)))
        return 0;
    if ((guest_thiscall(lockable_class(target)->is_targetable, target, 0, NULL) & 0xFFu) != 1)
        return 0;
    for (unsigned i = 0; i < sizeof casts / sizeof casts[0]; i++) {
        object = guest_thiscall(casts[i], lockable_object(target), 0, NULL);
        if (object)
            return object;
    }
    return 0;
}

/* thiscall, one argument; ret 4; one register saved */
void camera_follow_glue_target_find(void)
{
    const uint32_t entry = g_esp, target = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = control_target_find(GUEST(const CameraControl, g_ecx), target);
    g_esp = entry;
    guest_return(4);
}

/* How strongly the camera is pulled, 0 to 1: in full once the target has been the same for a
 * tenth of a second, a quarter of that while the stick is hard over, half while the ability is
 * not at work. */
static float target_pull(const CameraControl *control, uint32_t player_va)
{
    const float full = game_float(STICK_FULL_VA);
    float pull = (float)x87_mul(control->target_time, game_float(TARGET_TIME_SCALE_VA));
    uint32_t ability;

    pull = within(pull, game_float(GAME_FLOAT_1_VA));
    if (magnitude(control->pitch_axis) > (double)full || magnitude(control->yaw_axis) > (double)full)
        pull = (float)x87_mul(pull, game_float(RATE_QUARTER_VA));
    ability = GUEST(const PlayerTargeting, GUEST(const CameraPlayer, player_va)->targeting)->ability;
    if (!GUEST(const CameraAbility, ability)->targeting)
        pull = (float)x87_mul(pull, game_float(GAME_FLOAT_HALF_VA));
    return pull;
}

/* The yaw the target has moved out of view since the last step, made up by `pull`. A jump over
 * 22.5 degrees is ignored. */
static void target_pull_yaw(CameraControl *control, const ViewVec3 *to, float pull)
{
    const float off = (float)x87_sub(control->yaw, direction_of(to->x, to->y));
    const float now = (float)magnitude(off);
    double grown;

    if (!(magnitude(control->yaw_off_target) < (double)now))
        return;
    grown = magnitude(off);
    grown = x87_sub((float)grown, magnitude(control->yaw_off_target));
    if (grown > (double)game_float(STEP_TOO_BIG_VA)) {
        grown = game_float(GAME_FLOAT_0_VA);
    } else {
        if (grown > (double)game_float(PI_VA))
            grown = x87_sub(grown, game_float(TWO_PI_DATA_VA));
        if (grown < (double)game_float(MINUS_PI_VA))
            grown = x87_add(grown, game_float(TWO_PI_DATA_VA));
    }
    grown = x87_mul(grown, pull);
    if (off > game_float(GAME_FLOAT_0_VA))
        control->yaw = (float)x87_sub(control->yaw, grown);
    else
        control->yaw = (float)x87_add(grown, control->yaw);
}

/* the same for pitch, with no limit */
static void target_pull_pitch(CameraControl *control, const ViewVec3 *to, float pull)
{
    const double up = direction_of(flat_length(to), to->z);
    const float off = (float)x87_add(x87_sub(control->pitch, up), control->aim_pitch);
    const float now = (float)magnitude(off);
    double shrunk;
    float before;

    if (!(magnitude(control->pitch_off_target) < (double)now))
        return;
    before = (float)magnitude(control->pitch_off_target);
    shrunk = x87_mul(x87_sub(before, magnitude(off)), pull);
    if (off > game_float(GAME_FLOAT_0_VA))
        control->pitch = (float)x87_add(shrunk, control->pitch);
    else
        control->pitch = (float)x87_sub(control->pitch, shrunk);
}

/* 0x0004E6A0: turn the camera along with the lock-on target: when the angle to it has grown
 * since the last step, take up that growth. Only for the target of the last step. Pitch is left
 * alone while the player is slow and neither of two mode flags is set. `pull` is the original's
 * own first argument. */
static void control_target_follow(CameraControl *control, uint32_t target, float *pull)
{
    uint32_t part, player;
    ViewVec3 to;

    if (!target)
        return;
    part = aimed_part_of(target);
    if (aimed_part_id(part) != control->target_id)
        return;
    player = GUEST(const FollowCamera, control->camera)->player;
    to = target_direction(control, part);
    *pull = target_pull(control, player);
    target_pull_yaw(control, &to, *pull);
    if (!ask(PLAYER_SLOW_VA, player) || ask(PLAYER_FLAG_2_VA, player) || ask(PLAYER_FLAG_0_VA, player))
        target_pull_pitch(control, &to, *pull);
}

/* thiscall, two arguments (the target, whose slot takes the pull; the step, unused); ret 8;
 * 0x2C bytes of locals and two registers saved */
void camera_follow_glue_target_follow(void)
{
    const uint32_t entry = g_esp, target = guest_arg(0);
    g_esp = entry - 0x34u;
    control_target_follow(GUEST(CameraControl, g_ecx), target, GUEST(float, entry + 4u));
    g_esp = entry;
    guest_return(8);
}

/* ---------------------------------------------------------------- the control block */

/* 0x0004DAC0: start the control block over, on entering FOLLOW: stick at rest, yaw as the camera
 * has it, pitch = -(the camera's extra pitch + the default pitch), and the springs' speeds
 * carried on. */
static void control_reset(CameraControl *control)
{
    const FollowCamera *camera;
    float default_pitch;

    control->yaw_axis = control->pitch_axis = 0.0f;
    control->last_yaw_axis = control->last_pitch_axis = 0.0f;
    control->yaw_held = control->pitch_held = 0.0f;
    control->aim_offset = (ViewVec3){ 0.0f, 0.0f, 0.5f };
    control->aim_pitch = (float)direction_of(1.0f, 0.147f);
    camera = GUEST(const FollowCamera, control->camera);
    control->yaw = camera->yaw.value;
    default_pitch = camera->default_pitch.value;
    control->pitch = (float)-x87_add(
        ask_float(GUEST(const FollowCameraClass, camera->vtable)->extra_pitch, control->camera), default_pitch);
    control->yaw_carry = camera->yaw.velocity;
    control->pitch_carry = camera->pitch.velocity;
}

/* thiscall, no arguments; one local and one register saved */
void camera_follow_glue_control_reset(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    control_reset(GUEST(CameraControl, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* an angle at most one turn out, brought into -pi..pi */
static float yaw_wrapped(float yaw)
{
    if (yaw > game_float(PI_VA))
        yaw = (float)x87_sub(yaw, game_float(TWO_PI_DATA_VA));
    if (yaw < game_float(MINUS_PI_VA))
        yaw = (float)x87_add(game_float(TWO_PI_DATA_VA), yaw);
    return yaw;
}

/* pitch kept between the two limits; a NaN becomes the lower one */
static float pitch_limited(float pitch, float lowest, float highest)
{
    if (!(lowest < pitch))
        pitch = lowest;
    return pitch > highest ? highest : pitch;
}

/* 0x0004E960: FOLLOW's input: the camera's yaw and pitch, turned with the lock-on target and by
 * the stick, go back to the camera as both value and wanted value, so its springs have nothing
 * to do. The stick's two axes are used up: they are 0 until the next reading. */
static void control_step(uint32_t control_va, uint32_t dt_bits, uint32_t id_va)
{
    CameraControl *control = GUEST(CameraControl, control_va);
    const float highest = game_float(PITCH_HIGHEST_VA), lowest = game_float(PITCH_LOWEST_VA);
    FollowCamera *camera = GUEST(FollowCamera, control->camera);
    uint32_t arguments[2];

    control->pitch = camera->pitch.value;
    control->yaw = yaw_wrapped(camera->yaw.value);
    *GUEST(uint32_t, id_va) = GUEST(const PlayerTargeting, GUEST(const CameraPlayer, camera->player)->targeting)->target_id;
    arguments[0] = guest_thiscall(OBJECT_BY_ID_VA, id_va, 0, NULL);
    arguments[0] = guest_thiscall(CONTROL_FIND_TARGET_VA, control_va, 1, arguments);
    arguments[1] = dt_bits;
    guest_thiscall(CONTROL_FOLLOW_TARGET_VA, control_va, 2, arguments);
    guest_thiscall(CONTROL_STICK_VA, control_va, 1, &dt_bits);

    control->pitch = pitch_limited(control->pitch, lowest, highest);
    control->yaw = yaw_wrapped(control->yaw);
    camera = GUEST(FollowCamera, control->camera);
    camera->yaw.target = camera->yaw.value = control->yaw;
    camera->yaw.velocity = 0.0f;
    camera->pitch.target = camera->pitch.value = control->pitch;
    camera->pitch.velocity = 0.0f;
    guest_thiscall(CONTROL_NOTE_TARGET_VA, control_va, 2, arguments);
    control->pitch_axis = 0.0f;
    control->yaw_axis = 0.0f;
}

/* thiscall, one argument (the step); ret 4; three locals, the last of them the target's id, and
 * four registers saved */
void camera_follow_glue_control_step(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 0x1Cu;
    control_step(g_ecx, dt, entry - 4u);
    g_esp = entry;
    guest_return(4);
}

int camera_follow_writes_control_step(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(CameraControl));
    return add_write_range(out, max, n, GUEST(const CameraControl, g_ecx)->camera + (uint32_t)offsetof(FollowCamera, pitch),
                           2 * sizeof(CameraSpring));
}

/* ---------------------------------------------------------------- the collision volume */

typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t set_position;           /* +0x18  (ViewVec3 *) */
    uint8_t  unknown_0x1C[0x10];
    uint32_t set_rotation;           /* +0x2C  (quaternion *) */
} VolumeClass;
_Static_assert(offsetof(VolumeClass, set_position) == 0x18, "VolumeClass layout");
_Static_assert(offsetof(VolumeClass, set_rotation) == 0x2C, "VolumeClass layout");

/* 0x0007D570: put a volume at a position with a rotation. */
static void volume_place(uint32_t volume_va, uint32_t position, uint32_t rotation)
{
    const VirtualObject *volume = GUEST(const VirtualObject, volume_va);
    guest_thiscall(GUEST(const VolumeClass, volume->vtable)->set_position, volume_va, 1, &position);
    guest_thiscall(GUEST(const VolumeClass, volume->vtable)->set_rotation, volume_va, 1, &rotation);
}

/* thiscall, two arguments; ret 8; one register saved */
void camera_follow_glue_volume_place(void)
{
    const uint32_t entry = g_esp, position = guest_arg(0), rotation = guest_arg(1);
    g_esp = entry - 4u;
    volume_place(g_ecx, position, rotation);
    g_esp = entry;
    guest_return(8);
}

/* what the caller is told of the nearest contact */
typedef struct {
    ViewVec3 position;               /* +0x00 */
    ViewVec3 normal;                 /* +0x0C */
    float    depth;                  /* +0x18 */
    uint32_t objects[2];             /* +0x1C  the game objects of the two bodies */
    uint16_t material;               /* +0x24 */
    uint16_t unknown_0x26;           /* never set */
    uint32_t unknown_0x28[2];        /* +0x28  0 */
    float    unknown_0x30[2];        /* +0x30  0 */
} VolumeContact;
_Static_assert(offsetof(VolumeContact, depth) == 0x18, "VolumeContact layout");
_Static_assert(offsetof(VolumeContact, material) == 0x24, "VolumeContact layout");
_Static_assert(offsetof(VolumeContact, unknown_0x30) == 0x30, "VolumeContact layout");
_Static_assert(sizeof(VolumeContact) == 0x38, "VolumeContact layout");

/* a contact as the physics engine reports it */
typedef struct {
    ViewVec3 position;               /* +0x00 */
    float    depth;                  /* +0x0C */
    ViewVec3 normal;                 /* +0x10 */
    uint32_t unknown_0x1C;
    uint32_t body_a;                 /* +0x20 */
    uint32_t unknown_0x24;
    uint32_t body_b;                 /* +0x28 */
    uint16_t material;               /* +0x2C */
    uint16_t unknown_0x2E;
} PhysicsContact;
_Static_assert(offsetof(PhysicsContact, body_a) == 0x20, "PhysicsContact layout");
_Static_assert(offsetof(PhysicsContact, body_b) == 0x28, "PhysicsContact layout");
_Static_assert(offsetof(PhysicsContact, material) == 0x2C, "PhysicsContact layout");
_Static_assert(sizeof(PhysicsContact) == 0x30, "PhysicsContact layout");

#define COLLECTOR_ROOM      8
#define COLLECTOR_CLASS_VA  0x00237538u
#define COLLECTOR_BORROWED  0x80000000u       /* the room is not from the heap */

/* the original's locals, 16-byte aligned */
typedef struct {
    uint32_t       saved[3];
    uint32_t       unknown_0x0C[3];
    float          distance_sq;      /* +0x18 */
    VolumeContact  contact;          /* +0x1C */
    ViewVec3       away;             /* +0x54 */
    uint32_t       collector_class;  /* +0x60  the engine's contact collector starts here */
    float          collector_limit;  /* +0x64 */
    uint32_t       unknown_0x68[2];
    uint32_t       contacts;         /* +0x70  PhysicsContact * */
    int32_t        count;            /* +0x74 */
    uint32_t       room;             /* +0x78  how many fit, and COLLECTOR_BORROWED */
    uint32_t       unknown_0x7C;
    PhysicsContact own[COLLECTOR_ROOM];     /* +0x80 */
} ContactFrame;
_Static_assert(offsetof(ContactFrame, contact) == 0x1C, "ContactFrame layout");
_Static_assert(offsetof(ContactFrame, away) == 0x54, "ContactFrame layout");
_Static_assert(offsetof(ContactFrame, contacts) == 0x70, "ContactFrame layout");
_Static_assert(offsetof(ContactFrame, own) == 0x80, "ContactFrame layout");
_Static_assert(sizeof(ContactFrame) == 0x200, "ContactFrame layout");

typedef struct { uint8_t unknown_0x00[0x24]; uint32_t phantom; } PhysicsVolume;       /* +0x24 */
_Static_assert(offsetof(PhysicsVolume, phantom) == 0x24, "PhysicsVolume layout");
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t collect; } PhantomClass;        /* +0x2C (collector) */
_Static_assert(offsetof(PhantomClass, collect) == 0x2C, "PhantomClass layout");
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t release; } EngineMemoryClass;   /* +0x14 (block, size, kind) */
_Static_assert(offsetof(EngineMemoryClass, release) == 0x14, "EngineMemoryClass layout");
#define ENGINE_MEMORY_VA    0x00270A80u
#define ENGINE_MEMORY_KIND  0x12u

static void contact_copy(VolumeContact *to, const PhysicsContact *from)
{
    to->unknown_0x30[0] = to->unknown_0x30[1] = 0.0f;
    to->unknown_0x28[0] = to->unknown_0x28[1] = 0;
    to->position = from->position;
    to->normal = from->normal;
    to->depth = from->depth;
    to->material = from->material;
    to->objects[0] = guest_thiscall(BODY_NODE_ATTRIBUTE_VA, from->body_a, 0, NULL);
    to->objects[1] = guest_thiscall(BODY_NODE_ATTRIBUTE_VA, from->body_b, 0, NULL);
}

/* keep the contact when it is nearer than the nearest so far */
static void contact_consider(uint32_t frame_va, uint32_t from_va, float *nearest, VolumeContact *result)
{
    ContactFrame *frame = GUEST(ContactFrame, frame_va);
    const uint32_t away = frame_va + (uint32_t)offsetof(ContactFrame, away);
    const uint32_t position = frame_va + (uint32_t)offsetof(ContactFrame, contact);
    double distance_sq;

    guest_call(VEC3_SUB_VA, away, from_va, 1, &position);
    distance_sq = ask_float(VEC3_LENGTH_SQ_VA, away);
    frame->distance_sq = (float)distance_sq;
    if (!((double)*nearest > distance_sq))
        return;
    *nearest = frame->distance_sq;
    result->position = frame->contact.position;
    result->normal = frame->contact.normal;
    result->depth = frame->contact.depth;
    result->objects[0] = frame->contact.objects[0];
    result->objects[1] = frame->contact.objects[1];
    result->material = frame->contact.material;
    memcpy(result->unknown_0x28, frame->contact.unknown_0x28, sizeof result->unknown_0x28);
    memcpy(result->unknown_0x30, frame->contact.unknown_0x30, sizeof result->unknown_0x30);
}

/* give the contacts back when they outgrew the collector's own room */
static void contacts_release(const ContactFrame *frame)
{
    if (!(frame->room & COLLECTOR_BORROWED)) {
        const uint32_t memory = GUEST_U32(ENGINE_MEMORY_VA);
        const uint32_t arguments[3] = { frame->contacts, frame->room * (uint32_t)sizeof(PhysicsContact),
                                        ENGINE_MEMORY_KIND };
        const uint32_t vtable = GUEST(const VirtualObject, memory)->vtable;
        guest_thiscall(GUEST(const EngineMemoryClass, vtable)->release, memory, 3, arguments);
    }
}

/* 0x00129E40: the nearest thing a volume touches, seen from a point: whether there is one, its
 * distance (the largest float when there is none) and the contact. */
static bool volume_nearest_contact(uint32_t volume_va, uint32_t from_va, float *distance, VolumeContact *result,
                                   uint32_t frame_va)
{
    ContactFrame *frame = GUEST(ContactFrame, frame_va);
    const uint32_t collector = frame_va + (uint32_t)offsetof(ContactFrame, collector_class);
    const uint32_t phantom = GUEST(const PhysicsVolume, volume_va)->phantom;
    const uint32_t vtable = GUEST(const VirtualObject, phantom)->vtable;
    bool touches;

    frame->contacts = frame_va + (uint32_t)offsetof(ContactFrame, own);
    frame->collector_class = COLLECTOR_CLASS_VA;
    frame->room = COLLECTOR_ROOM | COLLECTOR_BORROWED;
    frame->count = 0;
    frame->collector_limit = game_float(FLOAT_MAX_VA);
    guest_thiscall(GUEST(const PhantomClass, vtable)->collect, phantom, 1, &collector);

    *distance = game_float(FLOAT_MAX_VA);
    touches = frame->count > 0;
    if (touches) {
        uint32_t at = frame->contacts;
        while (at != frame->contacts + (uint32_t)frame->count * (uint32_t)sizeof(PhysicsContact)) {
            contact_copy(&frame->contact, GUEST(const PhysicsContact, at));
            contact_consider(frame_va, from_va, distance, result);
            at += (uint32_t)sizeof(PhysicsContact);
        }
        *distance = (float)call_float_1(SCALAR_SQRT_VA, *distance);
    }
    frame->collector_class = COLLECTOR_CLASS_VA;
    contacts_release(frame);
    return touches;
}

/* thiscall, three arguments (the point, the distance out, the contact out); ret 0xC; answers in
 * the low byte */
void camera_follow_glue_volume_nearest_contact(void)
{
    const uint32_t entry = g_esp, from = guest_arg(0), distance = guest_arg(1), result = guest_arg(2);
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(ContactFrame);
    bool touches;
    g_esp = frame;
    touches = volume_nearest_contact(g_ecx, from, GUEST(float, distance), GUEST(VolumeContact, result), frame);
    g_eax = (g_eax & ~0xFFu) | (touches ? 1u : 0u);
    g_esp = entry;
    guest_return(12);
}

/* 0x0007D520: the same for a caller that does not want the contact. */
static uint32_t volume_nearest(uint32_t volume_va, uint32_t from_va, uint32_t distance_va, uint32_t contact_va)
{
    VolumeContact *contact = GUEST(VolumeContact, contact_va);
    const uint32_t arguments[3] = { from_va, distance_va, contact_va };

    contact->objects[0] = contact->objects[1] = 0;
    contact->material = 0;
    contact->unknown_0x28[0] = contact->unknown_0x28[1] = 0;
    contact->unknown_0x30[0] = contact->unknown_0x30[1] = 0.0f;
    contact->depth = 0.0f;
    return guest_thiscall(VOLUME_NEAREST_FULL_VA, volume_va, 3, arguments);
}

/* thiscall, two arguments (the point, the distance out); ret 8; the callee's answer is ours */
void camera_follow_glue_volume_nearest(void)
{
    const uint32_t entry = g_esp, from = guest_arg(0), distance = guest_arg(1);
    g_esp = entry - (uint32_t)sizeof(VolumeContact);
    g_eax = volume_nearest(g_ecx, from, distance, g_esp);
    g_esp = entry;
    guest_return(8);
}

/* ---------------------------------------------------------------- the step every state makes */

/* the original's locals */
typedef struct {
    float    touch_distance;         /* +0x00 */
    float    free_part;              /* +0x04 */
    ViewVec3 point;                  /* +0x08  the look-at point; also takes the direction */
    float    rotation[4];            /* +0x14 */
} CommonStepFrame;
_Static_assert(offsetof(CommonStepFrame, rotation) == 0x14, "CommonStepFrame layout");
_Static_assert(sizeof(CommonStepFrame) == 0x24, "CommonStepFrame layout");

/* How much of the arm from the target back to the eye is free: 0.01 while the camera is switched
 * off, 1 when the volume touches nothing, else the distance to the nearest contact, within
 * 0..distance, over the distance. */
static float free_part_of_arm(uint32_t camera_va, uint32_t frame_va)
{
    const FollowCamera *camera = GUEST(const FollowCamera, camera_va);
    CommonStepFrame *frame = GUEST(CommonStepFrame, frame_va);
    const uint32_t arguments[2] = { frame_va + (uint32_t)offsetof(CommonStepFrame, point),
                                    frame_va + (uint32_t)offsetof(CommonStepFrame, touch_distance) };
    const CameraTuning *tuning;

    if (camera->switched_off)
        return game_float(REACH_LEAST_VA);
    frame->point = sprung_target(camera);
    if (!(guest_thiscall(VOLUME_NEAREST_VA, camera_va + (uint32_t)offsetof(FollowCamera, volume), 2, arguments) & 0xFFu))
        return 1.0f;
    tuning = player_tuning(camera->player);
    frame->touch_distance = within(frame->touch_distance, tuning->distance);
    return (float)x87_div(frame->touch_distance, tuning->distance);
}

/* step the pitch's spring, stopping dead at either limit */
static void camera_pitch_step(uint32_t camera_va, uint32_t dt_bits)
{
    CameraSpring *pitch = &GUEST(FollowCamera, camera_va)->pitch;
    const uint32_t arguments[2] = { dt_bits, GUEST(const FollowCamera, camera_va)->pitch_pulls };
    const float highest = game_float(PITCH_HIGHEST_VA), lowest = game_float(PITCH_LOWEST_VA);

    guest_thiscall(SPRING_STEP_VA, camera_va + (uint32_t)offsetof(FollowCamera, pitch), 2, arguments);
    if (pitch->value > highest)
        pitch->target = pitch->value = highest;
    else if (pitch->value < lowest)
        pitch->target = pitch->value = lowest;
    else
        return;
    pitch->velocity = 0.0f;
}

/* step the yaw's spring, the shorter way round */
static void camera_yaw_step(uint32_t camera_va, uint32_t dt_bits)
{
    const uint32_t arguments[3] = { dt_bits, 1, GUEST(const FollowCamera, camera_va)->yaw_pulls };
    guest_thiscall(ANGLE_SPRING_STEP_VA, camera_va + (uint32_t)offsetof(FollowCamera, yaw), 3, arguments);
}

/* Place the eye, then the collision volume along the new arm for the next step to ask. */
static void camera_pose_step(uint32_t camera_va, uint32_t dt_bits, uint32_t frame_va)
{
    const uint32_t point = frame_va + (uint32_t)offsetof(CommonStepFrame, point);
    const uint32_t rotation = frame_va + (uint32_t)offsetof(CommonStepFrame, rotation);
    uint32_t arguments[2] = { point, dt_bits };

    guest_thiscall(CAMERA_PLACE_VA, camera_va, 2, arguments);
    guest_thiscall(FACING_ROTATION_VA, camera_va, 1, &rotation);
    GUEST(CommonStepFrame, frame_va)->point = sprung_target(GUEST(const FollowCamera, camera_va));
    arguments[1] = rotation;
    guest_thiscall(VOLUME_PLACE_VA, camera_va + (uint32_t)offsetof(FollowCamera, volume), 2, arguments);
}

/* 0x0004D140: the step every state ends with: settings, walls, springs, eye. */
static void camera_common_step(uint32_t camera_va, uint32_t dt_bits, float dt, uint32_t frame_va)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);
    const CameraTuning *tuning = player_tuning(camera->player);
    uint32_t arguments[2] = { dt_bits, 0 };

    guest_thiscall(CAMERA_SETTINGS_VA, camera_va, 1, &dt_bits);
    GUEST(CommonStepFrame, frame_va)->free_part = free_part_of_arm(camera_va, frame_va);
    arguments[1] = float_bits(GUEST(const CommonStepFrame, frame_va)->free_part);
    guest_thiscall(CAMERA_REACH_VA, camera_va, 2, arguments);
    tween_step(camera_va + (uint32_t)offsetof(FollowCamera, focus_drop),
               (float)x87_mul(game_float(OFFSET_EASE_RATE_VA), dt));
    camera_pitch_step(camera_va, dt_bits);
    camera_yaw_step(camera_va, dt_bits);
    camera_pose_step(camera_va, dt_bits, frame_va);

    if (camera->focus_held_since > game_float(TINY_TIME_VA)
        && x87_sub(GUEST(const FollowGame, GUEST_U32(CAMERA_GAME_VA))->time, camera->focus_held_since)
               > (double)tuning->focus_hold_time) {
        camera->unknown_0x1AC = 0;
        camera->focus_held_since = 0.0f;
    }
}

/* thiscall, one argument (the step); ret 4; 0x24 bytes of locals, then four registers saved */
void camera_follow_glue_common_step(void)
{
    const uint32_t entry = g_esp, dt_bits = guest_arg(0);
    const float dt = *GUEST(const float, entry + 4u);
    const uint32_t frame = entry - (uint32_t)sizeof(CommonStepFrame);
    g_esp = frame - 16u;
    camera_common_step(g_ecx, dt_bits, dt, frame);
    g_esp = entry;
    guest_return(4);
}

/* ---------------------------------------------------------------- the states */

static void spring_gains_set(CameraSpring *spring, const CameraGains *gains)
{
    spring->stiffness = gains->stiffness;
    spring->damping = gains->damping;
}

/* a state's spring gains: pitch, yaw, and one pair for the three axes of the look-at point */
static void camera_gains_set(FollowCamera *camera, const CameraGains *pitch, const CameraGains *yaw,
                             uint32_t target_gains_va)
{
    spring_gains_set(&camera->pitch, pitch);
    spring_gains_set(&camera->yaw, yaw);
    for (int axis = 0; axis < AXES; axis++)
        spring_gains_set(&camera->target[axis], GUEST(const CameraGains, target_gains_va));
}

static void camera_common_step_call(uint32_t camera_va, uint32_t dt_bits)
{
    guest_thiscall(CAMERA_COMMON_STEP_VA, camera_va, 1, &dt_bits);
}

static void camera_ask(uint32_t camera_va, uint32_t state)
{
    const uint32_t arguments[2] = { state, 0 };
    guest_thiscall(CAMERA_STATE_ASK_VA, camera_va, 2, arguments);
}

#define SUNK_DEPTH_SCALE_VA 0x0022993Cu       /* 0.7 of the eye height */

/* 0x0004EAB0: FOLLOW. The stick and the lock-on target turn the camera. When the player is more
 * than 0.7 of his eye height under the surface, SUNK takes over. `above` is the original's own
 * first argument; the look-at point it works out in `unused_va` is not used (kept). */
static void camera_state_follow(uint32_t camera_va, uint32_t message, uint32_t dt_bits, float dt,
                                float *above, uint32_t unused_va)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);

    if (message == CAMERA_MESSAGE_ENTER) {
        const CameraTuning *tuning;
        if (camera->control)
            guest_thiscall(CONTROL_RESET_VA, camera->control, 0, NULL);
        tuning = player_tuning(camera->player);
        camera_gains_set(camera, &tuning->follow_pitch, &tuning->follow_yaw, TARGET_GAINS_FOLLOW_VA);
        camera->stick_wait = game_float(STATE_STICK_WAIT_VA);
    } else if (message == CAMERA_MESSAGE_STEP) {
        double depth;
        *above = (float)ask_float(PLAYER_ABOVE_SURFACE_VA, camera->player);
        depth = x87_mul(ask_float(PLAYER_EYE_HEIGHT_VA, camera->player), game_float(SUNK_DEPTH_SCALE_VA));
        if (x87_add(depth, *above) < (double)game_float(GAME_FLOAT_0_VA)) {
            camera_ask(camera_va, CAMERA_STATE_SUNK);
        } else if (dt > game_float(TINY_STEP_VA)) {
            guest_thiscall(CONTROL_STEP_VA, camera->control, 1, &dt_bits);
            unsprung_target(camera_va, camera->subject, unused_va);
            camera_common_step_call(camera_va, dt_bits);
        }
    }
}

/* thiscall, two arguments (the message, the step); ret 8; a vector of locals and one register
 * saved */
void camera_follow_glue_state_follow(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0), dt_bits = guest_arg(1);
    const float dt = *GUEST(const float, entry + 8u);
    g_esp = entry - 16u;
    camera_state_follow(g_ecx, message, dt_bits, dt, GUEST(float, entry + 4u), entry - (uint32_t)sizeof(ViewVec3));
    g_esp = entry;
    guest_return(8);
}

/* ---- INITIAL ---- */

typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t turned[2];              /* +0x24  CameraNode *: their direction is the camera's
                                      *        scene_rotation[1] and [0] */
    uint32_t placed;                 /* +0x2C  ScenePlaced * */
} FollowScene;
_Static_assert(offsetof(FollowScene, turned) == 0x24, "FollowScene layout");
_Static_assert(offsetof(FollowScene, placed) == 0x2C, "FollowScene layout");

typedef struct {
    uint8_t  unknown_0x00[0x28];
    ViewVec3 position;               /* +0x28 */
    uint8_t  unknown_0x34[0x90 - 0x34];
    float    extent;                 /* +0x90 */
} ScenePlaced;
_Static_assert(offsetof(ScenePlaced, position) == 0x28, "ScenePlaced layout");
_Static_assert(offsetof(ScenePlaced, extent) == 0x90, "ScenePlaced layout");

static void scene_node_turn(uint32_t node_va, uint32_t rotation_va)
{
    const uint32_t object = GUEST(const CameraNode, node_va)->lens;
    if (object)
        guest_thiscall(OBJECT_SET_Z_AXIS_VA, object, 1, &rotation_va);
}

/* 0x0007B7C0: put a camera at its starting pose: switched on, at rest, the scene's two directed
 * nodes turned its way, the eye and look-at point where they are kept for this. */
static void camera_start_pose(uint32_t camera_va)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);
    const uint32_t rotations = camera_va + (uint32_t)offsetof(FollowCamera, scene_rotation);
    uint32_t scene;

    camera->switched_off = 0;
    camera->eye_velocity = *GUEST(const ViewVec3, ZERO_VEC3_VA);
    camera->last_eye = *GUEST(const ViewVec3, ZERO_VEC3_VA);
    scene = GUEST(const SharedCamera, shared_camera_va())->scene;
    if (scene) {
        scene_node_turn(GUEST(const FollowScene, scene)->turned[1], rotations);
        scene_node_turn(GUEST(const FollowScene, scene)->turned[0],
                        rotations + (uint32_t)sizeof camera->scene_rotation[0]);
    }
    GUEST(CameraNode, camera->node)->position = camera->start_eye;
    node_moved(camera->node);
    GUEST(CameraLens, GUEST(const CameraNode, camera->node)->lens)->target = camera->start_look_at;
    node_moved(camera->node);
}

/* thiscall, no arguments; two registers saved */
void camera_follow_glue_start_pose(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    camera_start_pose(g_ecx);
    g_esp = entry;
    guest_return(0);
}

static int scene_node_ranges(GuestRange *out, int max, int n, uint32_t node_va)
{
    const uint32_t object = GUEST(const CameraNode, node_va)->lens;
    return object ? add_write_range(out, max, n, object + (uint32_t)offsetof(ScenePlaced, position), sizeof(ViewVec3)) : n;
}

static int camera_start_pose_ranges(GuestRange *out, int max, int n, uint32_t camera_va)
{
    const uint32_t scene = GUEST(const SharedCamera, shared_camera_va())->scene;
    n = camera_pose_ranges(out, max, n, GUEST(const FollowCamera, camera_va)->node);
    if (scene) {
        n = scene_node_ranges(out, max, n, GUEST(const FollowScene, scene)->turned[0]);
        n = scene_node_ranges(out, max, n, GUEST(const FollowScene, scene)->turned[1]);
    }
    return n;
}

int camera_follow_writes_start_pose(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(FollowCamera, eye_velocity),
                                  offsetof(FollowCamera, states) - offsetof(FollowCamera, eye_velocity));
    return camera_start_pose_ranges(out, max, n, g_ecx);
}

/* a tween at rest on a value */
static void tween_rest(CameraTween *tween, float value)
{
    tween->from = tween->value = tween->to = value;
    tween->progress = 1.0f;
}

/* an angle's spring at rest */
static void spring_rest(CameraSpring *spring, float angle)
{
    spring->value = spring->target = angle;
    spring->velocity = 0.0f;
}

/* everything eased is put at its setting; the camera looks the way the player faces */
static void camera_settings_start(FollowCamera *camera, const CameraTuning *tuning)
{
    camera->offset = tuning->offset;
    camera->wanted_offset = camera->offset;
    tween_rest(&camera->offset_ease[AXIS_X], camera->offset.x);
    tween_rest(&camera->offset_ease[AXIS_Y], camera->offset.y);
    tween_rest(&camera->offset_ease[AXIS_Z], camera->offset.z);
    tween_rest(&camera->default_pitch, tuning->default_pitch);
    spring_rest(&camera->pitch, camera->default_pitch.value);
    spring_rest(&camera->yaw, (float)ask_float(PLAYER_YAW_VA, camera->player));
    tween_rest(&camera->focus_drop, 0.0f);
    tween_rest(&camera->distance, tuning->distance);
    camera->unknown_0x1AC = 0;
    camera->focus_held_since = 0.0f;
    camera->turn_wait = 0.0f;
    camera->stick_wait = 0.0f;
    camera->unknown_0x1C0 = 0.0f;
    camera->unknown_0x1C4 = 1.0f;
    camera->reach_scale = 1.0f;
    camera->reach = 1.0f;
    camera->near_distance = 0;
    camera->unknown_0x1ED = 0;
    camera->pitch_pulls = 1;
    camera->yaw_pulls = 1;
}

/* the lens, and the scene's placed object, from the tuning */
static void camera_lens_start(const FollowCamera *camera, const CameraTuning *tuning)
{
    CameraLens *lens = GUEST(CameraLens, GUEST(const CameraNode, camera->node)->lens);
    const SharedCamera *shared = GUEST(const SharedCamera, shared_camera_va());
    ScenePlaced *placed;

    lens->near_z = tuning->near_z;
    lens->far_z = tuning->far_z;
    lens->unknown_0x38 = tuning->unknown_0x470;
    lens->size_scale = tuning->size_scale;
    lens->size_bias = tuning->size_bias;
    lens->field_of_view = shared->screen_ratio == SCREEN_STANDARD ? tuning->field_of_view : tuning->field_of_view_wide;

    placed = GUEST(ScenePlaced, GUEST(const FollowScene, shared->scene)->placed);
    placed->position.y = -camera->unknown_0x05C;
    placed->position.x = 0.0f;
    placed->position.z = 0.0f;
    placed->extent = (float)x87_sub(camera->unknown_0x05C, camera->unknown_0x058);
}

/* 0x0004DCF0: INITIAL. Entering it puts the camera in place behind the player with nothing left
 * to ease, keeps that pose as the starting one, and goes straight on to FOLLOW. `forward_va` is
 * a local for a direction nobody reads. */
static void camera_state_initial(uint32_t camera_va, uint32_t message, uint32_t forward_va)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);
    const uint32_t arguments[2] = { forward_va, 0 };
    const CameraTuning *tuning;

    if (message != CAMERA_MESSAGE_ENTER)
        return;
    tuning = player_tuning(camera->player);
    camera->watched_id = NO_OBJECT;
    camera_settings_start(camera, tuning);
    camera_lens_start(camera, tuning);
    guest_thiscall(CAMERA_TARGET_SNAP_VA, camera_va, 0, NULL);
    guest_thiscall(CAMERA_PLACE_VA, camera_va, 2, arguments);
    camera->start_eye = GUEST(const CameraNode, camera->node)->position;
    camera->start_look_at = GUEST(const CameraLens, GUEST(const CameraNode, camera->node)->lens)->target;
    camera_ask(camera_va, CAMERA_STATE_FOLLOW);
    guest_thiscall(CAMERA_START_POSE_VA, camera_va, 0, NULL);
}

/* thiscall, two arguments (the message, the step, unused); ret 8; a vector of locals and four
 * registers saved */
void camera_follow_glue_state_initial(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 0x1Cu;
    camera_state_initial(g_ecx, message, entry - (uint32_t)sizeof(ViewVec3));
    g_esp = entry;
    guest_return(8);
}

/* what starting the camera over writes: the camera and its control block, the pose, the rest of
 * the lens, and what is set in the scene */
static int camera_start_ranges(GuestRange *out, int max, uint32_t camera_va)
{
    const uint32_t node = GUEST(const FollowCamera, camera_va)->node;
    const uint32_t scene = GUEST(const SharedCamera, shared_camera_va())->scene;
    int n = camera_change_ranges(out, max, 0, camera_va);

    n = camera_start_pose_ranges(out, max, n, camera_va);
    n = add_write_range(out, max, n, GUEST(const CameraNode, node)->lens + (uint32_t)offsetof(CameraLens, field_of_view),
                        sizeof(CameraLens) - offsetof(CameraLens, field_of_view));
    if (scene) {
        const uint32_t placed = GUEST(const FollowScene, scene)->placed;
        n = add_write_range(out, max, n, placed + (uint32_t)offsetof(ScenePlaced, position), sizeof(ViewVec3));
        n = add_write_range(out, max, n, placed + (uint32_t)offsetof(ScenePlaced, extent), sizeof(float));
    }
    return n;
}

int camera_follow_writes_restart(GuestRange *out, int max) { return camera_start_ranges(out, max, g_ecx); }

/* ---- SUNK ---- */

/* May the sunk camera swing round behind the player? Not while flag 4 of his mode is set, for a
 * turn under `turn_near`, or when the camera is within `turn_opposite` of his front. `size` is
 * the original's own first argument: it ends holding the size of the turn. */
static bool sunk_swings(const FollowCamera *camera, const CameraTuning *tuning, float heading, float *size)
{
    const uint32_t arguments[2] = { float_bits(camera->yaw.value), float_bits(heading) };

    *size = (float)call_float(ANGLE_TURN_VA, 2, arguments);
    *size = (float)magnitude(*size);
    if (ask(PLAYER_FLAG_4_VA, camera->player) || *size < tuning->turn_near)
        return false;
    return !(magnitude((float)x87_sub(*size, game_float(PI_VA))) < (double)tuning->turn_opposite);
}

/* Once the two waits are over, yaw is pulled to the player's heading, if it may swing; until then
 * it coasts, with other gains. */
static void sunk_yaw(FollowCamera *camera, const CameraTuning *tuning, float heading, float *size)
{
    const float tiny = game_float(TINY_STEP_VA);

    if (camera->turn_wait < tiny && camera->stick_wait < tiny) {
        camera->pitch_pulls = 1;
        if (sunk_swings(camera, tuning, heading, size)) {
            camera->yaw_pulls = 1;
            camera->yaw.target = heading;
        } else {
            camera->unknown_0x1C0 = 0.0f;
            camera->unknown_0x1C4 = 1.0f;
            camera->yaw_pulls = 0;
        }
        camera_gains_set(camera, &tuning->sunk_pitch, &tuning->follow_yaw, TARGET_GAINS_FOLLOW_VA);
    } else {
        camera->unknown_0x1C0 = 0.0f;
        camera->unknown_0x1C4 = 1.0f;
        camera_gains_set(camera, &tuning->sunk_pitch, &tuning->sunk_yaw_waiting, TARGET_GAINS_SUNK_VA);
        camera->yaw_pulls = 0;
    }
}

/* 0x0004D340: SUNK, while the player is under the surface: looks down as steeply as it can, from
 * far enough back to be over it:
 *     distance = the tuning's + depth / sin(60 degrees) */
static void camera_state_sunk(uint32_t camera_va, uint32_t message, uint32_t dt_bits, float dt, float *size)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);
    const CameraTuning *tuning = player_tuning(camera->player);
    double above, slope;
    float heading;

    if (message == CAMERA_MESSAGE_ENTER) {
        camera_gains_set(camera, &tuning->sunk_pitch, &tuning->follow_yaw, TARGET_GAINS_FOLLOW_VA);
        camera->stick_wait = game_float(STATE_STICK_WAIT_VA);
        return;
    }
    if (message != CAMERA_MESSAGE_STEP)
        return;
    above = ask_float(PLAYER_ABOVE_SURFACE_VA, camera->player);
    if (above > (double)game_float(GAME_FLOAT_0_VA)) {
        camera_ask(camera_va, CAMERA_STATE_FOLLOW);
        return;
    }
    if (!(dt > game_float(TINY_STEP_VA)))
        return;
    heading = (float)ask_float(PLAYER_HEADING_VA, camera->player);
    sunk_yaw(camera, tuning, heading, size);
    camera->pitch.target = game_float(PITCH_LOWEST_VA);
    slope = call_float_1(FAST_SIN_VA, game_float(PITCH_LOWEST_VA));
    tween_set(camera_va + (uint32_t)offsetof(FollowCamera, distance),
              (float)x87_add(x87_div((float)above, slope), tuning->distance));
    camera_common_step_call(camera_va, dt_bits);
}

/* thiscall, two arguments (the message, whose slot takes the size of the turn; the step); ret 8;
 * two locals and two registers saved */
void camera_follow_glue_state_sunk(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0), dt_bits = guest_arg(1);
    const float dt = *GUEST(const float, entry + 8u);
    g_esp = entry - 16u;
    camera_state_sunk(g_ecx, message, dt_bits, dt, GUEST(float, entry + 4u));
    g_esp = entry;
    guest_return(8);
}

/* ---- FOCUS and FOCUS_2 ---- */

/* the locals of both: the vectors sit at different places in the two */
typedef struct { uint32_t direction, from, focus; } FocusLocals;

/* the direction from the look-at point to the focus point (less focus_drop), of length 1 */
static void focus_direction(uint32_t camera_va, const FocusLocals *locals)
{
    const FollowCamera *camera = GUEST(const FollowCamera, camera_va);
    const PlayerTargeting *targeting;
    ViewVec3 *focus = GUEST(ViewVec3, locals->focus);

    unsprung_target(camera_va, camera->subject, locals->from);
    targeting = GUEST(const PlayerTargeting, GUEST(const CameraPlayer, camera->subject)->targeting);
    focus->x = targeting->focus.x;
    focus->y = targeting->focus.y;
    focus->z = (float)x87_sub(targeting->focus.z, camera->focus_drop.value);
    guest_call(VEC3_SUB_VA, locals->direction, locals->focus, 1, &locals->from);
    guest_thiscall(VEC3_NORMALIZE_VA, locals->direction, 0, NULL);
}

/* pitch = the direction's angle up + the default pitch, which is left in `default_pitch` */
static float focus_pitch(const FollowCamera *camera, float up, float *default_pitch)
{
    *default_pitch = camera->default_pitch.value;
    return (float)x87_add(call_float_1(FAST_ASIN_VA, up), *default_pitch);
}

/* 0x0004D810: FOCUS_2: look past the player at the focus point, unless focus_held_since is set.
 * 0x4CBE0 never lets the camera into it. `default_pitch` is the original's own first argument. */
static void camera_state_focus_2(uint32_t camera_va, uint32_t message, uint32_t dt_bits, float dt,
                                 float *default_pitch, const FocusLocals *locals)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);

    if (message == CAMERA_MESSAGE_ENTER) {
        const CameraTuning *tuning = player_tuning(camera->player);
        camera_gains_set(camera, &tuning->focus_2_pitch, &tuning->focus_2_yaw, TARGET_GAINS_FOCUS_2_VA);
        return;
    }
    if (message != CAMERA_MESSAGE_STEP || !(dt > game_float(TINY_STEP_VA)))
        return;
    if (camera->focus_held_since < game_float(TINY_STEP_VA)) {
        const ViewVec3 *direction = GUEST(const ViewVec3, locals->direction);
        float yaw;
        camera->pitch_pulls = 1;
        camera->yaw_pulls = 1;
        focus_direction(camera_va, locals);
        yaw = (float)direction_of(direction->x, direction->y);
        yaw = (float)call_float_1(ANGLE_POSITIVE_VA, yaw);
        camera->pitch.target = focus_pitch(camera, direction->z, default_pitch);
        camera->yaw.target = yaw;
    }
    camera_common_step_call(camera_va, dt_bits);
}

/* thiscall, two arguments (the message, whose slot takes the default pitch; the step); ret 8;
 * 0x28 bytes of locals and one register saved */
void camera_follow_glue_state_focus_2(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0), dt_bits = guest_arg(1);
    const float dt = *GUEST(const float, entry + 8u);
    const FocusLocals locals = { .from = entry - 0x24u, .direction = entry - 0x18u, .focus = entry - 0x0Cu };
    g_esp = entry - 0x2Cu;
    camera_state_focus_2(g_ecx, message, dt_bits, dt, GUEST(float, entry + 4u), &locals);
    g_esp = entry;
    guest_return(8);
}

#define FOCUS_BIAS          0.0735f           /* taken off the direction's height */

/* 0x0004D650: FOCUS: look past the player at the focus point, a little under it. While it lasts
 * SUNK's wait is kept up. `bias_va` is a local; `default_pitch` the original's own first
 * argument. */
static void camera_state_focus(uint32_t camera_va, uint32_t message, uint32_t dt_bits, float dt,
                               float *default_pitch, const FocusLocals *locals, uint32_t bias_va)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);
    const CameraTuning *tuning = player_tuning(camera->player);
    const ViewVec3 *direction = GUEST(const ViewVec3, locals->direction);

    if (message == CAMERA_MESSAGE_ENTER) {
        camera_gains_set(camera, &tuning->sunk_pitch, &tuning->focus_yaw, TARGET_GAINS_FOCUS_VA);
        return;
    }
    if (message != CAMERA_MESSAGE_STEP || !(dt > game_float(TINY_STEP_VA)))
        return;
    camera->pitch_pulls = 1;
    camera->yaw_pulls = 1;
    camera->turn_wait = (float)x87_add(tuning->focus_turn_wait, camera->turn_wait_extra);
    focus_direction(camera_va, locals);
    *GUEST(ViewVec3, bias_va) = (ViewVec3){ 0.0f, 0.0f, FOCUS_BIAS };
    guest_call(VEC3_SUB_VA, locals->direction, locals->direction, 1, &bias_va);
    guest_thiscall(VEC3_NORMALIZE_VA, locals->direction, 0, NULL);
    camera->pitch.target = focus_pitch(camera, direction->z, default_pitch);
    camera->yaw.target = (float)direction_of(direction->x, direction->y);
    camera_common_step_call(camera_va, dt_bits);
}

/* thiscall, two arguments (the message, whose slot takes the default pitch; the step); ret 8;
 * 0x30 bytes of locals and one register saved */
void camera_follow_glue_state_focus(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0), dt_bits = guest_arg(1);
    const float dt = *GUEST(const float, entry + 8u);
    const FocusLocals locals = { .direction = entry - 0x30u, .from = entry - 0x24u, .focus = entry - 0x18u };
    g_esp = entry - 0x34u;
    camera_state_focus(g_ecx, message, dt_bits, dt, GUEST(float, entry + 4u), &locals, entry - 0x0Cu);
    g_esp = entry;
    guest_return(8);
}

/* ---- RETURN ---- */

/* 0x0004D9B0: RETURN: swing back behind the player and to the default pitch; 0x4CF60 ends it.
 * `default_pitch` is the original's own first argument. */
static void camera_state_return(uint32_t camera_va, uint32_t message, uint32_t dt_bits, float *default_pitch)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);

    if (message == CAMERA_MESSAGE_ENTER) {
        const CameraTuning *tuning = player_tuning(camera->player);
        camera_gains_set(camera, &tuning->return_pitch, &tuning->return_yaw, TARGET_GAINS_RETURN_VA);
        *default_pitch = camera->default_pitch.value;
        camera->pitch.target = (float)x87_add(ask_float(PLAYER_PITCH_VA, camera->player), *default_pitch);
        camera->yaw.target = (float)ask_float(PLAYER_HEADING_VA, camera->player);
        camera->stick_wait = 0.0f;
        camera->turn_wait = 0.0f;
        camera->pitch_pulls = 1;
        camera->yaw_pulls = 1;
    } else if (message == CAMERA_MESSAGE_STEP) {
        camera->turn_wait = 0.0f;
        camera->stick_wait = 0.0f;
        camera_common_step_call(camera_va, dt_bits);
    }
}

/* thiscall, two arguments (the message, whose slot takes the default pitch; the step); ret 8;
 * one register saved */
void camera_follow_glue_state_return(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0), dt_bits = guest_arg(1);
    g_esp = entry - 4u;
    camera_state_return(g_ecx, message, dt_bits, GUEST(float, entry + 4u));
    g_esp = entry;
    guest_return(8);
}

/* ---- WATCH ---- */

typedef struct {
    ViewVec3 base;                   /* +0x00  over the player */
    ViewVec3 watched;                /* +0x0C */
    ViewVec3 arm;                    /* +0x18  from the eye to `base` */
} WatchFrame;
_Static_assert(offsetof(WatchFrame, arm) == 0x18, "WatchFrame layout");

typedef struct { uint8_t unknown_0x00[0x18]; uint32_t placed; uint32_t position; } WatchedClass;
_Static_assert(offsetof(WatchedClass, placed) == 0x18, "WatchedClass layout");      /* () -> object or 0 */
_Static_assert(offsetof(WatchedClass, position) == 0x1C, "WatchedClass layout");    /* () -> ViewVec3 * */

/* what WATCH looks at: the watched object, or the point over the player when there is none */
static ViewVec3 watched_point(uint32_t camera_va, const ViewVec3 *base)
{
    uint32_t object = guest_thiscall(OBJECT_VALUE_BY_ID_VA, camera_va + (uint32_t)offsetof(FollowCamera, watched_id),
                                     0, NULL);
    if (object)
        object = guest_thiscall(GUEST(const WatchedClass, GUEST(const VirtualObject, object)->vtable)->placed, object,
                                0, NULL);
    if (object)
        base = GUEST(const ViewVec3, guest_thiscall(
                         GUEST(const WatchedClass, GUEST(const VirtualObject, object)->vtable)->position, object, 0, NULL));
    return *base;
}

/* the part of the distance the eye is from the player, at most 1; `length` takes the length */
static float watch_free_part(const FollowCamera *camera, uint32_t frame_va, float *length)
{
    const uint32_t arm = frame_va + (uint32_t)offsetof(WatchFrame, arm);
    const uint32_t base = frame_va + (uint32_t)offsetof(WatchFrame, base);
    const uint32_t eye = camera->node + (uint32_t)offsetof(CameraNode, position);
    const CameraTuning *tuning = player_tuning(camera->player);
    uint32_t arguments[3];

    guest_call(VEC3_SUB_VA, arm, base, 1, &eye);
    *length = (float)ask_float(VEC3_LENGTH_VA, arm);
    arguments[0] = 0;
    arguments[1] = float_bits(*length);
    arguments[2] = float_bits(tuning->distance);
    return (float)x87_div(call_float(CLAMP_FLOAT_VA, 3, arguments), tuning->distance);
}

/* one step of WATCH: the eye stays where it is and the look-at point goes to what is watched */
static void watch_step(uint32_t camera_va, uint32_t dt_bits, float *length, uint32_t frame_va)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);
    WatchFrame *frame = GUEST(WatchFrame, frame_va);
    const uint32_t watched_va = frame_va + (uint32_t)offsetof(WatchFrame, watched);
    uint32_t arguments[2] = { dt_bits, 0 };

    camera->pitch_pulls = 1;
    camera->yaw_pulls = 1;
    unsprung_target(camera_va, camera->player, frame_va + (uint32_t)offsetof(WatchFrame, base));
    frame->watched = watched_point(camera_va, &frame->base);
    arguments[1] = float_bits(watch_free_part(camera, frame_va, length));
    guest_thiscall(CAMERA_REACH_VA, camera_va, 2, arguments);

    camera->target[AXIS_Z].target = frame->watched.z;
    camera->target[AXIS_X].target = frame->watched.x;
    camera->target[AXIS_Y].target = frame->watched.y;
    arguments[1] = 1;
    guest_thiscall(CAMERA_SPRINGS_STEP_VA, camera_va + (uint32_t)offsetof(FollowCamera, target), 2, arguments);
    frame->watched = sprung_target(camera);
    guest_thiscall(CAMERA_LOOK_AT_SET_VA, camera_va, 1, &watched_va);
}

/* 0x0004E090: WATCH. Leaving it forgets the watched object. `length` is the original's own first
 * argument. */
static void camera_state_watch(uint32_t camera_va, uint32_t message, uint32_t dt_bits, float dt,
                               float *length, uint32_t frame_va)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);

    if (message == CAMERA_MESSAGE_ENTER) {
        const CameraTuning *tuning = player_tuning(camera->player);
        camera_gains_set(camera, &tuning->watch_pitch, &tuning->watch_yaw, TARGET_GAINS_WATCH_VA);
    } else if (message == CAMERA_MESSAGE_EXIT) {
        camera->watched_id = NO_OBJECT;
    } else if (message == CAMERA_MESSAGE_STEP && dt > game_float(TINY_STEP_VA)) {
        watch_step(camera_va, dt_bits, length, frame_va);
    }
}

/* thiscall, two arguments (the message, whose slot takes the length; the step); ret 8; 0x24 bytes
 * of locals and three registers saved */
void camera_follow_glue_state_watch(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0), dt_bits = guest_arg(1);
    const float dt = *GUEST(const float, entry + 8u);
    g_esp = entry - 0x30u;
    camera_state_watch(g_ecx, message, dt_bits, dt, GUEST(float, entry + 4u), entry - (uint32_t)sizeof(WatchFrame));
    g_esp = entry;
    guest_return(8);
}

/* ---------------------------------------------------------------- two other objects with states */

/* 0x00083840: the message handler (slot +0x08) of an object with a state machine at +0x10: on
 * the frame's "simulate" message it steps its state, and every message goes on to the handler
 * its base class has. */
#define MESSAGE_SIMULATE_STATES 0xD2EB1B81u    /* sent every frame, with the seconds */
#define BASE_MESSAGE_VA         0x00111650u    /* thiscall (message) */
typedef struct {
    uint8_t            unknown_0x00[0x10];
    CameraStateMachine states;       /* +0x10 */
} StatefulObject;
_Static_assert(offsetof(StatefulObject, states) == 0x10, "StatefulObject layout");

static void stateful_object_message(uint32_t object, uint32_t message_va)
{
    const StepMessage *message = GUEST(const StepMessage, message_va);
    if (message->id == MESSAGE_SIMULATE_STATES) {
        const uint32_t arguments[2] = { object, message->step };
        guest_thiscall(CAMERA_STATE_STEP_VA, object + (uint32_t)offsetof(StatefulObject, states), 2, arguments);
    }
    guest_thiscall(BASE_MESSAGE_VA, object, 1, &message_va);
}

/* thiscall, one argument; ret 4; two registers saved; no result */
void camera_follow_glue_stateful_object_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 8u;
    stateful_object_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

/* 0x0009F490: step an object's state, telling the state first, once, when something has been
 * noted for it. */
#define MESSAGE_NOTED 0x6273E4D4u
typedef struct {
    uint8_t            unknown_0x00[0x24];
    CameraStateMachine states;       /* +0x24 */
    uint8_t            noted;        /* +0x3C */
} NotedStates;
_Static_assert(offsetof(NotedStates, states) == 0x24, "NotedStates layout");
_Static_assert(offsetof(NotedStates, noted) == 0x3C, "NotedStates layout");

static void noted_states_step(uint32_t object, uint32_t step_bits)
{
    NotedStates *o = GUEST(NotedStates, object);
    const uint32_t arguments[2] = { object, step_bits };
    if (o->noted) {
        o->noted = 0;
        state_send(o->states.current, object, MESSAGE_NOTED, 0);
    }
    guest_thiscall(CAMERA_STATE_STEP_VA, object + (uint32_t)offsetof(NotedStates, states), 2, arguments);
}

/* thiscall, one argument; ret 4; one register saved; no result */
void camera_follow_glue_noted_states_step(void)
{
    const uint32_t entry = g_esp, step_bits = guest_arg(0);
    g_esp = entry - 4u;
    noted_states_step(g_ecx, step_bits);
    g_esp = entry;
    guest_return(4);
}

/* 0x0009F450: the message handler of the part of an object that 0x0009F490 above steps (vtable
 * 0x0022DF90): when the property it waits for is set on its owner, to B2C53B91, its present state
 * is told at once, with the same message. */
#define MESSAGE_PROPERTY_SET  0xCEE59BD2u
#define NOTED_PROPERTY_VALUE  0xB2C53B91u
typedef struct {
    uint32_t vtable, id;             /* +0x04 */
    uint32_t unknown_0x08;
    uint32_t property;               /* +0x0C */
    uint32_t value;                  /* +0x10 */
    uint8_t  unknown_0x14[0x18];
    uint32_t owner;                  /* +0x2C */
} PropertySetMessage;
_Static_assert(offsetof(PropertySetMessage, owner) == 0x2C, "PropertySetMessage layout");
typedef struct {
    uint32_t vtable, owner;          /* +0x04 */
    uint8_t  unknown_0x08[0x10];
    uint32_t awaited_property;       /* +0x18 */
} NotedStatesWaiting;                /* the same object as NotedStates */
_Static_assert(offsetof(NotedStatesWaiting, awaited_property) == 0x18, "NotedStatesWaiting layout");

static void noted_states_message(uint32_t object, uint32_t message_va)
{
    const NotedStatesWaiting *waiting = GUEST(const NotedStatesWaiting, object);
    const PropertySetMessage *message = GUEST(const PropertySetMessage, message_va);
    if (message->id == MESSAGE_PROPERTY_SET && message->owner == waiting->owner
        && message->property == waiting->awaited_property && message->value == NOTED_PROPERTY_VALUE)
        state_send(GUEST(const NotedStates, object)->states.current, object, MESSAGE_NOTED, 0);
}

/* thiscall, one argument; ret 4; no result */
void camera_follow_glue_noted_states_message(void)
{
    noted_states_message(g_ecx, guest_arg(0));
    guest_return(4);
}

/* 0x00080880: the player asks for a way of looking (slot +0x134 of his vtable 0x0022C9F8; what a
 * script's focus and the end of it come down to): a target and a mode, or neither to go back.
 *
 *     mode 2   the camera goes to FOCUS_2
 *     mode 3   to FOCUS, and the player's mover to its state 250 (any phase), unless its flag 0x40
 *              is set
 *     mode 4   to FOCUS
 *     mode 0 or no target   to FOLLOW, and a mover in one of the focus states leaves it:
 *              252 for 31, 253 for 35, 250 and 251 for 254
 *
 * With a target the player must agree to it (slot +0x110), and while the camera is in WATCH
 * nothing is changed at all. */
enum { FOCUS_MODE_SECOND = 2, FOCUS_MODE_WITH_MOVER = 3, FOCUS_MODE_CAMERA_ONLY = 4 };
enum { MOVER_FOCUS = 250, MOVER_FOCUS_2 = 251, MOVER_FOCUS_3 = 252, MOVER_FOCUS_4 = 253,
       MOVER_FOCUS_END = 254, MOVER_AFTER_FOCUS_3 = 31, MOVER_AFTER_FOCUS_4 = 35 };
#define MOVER_ANY_PHASE        ((uint32_t)-2)
enum { MOVER_KEEPS_STATE = 0x40 };
typedef struct {
    uint8_t  unknown_0x00[0x110];
    uint32_t agrees_to_focus;        /* +0x110  (target) -> bool */
} FocusPlayerClass;
_Static_assert(offsetof(FocusPlayerClass, agrees_to_focus) == 0x110, "FocusPlayerClass layout");
typedef struct {
    uint32_t vtable;                 /* +0x000  FocusPlayerClass * */
    uint8_t  unknown_0x04[0x12C];
    uint32_t mover;                  /* +0x130  FocusMover * */
    uint32_t camera;                 /* +0x134  FollowCamera * */
} FocusPlayer;
_Static_assert(offsetof(FocusPlayer, mover) == 0x130, "FocusPlayer layout");
typedef struct {
    uint32_t vtable;                 /* +0x00  FocusMoverClass * */
    uint8_t  unknown_0x04[0x44];
    uint32_t state;                  /* +0x48 */
    uint32_t flags;                  /* +0x4C  FocusMoverFlags *, may be 0 */
} FocusMover;
_Static_assert(offsetof(FocusMover, state) == 0x48, "FocusMover layout");
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t set_state; } FocusMoverClass;      /* +0x4C  (state, phase) */
typedef struct { uint8_t unknown_0x00[0x08]; uint32_t bits; } FocusMoverFlags;           /* +0x08 */
/* the arguments' place, where the original leaves those of its last call (kept) */
typedef struct { uint32_t first, second; } FocusRequest;

static void focus_ask_camera_last(uint32_t camera, uint32_t state, FocusRequest *request)
{
    *request = (FocusRequest){ state, 0 };
    const uint32_t arguments[2] = { state, 0 };
    guest_thiscall(CAMERA_STATE_ASK_VA, camera, 2, arguments);
}

static void focus_mover_state(uint32_t mover_va, uint32_t state, FocusRequest *request)
{
    *request = (FocusRequest){ state, MOVER_ANY_PHASE };
    const uint32_t arguments[2] = { state, MOVER_ANY_PHASE };
    guest_thiscall(GUEST(const FocusMoverClass, GUEST(const FocusMover, mover_va)->vtable)->set_state, mover_va, 2, arguments);
}

static void focus_end(const FocusPlayer *player, FocusRequest *request)
{
    const uint32_t arguments[2] = { CAMERA_STATE_FOLLOW, 0 };
    guest_thiscall(CAMERA_STATE_ASK_VA, player->camera, 2, arguments);
    const uint32_t mover = player->mover, state = GUEST(const FocusMover, mover)->state;
    if (state == MOVER_FOCUS_3)
        focus_mover_state(mover, MOVER_AFTER_FOCUS_3, request);
    else if (state == MOVER_FOCUS_4)
        focus_mover_state(mover, MOVER_AFTER_FOCUS_4, request);
    else if (state == MOVER_FOCUS || state == MOVER_FOCUS_2)
        focus_mover_state(mover, MOVER_FOCUS_END, request);
}

static void focus_with_mover(const FocusPlayer *player, FocusRequest *request)
{
    const uint32_t arguments[2] = { CAMERA_STATE_FOCUS, 0 };
    guest_thiscall(CAMERA_STATE_ASK_VA, player->camera, 2, arguments);
    const uint32_t mover = player->mover, flags = GUEST(const FocusMover, mover)->flags;
    if (!flags || !(GUEST(const FocusMoverFlags, flags)->bits & MOVER_KEEPS_STATE))
        focus_mover_state(mover, MOVER_FOCUS, request);
}

static void player_focus(uint32_t player_va, FocusRequest *request)
{
    const FocusPlayer *player = GUEST(const FocusPlayer, player_va);
    const uint32_t target = request->first, mode = request->second;
    const uint32_t current = GUEST(const FollowCamera, player->camera)->states.current;
    if (GUEST(const CameraState, current)->name == CAMERA_STATE_WATCH)
        return;
    if (!mode || !target) {
        focus_end(player, request);
        return;
    }
    if (!(uint8_t)guest_thiscall(GUEST(const FocusPlayerClass, player->vtable)->agrees_to_focus, player_va, 1, &target))
        return;
    if (mode == FOCUS_MODE_SECOND)
        focus_ask_camera_last(player->camera, CAMERA_STATE_FOCUS_2, request);
    else if (mode == FOCUS_MODE_WITH_MOVER)
        focus_with_mover(player, request);
    else if (mode == FOCUS_MODE_CAMERA_ONLY)
        focus_ask_camera_last(player->camera, CAMERA_STATE_FOCUS, request);
}

/* thiscall, two arguments; ret 8 (some paths are tail jumps, whose targets pop the same two);
 * two registers saved; no result */
void camera_follow_glue_player_focus(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    player_focus(g_ecx, GUEST(FocusRequest, entry + 4u));
    g_esp = entry;
    guest_return(8);
}

/* 0x0008FE60: put the camera of another class (vtable 0x0022EF48, slot +0x48) at rest on its subject.
 * It keeps a spring for each part of the eye and of the look-at point:
 *     look-at = position + (0, 0, look_at_height)
 *     eye     = look-at + (-distance cos yaw, -distance sin yaw, eye_height)
 * Each spring starts there, moving as the subject's body does, and both points go to the place the
 * camera starts from. */
#define FAST_COS_VA      0x000D4420u   /* (angle) -> float */
#define VEC3_ADD_TO_VA   0x000D47B0u   /* registers: a, b; a += b */
#define SUBJECT_BODY_OWNER 0xC0u       /* the subject's body-owner interface */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t velocity; } SubjectBodyClass;      /* +0x18: (out) */
_Static_assert(offsetof(SubjectBodyClass, velocity) == 0x18, "SubjectBodyClass layout");
typedef struct {
    uint8_t      unknown_0x000[0x18];
    ViewVec3     start_eye;      /* +0x018 */
    ViewVec3     start_look_at;  /* +0x024 */
    uint8_t      unknown_0x030[0x0C];
    uint32_t     subject;        /* +0x03C  CameraPlayer * */
    uint8_t      unknown_0x040[0x4C];
    CameraSpring eye[AXES];      /* +0x08C */
    CameraSpring look_at[AXES];  /* +0x0D4 */
    uint8_t      unknown_0x11C[4];
    float        distance;       /* +0x120 */
    uint8_t      unknown_0x124[0x14];
    float        eye_height;     /* +0x138  over the look-at point */
    uint8_t      unknown_0x13C[0x14];
    float        look_at_height; /* +0x150  over the subject's position */
} TrailingCamera;
_Static_assert(offsetof(TrailingCamera, subject) == 0x3C, "TrailingCamera layout");
_Static_assert(offsetof(TrailingCamera, eye) == 0x8C, "TrailingCamera layout");
_Static_assert(offsetof(TrailingCamera, look_at) == 0xD4, "TrailingCamera layout");
_Static_assert(offsetof(TrailingCamera, distance) == 0x120, "TrailingCamera layout");
_Static_assert(offsetof(TrailingCamera, eye_height) == 0x138, "TrailingCamera layout");
_Static_assert(offsetof(TrailingCamera, look_at_height) == 0x150, "TrailingCamera layout");
typedef struct { ViewVec3 eye, look_at, velocity; } TrailingFrame;   /* its vectors, in the original's places */
_Static_assert(sizeof(TrailingFrame) == 0x24, "TrailingFrame size");

static void trailing_points(const TrailingCamera *camera, uint32_t frame_va)
{
    TrailingFrame *f = GUEST(TrailingFrame, frame_va);
    const uint32_t placed = camera->subject + (uint32_t)offsetof(CameraPlayer, placed_part);
    const ViewVec3 *at = GUEST(const ViewVec3,
        guest_thiscall(GUEST(const PlacedPartClass, GUEST_U32(placed))->position, placed, 0, NULL));
    f->look_at.x = at->x;
    f->look_at.y = at->y;
    f->look_at.z = (float)x87_add(camera->look_at_height, at->z);

    guest_thiscall(PLAYER_YAW_VA, camera->subject, 0, NULL);
    const float yaw = (float)guest_pop_st0();
    const float distance = camera->distance;
    f->eye.x = (float)-x87_mul(call_float_1(FAST_COS_VA, yaw), distance);
    f->eye.y = (float)-x87_mul(call_float_1(FAST_SIN_VA, yaw), distance);
    f->eye.z = camera->eye_height;
    guest_call(VEC3_ADD_TO_VA, frame_va + (uint32_t)offsetof(TrailingFrame, eye),
               frame_va + (uint32_t)offsetof(TrailingFrame, look_at), 0, NULL);
}

static void springs_rest(CameraSpring springs[AXES], const ViewVec3 *at)
{
    spring_rest(&springs[AXIS_X], at->x);
    spring_rest(&springs[AXIS_Y], at->y);
    spring_rest(&springs[AXIS_Z], at->z);
}

static void springs_velocity(CameraSpring springs[AXES], const ViewVec3 *velocity)
{
    springs[AXIS_X].velocity = velocity->x;
    springs[AXIS_Y].velocity = velocity->y;
    springs[AXIS_Z].velocity = velocity->z;
}

static ViewVec3 springs_values(const CameraSpring springs[AXES])
{
    return (ViewVec3){ springs[AXIS_X].value, springs[AXIS_Y].value, springs[AXIS_Z].value };
}

static void trailing_camera_snap(uint32_t camera_va, uint32_t frame_va)
{
    TrailingCamera *camera = GUEST(TrailingCamera, camera_va);
    const TrailingFrame *f = GUEST(const TrailingFrame, frame_va);
    const uint32_t velocity_va = frame_va + (uint32_t)offsetof(TrailingFrame, velocity);

    trailing_points(camera, frame_va);
    springs_rest(camera->eye, &f->eye);
    springs_rest(camera->look_at, &f->look_at);
    const uint32_t body = camera->subject + SUBJECT_BODY_OWNER;
    guest_thiscall(GUEST(const SubjectBodyClass, GUEST_U32(body))->velocity, body, 1, &velocity_va);
    springs_velocity(camera->look_at, &f->velocity);
    springs_velocity(camera->eye, &f->velocity);
    camera->start_eye = springs_values(camera->eye);
    camera->start_look_at = springs_values(camera->look_at);
}

/* thiscall, plain ret; 0x2C bytes of locals, the vectors at the top, and two registers saved; no
 * result. The body's velocity method may keep a copy: camera_follow_writes_decline. */
void camera_follow_glue_trailing_camera_snap(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x34u;
    trailing_camera_snap(g_ecx, entry - (uint32_t)sizeof(TrailingFrame));
    g_esp = entry;
    guest_return(0);
}


/* 0x0009F4C0: construct the part of an object that steps states of its own (noted_states_step, above): its owner,
 * who asked for it, the state machine, put straight into its state 2, and a record of the owner's. */
#define NOTED_STATES_VTABLE     0x0022DF90u
#define NOTED_STATES_TABLE_VA   0x0024A730u
#define NOTED_STATES_COUNT_VA   0x0022F834u
#define NOTED_STATES_FIRST      2u
#define NOTED_STATES_RECORD     0xC64D8CB0u
#define OWNER_RECORD_VA         0x001078C0u  /* thiscall (key) -> record */
typedef struct {
    uint32_t           vtable, owner, asker;                     /* +0x04, +0x08 */
    uint32_t           record;                                   /* +0x0C */
    uint32_t           zero_0x10[2], awaited_property, zero_0x1C;      /* +0x18 */
    uint8_t            flag_0x20, unknown_0x21[3];
    CameraStateMachine states;                                   /* +0x24 */
    uint8_t            noted, flag_0x3D, given;                  /* +0x3C.. */
} NewNotedStates;                                                /* NotedStates, all of it */
_Static_assert(offsetof(NewNotedStates, awaited_property) == offsetof(NotedStatesWaiting, awaited_property), "NewNotedStates layout");
_Static_assert(offsetof(NewNotedStates, states) == offsetof(NotedStates, states), "NewNotedStates layout");
_Static_assert(offsetof(NewNotedStates, given) == 0x3E, "NewNotedStates layout");

static void noted_states_construct(uint32_t self, uint32_t owner, uint8_t given, uint32_t asker)
{
    NewNotedStates *o = GUEST(NewNotedStates, self);
    CameraStateMachine *m = &o->states;
    const uint32_t first = NOTED_STATES_FIRST, key = NOTED_STATES_RECORD;
    o->asker = asker;
    o->vtable = NOTED_STATES_VTABLE;
    o->owner = owner;
    o->record = 0;
    o->zero_0x10[0] = o->zero_0x10[1] = o->awaited_property = o->zero_0x1C = 0;
    o->flag_0x20 = 0;
    m->states = m->requested = NOTED_STATES_TABLE_VA;
    m->count = GUEST_U32(NOTED_STATES_COUNT_VA);
    m->previous = m->current = 0;
    m->hold_exit = 0;
    guest_thiscall(PAIR_ARRAY_FIND_VA, self + (uint32_t)offsetof(NewNotedStates, states), 1, &first);
    m->current = m->requested;
    m->hold_exit = 1;
    o->noted = o->flag_0x3D = 0;
    o->given = given;
    o->record = guest_thiscall(OWNER_RECORD_VA, o->owner, 1, &key);
}

/* thiscall (owner, a byte, who asked), ret 0xC; three saved registers; eax = this */
void camera_follow_glue_noted_states_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, owner = guest_arg(0), asker = guest_arg(2);
    const uint8_t given = *GUEST(const uint8_t, entry + 8u);
    g_esp = entry - 0x0Cu;
    noted_states_construct(self, owner, given, asker);
    g_esp = entry;
    g_eax = self;
    guest_return(12);
}

/* the object, in which the search leaves the state it found */
int camera_follow_writes_noted_states_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(NewNotedStates));
}

/* 0x000900F0 (slot +0x4C of the vtable 0x0022EF48; also the end of the constructor): put a camera of another class, which shares the
 * first 0x80 bytes with the one that follows Crypto, at its settings: three springs at rest on values from the tuning, the lens and
 * the scene's placed object as camera_lens_start sets them, then the class's own placing; that pose is kept as the starting one,
 * and the camera put at it. */
typedef struct {
    uint8_t  unknown_0x000[0x1E0];
    float    resting[3];             /* +0x1E0 */
    uint8_t  unknown_0x1EC[0x214 - 0x1EC];
    float    near_z, far_z;          /* +0x214, +0x218 */
    float    field_of_view, field_of_view_wide;      /* +0x21C, +0x220 */
    float    unknown_0x224, size_scale, size_bias;   /* +0x224, +0x228, +0x22C */
} OtherCameraTuning;
_Static_assert(offsetof(OtherCameraTuning, near_z) == 0x214 && offsetof(OtherCameraTuning, size_bias) == 0x22C, "OtherCameraTuning layout");
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t tuning; } OtherCameraSubject;  /* +0x1C  OtherCameraTuning * */
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t place; } OtherCameraVtable;    /* +0x48  () */
typedef struct {
    uint8_t      shared[0x80];       /* as FollowCamera */
    uint32_t     unknown_0x80;
    float        resting;            /* +0x84  the first spring's value, kept */
    uint8_t      unknown_0x88[0x11C - 0x88];
    CameraSpring springs[3];         /* +0x11C, +0x134, +0x14C */
} OtherCamera;
_Static_assert(offsetof(OtherCamera, resting) == 0x84 && offsetof(OtherCamera, springs) == 0x11C, "OtherCamera layout");

static void other_camera_lens_start(const FollowCamera *camera, const OtherCameraTuning *tuning)
{
    CameraLens *lens = GUEST(CameraLens, GUEST(const CameraNode, camera->node)->lens);
    const SharedCamera *shared = GUEST(const SharedCamera, shared_camera_va());
    lens->near_z = tuning->near_z;
    lens->far_z = tuning->far_z;
    lens->unknown_0x38 = tuning->unknown_0x224;
    lens->size_scale = tuning->size_scale;
    lens->size_bias = tuning->size_bias;
    lens->field_of_view = shared->screen_ratio == SCREEN_STANDARD ? tuning->field_of_view : tuning->field_of_view_wide;

    ScenePlaced *placed = GUEST(ScenePlaced, GUEST(const FollowScene, shared->scene)->placed);
    placed->position.x = 0.0f;
    placed->position.y = -camera->unknown_0x05C;
    placed->position.z = 0.0f;
    placed->extent = (float)x87_sub(camera->unknown_0x05C, camera->unknown_0x058);
}

static void other_camera_start(uint32_t camera_va)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);
    OtherCamera *other = GUEST(OtherCamera, camera_va);
    const OtherCameraTuning *tuning = GUEST(const OtherCameraTuning, GUEST(const OtherCameraSubject, camera->subject)->tuning);

    other->resting = x87_float_copy(tuning->resting[0]);
    for (int i = 0; i < 3; i++)
        spring_rest(&other->springs[i], x87_float_copy(tuning->resting[i]));
    other_camera_lens_start(camera, tuning);
    guest_thiscall(GUEST(const OtherCameraVtable, camera->vtable)->place, camera_va, 0, NULL);
    camera->start_eye = GUEST(const CameraNode, camera->node)->position;
    camera->start_look_at = GUEST(const CameraLens, GUEST(const CameraNode, camera->node)->lens)->target;
    guest_thiscall(CAMERA_START_POSE_VA, camera_va, 0, NULL);
}

/* thiscall, no arguments; two saved registers; the last call is a tail jump; the constructor reads no result. What the
 * class's placing writes is not known: camera_follow_writes_decline. */
void camera_follow_glue_other_camera_start(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    other_camera_start(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0004BFC0: make the common part of a camera (vtable 0x00229838) on what its base makes with no node given: a
 * scale of 1, three zeros and a 1 of its own, and in the lens two values the base left at 0.5 and 1000: 1 and 250. */
#define CAMERA_BASE_CONSTRUCT_VA 0x00111720u   /* thiscall (node, or 0: make one) */
#define COMMON_CAMERA_VTABLE     0x00229838u
#define CAMERA_START_VECTOR_VA   0x00278BECu
#define COMMON_CAMERA_FAR        250.0f
typedef struct {
    uint32_t vtable;                 /* +0x00 */
    uint8_t  unknown_0x04[0x0C];
    uint32_t node;                   /* +0x10  CommonCameraNode * */
    uint32_t unknown_0x14;
    float    ones_0x18[3];           /* +0x18 */
    ViewVec3 vector_0x24;            /* +0x24 */
    float    zeros_0x30[2];          /* +0x30 */
    float    one_0x38;               /* +0x38 */
} CommonCamera;
_Static_assert(offsetof(CommonCamera, node) == 0x10, "CommonCamera layout");
_Static_assert(offsetof(CommonCamera, one_0x38) == 0x38, "CommonCamera layout");
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t lens; } CommonCameraNode;                  /* +0x18 */
typedef struct { uint8_t unknown_0x00[0x2C]; float value_0x2C, value_0x30; } CommonCameraLens;   /* 0.5 and 1000 when made */

static CommonCameraLens *common_camera_lens(const CommonCamera *camera)
{
    return GUEST(CommonCameraLens, GUEST(const CommonCameraNode, camera->node)->lens);
}

static void common_camera_construct(uint32_t camera_va)
{
    CommonCamera *camera = GUEST(CommonCamera, camera_va);
    const uint32_t no_node = 0;
    guest_thiscall(CAMERA_BASE_CONSTRUCT_VA, camera_va, 1, &no_node);
    camera->vtable = COMMON_CAMERA_VTABLE;
    camera->ones_0x18[0] = camera->ones_0x18[1] = camera->ones_0x18[2] = 1.0f;
    camera->vector_0x24 = *GUEST(const ViewVec3, CAMERA_START_VECTOR_VA);
    camera->one_0x38 = 1.0f;
    camera->zeros_0x30[0] = camera->zeros_0x30[1] = 0.0f;
    common_camera_lens(camera)->value_0x2C = 1.0f;
    common_camera_lens(camera)->value_0x30 = COMMON_CAMERA_FAR;
}

/* thiscall, no arguments, one saved register, plain ret; the camera is the result. The base allocates a node and a
 * lens and joins a list: camera_follow_writes_decline. */
void camera_follow_glue_common_camera_construct(void)
{
    const uint32_t entry = g_esp, camera = g_ecx;
    g_esp = entry - 4u;
    common_camera_construct(camera);
    g_esp = entry;
    g_eax = camera;
    guest_return(0);
}

/* 0x0004CA10 (vtable 0x002298F0 holds it): camera.SetParam: a script sets one of the camera's values, by the
 * name's CRC, from its third argument on. Angles come in degrees. The default pitch and the heading take hold at
 * once: the spring is put at the value and stopped. Any other name is passed over. */
#define PARAM_ROTATE_X         0x5C788B33u
#define PARAM_ROTATE_Z         0x55FAB05Du
#define PARAM_SET_HEADING      0x737619E2u
#define PARAM_DEFAULT_PITCH    0x2E569396u
#define PARAM_DEFAULT_DISTANCE 0xC9BA5A20u
#define PARAM_TARGET_OFFSET    0x8CF40CDAu
#define PARAM_ANGLE_0x3DC      0x4D11B33Fu     /* these three: the names are not known */
#define PARAM_ANGLE_0x3E4      0xDF0B7C25u
#define PARAM_SWITCH           0x375CC234u
#define PARAM_SWITCH_VA        0x0025AB78u     /* nothing else is known to read it */
#define PARAM_NUMBER_VA        0x00139510u     /* all: thiscall on the Lua state; (index): the number, in ST0 */
#define PARAM_IS_NIL_VA        0x00139490u     /* (index): lua_is_nil, in al */
#define PARAM_COUNT_VA         0x001390A0u     /* (): how many values are on the stack */
#define PARAM_ROTATE_X_VA      0x0004C3F0u     /* both: thiscall on the camera (float): the stick */
#define PARAM_ROTATE_Z_VA      0x0004C450u
#define PARAM_RADIANS_VA       0x00225C1Cu     /* pi / 180 */
enum { PARAM_ARGUMENT = 3 };
typedef struct { uint8_t unknown_0x000[0x3DC]; float angle_0x3DC, unknown_0x3E0, angle_0x3E4; } CameraTuningAngles;
_Static_assert(offsetof(CameraTuningAngles, angle_0x3E4) == 0x3E4, "CameraTuningAngles layout");

static double param_number(uint32_t lua, uint32_t index)
{
    guest_thiscall(PARAM_NUMBER_VA, lua, 1, &index);
    return guest_pop_st0();
}

static float param_angle(uint32_t lua)
{
    return (float)x87_mul(param_number(lua, PARAM_ARGUMENT), game_float(PARAM_RADIANS_VA));
}

static void param_spring_set(CameraSpring *spring, float value)
{
    spring->value = spring->target = value;
    spring->velocity = 0.0f;
}

/* on or off by the argument; turned over when there is none */
static void param_switch(uint32_t lua)
{
    const uint32_t index = PARAM_ARGUMENT;
    uint8_t on = *GUEST(const uint8_t, PARAM_SWITCH_VA) == 0;
    if ((int32_t)guest_thiscall(PARAM_COUNT_VA, lua, 0, NULL) >= PARAM_ARGUMENT)
        on = !(uint8_t)guest_thiscall(PARAM_IS_NIL_VA, lua, 1, &index);
    *GUEST(uint8_t, PARAM_SWITCH_VA) = on;
}

/* the number goes to the stick's routine by way of the argument's slot (kept) */
static void param_stick(uint32_t camera_va, uint32_t lua, uint32_t stick_va, uint32_t *slot)
{
    *slot = float_bits((float)param_number(lua, PARAM_ARGUMENT));
    const uint32_t amount = *slot;
    guest_thiscall(stick_va, camera_va, 1, &amount);
}

static void camera_set_param(uint32_t camera_va, uint32_t lua, uint32_t name, uint32_t *slot)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);
    const uint32_t tuning_va = GUEST(const CameraPlayer, camera->player)->tuning;
    CameraTuning *tuning = GUEST(CameraTuning, tuning_va);
    if (name == PARAM_ROTATE_X) {
        param_stick(camera_va, lua, PARAM_ROTATE_X_VA, slot);
    } else if (name == PARAM_ROTATE_Z) {
        param_stick(camera_va, lua, PARAM_ROTATE_Z_VA, slot);
    } else if (name == PARAM_DEFAULT_PITCH) {
        tuning->default_pitch = param_angle(lua);
        param_spring_set(&camera->pitch, tuning->default_pitch);
    } else if (name == PARAM_SET_HEADING) {
        param_spring_set(&camera->yaw, param_angle(lua));
    } else if (name == PARAM_DEFAULT_DISTANCE) {
        tuning->distance = (float)param_number(lua, PARAM_ARGUMENT);
    } else if (name == PARAM_TARGET_OFFSET) {
        tuning->offset.x = (float)param_number(lua, PARAM_ARGUMENT);
        tuning->offset.y = (float)param_number(lua, PARAM_ARGUMENT + 1);
        tuning->offset.z = (float)param_number(lua, PARAM_ARGUMENT + 2);
    } else if (name == PARAM_ANGLE_0x3DC) {
        GUEST(CameraTuningAngles, tuning_va)->angle_0x3DC = param_angle(lua);
    } else if (name == PARAM_ANGLE_0x3E4) {
        GUEST(CameraTuningAngles, tuning_va)->angle_0x3E4 = param_angle(lua);
    } else if (name == PARAM_SWITCH) {
        param_switch(lua);
    }
}

/* thiscall (the Lua state, name), ret 8; up to three saved registers; no result. An argument that is no number is a
 * script error, which has no bound: camera_follow_writes_decline. */
void camera_follow_glue_set_param(void)
{
    const uint32_t entry = g_esp, lua = guest_arg(0), name = guest_arg(1);
    g_esp = entry - 12u;
    camera_set_param(g_ecx, lua, name, GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    guest_return(8);
}


/* 0x0007B610: construct what the cameras on foot and of the ship (0x0004CC80, 0x00090290) are built on: at
 * rest, with the scene's two directed nodes to be kept turned as they are now. */
#define CAMERA_OWN_NODE_CONSTRUCT_VA    0x0004BFC0u  /* thiscall (): a camera on a node of its own; not readable yet */
#define SUBJECT_CAMERA_VTABLE       0x0022C6A8u
#define FOLLOW_IDENTITY_ROTATION_VA 0x002509CCu  /* a quaternion */
typedef struct { uint8_t unknown_0x00[0x40]; float rotation[4]; } TurnedNode;            /* +0x40 */
_Static_assert(offsetof(TurnedNode, rotation) == 0x40, "TurnedNode layout");

static void turned_node_rotation(float rotation[4], int which)
{
    const uint32_t scene = GUEST(const SharedCamera, shared_camera_va())->scene;
    memcpy(rotation, GUEST(const TurnedNode, GUEST(const FollowScene, scene)->turned[which])->rotation, 4 * sizeof rotation[0]);
}

static uint32_t subject_camera_construct(uint32_t camera_va, uint32_t subject)
{
    FollowCamera *camera = GUEST(FollowCamera, camera_va);
    guest_thiscall(CAMERA_OWN_NODE_CONSTRUCT_VA, camera_va, 0, NULL);
    camera->vtable = SUBJECT_CAMERA_VTABLE;
    camera->subject = subject;
    camera->eye_velocity = *GUEST(const ViewVec3, ZERO_VEC3_VA);
    camera->last_eye = *GUEST(const ViewVec3, ZERO_VEC3_VA);
    for (int i = 0; i < 2; i++)
        memcpy(camera->scene_rotation[i], GUEST(const float, FOLLOW_IDENTITY_ROTATION_VA), sizeof camera->scene_rotation[i]);
    camera->switched_off = 0;
    turned_node_rotation(camera->scene_rotation[0], 1);
    turned_node_rotation(camera->scene_rotation[1], 0);
    return camera_va;
}

/* thiscall (what it follows), ret 4, one saved register; the camera. The base makes a node and goes on the
 * manager's list: camera_follow_writes_decline. */
void camera_follow_glue_subject_camera_construct(void)
{
    const uint32_t entry = g_esp, subject = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = subject_camera_construct(g_ecx, subject);
    g_esp = entry;
    guest_return(4);
}

/* 0x0007D0B0: construct the camera of the object 0x00083720 makes (0x278 bytes, vtable 0x0022C738): a machine of
 * fourteen states, a curve all its tweens go by, ten tweens and six springs. */
#define MACHINE_CAMERA_VTABLE      0x0022C738u
#define MACHINE_CAMERA_STATES_VA   0x002493E0u   /* CameraState[14] */
#define CURVE_SET_VA               0x000D7F40u   /* thiscall on a cubic: (four values, how long) */
enum { MACHINE_CAMERA_STATES = 14, MACHINE_CAMERA_TWEENS = 8, MACHINE_CAMERA_SPRINGS = 6 };
typedef struct {
    uint32_t           vtable;
    uint8_t            unknown_0x004[0x38];
    CameraStateMachine states;       /* +0x03C */
    uint32_t           subject;      /* +0x054 */
    uint32_t           curve[6];     /* +0x058 */
    uint8_t            unknown_0x070[0x38];
    uint32_t           unknown_0x0A8;
    CameraTween        tweens[MACHINE_CAMERA_TWEENS];    /* +0x0AC */
    uint8_t            unknown_0x16C[0x20];
    CameraTween        ninth;        /* +0x18C */
    uint8_t            unknown_0x1A4[0x20];
    CameraTween        tenth;        /* +0x1C4 */
    CameraSpring       springs[MACHINE_CAMERA_SPRINGS];  /* +0x1DC */
    ViewVec3           unknown_0x26C;
} MachineCamera;
_Static_assert(offsetof(MachineCamera, subject) == 0x054, "MachineCamera layout");
_Static_assert(offsetof(MachineCamera, tweens) == 0x0AC, "MachineCamera layout");
_Static_assert(offsetof(MachineCamera, ninth) == 0x18C, "MachineCamera layout");
_Static_assert(offsetof(MachineCamera, tenth) == 0x1C4, "MachineCamera layout");
_Static_assert(offsetof(MachineCamera, springs) == 0x1DC, "MachineCamera layout");
_Static_assert(sizeof(MachineCamera) == 0x278, "MachineCamera size");

static void machine_camera_states_begin(MachineCamera *camera, uint32_t states_va)
{
    static const uint32_t k_initial = CAMERA_STATE_INITIAL;
    CameraStateMachine *states = &camera->states;
    states->states = MACHINE_CAMERA_STATES_VA;
    states->count = MACHINE_CAMERA_STATES;
    states->previous = 0;
    states->current = 0;
    states->requested = MACHINE_CAMERA_STATES_VA;
    states->hold_exit = 0;
    guest_thiscall(PAIR_ARRAY_FIND_VA, states_va, 1, &k_initial);
    states->current = states->requested;
    states->hold_exit = 1;
}

/* a tween at 0 that then goes to 1 */
static void machine_camera_tween_to_one(CameraTween *tween, uint32_t tween_va, uint32_t curve_va)
{
    static const float k_one = 1.0f;
    uint32_t arguments[2] = { 0, 1 };
    memcpy(&arguments[0], &k_one, sizeof k_one);
    *tween = (CameraTween){ curve_va, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };
    guest_thiscall(TWEEN_SET_VA, tween_va, 2, arguments);
}

static uint32_t machine_camera_construct(uint32_t camera_va, uint32_t subject)
{
    static const float k_curve[5] = { 0.0f, 0.25f, 0.75f, 1.0f, 1.0f };       /* four values, and how long */
    MachineCamera *camera = GUEST(MachineCamera, camera_va);
    const uint32_t curve_va = camera_va + (uint32_t)offsetof(MachineCamera, curve);
    uint32_t curve[5];
    guest_thiscall(CAMERA_OWN_NODE_CONSTRUCT_VA, camera_va, 0, NULL);
    camera->vtable = MACHINE_CAMERA_VTABLE;
    machine_camera_states_begin(camera, camera_va + (uint32_t)offsetof(MachineCamera, states));
    camera->unknown_0x0A8 = 0;
    camera->subject = subject;
    for (int i = 0; i < MACHINE_CAMERA_TWEENS; i++)
        camera->tweens[i] = (CameraTween){ curve_va, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };
    machine_camera_tween_to_one(&camera->ninth, camera_va + (uint32_t)offsetof(MachineCamera, ninth), curve_va);
    machine_camera_tween_to_one(&camera->tenth, camera_va + (uint32_t)offsetof(MachineCamera, tenth), curve_va);
    for (int i = 0; i < MACHINE_CAMERA_SPRINGS; i++)
        camera->springs[i] = (CameraSpring){ 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f };
    camera->unknown_0x26C = *GUEST(const ViewVec3, ZERO_VEC3_VA);
    memcpy(curve, k_curve, sizeof curve);
    guest_thiscall(CURVE_SET_VA, curve_va, 5, curve);
    return camera_va;
}

/* thiscall (what it follows), ret 4, four saved registers; the camera. As for the one above:
 * camera_follow_writes_decline. */
void camera_follow_glue_machine_camera_construct(void)
{
    const uint32_t entry = g_esp, subject = guest_arg(0);
    g_esp = entry - 16u;
    g_eax = machine_camera_construct(g_ecx, subject);
    g_esp = entry;
    guest_return(4);
}
