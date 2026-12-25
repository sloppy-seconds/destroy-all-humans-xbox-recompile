/*
 * NV2A register combiners as GLSL, for both GPU back ends: Vulkan GLSL 4.50 for
 * the SDL3 one (src/dah_gpu_draw.c) and GLSL ES 3.00 for WebGL2
 * (src/dah_gpu_webgl.c). Moved here unchanged from dah_gpu_draw.c, where its
 * history is told; only the declarations differ between the dialects.
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dah_rc_glsl.h"

static uint32_t stage_mode_seen;
static int atest_emit(char **pp, char *end, const DahRcGlsl *o);

/* snprintf that gives up rather than writing past the end; the caller checks
 * the pointer came back NULL. */
static char *ddg_emit(char *p, char *end, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

static char *ddg_emit(char *p, char *end, const char *fmt, ...)
{
    va_list ap;
    int n;
    if (!p || p >= end)
        return NULL;
    va_start(ap, fmt);
    n = vsnprintf(p, (size_t)(end - p), fmt, ap);
    va_end(ap);
    if (n < 0 || p + n >= end)
        return NULL;
    return p + n;
}

/* A combiner constant into R[1] or R[2]. ES (WebGL2) reads it from u_rc[slot] --
 * factor0[i] is slot i, factor1[i] 8 + i, the final combiner's two 16 and 17 --
 * so a title animating a constant colour does not make a new shader each frame
 * (dah_rc_glsl_consts fills the array). Otherwise it is a literal. */
static char *ddg_rc_const(char *p, char *end, const DahRcGlsl *o, const char *lhs,
                          uint32_t c, int slot)
{
    if (o->es || o->uniforms)
        return ddg_emit(p, end, "%s = u_rc[%d];\n", lhs, slot);
    /* nv2a_rc_unpack: alpha is the top byte, then r, g, b. */
    return ddg_emit(p, end, "%s = vec4(%u, %u, %u, %u) / 255.0;\n", lhs,
                    (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF, c >> 24);
}

void dah_rc_glsl_consts(const Nv2aCombiner *rc, float out[18][4])
{
    for (int i = 0; i < 18; i++) {
        uint32_t c = i < 8 ? rc->factor0[i] : i < 16 ? rc->factor1[i - 8]
                   : i == 16 ? rc->final_c0 : rc->final_c1;
        out[i][0] = ((c >> 16) & 0xFF) / 255.0f;
        out[i][1] = ((c >> 8) & 0xFF) / 255.0f;
        out[i][2] = (c & 0xFF) / 255.0f;
        out[i][3] = (c >> 24) / 255.0f;
    }
}

void dah_rc_glsl_key(const Nv2aCombiner *rc, Nv2aCombiner *key)
{
    *key = *rc;
    memset(key->factor0, 0, sizeof key->factor0);
    memset(key->factor1, 0, sizeof key->factor1);
    key->final_c0 = key->final_c1 = 0;
}

/* Emitted-expression builders. Each writes one GLSL expression; the indices
 * match the switch in map_in() / map_out() so the two stay comparable. */
static void rc_rgb_expr(char *b, size_t cap, uint32_t byte)
{
    snprintf(b, cap, "m%u(R[%u].%s)", (byte >> 5) & 7, byte & 0xF,
             (byte & 0x10) ? "www" : "xyz");
}

static void rc_alpha_expr(char *b, size_t cap, uint32_t byte)
{
    snprintf(b, cap, "a%u(R[%u].%s)", (byte >> 5) & 7, byte & 0xF,
             (byte & 0x10) ? "a" : "b");
}

static void rc_mapout_expr(char *b, size_t cap, const char *e, uint32_t m)
{
    switch (m) {
    case 0x08: snprintf(b, cap, "((%s) - 0.5)", e); break;
    case 0x10: snprintf(b, cap, "((%s) * 2.0)", e); break;
    case 0x18: snprintf(b, cap, "(((%s) - 0.5) * 2.0)", e); break;
    case 0x20: snprintf(b, cap, "((%s) * 4.0)", e); break;
    case 0x30: snprintf(b, cap, "((%s) * 0.5)", e); break;
    default:   snprintf(b, cap, "(%s)", e); break;
    }
}

/* The final combiner's v1 + r0 sum, one component at a time. */
static void rc_sum_expr(char *b, size_t cap, uint32_t ff, const char *c)
{
    char a[64], d[64];
    snprintf(a, sizeof a, (ff & 0x40) ? "(1.0 - R[5].%s)" : "R[5].%s", c);
    snprintf(d, sizeof d, (ff & 0x20) ? "(1.0 - R[12].%s)" : "R[12].%s", c);
    if (ff & 0x80)
        snprintf(b, cap, "clamp(%s + %s, 0.0, 1.0)", a, d);
    else
        snprintf(b, cap, "(%s + %s)", a, d);
}


int dah_rc_glsl(const Nv2aCombiner *rc, int ntex, const DahRcGlsl *o, char *out, size_t cap)
{
    char *p = out, *end = out + cap;
    uint32_t n = rc->control & 0xFF, flags = rc->control >> 8, s;
    char rv[4][80], av[4][80], PAB[160], PCD[160], SUM[224], MO[288];
    int k, i;
    static const char *const comp[3] = { "x", "y", "z" };

    /* Vulkan GLSL 4.50 for the SDL3 back end, GLSL ES 3.00 for WebGL2: the same
     * program, only the declarations differ (ES has no locations on fragment
     * inputs and no descriptor sets; inputs match the vertex outputs by name). */
    if (o->es)
        p = ddg_emit(p, end,
            "#version 300 es\n"
            "precision highp float;\nprecision highp int;\n"
            "in vec4 vCol;\nin vec2 vUV;\nin vec4 vSpec;\nin vec4 vFog;\n"
            "in vec4 vT0;\nin vec4 vT1;\nin vec4 vT2;\nin vec4 vT3;\n"
            /* the vertex-program clip planes (w >= clip_w, near z), interpolated:
             * WebGL2 has no gl_ClipDistance, so the fragment is discarded instead,
             * which removes the same pixels the planes would clip */
            "in vec2 vClip;\n"
            "uniform vec4 u_rc[18];\nuniform float u_aref;\n");
    else
        p = ddg_emit(p, end,
            "#version 450\n"
            "layout(location = 0) in vec4 vCol;\n"
            "layout(location = 1) in vec2 vUV;\n"
            "layout(location = 2) in vec4 vSpec;\n"
            "layout(location = 3) in vec4 vFog;\n"
            "layout(location = 4) in vec4 vT0;\n"
            "layout(location = 5) in vec4 vT1;\n"
            "layout(location = 6) in vec4 vT2;\n"
            "layout(location = 7) in vec4 vT3;\n%s",
            o->uniforms ? "layout(set = 3, binding = 0, std140) uniform Rc { vec4 u_rc[18]; float u_aref; };\n" : "");
    if (!p)
        return 0;
    for (k = 0; k < ntex && k < 4; k++)
        if (!(p = o->es ? ddg_emit(p, end, "uniform sampler2D s%d;\n", k)
                        : ddg_emit(p, end, "layout(set = 2, binding = %d) uniform sampler2D s%d;\n", k, k)))
            return 0;
    if (!(p = ddg_emit(p, end, "%s", o->es ? "out vec4 oCol;\n" : "layout(location = 0) out vec4 oCol;\n")))
        return 0;
    if (!(p = ddg_emit(p, end,
            ""
            "vec3 m0(vec3 x){return max(x,vec3(0.0));}\n"
            "vec3 m1(vec3 x){return 1.0-clamp(x,vec3(0.0),vec3(1.0));}\n"
            "vec3 m2(vec3 x){return 2.0*max(x,vec3(0.0))-1.0;}\n"
            "vec3 m3(vec3 x){return -2.0*max(x,vec3(0.0))+1.0;}\n"
            "vec3 m4(vec3 x){return max(x,vec3(0.0))-0.5;}\n"
            "vec3 m5(vec3 x){return -max(x,vec3(0.0))+0.5;}\n"
            "vec3 m6(vec3 x){return x;}\n"
            "vec3 m7(vec3 x){return -x;}\n"
            "float a0(float x){return max(x,0.0);}\n"
            "float a1(float x){return 1.0-clamp(x,0.0,1.0);}\n"
            "float a2(float x){return 2.0*max(x,0.0)-1.0;}\n"
            "float a3(float x){return -2.0*max(x,0.0)+1.0;}\n"
            "float a4(float x){return max(x,0.0)-0.5;}\n"
            "float a5(float x){return -max(x,0.0)+0.5;}\n"
            "float a6(float x){return x;}\n"
            "float a7(float x){return -x;}\n"
            "void main(void){\n"
            "vec4 R[16];\n"
            "for (int i = 0; i < 16; i++) R[i] = vec4(0.0);\n"
            "R[3] = vFog;\n"
            "R[4] = %s;\n"
            "R[5] = %s;\n", o->v0_white ? "vec4(1.0)" : "vCol",
            o->v1_alias ? "vCol" : "vSpec")));
    if (!p)
        return 0;
    if (o->es && !(p = ddg_emit(p, end, "if (vClip.x < 0.0 || vClip.y < 0.0) discard;\n")))
        return 0;
    /* Each stage by its SHADER_STAGE_PROGRAM mode, with its OWN coordinates
     * (xemu psh.c; the CPU path's rc_stage_fetch). Until 12-04 every bound
     * stage sampled with stage 0's UV and a disabled stage still sampled its
     * stale texture (docs/gpu-audit.md finding 5). Modes not handled here
     * (cube map, dot-product, bump-env, clip plane) keep projective 2D. */
    for (k = 0; k < 4; k++) {
        uint32_t mode = (rc->stage_program >> (k * 5)) & 0x1F;
        if (mode == 0 || k >= ntex) {
            if (!(p = ddg_emit(p, end, "R[%d] = vec4(0.0, 0.0, 0.0, 1.0);\n", 8 + k)))
                return 0;
        } else if (mode == 4) {
            if (!(p = ddg_emit(p, end, "R[%d] = clamp(vT%d, 0.0, 1.0);\n", 8 + k, k)))
                return 0;
        } else {
            if (mode != 1 && mode != 2 && stage_mode_seen != mode) {
                stage_mode_seen = mode;
                fprintf(stderr, "[GPU-DRAW] " "stage %d mode %u drawn as projective 2D\n", k, mode);
            }
            if (!(p = ddg_emit(p, end,
                    "R[%d] = texture(s%d, vT%d.xy / (vT%d.w != 0.0 ? vT%d.w : 1.0));\n",
                    8 + k, k, k, k, k)))
                return 0;
        }
    }
    if (!(p = ddg_emit(p, end, "R[12].w = %s;\n",
            (rc->stage_program & 0x1F) ? "R[8].w" : "1.0")))
        return 0;

    if (n > 8)
        n = 8;
    for (s = 0; s < n; s++) {
        uint32_t icw = rc->color_icw[s], ocw = rc->color_ocw[s];
        uint32_t aicw = rc->alpha_icw[s], aocw = rc->alpha_ocw[s];
        uint32_t fl = ocw >> 12, afl = aocw >> 12;

        if (!(p = ddg_rc_const(p, end, o, "R[1]",
                               rc->factor0[(flags & 0x010) ? s : 0], (flags & 0x010) ? s : 0)) ||
            !(p = ddg_rc_const(p, end, o, "R[2]",
                               rc->factor1[(flags & 0x100) ? s : 0], 8 + ((flags & 0x100) ? s : 0))) ||
            !(p = ddg_emit(p, end, "bool mux%u = %s;\n", s,
                  (flags & 1) ? "(R[12].w >= 0.5)"
                              : "((int(R[12].w * 255.0) & 1) != 0)")))
            return 0;

        for (i = 0; i < 4; i++) {
            rc_rgb_expr(rv[i], sizeof rv[i], icw >> (24 - 8 * i));
            rc_alpha_expr(av[i], sizeof av[i], aicw >> (24 - 8 * i));
        }
        if (!(p = ddg_emit(p, end,
                "vec3 A%u = %s;\nvec3 B%u = %s;\nvec3 C%u = %s;\nvec3 D%u = %s;\n"
                "float aA%u = %s;\nfloat aB%u = %s;\nfloat aC%u = %s;\n"
                "float aD%u = %s;\n",
                s, rv[0], s, rv[1], s, rv[2], s, rv[3],
                s, av[0], s, av[1], s, av[2], s, av[3])))
            return 0;

        if (fl & 2)
            snprintf(PAB, sizeof PAB, "vec3(dot(A%u,B%u))", s, s);
        else
            snprintf(PAB, sizeof PAB, "(A%u*B%u)", s, s);
        if (fl & 1)
            snprintf(PCD, sizeof PCD, "vec3(dot(C%u,D%u))", s, s);
        else
            snprintf(PCD, sizeof PCD, "(C%u*D%u)", s, s);
        if (fl & 4)
            snprintf(SUM, sizeof SUM, "(mux%u ? %s : %s)", s, PCD, PAB);
        else
            snprintf(SUM, sizeof SUM, "(%s + %s)", PAB, PCD);

        rc_mapout_expr(MO, sizeof MO, PAB, fl & 0x38);
        if (!(p = ddg_emit(p, end, "vec3 ab%u = clamp(%s, vec3(-1.0), vec3(1.0));\n", s, MO)))
            return 0;
        rc_mapout_expr(MO, sizeof MO, PCD, fl & 0x38);
        if (!(p = ddg_emit(p, end, "vec3 cd%u = clamp(%s, vec3(-1.0), vec3(1.0));\n", s, MO)))
            return 0;
        rc_mapout_expr(MO, sizeof MO, SUM, fl & 0x38);
        if (!(p = ddg_emit(p, end, "vec3 ms%u = clamp(%s, vec3(-1.0), vec3(1.0));\n", s, MO)))
            return 0;

        snprintf(PAB, sizeof PAB, "(aA%u*aB%u)", s, s);
        snprintf(PCD, sizeof PCD, "(aC%u*aD%u)", s, s);
        if (afl & 4)
            snprintf(SUM, sizeof SUM, "(mux%u ? %s : %s)", s, PCD, PAB);
        else
            snprintf(SUM, sizeof SUM, "(%s + %s)", PAB, PCD);

        rc_mapout_expr(MO, sizeof MO, PAB, afl & 0x38);
        if (!(p = ddg_emit(p, end, "float aab%u = clamp(%s, -1.0, 1.0);\n", s, MO)))
            return 0;
        rc_mapout_expr(MO, sizeof MO, PCD, afl & 0x38);
        if (!(p = ddg_emit(p, end, "float acd%u = clamp(%s, -1.0, 1.0);\n", s, MO)))
            return 0;
        rc_mapout_expr(MO, sizeof MO, SUM, afl & 0x38);
        if (!(p = ddg_emit(p, end, "float ams%u = clamp(%s, -1.0, 1.0);\n", s, MO)))
            return 0;

        /* Destinations, in the interpreter's order: ab, cd, ms, then alpha.
         * Blue-to-alpha also writes the destination's alpha. */
        if ((ocw >> 4) & 0xF) {
            uint32_t d = (ocw >> 4) & 0xF;
            if (!(p = ddg_emit(p, end, "R[%u].xyz = ab%u;\n", d, s)) ||
                ((fl & 0x80) && !(p = ddg_emit(p, end, "R[%u].w = ab%u.z;\n", d, s))))
                return 0;
        }
        if (ocw & 0xF) {
            uint32_t d = ocw & 0xF;
            if (!(p = ddg_emit(p, end, "R[%u].xyz = cd%u;\n", d, s)) ||
                ((fl & 0x40) && !(p = ddg_emit(p, end, "R[%u].w = cd%u.z;\n", d, s))))
                return 0;
        }
        if ((ocw >> 8) & 0xF) {
            if (!(p = ddg_emit(p, end, "R[%u].xyz = ms%u;\n",
                               (ocw >> 8) & 0xF, s)))
                return 0;
        }
        if ((aocw >> 4) & 0xF &&
            !(p = ddg_emit(p, end, "R[%u].w = aab%u;\n", (aocw >> 4) & 0xF, s)))
            return 0;
        if ((aocw & 0xF) &&
            !(p = ddg_emit(p, end, "R[%u].w = acd%u;\n", aocw & 0xF, s)))
            return 0;
        if (((aocw >> 8) & 0xF) &&
            !(p = ddg_emit(p, end, "R[%u].w = ams%u;\n", (aocw >> 8) & 0xF, s)))
            return 0;
        /* Register 0 is zero whatever was written to it. */
        if (!(p = ddg_emit(p, end, "R[0] = vec4(0.0);\n")))
            return 0;
    }

    if (rc->final0 || rc->final1) {
        uint32_t f0 = rc->final0, f1 = rc->final1, ff = f1 & 0xFF;

        if (!(p = ddg_rc_const(p, end, o, "R[1]", rc->final_c0, 16)) ||
            !(p = ddg_rc_const(p, end, o, "R[2]", rc->final_c1, 17)))
            return 0;
        for (i = 0; i < 3; i++) {
            rc_sum_expr(MO, sizeof MO, ff, comp[i]);
            if (!(p = ddg_emit(p, end, "R[14].%s = %s;\n", comp[i], MO)))
                return 0;
        }
        rc_rgb_expr(rv[0], sizeof rv[0], f1 >> 24);
        rc_rgb_expr(rv[1], sizeof rv[1], f1 >> 16);
        if (!(p = ddg_emit(p, end, "R[15].xyz = (%s) * (%s);\nR[15].w = 0.0;\n",
                           rv[0], rv[1])))
            return 0;
        for (i = 0; i < 4; i++)
            rc_rgb_expr(rv[i], sizeof rv[i], f0 >> (24 - 8 * i));
        rc_alpha_expr(av[0], sizeof av[0], f1 >> 8);
        /* D + mix(C, B, A), alpha from G. */
        if (!(p = ddg_emit(p, end,
                "vec4 O = vec4(%s + %s * (vec3(1.0) - %s) + %s * %s, %s);\n"
                "vec4 FC = clamp(O, vec4(0.0), vec4(1.0));\n",
                rv[3], rv[2], rv[0], rv[1], rv[0], av[0])))
            return 0;
        if (!atest_emit(&p, end, o))
            return 0;
        if (!(p = ddg_emit(p, end, "oCol = FC;\n")))
            return 0;
    } else {
        if (!(p = ddg_emit(p, end,
                       "vec4 FC = clamp(R[12], vec4(0.0), vec4(1.0));\n")))
            return 0;
        if (!atest_emit(&p, end, o))
            return 0;
        if (!(p = ddg_emit(p, end, "oCol = FC;\n")))
            return 0;
    }

    return p && ddg_emit(p, end, "}\n") ? 1 : 0;
}

static int atest_emit(char **pp, char *end, const DahRcGlsl *o)
{
    char *p = *pp;
    const char *op;
    char ref[16];
    if (!o->atest || o->atest_func == 0x207)
        return 1;                       /* ALWAYS: nothing to test */
    /* ES: the reference is a uniform (u_aref, 0..255), so one shader serves every
     * reference a fading object steps through */
    if (o->es || o->uniforms)
        snprintf(ref, sizeof ref, "u_aref");
    else
        snprintf(ref, sizeof ref, "%u.0", o->atest_ref);
    switch (o->atest_func) {
    case 0x200: *pp = ddg_emit(p, end, "discard;\n"); return *pp != NULL;
    case 0x201: op = "<";  break;
    case 0x202: op = "eq"; break;
    case 0x203: op = "le"; break;
    case 0x204: op = ">";  break;
    case 0x205: op = "ne"; break;
    case 0x206: op = "ge"; break;
    default:    return 1;
    }
    if (o->a2c && (op[0] == 'g' || op[0] == '>')) {
        /* Alpha to coverage: the edge where alpha crosses the reference, one pixel
         * wide (fwidth), becomes the share of samples covered, so a cut-out edge is
         * antialiased like a polygon edge; what the test would discard still is. */
        p = ddg_emit(p, end,
                     "{ float a2c = FC.a * 255.0 - %s;\n"
                     "  FC.a = clamp(a2c / max(fwidth(FC.a * 255.0), 1e-3) + 0.5, 0.0, 1.0);\n"
                     "  if (FC.a <= 0.0) discard; }\n", ref);
    } else if (op[0] == 'e')
        p = ddg_emit(p, end, "if (!(abs(FC.a * 255.0 - %s) < 0.5)) discard;\n", ref);
    else if (op[0] == 'n')
        p = ddg_emit(p, end, "if ((abs(FC.a * 255.0 - %s) < 0.5)) discard;\n", ref);
    else if (op[0] == 'l')
        p = ddg_emit(p, end, "if (!(FC.a * 255.0 <= %s)) discard;\n", ref);
    else if (op[0] == 'g')
        p = ddg_emit(p, end, "if (!(FC.a * 255.0 >= %s)) discard;\n", ref);
    else
        p = ddg_emit(p, end, "if (!(FC.a * 255.0 %s %s)) discard;\n", op, ref);
    *pp = p;
    return p != NULL;
}
