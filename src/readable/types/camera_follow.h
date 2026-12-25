/*
 * The third-person camera that follows Crypto on foot: vtable 0x002298B0, 0x264 bytes (what
 * 0x0007F949 allocates), made by 0x0004CC80 and kept at the player's +0x134; and its control
 * block, 0x4C bytes (allocated at 0x0004CE75), kept at the camera's +0x260.
 *
 * Angles are radians. Yaw t looks along (cos t, sin t) on the map, z is up; pitch is positive
 * looking up at the target. What a field is for was read from the routines of camera_follow.c
 * and the constructor; unknown_0xNN is a field whose use is not known.
 */
#ifndef DAH_READABLE_TYPES_CAMERA_FOLLOW_H
#define DAH_READABLE_TYPES_CAMERA_FOLLOW_H

#include "camera.h"

/* ---- the parts it is built from ---- */

/* A value a spring pulls to a target: 0x5BEB0 steps it, 0x5BF00 when it is an angle. */
typedef struct {
    float value;                     /* +0x00 */
    float target;                    /* +0x04 */
    float velocity;                  /* +0x08 */
    float acceleration;              /* +0x0C  left by the last step */
    float stiffness;                 /* +0x10 */
    float damping;                   /* +0x14 */
} CameraSpring;
_Static_assert(offsetof(CameraSpring, stiffness) == 0x10, "CameraSpring layout");
_Static_assert(sizeof(CameraSpring) == 0x18, "CameraSpring layout");

/* A value eased from one setting to the next: 0x5BDE0 sets `to`, 0x5BE40 steps it. */
typedef struct {
    uint32_t ease;                   /* +0x00  the curve */
    float from;                      /* +0x04 */
    float value;                     /* +0x08  the value in use */
    float to;                        /* +0x0C */
    float progress;                  /* +0x10  0 to 1 */
    float rate;                      /* +0x14  progress per unit of step */
} CameraTween;
_Static_assert(offsetof(CameraTween, value) == 0x08, "CameraTween layout");
_Static_assert(sizeof(CameraTween) == 0x18, "CameraTween layout");

typedef struct { float stiffness, damping; } CameraGains;

/* ---- the state machine (0x4C920) ---- */

/* The states, table 0x002473F0. Initial and Follow are the CRCs of those words; the rest are
 * named here for what they do. */
#define CAMERA_STATE_INITIAL  0xF0689A91u    /* 0x4DCF0: put everything in place, then Follow */
#define CAMERA_STATE_FOLLOW   0x40FA971Au    /* 0x4EAB0: the stick turns it */
#define CAMERA_STATE_SUNK     0x3CF925FCu    /* 0x4D340: the player is under a surface (water, it
                                              * seems: 0x51BE0); looks steeply down on it */
#define CAMERA_STATE_FOCUS    0x0BBF9B51u    /* 0x4D650: past the player at the focus point */
#define CAMERA_STATE_FOCUS_2  0xD752CEF6u    /* 0x4D810: the same; 0x4CBE0 refuses to enter it */
#define CAMERA_STATE_WATCH    0x48C1B938u    /* 0x4E090: the eye stays, the look-at point moves */
#define CAMERA_STATE_RETURN   0xE3A1E4A7u    /* 0x4D9B0: back behind the player, then Follow */

#define CAMERA_MESSAGE_ENTER  0x9E7EDF34u
#define CAMERA_MESSAGE_EXIT   0x37EC8C25u
#define CAMERA_MESSAGE_STEP   0xBDF7C019u    /* the argument is the step in seconds, a float */

typedef struct {
    uint32_t name;                   /* +0x00  CRC */
    uint32_t handler;                /* +0x04  method of the owner: (message, argument) */
} CameraState;
_Static_assert(sizeof(CameraState) == 8, "CameraState layout");

typedef struct {
    uint32_t states;                 /* +0x00  CameraState[] */
    uint32_t count;                  /* +0x04 */
    uint32_t previous;               /* +0x08  CameraState * */
    uint32_t current;                /* +0x0C  CameraState * */
    uint32_t requested;              /* +0x10  CameraState *, 0 for none */
    uint8_t  hold_exit;              /* +0x14  the next change sends no exit: the current state was
                                      *        put there by the constructor, never entered */
    uint8_t  unknown_0x15[3];
} CameraStateMachine;
_Static_assert(offsetof(CameraStateMachine, hold_exit) == 0x14, "CameraStateMachine layout");
_Static_assert(sizeof(CameraStateMachine) == 0x18, "CameraStateMachine layout");

/* ---- the control block ---- */

typedef struct {
    uint32_t camera;                 /* +0x00  FollowCamera * */
    float    yaw;                    /* +0x04  worked on here, copied from and to the camera */
    float    pitch;                  /* +0x08 */
    float    yaw_axis;               /* +0x0C  the stick (RotateZ, 0x4C450); 0x4E960 zeroes it each step */
    float    pitch_axis;             /* +0x10  RotateX, 0x4C3F0; the same */
    float    yaw_held;               /* +0x14  seconds the stick has been held far out: the ramp */
    float    pitch_held;             /* +0x18 */
    float    last_yaw_axis;          /* +0x1C  after squaring the stick's circle */
    float    last_pitch_axis;        /* +0x20 */
    uint32_t target_id;              /* +0x24  the lock-on target the next two belong to, 0 for none */
    float    yaw_off_target;         /* +0x28  yaw less the direction to the target, last step */
    float    pitch_off_target;       /* +0x2C */
    ViewVec3 aim_offset;             /* +0x30  taken off the target's position: (0, 0, 0.5) */
    float    aim_pitch;              /* +0x3C  atan 0.147, added to the pitch off the target */
    float    target_time;            /* +0x40  seconds on this target */
    float    yaw_carry;              /* +0x44  speeds taken over from the springs on entry; */
    float    pitch_carry;            /* +0x48  they die out */
} CameraControl;
_Static_assert(offsetof(CameraControl, yaw_axis) == 0x0C, "CameraControl layout");
_Static_assert(offsetof(CameraControl, yaw_held) == 0x14, "CameraControl layout");
_Static_assert(offsetof(CameraControl, last_yaw_axis) == 0x1C, "CameraControl layout");
_Static_assert(offsetof(CameraControl, target_id) == 0x24, "CameraControl layout");
_Static_assert(offsetof(CameraControl, yaw_off_target) == 0x28, "CameraControl layout");
_Static_assert(offsetof(CameraControl, aim_offset) == 0x30, "CameraControl layout");
_Static_assert(offsetof(CameraControl, aim_pitch) == 0x3C, "CameraControl layout");
_Static_assert(offsetof(CameraControl, target_time) == 0x40, "CameraControl layout");
_Static_assert(offsetof(CameraControl, yaw_carry) == 0x44, "CameraControl layout");
_Static_assert(sizeof(CameraControl) == 0x4C, "CameraControl layout");

/* ---- the camera ---- */

enum { AXIS_X, AXIS_Y, AXIS_Z, AXES };

typedef struct {
    uint32_t vtable;                 /* +0x000  FollowCameraClass * */
    uint8_t  unknown_0x004[0x0C];
    uint32_t node;                   /* +0x010  CameraNode *: its position is the eye, its lens
                                      *         holds the look-at point */
    uint32_t unknown_0x014;
    ViewVec3 start_eye;              /* +0x018  where 0x7B7C0 puts the eye back to */
    ViewVec3 start_look_at;          /* +0x024 */
    uint8_t  unknown_0x030[0x0C];
    uint32_t subject;                /* +0x03C  CameraPlayer *: the same object as `player` */
    ViewVec3 eye_velocity;           /* +0x040  kept by 0x7B880 */
    ViewVec3 last_eye;               /* +0x04C */
    float    unknown_0x058;          /* +0x058  two distances from the tuning, set in the scene */
    float    unknown_0x05C;          /* +0x05C */
    float    scene_rotation[2][4];   /* +0x060  quaternions, for the scene's two directed nodes */
    uint8_t  switched_off;           /* +0x080  toggled by 0x83A50: the eye goes in to the target */
    uint8_t  unknown_0x081[3];
    CameraStateMachine states;       /* +0x084 */
    uint32_t player;                 /* +0x09C  CameraPlayer * */
    uint32_t watched_id;             /* +0x0A0  what WATCH looks at, NO_OBJECT for the player */
    CameraSpring pitch;              /* +0x0A4 */
    CameraSpring yaw;                /* +0x0BC */
    ViewVec3 offset;                 /* +0x0D4  from the player's position to the target, in use */
    ViewVec3 wanted_offset;          /* +0x0E0  the same with nothing in the way */
    CameraTween offset_ease[AXES];   /* +0x0EC, +0x104, +0x11C */
    CameraSpring target[AXES];       /* +0x134, +0x14C, +0x164: the point looked at */
    CameraTween focus_drop;          /* +0x17C  taken off the focus point's height */
    CameraTween distance;            /* +0x194  from the target back to the eye */
    uint32_t unknown_0x1AC;          /* +0x1AC  cleared with the next */
    float    focus_held_since;       /* +0x1B0  game time; while set, FOCUS_2 does not turn */
    float    turn_wait;              /* +0x1B4  seconds before SUNK may swing round */
    float    turn_wait_extra;        /* +0x1B8  what is added when turn_wait is set */
    float    stick_wait;             /* +0x1BC  0.25 on entering FOLLOW or SUNK; SUNK waits for it */
    float    unknown_0x1C0;          /* +0x1C0  an angle's ease, by its shape: set to 0 and 1, */
    float    unknown_0x1C4;          /*         no reader in these routines */
    float    unknown_0x1C8;
    CameraTween default_pitch;       /* +0x1CC */
    float    reach_scale;            /* +0x1E4  multiplies `reach` each step; 1 */
    float    reach;                  /* +0x1E8  how much of the distance is free, 0.01 to 1 */
    uint8_t  near_distance;          /* +0x1EC  use the tuning's other distance */
    uint8_t  unknown_0x1ED;
    uint8_t  pitch_pulls;            /* +0x1EE  the spring pulls (else it only coasts) */
    uint8_t  yaw_pulls;              /* +0x1EF */
    uint8_t  volume[0x70];           /* +0x1F0  the collision volume, vtable 0x0022C7A0 */
    uint32_t control;                /* +0x260  CameraControl *, 0 when it could not be made */
} FollowCamera;
_Static_assert(offsetof(FollowCamera, node) == 0x010, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, start_eye) == 0x018, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, start_look_at) == 0x024, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, subject) == 0x03C, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, eye_velocity) == 0x040, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, last_eye) == 0x04C, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, unknown_0x05C) == 0x05C, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, scene_rotation) == 0x060, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, switched_off) == 0x080, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, states) == 0x084, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, player) == 0x09C, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, watched_id) == 0x0A0, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, pitch) == 0x0A4, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, yaw) == 0x0BC, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, offset) == 0x0D4, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, wanted_offset) == 0x0E0, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, offset_ease) == 0x0EC, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, target) == 0x134, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, focus_drop) == 0x17C, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, distance) == 0x194, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, unknown_0x1AC) == 0x1AC, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, turn_wait) == 0x1B4, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, stick_wait) == 0x1BC, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, unknown_0x1C0) == 0x1C0, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, default_pitch) == 0x1CC, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, reach_scale) == 0x1E4, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, reach) == 0x1E8, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, near_distance) == 0x1EC, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, yaw_pulls) == 0x1EF, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, volume) == 0x1F0, "FollowCamera layout");
_Static_assert(offsetof(FollowCamera, control) == 0x260, "FollowCamera layout");
_Static_assert(sizeof(FollowCamera) == 0x264, "FollowCamera layout");

typedef struct {
    uint8_t  unknown_0x00[0x68];
    uint32_t extra_pitch;            /* +0x68  () -> float: 0x4C280 */
} FollowCameraClass;
_Static_assert(offsetof(FollowCameraClass, extra_pitch) == 0x68, "FollowCameraClass layout");

/* The camera's part of the player's tuning record (the player's +0x1C). Default pitch,
 * distance and offset are what camera.SetParam changes (0x4CA10). */
typedef struct {
    uint8_t  unknown_0x000[0x290];
    float    near_distance;          /* +0x290 */
    float    steady_pitch;           /* +0x294  with steady_offset: see camera_settings_read */
    uint8_t  unknown_0x298[0x3BC - 0x298];
    ViewVec3 offset;                 /* +0x3BC  TargetOffset */
    ViewVec3 steady_offset;          /* +0x3C8 */
    float    default_pitch;          /* +0x3D4  DefaultPitch */
    float    distance;               /* +0x3D8  DefaultCamDist */
    uint8_t  unknown_0x3DC[0x3F0 - 0x3DC];
    float    focus_turn_wait;        /* +0x3F0 */
    float    focus_hold_time;        /* +0x3F4 */
    float    turn_near;              /* +0x3F8  SUNK does not swing round for less than this */
    float    turn_opposite;          /* +0x3FC  nor within this of looking at his front */
    CameraGains follow_pitch;        /* +0x400 */
    CameraGains follow_yaw;          /* +0x408 */
    CameraGains unknown_0x410;
    CameraGains sunk_yaw_waiting;    /* +0x418 */
    CameraGains sunk_pitch;          /* +0x420 */
    CameraGains focus_yaw;           /* +0x428 */
    CameraGains focus_2_pitch;       /* +0x430 */
    CameraGains focus_2_yaw;         /* +0x438 */
    CameraGains watch_pitch;         /* +0x440 */
    CameraGains watch_yaw;           /* +0x448 */
    CameraGains return_pitch;        /* +0x450 */
    CameraGains return_yaw;          /* +0x458 */
    float    near_z;                 /* +0x460 */
    float    far_z;                  /* +0x464 */
    float    field_of_view;          /* +0x468  on a 4:3 screen */
    float    field_of_view_wide;     /* +0x46C */
    float    unknown_0x470;          /* +0x470  goes to the lens's +0x38 */
    float    size_scale;             /* +0x474 */
    float    size_bias;              /* +0x478 */
} CameraTuning;
_Static_assert(offsetof(CameraTuning, near_distance) == 0x290, "CameraTuning layout");
_Static_assert(offsetof(CameraTuning, offset) == 0x3BC, "CameraTuning layout");
_Static_assert(offsetof(CameraTuning, steady_offset) == 0x3C8, "CameraTuning layout");
_Static_assert(offsetof(CameraTuning, default_pitch) == 0x3D4, "CameraTuning layout");
_Static_assert(offsetof(CameraTuning, focus_turn_wait) == 0x3F0, "CameraTuning layout");
_Static_assert(offsetof(CameraTuning, turn_opposite) == 0x3FC, "CameraTuning layout");
_Static_assert(offsetof(CameraTuning, follow_pitch) == 0x400, "CameraTuning layout");
_Static_assert(offsetof(CameraTuning, sunk_yaw_waiting) == 0x418, "CameraTuning layout");
_Static_assert(offsetof(CameraTuning, sunk_pitch) == 0x420, "CameraTuning layout");
_Static_assert(offsetof(CameraTuning, focus_2_pitch) == 0x430, "CameraTuning layout");
_Static_assert(offsetof(CameraTuning, watch_pitch) == 0x440, "CameraTuning layout");
_Static_assert(offsetof(CameraTuning, return_pitch) == 0x450, "CameraTuning layout");
_Static_assert(offsetof(CameraTuning, near_z) == 0x460, "CameraTuning layout");
_Static_assert(offsetof(CameraTuning, size_bias) == 0x478, "CameraTuning layout");

#endif
