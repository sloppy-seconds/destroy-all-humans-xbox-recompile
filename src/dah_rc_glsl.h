#ifndef DAH_RC_GLSL_H
#define DAH_RC_GLSL_H
/* The NV2A register combiner as a GLSL fragment shader (src/dah_rc_glsl.c). */
#include <stddef.h>
#include <stdint.h>
#include "nv2a_combiner.h"

typedef struct {
    int es;                         /* GLSL ES 3.00 (WebGL2), else Vulkan GLSL 4.50 */
    int v0_white;                   /* diagnostic: v0 read as white */
    int v1_alias;                   /* diagnostic: v1 read as v0 */
    int atest;                      /* alpha test in force */
    uint32_t atest_func, atest_ref; /* GL compare enum, 0..255 */
} DahRcGlsl;

/* Writes the shader into out[cap]; returns 0 if it did not fit. Inputs vCol,
 * vUV, vSpec, vFog, vT0..vT3 (and in ES, vClip: discard where either is < 0);
 * samplers s0..s<ntex-1>; output oCol. */
int dah_rc_glsl(const Nv2aCombiner *rc, int ntex, const DahRcGlsl *o, char *out, size_t cap);

#endif
