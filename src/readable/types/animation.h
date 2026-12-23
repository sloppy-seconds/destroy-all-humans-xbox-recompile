/* Animator clip composition (animation.c): the key lists a playing clip
 * samples, and the scratch list the frame's keys are collected into. */
#ifndef DAH_TYPES_ANIMATION_H
#define DAH_TYPES_ANIMATION_H

#include <stddef.h>
#include <stdint.h>

#include "anim.h"

/* A track's key list, found at track + 0x1C. */
typedef struct {
    uint32_t keys_va;            /* +0x00 the keys */
    int32_t  count;              /* +0x04 */
} ClipKeyList;

/* One key: a tick on the 1/60 s grid, and the expanded keys stored under it. */
typedef struct {
    int16_t  tick;               /* +0x00 time in 1/60 s */
    uint16_t pad;
    uint32_t payload_va;         /* +0x04 payload_count keys of 20 bytes */
    int32_t  payload_count;      /* +0x08 */
} ClipKey;

/* One 0x24-byte track descriptor in a clip. */
typedef struct {
    uint32_t bone_key;           /* +0x00 the bone it moves */
    KeyTrack vec3;
    KeyTrack quat;
    KeyTrack curve;
    ClipKeyList collect;
} TrackEntry;
_Static_assert(sizeof(TrackEntry) == 0x24, "TrackEntry size");

/* The four int16 key cursors belonging to one descriptor. */
typedef struct {
    int16_t vec3;
    int16_t quat;
    int16_t curve;
    int16_t collect;
} TrackCursors;
_Static_assert(sizeof(TrackCursors) == 8, "TrackCursors size");

/* CF470's entry stack: return address followed by its seven arguments. */
typedef struct {
    uint32_t return_address;
    uint32_t t_slot;
    uint32_t t;
    uint32_t duration;
    uint32_t keyidx;
    uint32_t out;
    uint32_t sink;
    uint32_t counter;
} TrackEntryCall;
_Static_assert(sizeof(TrackEntryCall) == 0x20, "TrackEntryCall size");

/* The record filled by a track entry. The curve sampler writes arg4's stack
 * slot, and the caller copies that value to the curve slot. */
typedef struct {
    float curve_value;
    uint8_t pad_04[0x1C];
    float vec3[3];
    uint8_t pad_2C[4];
    float curve;
    uint8_t pad_34[12];
    float quat[4];
} TrackEntryOutput;
_Static_assert(sizeof(TrackEntryOutput) == 0x50, "TrackEntryOutput size");

#define CLIP_COLLECT_ENTRY_SIZE 0x2Cu
#define CLIP_COLLECT_CAPACITY   256u

/* One appended collector entry. The collector writes the payload and the time;
 * the sampler that asked for the keys fills in the rest. */
typedef struct {
    uint8_t payload[20];
    float tick_seconds;          /* +0x14 the key's time, then the channel's */
    uint32_t skin;               /* +0x18 SkinTables */
    uint32_t bone;               /* +0x1C BoneRecord */
    uint32_t owner;              /* +0x20 the animator's word at +0x1C4 */
    uint16_t channel;            /* +0x24 */
    uint16_t reason;             /* +0x26 0 from the per-frame samplers */
    uint32_t clip_name;          /* +0x28 */
} ClipCollectEntry;
_Static_assert(sizeof(ClipCollectEntry) == CLIP_COLLECT_ENTRY_SIZE,
               "ClipCollectEntry size");

/* The scratch list the collector appends to, reset every frame. */
typedef struct {
    ClipCollectEntry entries[CLIP_COLLECT_CAPACITY];
    uint32_t count;              /* +0x2C00 */
} CollectSink;
_Static_assert(offsetof(CollectSink, count) == 0x2C00, "CollectSink layout");

/* A texture animation in a clip (anim.c's TextureAnim) and its nine cursors. */
typedef struct {
    uint32_t material_key;       /* +0x00 */
    uint8_t  unknown_0x04[0x4C]; /* its tracks */
} ClipTextureTrack;
_Static_assert(sizeof(ClipTextureTrack) == 0x50, "ClipTextureTrack size");
typedef struct { int16_t key[9]; } TextureCursors;
_Static_assert(sizeof(TextureCursors) == 0x12, "TextureCursors size");

/* A named curve in a clip, and the value in the skin it drives. */
typedef struct {
    uint32_t target_key;         /* +0x00 */
    KeyTrack curve;              /* +0x04 */
} ClipCurveTrack;
_Static_assert(sizeof(ClipCurveTrack) == 0x0C, "ClipCurveTrack size");
typedef struct {
    uint32_t key;                /* +0x00 */
    float    value;              /* +0x04 */
} CurveTarget;
_Static_assert(sizeof(CurveTarget) == 8, "CurveTarget size");

/* A clip: three tables of tracks. */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t tracks;              /* +0x04 TrackEntry[] */
    int32_t  track_count;         /* +0x08 */
    uint32_t texture_tracks;      /* +0x0C ClipTextureTrack[] */
    int32_t  texture_track_count; /* +0x10 */
    uint32_t curve_tracks;        /* +0x14 ClipCurveTrack[] */
    int32_t  curve_track_count;   /* +0x18 */
} AnimClip;
_Static_assert(offsetof(AnimClip, curve_track_count) == 0x18, "AnimClip layout");

/* One of an animator's four channels: the clip it plays and its cursors. */
#define CHANNEL_SAMPLE_FROM_START 0x0400u
typedef struct {
    uint32_t clip;               /* +0x00 AnimClip, 0 for none */
    uint32_t clip_name;          /* +0x04 */
    float    time;               /* +0x08 seconds into the clip */
    uint8_t  unknown_0x0C[8];
    uint16_t flags;              /* +0x14 */
    uint8_t  unknown_0x16[0x3E];
    uint32_t track_cursors;      /* +0x54 TrackCursors[] */
    uint8_t  unknown_0x58[8];
    uint32_t texture_cursors;    /* +0x60 TextureCursors[] */
    uint8_t  unknown_0x64[8];
    uint32_t curve_cursors;      /* +0x6C int16[] */
} ClipChannel;
_Static_assert(sizeof(ClipChannel) == 0x70, "ClipChannel size");
_Static_assert(offsetof(ClipChannel, track_cursors) == 0x54, "ClipChannel layout");
_Static_assert(offsetof(ClipChannel, texture_cursors) == 0x60, "ClipChannel layout");

typedef struct {
    ClipChannel channels[4];
    uint32_t skin;                 /* +0x1C0 SkinTables */
    uint32_t owner;                /* +0x1C4 copied into collected keys */
    uint32_t key_callback;         /* +0x1C8 called per collected key, 0 for none */
    uint32_t key_callback_context; /* +0x1CC */
} Animator;
_Static_assert(offsetof(Animator, skin) == 0x1C0, "Animator layout");
_Static_assert(sizeof(Animator) == 0x1D0, "Animator size of the known part");

/* A skin's bone: the pose its tracks write, inside a 0xF0-byte record. */
typedef struct {
    TrackEntryOutput pose;
    uint8_t unknown_0x50[0xA0];
} BoneRecord;
_Static_assert(sizeof(BoneRecord) == 0xF0, "BoneRecord size");

/* The tables of a skin that a clip's tracks are matched against. */
typedef struct {
    uint8_t  unknown_0x00[0x48];
    uint16_t bone_count;         /* +0x48 */
    uint16_t unknown_0x4A;
    uint32_t bones;              /* +0x4C BoneRecord[] */
    uint8_t  unknown_0x50[0x10];
    int16_t  curve_target_count; /* +0x60 */
    uint16_t unknown_0x62;
    uint32_t curve_targets;      /* +0x64 CurveTarget[] */
    uint8_t  unknown_0x68[0x1C];
    uint32_t materials;          /* +0x84 pointers */
    int32_t  material_count;     /* +0x88 */
} SkinTables;
_Static_assert(offsetof(SkinTables, bones) == 0x4C, "SkinTables layout");
_Static_assert(offsetof(SkinTables, curve_target_count) == 0x60, "SkinTables layout");
_Static_assert(offsetof(SkinTables, material_count) == 0x88, "SkinTables layout");

/* CBB30's entry stack: return address followed by its five arguments. */
typedef struct {
    uint32_t return_address;
    uint32_t channel;            /* ClipChannel; replaced by its clip */
    uint32_t index;              /* the channel's number; reused as an offset */
    uint32_t t_slot;
    uint32_t t;
    uint32_t duration;
} ChannelSampleCall;
_Static_assert(sizeof(ChannelSampleCall) == 0x18, "ChannelSampleCall size");

int32_t animation_clip_key_range(uint32_t kl_va, float t_from, float t_to,
                                 float t_duration, uint32_t scratch,
                                 uint32_t counter_va);

#endif
