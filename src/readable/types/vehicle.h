/*
 * What a vehicle shows and sounds like: its class's record at +0x3C4 of the vehicle (0x0003AD20 makes the
 * small one, vtable 0x00228AEC, 0xB0 bytes; 0x0003BE20 the one with wheels, 0x00228B58, 0x238 bytes).
 * Partial layouts: unknown_0xNN is padding; every named field has an offsetof assert.
 */
#ifndef DAH_READABLE_TYPES_VEHICLE_H
#define DAH_READABLE_TYPES_VEHICLE_H

#include "../readable.h"

/* A sound's slot, and what plays in it (sounds.c: CueSlot, PlayingSound). */
typedef struct { uint32_t unknown_0x00, playing; } VoiceSlot;                /* +0x04  Voice *, or 0 */
typedef struct { uint32_t x, y, z; } VoiceVector;                            /* floats, copied as bits */
typedef struct {
    uint32_t    unknown_0x00;
    VoiceVector position;        /* +0x04 */
    VoiceVector velocity;        /* +0x10 */
    float       pitch;           /* +0x1C */
    float       volume;          /* +0x20 */
    uint8_t     unknown_0x24[0x20];
    uint16_t    mode, flags;     /* +0x44, +0x46 */
} Voice;
_Static_assert(offsetof(Voice, velocity) == 0x10, "Voice layout");
_Static_assert(offsetof(Voice, pitch) == 0x1C, "Voice layout");
_Static_assert(offsetof(Voice, flags) == 0x46, "Voice layout");

/* An effect at a node, or at a place on the model (0x0003AB90 and 0x0003B790 start them). */
typedef struct {
    uint32_t place;              /* +0x00  a name's hash */
    uint32_t effect;             /* +0x04  a handle */
    uint32_t node;               /* +0x08 */
    uint32_t unknown_0x0C;
    uint32_t shown;              /* +0x10  the hash of the effect it has now, or 0 */
} VehicleEffect;
_Static_assert(sizeof(VehicleEffect) == 0x14, "VehicleEffect size");

enum { VEHICLE_ENGINE_SOUNDS = 2, VEHICLE_WHEELS = 6, VEHICLE_STEERED_WHEELS = 2 };

typedef struct {
    uint32_t      vtable;
    uint32_t      vehicle;       /* +0x004  Vehicle * */
    uint8_t       lights_on;     /* +0x008  picks which event tells of the brakes */
    uint8_t       is_braking;    /* +0x009 */
    uint8_t       unknown_0x00A[2];
    int32_t       braking_steps; /* +0x00C  how long it has slowed down, 0 to 6 */
    uint32_t      unknown_0x010;
    VehicleEffect exhaust[2];    /* +0x014  (a guess: what they show is not known) */
    uint8_t       unknown_0x03C[0x40];
    VoiceSlot     engine[VEHICLE_ENGINE_SOUNDS];     /* +0x07C  standing, moving */
    uint8_t       has_engine[VEHICLE_ENGINE_SOUNDS]; /* +0x08C  the type has that sound */
    uint8_t       unknown_0x08E[2];
    float         engine_volume[VEHICLE_ENGINE_SOUNDS];   /* +0x090 */
    VoiceSlot     horn;          /* +0x098 */
    float         horn_wait;     /* +0x0A0  seconds until it sounds again */
    VoiceSlot     tires;         /* +0x0A4 */
    uint32_t      tires_sound;   /* +0x0AC  the name's hash of what plays there, or 0 */
    /* only with wheels */
    uint32_t      wheel_node[VEHICLE_WHEELS];        /* +0x0B0  or 0 */
    uint32_t      wheel_rest[VEHICLE_WHEELS][4];     /* +0x0C8  each wheel's own rotation */
    float         wheel_angle;   /* +0x128  how far they have rolled, radians */
} VehicleShow;
_Static_assert(offsetof(VehicleShow, exhaust) == 0x14, "VehicleShow layout");
_Static_assert(offsetof(VehicleShow, engine) == 0x7C, "VehicleShow layout");
_Static_assert(offsetof(VehicleShow, engine_volume) == 0x90, "VehicleShow layout");
_Static_assert(offsetof(VehicleShow, tires_sound) == 0xAC, "VehicleShow layout");
_Static_assert(offsetof(VehicleShow, wheel_rest) == 0xC8, "VehicleShow layout");
_Static_assert(offsetof(VehicleShow, wheel_angle) == 0x128, "VehicleShow layout");

/* The vehicle, as far as this reads it, and how it moves (from its class's +0xF8). */
typedef struct {
    uint32_t vtable;             /* +0x000  VehicleVtable * */
    uint8_t  unknown_0x004[0x18];
    uint32_t type;               /* +0x01C  VehicleType * */
    uint8_t  unknown_0x020[8];
    uint32_t instance;           /* +0x028  VehicleInstance * */
    uint8_t  unknown_0x02C[0x90];
    uint32_t health;             /* +0x0BC  a part with its own vtable: VehicleHealthVtable */
    uint8_t  unknown_0x0C0[0x6C];
    uint32_t flags;              /* +0x12C */
    uint8_t  unknown_0x130[0x68];
    uint32_t riders;             /* +0x198  a counted list's head: how many */
    uint8_t  unknown_0x19C[0x34C];
    uint32_t unknown_0x4E8;      /* +0x4E8  an id, -1 for none */
} Vehicle;
_Static_assert(offsetof(Vehicle, instance) == 0x28, "Vehicle layout");
_Static_assert(offsetof(Vehicle, health) == 0xBC, "Vehicle layout");
_Static_assert(offsetof(Vehicle, flags) == 0x12C, "Vehicle layout");
_Static_assert(offsetof(Vehicle, riders) == 0x198, "Vehicle layout");
_Static_assert(offsetof(Vehicle, unknown_0x4E8) == 0x4E8, "Vehicle layout");
typedef struct {
    uint8_t  unknown_0x000[0x6C];
    uint32_t event;              /* +0x06C  (name, 0, 0, 0, 1, 0) */
    uint8_t  unknown_0x070[0x88];
    uint32_t motion;             /* +0x0F8  () -> VehicleMotion * */
    uint8_t  unknown_0x0FC[0x24];
    uint32_t may_sound_horn;     /* +0x120  () -> bool (a guess) */
} VehicleVtable;
_Static_assert(offsetof(VehicleVtable, event) == 0x6C, "VehicleVtable layout");
_Static_assert(offsetof(VehicleVtable, motion) == 0xF8, "VehicleVtable layout");
_Static_assert(offsetof(VehicleVtable, may_sound_horn) == 0x120, "VehicleVtable layout");
typedef struct {
    uint8_t     unknown_0x00[0x10];
    uint32_t    unknown_0x10;
    uint8_t     unknown_0x14[0x1C];
    float       speed;           /* +0x30  forward, metres a second */
    float       acceleration;    /* +0x34 */
    VoiceVector velocity;        /* +0x38 */
    uint8_t     unknown_0x44[0x4C];
    float       steering;        /* +0x90  radians */
} VehicleMotion;
_Static_assert(offsetof(VehicleMotion, speed) == 0x30, "VehicleMotion layout");
_Static_assert(offsetof(VehicleMotion, velocity) == 0x38, "VehicleMotion layout");
_Static_assert(offsetof(VehicleMotion, steering) == 0x90, "VehicleMotion layout");
typedef struct { uint8_t unknown_0x00[0x1AC]; float top_speed; } VehicleType;      /* +0x1AC */
typedef struct { uint32_t model; uint8_t unknown_0x04[0x28]; VoiceVector position; } VehicleInstance;   /* +0x2C */
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t flags; } VehicleModel;      /* +0x2C */
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t is_gone; } VehicleHealthVtable;    /* +0x48  () -> bool */
_Static_assert(offsetof(VehicleInstance, position) == 0x2C, "VehicleInstance layout");
enum { VEHICLE_FLAG_40 = 0x40, VEHICLE_MODEL_IS_SHOWN = 0x40 };

/* the vehicle's motion; asked of its class each time, as the original does */
static inline const VehicleMotion *vehicle_motion(uint32_t vehicle)
{
    const uint32_t vtable = GUEST(const Vehicle, vehicle)->vtable;
    return GUEST(const VehicleMotion, guest_thiscall(GUEST(const VehicleVtable, vtable)->motion, vehicle, 0, NULL));
}

#endif
