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
    int a2c;                        /* alpha to coverage (MSAA): a GREATER/GEQUAL test
                                       becomes coverage, alpha sharpened around the
                                       reference, instead of a hard discard */
    int uniforms;                   /* Vulkan GLSL: the constants and the alpha reference
                                       come from a uniform block, as in ES, not literals */
} DahRcGlsl;

/* Writes the shader into out[cap]; returns 0 if it did not fit. Inputs vCol,
 * vUV, vSpec, vFog, vT0..vT3 (and in ES, vClip: discard where either is < 0);
 * samplers s0..s<ntex-1>; output oCol. */
int dah_rc_glsl(const Nv2aCombiner *rc, int ntex, const DahRcGlsl *o, char *out, size_t cap);

/* ES, or `uniforms` (there a block at set 3, binding 0, u_rc then u_aref): the
 * combiner's constant colours are uniforms, `uniform vec4 u_rc[18]`
 * (factor0[0..7], factor1[0..7], final c0, c1, as r g b a in 0..1), and the alpha
 * reference `uniform float u_aref` (0..255). dah_rc_glsl_consts fills the array;
 * dah_rc_glsl_key copies the combiner with the constants zeroed, the part that
 * decides the shader. */
void dah_rc_glsl_consts(const Nv2aCombiner *rc, float out[18][4]);
void dah_rc_glsl_key(const Nv2aCombiner *rc, Nv2aCombiner *key);

#endif
