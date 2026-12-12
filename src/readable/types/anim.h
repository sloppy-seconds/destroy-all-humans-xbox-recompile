/* Keyframe tracks: keys at 1/60 s ticks (anim.c, and vec3 tracks in vecmath.c). */
#ifndef DAH_TYPES_ANIM_H
#define DAH_TYPES_ANIM_H

#include <stdint.h>

typedef struct {
    uint32_t keys_va;            /* +0x00 */
    int32_t  count;              /* +0x04 */
} KeyTrack;

#define SECONDS_PER_TICK_VA 0x00232960u      /* 1/60 */

static inline float tick_time(int16_t tick) { return (float)tick * *GUEST(const float, SECONDS_PER_TICK_VA); }

#endif
