/* Animator clip composition (animation.c): the key lists a playing clip
 * samples, and the scratch list the frame's keys are collected into. */
#ifndef DAH_TYPES_ANIMATION_H
#define DAH_TYPES_ANIMATION_H

#include <stdint.h>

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

/* The scratch list the collector appends to: 512 entries of 0x2C at the sink
 * object's base, the append counter at +0x2C00 (reset every frame). */
#define CLIP_COLLECT_ENTRY_SIZE 0x2Cu
#define CLIP_COLLECT_CAPACITY   512u

int32_t animation_clip_key_range(uint32_t kl_va, float t_from, float t_to,
                                 float t_duration, uint32_t scratch,
                                 uint32_t counter_va);

#endif
